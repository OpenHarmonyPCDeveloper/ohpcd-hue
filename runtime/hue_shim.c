/* libhueshim.so — HUE 环境一致性垫片 v1（2026-10-15）
 * 规则：G1 屏蔽 / OL overlay / T1 HOME 映射 / T2 /tmp 映射 / 其余透传
 * musl 兼容（OHOS aarch64）
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <dirent.h>
#include <limits.h>

/* ---------------- 配置 ---------------- */
static char *g_home_real = 0, *g_home_priv = 0, *g_tmp_phys = 0;
static char *g_ov_view = 0, *g_ov_lower = 0, *g_ov_upper = 0;
static char *g_deny[16]; static int g_deny_n = 0;
static int g_on = 0;
static pthread_once_t g_once = PTHREAD_ONCE_INIT;

static char *env_dup(const char *k) { const char *v = getenv(k); return (v && *v) ? strdup(v) : 0; }
static size_t pfx_len(const char *p, const char *pfx) {
  size_t l = strlen(pfx);
  if (strncmp(p, pfx, l) != 0) return 0;
  if (p[l] == '\0' || p[l] == '/') return l;
  return 0;
}
static void cfg_init(void) {
  if (!env_dup("HUE_SHIM_ON")) return;
  g_home_real = env_dup("HUE_HOME_REAL");
  g_home_priv = env_dup("HUE_HOME_PRIV");
  g_tmp_phys  = env_dup("HUE_TMP_PHYS");
  g_ov_view   = env_dup("HUE_OV_VIEW");
  g_ov_lower  = env_dup("HUE_OV_LOWER");
  g_ov_upper  = env_dup("HUE_OV_UPPER");
  char *deny = env_dup("HUE_DENY");
  if (deny) {
    char *tok = strtok(deny, ":");
    while (tok && g_deny_n < 16) { g_deny[g_deny_n++] = strdup(tok); tok = strtok(0, ":"); }
    free(deny);
  }
  if (g_home_real && g_home_priv) g_on = 1;
}
#define CFG pthread_once(&g_once, cfg_init)

/* ---------------- 真实函数 ---------------- */
static __typeof__(open)* r_open;
static __typeof__(openat)* r_openat;
static __typeof__(creat)* r_creat;
static __typeof__(mkdir)* r_mkdir; static __typeof__(mkdirat)* r_mkdirat;
static __typeof__(unlink)* r_unlink; static __typeof__(unlinkat)* r_unlinkat; static __typeof__(rmdir)* r_rmdir;
static __typeof__(rename)* r_rename;
static __typeof__(symlink)* r_symlink; static __typeof__(link)* r_link;
static __typeof__(chmod)* r_chmod; static __typeof__(chown)* r_chown; static __typeof__(lchown)* r_lchown;
static __typeof__(truncate)* r_truncate;
static __typeof__(stat)* r_stat; static __typeof__(lstat)* r_lstat; static __typeof__(faccessat)* r_faccessat;
static __typeof__(readlink)* r_readlink;
static __typeof__(opendir)* r_opendir; static __typeof__(readdir)* r_readdir;
static __typeof__(closedir)* r_closedir; static __typeof__(rewinddir)* r_rewinddir;
static __typeof__(execve)* r_execve; static __typeof__(fopen)* r_fopen;

static void resv(void **slot, const char *name) { if (!*slot) *slot = dlsym(RTLD_NEXT, name); }
#define RS(name) resv((void**)&r_##name, #name)

/* ---------------- 路径改写 ---------------- */
/* 返回：0=原样 / 1=改写 / -1=deny(EACCES) */
static int hue_map(const char *p, char *out) {
  out[0] = '\0';
  if (!g_on || !p || p[0] != '/') { if (p) snprintf(out, PATH_MAX, "%s", p); return 0; }
  for (int i = 0; i < g_deny_n; i++) if (pfx_len(p, g_deny[i])) return -1;
  if (g_tmp_phys && pfx_len(p, "/tmp") == 4) { snprintf(out, PATH_MAX, "%s%s", g_tmp_phys, p + 4); return 1; }
  size_t hl = pfx_len(p, g_home_real);
  if (hl) { snprintf(out, PATH_MAX, "%s%s", g_home_priv, p + hl); return 1; }
  snprintf(out, PATH_MAX, "%s", p);
  return 0;
}

