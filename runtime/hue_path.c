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
  g_debug = getenv("HUE_TRACE_DEBUG") != NULL;
}

/* 路径翻译核心（返回 1=有改写） */
int translate_path(const char *orig, char *out, size_t outsz) {
  out[0] = '\0';
  if (!orig || orig[0] != '/') { snprintf(out, outsz, "%s", orig ? orig : ""); return 0; }

  size_t hl = strlen(g_home_real);

  /* ~/usr/local → overlay（upper 优先/lower 镜像）。
   * 前缀后面必须是结尾或 /，$HOME_REALX 这样的路径不算在 $HOME_REAL 之下（PB-17） */
  if (strncmp(orig, g_home_real, hl) == 0 && (orig[hl] == '\0' || orig[hl] == '/')) {
    const char *rel = orig + hl;
    if (strncmp(rel, "/usr/local", 10) == 0 && (rel[10] == '\0' || rel[10] == '/')) {
      char up[PATH_MAX], lo[PATH_MAX];
      snprintf(up, PATH_MAX, "%s%s", g_ov_upper, rel);
      if (access(up, F_OK) == 0) { snprintf(out, outsz, "%s", up); return 1; }
      /* lower=镜像 rootfs 直连（曾误拼 /storage/Users/currentUser 中间层——
       * 镜像 COPY 布局在 <root>/usr/local，中间层不存在致 open 恒 ENOENT）。
       * 没有镜像（HUE_IMAGE_ROOT 为空）时不检查下层（PB-18） */
      if (g_image_root[0]) {
        snprintf(lo, PATH_MAX, "%s%s", g_image_root, rel);
        if (access(lo, F_OK) == 0) { snprintf(out, outsz, "%s", lo); return 1; }
      }
      snprintf(out, outsz, "%s%s", g_ov_upper, rel);  /* 新文件 → upper */
      return 1;
    }
    /* ~/.hue/ 只读飞地——透传到镜像存储区。没有镜像时这一条不生效，落到下面「其余路径不变」（PB-18） */
    if (g_image_root[0] && strncmp(rel, "/.hue", 5) == 0 && (rel[5] == '\0' || rel[5] == '/')) {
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
    /* 镜像根下的路径本身不重复翻译（后面是结尾或 / 才算，PB-17） */
    size_t il = strlen(g_image_root);
    if (strncmp(orig, g_image_root, il) == 0 && (orig[il] == '\0' || orig[il] == '/')) {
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
