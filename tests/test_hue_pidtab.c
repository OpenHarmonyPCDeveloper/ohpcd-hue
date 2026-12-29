/* runtime/hue_pidtab.c 的宿主侧单元测试：按进程号记录被跟踪线程状态的表（修复方案 3.9）。
 *
 * 用例编号用 PT-xx，运行位置是 scripts/test_host.sh；预期结果按 runtime/hue_pidtab.c 的现行代码写成。
 *   PT-01  插入并查找 1 到 1000 个进程号
 *   PT-02  表满扩大一倍前后，已有各项的查找结果一致
 *   PT-03  清掉 1 到 1000 个进程号
 *   PT-04  清掉之后同一个进程号可以重新插入，新的一项是初始状态
 *   PT-05  翻转状态：新的一项第一次按进入处理，之后进入和返回轮换；各项互相独立
 *   PT-06  getcwd 的缓冲区地址：取走之后清为 0，项本身还在
 *   PT-07  不大于 0 的进程号不插入
 *   PT-08  交替插入和清掉：清掉一项不影响其他项
 *   PT-09  释放之后再建表
 */
#include <stdio.h>
#include <string.h>
#include "../runtime/hue_pidtab.h"

/* 每个用例的核对结果：有几个输入，其中几个不符合 */
static struct { const char *id; int inputs; int bad; } cases[32];
static int ncases = 0;

static void record_result(const char *id, int ok) {
  int c = -1;
  for (int i = 0; i < ncases; i++) if (strcmp(cases[i].id, id) == 0) c = i;
  if (c < 0) { c = ncases++; cases[c].id = id; }
  cases[c].inputs++;
  if (!ok) cases[c].bad++;
}

/* hue_init.c 里翻转表的用法：返回这一项的 entering，并把它翻转 */
static int toggle(struct hue_pid_entry *e) {
  int r = e->entering;
  e->entering = !r;
  return r;
}

/* PT-01、PT-02、PT-04、PT-06 共用：一项是不是给定的状态 */
static int entry_is(const struct hue_pid_entry *e, pid_t pid, unsigned long cwd_buf, int entering) {
  return e && e->pid == pid && e->cwd_buf == cwd_buf && e->entering == entering;
}

static void case_pt_01(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  for (pid_t pid = 1; pid <= 1000; pid++) {
    struct hue_pid_entry *e = hue_pidtab_get(&t, pid);
    int ok = entry_is(e, pid, 0, 1) && hue_pidtab_find(&t, pid) == e && t.used == (size_t)pid;
    record_result("PT-01", ok);
    if (!ok) printf("不符合 PT-01：插入进程号 %d 之后查不到它，或者它的状态不是初始状态\n", pid);
  }
  hue_pidtab_free(&t);
}

static void case_pt_02(void) {
  struct hue_pidtab t;
  unsigned long buf[600];
  int entering[600];
  size_t old_count, new_count, n;
  memset(&t, 0, sizeof t);
  /* 每到一个表满的位置（64、128、256、512 项都占用时）插入下一个进程号，表就扩大一倍 */
  for (n = 64; n <= 512; n *= 2) {
    for (pid_t pid = 1; pid <= (pid_t)n; pid++) {
      struct hue_pid_entry *e = hue_pidtab_get(&t, pid);
      e->cwd_buf = (unsigned long)pid * 16;
      e->entering = (int)(pid % 2);
    }
    for (pid_t pid = 1; pid <= (pid_t)n; pid++) {
      struct hue_pid_entry *e = hue_pidtab_find(&t, pid);
      buf[pid - 1] = e->cwd_buf;
      entering[pid - 1] = e->entering;
    }
    old_count = t.count;
    struct hue_pid_entry *added = hue_pidtab_get(&t, (pid_t)n + 1);
    new_count = t.count;
    record_result("PT-02", old_count == n && new_count == n * 2 && t.used == n + 1 && entry_is(added, (pid_t)n + 1, 0, 1));
    for (pid_t pid = 1; pid <= (pid_t)n; pid++) {
      struct hue_pid_entry *e = hue_pidtab_find(&t, pid);
      int ok = e && buf[pid - 1] == e->cwd_buf && entering[pid - 1] == e->entering;
      record_result("PT-02", ok);
      if (!ok) printf("不符合 PT-02：表从 %zu 项扩大到 %zu 项之后，进程号 %d 的那一项变了\n", old_count, new_count, pid);
    }
  }
  hue_pidtab_free(&t);
}

static void case_pt_03(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  for (pid_t pid = 1; pid <= 1000; pid++) hue_pidtab_get(&t, pid);
  for (pid_t pid = 1; pid <= 1000; pid++) {
    hue_pidtab_forget(&t, pid);
    int ok = hue_pidtab_find(&t, pid) == 0 && t.used == (size_t)(1000 - pid);
    if (pid < 1000) ok = ok && hue_pidtab_find(&t, pid + 1) != 0;
    record_result("PT-03", ok);
    if (!ok) printf("不符合 PT-03：清掉进程号 %d 之后它还在表里，或者项数不对，或者别的项丢了\n", pid);
  }
  hue_pidtab_free(&t);
}

