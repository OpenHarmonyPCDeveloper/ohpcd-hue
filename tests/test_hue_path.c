/* runtime/hue_path.c 的宿主侧单元测试：读配置、translate_path（正向翻译）和 reverse_translate（反向翻译）。
 *
 * 用例编号、输入和预期结果与 docs/testing.zh-CN.md 对应：第 3.3 节（T-xx）、第 3.4 节（E-xx）、第 3.5 节（N-xx）、
 * 第 3.6 节（G-xx）和第 3.11 节的 D-03，也就是文档里运行位置写 scripts/test_host.sh 的全部用例。
 * 预期结果按 runtime/hue_path.c 的现行代码写成。docs/fix-plan.zh-CN.md 第 3 节的修复实施之后，受影响的用例按
 * 修复后的行为写预期结果，并在编号旁边注明是哪一项修复（PB-xx）改了它；没有注明的用例还是现行的行为，文档第 9 节
 * （F-01、F-02、F-03、F-04、F-05、F-06、F-10）对它们有说明，在对应用例旁也有注释，是否修改另行决定。
 *
 * 编译和运行见 scripts/test_host.sh。运行时唯一的参数是夹具目录：四个变量都设时，HUE_IMAGE_ROOT、HUE_JOB_HOME、
 * HUE_JOB_TMP、HUE_HOME_REAL 分别是它下面的 image、job-home、job-tmp、home-real；T-04 到 T-06 要用的几个文件
 * 在运行时建在里面，用完删除。镜像根目录不能放在 /tmp 或 /root 之下（E-24）。
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "../runtime/hue_path.h"

/* ---- 小工具 -------------------------------------------------------------------- */
/* 把 base 和 suffix 依次写进 buf（大小 size），返回拼起来的总长度；放不下的部分不写，buf 以空字符结尾 */
static size_t join(char *buf, size_t size, const char *base, const char *suffix) {
  size_t n = strlen(base), m = strlen(suffix), k = 0;
  for (size_t i = 0; i < n && k + 1 < size; i++) buf[k++] = base[i];
  for (size_t i = 0; i < m && k + 1 < size; i++) buf[k++] = suffix[i];
  buf[k] = '\0';
  return n + m;
}

/* 每个用例的核对结果：有几个输入，其中几个不符合 */
static struct { const char *id; int inputs; int bad; } cases[128];
static int ncases = 0;

static int case_of(const char *id) {
  for (int i = 0; i < ncases; i++) if (strcmp(cases[i].id, id) == 0) return i;
  if (ncases == (int)(sizeof cases / sizeof cases[0])) {
    fprintf(stderr, "用例的编号太多，cases 数组放不下\n");
    exit(2);
  }
  cases[ncases].id = id;
  return ncases++;
}

static void record_result(const char *id, int ok) {
  int c = case_of(id);
  cases[c].inputs++;
  if (!ok) cases[c].bad++;
}

/* 显示一个路径：空串和过长的路径不原样打印 */
static const char *show(char *buf, size_t size, const char *s) {
  size_t n = strlen(s);
  if (n == 0) return "(空串)";
  if (n < 100) return s;
  snprintf(buf, size, "(%zu 个字符，开头是 %.40s)", n, s);
  return buf;
}

/* 核对一个输入：调用函数得到返回值 ret、输出 out；预期是返回 want_ret、输出 want_out */
static void record(const char *id, const char *fn, const char *in, int ret, const char *out,
                   int want_ret, const char *want_out) {
  int ok = ret == want_ret && strcmp(out, want_out) == 0;
  record_result(id, ok);
  if (ok) return;
  char b[3][160];
  printf("不符合 %s：%s\n", id, fn);
  printf("        输入     %s\n", show(b[0], sizeof b[0], in));
  printf("        预期     返回 %d，输出 %s\n", want_ret, show(b[1], sizeof b[1], want_out));
  printf("        实际     返回 %d，输出 %s\n", ret, show(b[2], sizeof b[2], out));
}

