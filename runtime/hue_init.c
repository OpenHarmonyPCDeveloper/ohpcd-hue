/* hue-init — HUE ptrace 系统调用拦截器 v2（2026-10-16）
 *
 * 作用：以 hue-init <command> [args...] 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用
 *       进入时改写路径参数，让程序用到的路径落到镜像目录或任务私有目录里。
 *
 * 流程：fork → 子进程 PTRACE_TRACEME、给自己发 SIGSTOP、execvp 运行命令
 *       父进程设置跟踪选项（TRACESYSGOOD、TRACEEXEC、TRACEFORK、TRACEVFORK、TRACECLONE、TRACEEXIT、EXITKILL），
 *       然后循环 waitpid：在系统调用停顿处先用 PTRACE_GET_SYSCALL_INFO 判断是进入还是返回，进入时改写路径参数，
 *       返回时只处理 getcwd；内核不支持这个调用时，按进程号查一张翻转表来判断。翻译后的路径不覆盖原来的字符串：
 *       写进被跟踪进程栈上的暂存区（栈指针减 64KB），再让参数寄存器指向它
 *       退出码是最初那个子进程的退出码；子进程被信号终止时是 128 加信号编号
 *
 * 用法：hue-init <command> [args...]
 *       hue-init --version   向标准输出打印一行「hue-init runtime=<运行时的版本> interface=<接口的版本>」，以 0 退出；
 *                            不读环境变量，不启动命令
 * 环境变量：
 *   HUE_IMAGE_ROOT   镜像根目录；不设置表示没有镜像（下面带 * 的规则不生效）
 *   HUE_JOB_HOME     Job 私有 HOME，/root 翻译到这里（默认 /tmp/hue-job-home）
 *   HUE_JOB_TMP      Job 私有 /tmp 物理路径（默认 /tmp/hue-job-tmp）
 *   HUE_HOME_REAL    真实 HOME 路径（默认 /storage/Users/currentUser）
 *   HUE_TRACE_DEBUG  设成空串和 0 以外的值时向标准错误打印拦截和翻译的日志；不设置、空串和 0 都是关闭
 *
 * 路径翻译规则（translate_path，自上而下匹配，命中一条即止；只翻译绝对路径）。
 * 下面 $IMAGE、$JOB_HOME、$JOB_TMP、$HOME_REAL 分别是 HUE_IMAGE_ROOT、HUE_JOB_HOME、HUE_JOB_TMP、
 * HUE_HOME_REAL 的值；上层目录是 $JOB_HOME/.hue-upper。
 * 匹配之前先去掉路径里的「.」这一段、连续的斜杠和紧跟在根后面的「..」，其余的「..」保持原样；一个前缀后面是
 * 结尾或者 / 才算命中。四个环境变量的值放不进 PATH_MAX 个字节时，hue-init 打印一行、以退出码 1 结束，不启动命令。
 *   $HOME_REAL/usr/local/…  → 上层目录里的同名路径；那里没有、并且设置了 $IMAGE 时是 $IMAGE 里的同名路径；
 *                             都没有时用上层目录（新文件写进上层）
 *   $HOME_REAL/.hue/…       → $IMAGE 加上去掉 /.hue 之后的部分；没有设置 $IMAGE 时不翻译
 *   $HOME_REAL 下其余路径   → 不翻译
 *   /root、/root/…          → $JOB_HOME 加上去掉 /root 之后的部分
 *   /tmp、/tmp/…            → $JOB_TMP 加上去掉 /tmp 之后的部分
 *   $IMAGE 开头的路径        → 不翻译 *
 *   /bin、/usr/bin、/bin/…、/usr/bin/…、/usr/local/… → $IMAGE 加原路径 *
 *   系统目录本身及其下的路径   → 不翻译：/proc /sys /dev /system /storage /data /lib /lib64 /usr/lib
 *                             /usr/lib64 /vendor /chip_prod /dlpi /sys_prod /etc
 *   其余                    → $IMAGE 加原路径（/ 本身也翻译成 $IMAGE）*
 * 翻译结果放不进缓冲区时不截断、不改写，并向标准错误打印一行日志；路径参数在 PATH_MAX 个字节之内没有结尾的
 * 空字符时同样不改写（PB-12）。
 *
 * 改写路径参数的系统调用：openat、execve、newfstatat、unlinkat、mkdirat、renameat（只改旧路径）、
 * faccessat、readlinkat、chdir、statx。getcwd 在返回时做反向翻译：$JOB_HOME/… 写回 /root/…，
 * $JOB_TMP/… 写回 /tmp/…，$IMAGE/… 去掉前缀后写回（什么也不剩时写回 /）。
 *
 * 每个被跟踪的线程的翻转状态和尚未返回的 getcwd 的缓冲区地址记在 runtime/hue_pidtab.c 的一张表里，项数没有上限。
 * 与处理器架构有关的部分（寄存器的布局、系统调用编号）按架构选择：正式构建用 aarch64 的一份；定义了
 * HUE_HOST_TEST 并且是 x86_64 时用 x86_64 的一份，只供本机的宿主侧测试（scripts/test_trace_host.sh）使用。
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
#include "hue_path.h"
#include "hue_pidtab.h"
#ifndef NT_PRSTATUS
#define NT_PRSTATUS 1
#endif

/* 与处理器架构有关的部分在这里按架构选择（修复方案 9.2 的做法一）。
 * 定义了 HUE_HOST_TEST 并且是 x86_64 时用 x86_64 的一份：只有本机的宿主侧测试（scripts/test_trace_host.sh）这样编译，
 * 为的是能在本机用真实的子进程运行跟踪循环。其他情况一律是 aarch64 的一份，scripts/build.sh 不定义 HUE_HOST_TEST，
 * 正式构建走的就是它；aarch64 的一份展开之后与原来直接写的记号相同，不定义 HUE_HOST_TEST 时这个文件的预处理输出
 * 与加入这个选择块之前逐字节相同。 */
