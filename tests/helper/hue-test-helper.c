/* hue-test-helper.c — ohpcd-hue 真机测试用的辅助程序（只依赖 C 库和 pthread）
 *
 * 用途
 *   测试方案（docs/testing.zh-CN.md）和修复方案（docs/fix-plan.zh-CN.md）里有一批真机用例，需要一个小程序
 *   按要求发出系统调用、在栈很小的线程里运行、创建线程和大量子进程、用 vfork 或 posix_spawn 产生子进程。
 *   这个程序就是那个辅助程序。它在 hue-init 之下运行时，由 hue-init 改写它发出的系统调用的路径参数；
 *   测试人员对照下面列出的用例的预期结果，检查这里打印的每一行和标准错误里 hue-init 的日志。
 *
 * 输出格式
 *   每个动作打印一行，用一次 write 写出（多个进程同时写时行不会交错）：
 *       <子命令名> <系统调用的名字> ret=<返回值> errno=<名字> [补充字段…]
 *   出错时 ret=-1，errno 是 errno 的符号名（表中没有的编号直接写数字）；没有出错时 errno=0。
 *   退出码：0 表示子命令做完了它该做的事（系统调用本身成功与否看结果行）；1 表示子命令没能做完
 *   （创建线程、进程失败，或者子进程的退出码不是 0）；2 表示用法错误。
 *
 * 子命令与对应的用例（与运行 --list 的输出相同）
 *
 * 用法：hue-test-helper <子命令> [参数...]
 * 一、发出指定的系统调用：syscall <名字> <参数...>（路径由参数给出）
 *   syscall openat <dirfd> <path> [flags] [mode]                       Y-01 同类
 *   syscall newfstatat <dirfd> <path> [flags]                          C-03、C-07、W-01、W-02、W-03 同类
 *   syscall getcwd <size>                                              G-16（size 写 1）、G-17、G-18
 *   syscall chdir <path>                                               G-11 到 G-15 同类
 *   syscall mkdirat <dirfd> <path> <mode>                              Y-05
 *   syscall unlinkat <dirfd> <path> [flags]                            Y-05
 *   syscall readlinkat <dirfd> <path>                                  Y-05
 *   syscall faccessat <dirfd> <path> <mode> [flags]                    Y-05
 *   syscall renameat <olddir> <oldpath> <newdir> <newpath>             Y-03、修复方案 3.10
 *   syscall renameat2 <olddir> <oldpath> <newdir> <newpath> [flags]    修复方案 3.10
 *   syscall symlinkat <target> <newdir> <newpath>                      Y-04、修复方案 3.10
 *   syscall linkat <olddir> <oldpath> <newdir> <newpath> [flags]       修复方案 3.10
 *   syscall truncate <path> <length>                                   Y-07、修复方案 3.10
 *   syscall fchmodat <dirfd> <path> <mode>                             Y-06、修复方案 3.10
 *   syscall fchmodat2 <dirfd> <path> <mode> [flags]                    修复方案 3.10
 *   syscall faccessat2 <dirfd> <path> <mode> [flags]                   修复方案 3.10
 *   syscall fchownat <dirfd> <path> <uid> <gid> [flags]                修复方案 3.10
 *   syscall utimensat <dirfd> <path>                                   修复方案 3.10
 *   syscall mknodat <dirfd> <path> <mode> [dev]                        修复方案 3.10
 *   syscall execveat <dirfd> <path> [flags]                            修复方案 3.10
 *   syscall openat2 <dirfd> <path> [flags] [mode]                      修复方案 3.10
 * 二、在栈大小指定的线程里发出系统调用（stack 是栈的字节数，写 0 表示默认大小）
 *   thread <stack> <path> [flags]                                      C-03、W-01、W-02、修复方案 3.11
 *   threads <count> <stack> <path> [flags]                             修复方案 3.7（线程超过 64 个）、3.9
 * 三、产生大量子进程，在每个里调用 getcwd
 *   fork-getcwd <count>                                                C-06、修复方案 3.9
 * 四、用 vfork 和 posix_spawn 产生子进程
 *   vfork-fstat <path> [flags]                                         C-07
 *   spawn <file> [<arg>...]                                            C-07、修复方案 3.8
 * 五、信号
 *   sigtrap                                                            S-03
 * 六、特殊的路径和缓冲区
 *   openat-long <length> [prefix]                                      修复方案 3.5（length 写 4096、5000）
 *   openat-eof [length]                                                修复方案 3.14
 *
 * 参数的写法
 *   <dirfd>     写 cwd 表示 AT_FDCWD，或者写一个十进制的描述符编号。
 *   <flags> 等  写十进制、0 开头的八进制、0x 开头的十六进制，或者写名字（如 O_RDONLY、AT_SYMLINK_NOFOLLOW），
 *               多个名字用 | 连接（如 O_WRONLY|O_CREAT）；在 shell 里带 | 的参数要加引号。
 *   <path>      路径原样交给系统调用；要以 / 开头才会被 hue-init 改写。
 *   utimensat 的时间参数传空指针，即把两个时间都改成当前时间；execveat 的参数表只有路径本身。
 *   openat-long 的前缀缺省是 /tmp/；openat-eof 的前缀固定是 /tmp/，路径长度缺省是 8。
 *   execveat 成功时本程序被替换成新的程序，不会再打印结果行。
 *
 * 在本机编译和冒烟运行（x86_64 的 Linux，只需要 gcc；编译出的文件不要放进仓库）
 *   gcc -Wall -Wextra -std=c11 -pthread -o hue-test-helper tests/helper/hue-test-helper.c
 *   ./hue-test-helper --list
 *   ./hue-test-helper                              不带参数：打印用法，退出码 2
 *   ./hue-test-helper syscall newfstatat cwd /bin/sh
 *   ./hue-test-helper syscall getcwd 4096
 *   ./hue-test-helper syscall getcwd 1              没有被跟踪时：ret=-1 errno=ERANGE
 *   ./hue-test-helper thread 32768 /bin/sh          栈为 32 KiB 的线程
 *   ./hue-test-helper threads 100 32768 /bin/sh
 *   ./hue-test-helper fork-getcwd 100
 *   ./hue-test-helper vfork-fstat /bin/sh
 *   ./hue-test-helper spawn /bin/echo hello
 *   ./hue-test-helper sigtrap                       没有被跟踪时进程被 SIGTRAP 结束，不打印那一行
 *   ./hue-test-helper openat-long 4096
 *   ./hue-test-helper openat-eof                    没有被跟踪时：ret=-1 errno=EFAULT
 *   正式的 aarch64 版本要在构建机上用 SDK 编译并用用户证书签名，与镜像放在一起。
 *
 * 编译说明
 *   - 只用 C 库和 pthread。系统调用编号取自 <sys/syscall.h> 的 SYS_ 宏；aarch64 上新一些的系统调用在旧的
 *     musl 头文件里可能没有这些宏，下面按 aarch64 的编号（与 Linux 的 asm-generic 相同）兜底。x86_64 本机的
 *     glibc 头文件都有这些宏，不走兜底。
 *   - pthread 能接受的最小栈大小由 C 库决定（glibc 是 16 KiB）。如果目标平台的 C 库不接受 32 KiB，
 *     thread 和 threads 会打印一行 errno=EINVAL 的结果并以退出码 1 结束，这时要另外想办法建小栈线程。
 */