/* 正向翻译的一个输入：输入是 in_prefix 加 in_suffix。want_ret 为 0 时预期输出不变；
 * 为 1 时预期输出是 out_prefix 加 out_suffix */
static void fwd(const char *id, const char *in_prefix, const char *in_suffix,
                int want_ret, const char *out_prefix, const char *out_suffix) {
  char in[PATH_MAX * 2], out[PATH_MAX], want[PATH_MAX];
  join(in, sizeof in, in_prefix, in_suffix);
  if (want_ret == 0) join(want, sizeof want, in, "");
  else join(want, sizeof want, out_prefix, out_suffix);
  int ret = translate_path(in, out, sizeof out);
  record(id, "translate_path", in, ret, out, want_ret, want);
}

/* 反向翻译的一个输入，参数同上 */
static void rev(const char *id, const char *in_prefix, const char *in_suffix,
                int want_ret, const char *out_prefix, const char *out_suffix) {
  char in[PATH_MAX * 2], out[PATH_MAX], want[PATH_MAX];
  join(in, sizeof in, in_prefix, in_suffix);
  if (want_ret == 0) join(want, sizeof want, in, "");
  else join(want, sizeof want, out_prefix, out_suffix);
  int ret = reverse_translate(in, out, sizeof out);
  record(id, "reverse_translate", in, ret, out, want_ret, want);
}

/* 读配置的结果（E-27）和日志开关（D-03） */
static void got_string(const char *id, const char *name, const char *got, const char *want) {
  int ok = strcmp(got, want) == 0;
  record_result(id, ok);
  if (!ok) printf("不符合 %s：%s 预期是 %s，实际是 %s\n", id, name, want, got);
}

static void got_int(const char *id, const char *name, int got, int want) {
  int ok = got == want;
  record_result(id, ok);
  if (!ok) printf("不符合 %s：%s 预期是 %d，实际是 %d\n", id, name, want, got);
}

/* ---- 夹具 ---------------------------------------------------------------------- */
/* 四个变量都设时，HUE_IMAGE_ROOT、HUE_JOB_HOME、HUE_JOB_TMP、HUE_HOME_REAL 的值 */
static char image_root[PATH_MAX], job_home[PATH_MAX], job_tmp[PATH_MAX], home_real[PATH_MAX];
/* E-18 把标准错误转到这个文件上，数里面说明路径过长的行数 */
static char stderr_file[PATH_MAX];
/* 第 2 条规则用到的文件（T-04 到 T-06） */
static char lo_only[PATH_MAX], lo_both[PATH_MAX], up_only[PATH_MAX], up_both[PATH_MAX];

static void fixture_error(const char *what, const char *path) {
  fprintf(stderr, "夹具：%s %s：%s\n", what, path, strerror(errno));
  exit(2);
}

/* 夹具目录 base 下的一个路径：base 加 suffix */
static void fixture_path(char *buf, size_t size, const char *base, const char *suffix) {
  if (join(buf, size, base, suffix) >= size) {
    fprintf(stderr, "夹具：夹具目录的路径太长\n");
    exit(2);
  }
}

/* 把标准错误转到文件 path 上（之后写到标准错误的内容都进这个文件），返回原来的文件描述符，交给 stderr_restore */
static int stderr_to_file(const char *path) {
  fflush(stderr);
  int saved = dup(2);
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (saved < 0 || fd < 0) fixture_error("不能把标准错误转到文件上", path);
  dup2(fd, 2);
  close(fd);
  return saved;
}

static void stderr_restore(int saved) {
  fflush(stderr);
  dup2(saved, 2);
  close(saved);
}

