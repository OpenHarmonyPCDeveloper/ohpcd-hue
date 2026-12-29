#!/usr/bin/env bash
# 在本机用 gcc 做宿主侧的检查，不需要 DevEco Studio，不下载任何东西。
#
# 用法：scripts/test_host.sh
#
# 做三件事：
#   1. 用 gcc -O2 -Wall -Wextra 编译 runtime/hue_path.c 和 tests/test_hue_path.c，运行编译出的测试程序：
#      读配置、正向翻译（translate_path）和反向翻译（reverse_translate）的用例，编号与 docs/testing.zh-CN.md
#      第 3.3–3.6 节和第 3.11 节的 D-03 对应，预期结果按现行代码写成。
#   2. 用 gcc -O2 -Wall -Wextra 编译 runtime/hue_pidtab.c 和 tests/test_hue_pidtab.c，运行编译出的测试程序：
#      hue-init 按进程号记录被跟踪线程状态的那张表（修复方案 3.9）的用例，编号 PT-01 到 PT-09。
#   3. 用 gcc -fsyntax-only 检查 runtime/hue_init.c 的语法。它用到的 struct user_pt_regs 只在 aarch64 的头文件里
#      有，这里用 -I tests/stub 换成只定义了这个结构的桩头文件 tests/stub/asm/ptrace.h。这只说明语法没有问题，
#      不能代替目标工具链上的编译。
#
# 夹具目录：测试程序在它下面建几个文件（T-04 到 T-06），把它下面的 image 当作镜像根目录。镜像根目录不能放在
# /tmp 或 /root 之下，否则 /tmp、/root 的规则先于镜像根目录的规则命中（docs/testing.zh-CN.md 的 E-24），
# 所以不用 mktemp 的默认位置。依次试环境变量 HUE_TEST_TMPDIR、TMPDIR、/var/tmp 和主目录，用第一个不在 /tmp、/root
# 之下并且建得出目录的位置；脚本结束时删除。
#
# 退出码：0 三项检查都通过；1 有用例不符合、编译失败或语法检查不通过；
#         2 用法错误，或者本机的环境不满足要求（找不到 gcc，找不到能放夹具的目录）。
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"

usage() {
  cat <<'USAGE'
用法：scripts/test_host.sh
       在本机用 gcc 编译并运行 tests/test_hue_path.c 和 tests/test_hue_pidtab.c，再对 runtime/hue_init.c 做语法检查。
       夹具所在的位置可以用环境变量 HUE_TEST_TMPDIR 指定，它不能在 /tmp 或 /root 之下。
USAGE
}

die() { echo "错误：$1" >&2; exit "$2"; }

if [ $# -gt 1 ]; then usage >&2; die "不接受参数" 2; fi
case "${1:-}" in
  "")        ;;
  -h|--help) usage; exit 0 ;;
  *)         usage >&2; die "不接受参数：$1" 2 ;;
esac
command -v gcc >/dev/null 2>&1 || die "找不到 gcc" 2

# ---- 夹具目录 --------------------------------------------------------------------
# 路径是否在 /tmp 或 /root 之下
under_tmp_or_root() {
  case "$1" in
    /tmp|/tmp/*|/root|/root/*) return 0 ;;
    *)                         return 1 ;;
  esac
}
work=""
for d in "${HUE_TEST_TMPDIR:-}" "${TMPDIR:-}" /var/tmp "${HOME:-}"; do
  [ -n "$d" ] || continue
  under_tmp_or_root "$d" && continue
  work="$(mktemp -d "$d/hue-path-test.XXXXXX" 2>/dev/null)" && break
  work=""
done
[ -n "$work" ] || die "找不到能放夹具的目录：它不能在 /tmp 或 /root 之下（见本文件开头的说明）；可以用环境变量 HUE_TEST_TMPDIR 指定一个位置" 2
trap 'rm -rf "$work"' EXIT

rc=0

# ---- 1. 单元测试 -----------------------------------------------------------------
echo "==> 编译并运行 tests/test_hue_path.c"
if ! gcc -O2 -Wall -Wextra -o "$work/test_hue_path" "$root/runtime/hue_path.c" "$root/tests/test_hue_path.c"; then
  echo "    编译失败" >&2
  rc=1
else
  "$work/test_hue_path" "$work" || rc=1
fi

# ---- 2. 进程号表的单元测试 ---------------------------------------------------------
echo "==> 编译并运行 tests/test_hue_pidtab.c"
if ! gcc -O2 -Wall -Wextra -I "$root/runtime" -o "$work/test_hue_pidtab" "$root/runtime/hue_pidtab.c" "$root/tests/test_hue_pidtab.c"; then
  echo "    编译失败" >&2
  rc=1
else
  "$work/test_hue_pidtab" || rc=1
fi

# ---- 3. runtime/hue_init.c 的语法检查 ---------------------------------------------
echo "==> 检查 runtime/hue_init.c 的语法（用 tests/stub/asm/ptrace.h 顶替 aarch64 的 asm/ptrace.h）"
if ! gcc -fsyntax-only -I "$root/tests/stub" "$root/runtime/hue_init.c"; then
  echo "    语法检查不通过" >&2
  rc=1
fi

if [ "$rc" = 0 ]; then echo "==> 宿主侧检查通过"; else echo "==> 宿主侧检查不通过" >&2; fi
exit "$rc"
