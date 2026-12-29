#!/usr/bin/env bash
# 在本机（x86_64）编译并运行 hue-init 的跟踪循环：修复方案 9.3 节的用例 H-01 到 H-14。
# 不需要 DevEco Studio，不下载任何东西；只需要 gcc 和本机的 sh、ls、cat、pwd、echo、sleep。
#
# 用法：scripts/test_trace_host.sh
#
# 做法：
#   1. 用 gcc -O2 -Wall -Wextra -DHUE_HOST_TEST 编译 runtime/hue_init.c、runtime/hue_path.c 和 runtime/hue_pidtab.c，
#      得到 x86_64 的 hue-init。定义了 HUE_HOST_TEST 之后，runtime/hue_init.c 里与处理器架构有关的部分（寄存器的布局、系统调用编号）用的是
#      x86_64 的一份（修复方案 9.2 的做法一）。scripts/build.sh 不定义它，正式构建用的仍是 aarch64 的一份。所以这里
#      编译和运行的是 x86_64 的分支，不能代替目标工具链上的编译和真机上的运行。
#   2. 编译 tests/helper/hue-test-helper.c。
#   3. 用 mktemp -d 建一个临时目录：它下面的 image 当作镜像，bin/ 里放着从本机复制的 sh、ls、cat、pwd、echo、sleep
#      （sleep 是 H-04 最后一条命令里在后台运行的程序）；job-home、job-tmp、home-real 是 HUE_JOB_HOME、HUE_JOB_TMP、
#      HUE_HOME_REAL 的值。编译出的文件、用例的输出和日志都放在这个目录里，脚本结束时删除，不写进仓库的工作树。
#   4. 运行 H-01 到 H-14，每条打印编号和结果，最后打印汇总。
#
# 被跟踪的程序只用到容器视角的路径（/bin/ls、/tmp/…、/root/proj），由 hue-init 翻译到临时目录里。辅助程序放在
# job-tmp 里，按 /tmp/hue-test-helper 运行。H-12 的系统调用在 3.10 实施之前不被改写，会按原路径作用在本机的
# /tmp/hue-h12-<脚本进程号>/ 之下；这个目录在本机不存在，所以这些调用以 ENOENT 失败，本机的 /tmp 里不会留下文件。
#
# 退出码：0 H-01 到 H-11 全部通过；
#         1 H-01 到 H-11 有不通过或未运行的，编译失败，或者编译时有下面那一条以外的警告；
#         2 用法错误，或者本机的环境不满足要求：不是 x86_64，找不到 gcc、timeout 或要复制进镜像的程序，建不了临时目录。
# H-12、H-13、H-14 只报告结果，不影响退出码：它们对应的修复（3.10、3.11、3.14）排在批次 3，在那之前预期是不通过。
# 编译时允许的一条警告：runtime/hue_init.c 的 main 里变量 event 没有用到，它是原有的，与架构选择无关。
#
# 已知的情况：H-11 的 threads 100 0 /bin/sh 有时会停顿很久（几十秒到两分钟以上）。辅助程序的线程做完 newfstatat 之后
# 不停地调用 sched_yield 等主线程放行，每次调用都是两次系统调用停顿；跟踪器一次只处理 waitpid(-1) 先报告的那一个，
# 还没做完 newfstatat 的线程可能一直排不到，于是主线程等不到它们，整个进程停下来，直到碰巧排到为止。
# 这是跟踪循环本身的性质，与本脚本和 x86_64 的分支无关（修复方案 9.3 节 H-11 一行说的「辅助程序是否做到了这一点
# 没有核实」之外新看到的情况）。每条命令都有 120 秒的超时，超时按不通过报告。
set -uo pipefail
export LC_ALL=C

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"

usage() {
  cat <<'USAGE'
用法：scripts/test_trace_host.sh
       在本机（x86_64）编译 x86_64 的 hue-init 和 tests/helper/hue-test-helper.c，运行修复方案 9.3 节的 H-01 到 H-14。
USAGE
}

die() { echo "错误：$1" >&2; exit "$2"; }