#define _GNU_SOURCE 1

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---- 系统调用编号：aarch64 的编号兜底 ---- */
#ifndef SYS_renameat2
#define SYS_renameat2 276
#endif
#ifndef SYS_execveat
#define SYS_execveat 281
#endif
#ifndef SYS_openat2
#define SYS_openat2 437
#endif
#ifndef SYS_faccessat2
#define SYS_faccessat2 439
#endif
#ifndef SYS_fchmodat2
#define SYS_fchmodat2 452
#endif
#ifndef SYS_newfstatat
#ifdef SYS_fstatat
#define SYS_newfstatat SYS_fstatat
#else
#define SYS_newfstatat 79
#endif
#endif

/* 名字表里可能在旧头文件里缺少的常量：按 asm-generic 的取值兜底 */
#ifndef O_PATH
#define O_PATH 010000000
#endif
#ifndef AT_SYMLINK_NOFOLLOW
#define AT_SYMLINK_NOFOLLOW 0x100
#endif
#ifndef AT_EACCESS
#define AT_EACCESS 0x200
#endif
#ifndef AT_REMOVEDIR
#define AT_REMOVEDIR 0x200
#endif
#ifndef AT_EMPTY_PATH
#define AT_EMPTY_PATH 0x1000
#endif
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE 1
#define RENAME_EXCHANGE 2
#define RENAME_WHITEOUT 4
#endif

/* openat2 的参数结构，与内核的 struct hue_open_how 布局相同 */
struct hue_open_how {
  uint64_t flags;
  uint64_t mode;
  uint64_t resolve;
};

/* ---- 输出 ---- */

static const char *errno_name(int e) {
  static char num[16];
  switch (e) {
    case 0: return "0";
    case EPERM: return "EPERM";
    case ENOENT: return "ENOENT";
    case ESRCH: return "ESRCH";
    case EINTR: return "EINTR";
    case EIO: return "EIO";
    case ENXIO: return "ENXIO";
    case EBADF: return "EBADF";
    case EAGAIN: return "EAGAIN";
    case ENOMEM: return "ENOMEM";
    case EACCES: return "EACCES";
    case EFAULT: return "EFAULT";
    case EBUSY: return "EBUSY";
    case EEXIST: return "EEXIST";
    case EXDEV: return "EXDEV";
    case ENODEV: return "ENODEV";
    case ENOTDIR: return "ENOTDIR";
    case EISDIR: return "EISDIR";
    case EINVAL: return "EINVAL";
    case ENFILE: return "ENFILE";
    case EMFILE: return "EMFILE";
    case ETXTBSY: return "ETXTBSY";
    case EFBIG: return "EFBIG";
    case ENOSPC: return "ENOSPC";
    case EROFS: return "EROFS";
    case EMLINK: return "EMLINK";
    case ENAMETOOLONG: return "ENAMETOOLONG";
    case ENOSYS: return "ENOSYS";
    case ENOTEMPTY: return "ENOTEMPTY";
    case ELOOP: return "ELOOP";
    case ENOTSUP: return "ENOTSUP";
    case EOVERFLOW: return "EOVERFLOW";
    case ERANGE: return "ERANGE";
    default: break;
  }
  snprintf(num, sizeof(num), "%d", e);
  return num;
}

