/* hue-init — HUE ptrace 系统调用拦截器 v2（2026-10-16）
 *
 * 作用：以 hue-init <command> [args...] 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用
 *       进入时改写路径参数，让程序用到的路径落到镜像目录或任务私有目录里。
 *
 * 流程：fork → 子进程 PTRACE_TRACEME、给自己发 SIGSTOP、execvp 运行命令
 *       父进程设置跟踪选项（TRACESYSGOOD、TRACEEXEC、TRACEFORK、TRACECLONE、TRACEEXIT、EXITKILL），
 *       然后循环 waitpid：在系统调用停顿处改写路径参数，再用 PTRACE_SYSCALL 让被跟踪的进程继续
 *       进入还是返回用 PTRACE_GET_SYSCALL_INFO 判断；它没有报告进入时，按进程号查一张翻转表
 *       翻译后的路径不覆盖原来的字符串：写进被跟踪进程栈上的暂存区（栈指针减 64KB），再让参数寄存器指向它
 *       退出码是最初那个子进程的退出码；子进程被信号终止时是 128 加信号编号
 *
 * 用法：hue-init <command> [args...]
 * 环境变量：
 *   HUE_IMAGE_ROOT   镜像根目录；不设置表示没有镜像（下面带 * 的规则不生效）
 *   HUE_JOB_HOME     Job 私有 HOME，/root 翻译到这里（默认 /tmp/hue-job-home）
 *   HUE_JOB_TMP      Job 私有 /tmp 物理路径（默认 /tmp/hue-job-tmp）
 *   HUE_HOME_REAL    真实 HOME 路径（默认 /storage/Users/currentUser）
 *   HUE_TRACE_DEBUG  设置后向标准错误打印拦截和翻译的日志
 *
 * 路径翻译规则（translate_path，自上而下匹配，命中一条即止；只翻译绝对路径）。
 * 下面 $IMAGE、$JOB_HOME、$JOB_TMP、$HOME_REAL 分别是 HUE_IMAGE_ROOT、HUE_JOB_HOME、HUE_JOB_TMP、
 * HUE_HOME_REAL 的值；上层目录是 $JOB_HOME/.hue-upper。
 *   $HOME_REAL/usr/local/…  → 上层目录里的同名路径；那里没有则 $IMAGE 里的同名路径；都没有则用上层目录
 *                             （新文件写进上层）
 *   $HOME_REAL/.hue/…       → $IMAGE 加上去掉 /.hue 之后的部分
 *   $HOME_REAL 下其余路径   → 不翻译
 *   /root、/root/…          → $JOB_HOME 加上去掉 /root 之后的部分
 *   /tmp、/tmp/…            → $JOB_TMP 加上去掉 /tmp 之后的部分
 *   $IMAGE 开头的路径        → 不翻译 *
 *   /bin、/usr/bin、/bin/…、/usr/bin/…、/usr/local/… → $IMAGE 加原路径 *
 *   系统目录本身及其下的路径   → 不翻译：/proc /sys /dev /system /storage /data /lib /lib64 /usr/lib
 *                             /usr/lib64 /vendor /chip_prod /dlpi /sys_prod /etc
 *   其余                    → $IMAGE 加原路径（/ 本身也翻译成 $IMAGE）*
 *
 * 改写路径参数的系统调用：openat、execve、newfstatat、unlinkat、mkdirat、renameat（只改旧路径）、
 * faccessat、readlinkat、chdir、statx。getcwd 在返回时做反向翻译：$JOB_HOME/… 写回 /root/…，
 * $JOB_TMP/… 写回 /tmp/…，$IMAGE/storage/Users/currentUser/… 和 $IMAGE/… 去掉前缀后写回。
 *
 * 镜像的目录约定见 docs/image-spec.zh-CN.md，各条规则和系统调用的逐项说明见 docs/how-it-works.zh-CN.md。
 */
#define _GNU_SOURCE
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <sys/uio.h>
#include <signal.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <asm/ptrace.h>
#ifndef NT_PRSTATUS
#define NT_PRSTATUS 1
#endif