if [ $# -gt 1 ]; then usage >&2; die "不接受参数" 2; fi
case "${1:-}" in
  "")        ;;
  -h|--help) usage; exit 0 ;;
  *)         usage >&2; die "不接受参数：$1" 2 ;;
esac
[ "$(uname -m)" = x86_64 ] || die "本机不是 x86_64（$(uname -m)），runtime/hue_init.c 的 x86_64 分支不能在这里运行" 2
command -v gcc >/dev/null 2>&1 || die "找不到 gcc" 2
command -v timeout >/dev/null 2>&1 || die "找不到 timeout" 2

# ---- 临时目录：镜像、四个环境变量的值、编译出的文件、用例的输出 --------------------------
work="$(mktemp -d "${TMPDIR:-/tmp}/hue-trace-test.XXXXXX")" || die "建不了临时目录" 2
trap 'rm -rf "$work"' EXIT
image="$work/image"
job_home="$work/job-home"
job_tmp="$work/job-tmp"
home_real="$work/home-real"
mkdir -p "$image/bin" "$job_home/proj" "$job_tmp" "$home_real" || die "在临时目录里建不了子目录" 2
for p in sh ls cat pwd echo sleep; do
  [ -f "/bin/$p" ] || die "本机没有 /bin/$p，复制不进镜像" 2
  cp "/bin/$p" "$image/bin/" || die "复制 /bin/$p 进镜像失败" 2
done

helper=/tmp/hue-test-helper   # 容器视角的路径；文件在 $job_tmp 里
out="$work/out"
err="$work/err"

# ---- 编译 ------------------------------------------------------------------------
echo "==> 编译 x86_64 的 hue-init 和 hue-test-helper（gcc -DHUE_HOST_TEST）"
cc_rc=0
gcc -O2 -Wall -Wextra -DHUE_HOST_TEST -I "$root/runtime" -o "$work/hue-init" \
    "$root/runtime/hue_init.c" "$root/runtime/hue_path.c" "$root/runtime/hue_pidtab.c" 2> "$work/cc-init.log" || cc_rc=1
gcc -O2 -Wall -Wextra -std=c11 -pthread -o "$job_tmp/hue-test-helper" \
    "$root/tests/helper/hue-test-helper.c" 2> "$work/cc-helper.log" || cc_rc=1
cat "$work/cc-init.log" "$work/cc-helper.log" | sed 's/^/    /'
[ "$cc_rc" = 0 ] || die "编译失败，编译器的输出见上" 1
# 除了允许的那一条，还有别的警告时不通过
other="$(cat "$work/cc-init.log" "$work/cc-helper.log" | grep 'warning:' | grep -vc "unused variable 'event'")"
if [ "$other" != 0 ]; then
  echo "    编译时有 $other 条新的警告（见上）" >&2
  exit 1
fi
echo "    编译出的 hue-init 只有变量 event 没有用到那一条原有的警告"

# ---- 运行一条命令 ------------------------------------------------------------------
# 运行 hue-init：run_hue <调试日志 1 或 0> <工作目录，写 - 表示临时目录> <命令>…
# 标准输出在 $out，标准错误在 $err，退出码在 run_rc。环境里只有 PATH 和 HUE 的几个变量。
hue_env=(env -i PATH=/bin "HUE_IMAGE_ROOT=$image" "HUE_JOB_HOME=$job_home" "HUE_JOB_TMP=$job_tmp"
         "HUE_HOME_REAL=$home_real")
run_hue() {
  local dbg="$1" dir="$2"
  shift 2
  run_rc=0
  [ "$dir" = - ] && dir="$work"
  if [ "$dbg" = 1 ]; then
    ( cd "$dir" && exec "${hue_env[@]}" HUE_TRACE_DEBUG=1 timeout -k 5 120 "$work/hue-init" "$@" ) \
      < /dev/null > "$out" 2> "$err" || run_rc=$?
  else
    ( cd "$dir" && exec "${hue_env[@]}" timeout -k 5 120 "$work/hue-init" "$@" ) \
      < /dev/null > "$out" 2> "$err" || run_rc=$?
  fi
}
hue_log_lines() { grep -c '^\[hue\]' "$err"; }   # 标准错误里以 [hue] 开头的行数
has_line() { grep -qF -- "$2" "$1"; }             # 文件 $1 里有没有含 $2 的行