/* ---------------- overlay ---------------- */
static int ov_under(const char *p) {
  if (!g_ov_view || !g_ov_lower || !g_ov_upper) return 0;
  return (int)pfx_len(p, g_ov_view);
}
static void ov_paths(const char *p, int vl, char *up, char *lo, char *wh) {
  const char *rel = p + vl;
  if (up) snprintf(up, PATH_MAX, "%s%s", g_ov_upper, rel);
  if (lo) snprintf(lo, PATH_MAX, "%s%s", g_ov_lower, rel);
  if (wh) {
    const char *sl = strrchr(rel, '/');
    if (sl && sl != rel) {
      char dp[PATH_MAX];
      snprintf(dp, PATH_MAX, "%.*s", (int)(sl - rel), rel);
      snprintf(wh, PATH_MAX, "%s%s/.wh.%s", g_ov_upper, dp, sl + 1);
    } else {
      snprintf(wh, PATH_MAX, "%s/.wh.%s", g_ov_upper, rel[0] == '/' ? rel + 1 : rel);
    }
  }
}
static int e_ok(const char *p) { struct stat st; return p && stat(p, &st) == 0; }
static int l_ok(const char *p) { struct stat st; return p && lstat(p, &st) == 0; }
static void mk_parents(const char *path) {
  char t[PATH_MAX]; snprintf(t, sizeof t, "%s", path);
  for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; RS(mkdir); r_mkdir ? r_mkdir(t, 0755) : mkdir(t, 0755); *q = '/'; }
}
static int copy_up(const char *lower, const char *upper) {
  struct stat st; if (stat(lower, &st) != 0) return -1;
  if (S_ISDIR(st.st_mode)) { mk_parents(upper); RS(mkdir); r_mkdir ? r_mkdir(upper, st.st_mode & 0777) : mkdir(upper, st.st_mode & 0777); return 0; }
  if (!S_ISREG(st.st_mode)) {
    char tgt[PATH_MAX]; ssize_t n = readlink(lower, tgt, sizeof tgt - 1);
    if (n > 0) { tgt[n] = 0; mk_parents(upper); unlink(upper); RS(symlink); return r_symlink ? r_symlink(tgt, upper) : symlink(tgt, upper); }
    return -1;
  }
  RS(open);
  int in = r_open ? r_open(lower, O_RDONLY, 0) : open(lower, O_RDONLY, 0);
  if (in < 0) return -1;
  mk_parents(upper);
  int out = r_open ? r_open(upper, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777) : open(upper, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
  if (out < 0) { close(in); return -1; }
  char buf[65536]; ssize_t n;
  while ((n = read(in, buf, sizeof buf)) > 0) {
    ssize_t off = 0;
    while (off < n) { ssize_t w = write(out, buf + off, n - off); if (w <= 0) { close(in); close(out); return -1; } off += w; }
  }
  close(in); close(out); return 0;
}
static int ov_read(const char *p, char *path) {
  int vl = ov_under(p); if (!vl) return 0;
  char up[PATH_MAX], lo[PATH_MAX], wh[PATH_MAX];
  ov_paths(p, vl, up, lo, wh);
  if (l_ok(wh)) return -1;
  if (l_ok(up)) { snprintf(path, PATH_MAX, "%s", up); return 1; }
  if (l_ok(lo)) { snprintf(path, PATH_MAX, "%s", lo); return 1; }
  return 0;
}
static int ov_write(const char *p, char *path) {
  int vl = ov_under(p); if (!vl) return 0;
  char up[PATH_MAX], lo[PATH_MAX];
  ov_paths(p, vl, up, lo, 0);
  if (!l_ok(up) && l_ok(lo)) { if (copy_up(lo, up) != 0) return -1; }
  snprintf(path, PATH_MAX, "%s", up);
  return 1;
}

/* ---------------- DIR 代理 ---------------- */
struct ov_ent { char name[256]; struct ov_ent *next; };
struct ov_dir { DIR *real; struct ov_ent *head, *cur; struct dirent dent; };
static struct ov_dir *g_px[64];
static pthread_mutex_t g_pmx = PTHREAD_MUTEX_INITIALIZER;
static void px_add(DIR *d, struct ov_ent *l) {
  pthread_mutex_lock(&g_pmx);
  for (int i = 0; i < 64; i++) if (!g_px[i]) {
    struct ov_dir *pd = calloc(1, sizeof *pd);
    pd->real = d; pd->head = pd->cur = l; g_px[i] = pd; break;
  }
  pthread_mutex_unlock(&g_pmx);
}
static struct ov_dir *px_get(DIR *d) {
  pthread_mutex_lock(&g_pmx);
  struct ov_dir *r = 0;
  for (int i = 0; i < 64; i++) if (g_px[i] && g_px[i]->real == d) { r = g_px[i]; break; }
  pthread_mutex_unlock(&g_pmx);
  return r;
}
static void px_del(DIR *d) {
  pthread_mutex_lock(&g_pmx);
  for (int i = 0; i < 64; i++) if (g_px[i] && g_px[i]->real == d) {
    struct ov_ent *e = g_px[i]->head;
    while (e) { struct ov_ent *n = e->next; free(e); e = n; }
    free(g_px[i]); g_px[i] = 0; break;
  }
  pthread_mutex_unlock(&g_pmx);
}

/* ---------------- 钩子 ---------------- */
int open(const char *p, int flags, ...) {
  CFG; RS(open);
  mode_t mode = 0; va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap);
  if (!g_on || !p || p[0] != '/') return r_open ? r_open(p, flags, mode) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  int wr = (flags & (O_WRONLY | O_RDWR | O_CREAT | O_TRUNC | O_APPEND)) != 0;
  if (ov_under(p)) {
    char ph[PATH_MAX];
    if (!wr) { int r = ov_read(p, ph); if (r < 0) { errno = ENOENT; return -1; } if (r == 1) return r_open(ph, flags, mode); }
    else { int r = ov_write(p, ph); if (r < 0) return -1; if (r == 1) return r_open(ph, flags, mode); }
    return r_open(p, flags, mode);
  }
  if (mr == 1 && (flags & O_CREAT)) mk_parents(mp);
  return r_open ? r_open(mp, flags, mode) : -1;
}
int openat(int dfd, const char *p, int flags, ...) {
  if (p && p[0] == '/') { mode_t m = 0; va_list ap; va_start(ap, flags); m = va_arg(ap, int); va_end(ap); return open(p, flags, m); }
  RS(openat); return r_openat ? r_openat(dfd, p, flags) : -1;
}
int creat(const char *p, mode_t mode) { return open(p, O_WRONLY | O_CREAT | O_TRUNC, mode); }