#if defined(HUE_HOST_TEST) && defined(__x86_64__)
#define HUE_HOST_X86_64 1
#else
#define HUE_HOST_X86_64 0
#endif

#if HUE_HOST_X86_64
#include <sys/syscall.h>
#define hue_regs struct user_regs_struct   /* <sys/user.h>，216 字节 */
#define HUE_REG_RET(r) (r).rax
#define HUE_REG_NR(r)  (r).orig_rax
#define HUE_REG_SP(r)  (r).rsp
/* 第 idx 个参数（0 到 5）所在寄存器的地址：rdi、rsi、rdx、r10、r8、r9，在结构体里不连续 */
static unsigned long long *hue_arg_reg(hue_regs *r, unsigned long idx) {
  switch (idx) {
    case 0: return &r->rdi;
    case 1: return &r->rsi;
    case 2: return &r->rdx;
    case 3: return &r->r10;
    case 4: return &r->r8;
    default: return &r->r9;
  }
}
#else
#define hue_regs struct user_pt_regs
/* 这三个宏展开之后必须与原来直接写的记号完全相同（HUE_REG_RET(regs) 展开成 regs.regs[0]），所以不加括号 */
#define HUE_REG_RET(r) r.regs[0]   /* x0：返回值 */
#define HUE_REG_NR(r)  r.regs[8]   /* x8：系统调用号 */
#define HUE_REG_SP(r)  r.sp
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

/* 取这一次系统调用停顿的信息（修复方案 3.7）。data 传结构体的地址，addr 传结构体的大小。
 * 成功时返回内核可以写入的字节数，它大于 0，info 可以用；内核不支持这个调用时返回负值，info 不能用。
 * 打开 HUE_TRACE_DEBUG 时在第一次系统调用停顿打印一行返回值：设备内核支不支持这个调用，看这一行就知道 */
static long get_syscall_info(pid_t pid, struct hue_syscall_info *info) {
  memset(info, 0, sizeof(*info));
  long ret = ptrace(PTRACE_GET_SYSCALL_INFO, pid, (void *)sizeof(*info), info);
  static int logged = 0;
  if (g_debug && !logged) {
    logged = 1;
    fprintf(stderr, "[hue] pid=%d first syscall stop: PTRACE_GET_SYSCALL_INFO ret=%ld\n", pid, ret);
  }
  return ret;
}

/* 系统调用编号表：aarch64 的 14 行原样不动；x86_64 的一份只在宿主侧测试里用到，编号取自 <sys/syscall.h> 的 SYS_* 宏。
 * 往表里加系统调用时两份都要加（修复方案 3.10）；aarch64 的编号只能在真机上核对 */
#if HUE_HOST_X86_64
#define SC_statx        SYS_statx
#define SC_getcwd       SYS_getcwd
#define SC_chdir        SYS_chdir
#define SC_mkdirat      SYS_mkdirat
#define SC_unlinkat     SYS_unlinkat
#define SC_symlinkat    SYS_symlinkat
#define SC_linkat       SYS_linkat
#define SC_renameat     SYS_renameat
#define SC_truncate     SYS_truncate
#define SC_faccessat    SYS_faccessat
#define SC_openat       SYS_openat
#define SC_readlinkat   SYS_readlinkat
#define SC_newfstatat   SYS_newfstatat
#define SC_execve       SYS_execve
#else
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
#endif