# ---- 结果 ------------------------------------------------------------------------
req_pass=()
req_fail=()
rep_pass=()
rep_fail=()
# 一条用例的结果占一行；有原因时再占一行。req_result 用于 H-01 到 H-11，rep_result 用于只报告的 H-12 到 H-14：
#   req_result <编号> <通过|不通过|未运行> [原因]
#   rep_result <编号> <通过|不通过|未运行> [原因]
result_line() {
  printf '    %s：%s\n' "$1" "$2"
  [ -z "${3:-}" ] || printf '        说明：%s\n' "$3"
}
req_result() {
  result_line "$@"
  case "$2" in 通过) req_pass+=("$1") ;; *) req_fail+=("$1") ;; esac
}
rep_result() {
  result_line "$1" "$2（批次 3 之前的预期是不通过）" "${3:-}"
  case "$2" in 通过) rep_pass+=("$1") ;; *) rep_fail+=("$1") ;; esac
}
# 辅助程序有没有这个子命令：helper_has <子命令名>；helper_has_syscall <系统调用名>
helper_has() { "$job_tmp/hue-test-helper" --list | grep -qE "^  (syscall )?$1( |\$)"; }
helper_has_syscall() { "$job_tmp/hue-test-helper" --list | grep -qE "^  syscall $1 "; }

# 镜像里的文件和本机同一个程序的 inode：用来核对一次调用有没有被改写
image_ino_ls="$(stat -c %i "$image/bin/ls")"
image_ino_sh="$(stat -c %i "$image/bin/sh")"
host_ino_ls="$(stat -c %i /bin/ls)"

# ---- H-01 到 H-11：必须通过 --------------------------------------------------------

echo "==> H-01 hue-init /bin/echo hi"
run_hue 0 - /bin/echo hi
why=""
[ "$run_rc" = 0 ] || why+="退出码是 $run_rc；"
[ "$(cat "$out")" = hi ] || why+="标准输出不是 hi；"
[ "$(hue_log_lines)" = 0 ] || why+="没有打开日志时标准错误有 $(hue_log_lines) 行以 [hue] 开头；"
req_result H-01 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"

echo "==> H-02 hue-init /bin/ls /bin（镜像的 bin/ 里只有复制进去的几个文件）"
want="$(find "$image/bin" -mindepth 1 -maxdepth 1 -printf '%f\n' | sort)"
run_hue 1 - /bin/ls /bin
why=""
[ "$run_rc" = 0 ] || why+="退出码是 $run_rc；"
[ "$(sort "$out")" = "$want" ] || why+="列出的不是镜像 bin/ 里的文件（$(sort "$out" | tr '\n' ' ')）；"
has_line "$err" "sc-path /bin/ls → $image/bin/ls" || why+="日志里没有 sc-path /bin/ls → 镜像里的 bin/ls；"
req_result H-02 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"

echo "==> H-03 hue-init /bin/cat /tmp/h03.txt（文件放在 job-tmp 里）"
printf 'hue-h03\n' > "$job_tmp/h03.txt"
run_hue 0 - /bin/cat /tmp/h03.txt
why=""
[ "$run_rc" = 0 ] || why+="退出码是 $run_rc；"
[ "$(cat "$out")" = hue-h03 ] || why+="打印的不是 job-tmp 里那个文件的内容；"
req_result H-03 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"