/* 打印一行（不带换行符的格式串），一次 write 写出 */
static void emit(const char *fmt, ...) {
  char buf[8192];
  va_list ap;
  int n;
  va_start(ap, fmt);
  n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if ((size_t)n > sizeof(buf) - 2) n = (int)sizeof(buf) - 2;
  buf[n++] = '\n';
  ssize_t w = write(1, buf, (size_t)n);
  (void)w;
}

/* 结果行：<name> <scname> ret=<ret> errno=<err 的名字>[ extra] */
static void emit_result(const char *name, const char *scname, long ret, int err, const char *extra) {
  emit("%s %s ret=%ld errno=%s%s%s", name, scname, ret, errno_name(err),
       extra && *extra ? " " : "", extra ? extra : "");
}

static void stat_extra(const struct stat *st, char *out, size_t outsz) {
  snprintf(out, outsz, "dev=%llu ino=%llu mode=%o size=%lld",
           (unsigned long long)st->st_dev, (unsigned long long)st->st_ino,
           (unsigned)st->st_mode, (long long)st->st_size);
}

/* 子进程的结束方式写成补充字段 */
static void child_extra(int status, char *out, size_t outsz) {
  if (WIFEXITED(status)) snprintf(out, outsz, "child_exit=%d", WEXITSTATUS(status));
  else if (WIFSIGNALED(status)) snprintf(out, outsz, "child_sig=%d", WTERMSIG(status));
  else snprintf(out, outsz, "child_status=%d", status);
}

static int child_ok(int status) { return WIFEXITED(status) && WEXITSTATUS(status) == 0; }

static int usage_error(const char *msg) {
  fprintf(stderr, "hue-test-helper: %s（运行 --list 查看用法）\n", msg);
  return 2;
}

/* ---- 系统调用 ---- */

/* 发出原始系统调用，返回内核的返回值；出错时返回 -1，并把 errno 的编号写进 *err。
 * C 库的 syscall() 出错时返回 -errno（musl）或者返回 -1 并设置 errno（glibc），两种写法都在这里统一。 */
static long sc(int *err, long nr, long a0, long a1, long a2, long a3, long a4, long a5) {
  errno = 0;
  long r = syscall(nr, a0, a1, a2, a3, a4, a5);
  if (r < 0 && r >= -4095) {
    *err = (r == -1 && errno != 0) ? errno : (int)-r;
    return -1;
  }
  *err = 0;
  return r;
}

/* ---- 参数解析 ---- */

struct flag_name { const char *name; long value; };

static const struct flag_name g_flags[] = {
  {"O_RDONLY", O_RDONLY}, {"O_WRONLY", O_WRONLY}, {"O_RDWR", O_RDWR},
  {"O_CREAT", O_CREAT}, {"O_EXCL", O_EXCL}, {"O_TRUNC", O_TRUNC}, {"O_APPEND", O_APPEND},
  {"O_NONBLOCK", O_NONBLOCK}, {"O_DIRECTORY", O_DIRECTORY}, {"O_NOFOLLOW", O_NOFOLLOW},
  {"O_CLOEXEC", O_CLOEXEC}, {"O_PATH", O_PATH},
  {"AT_FDCWD", AT_FDCWD}, {"AT_SYMLINK_NOFOLLOW", AT_SYMLINK_NOFOLLOW}, {"AT_EACCESS", AT_EACCESS},
  {"AT_EMPTY_PATH", AT_EMPTY_PATH}, {"AT_REMOVEDIR", AT_REMOVEDIR},
  {"F_OK", F_OK}, {"R_OK", R_OK}, {"W_OK", W_OK}, {"X_OK", X_OK},
  {"S_IFREG", S_IFREG}, {"S_IFDIR", S_IFDIR}, {"S_IFIFO", S_IFIFO}, {"S_IFCHR", S_IFCHR},
  {"S_IRWXU", S_IRWXU}, {"S_IRUSR", S_IRUSR}, {"S_IWUSR", S_IWUSR}, {"S_IXUSR", S_IXUSR},
  {"S_IRWXG", S_IRWXG}, {"S_IRWXO", S_IRWXO},
  {"RENAME_NOREPLACE", RENAME_NOREPLACE}, {"RENAME_EXCHANGE", RENAME_EXCHANGE},
  {"RENAME_WHITEOUT", RENAME_WHITEOUT},
};

/* 解析一个整数参数。参数可以由 | 分成几段，每一段是一个数字（十进制、0 开头的八进制、0x 开头的十六进制）
 * 或者名字表里的名字，各段的值按位或起来 */
static int parse_int(const char *s, long *out) {
  long acc = 0;
  const char *p = s;
  if (*p == '\0') return -1;
  while (*p) {
    const char *bar = strchr(p, '|');
    size_t len = bar ? (size_t)(bar - p) : strlen(p);
    if (len == 0 || len >= 64) return -1;
    char seg[64];
    memcpy(seg, p, len);
    seg[len] = '\0';

    char *end;
    errno = 0;
    long long v = strtoll(seg, &end, 0);
    if (errno == 0 && end != seg && *end == '\0') {
      acc |= (long)v;
    } else {
      size_t i;
      int found = 0;
      for (i = 0; i < sizeof(g_flags) / sizeof(g_flags[0]); i++) {
        if (strcmp(g_flags[i].name, seg) == 0) {
          acc |= g_flags[i].value;
          found = 1;
          break;
        }
      }
      if (!found) return -1;
    }
    p += len;
    if (bar) p++;
  }
  *out = acc;
  return 0;
}