/* PTRACE_GET_SYSCALL_INFO（UAPI，musl sys/ptrace.h 不带，手工补） */
#ifndef PTRACE_GET_SYSCALL_INFO
#define PTRACE_GET_SYSCALL_INFO 0x420e
#endif
#define HUE_SC_INFO_ENTRY 1
#define HUE_SC_INFO_EXIT  2
struct hue_syscall_info {
  unsigned char op;
  unsigned char pad[3];
  unsigned int arch;
  unsigned long instruction_pointer;
  unsigned long stack_pointer;
  union {
    struct { unsigned long nr; unsigned long args[6]; } entry;
    struct { long rval; unsigned char is_error; } exit;
  };
};

/* aarch64 syscall numbers */
#define SC_statx        291
#define SC_getcwd       17
#define SC_chdir        49
#define SC_mkdirat      34
#define SC_unlinkat     35
#define SC_symlinkat    36
#define SC_linkat       37
#define SC_renameat     38
#define SC_truncate     45
#define SC_faccessat    48
#define SC_openat       56
#define SC_readlinkat   78
#define SC_newfstatat   79
#define SC_execve       221

/* 配置 */
static char g_image_root[PATH_MAX];   /* 镜像路径 */
static char g_job_home[PATH_MAX];     /* Job 私有 HOME */
static char g_job_tmp[PATH_MAX];      /* Job /tmp 物理路径 */
static char g_home_real[PATH_MAX];    /* 真实 HOME */
static char g_ov_upper[PATH_MAX];     /* overlay upper 路径 */
static int  g_debug = 0;

static void load_config(void) {
  char *s;
  if ((s = getenv("HUE_IMAGE_ROOT"))) snprintf(g_image_root, PATH_MAX, "%s", s);
  else g_image_root[0] = 0;
  if ((s = getenv("HUE_JOB_HOME"))) snprintf(g_job_home, PATH_MAX, "%s", s);
  else snprintf(g_job_home, PATH_MAX, "/tmp/hue-job-home");
  if ((s = getenv("HUE_JOB_TMP"))) snprintf(g_job_tmp, PATH_MAX, "%s", s);
  else snprintf(g_job_tmp, PATH_MAX, "/tmp/hue-job-tmp");
  if ((s = getenv("HUE_HOME_REAL"))) snprintf(g_home_real, PATH_MAX, "%s", s);
  else snprintf(g_home_real, PATH_MAX, "/storage/Users/currentUser");
  snprintf(g_ov_upper, PATH_MAX, "%s/.hue-upper", g_job_home);
  g_debug = getenv("HUE_TRACE_DEBUG") != NULL;
}

/* 读子进程内存（路径字符串） */
static int read_string(pid_t pid, unsigned long addr, char *buf, size_t maxlen) {
  size_t done = 0;
  while (done < maxlen - 1) {
    errno = 0;
    long word = ptrace(PTRACE_PEEKDATA, pid, addr + done, 0);
    if (errno) break;
    memcpy(buf + done, &word, sizeof(word));
    for (size_t i = 0; i < sizeof(word); i++) {
      if (buf[done + i] == '\0') return (int)(done + i);
    }
    done += sizeof(word);
  }
  buf[maxlen - 1] = '\0';
  return (int)done;
}

/* 把字符串写进 tracee 的 scratch 区（SP-64KB），返回写入地址；失败返回 0。
 * 不做原地覆写：新路径可能长于原串，会破坏相邻栈数据。 */
static unsigned long write_scratch(pid_t pid, unsigned long sp, const char *str) {
  unsigned long addr = (sp - 65536UL) & ~7UL;
  size_t len = strlen(str) + 1;
  size_t done = 0;
  while (done < len) {
    long word = 0;
    size_t chunk = len - done;
    if (chunk > sizeof(long)) chunk = sizeof(long);
    memcpy(&word, str + done, chunk);
    if (ptrace(PTRACE_POKEDATA, pid, addr + done, (void*)word) == -1) {
      if (g_debug) fprintf(stderr, "[hue] scratch poke failed @%#lx: %s\n",
                           addr + done, strerror(errno));
      return 0;
    }
    done += sizeof(long);
  }
  return addr;
}