echo "==> H-04 退出码：sh -c 'exit 7'、'exit 255'、'kill -TERM \$\$'、'kill -KILL \$\$'、'sleep 30 & exit 5'"
h04_ok=1
h04_why=""
n=0
for script in 'exit 7' 'exit 255' 'kill -TERM $$' 'kill -KILL $$' 'sleep 30 & exit 5'; do
  n=$((n + 1))
  case $n in 1) want=7 ;; 2) want=255 ;; 3) want=143 ;; 4) want=137 ;; 5) want=5 ;; esac
  start="$SECONDS"
  run_hue 0 - /bin/sh -c "$script"
  took=$((SECONDS - start))
  if [ "$run_rc" != "$want" ]; then
    h04_ok=0
    h04_why+="第 $n 条的退出码是 $run_rc，应当是 $want；"
  elif [ "$n" = 5 ] && [ "$took" -ge 20 ]; then
    h04_ok=0
    h04_why+="第 5 条用了 $took 秒，没有不等后台的 sleep 就返回；"
  fi
done
req_result H-04 "$([ "$h04_ok" = 1 ] && echo 通过 || echo 不通过)" "${h04_why%;}"

echo "==> H-05 信号：辅助程序 sigtrap；sh -c 'trap \"echo caught\" USR1; kill -USR1 \$\$; echo done'"
if helper_has sigtrap; then
  run_hue 0 - "$helper" sigtrap
  why=""
  [ "$run_rc" = 0 ] || why+="sigtrap 的退出码是 $run_rc；"
  grep -qE '^sigtrap kill ret=0 errno=0 survived$' "$out" || why+="sigtrap 没有打印 survived 那一行；"
  run_hue 0 - /bin/sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo done'
  [ "$run_rc" = 0 ] || why+="trap 的退出码是 $run_rc；"
  [ "$(cat "$out")" = "caught
done" ] || why+="trap 那一条打印的不是 caught 和 done；"
  req_result H-05 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"
else
  req_result H-05 未运行 "辅助程序没有 sigtrap 子命令"
fi

echo "==> H-06 辅助程序 openat-long 4096（修复方案 3.5）"
if helper_has openat-long; then
  run_hue 0 - "$helper" openat-long 4096
  why=""
  [ "$run_rc" = 0 ] || why+="辅助程序的退出码是 $run_rc；"
  grep -qE '^openat-long openat ret=-1 errno=ENAMETOOLONG len=4096$' "$out" || why+="openat 没有返回 ENAMETOOLONG；"
  [ "$(grep -c 'path too long, not rewritten' "$err")" = 1 ] || why+="标准错误里 path too long 的日志不是一行；"
  req_result H-06 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"
else
  req_result H-06 未运行 "辅助程序没有 openat-long 子命令"
fi

echo "==> H-07 HUE_IMAGE_ROOT 取 4096 个字节的值，运行 hue-init /bin/echo hi（修复方案 3.15）"
long="$(head -c 4096 /dev/zero | tr '\0' a)"
run_rc=0
( cd "$work" && exec env -i PATH=/bin "HUE_IMAGE_ROOT=$long" "HUE_JOB_HOME=$job_home" "HUE_JOB_TMP=$job_tmp" \
    "HUE_HOME_REAL=$home_real" timeout -k 5 120 "$work/hue-init" /bin/echo hi ) < /dev/null > "$out" 2> "$err" || run_rc=$?
why=""
[ "$run_rc" = 1 ] || why+="退出码是 $run_rc；"
[ "$(cat "$out")" = "" ] || why+="echo 运行了；"
[ "$(cat "$err")" = "[hue] HUE_IMAGE_ROOT is too long, not started" ] || why+="标准错误不是那一行 HUE_IMAGE_ROOT is too long；"
req_result H-07 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why%;}"

echo "==> H-08 sh -c 'cd /tmp && /bin/pwd'、'cd / && /bin/pwd'、'cd /root/proj && /bin/pwd'（修复方案 3.8）"
h08_ok=1
h08_why=""
n=0
for want in /tmp / /root/proj; do
  n=$((n + 1))
  run_hue 0 - /bin/sh -c "cd $want && /bin/pwd"
  if [ "$run_rc" != 0 ] || [ "$(cat "$out")" != "$want" ]; then
    h08_ok=0
    h08_why+="第 $n 条打印的是「$(cat "$out")」，应当是 $want；"
  fi
