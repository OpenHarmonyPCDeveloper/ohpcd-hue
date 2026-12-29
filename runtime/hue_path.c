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

void load_config(void) {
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
  /* 日志开关：HUE_TRACE_DEBUG 没有设置、是空串或是 0 时关闭，其他取值打开（PB-20） */
  s = getenv("HUE_TRACE_DEBUG");
  g_debug = s && *s && strcmp(s, "0") != 0;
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

/* 路径翻译核心（返回 1=有改写）。翻译结果放不进 out 时不改写，返回 0（PB-12） */
int translate_path(const char *orig, char *out, size_t outsz) {
  out[0] = '\0';
  if (!orig || orig[0] != '/') { snprintf(out, outsz, "%s", orig ? orig : ""); return 0; }

  size_t hl = strlen(g_home_real);

  /* ~/usr/local → overlay（upper 优先/lower 镜像）。
   * 前缀后面必须是结尾或 /，$HOME_REALX 这样的路径不算在 $HOME_REAL 之下（PB-17） */
  if (strncmp(orig, g_home_real, hl) == 0 && (orig[hl] == '\0' || orig[hl] == '/')) {
    const char *rel = orig + hl;
    if (strncmp(rel, "/usr/local", 10) == 0 && (rel[10] == '\0' || rel[10] == '/')) {
      /* 上层或下层的路径放不进 PATH_MAX 时不改写（PB-12） */
      char up[PATH_MAX], lo[PATH_MAX];
      if (!join_fits(up, sizeof up, g_ov_upper, rel)) return too_long(orig, out, outsz);
      if (access(up, F_OK) == 0) return emit(orig, out, outsz, up, "");
      /* lower=镜像 rootfs 直连（曾误拼 /storage/Users/currentUser 中间层——
       * 镜像 COPY 布局在 <root>/usr/local，中间层不存在致 open 恒 ENOENT）。
       * 没有镜像（HUE_IMAGE_ROOT 为空）时不检查下层（PB-18） */
      if (g_image_root[0]) {
        if (!join_fits(lo, sizeof lo, g_image_root, rel)) return too_long(orig, out, outsz);
        if (access(lo, F_OK) == 0) return emit(orig, out, outsz, lo, "");
      }
      return emit(orig, out, outsz, g_ov_upper, rel);  /* 新文件 → upper */
    }
    /* ~/.hue/ 只读飞地——透传到镜像存储区。没有镜像时这一条不生效，落到下面「其余路径不变」（PB-18） */
    if (g_image_root[0] && strncmp(rel, "/.hue", 5) == 0 && (rel[5] == '\0' || rel[5] == '/')) {
      return emit(orig, out, outsz, g_image_root, rel + 5);
    }
    /* 宿主 HOME 其他路径：透传（v9）——容器内可通过 /storage/Users/currentUser
     * 访问真实 HOME 内容。容器自己的私有 HOME 在 /root（$JOB_HOME）。 */
    snprintf(out, outsz, "%s", orig);
    return 0;
  }

  /* /root → Job 私有 HOME（容器 HOME 语义，docker 同款；hueShellEnv 设 HOME=/root） */
  if (strcmp(orig, "/root") == 0 || strncmp(orig, "/root/", 6) == 0) {
    return emit(orig, out, outsz, g_job_home, orig + 5);
  }

  /* /tmp/ → Job 物理路径 */
  if (strcmp(orig, "/tmp") == 0 || strncmp(orig, "/tmp/", 5) == 0) {
    return emit(orig, out, outsz, g_job_tmp, orig + 4);
  }

  if (g_image_root[0]) {
    /* 镜像根下的路径本身不重复翻译（后面是结尾或 / 才算，PB-17） */
    size_t il = strlen(g_image_root);
    if (strncmp(orig, g_image_root, il) == 0 && (orig[il] == '\0' || orig[il] == '/')) {
      snprintf(out, outsz, "%s", orig);
      return 0;
    }
    if (strcmp(orig, "/bin") == 0 || strncmp(orig, "/bin/", 5) == 0) {
      return emit(orig, out, outsz, g_image_root, orig);
    }
    if (strcmp(orig, "/usr/bin") == 0 || strncmp(orig, "/usr/bin/", 9) == 0) {
      return emit(orig, out, outsz, g_image_root, orig);
    }
    if (strncmp(orig, "/usr/local/", 11) == 0) {
      /* 镜像 rootfs 直连（同 /bin 规则；曾误拼 /storage/Users/currentUser 中间层） */
      return emit(orig, out, outsz, g_image_root, orig);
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
    return emit(orig, out, outsz, g_image_root, orig);
  }

  /* 无镜像根配置时透传 */
  snprintf(out, outsz, "%s", orig);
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