/* 路径翻译核心（返回 1=有改写） */
static int translate_path(const char *orig, char *out, size_t outsz) {
  out[0] = '\0';
  if (!orig || orig[0] != '/') { snprintf(out, outsz, "%s", orig ? orig : ""); return 0; }

  size_t hl = strlen(g_home_real);

  /* ~/usr/local → overlay（upper 优先/lower 镜像） */
  if (strncmp(orig, g_home_real, hl) == 0) {
    const char *rel = orig + hl;
    if (strncmp(rel, "/usr/local", 10) == 0) {
      char up[PATH_MAX], lo[PATH_MAX];
      snprintf(up, PATH_MAX, "%s%s", g_ov_upper, rel);
      /* lower=镜像 rootfs 直连（曾误拼 /storage/Users/currentUser 中间层——
       * 镜像 COPY 布局在 <root>/usr/local，中间层不存在致 open 恒 ENOENT） */
      snprintf(lo, PATH_MAX, "%s%s", g_image_root, rel);
      if (access(up, F_OK) == 0) { snprintf(out, outsz, "%s", up); return 1; }
      if (access(lo, F_OK) == 0) { snprintf(out, outsz, "%s", lo); return 1; }
      snprintf(out, outsz, "%s%s", g_ov_upper, rel);  /* 新文件 → upper */
      return 1;
    }
    if (strncmp(rel, "/.hue", 5) == 0) {
      /* ~/.hue/ 只读飞地——透传到镜像存储区 */
      snprintf(out, outsz, "%s%s", g_image_root, rel + 5);
      return 1;
    }
    /* 宿主 HOME 其他路径：透传（v9）——容器内可通过 /storage/Users/currentUser
     * 访问真实 HOME 内容。容器自己的私有 HOME 在 /root（$JOB_HOME）。 */
    snprintf(out, outsz, "%s", orig);
    return 0;
  }

  /* /root → Job 私有 HOME（容器 HOME 语义，docker 同款；hueShellEnv 设 HOME=/root） */
  if (strcmp(orig, "/root") == 0 || strncmp(orig, "/root/", 6) == 0) {
    snprintf(out, outsz, "%s%s", g_job_home, orig + 5);
    return 1;
  }

  /* /tmp/ → Job 物理路径 */
  if (strcmp(orig, "/tmp") == 0 || strncmp(orig, "/tmp/", 5) == 0) {
    snprintf(out, outsz, "%s%s", g_job_tmp, orig + 4);
    return 1;
  }

  if (g_image_root[0]) {
    /* 镜像根下的路径本身不重复翻译 */
    if (strncmp(orig, g_image_root, strlen(g_image_root)) == 0) {
      snprintf(out, outsz, "%s", orig);
      return 0;
    }
    if (strcmp(orig, "/bin") == 0 || strncmp(orig, "/bin/", 5) == 0) {
      snprintf(out, outsz, "%s%s", g_image_root, orig);
      return 1;
    }
    if (strcmp(orig, "/usr/bin") == 0 || strncmp(orig, "/usr/bin/", 9) == 0) {
      snprintf(out, outsz, "%s%s", g_image_root, orig);
      return 1;
    }
    if (strncmp(orig, "/usr/local/", 11) == 0) {
      /* 镜像 rootfs 直连（同 /bin 规则；曾误拼 /storage/Users/currentUser 中间层） */
      snprintf(out, outsz, "%s%s", g_image_root, orig);
      return 1;
    }
  }

  /* ── 根语义（v6）：系统路径白名单透传，其余全进镜像根 ──
   * 效果：cd / → 镜像根；ls / → 镜像内容；/etc /var /home → 镜像内
   * 白名单：内核虚拟 FS + OHOS 系统路径 + 设备 + 库（ABI 透传） */
  static const char *const sys_whitelist[] = {
    "/proc", "/sys", "/dev", "/system", "/storage", "/data",
    "/lib", "/lib64", "/usr/lib", "/usr/lib64",
    "/vendor", "/chip_prod", "/dlpi", "/sys_prod", "/etc",
    NULL
  };
  for (int i = 0; sys_whitelist[i]; i++) {
    size_t wl = strlen(sys_whitelist[i]);
    if (strncmp(orig, sys_whitelist[i], wl) == 0 && (orig[wl] == '\0' || orig[wl] == '/')) {
      snprintf(out, outsz, "%s", orig);
      return 0;  /* 系统路径透传 */
    }
  }

  /* 白名单之外 → 镜像根（含 / 本身） */
  if (g_image_root[0]) {
    snprintf(out, outsz, "%s%s", g_image_root, orig);
    return 1;
  }

  /* 无镜像根配置时透传 */
  snprintf(out, outsz, "%s", orig);
  return 0;
}