done
req_result H-08 "$([ "$h08_ok" = 1 ] && echo 通过 || echo 不通过)" "${h08_why%;}"

echo "==> H-09 辅助程序 vfork-fstat /bin/sh；spawn /bin/echo hello（修复方案 3.8）"
if helper_has vfork-fstat && helper_has spawn; then
  h09_ok=1
  h09_why=""
  run_hue 1 - "$helper" vfork-fstat /bin/sh
  [ "$run_rc" = 0 ] || { h09_ok=0; h09_why+="vfork-fstat 的退出码是 $run_rc；"; }
  grep -qE "^vfork-fstat newfstatat ret=0 errno=0 .* ino=$image_ino_sh( |\$)" "$out" \
    || { h09_ok=0; h09_why+="vfork-fstat 得到的不是镜像里 bin/sh 的 inode；"; }
  has_line "$err" "sc-path /bin/sh → $image/bin/sh" \
    || { h09_ok=0; h09_why+="日志里没有子进程的 sc-path /bin/sh；"; }
  run_hue 1 - "$helper" spawn /bin/echo hello
  [ "$run_rc" = 0 ] || { h09_ok=0; h09_why+="spawn 的退出码是 $run_rc；"; }
  has_line "$out" hello || { h09_ok=0; h09_why+="spawn 的子进程没有打印 hello；"; }
  # 子进程被跟踪的依据：日志里有它的行（带它的进程号的行，或者它的 execve 没有改写时的 scratch poke failed）
  main_pid="$(sed -n 's/^\[hue\] child \([0-9]*\) initial stop.*/\1/p' "$err" | head -n 1)"
  child_lines="$(awk -v m="$main_pid" 'match($0, /pid=[0-9]+/) { if (substr($0, RSTART + 4, RLENGTH - 4) != m) n++ } END { print n + 0 }' "$err")"
  poke_lines="$(grep -c 'scratch poke failed' "$err")"
  [ $((child_lines + poke_lines)) -ge 1 ] || { h09_ok=0; h09_why+="日志里没有 spawn 子进程的行，它没有被跟踪；"; }
  req_result H-09 "$([ "$h09_ok" = 1 ] && echo 通过 || echo 不通过)" "${h09_why%;}"
else
  req_result H-09 未运行 "辅助程序没有 vfork-fstat 或 spawn 子命令"
fi

echo "==> H-10 HUE_TRACE_DEBUG=1 运行 H-02，看日志里 PTRACE_GET_SYSCALL_INFO 返回值的那一行（修复方案 3.7）"
run_hue 1 - /bin/ls /bin
ret="$(sed -n 's/^.*PTRACE_GET_SYSCALL_INFO ret=\(-\{0,1\}[0-9]*\).*$/\1/p' "$err" | head -n 1)"
why=""
[ "$run_rc" = 0 ] || why+="退出码是 $run_rc；"
if [ -z "$ret" ]; then
  why+="日志里没有 PTRACE_GET_SYSCALL_INFO 返回值的那一行；"
elif [ "$ret" -le 0 ]; then
  why+="返回值是 $ret，不是大于 0 的数；"
fi
req_result H-10 "$([ -z "$why" ] && echo 通过 || echo 不通过)" "${why:-返回值是 $ret}"