/* dirfd：cwd 表示 AT_FDCWD，否则是一个编号 */
static int parse_dirfd(const char *s, long *out) {
  if (strcmp(s, "cwd") == 0) {
    *out = AT_FDCWD;
    return 0;
  }
  return parse_int(s, out);
}

/* ---- 一、发出指定的系统调用 ---- */

/* sig 里每个字符对应一个参数：p 路径，d 目录描述符，i 整数；小写是必填，大写是可选 */
struct sc_def {
  const char *name;
  long nr;
  const char *sig;
  const char *args;
  const char *cases;
};

static const struct sc_def g_syscalls[] = {
  {"openat",      SYS_openat,      "dpII",   "<dirfd> <path> [flags] [mode]",                 "Y-01 同类"},
  {"newfstatat",  SYS_newfstatat,  "dpI",    "<dirfd> <path> [flags]",                        "C-03、C-07、W-01、W-02、W-03 同类"},
  {"getcwd",      SYS_getcwd,      "i",      "<size>",                                        "G-16（size 写 1）、G-17、G-18"},
  {"chdir",       SYS_chdir,       "p",      "<path>",                                        "G-11 到 G-15 同类"},
  {"mkdirat",     SYS_mkdirat,     "dpi",    "<dirfd> <path> <mode>",                         "Y-05"},
  {"unlinkat",    SYS_unlinkat,    "dpI",    "<dirfd> <path> [flags]",                        "Y-05"},
  {"readlinkat",  SYS_readlinkat,  "dp",     "<dirfd> <path>",                                "Y-05"},
  {"faccessat",   SYS_faccessat,   "dpiI",   "<dirfd> <path> <mode> [flags]",                 "Y-05"},
  {"renameat",    SYS_renameat,    "dpdp",   "<olddir> <oldpath> <newdir> <newpath>",     "Y-03、修复方案 3.10"},
  {"renameat2",   SYS_renameat2,   "dpdpI",  "<olddir> <oldpath> <newdir> <newpath> [flags]", "修复方案 3.10"},
  {"symlinkat",   SYS_symlinkat,   "pdp",    "<target> <newdir> <newpath>",                 "Y-04、修复方案 3.10"},
  {"linkat",      SYS_linkat,      "dpdpI",  "<olddir> <oldpath> <newdir> <newpath> [flags]", "修复方案 3.10"},
  {"truncate",    SYS_truncate,    "pi",     "<path> <length>",                               "Y-07、修复方案 3.10"},
  {"fchmodat",    SYS_fchmodat,    "dpi",    "<dirfd> <path> <mode>",                         "Y-06、修复方案 3.10"},
  {"fchmodat2",   SYS_fchmodat2,   "dpiI",   "<dirfd> <path> <mode> [flags]",                 "修复方案 3.10"},
  {"faccessat2",  SYS_faccessat2,  "dpiI",   "<dirfd> <path> <mode> [flags]",                 "修复方案 3.10"},
  {"fchownat",    SYS_fchownat,    "dpiiI",  "<dirfd> <path> <uid> <gid> [flags]",           "修复方案 3.10"},
  {"utimensat",   SYS_utimensat,   "dp",     "<dirfd> <path>",              "修复方案 3.10"},
  {"mknodat",     SYS_mknodat,     "dpiI",   "<dirfd> <path> <mode> [dev]",                   "修复方案 3.10"},
  {"execveat",    SYS_execveat,    "dpI",    "<dirfd> <path> [flags]",                        "修复方案 3.10"},
  {"openat2",     SYS_openat2,     "dpII",   "<dirfd> <path> [flags] [mode]",                 "修复方案 3.10"},
};

static const struct sc_def *find_syscall(const char *name) {
  size_t i;
  for (i = 0; i < sizeof(g_syscalls) / sizeof(g_syscalls[0]); i++) {
    if (strcmp(g_syscalls[i].name, name) == 0) return &g_syscalls[i];
  }
  return NULL;
}