/* syscall 进入时改写路径参数：写 scratch + 改寄存器 */
static void rewrite_path_arg(pid_t pid, unsigned long arg_idx,
                             unsigned long path_addr, unsigned long sp,
                             struct user_pt_regs *regs) {
  char orig[PATH_MAX], translated[PATH_MAX];
  if (read_string(pid, path_addr, orig, PATH_MAX) <= 0) return;
  if (orig[0] != '/') return;  /* 相对路径透传 */

  if (!translate_path(orig, translated, PATH_MAX)) return;
  if (strcmp(orig, translated) == 0) return;

  unsigned long new_addr = write_scratch(pid, sp, translated);
  if (!new_addr) return;  /* scratch 写失败则放行原路径 */

  if (g_debug) fprintf(stderr, "[hue] pid=%d sc-path %s → %s\n", pid, orig, translated);

  /* 更新对应参数寄存器 x0..x5 */
  if (arg_idx < 6) {
    regs->regs[arg_idx] = new_addr;
    struct iovec iov = { regs, sizeof(*regs) };
    if (ptrace(PTRACE_SETREGSET, pid, NT_PRSTATUS, &iov) == -1) {
      if (g_debug) fprintf(stderr, "[hue] SETREGSET failed: %s\n", strerror(errno));
    }
  }
}

/* GET_SYSCALL_INFO 不可用时的按 pid toggle 回退 */
#define HUE_MAX_PIDS 64
static struct { pid_t pid; int entering; } g_toggle[HUE_MAX_PIDS];
static int toggle_is_enter(pid_t pid) {
  for (int i = 0; i < HUE_MAX_PIDS; i++) {
    if (g_toggle[i].pid == pid) { int e = g_toggle[i].entering; g_toggle[i].entering = !e; return e; }
  }
  for (int i = 0; i < HUE_MAX_PIDS; i++) {
    if (!g_toggle[i].pid) { g_toggle[i].pid = pid; g_toggle[i].entering = 0; return 1; }
  }
  return 1;
}
static void toggle_forget(pid_t pid) {
  for (int i = 0; i < HUE_MAX_PIDS; i++) if (g_toggle[i].pid == pid) g_toggle[i].pid = 0;
}

/* 反翻译（getcwd 出口）：物理路径 → 容器视角（与 translate_path 规则互逆） */
static int reverse_translate(const char *phys, char *out, size_t outsz) {
  size_t jl = strlen(g_job_home), tl = strlen(g_job_tmp), il = strlen(g_image_root);
  if (jl && strncmp(phys, g_job_home, jl) == 0 && (phys[jl] == 0 || phys[jl] == '/')) {
    snprintf(out, outsz, "/root%s", phys + jl); return 1;
  }
  if (tl && strncmp(phys, g_job_tmp, tl) == 0 && (phys[tl] == 0 || phys[tl] == '/')) {
    snprintf(out, outsz, "/tmp%s", phys + tl); return 1;
  }
  char lo[PATH_MAX];
  snprintf(lo, sizeof(lo), "%s/storage/Users/currentUser", g_image_root);
  size_t ll = strlen(lo);
  if (ll && strncmp(phys, lo, ll) == 0 && (phys[ll] == 0 || phys[ll] == '/')) {
    snprintf(out, outsz, "%s", phys + ll); return 1;
  }
  if (il && strncmp(phys, g_image_root, il) == 0 && (phys[il] == 0 || phys[il] == '/')) {
    snprintf(out, outsz, "%s", phys + il); return 1;
  }
  snprintf(out, outsz, "%s", phys); return 0;
}

/* 把字符串写回 tracee 内存固定地址（POKEDATA；容器路径恒短于物理路径） */
static void write_back(pid_t pid, unsigned long addr, const char *str) {
  size_t len = strlen(str) + 1;
  size_t done = 0;
  while (done < len) {
    long word = 0;
    size_t chunk = len - done < sizeof(word) ? len - done : sizeof(word);
    memcpy(&word, str + done, chunk);
    if (ptrace(PTRACE_POKEDATA, pid, addr + done, word) == -1) return;
    done += sizeof(word);
  }
}

