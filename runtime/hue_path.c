/* hue_path — hue-init 的路径转换部分：读配置、正向翻译（translate_path）和反向翻译（reverse_translate）。
 *
 * 这三段原来在 runtime/hue_init.c 里，拆出来单独成为一个编译单元：它们不依赖 ptrace 和体系结构专有的头文件，
 * 可以在本机用 gcc 编译，由 tests/test_hue_path.c 做单元测试（scripts/test_host.sh）。运行时它们仍然和
 * runtime/hue_init.c 一起链接进 hue-init。
 *
 * 翻译规则的逐项说明见 docs/how-it-works.zh-CN.md。
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include "hue_path.h"

/* 配置 */
char g_image_root[PATH_MAX];   /* 镜像路径 */
char g_job_home[PATH_MAX];     /* Job 私有 HOME */
char g_job_tmp[PATH_MAX];      /* Job /tmp 物理路径 */
char g_home_real[PATH_MAX];    /* 真实 HOME */
char g_ov_upper[PATH_MAX];     /* overlay upper 路径 */
int  g_debug = 0;

int load_config(void) {
  /* 四个变量：名字、没有设置时的值、读进哪个缓冲区 */
  static const struct { const char *name; const char *def; char *buf; } vars[] = {
    { "HUE_IMAGE_ROOT", "",                           g_image_root },
    { "HUE_JOB_HOME",   "/tmp/hue-job-home",          g_job_home },
    { "HUE_JOB_TMP",    "/tmp/hue-job-tmp",           g_job_tmp },
    { "HUE_HOME_REAL",  "/storage/Users/currentUser", g_home_real },
  };
  static const char upper[] = "/.hue-upper";
  int bad = 0;
  for (size_t i = 0; i < sizeof vars / sizeof vars[0]; i++) {
    const char *v = getenv(vars[i].name);
    if (!v) v = vars[i].def;
    size_t n = strlen(v);
    /* 值连结尾的空字符放不进 PATH_MAX 个字节时不读进来，打印一行写明是哪个变量（PB-24） */
    if (n < PATH_MAX) memcpy(vars[i].buf, v, n + 1);
    else {
      fprintf(stderr, "[hue] %s is too long, not started\n", vars[i].name);
      bad = 1;
    }
  }
  if (bad) return 1;

  /* 上层目录 $JOB_HOME/.hue-upper 也要放得下，也就是 HUE_JOB_HOME 不超过 4084 个字节（PB-24） */
  size_t n = strlen(g_job_home);
  if (n > PATH_MAX - 1 - (sizeof upper - 1)) {
    fprintf(stderr, "[hue] HUE_JOB_HOME is too long, not started\n");
    return 1;
  }
  memcpy(g_ov_upper, g_job_home, n);
  memcpy(g_ov_upper + n, upper, sizeof upper);

  /* 日志开关：HUE_TRACE_DEBUG 没有设置、是空串或是 0 时关闭，其他取值打开（PB-20） */
  const char *v = getenv("HUE_TRACE_DEBUG");
  g_debug = v && *v && strcmp(v, "0") != 0;
  return 0;
}

/* 把 prefix 加 suffix 写进 out（大小 outsz）。放得下返回 1；放不下返回 0，这时 out 里是被截断的内容，不能用 */
static int join_fits(char *out, size_t outsz, const char *prefix, const char *suffix) {
  int n = snprintf(out, outsz, "%s%s", prefix, suffix);
  return n >= 0 && (size_t)n < outsz;
}

/* 翻译结果放不进 out（PB-12）：不截断，按原路径处理——out 里写回原路径，并向标准错误打印一行日志。
 * out 放得下 orig 是调用方的责任（hue-init 里两个缓冲区都是 PATH_MAX） */
static int too_long(const char *orig, char *out, size_t outsz) {
  snprintf(out, outsz, "%s", orig);
  fprintf(stderr, "[hue] path too long, not rewritten\n");
  return 0;
}

/* 把 prefix 加 suffix 作为翻译结果写进 out：放得下返回 1（有改写），放不下按 too_long 处理 */
static int emit(const char *orig, char *out, size_t outsz, const char *prefix, const char *suffix) {
  if (join_fits(out, outsz, prefix, suffix)) return 1;
  return too_long(orig, out, outsz);
}