static int run_syscall(const struct sc_def *d, int argc, char **argv) {
  size_t nsig = strlen(d->sig);
  size_t required = 0;
  size_t i;
  while (required < nsig && d->sig[required] >= 'a' && d->sig[required] <= 'z') required++;
  if ((size_t)argc < required || (size_t)argc > nsig) {
    fprintf(stderr, "hue-test-helper: syscall %s 的参数是 %s（运行 --list 查看用法）\n", d->name, d->args);
    return 2;
  }

  long a[6] = {0, 0, 0, 0, 0, 0};
  for (i = 0; i < (size_t)argc; i++) {
    int rc;
    switch (d->sig[i]) {
      case 'p': case 'P': a[i] = (long)(intptr_t)argv[i]; rc = 0; break;
      case 'd': case 'D': rc = parse_dirfd(argv[i], &a[i]); break;
      default: rc = parse_int(argv[i], &a[i]); break;
    }
    if (rc != 0) return usage_error("参数不是数字，也不是名字表里的名字");
  }

  char *buf = NULL;
  size_t buf_size = 0;
  struct stat st;
  struct hue_open_how how;
  char *exec_argv[2];
  if (d->nr == SYS_getcwd) {
    if (a[0] < 1 || a[0] > 1048576) return usage_error("getcwd 的 size 要在 1 到 1048576 之间");
    buf_size = (size_t)a[0];
    buf = calloc(1, buf_size);
    if (!buf) return usage_error("内存不够");
    a[0] = (long)(intptr_t)buf;
    a[1] = (long)buf_size;
  } else if (d->nr == SYS_readlinkat) {
    buf_size = 4096;
    buf = calloc(1, buf_size);
    if (!buf) return usage_error("内存不够");
    a[2] = (long)(intptr_t)buf;
    a[3] = (long)buf_size;
  } else if (d->nr == SYS_newfstatat) {
    memset(&st, 0, sizeof(st));
    a[2] = (long)(intptr_t)&st;
  } else if (d->nr == SYS_openat2) {
    memset(&how, 0, sizeof(how));
    how.flags = (uint64_t)a[2];
    how.mode = (uint64_t)a[3];
    a[2] = (long)(intptr_t)&how;
    a[3] = (long)sizeof(how);
  } else if (d->nr == SYS_execveat) {
    exec_argv[0] = (char *)(intptr_t)a[1];
    exec_argv[1] = NULL;
    a[2] = (long)(intptr_t)exec_argv;
    a[3] = (long)(intptr_t)environ;
  }

  int err = 0;
  long r = sc(&err, d->nr, a[0], a[1], a[2], a[3], a[4], a[5]);

  char extra[8192];
  extra[0] = '\0';
  if (err == 0) {
    if (d->nr == SYS_getcwd) {
      snprintf(extra, sizeof(extra), "path=%s", buf);
    } else if (d->nr == SYS_readlinkat) {
      if (r >= 0 && r < (long)buf_size) buf[r] = '\0';
      snprintf(extra, sizeof(extra), "target=%s", buf);
    } else if (d->nr == SYS_newfstatat) {
      stat_extra(&st, extra, sizeof(extra));
    } else if (d->nr == SYS_openat || d->nr == SYS_openat2) {
      struct stat fst;
      int ferr = 0;
      long fr = sc(&ferr, SYS_fstat, r, (long)(intptr_t)&fst, 0, 0, 0, 0);
      if (fr == 0) {
        char se[256];
        stat_extra(&fst, se, sizeof(se));
        snprintf(extra, sizeof(extra), "fd=%ld %s", r, se);
      } else {
        snprintf(extra, sizeof(extra), "fd=%ld", r);
      }
      close((int)r);
    }
  }
  emit_result("syscall", d->name, r, err, extra);
  free(buf);
  return 0;
}

/* ---- 二、在栈大小指定的线程里发出系统调用 ---- */

#define CANARY_SIZE 32768

static unsigned char g_canary_static[CANARY_SIZE];
static atomic_int g_done;
static atomic_int g_release;

struct thread_arg {
  const char *path;
  long flags;
  long ret;
  int err;
  struct stat st;
};

/* 线程里对 path 调用 newfstatat；发完系统调用后等主线程放行再退出，这期间所有线程同时存在 */
static void *thread_fn(void *p) {
  struct thread_arg *a = p;
  memset(&a->st, 0, sizeof(a->st));
  a->ret = sc(&a->err, SYS_newfstatat, AT_FDCWD, (long)(intptr_t)a->path,
              (long)(intptr_t)&a->st, a->flags, 0, 0);
  atomic_fetch_add(&g_done, 1);
  while (!atomic_load(&g_release)) sched_yield();
  return NULL;
}

static unsigned char canary_byte(size_t i) { return (unsigned char)(i * 7 + 1); }

static void canary_fill(unsigned char *p, size_t n) {
  size_t i;
  for (i = 0; i < n; i++) p[i] = canary_byte(i);
}

static int canary_check(const unsigned char *p, size_t n) {
  size_t i;
  for (i = 0; i < n; i++) {
    if (p[i] != canary_byte(i)) return 0;
  }
  return 1;
}

/* 建 count 个栈大小为 stack 的线程（stack 为 0 表示默认大小），每个线程里对 path 调用 newfstatat。
 * 结束后检查三块做了记号的内存（静态区、堆、主线程的栈）有没有被改写。 */