/* 文件 path 里含有 needle 的行数 */
static int count_lines_with(const char *path, const char *needle) {
  FILE *f = fopen(path, "r");
  if (!f) fixture_error("打不开记录标准错误的文件", path);
  char line[512];
  int n = 0;
  while (fgets(line, sizeof line, f)) if (strstr(line, needle)) n++;
  fclose(f);
  return n;
}

/* 建出 path 的各级目录（path 的最后一段是文件名，不建） */
static void make_dirs(const char *path) {
  char buf[PATH_MAX];
  join(buf, sizeof buf, path, "");
  for (char *p = buf + 1; *p; p++) {
    if (*p != '/') continue;
    *p = '\0';
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) fixture_error("建不了目录", buf);
    *p = '/';
  }
}

static void create_file(const char *path) {
  make_dirs(path);
  FILE *f = fopen(path, "w");
  if (!f) fixture_error("建不了文件", path);
  fclose(f);
}

/* 镜像里有 usr/local/bin/lo-only 和 both，上层目录里有 usr/local/bin/up-only 和 both */
static void make_rule2_files(void) {
  create_file(lo_only);
  create_file(lo_both);
  create_file(up_only);
  create_file(up_both);
}

/* 删掉 dir 下面为了建文件而建出的各级目录，直到 stop（不含 stop）。dir 必须在 stop 之下 */
static void remove_dirs_below(const char *dir, const char *stop) {
  size_t n = strlen(stop);
  if (strncmp(dir, stop, n) != 0 || dir[n] != '/') {
    fprintf(stderr, "夹具：%s 不在 %s 之下\n", dir, stop);
    exit(2);
  }
  char buf[PATH_MAX];
  join(buf, sizeof buf, dir, "");
  for (char *p = strrchr(buf, '/'); p && strcmp(buf, stop) != 0; p = strrchr(buf, '/')) {
    *p = '\0';
    if (rmdir(buf) != 0) fixture_error("删不了目录", buf);
  }
}

/* 删掉上面建的文件和随之建出的目录，让「两边都没有同名路径」重新成立（E-03） */
static void remove_rule2_files(void) {
  const char *files[] = { lo_only, lo_both, up_only, up_both };
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++)
    if (unlink(files[i]) != 0) fixture_error("删不了文件", files[i]);
  remove_dirs_below(lo_only, image_root);
  remove_dirs_below(up_only, job_home);
}

/* ---- 配置 ---------------------------------------------------------------------- */
/* 四个变量都设（文档第 3.3 节的「第 1 条」等前置条件）；HUE_TRACE_DEBUG 不设 */
static void config_all(void) {
  setenv("HUE_IMAGE_ROOT", image_root, 1);
  setenv("HUE_JOB_HOME", job_home, 1);
  setenv("HUE_JOB_TMP", job_tmp, 1);
  setenv("HUE_HOME_REAL", home_real, 1);
  unsetenv("HUE_TRACE_DEBUG");
  load_config();
}

/* 四个变量都不设：读进来的是代码里的默认值 */
static void config_none(void) {
  unsetenv("HUE_IMAGE_ROOT");
  unsetenv("HUE_JOB_HOME");
  unsetenv("HUE_JOB_TMP");
  unsetenv("HUE_HOME_REAL");
  unsetenv("HUE_TRACE_DEBUG");
  load_config();
}

/* ---- 用例 ---------------------------------------------------------------------- */
static const char *const whitelist[] = {
  "/proc", "/sys", "/dev", "/system", "/storage", "/data",
  "/lib", "/lib64", "/usr/lib", "/usr/lib64",
  "/vendor", "/chip_prod", "/dlpi", "/sys_prod", "/etc",
};