/* getcwd 的 buf 指针按 pid 记录（entry 存，exit 取） */
static struct { pid_t pid; unsigned long buf; } g_cwd[HUE_MAX_PIDS];
static void cwd_buf_remember(pid_t pid, unsigned long buf) {
  for (int i = 0; i < HUE_MAX_PIDS; i++) {
    if (g_cwd[i].pid == 0 || g_cwd[i].pid == pid) { g_cwd[i].pid = pid; g_cwd[i].buf = buf; return; }
  }
}
static unsigned long cwd_buf_take(pid_t pid) {
  for (int i = 0; i < HUE_MAX_PIDS; i++) {
    if (g_cwd[i].pid == pid) { unsigned long b = g_cwd[i].buf; g_cwd[i].pid = 0; g_cwd[i].buf = 0; return b; }
  }
  return 0;
}

/* getcwd 出口：buf 内物理路径反翻译回容器视角，并改写返回长度 */
static void handle_getcwd_exit(pid_t pid, unsigned long buf) {
  struct user_pt_regs regs;
  memset(&regs, 0, sizeof(regs));
  struct iovec iov = { &regs, sizeof(regs) };
  if (ptrace(PTRACE_GETREGSET, pid, NT_PRSTATUS, &iov) == -1) return;
  if ((long)regs.regs[0] <= 0) return;  /* getcwd 失败 */
  char phys[PATH_MAX], virt[PATH_MAX];
  if (read_string(pid, buf, phys, PATH_MAX) <= 0) return;
  if (!reverse_translate(phys, virt, PATH_MAX)) return;
  size_t vl = strlen(virt);
  if (vl + 1 > (size_t)regs.regs[0]) return;  /* 调用方缓冲放不下：保物理路径 */
  write_back(pid, buf, virt);
  regs.regs[0] = vl + 1;
  struct iovec wiov = { &regs, sizeof(regs) };
  ptrace(PTRACE_SETREGSET, pid, NT_PRSTATUS, &wiov);
  if (g_debug) fprintf(stderr, "[hue] pid=%d getcwd rev %s\n", pid, virt);
}