echo "==> H-11 辅助程序 fork-getcwd 100；threads 100 0 /bin/sh（在 job-home/proj 里运行；修复方案 3.9、3.7）"
if helper_has fork-getcwd && helper_has threads; then
  h11_ok=1
  h11_why=""
  run_hue 0 "$job_home/proj" "$helper" fork-getcwd 100
  [ "$run_rc" = 0 ] || { h11_ok=0; h11_why+="fork-getcwd 的退出码是 $run_rc；"; }
  n="$(grep -cE '^fork-getcwd\[[0-9]+\] getcwd ret=[0-9]+ errno=0 path=/root/proj$' "$out")"
  [ "$n" = 100 ] || { h11_ok=0; h11_why+="fork-getcwd 的 100 个进程里有 $n 个打印 /root/proj；"; }
  has_line "$out" "fork-getcwd children=100 failed=0" || { h11_ok=0; h11_why+="fork-getcwd 的汇总行不是 children=100 failed=0；"; }
  run_hue 0 "$job_home/proj" "$helper" threads 100 0 /bin/sh
  [ "$run_rc" = 0 ] || { h11_ok=0; h11_why+="threads 的退出码是 $run_rc；"; }
  n="$(grep -cE "^threads\[[0-9]+\] newfstatat ret=0 errno=0 .* ino=$image_ino_sh( |\$)" "$out")"
  [ "$n" = 100 ] || { h11_ok=0; h11_why+="threads 的 100 个线程里有 $n 个得到镜像里 bin/sh 的 inode；"; }
  has_line "$out" "threads canary static=ok heap=ok stack=ok" || { h11_ok=0; h11_why+="threads 的 canary 不都是 ok；"; }
  req_result H-11 "$([ "$h11_ok" = 1 ] && echo 通过 || echo 不通过)" "${h11_why%;}"
else
  req_result H-11 未运行 "辅助程序没有 fork-getcwd 或 threads 子命令"
fi

# ---- H-12 到 H-14：只报告 ---------------------------------------------------------

echo "==> H-12 辅助程序 syscall renameat、symlinkat、linkat、truncate、fchmodat，路径都在 /tmp/<目录>/ 下（修复方案 3.10）"
# 容器视角的目录是 /tmp/hue-h12-<进程号>，物理位置是 job-tmp 之下的同名目录；本机的 /tmp 里不建这个目录，
# 没有被改写的调用于是以 ENOENT 失败。f 的权限原是 644，a 是 renameat 的旧名字。
h12="hue-h12-$$"
while [ -e "/tmp/$h12" ]; do h12="x$h12"; done
mkdir -p "$job_tmp/$h12"
printf 'a\n' > "$job_tmp/$h12/a"
printf 'f\n' > "$job_tmp/$h12/f"
chmod 644 "$job_tmp/$h12/f"
h12_syscalls=yes
for s in renameat symlinkat linkat truncate fchmodat; do helper_has_syscall "$s" || h12_syscalls=no; done
if [ "$h12_syscalls" = yes ]; then
  h12_ok=1
  h12_why=""
  run_hue 1 - "$helper" syscall truncate "/tmp/$h12/t" 0
  [ -f "$job_tmp/$h12/t" ] || { h12_ok=0; h12_why+="truncate 没有作用在 job-tmp 里的文件上；"; echo "    truncate：文件没有落在 job-tmp 里"; }
  run_hue 1 - "$helper" syscall fchmodat cwd "/tmp/$h12/f" 0600
  [ "$(stat -c %a "$job_tmp/$h12/f")" = 600 ] || { h12_ok=0; h12_why+="fchmodat 没有作用在 job-tmp 里的文件上；"; echo "    fchmodat：job-tmp 里的文件权限还是 $(stat -c %a "$job_tmp/$h12/f")"; }
  run_hue 1 - "$helper" syscall renameat cwd "/tmp/$h12/a" cwd "/tmp/$h12/b"
  { [ -f "$job_tmp/$h12/b" ] && [ ! -e "$job_tmp/$h12/a" ]; } || { h12_ok=0; h12_why+="renameat 之后文件不在 job-tmp 里的新名字下；"; echo "    renameat：文件没有改名到 job-tmp 里的 b"; }
  # 一次调用改写两个路径时，日志里两条 sc-path 的翻译结果不同
  has_line "$err" "sc-path /tmp/$h12/a → $job_tmp/$h12/a" && has_line "$err" "sc-path /tmp/$h12/b → $job_tmp/$h12/b" \
    || { h12_ok=0; h12_why+="renameat 的两个路径不都被改写；"; echo "    renameat：日志里没有两条翻译结果不同的 sc-path"; }
  run_hue 1 - "$helper" syscall symlinkat "/tmp/$h12/target" cwd "/tmp/$h12/link"
  [ "$(readlink "$job_tmp/$h12/link" 2>/dev/null)" = "$job_tmp/$h12/target" ] \
    || { h12_ok=0; h12_why+="symlinkat 的链接没有建在 job-tmp 里、指向 job-tmp 里的目标；"; echo "    symlinkat：链接没有建在 job-tmp 里"; }
  run_hue 1 - "$helper" syscall linkat cwd "/tmp/$h12/f" cwd "/tmp/$h12/h"
  [ -f "$job_tmp/$h12/h" ] || { h12_ok=0; h12_why+="linkat 的硬链接没有建在 job-tmp 里；"; echo "    linkat：硬链接没有建在 job-tmp 里"; }
  rep_result H-12 "$([ "$h12_ok" = 1 ] && echo 通过 || echo 不通过)" "${h12_why%;}"