/* 第 3.3 节：translate_path 的每一条规则 */
static void section_3_3(void) {
  config_all();
  fwd("T-01", "", "relative/file", 0, NULL, NULL);
  fwd("T-02", "", "", 0, NULL, NULL);
  /* T-03 要求上层目录和镜像里都没有同名路径，所以在建文件之前运行 */
  fwd("T-03", home_real, "/usr/local/bin/neither", 1, job_home, "/.hue-upper/usr/local/bin/neither");

  make_rule2_files();
  fwd("T-04", home_real, "/usr/local/bin/lo-only", 1, image_root, "/usr/local/bin/lo-only");
  fwd("T-05", home_real, "/usr/local/bin/up-only", 1, job_home, "/.hue-upper/usr/local/bin/up-only");
  fwd("T-06", home_real, "/usr/local/bin/both", 1, job_home, "/.hue-upper/usr/local/bin/both");
  remove_rule2_files();

  fwd("T-07", home_real, "/.hue/img1/x", 1, image_root, "/img1/x");
  fwd("T-08", home_real, "/.config/app/cfg", 0, NULL, NULL);
  fwd("T-09", "", "/root/.bashrc", 1, job_home, "/.bashrc");
  fwd("T-10", "", "/tmp/run1/out.txt", 1, job_tmp, "/run1/out.txt");
  fwd("T-11", image_root, "/bin/sh", 0, NULL, NULL);
  fwd("T-12", "", "/bin/sh", 1, image_root, "/bin/sh");
  fwd("T-13", "", "/usr/bin/env", 1, image_root, "/usr/bin/env");
  fwd("T-14", "", "/usr/local/bin/clang", 1, image_root, "/usr/local/bin/clang");
  for (size_t i = 0; i < sizeof whitelist / sizeof whitelist[0]; i++) {
    fwd("T-15", "", whitelist[i], 0, NULL, NULL);
    fwd("T-15", whitelist[i], "/x", 0, NULL, NULL);
  }
  fwd("T-16", "", "/var/log/app.log", 1, image_root, "/var/log/app.log");

  config_none();
  fwd("T-17", "", "/var/log/app.log", 0, NULL, NULL);
}