/* 规范化的第一步（PB-07）：只做三件不改变路径所指文件的事——去掉「.」这一段（/./root 变成 /root）、把连续的斜杠
 * 合成一个（//bin/sh 变成 /bin/sh）、去掉紧跟在根后面的「..」（/../root 变成 /root）。其余的「..」保持原样，
 * 留给按目录逐段解析；结尾的斜杠也保留。src 以 / 开头。结果写进 dst（大小 size）：放得下返回 1；放不下返回 0，
 * 这时 dst 的内容不能用 */
static int normalize(const char *src, char *dst, size_t size) {
  size_t n = 0;             /* dst 里已有的字符数 */
  const char *p = src;
  int trailing = 0;         /* src 以斜杠结尾 */
  while (*p) {
    while (*p == '/') p++;                       /* 连续的斜杠合成一个 */
    if (!*p) { trailing = 1; break; }
    const char *q = p;                           /* 这一段到下一个斜杠或结尾 */
    while (*q && *q != '/') q++;
    size_t len = (size_t)(q - p);
    int dot = len == 1 && p[0] == '.';
    int dotdot = len == 2 && p[0] == '.' && p[1] == '.';
    /* 去掉「.」；「..」只在它前面还没有别的段（也就是紧跟在根后面）时去掉 */
    if (dot || (dotdot && n == 0)) { p = q; continue; }
    if (n + len + 2 > size) return 0;
    dst[n++] = '/';
    memcpy(dst + n, p, len);
    n += len;
    p = q;
  }
  if (n == 0) {                                 /* 根目录：/、//、/.、/.. 都是它 */
    if (size < 2) return 0;
    dst[n++] = '/';
  }
  if (trailing && n > 1) {
    if (n + 2 > size) return 0;
    dst[n++] = '/';
  }
  dst[n] = '\0';
  return 1;
}