/* read_string 在 PATH_MAX 之内没有找到结尾的空字符时返回的值：路径过长 */
#define HUE_STRING_TOO_LONG (-1)

/* 读子进程内存（路径字符串），返回字符串的长度。
 * 在 maxlen 之内没有找到结尾的空字符时返回 HUE_STRING_TOO_LONG：路径过长，buf 里是被截断的内容，不能用（PB-12）。
 * 读取中途失败时返回已经读到的字节数 */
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
  /* 循环走完（done 到了 maxlen - 1）说明没有找到空字符；中途 break 是读取失败 */
  return done < maxlen - 1 ? (int)done : HUE_STRING_TOO_LONG;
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

/* syscall 进入时改写路径参数：写 scratch + 改寄存器 */
static void rewrite_path_arg(pid_t pid, unsigned long arg_idx,
                             unsigned long path_addr, unsigned long sp,
                             hue_regs *regs) {
  char orig[PATH_MAX], translated[PATH_MAX];
  int n = read_string(pid, path_addr, orig, PATH_MAX);
  if (n < 0) {
    /* 路径超过 PATH_MAX 个字节：不改写，这个系统调用按原路径执行（PB-12） */
    fprintf(stderr, "[hue] pid=%d path too long, not rewritten\n", pid);
    return;
  }
  if (n == 0) return;
  if (orig[0] != '/') return;  /* 相对路径透传 */

  if (!translate_path(orig, translated, PATH_MAX)) return;
  if (strcmp(orig, translated) == 0) return;

  unsigned long new_addr = write_scratch(pid, sp, translated);
  if (!new_addr) return;  /* scratch 写失败则放行原路径 */

  if (g_debug) fprintf(stderr, "[hue] pid=%d sc-path %s → %s\n", pid, orig, translated);

  /* 更新对应参数寄存器：aarch64 的 x0..x5（regs[0]..regs[5]） */
  if (arg_idx < 6) {
#if HUE_HOST_X86_64
    *hue_arg_reg(regs, arg_idx) = new_addr;
#else
    regs->regs[arg_idx] = new_addr;
#endif
    struct iovec iov = { regs, sizeof(*regs) };
    if (ptrace(PTRACE_SETREGSET, pid, NT_PRSTATUS, &iov) == -1) {
      if (g_debug) fprintf(stderr, "[hue] SETREGSET failed: %s\n", strerror(errno));
    }
  }
}

/* 被跟踪的线程按进程号记录的状态：翻转状态和 getcwd 的缓冲区地址，都在 runtime/hue_pidtab.c 的表里。
 * 原来是两张各 64 项的表，超过 64 个线程或进程之后 getcwd 不再反向翻译；现在这张表没有上限，线程退出时清掉它的项（PB-05） */
static struct hue_pidtab g_pids;

/* PTRACE_GET_SYSCALL_INFO 不可用时的退路：同一个进程号的系统调用停顿在进入和返回之间轮换。
 * 第一次遇到一个进程号时按进入处理；表建不起来（内存不够）时也按进入处理 */