static int run_threads(const char *name, long count, long stack, const char *path, long flags) {
  if (count < 1 || count > 4096) return usage_error("线程数要在 1 到 4096 之间");
  if (stack < 0) return usage_error("栈的大小不能是负数");

  unsigned char stack_canary[CANARY_SIZE];
  unsigned char *heap_canary = malloc(CANARY_SIZE);
  struct thread_arg *args = calloc((size_t)count, sizeof(*args));
  pthread_t *tids = calloc((size_t)count, sizeof(*tids));
  if (!heap_canary || !args || !tids) {
    fprintf(stderr, "hue-test-helper: 内存不够\n");
    free(heap_canary); free(args); free(tids);
    return 1;
  }
  canary_fill(g_canary_static, CANARY_SIZE);
  canary_fill(heap_canary, CANARY_SIZE);
  canary_fill(stack_canary, CANARY_SIZE);

  pthread_attr_t attr;
  int rc = pthread_attr_init(&attr);
  if (rc != 0) {
    emit_result(name, "pthread_attr_init", -1, rc, NULL);
    free(heap_canary); free(args); free(tids);
    return 1;
  }
  if (stack > 0) {
    rc = pthread_attr_setstacksize(&attr, (size_t)stack);
    if (rc != 0) {
      char extra[64];
      snprintf(extra, sizeof(extra), "stack=%ld", stack);
      emit_result(name, "pthread_attr_setstacksize", -1, rc, extra);
      free(heap_canary); free(args); free(tids);
      return 1;
    }
  }

  atomic_store(&g_done, 0);
  atomic_store(&g_release, 0);
  long created = 0;
  long i;
  for (i = 0; i < count; i++) {
    args[i].path = path;
    args[i].flags = flags;
    rc = pthread_create(&tids[i], &attr, thread_fn, &args[i]);
    if (rc != 0) {
      char extra[64];
      snprintf(extra, sizeof(extra), "index=%ld", i);
      emit_result(name, "pthread_create", -1, rc, extra);
      break;
    }
    created++;
  }
  while (atomic_load(&g_done) < created) sched_yield();
  atomic_store(&g_release, 1);
  for (i = 0; i < created; i++) pthread_join(tids[i], NULL);
  pthread_attr_destroy(&attr);

  for (i = 0; i < created; i++) {
    char nm[64];
    char extra[512];
    if (count == 1) snprintf(nm, sizeof(nm), "%s", name);
    else snprintf(nm, sizeof(nm), "%s[%ld]", name, i);
    extra[0] = '\0';
    if (args[i].err == 0) stat_extra(&args[i].st, extra, sizeof(extra));
    emit_result(nm, "newfstatat", args[i].ret, args[i].err, extra);
  }

  int cs = canary_check(g_canary_static, CANARY_SIZE);
  int ch = canary_check(heap_canary, CANARY_SIZE);
  int ck = canary_check(stack_canary, CANARY_SIZE);
  emit("%s canary static=%s heap=%s stack=%s", name, cs ? "ok" : "broken",
       ch ? "ok" : "broken", ck ? "ok" : "broken");
  free(heap_canary);
  free(args);
  free(tids);
  return (created == count && cs && ch && ck) ? 0 : 1;
}

/* ---- 三、产生大量子进程，在每个里调用 getcwd ---- */

/* 先产生 count 个子进程，它们都等主进程放行；放行后每个子进程调用 getcwd 并打印一行，这样 count 个进程
 * 调用 getcwd 时同时存在 */
static int run_fork_getcwd(long count) {
  if (count < 1 || count > 4096) return usage_error("进程数要在 1 到 4096 之间");
  int fds[2];
  if (pipe(fds) != 0) {
    emit_result("fork-getcwd", "pipe", -1, errno, NULL);
    return 1;
  }
  pid_t *pids = calloc((size_t)count, sizeof(*pids));
  if (!pids) {
    fprintf(stderr, "hue-test-helper: 内存不够\n");
    return 1;
  }
  long created = 0;
  long i;
  for (i = 0; i < count; i++) {
    pid_t pid = fork();
    if (pid == 0) {
      char c;
      ssize_t n;
      close(fds[1]);
      do {
        n = read(fds[0], &c, 1);
      } while (n < 0 && errno == EINTR);
      close(fds[0]);
      if (n != 1) _exit(2);
      char buf[4096];
      int err = 0;
      memset(buf, 0, sizeof(buf));
      long r = sc(&err, SYS_getcwd, (long)(intptr_t)buf, (long)sizeof(buf), 0, 0, 0, 0);
      char nm[64];
      char extra[4200];
      snprintf(nm, sizeof(nm), "fork-getcwd[%ld]", i);
      extra[0] = '\0';
      if (err == 0) snprintf(extra, sizeof(extra), "path=%s", buf);
      emit_result(nm, "getcwd", r, err, extra);
      _exit(err ? 1 : 0);
    }
    if (pid < 0) {
      char extra[64];
      snprintf(extra, sizeof(extra), "index=%ld", i);
      emit_result("fork-getcwd", "fork", -1, errno, extra);
      break;
    }
    pids[created++] = pid;
  }
  close(fds[0]);
  static char release[4096];
  memset(release, 'x', sizeof(release));
  size_t off = 0;
  while (off < (size_t)created) {
    ssize_t n = write(fds[1], release + off, (size_t)created - off);
    if (n < 0) {
      if (errno == EINTR) continue;
      break;
    }
    off += (size_t)n;
  }
  close(fds[1]);

  int failed = 0;
  for (i = 0; i < created; i++) {
    int status = 0;
    if (waitpid(pids[i], &status, 0) < 0) {
      failed++;
      continue;
    }
    if (!child_ok(status)) failed++;
  }
  free(pids);
  emit("fork-getcwd children=%ld failed=%d", created, failed);
  return (created == count && failed == 0) ? 0 : 1;
}

/* ---- 四、用 vfork 和 posix_spawn 产生子进程 ---- */