/* 路径翻译核心（返回 1=有改写）。翻译结果放不进 out 时不改写，返回 0（PB-12） */
int translate_path(const char *raw, char *out, size_t outsz) {
  out[0] = '\0';
  if (!raw || raw[0] != '/') { snprintf(out, outsz, "%s", raw ? raw : ""); return 0; }

  /* 匹配规则之前先做不改变所指文件的规范化（PB-07 第一步），之后用 orig 匹配。
   * 放不进 norm（raw 不短于 PATH_MAX，只有直接调用才会出现）时按原样匹配 */
  char norm[PATH_MAX];
  const char *orig = raw;
  if (normalize(raw, norm, sizeof norm)) orig = norm;

  size_t hl = strlen(g_home_real);

  /* ~/usr/local → overlay（upper 优先/lower 镜像）。
   * 前缀后面必须是结尾或 /，$HOME_REALX 这样的路径不算在 $HOME_REAL 之下（PB-17） */
  if (strncmp(orig, g_home_real, hl) == 0 && (orig[hl] == '\0' || orig[hl] == '/')) {
    const char *rel = orig + hl;
    if (strncmp(rel, "/usr/local", 10) == 0 && (rel[10] == '\0' || rel[10] == '/')) {
      /* 上层或下层的路径放不进 PATH_MAX 时不改写（PB-12） */
      char up[PATH_MAX], lo[PATH_MAX];
      if (!join_fits(up, sizeof up, g_ov_upper, rel)) return too_long(raw, out, outsz);
      if (access(up, F_OK) == 0) return emit(raw, out, outsz, up, "");
      /* lower=镜像 rootfs 直连（曾误拼 /storage/Users/currentUser 中间层——
       * 镜像 COPY 布局在 <root>/usr/local，中间层不存在致 open 恒 ENOENT）。
       * 没有镜像（HUE_IMAGE_ROOT 为空）时不检查下层（PB-18） */
      if (g_image_root[0]) {
        if (!join_fits(lo, sizeof lo, g_image_root, rel)) return too_long(raw, out, outsz);
        if (access(lo, F_OK) == 0) return emit(raw, out, outsz, lo, "");
      }
      return emit(raw, out, outsz, g_ov_upper, rel);  /* 新文件 → upper */
    }
    /* ~/.hue/ 只读飞地——透传到镜像存储区。没有镜像时这一条不生效，落到下面「其余路径不变」（PB-18） */
    if (g_image_root[0] && strncmp(rel, "/.hue", 5) == 0 && (rel[5] == '\0' || rel[5] == '/')) {
      return emit(raw, out, outsz, g_image_root, rel + 5);
    }
    /* 宿主 HOME 其他路径：透传（v9）——容器内可通过 /storage/Users/currentUser
     * 访问真实 HOME 内容。容器自己的私有 HOME 在 /root（$JOB_HOME）。
     * 不改写时 out 里写的是规范化之前的原路径 */
    snprintf(out, outsz, "%s", raw);
    return 0;
  }

  /* /root → Job 私有 HOME（容器 HOME 语义，docker 同款；hueShellEnv 设 HOME=/root） */
  if (strcmp(orig, "/root") == 0 || strncmp(orig, "/root/", 6) == 0) {
    return emit(raw, out, outsz, g_job_home, orig + 5);
  }

  /* /tmp/ → Job 物理路径 */
  if (strcmp(orig, "/tmp") == 0 || strncmp(orig, "/tmp/", 5) == 0) {
    return emit(raw, out, outsz, g_job_tmp, orig + 4);
  }

  if (g_image_root[0]) {
    /* 镜像根下的路径本身不重复翻译（后面是结尾或 / 才算，PB-17） */
    size_t il = strlen(g_image_root);
    if (strncmp(orig, g_image_root, il) == 0 && (orig[il] == '\0' || orig[il] == '/')) {
      snprintf(out, outsz, "%s", raw);
      return 0;
    }
    if (strcmp(orig, "/bin") == 0 || strncmp(orig, "/bin/", 5) == 0) {
      return emit(raw, out, outsz, g_image_root, orig);
    }
    if (strcmp(orig, "/usr/bin") == 0 || strncmp(orig, "/usr/bin/", 9) == 0) {
      return emit(raw, out, outsz, g_image_root, orig);
    }
    if (strncmp(orig, "/usr/local/", 11) == 0) {
      /* 镜像 rootfs 直连（同 /bin 规则；曾误拼 /storage/Users/currentUser 中间层） */
      return emit(raw, out, outsz, g_image_root, orig);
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
      snprintf(out, outsz, "%s", raw);
      return 0;  /* 系统路径透传 */
    }
  }

  /* 白名单之外 → 镜像根（含 / 本身） */
  if (g_image_root[0]) {
    return emit(raw, out, outsz, g_image_root, orig);
  }

  /* 无镜像根配置时透传 */
  snprintf(out, outsz, "%s", raw);
  return 0;
}

/* 反翻译（getcwd 出口）：物理路径 → 容器视角（与 translate_path 规则互逆） */
int reverse_translate(const char *phys, char *out, size_t outsz) {
  size_t jl = strlen(g_job_home), tl = strlen(g_job_tmp), il = strlen(g_image_root);
  if (jl && strncmp(phys, g_job_home, jl) == 0 && (phys[jl] == 0 || phys[jl] == '/')) {
    snprintf(out, outsz, "/root%s", phys + jl); return 1;
  }
  if (tl && strncmp(phys, g_job_tmp, tl) == 0 && (phys[tl] == 0 || phys[tl] == '/')) {
    snprintf(out, outsz, "/tmp%s", phys + tl); return 1;
  }
  /* 没有单独处理 $IMAGE/storage/Users/currentUser 的一条：正向翻译不把任何路径翻译到它之下，这类路径按「以 $IMAGE
   * 开头」处理（PB-16） */
  if (il && strncmp(phys, g_image_root, il) == 0 && (phys[il] == 0 || phys[il] == '/')) {
    /* 去掉 $IMAGE 之后什么也不剩（cd / 之后 getcwd 的结果）时输出 /（PB-15） */
    snprintf(out, outsz, "%s", phys[il] ? phys + il : "/"); return 1;
  }
  snprintf(out, outsz, "%s", phys); return 0;
}
