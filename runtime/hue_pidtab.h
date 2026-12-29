/* hue_pidtab — hue-init 按进程号记录被跟踪线程状态的表（runtime/hue_pidtab.c）。
 *
 * runtime/hue_init.c 用它记住每个被跟踪的线程（waitpid 报告的进程号，线程也各有自己的号）的两样东西：
 *   cwd_buf   getcwd 进入时记下的缓冲区地址，返回停顿取走后清为 0
 *   entering  翻转状态：内核不支持 PTRACE_GET_SYSCALL_INFO 时，靠它在进入和返回之间轮换（修复方案 3.7 的退路）
 * 两张各 64 项的表合成这一张，项数不再有上限：表满了就扩大一倍；线程退出时清掉它的项（修复方案 3.9，PB-05）。
 * 这个表不依赖 ptrace，单独成为一个编译单元，本机能做单元测试（tests/test_hue_pidtab.c，由 scripts/test_host.sh 运行）。
 */
#ifndef HUE_PIDTAB_H
#define HUE_PIDTAB_H

#include <stddef.h>
#include <sys/types.h>

/* 表的一项。进程号大于 0；一项的进程号是 0 只出现在还没有用到的位置上 */
struct hue_pid_entry {
  pid_t pid;               /* 被跟踪线程的进程号 */
  unsigned long cwd_buf;   /* getcwd 进入时记下的缓冲区地址；0 表示没有 */
  int entering;            /* 下一次系统调用停顿按进入处理时是 1；新插入的一项是 1 */
};

/* 表：前 used 项是占用的，按进程号逐项比较来查找 */
struct hue_pidtab {
  struct hue_pid_entry *entries;  /* 没有建表时是空指针 */
  size_t count;                   /* 表的项数：64，或者表满之后扩大一倍得到的数 */
  size_t used;                    /* 已经占用的项数 */
};

/* 取 pid 的项；没有就插入一项（entering 是 1，cwd_buf 是 0），表满了先扩大一倍。
 * 成功时返回这一项；pid 不大于 0，或者内存不够时返回 0，表不变。 */
struct hue_pid_entry *hue_pidtab_get(struct hue_pidtab *t, pid_t pid);

/* 只查找 pid 的项，不插入；没有时返回 0 */
struct hue_pid_entry *hue_pidtab_find(const struct hue_pidtab *t, pid_t pid);

/* 清掉 pid 的项：最后一项移到它的位置上，used 减 1。没有这一项时什么也不做。 */
void hue_pidtab_forget(struct hue_pidtab *t, pid_t pid);

/* 释放表占的内存，表回到没有建的状态（之后 hue_pidtab_get 会重新建表） */
void hue_pidtab_free(struct hue_pidtab *t);

#endif