static struct stat g_vf_st;
static long g_vf_ret;
static int g_vf_err;

/* 用 vfork 产生子进程，子进程对 path 调用 newfstatat 后退出；结果由主进程在子进程结束后打印 */
static int run_vfork_fstat(const char *path, long flags) {
  pid_t pid = vfork();
  if (pid == 0) {
    g_vf_ret = sc(&g_vf_err, SYS_newfstatat, AT_FDCWD, (long)(intptr_t)path,
                  (long)(intptr_t)&g_vf_st, flags, 0, 0);
    _exit(0);
  }
  if (pid < 0) {
    emit_result("vfork-fstat", "vfork", -1, errno, NULL);
    return 1;
  }
  int status = 0;
  if (waitpid(pid, &status, 0) < 0) {
    emit_result("vfork-fstat", "waitpid", -1, errno, NULL);
    return 1;
  }
  char extra[512];
  child_extra(status, extra, sizeof(extra));
  if (g_vf_err == 0) {
    char se[256];
    stat_extra(&g_vf_st, se, sizeof(se));
    snprintf(extra + strlen(extra), sizeof(extra) - strlen(extra), " %s", se);
  }
  emit_result("vfork-fstat", "newfstatat", g_vf_ret, g_vf_err, extra);
  return child_ok(status) ? 0 : 1;
}

/* 用 posix_spawn 运行 file（argv[0] 是 file，后面是参数），等它结束后打印一行 */
static int run_spawn(int argc, char **argv) {
  char **cargv = calloc((size_t)argc + 1, sizeof(*cargv));
  if (!cargv) {
    fprintf(stderr, "hue-test-helper: 内存不够\n");
    return 1;
  }
  int i;
  for (i = 0; i < argc; i++) cargv[i] = argv[i];
  cargv[argc] = NULL;

  pid_t pid = -1;
  int r = posix_spawn(&pid, argv[0], NULL, NULL, cargv, environ);
  if (r != 0) {
    emit_result("spawn", "posix_spawn", -1, r, NULL);
    free(cargv);
    return 1;
  }
  int status = 0;
  if (waitpid(pid, &status, 0) < 0) {
    emit_result("spawn", "waitpid", -1, errno, NULL);
    free(cargv);
    return 1;
  }
  char extra[128];
  child_extra(status, extra, sizeof(extra));
  emit_result("spawn", "posix_spawn", 0, 0, extra);
  free(cargv);
  return child_ok(status) ? 0 : 1;
}

/* ---- 五、信号 ---- */

/* 给自己发 SIGTRAP，然后打印一行并退出。没有被跟踪时进程在这里被 SIGTRAP 结束，那一行不会打印。 */
static int run_sigtrap(void) {
  int err = 0;
  long r = sc(&err, SYS_kill, (long)getpid(), SIGTRAP, 0, 0, 0, 0);
  emit_result("sigtrap", "kill", r, err, "survived");
  return 0;
}

/* ---- 六、特殊的路径和缓冲区 ---- */

/* 发出 openat，路径的长度（不含结尾的空字符）正好是 length：前缀之后是每 200 个一组的 a，组之间用 / 隔开 */
static int run_openat_long(long length, const char *prefix) {
  if (length < 1 || length > 65536) return usage_error("路径长度要在 1 到 65536 之间");
  size_t plen = strlen(prefix);
  if (plen >= (size_t)length) return usage_error("前缀要比路径长度短");
  char *p = malloc((size_t)length + 1);
  if (!p) {
    fprintf(stderr, "hue-test-helper: 内存不够\n");
    return 1;
  }
  memcpy(p, prefix, plen);
  size_t i;
  for (i = plen; i < (size_t)length; i++) {
    p[i] = ((i - plen) % 201 == 200) ? '/' : 'a';
  }
  p[length] = '\0';

  int err = 0;
  long r = sc(&err, SYS_openat, AT_FDCWD, (long)(intptr_t)p, O_RDONLY, 0, 0, 0);
  char extra[64];
  snprintf(extra, sizeof(extra), "len=%ld", length);
  emit_result("openat-long", "openat", r, err, extra);
  free(p);
  return 0;
}

/* 把一个没有结尾空字符的路径放在一页的末尾，下一页不映射，用它发出 openat。
 * 路径的长度是 length（至少 8 个字节）：前缀之后都是 a。 */