else
  rep_result H-12 未运行 "辅助程序没有 syscall renameat、symlinkat、linkat、truncate、fchmodat 这几项"
fi

echo "==> H-13 辅助程序 thread 32768 /bin/ls（修复方案 3.11 第一阶段）"
if helper_has thread; then
  run_hue 0 - "$helper" thread 32768 /bin/ls
  # 预期不改写：得到的是本机 /bin/ls 的 inode，三块 canary 都完好。标准错误里那一行报告的写法随 3.11 确定，这里不核对。
  if [ "$run_rc" = 0 ] && grep -qE "^thread newfstatat ret=0 errno=0 .* ino=$host_ino_ls( |\$)" "$out" \
      && has_line "$out" "canary static=ok heap=ok stack=ok"; then
    rep_result H-13 通过
  else
    rep_result H-13 不通过 "$([ "$run_rc" = 0 ] || echo "退出码是 $run_rc；")$(grep -qE "^thread newfstatat ret=0 errno=0 .* ino=$image_ino_ls( |\$)" "$out" && echo '小栈线程里的 newfstatat 被改写了，得到的是镜像里的 inode' || echo '小栈线程里的 newfstatat 没有得到本机 /bin/ls 的 inode，或者 canary 被改坏')"
  fi
else
  rep_result H-13 未运行 "辅助程序没有 thread 子命令"
fi

echo "==> H-14 辅助程序 openat-eof（修复方案 3.14）"
if helper_has openat-eof; then
  run_hue 0 - "$helper" openat-eof
  # 预期不改写，openat 返回 EFAULT。标准错误里那一行日志的写法随 3.14 确定，这里不核对。
  if [ "$run_rc" = 0 ] && grep -qE '^openat-eof openat ret=-1 errno=EFAULT ' "$out"; then
    rep_result H-14 通过
  else
    rep_result H-14 不通过 "$([ "$run_rc" = 0 ] || echo "退出码是 $run_rc；")openat 返回的是 $(sed -n 's/^openat-eof openat ret=-\{0,1\}[0-9]* \(errno=[A-Z0-9]*\).*$/\1/p' "$out")，不是 EFAULT"
  fi
else
  rep_result H-14 未运行 "辅助程序没有 openat-eof 子命令"
fi

# ---- 汇总 ------------------------------------------------------------------------
list() { printf '%s ' "$@"; echo; }
echo "==> 汇总"
echo "    H-01 到 H-11：通过 ${#req_pass[@]}，不通过或未运行 ${#req_fail[@]}"
[ "${#req_fail[@]}" = 0 ] || echo "    不通过或未运行的：$(list "${req_fail[@]}")"
[ "${#rep_pass[@]}" = 0 ] || echo "    只报告的用例里通过的有：$(list "${rep_pass[@]}")"
[ "${#rep_fail[@]}" = 0 ] || echo "    只报告的用例里不通过或未运行的有：$(list "${rep_fail[@]}")（批次 3 之前的预期是不通过）"
if [ "${#req_fail[@]}" = 0 ]; then
  echo "==> H-01 到 H-11 全部通过"
  exit 0
fi
echo "==> H-01 到 H-11 有不通过或未运行的" >&2
exit 1