/* 第 3.4 节：边界情况 */
static void section_3_4(void) {
  char slash_job_home[PATH_MAX + 2], slash_image_root[PATH_MAX + 2];

  config_all();
  fwd("E-01", "", "/root", 1, job_home, "");
  fwd("E-01", "", "/tmp", 1, job_tmp, "");
  fwd("E-01", "", "/bin", 1, image_root, "/bin");
  fwd("E-01", "", "/usr/bin", 1, image_root, "/usr/bin");

  fwd("E-02", image_root, "", 0, NULL, NULL);
  fwd("E-02", "", "/proc", 0, NULL, NULL);
  fwd("E-02", "", "/etc", 0, NULL, NULL);

  fwd("E-03", home_real, "/usr/local", 1, job_home, "/.hue-upper/usr/local");
  fwd("E-03", home_real, "/.hue", 1, image_root, "");

  fwd("E-04", home_real, "", 0, NULL, NULL);
  fwd("E-05", "", "/usr/local", 1, image_root, "/usr/local");
  fwd("E-06", "", "/rootx", 1, image_root, "/rootx");
  fwd("E-07", "", "/binx", 1, image_root, "/binx");
  fwd("E-07", "", "/usr/binx", 1, image_root, "/usr/binx");
  fwd("E-07", "", "/tmpx", 1, image_root, "/tmpx");

  config_none();
  fwd("E-08", "", "/bin/sh", 0, NULL, NULL);
  fwd("E-08", "", "/usr/bin/env", 0, NULL, NULL);
  fwd("E-08", "", "/usr/local/bin/clang", 0, NULL, NULL);
  fwd("E-09", "", "/var/log/app.log", 0, NULL, NULL);
  fwd("E-09", "", "/", 0, NULL, NULL);
  fwd("E-10", "", "/root/.bashrc", 1, "/tmp/hue-job-home", "/.bashrc");
  fwd("E-10", "", "/tmp/x", 1, "/tmp/hue-job-tmp", "/x");

  /* HUE_IMAGE_ROOT 设成空串，其余三个变量都设 */
  config_all();
  setenv("HUE_IMAGE_ROOT", "", 1);
  load_config();
  fwd("E-11", "", "/bin/sh", 0, NULL, NULL);
  fwd("E-11", "", "/var/log/app.log", 0, NULL, NULL);

  config_none();
  /* E-12，按 PB-18：没有镜像时第 3 条（$HOME_REAL/.hue/…）不生效，路径不变（原来的现行行为 F-05 是输出 /img1/x） */
  fwd("E-12", "/storage/Users/currentUser", "/.hue/img1/x", 0, NULL, NULL);
  /* E-13，按 PB-18：没有镜像时第 2 条仍然指向上层目录，但不再检查物理的 /usr/local/… 有没有同名路径，
   * 所以不再要求运行测试的电脑上没有 /usr/local/bin/neither；预期结果与修改之前相同 */
  fwd("E-13", "/storage/Users/currentUser", "/usr/local/bin/neither", 1,
      "/tmp/hue-job-home", "/.hue-upper/usr/local/bin/neither");

  config_all();
  fwd("E-14", "", "/", 1, image_root, "/");
  /* 现行行为（F-04）：其余的 .. 不做规范化，交给内核按物理路径解析。是否修改另行决定 */
  fwd("E-15", "", "/root/../etc/passwd", 1, job_home, "/../etc/passwd");
  /* E-16，按 PB-07 第一步：匹配规则之前先去掉「.」这一段、合并连续的斜杠、去掉紧跟在根后面的「..」，其余的「..」
   * 保持原样。/./root/.x 先变成 /root/.x，再按 /root 的规则翻译（原来的预期结果是 $IMAGE/./root/.x）；
   * 新增的输入 /../root/.x 同样变成 /root/.x */
  fwd("E-16", "", "/bin/../x", 1, image_root, "/bin/../x");
  fwd("E-16", "", "/./root/.x", 1, job_home, "/.x");
  fwd("E-16", "", "/x/../root/.x", 1, image_root, "/x/../root/.x");
  fwd("E-16", "", "/../root/.x", 1, job_home, "/.x");
  /* E-17，按 PB-07 第一步：连续的斜杠合成一个（原来的预期结果是 $IMAGE//bin/sh、$IMAGE/bin//sh）；
   * 新增的输入 /bin//sh/ 说明结尾的斜杠保留 */
  fwd("E-17", "", "//bin/sh", 1, image_root, "/bin/sh");
  fwd("E-17", "", "/bin//sh", 1, image_root, "/bin/sh");
  fwd("E-17", "", "/bin//sh/", 1, image_root, "/bin/sh/");

  /* E-18，按 PB-12：翻译结果放不进缓冲区时不截断，改为不改写——返回 0、输出原路径，并向标准错误打印一行日志。
   * 原来的现行行为（F-06）是 4090 个字符的路径返回 1、输出被截断成 4095 个字符。
   * 其余输入是边界：$IMAGE 加原路径、或者第 2 条规则里上层目录的路径，正好放得下的最长路径（改写，没有日志），
   * 和比它长一个字符的路径（不改写，一行日志） */
  {
    char in[PATH_MAX * 2], out[PATH_MAX], want[PATH_MAX];
    int saved, ret, ok;
    in[0] = '/';
    memset(in + 1, 'a', 4089);
    in[4090] = '\0';
    saved = stderr_to_file(stderr_file);
    ret = translate_path(in, out, sizeof out);
    stderr_restore(saved);
    ok = ret == 0 && strcmp(out, in) == 0;
    record_result("E-18", ok);
    if (!ok)
      printf("不符合 E-18：translate_path 输入 4090 个字符，预期返回 0、输出原路径；实际返回 %d、输出 %zu 个字符\n",
             ret, strlen(out));
    got_int("E-18", "输入 4090 个字符时标准错误里说明路径过长的行数",
            count_lines_with(stderr_file, "path too long"), 1);

    size_t n = PATH_MAX - 1 - strlen(image_root);   /* 正好放得下时原路径的长度 */
    in[0] = '/';
    memset(in + 1, 'a', n - 1);
    in[n] = '\0';
    saved = stderr_to_file(stderr_file);
    ret = translate_path(in, out, sizeof out);
    stderr_restore(saved);
    join(want, sizeof want, image_root, in);
    record("E-18", "translate_path", in, ret, out, 1, want);
    got_int("E-18", "正好放得下时标准错误里说明路径过长的行数", count_lines_with(stderr_file, "path too long"), 0);

    in[n] = 'a';
    in[n + 1] = '\0';
    saved = stderr_to_file(stderr_file);
    ret = translate_path(in, out, sizeof out);
    stderr_restore(saved);
    record("E-18", "translate_path", in, ret, out, 0, in);
    got_int("E-18", "比正好放得下长一个字符时标准错误里说明路径过长的行数",
            count_lines_with(stderr_file, "path too long"), 1);

    /* 第 2 条规则（$HOME_REAL/usr/local/…）：上层目录里的路径正好放得下时照常改写，长一个字符时不改写 */
    size_t k = PATH_MAX - 1 - strlen(g_ov_upper) - strlen("/usr/local/");
    size_t in_len = join(in, sizeof in, home_real, "/usr/local/");
    memset(in + in_len, 'a', k);
    in[in_len + k] = '\0';
    saved = stderr_to_file(stderr_file);
    ret = translate_path(in, out, sizeof out);
    stderr_restore(saved);
    join(want, sizeof want, g_ov_upper, in + strlen(home_real));
    record("E-18", "translate_path", in, ret, out, 1, want);
    got_int("E-18", "第 2 条规则的路径正好放得下时标准错误里说明路径过长的行数",
            count_lines_with(stderr_file, "path too long"), 0);

    in[in_len + k] = 'a';
    in[in_len + k + 1] = '\0';
    saved = stderr_to_file(stderr_file);
    ret = translate_path(in, out, sizeof out);
    stderr_restore(saved);
    record("E-18", "translate_path", in, ret, out, 0, in);
    got_int("E-18", "第 2 条规则的路径比正好放得下长一个字符时标准错误里说明路径过长的行数",
            count_lines_with(stderr_file, "path too long"), 1);
  }

  /* E-19 到 E-21，按 PB-17：以 $HOME_REAL、$HOME_REAL/usr/local、$HOME_REAL/.hue、$IMAGE 开头的判断都要求前缀后面是
   * 结尾或 /。原来的现行行为（F-03）是只比较前缀：E-19 返回 0、输出不变；E-20 返回 0、输出不变；E-21 的三个输入
   * 依次输出 $JOB_HOME/.hue-upper/usr/localx、$IMAGE 加 x、$IMAGE-img/x */
  char image_xy[PATH_MAX + 4], home_real_x[PATH_MAX + 4];
  join(image_xy, sizeof image_xy, image_root, "x/y");
  join(home_real_x, sizeof home_real_x, home_real, "X");
  fwd("E-19", image_root, "x/y", 1, image_root, image_xy);
  fwd("E-20", home_real, "X", 1, image_root, home_real_x);
  fwd("E-21", home_real, "/usr/localx", 0, NULL, NULL);
  fwd("E-21", home_real, "/.huex", 0, NULL, NULL);
  fwd("E-21", home_real, "/.hue-img/x", 0, NULL, NULL);

  fwd("E-22", "", "/procx", 1, image_root, "/procx");
  fwd("E-22", "", "/libx", 1, image_root, "/libx");
  fwd("E-22", "", "/usr/libx", 1, image_root, "/usr/libx");
  fwd("E-22", "", "/usr/lib64x", 1, image_root, "/usr/lib64x");
  fwd("E-23", "", "/usr", 1, image_root, "/usr");
  fwd("E-23", "", "/usr/share/x", 1, image_root, "/usr/share/x");

  /* 测试用的 $IMAGE 设在 /tmp 之下：第 6 条先于第 7 条判断。这也是其他用例不把镜像根目录放在 /tmp 下的原因 */
  config_all();
  setenv("HUE_IMAGE_ROOT", "/tmp/hue-image-under-tmp", 1);
  load_config();
  fwd("E-24", "/tmp/hue-image-under-tmp", "/bin/sh", 1, job_tmp, "/hue-image-under-tmp/bin/sh");

  /* HUE_JOB_HOME、HUE_IMAGE_ROOT 的值带结尾的斜杠 */
  config_all();
  join(slash_job_home, sizeof slash_job_home, job_home, "/");
  join(slash_image_root, sizeof slash_image_root, image_root, "/");
  setenv("HUE_JOB_HOME", slash_job_home, 1);
  setenv("HUE_IMAGE_ROOT", slash_image_root, 1);
  load_config();
  fwd("E-25", "", "/root/x", 1, slash_job_home, "/x");
  fwd("E-25", "", "/bin/sh", 1, slash_image_root, "/bin/sh");

  /* HUE_HOME_REAL 设成默认值以外的值：config_all 设的 home-real 就是 */
  config_all();
  fwd("E-26", home_real, "/a", 0, NULL, NULL);
  /* E-26 的第二个输入，按 PB-17：$HOME_REAL 后面紧跟 x 的路径与 E-20 是同一种情况，不再返回 0 */
  char home_real_x_lower[PATH_MAX + 4];
  join(home_real_x_lower, sizeof home_real_x_lower, home_real, "x");
  fwd("E-26", home_real, "x", 1, image_root, home_real_x_lower);

  config_none();
  got_string("E-27", "HUE_JOB_HOME 的默认值", g_job_home, "/tmp/hue-job-home");
  got_string("E-27", "HUE_JOB_TMP 的默认值", g_job_tmp, "/tmp/hue-job-tmp");
  got_string("E-27", "HUE_HOME_REAL 的默认值", g_home_real, "/storage/Users/currentUser");
  got_string("E-27", "上层目录", g_ov_upper, "/tmp/hue-job-home/.hue-upper");
}