int mkdir(const char *p, mode_t mode) {
  CFG; RS(mkdir);
  if (!g_on || !p || p[0] != '/') return r_mkdir ? r_mkdir(p, mode) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r < 0) return -1; if (r == 1) { mk_parents(ph); return r_mkdir(ph, mode); } }
  if (mr == 1) mk_parents(mp);
  return r_mkdir ? r_mkdir(mp, mode) : -1;
}
int mkdirat(int dfd, const char *p, mode_t m) { if (p && p[0] == '/') return mkdir(p, m); RS(mkdirat); return r_mkdirat ? r_mkdirat(dfd, p, m) : -1; }

int unlink(const char *p) {
  CFG; RS(unlink); RS(open);
  if (!g_on || !p || p[0] != '/') return r_unlink ? r_unlink(p) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) {
    int vl = ov_under(p);
    char up[PATH_MAX], lo[PATH_MAX], wh[PATH_MAX];
    ov_paths(p, vl, up, lo, wh);
    if (!l_ok(up) && l_ok(lo)) { mk_parents(wh); int fd = r_open ? r_open(wh, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1; if (fd >= 0) { close(fd); return 0; } }
    if (l_ok(up)) return r_unlink(up);
    return r_unlink(p);
  }
  return r_unlink(mp);
}
int unlinkat(int dfd, const char *p, int fl) {
  if (p && p[0] == '/') { if (fl & AT_REMOVEDIR) return rmdir(p); return unlink(p); }
  RS(unlinkat); return r_unlinkat ? r_unlinkat(dfd, p, fl) : -1;
}
int rmdir(const char *p) {
  CFG; RS(rmdir); RS(open);
  if (!g_on || !p || p[0] != '/') return r_rmdir ? r_rmdir(p) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) {
    int vl = ov_under(p);
    char up[PATH_MAX], lo[PATH_MAX], wh[PATH_MAX];
    ov_paths(p, vl, up, lo, wh);
    if (!l_ok(up) && l_ok(lo)) { mk_parents(wh); int fd = r_open ? r_open(wh, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1; if (fd >= 0) { close(fd); return 0; } }
    if (l_ok(up)) return r_rmdir(up);
    return r_rmdir(p);
  }
  return r_rmdir(mp);
}

