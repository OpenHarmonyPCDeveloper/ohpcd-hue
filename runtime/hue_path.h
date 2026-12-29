/* hue_path — hue-init 的路径转换部分（runtime/hue_path.c）对外提供的函数和配置。
 * runtime/hue_init.c 和 tests/test_hue_path.c 通过这个头文件使用它们。
 *
 * 配置由 load_config 从环境变量读入，保存在下面的全局变量里：
 *   HUE_IMAGE_ROOT   镜像根目录；不设置表示没有镜像（g_image_root 是空串）
 *   HUE_JOB_HOME     Job 私有 HOME，/root 翻译到这里（默认 /tmp/hue-job-home）
 *   HUE_JOB_TMP      Job 私有 /tmp 物理路径（默认 /tmp/hue-job-tmp）
 *   HUE_HOME_REAL    真实 HOME 路径（默认 /storage/Users/currentUser）
 *   HUE_TRACE_DEBUG  设成空串和 0 以外的值时打开日志（g_debug 为 1）；不设置、空串和 0 都是关闭
 */
#ifndef HUE_PATH_H
#define HUE_PATH_H

#include <limits.h>
#include <stddef.h>

extern char g_image_root[PATH_MAX];   /* 镜像路径 */
extern char g_job_home[PATH_MAX];     /* Job 私有 HOME */
extern char g_job_tmp[PATH_MAX];      /* Job /tmp 物理路径 */
extern char g_home_real[PATH_MAX];    /* 真实 HOME */
extern char g_ov_upper[PATH_MAX];     /* overlay upper 路径：$HUE_JOB_HOME/.hue-upper */
extern int  g_debug;                  /* 日志开关：HUE_TRACE_DEBUG 是否打开了日志 */

/* 把上面几个环境变量的值读进全局变量。全部放得下时返回 0。
 * 有一个值放不下时返回 1，并已向标准错误打印一行写明是哪个变量，这时全局变量不能使用（PB-24）：
 * 值连结尾的空字符超过 PATH_MAX 个字节；或者 HUE_JOB_HOME 加上 /.hue-upper 之后放不下，也就是它超过 4084 个字节 */
int load_config(void);

/* 正向翻译：容器视角的路径 orig 翻译成物理路径，写进 out。返回 1 表示有改写，0 表示不改写（out 里是 orig 原样）。
 * 匹配规则之前先去掉「.」这一段、合并连续的斜杠、去掉紧跟在根后面的「..」，其余的「..」保持原样（PB-07 第一步）。
 * 翻译结果放不进 out 时不截断，按不改写处理，并向标准错误打印一行日志（PB-12）；out 要放得下 orig。
 * 规则的逐项说明见 docs/how-it-works.zh-CN.md。 */
int translate_path(const char *orig, char *out, size_t outsz);

/* 反向翻译（getcwd 返回时用）：物理路径 phys 翻译回容器视角的路径，写进 out。返回 1 表示有改写，0 表示不改写。 */
int reverse_translate(const char *phys, char *out, size_t outsz);

#endif