/* 第 3.5 节：不改写的情况（运行位置是 scripts/test_host.sh 的三个） */
static void section_3_5(void) {
  config_all();
  fwd("N-01", "", "./x", 0, NULL, NULL);
  fwd("N-01", "", "../x", 0, NULL, NULL);
  fwd("N-01", "", "relative/file", 0, NULL, NULL);
  for (size_t i = 0; i < sizeof whitelist / sizeof whitelist[0]; i++) {
    fwd("N-02", "", whitelist[i], 0, NULL, NULL);
    fwd("N-02", whitelist[i], "/x", 0, NULL, NULL);
  }
  fwd("N-03", image_root, "", 0, NULL, NULL);
  fwd("N-03", image_root, "/", 0, NULL, NULL);
  fwd("N-03", image_root, "/bin/sh", 0, NULL, NULL);
}

/* 第 3.6 节：getcwd 的反向翻译（运行位置是 scripts/test_host.sh 的十个） */
static void section_3_6(void) {
  config_all();
  rev("G-01", job_home, "/proj", 1, "", "/root/proj");
  rev("G-01", job_home, "", 1, "", "/root");
  rev("G-02", job_tmp, "/run1", 1, "", "/tmp/run1");
  rev("G-02", job_tmp, "", 1, "", "/tmp");
  /* G-03，按 PB-16：删掉了「以 $IMAGE/storage/Users/currentUser 开头就去掉前缀」这一条，这类路径改由「以 $IMAGE 开头」
   * 的一条处理，去掉 $IMAGE 之后是 /storage/Users/currentUser/… */
  rev("G-03", image_root, "/storage/Users/currentUser/proj", 1, "", "/storage/Users/currentUser/proj");
  rev("G-03", image_root, "/storage/Users/currentUser", 1, "", "/storage/Users/currentUser");
  rev("G-04", image_root, "/usr/bin", 1, "", "/usr/bin");
  /* G-05，按 PB-15：去掉 $IMAGE 之后什么也不剩时输出 /（原来的现行行为 F-01 是输出空串） */
  rev("G-05", image_root, "", 1, "", "/");
  rev("G-06", job_home, "x/y", 0, NULL, NULL);
  rev("G-06", image_root, "x/y", 0, NULL, NULL);
  rev("G-07", "", "/other/path", 0, NULL, NULL);
  rev("G-07", "", "/proc/self", 0, NULL, NULL);

  config_none();
  /* G-08，按 PB-16：没有镜像时真实 HOME 之下的物理路径不再被去掉前缀，路径不变，与正向翻译一致
   * （原来的现行行为 F-02 是输出 /proj 和空串） */
  rev("G-08", "", "/storage/Users/currentUser/proj", 0, NULL, NULL);
  rev("G-08", "", "/storage/Users/currentUser", 0, NULL, NULL);

  config_all();
  rev("G-09", job_home, "/.hue-upper/usr/local/bin/x", 1, "", "/root/.hue-upper/usr/local/bin/x");

  config_none();
  /* G-10，按 PB-16：原因同 G-08（原来的现行行为 F-02 是输出 /usr/local/x） */
  rev("G-10", "", "/storage/Users/currentUser/usr/local/x", 0, NULL, NULL);
}