/* 处理一个 syscall-enter stop */
static void handle_syscall_entry(pid_t pid, unsigned long nr,
                                 unsigned long args[6], unsigned long sp) {
  if (nr == SC_getcwd) { cwd_buf_remember(pid, args[0]); return; }  /* exit 时反翻译 */

  int path_arg = -1;  /* 路径参数在 args[] 的下标 */
  switch (nr) {
    case SC_openat:      path_arg = 1; break;  /* openat(dirfd, path, ...) */
    case SC_execve:      path_arg = 0; break;  /* execve(path, argv, envp) */
    case SC_newfstatat:  path_arg = 1; break;
    case SC_unlinkat:    path_arg = 1; break;
    case SC_mkdirat:     path_arg = 1; break;
    case SC_symlinkat:   path_arg = 1; break;  /* (target, newdirfd, path) 路径在 x2，暂不拦 */
    case SC_renameat:    path_arg = 1; break;  /* v1 只改 oldpath */
    case SC_faccessat:   path_arg = 1; break;
    case SC_readlinkat:  path_arg = 1; break;
    case SC_chdir:        path_arg = 0; break;  /* cd 目标：翻译，内核持容器语义 cwd */
    case SC_statx:        path_arg = 1; break;  /* statx(dirfd,path,...)：PWD 校验等依赖 */
    default: return;
  }
  if (path_arg < 0 || !args[path_arg]) return;

  struct user_pt_regs regs;
  memset(&regs, 0, sizeof(regs));
  struct iovec rov = { &regs, sizeof(regs) };
  if (ptrace(PTRACE_GETREGSET, pid, NT_PRSTATUS, &rov) == -1) return;

  rewrite_path_arg(pid, (unsigned long)path_arg, args[path_arg], sp, &regs);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <command> [args...]\n", argv[0]);
    return 1;
  }
  load_config();

  pid_t child = fork();
  if (child == -1) { perror("fork"); return 1; }

  if (child == 0) {
    if (ptrace(PTRACE_TRACEME, 0, 0, 0) == -1) {
      perror("hue-init: TRACEME");
      _exit(126);
    }
    if (g_debug) fprintf(stderr, "[hue] TRACEME ok\n");
    kill(getpid(), SIGSTOP);
    execvp(argv[1], &argv[1]);
    perror("hue-init: execvp");
    _exit(127);
  }

  int status;
  waitpid(child, &status, 0);  /* 初始 SIGSTOP */
  if (g_debug) fprintf(stderr, "[hue] child %d initial stop sig=%d\n", child, WSTOPSIG(status));

  ptrace(PTRACE_SETOPTIONS, child, 0,
    PTRACE_O_TRACESYSGOOD |      /* SIGTRAP|0x80 区分 syscall stop */
    PTRACE_O_TRACEEXEC |         /* exec 后 stop */
    PTRACE_O_TRACEFORK |         /* fork 后自动 trace 子进程 */
    PTRACE_O_TRACECLONE |        /* clone 后自动 trace */
    PTRACE_O_TRACEEXIT |         /* exit 前 stop */
    PTRACE_O_EXITKILL);          /* tracer 死则杀 tracee */

  ptrace(PTRACE_SYSCALL, child, 0, 0);

  int exit_code = 0;
  for (;;) {
    pid_t got = waitpid(-1, &status, __WALL);
    if (got == -1) {
      if (errno == EINTR) continue;
      break;  /* ECHILD：无 tracee 了 */
    }

    if (WIFEXITED(status)) {
      if (got == child) { exit_code = WEXITSTATUS(status); break; }
      toggle_forget(got);
      continue;  /* 兄弟 tracee 退出，无需继续 */
    }
    if (WIFSIGNALED(status)) {
      if (got == child) { exit_code = 128 + WTERMSIG(status); break; }
      toggle_forget(got);
      continue;
    }
    if (!WIFSTOPPED(status)) continue;

    int sig = WSTOPSIG(status);
    unsigned event = (unsigned)status >> 16;
    int forward = 0;

    if (sig == (SIGTRAP | 0x80)) {
      /* syscall stop：GET_SYSCALL_INFO 判定 enter/exit */
      struct hue_syscall_info info;
      memset(&info, 0, sizeof(info));
      struct iovec iov = { &info, sizeof(info) };
      if (ptrace(PTRACE_GET_SYSCALL_INFO, got, (void*)sizeof(info), &iov) == 0
          && info.op == HUE_SC_INFO_ENTRY) {
        handle_syscall_entry(got, info.entry.nr, info.entry.args,
                             info.stack_pointer);
      } else {
        /* syscall-exit：getcwd 输出反翻译（buf 由对应 entry 记录） */
        unsigned long cbuf = cwd_buf_take(got);
        if (cbuf) handle_getcwd_exit(got, cbuf);
        /* 回退：toggle 表 */
        if (toggle_is_enter(got)) {
          struct user_pt_regs regs;
          memset(&regs, 0, sizeof(regs));
          struct iovec rov = { &regs, sizeof(regs) };
          if (ptrace(PTRACE_GETREGSET, got, NT_PRSTATUS, &rov) == 0) {
            unsigned long args[6];
            for (int i = 0; i < 6; i++) args[i] = regs.regs[i];
            handle_syscall_entry(got, regs.regs[8], args, regs.sp);
          }
        }
      }
    }
    else if (sig == SIGTRAP) {
      /* 一切事件停顿（EXEC/EXIT/FORK/VFORK/CLONE/SECCOMP）与断点陷阱都吞掉。
       * v2 教训：FORK 事件落进转发分支 → sh 被 SIGTRAP 杀（exit=133）。
       * 副作用：tracee 自身 int3 断点会被吞（构建工具链不使用，可接受）。 */
    }
    else if (sig == SIGSTOP || sig == SIGTSTP || sig == SIGTTIN || sig == SIGTTOU) {
      /* 初始挂起/组停顿：吞掉（auto-attach 子进程的 SIGSTOP 等） */
    }
    else {
      forward = sig;  /* 真实信号：转发给 tracee */
    }

    ptrace(PTRACE_SYSCALL, got, 0, (void*)(long)forward);
  }

  if (g_debug) fprintf(stderr, "[hue] done, exit=%d\n", exit_code);
  return exit_code;
}