int rename(const char *o, const char *n) {
  CFG; RS(rename);
  if (!g_on || !o || o[0] != '/') return r_rename ? r_rename(o, n) : -1;
  char mo[PATH_MAX], mn[PATH_MAX];
  int d1 = hue_map(o, mo), d2 = hue_map(n, mn);
  if (d1 < 0 || d2 < 0) { errno = EACCES; return -1; }
  int ov_o = ov_under(o), ov_n = ov_under(n);
  if (ov_o != ov_n) { errno = EXDEV; return -1; }
  if (ov_o) {
    char uo[PATH_MAX], lo[PATH_MAX], un[PATH_MAX];
    ov_paths(o, ov_o, uo, lo, 0); ov_paths(n, ov_o, un, 0, 0);
    if (!l_ok(uo) && l_ok(lo)) { errno = EXDEV; return -1; }
    mk_parents(un);
    return r_rename(uo, un);
  }
  if (d2 == 1) mk_parents(mn);
  return r_rename(mo, mn);
}

int symlink(const char *t, const char *p) {
  CFG; RS(symlink);
  if (!g_on || !p || p[0] != '/') return r_symlink ? r_symlink(t, p) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r < 0) return -1; if (r == 1) { mk_parents(ph); return r_symlink(t, ph); } }
  if (mr == 1) mk_parents(mp);
  return r_symlink(t, mp);
}
int link(const char *o, const char *p) {
  CFG; RS(link);
  if (!g_on || !p || p[0] != '/') return r_link ? r_link(o, p) : -1;
  char mp[PATH_MAX]; int mr = hue_map(p, mp);
  if (mr < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r < 0) return -1; if (r == 1) { mk_parents(ph); return r_link(o, ph); } }
  return r_link(o, mp);
}

int chmod(const char *p, mode_t mode) {
  CFG; RS(chmod); if (!g_on || !p || p[0] != '/') return r_chmod ? r_chmod(p, mode) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r == 1) return r_chmod(ph, mode); }
  return r_chmod(mp, mode);
}
int chown(const char *p, uid_t u, gid_t g) {
  CFG; RS(chown); if (!g_on || !p || p[0] != '/') return r_chown ? r_chown(p, u, g) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r == 1) return r_chown(ph, u, g); }
  return r_chown(mp, u, g);
}
int lchown(const char *p, uid_t u, gid_t g) {
  CFG; RS(lchown); if (!g_on || !p || p[0] != '/') return r_lchown ? r_lchown(p, u, g) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r == 1) return r_lchown(ph, u, g); }
  return r_lchown(mp, u, g);
}
int truncate(const char *p, off_t len) {
  CFG; RS(truncate); if (!g_on || !p || p[0] != '/') return r_truncate ? r_truncate(p, len) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_write(p, ph); if (r == 1) return r_truncate(ph, len); }
  return r_truncate(mp, len);
}

int stat(const char *p, struct stat *st) {
  CFG; RS(stat); if (!g_on || !p || p[0] != '/') return r_stat ? r_stat(p, st) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_read(p, ph); if (r < 0) { errno = ENOENT; return -1; } if (r == 1) return r_stat(ph, st); }
  return r_stat(mp, st);
}
int lstat(const char *p, struct stat *st) {
  CFG; RS(lstat); if (!g_on || !p || p[0] != '/') return r_lstat ? r_lstat(p, st) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_read(p, ph); if (r < 0) { errno = ENOENT; return -1; } if (r == 1) return r_lstat(ph, st); }
  return r_lstat(mp, st);
}
int access(const char *p, int mode) { struct stat st; return stat(p, &st); }
int faccessat(int dfd, const char *p, int mode, int fl) {
  if (p && p[0] == '/') return stat(p, 0);
  RS(faccessat); return r_faccessat ? r_faccessat(dfd, p, mode, fl) : -1;
}
ssize_t readlink(const char *p, char *buf, size_t n) {
  CFG; RS(readlink); if (!g_on || !p || p[0] != '/') return r_readlink ? r_readlink(p, buf, n) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_read(p, ph); if (r == 1) return r_readlink(ph, buf, n); }
  return r_readlink(mp, buf, n);
}

