/* hue_pidtab — hue-init 按进程号记录被跟踪线程状态的表。接口和用途见 hue_pidtab.h。 */
#include <stdlib.h>
#include "hue_pidtab.h"

#define HUE_PIDTAB_INITIAL 64   /* 第一次建表的项数，与原来两张表各自的项数相同 */

static struct hue_pid_entry *hue_pidtab_lookup(const struct hue_pidtab *t, pid_t pid) {
  for (size_t i = 0; i < t->used; i++) {
    if (t->entries[i].pid == pid) return &t->entries[i];
  }
  return 0;
}

struct hue_pid_entry *hue_pidtab_find(const struct hue_pidtab *t, pid_t pid) {
  if (!t->entries) return 0;
  return hue_pidtab_lookup(t, pid);
}

struct hue_pid_entry *hue_pidtab_get(struct hue_pidtab *t, pid_t pid) {
  if (pid <= 0) return 0;
  struct hue_pid_entry *e = hue_pidtab_find(t, pid);
  if (e) return e;

  if (t->used == t->count) {
    /* 建表，或者表满了扩大一倍；realloc 失败时原表不变 */
    size_t count = t->count ? t->count * 2 : HUE_PIDTAB_INITIAL;
    struct hue_pid_entry *entries = realloc(t->entries, count * sizeof(*entries));
    if (!entries) return 0;
    t->entries = entries;
    t->count = count;
  }
  e = &t->entries[t->used++];
  e->pid = pid;
  e->cwd_buf = 0;
  e->entering = 1;
  return e;
}

void hue_pidtab_forget(struct hue_pidtab *t, pid_t pid) {
  struct hue_pid_entry *e = hue_pidtab_find(t, pid);
  if (!e) return;
  *e = t->entries[t->used - 1];
  t->used--;
}

void hue_pidtab_free(struct hue_pidtab *t) {
  free(t->entries);
  t->entries = 0;
  t->count = 0;
  t->used = 0;
}