static void case_pt_04(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  for (pid_t pid = 1; pid <= 1000; pid++) {
    struct hue_pid_entry *e = hue_pidtab_get(&t, pid);
    e->cwd_buf = (unsigned long)pid;
    e->entering = 0;
  }
  for (pid_t pid = 1; pid <= 1000; pid++) {
    hue_pidtab_forget(&t, pid);
    struct hue_pid_entry *e = hue_pidtab_get(&t, pid);
    int ok = entry_is(e, pid, 0, 1) && hue_pidtab_find(&t, pid) == e && t.used == 1000;
    record_result("PT-04", ok);
    if (!ok) printf("不符合 PT-04：清掉进程号 %d 之后重新插入，得到的不是初始状态的一项\n", pid);
  }
  hue_pidtab_free(&t);
}

static void case_pt_05(void) {
  struct hue_pidtab t;
  int want[5] = {1, 0, 1, 0, 1};
  memset(&t, 0, sizeof t);
  struct hue_pid_entry *a = hue_pidtab_get(&t, 10);
  for (int i = 0; i < 5; i++) {
    int got = toggle(a);
    record_result("PT-05", got == want[i]);
    if (got != want[i]) printf("不符合 PT-05：进程号 10 的第 %d 次翻转预期按%s处理，实际按%s处理\n", i + 1, want[i] ? "进入" : "返回", got ? "进入" : "返回");
  }
  /* 先记下 getcwd 的缓冲区、还没有翻转过的进程号：第一次也按进入处理（hue_init.c 的翻转表原来对新进程号就是这样） */
  struct hue_pid_entry *b = hue_pidtab_get(&t, 20);
  b->cwd_buf = 0x1000;
  record_result("PT-05", toggle(b) == 1);
  /* 两个进程号各自翻转 */
  struct hue_pid_entry *c = hue_pidtab_get(&t, 30);
  struct hue_pid_entry *d = hue_pidtab_get(&t, 40);
  toggle(c);
  record_result("PT-05", toggle(c) == 0 && toggle(d) == 1);
  hue_pidtab_free(&t);
}

static void case_pt_06(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  struct hue_pid_entry *e = hue_pidtab_get(&t, 50);
  e->cwd_buf = 0x7fff1234;
  unsigned long taken = e->cwd_buf;
  e->cwd_buf = 0;   /* hue_init.c 的 cwd_buf_take：取走之后清为 0 */
  record_result("PT-06", taken == 0x7fff1234 && e->cwd_buf == 0 && hue_pidtab_find(&t, 50) == e);
  record_result("PT-06", e->cwd_buf == 0);
  hue_pidtab_free(&t);
}

static void case_pt_07(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  int ok = hue_pidtab_get(&t, 0) == 0 && hue_pidtab_get(&t, -1) == 0 && t.entries == 0 && t.count == 0 && t.used == 0;
  record_result("PT-07", ok);
  if (!ok) printf("不符合 PT-07：进程号 0 或 -1 被插进了表里\n");
  hue_pidtab_get(&t, 1);
  ok = hue_pidtab_get(&t, 0) == 0 && hue_pidtab_get(&t, -1) == 0 && t.used == 1;
  record_result("PT-07", ok);
  if (!ok) printf("不符合 PT-07：进程号 0 或 -1 被插进了表里\n");
  hue_pidtab_free(&t);
}

static void case_pt_08(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  for (pid_t pid = 1; pid <= 300; pid++) hue_pidtab_get(&t, pid);
  for (pid_t pid = 2; pid <= 300; pid += 2) hue_pidtab_forget(&t, pid);
  for (pid_t pid = 1; pid <= 300; pid++) {
    int present = hue_pidtab_find(&t, pid) != 0;
    record_result("PT-08", present == (pid % 2));
    if (present != (pid % 2)) printf("不符合 PT-08：清掉偶数的进程号之后，进程号 %d %s\n", pid, present ? "还在表里" : "不在表里");
  }
  for (pid_t pid = 301; pid <= 600; pid++) {
    struct hue_pid_entry *e = hue_pidtab_get(&t, pid);
    record_result("PT-08", entry_is(e, pid, 0, 1));
  }
  record_result("PT-08", t.used == 150 + 300 && hue_pidtab_find(&t, 2) == 0 && hue_pidtab_find(&t, 1) != 0);
  hue_pidtab_free(&t);
}

static void case_pt_09(void) {
  struct hue_pidtab t;
  memset(&t, 0, sizeof t);
  hue_pidtab_get(&t, 1);
  hue_pidtab_free(&t);
  record_result("PT-09", t.entries == 0 && t.count == 0 && t.used == 0 && hue_pidtab_find(&t, 1) == 0);
  struct hue_pid_entry *e = hue_pidtab_get(&t, 2);
  record_result("PT-09", entry_is(e, 2, 0, 1) && t.count == 64 && hue_pidtab_find(&t, 1) == 0);
  hue_pidtab_free(&t);
}

int main(void) {
  case_pt_01();
  case_pt_02();
  case_pt_03();
  case_pt_04();
  case_pt_05();
  case_pt_06();
  case_pt_07();
  case_pt_08();
  case_pt_09();

  int bad_cases = 0, inputs = 0;
  for (int i = 0; i < ncases; i++) {
    inputs += cases[i].inputs;
    if (cases[i].bad == 0) printf("通过   %s（%d 个输入）\n", cases[i].id, cases[i].inputs);
    else {
      bad_cases++;
      printf("不符合 %s（%d 个输入里有 %d 个不符合）\n", cases[i].id, cases[i].inputs, cases[i].bad);
    }
  }
  printf("共 %d 个用例、%d 个输入：通过 %d 个用例，不符合 %d 个用例\n",
         ncases, inputs, ncases - bad_cases, bad_cases);
  return bad_cases == 0 ? 0 : 1;
}