DIR *opendir(const char *p) {
  CFG; RS(opendir); RS(readdir); RS(closedir);
  if (!g_on || !p || p[0] != '/') return r_opendir ? r_opendir(p) : 0;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return 0; }
  if (ov_under(p)) {
    char ph[PATH_MAX]; int r = ov_read(p, ph);
    if (r == 1) {
      struct stat st;
      if (stat(ph, &st) == 0 && S_ISDIR(st.st_mode)) {
        struct ov_ent *list = 0;
        char up[PATH_MAX], lo[PATH_MAX];
        ov_paths(p, ov_under(p), up, lo, 0);
        for (int pass = 0; pass < 2; pass++) {
          const char *dir = pass == 0 ? lo : up;
          DIR *d = r_opendir(dir);
          if (d) {
            struct dirent *e;
            while ((e = r_readdir ? r_readdir(d) : 0)) {
              if (e->d_name[0] == '.') continue;
              struct ov_ent *ne = calloc(1, sizeof *ne);
              snprintf(ne->name, sizeof ne->name, "%s", e->d_name);
              ne->next = list; list = ne;
            }
            r_closedir(d);
          }
        }
        /* whiteout 过滤 */
        struct ov_ent **pp = &list;
        while (*pp) {
          char whx[PATH_MAX];
          const char *rel = p + ov_under(p);
          const char *sl = strrchr(rel, '/');
          if (sl && sl != rel)
            snprintf(whx, PATH_MAX, "%s%.*s/.wh.%s", g_ov_upper, (int)(sl - rel), rel, (*pp)->name);
          else
            snprintf(whx, PATH_MAX, "%s/.wh.%s", g_ov_upper, (*pp)->name);
          if (l_ok(whx)) { struct ov_ent *del = *pp; *pp = del->next; free(del); continue; }
          pp = &(*pp)->next;
        }
        DIR *carrier = r_opendir(e_ok(up) ? up : lo);
        if (carrier) { px_add(carrier, list); return carrier; }
      }
      return r_opendir(ph);
    }
    if (r < 0) { errno = ENOENT; return 0; }
  }
  return r_opendir(mp);
}
struct dirent *readdir(DIR *d) {
  struct ov_dir *pd = px_get(d);
  if (pd) {
    if (!pd->cur) return 0;
    memset(&pd->dent, 0, sizeof pd->dent);
    snprintf(pd->dent.d_name, sizeof pd->dent.d_name, "%s", pd->cur->name);
    pd->dent.d_reclen = sizeof(struct dirent);
    pd->cur = pd->cur->next;
    return &pd->dent;
  }
  RS(readdir); return r_readdir ? r_readdir(d) : 0;
}
void rewinddir(DIR *d) {
  struct ov_dir *pd = px_get(d);
  if (pd) { pd->cur = pd->head; return; }
  RS(rewinddir); if (r_rewinddir) r_rewinddir(d);
}
int closedir(DIR *d) { px_del(d); RS(closedir); return r_closedir ? r_closedir(d) : -1; }

int execve(const char *p, char *const av[], char *const ev[]) {
  CFG; RS(execve); if (!g_on || !p || p[0] != '/') return r_execve ? r_execve(p, av, ev) : -1;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return -1; }
  if (ov_under(p)) { char ph[PATH_MAX]; int r = ov_read(p, ph); if (r == 1) return r_execve(ph, av, ev); }
  return r_execve(mp, av, ev);
}

FILE *fopen(const char *p, const char *mode) {
  CFG; RS(fopen);
  if (!g_on || !p || p[0] != '/' || !mode) return r_fopen ? r_fopen(p, mode) : 0;
  char mp[PATH_MAX]; if (hue_map(p, mp) < 0) { errno = EACCES; return 0; }
  int wr = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
  if (ov_under(p)) {
    char ph[PATH_MAX];
    if (!wr) { int r = ov_read(p, ph); if (r == 1) return r_fopen(ph, mode); }
    else { int r = ov_write(p, ph); if (r < 0) return 0; if (r == 1) return r_fopen(ph, mode); }
    return r_fopen(p, mode);
  }
  return r_fopen(mp, mode);
}

__attribute__((constructor)) static void hue_ctor(void) { CFG; }