/* 第 3.11 节的 D-03：HUE_TRACE_DEBUG 设成空串或 0 时关闭日志。
 * D-03，按 PB-20：没有设置、空串和 0 都是关闭，其他取值打开。
 * 原来的现行行为（F-10）是只看这个变量有没有设置，空串和 0 也打开 */
static void case_d_03(void) {
  setenv("HUE_TRACE_DEBUG", "", 1);
  load_config();
  got_int("D-03", "HUE_TRACE_DEBUG 设成空串时 g_debug", g_debug, 0);
  setenv("HUE_TRACE_DEBUG", "0", 1);
  load_config();
  got_int("D-03", "HUE_TRACE_DEBUG 设成 0 时 g_debug", g_debug, 0);
  unsetenv("HUE_TRACE_DEBUG");
  load_config();
  got_int("D-03", "HUE_TRACE_DEBUG 不设时 g_debug", g_debug, 0);
  setenv("HUE_TRACE_DEBUG", "1", 1);
  load_config();
  got_int("D-03", "HUE_TRACE_DEBUG 设成 1 时 g_debug", g_debug, 1);
  unsetenv("HUE_TRACE_DEBUG");
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "用法：%s <夹具目录>\n", argv[0]);
    return 2;
  }
  const char *base = argv[1];

  fixture_path(image_root, sizeof image_root, base, "/image");
  fixture_path(job_home, sizeof job_home, base, "/job-home");
  fixture_path(job_tmp, sizeof job_tmp, base, "/job-tmp");
  fixture_path(home_real, sizeof home_real, base, "/home-real");
  fixture_path(stderr_file, sizeof stderr_file, base, "/stderr.txt");
  fixture_path(lo_only, sizeof lo_only, base, "/image/usr/local/bin/lo-only");
  fixture_path(lo_both, sizeof lo_both, base, "/image/usr/local/bin/both");
  fixture_path(up_only, sizeof up_only, base, "/job-home/.hue-upper/usr/local/bin/up-only");
  fixture_path(up_both, sizeof up_both, base, "/job-home/.hue-upper/usr/local/bin/both");

  section_3_3();
  section_3_4();
  section_3_5();
  section_3_6();
  case_d_03();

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