static int run_openat_eof(long length, const char *prefix) {
  long ps = sysconf(_SC_PAGESIZE);
  if (ps < 1) ps = 4096;
  if (length < 8 || length > ps) return usage_error("路径长度要在 8 到一页的字节数之间");
  size_t plen = strlen(prefix);
  if (plen >= (size_t)length) return usage_error("前缀要比路径长度短");

  char *base = mmap(NULL, (size_t)ps * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (base == MAP_FAILED) {
    emit_result("openat-eof", "mmap", -1, errno, NULL);
    return 1;
  }
  if (munmap(base + ps, (size_t)ps) != 0) {
    emit_result("openat-eof", "munmap", -1, errno, NULL);
    munmap(base, (size_t)ps * 2);
    return 1;
  }
  char *p = base + ps - length;
  memcpy(p, prefix, plen);
  long i;
  for (i = (long)plen; i < length; i++) p[i] = 'a';

  int err = 0;
  long r = sc(&err, SYS_openat, AT_FDCWD, (long)(intptr_t)p, O_RDONLY, 0, 0, 0);
  char extra[64];
  snprintf(extra, sizeof(extra), "len=%ld", length);
  emit_result("openat-eof", "openat", r, err, extra);
  munmap(base, (size_t)ps);
  return 0;
}

/* ---- 用法和清单 ---- */

/* 打印全部子命令。文件开头的注释里有一份相同的清单，改动这里时也要改那里。 */
static void row(FILE *out, const char *usage, const char *cases) {
  fprintf(out, "  %-66s %s\n", usage, cases);
}

static void print_list(FILE *out) {
  size_t i;
  char usage[128];
  fputs("用法：hue-test-helper <子命令> [参数...]\n", out);
  fputs("一、发出指定的系统调用：syscall <名字> <参数...>（路径由参数给出）\n", out);
  for (i = 0; i < sizeof(g_syscalls) / sizeof(g_syscalls[0]); i++) {
    snprintf(usage, sizeof(usage), "syscall %s %s", g_syscalls[i].name, g_syscalls[i].args);
    row(out, usage, g_syscalls[i].cases);
  }
  fputs("二、在栈大小指定的线程里发出系统调用（stack 是栈的字节数，写 0 表示默认大小）\n", out);
  row(out, "thread <stack> <path> [flags]", "C-03、W-01、W-02、修复方案 3.11");
  row(out, "threads <count> <stack> <path> [flags]", "修复方案 3.7（线程超过 64 个）、3.9");
  fputs("三、产生大量子进程，在每个里调用 getcwd\n", out);
  row(out, "fork-getcwd <count>", "C-06、修复方案 3.9");
  fputs("四、用 vfork 和 posix_spawn 产生子进程\n", out);
  row(out, "vfork-fstat <path> [flags]", "C-07");
  row(out, "spawn <file> [<arg>...]", "C-07、修复方案 3.8");
  fputs("五、信号\n", out);
  row(out, "sigtrap", "S-03");
  fputs("六、特殊的路径和缓冲区\n", out);
  row(out, "openat-long <length> [prefix]", "修复方案 3.5（length 写 4096、5000）");
  row(out, "openat-eof [length]", "修复方案 3.14");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    print_list(stderr);
    return 2;
  }
  const char *cmd = argv[1];
  long v;
  if (strcmp(cmd, "--list") == 0) {
    print_list(stdout);
    return 0;
  }
  if (strcmp(cmd, "syscall") == 0) {
    if (argc < 3) return usage_error("syscall 后面要写系统调用的名字");
    const struct sc_def *d = find_syscall(argv[2]);
    if (!d) return usage_error("不认识这个系统调用");
    return run_syscall(d, argc - 3, argv + 3);
  }
  if (strcmp(cmd, "thread") == 0 || strcmp(cmd, "threads") == 0) {
    /* threads 比 thread 多一个参数：线程数 */
    int base = (strcmp(cmd, "threads") == 0) ? 1 : 0;
    long count = 1;
    if (base && (argc < 4 || parse_int(argv[2], &count) != 0)) return usage_error("threads 的第一个参数是线程数");
    if (argc < 4 + base || parse_int(argv[2 + base], &v) != 0) {
      return usage_error("栈的大小没有写对");
    }
    long flags = 0;
    if (argc > 4 + base && parse_int(argv[4 + base], &flags) != 0) return usage_error("flags 没有写对");
    if (argc > 5 + base) return usage_error("参数过多");
    return run_threads(cmd, count, v, argv[3 + base], flags);
  }
  if (strcmp(cmd, "fork-getcwd") == 0) {
    if (argc < 3 || parse_int(argv[2], &v) != 0) return usage_error("fork-getcwd 的参数是进程数");
    return run_fork_getcwd(v);
  }
  if (strcmp(cmd, "vfork-fstat") == 0) {
    if (argc < 3) return usage_error("vfork-fstat 的参数是路径");
    long flags = 0;
    if (argc > 3 && parse_int(argv[3], &flags) != 0) return usage_error("flags 没有写对");
    if (argc > 4) return usage_error("参数过多");
    return run_vfork_fstat(argv[2], flags);
  }
  if (strcmp(cmd, "spawn") == 0) {
    if (argc < 3) return usage_error("spawn 的参数是要运行的程序");
    return run_spawn(argc - 2, argv + 2);
  }
  if (strcmp(cmd, "sigtrap") == 0) {
    if (argc != 2) return usage_error("sigtrap 不带参数");
    return run_sigtrap();
  }
  if (strcmp(cmd, "openat-long") == 0) {
    if (argc < 3 || parse_int(argv[2], &v) != 0) return usage_error("openat-long 的参数是路径长度");
    if (argc > 4) return usage_error("参数过多");
    return run_openat_long(v, argc > 3 ? argv[3] : "/tmp/");
  }
  if (strcmp(cmd, "openat-eof") == 0) {
    v = 8;
    if (argc > 3) return usage_error("参数过多");
    if (argc > 2 && parse_int(argv[2], &v) != 0) return usage_error("openat-eof 的参数是路径长度");
    return run_openat_eof(v, "/tmp/");
  }
  return usage_error("不认识这个子命令");
}