static int toggle_is_enter(pid_t pid) {
  struct hue_pid_entry *e = hue_pidtab_get(&g_pids, pid);
  if (!e) return 1;
  int entering = e->entering;
  e->entering = !entering;
  return entering;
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

/* getcwd 的 buf 指针按 pid 记录（entry 存，exit 取），存在同一张表里 */
static void cwd_buf_remember(pid_t pid, unsigned long buf) {
  struct hue_pid_entry *e = hue_pidtab_get(&g_pids, pid);
  if (e) e->cwd_buf = buf;
}
static unsigned long cwd_buf_take(pid_t pid) {
  struct hue_pid_entry *e = hue_pidtab_find(&g_pids, pid);
  if (!e || !e->cwd_buf) return 0;
  unsigned long buf = e->cwd_buf;
  e->cwd_buf = 0;
  return buf;
}

/* getcwd 出口：buf 内物理路径反翻译回容器视角，并改写返回长度 */
static void handle_getcwd_exit(pid_t pid, unsigned long buf) {
  hue_regs regs;
  memset(&regs, 0, sizeof(regs));
  struct iovec iov = { &regs, sizeof(regs) };
  if (ptrace(PTRACE_GETREGSET, pid, NT_PRSTATUS, &iov) == -1) return;
  if ((long)HUE_REG_RET(regs) <= 0) return;  /* getcwd 失败 */
  char phys[PATH_MAX], virt[PATH_MAX];
  if (read_string(pid, buf, phys, PATH_MAX) <= 0) return;
  if (!reverse_translate(phys, virt, PATH_MAX)) return;
  size_t vl = strlen(virt);
  if (vl + 1 > (size_t)HUE_REG_RET(regs)) return;  /* 调用方缓冲放不下：保物理路径 */
  write_back(pid, buf, virt);
  HUE_REG_RET(regs) = vl + 1;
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

  hue_regs regs;
  memset(&regs, 0, sizeof(regs));
  struct iovec rov = { &regs, sizeof(regs) };
  if (ptrace(PTRACE_GETREGSET, pid, NT_PRSTATUS, &rov) == -1) return;

  rewrite_path_arg(pid, (unsigned long)path_arg, args[path_arg], sp, &regs);
}

/* 运行时的版本和接口的版本，hue-init --version 把它们打印成一行。运行时的版本是仓库根目录 VERSION 文件的内容：
 * scripts/build.sh 和 scripts/test_host.sh 用 -DHUE_VERSION="<版本号>" 传进来，没有传时是 unknown。
 * 接口的版本是 docs/architecture.zh-CN.md 第 5.5 节列出的接口内容的版本号，现在是 1 */
#ifndef HUE_VERSION
#define HUE_VERSION "unknown"
#endif
#define HUE_INTERFACE_VERSION 1

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <command> [args...]\n", argv[0]);
    return 1;
  }
  /* 第一个参数是 --version：打印一行，以 0 退出。不读环境变量，不启动被跟踪的程序 */
  if (strcmp(argv[1], "--version") == 0) {
    printf("hue-init runtime=%s interface=%d\n", HUE_VERSION, HUE_INTERFACE_VERSION);
    return 0;
  }
  if (load_config()) return 1;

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
    PTRACE_O_TRACEVFORK |        /* vfork 后自动 trace 子进程；没有这一位时这样的子进程不被跟踪（PB-02） */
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
      hue_pidtab_forget(&g_pids, got);
      continue;  /* 兄弟 tracee 退出，无需继续 */
    }
    if (WIFSIGNALED(status)) {
      if (got == child) { exit_code = 128 + WTERMSIG(status); break; }
      hue_pidtab_forget(&g_pids, got);
      continue;
    }
    if (!WIFSTOPPED(status)) continue;

    int sig = WSTOPSIG(status);
    unsigned event = (unsigned)status >> 16;
    int forward = 0;

    if (sig == (SIGTRAP | 0x80)) {
      /* syscall stop：先用 PTRACE_GET_SYSCALL_INFO 判断进入还是返回，按 op 分派（修复方案 3.7） */
      struct hue_syscall_info info;
      if (get_syscall_info(got, &info) > 0) {
        if (info.op == HUE_SC_INFO_ENTRY) {
          handle_syscall_entry(got, info.entry.nr, info.entry.args,
                               info.stack_pointer);
        } else if (info.op == HUE_SC_INFO_EXIT) {
          /* syscall-exit：getcwd 输出反翻译（buf 由对应 entry 记录） */
          unsigned long cbuf = cwd_buf_take(got);
          if (cbuf) handle_getcwd_exit(got, cbuf);
        }
        /* 其他 op（SECCOMP 等）不处理 */
      } else {
        /* 回退：内核不支持 PTRACE_GET_SYSCALL_INFO（5.3 之前）时按 pid 查翻转表判断进入还是返回 */
        unsigned long cbuf = cwd_buf_take(got);
        if (cbuf) handle_getcwd_exit(got, cbuf);
        if (toggle_is_enter(got)) {
          hue_regs regs;
          memset(&regs, 0, sizeof(regs));
          struct iovec rov = { &regs, sizeof(regs) };
          if (ptrace(PTRACE_GETREGSET, got, NT_PRSTATUS, &rov) == 0) {
            unsigned long args[6];
#if HUE_HOST_X86_64
            for (int i = 0; i < 6; i++) args[i] = *hue_arg_reg(&regs, i);
#else
            for (int i = 0; i < 6; i++) args[i] = regs.regs[i];
#endif
            handle_syscall_entry(got, HUE_REG_NR(regs), args, HUE_REG_SP(regs));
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
