#!/usr/bin/env bash
# 编译 HUE 运行时的两个产物，用 DevEco Studio 自带的 OpenHarmony SDK（clang，目标 aarch64-linux-ohos）交叉编译。
#
# 用法：scripts/build.sh             编译 dist/hue-init 和 dist/libhueshim.so，写 dist/SHA256SUMS
#       scripts/build.sh --check     不编译；核对 dist/ 里两个产物的架构、依赖的共享库、导出的符号
#       scripts/build.sh --sign      编译后给 hue-init 签名，签名后的文件另存为 dist/hue-init.signed，
#                                    未签名的两个产物照常保留，写 dist/SHA256SUMS
#
# 产物（都在 dist/）：
#   hue-init         路径转换跟踪器（runtime/hue_init.c、runtime/hue_path.c、runtime/hue_pidtab.c），可执行文件，未签名
#   libhueshim.so    LD_PRELOAD 垫片（runtime/hue_shim.c），共享库，不单独签名
#   hue-init.signed  hue-init 签名后的那一份，只有 --sign 才生成；打进安装包的是这一份
#   SHA256SUMS       dist/ 里各个产物的 SHA-256，每行「哈希  文件名」；在 dist/ 里运行 sha256sum -c SHA256SUMS 核对
#
# 编译出来的文件先在临时目录里核对，核对通过的才放进 dist/；中途失败时 dist/ 保持原样。
#
# 运行时的版本号取自仓库根目录的 VERSION 文件，编译 hue-init 时用 -DHUE_VERSION="<版本号>" 传给编译器，
# hue-init --version 把它和接口的版本打印成一行「hue-init runtime=<版本号> interface=<接口的版本>」。
#
# 签名（--sign）用 DevEco Studio 自带的 binary-sign-tool，约定与 ohpcd-runner 的 scripts/sign-ohos.sh 相同：
#   自签（缺省）  没有给出证书变量时用 -selfSign 1。打进安装包的 hue-init 是自签名的。
#   证书签名      同时给出下面三个环境变量时启用，变量名与 ohpcd-runner 相同：
#     OHPCD_SIGN_CERTFILE     证书链文件（.cer）
#     OHPCD_SIGN_KEYSTORE     密钥库文件（.p12）
#     OHPCD_SIGN_KEYALIAS     密钥别名
#     OHPCD_SIGN_KEYPWD、OHPCD_SIGN_KEYSTOREPWD   口令；密钥库和密钥没有口令时不设
#   三个证书变量只要给出了任何一个，就必须三个齐全，否则停止，不退回自签。证书与口令只从环境变量读。
#   签名工具只接受命令行参数形式的口令，没有经文件或标准输入传口令的选项——签名的那一小段时间里，同一台
#   电脑上同一用户的别的进程在进程列表里看得到它。签名要在自己的开发机上做，不要在多人共用的机器上做。
#   签名后用 display-sign 读回：自签的结果应是自签，证书签名的结果应不是自签；对不上按失败处理。
#
# DevEco Studio 的安装目录：先看环境变量 DEVECO_HOME，再看几个常见安装位置，用第一个带 OpenHarmony SDK 的。
# 退出码：0 成功；1 编译、核对或签名失败；2 用法错误；4 找不到 DevEco Studio 里的工具；
#         5 证书签名的环境变量没有给齐，或它指向的文件不存在。
set -euo pipefail
export LC_ALL=C

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"
dist="$root/dist"

usage() {
  cat <<'USAGE'
用法：scripts/build.sh            编译 dist/hue-init 和 dist/libhueshim.so，写 dist/SHA256SUMS
      scripts/build.sh --check    不编译，核对 dist/ 里两个产物的架构、依赖的共享库、导出的符号
      scripts/build.sh --sign     编译后给 hue-init 签名，签名后的文件是 dist/hue-init.signed，再写 dist/SHA256SUMS
USAGE
}

die() { echo "错误：$1" >&2; exit "$2"; }

# 交给 DevEco Studio 工具的路径：Windows 上换成 C:/ 形式，其他系统原样；空串原样返回
to_tool() { if [ -n "$1" ] && command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }
# 用户在环境变量里给出的路径：Windows 上换成 /c/ 形式，其他系统原样；空串原样返回
to_unix() { if [ -n "$1" ] && command -v cygpath >/dev/null 2>&1; then cygpath -u "$1"; else printf '%s\n' "$1"; fi; }

if [ $# -gt 1 ]; then usage >&2; die "只接受一个参数" 2; fi
mode=build
case "${1:-}" in
  "")       mode=build ;;
  --check)  mode=check ;;
  --sign)   mode=sign ;;
  -h|--help) usage; exit 0 ;;
  *)        usage >&2; die "未知参数：$1" 2 ;;
esac

# ---- 找 DevEco Studio 和工具 --------------------------------------------------
# 安装目录的判据：OpenHarmony SDK 的编译工具和签名工具都在。依次看环境变量 DEVECO_HOME 指的目录
# 和几个常见安装位置，用第一个符合的；脚本会把它打印出来
is_deveco() {
  [ -d "$1/sdk/default/openharmony/native/llvm/bin" ] && [ -f "$1/sdk/default/openharmony/toolchains/lib/binary-sign-tool.jar" ]
}
deveco=""
for d in "${DEVECO_HOME:-}" "/c/Program Files/Huawei/DevEco Studio" "/c/DevEco Studio" "${LOCALAPPDATA:+$(to_unix "$LOCALAPPDATA")/Huawei/DevEco Studio}"; do
  [ -n "$d" ] || continue
  d="$(to_unix "$d")"
  if is_deveco "$d"; then deveco="$d"; break; fi
done
[ -n "$deveco" ] || die "找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录" 4
echo "==> DevEco Studio：$deveco"

sdk="$deveco/sdk/default/openharmony"
# 工具在 Windows 上带 .exe 后缀
pick() {
  if [ -x "$1.exe" ]; then printf '%s\n' "$1.exe"
  elif [ -x "$1" ]; then printf '%s\n' "$1"
  fi
}
cc="$(pick "$sdk/native/llvm/bin/clang")"
readelf="$(pick "$sdk/native/llvm/bin/llvm-readelf")"
nm="$(pick "$sdk/native/llvm/bin/llvm-nm")"

need_tools() {
  local missing=()
  [ -n "$readelf" ] && [ -n "$nm" ] || missing+=("llvm-readelf、llvm-nm")
  if [ "$mode" != check ]; then
    [ -n "$cc" ] || missing+=("clang")
    [ -d "$sdk/native/sysroot" ] || missing+=("sysroot")
  fi
  if [ "$mode" = sign ]; then
    jar="$sdk/toolchains/lib/binary-sign-tool.jar"
    java="$(pick "$deveco/jbr/bin/java")"
    { [ -f "$jar" ] && [ -n "$java" ]; } || missing+=("binary-sign-tool.jar、jbr 里的 java")
  fi
  if [ "${#missing[@]}" -ne 0 ]; then
    local list; list="$(printf '%s、' "${missing[@]}")"
    die "DevEco Studio 里找不到 ${list%,}（安装目录：$deveco）" 4
  fi
}

# ---- 核对：架构、类型、依赖的共享库、导出的动态符号 ----------------------------
# libhueshim.so 导出的函数：runtime/hue_shim.c 里定义的垫片函数
shim_functions="open openat creat mkdir mkdirat unlink unlinkat rmdir rename symlink link chmod chown lchown
truncate stat lstat access faccessat readlink opendir readdir rewinddir closedir execve fopen"

check_fail=0
ok()  { printf '    ok    %s\n' "$1"; }
bad() { printf '    不符合 %s\n' "$1" >&2; check_fail=1; }

# 输出文本里「名字: 值」这一行的值
field() { printf '%s\n' "$1" | sed -n "s/^ *$2: *//p" | head -n 1; }

# 已定义的动态符号，排序后放在一行，空格分隔
exported_symbols() {
  "$nm" -D --defined-only "$1" | awk 'NF >= 3 { print $3 }' | sort | tr '\n' ' ' | sed 's/ $//'
}

check_elf() {  # check_elf <文件> <显示名> exe|so
  local f="$1" name="$2" kind="$3"
  local hdr ph dyn interp needed exported want le
  [ -f "$f" ] || { bad "$name 不存在"; return 0; }
  hdr="$("$readelf" -h "$f" 2>&1)" || { bad "$name 读不出 ELF 头"; return 0; }
  le=0; case "$(field "$hdr" Data)" in *"little endian"*) le=1 ;; esac
  if [ "$(field "$hdr" Class)" = ELF64 ] && [ "$le" = 1 ] && [ "$(field "$hdr" Machine)" = AArch64 ]; then
    ok "$name 的架构：ELF64，小端，AArch64"
  else
    bad "$name 的架构：预期 ELF64、小端、AArch64，实际 $(field "$hdr" Class)、$(field "$hdr" Data)、$(field "$hdr" Machine)"
  fi

  ph="$("$readelf" -l "$f" 2>&1)" || { bad "$name 读不出程序头"; return 0; }
  interp="$(printf '%s\n' "$ph" | sed -n 's/.*Requesting program interpreter: \(.*\)\]$/\1/p' | head -n 1)"
  if [ "$kind" = exe ]; then
    if [ "$interp" = /lib/ld-musl-aarch64.so.1 ]; then
      ok "$name 的类型：可执行文件（程序解释器 $interp）"
    else
      bad "$name 的类型：预期程序解释器为 /lib/ld-musl-aarch64.so.1 的可执行文件，实际 ${interp:+程序解释器 $interp}${interp:-没有程序解释器}"
    fi
  else
    if [ -z "$interp" ]; then ok "$name 的类型：共享库"
    else bad "$name 的类型：预期没有程序解释器的共享库，实际带程序解释器 $interp"; fi
  fi

  dyn="$("$readelf" -d "$f" 2>&1)" || { bad "$name 读不出动态段"; return 0; }
  needed="$(printf '%s\n' "$dyn" | sed -n 's/^.* (NEEDED) .* \[\([^]]*\)\]$/\1/p' | sort | tr '\n' ' ' | sed 's/ $//')"
  if [ "$needed" = libc.so ]; then
    ok "$name 依赖的共享库：$needed"
  else
    bad "$name 依赖的共享库：预期 libc.so，实际 ${needed:-没有}"
  fi

  exported="$(exported_symbols "$f")" || { bad "$name 的动态符号读不出来"; return 0; }
  if [ "$kind" = exe ]; then
    if [ "$exported" = "_fini _init" ]; then
      ok "$name 导出的动态符号：_init、_fini（程序自己的函数不导出）"
    else
      bad "$name 导出的动态符号：预期 _init、_fini，实际 ${exported:-没有}"
    fi
    if "$nm" --defined-only "$f" | awk '{ print $3 }' | grep -qx main; then
      ok "$name 的符号表：保留（含 main）"
    else
      bad "$name 的符号表：没有 main（被裁剪了）"
    fi
  else
    want="$(printf '%s\n' _init _fini $shim_functions | sort | tr '\n' ' ' | sed 's/ $//')"
    if [ "$exported" = "$want" ]; then
      ok "$name 导出的动态符号：垫片函数共 $(printf '%s\n' $shim_functions | wc -w) 个，另有 _init、_fini"
    else
      bad "$name 导出的动态符号与垫片函数不符"
      printf '          预期 %s\n          实际 %s\n' "$want" "${exported:-没有}" >&2
    fi
  fi
  return 0
}

check_outputs() {  # check_outputs <目录>
  echo "==> 核对 $1"
  check_elf "$1/hue-init" hue-init exe
  check_elf "$1/libhueshim.so" libhueshim.so so
  if [ "$check_fail" = 0 ]; then echo "    核对通过"; else echo "    核对不通过" >&2; fi
  [ "$check_fail" = 0 ]
}

# ---- 编译 ----------------------------------------------------------------------
compile() {  # compile <输出文件> <其余编译参数…> -- <源文件>…
  local out="$1"
  shift
  local flags=()
  while [ "$1" != -- ]; do flags+=("$1"); shift; done
  shift  # 去掉 --，剩下的参数都是源文件
  local srcs=()
  for src in "$@"; do srcs+=("$(to_tool "$src")"); done
  echo "==> 编译 ${out##*/}（aarch64-linux-ohos）"
  ( cd "$work" && "$cc" --target=aarch64-linux-ohos --sysroot="$(to_tool "$sdk/native/sysroot")" "${flags[@]}" -o "$(to_tool "$out")" "${srcs[@]}" ) \
    || die "编译 ${out##*/} 失败，编译器的输出见上" 1
}

# ---- 签名 ----------------------------------------------------------------------
# 输出 certificate、self-sign、none；签名工具没有给出结论时输出 unknown
signature_of() {
  local info
  info="$("$java" -jar "$(to_tool "$jar")" display-sign -inFile "$(to_tool "$1")" 2>&1 || true)"
  if ! printf '%s\n' "$info" | grep -q -F 'code signature is'; then echo unknown
  elif printf '%s\n' "$info" | grep -q -F 'code signature is not found'; then echo none
  elif printf '%s\n' "$info" | grep -q -F 'self-sign'; then echo self-sign
  else echo certificate; fi
}

# 按环境变量决定签名方式，结果放在 sign_kind：三个证书变量都没有给时是 self-sign；
# 给出了任何一个时必须三个齐全、文件存在，才是 certificate
sign_variables() {
  cert="$(to_unix "${OHPCD_SIGN_CERTFILE:-}")"
  store="$(to_unix "${OHPCD_SIGN_KEYSTORE:-}")"
  key_alias="${OHPCD_SIGN_KEYALIAS:-}"
  key_pwd="${OHPCD_SIGN_KEYPWD:-}"
  store_pwd="${OHPCD_SIGN_KEYSTOREPWD:-}"
  if [ -z "$cert" ] && [ -z "$store" ] && [ -z "$key_alias" ]; then sign_kind=self-sign; return 0; fi
  if [ -z "$cert" ] || [ -z "$store" ] || [ -z "$key_alias" ]; then
    die "证书签名要同时给出 OHPCD_SIGN_CERTFILE、OHPCD_SIGN_KEYSTORE、OHPCD_SIGN_KEYALIAS；不退回自签" 5
  fi
  [ -f "$cert" ] || die "证书链文件不存在：OHPCD_SIGN_CERTFILE" 5
  [ -f "$store" ] || die "密钥库文件不存在：OHPCD_SIGN_KEYSTORE" 5
  sign_kind=certificate
}

sign_one() {  # sign_one <输入文件> <输出文件>
  local in="$1" out="$2" rc=0 log shown got
  local args
  args=(sign -inFile "$(to_tool "$in")" -outFile "$(to_tool "$out")")
  if [ "$sign_kind" = certificate ]; then
    echo "==> 证书签名 ${in##*/} → ${out##*/}"
    args+=(-keyAlias "$key_alias" -signAlg SHA256withECDSA -appCertFile "$(to_tool "$cert")" -keystoreFile "$(to_tool "$store")")
    # 口令只经环境变量来，只交给签名工具；下面的输出里换成星号
    [ -z "$key_pwd" ] || args+=(-keyPwd "$key_pwd")
    [ -z "$store_pwd" ] || args+=(-keystorePwd "$store_pwd")
  else
    echo "==> 自签 ${in##*/} → ${out##*/}"
    args+=(-selfSign 1)
  fi
  rm -f "$out"
  log="$("$java" -jar "$(to_tool "$jar")" "${args[@]}" 2>&1)" || rc=$?
  shown="$log"
  [ -z "$key_pwd" ] || shown="${shown//"$key_pwd"/***}"
  [ -z "$store_pwd" ] || shown="${shown//"$store_pwd"/***}"
  printf '%s\n' "$shown" | tail -n 3 | sed 's/^/    /'
  if [ "$rc" != 0 ] || [ ! -s "$out" ] || ! printf '%s\n' "$log" | grep -qi 'success'; then
    die "签名失败：${in##*/}（binary-sign-tool 退出码 $rc）" 1
  fi
  got="$(signature_of "$out")"
  [ "$got" = "$sign_kind" ] || die "签名结果与预期不符：${out##*/} 按 $sign_kind 方式签名，读回的是 $got" 1
  echo "    签名已核对：$got"
}

# ---- 主流程 --------------------------------------------------------------------
case "$mode" in
  check)
    need_tools
    check_outputs "$dist" || die "dist/ 里的产物不符合预期；还没有产物时先运行 scripts/build.sh" 1
    ;;

  build|sign)
    need_tools
    command -v sha256sum >/dev/null 2>&1 || die "找不到 sha256sum，写不了 SHA256SUMS" 1
    if [ "$mode" = sign ]; then sign_variables; fi

    work="$(mktemp -d "${TMPDIR:-/tmp}/ohpcd-hue-build.XXXXXX")" || die "建不了临时目录" 1
    trap 'rm -rf "$work"' EXIT

    # 运行时的版本号：VERSION 文件的内容，去掉回车。只接受数字、字母、点、加号和减线组成的版本号，
    # 它要放进 -DHUE_VERSION="…" 里交给编译器
    [ -f "$root/VERSION" ] || die "找不到仓库根目录的 VERSION 文件" 1
    version="$(tr -d '\r' < "$root/VERSION")"
    case "$version" in
      ''|*[!0-9A-Za-z.+-]*) die "VERSION 文件的内容不是版本号：只能是数字、字母、点、加号和减线" 1 ;;
    esac
    echo "==> 运行时的版本号：$version（VERSION 文件）"

    compile "$work/hue-init" -O2 "-DHUE_VERSION=\"$version\"" -- "$root/runtime/hue_init.c" "$root/runtime/hue_path.c" "$root/runtime/hue_pidtab.c"
    compile "$work/libhueshim.so" -D__MUSL__ -O2 -fPIC -shared -ldl -- "$root/runtime/hue_shim.c"
    check_outputs "$work" || die "刚编译出的产物不符合预期，dist/ 没有改动" 1

    # 这次要放进 dist/ 的文件
    names=(hue-init libhueshim.so)
    if [ "$mode" = sign ]; then
      sign_one "$work/hue-init" "$work/hue-init.signed"
      names+=(hue-init.signed)
    fi

    mkdir -p "$dist" || die "建不了 dist/" 1
    for n in "${names[@]}"; do cp "$work/$n" "$dist/$n" || die "写不了 dist/$n" 1; done
    # 每行「哈希  文件名」，两个空格。逐行自己写：Windows 上的 sha256sum 会在文件名前加一个 *（二进制方式的标记），
    # 这里不输出它，让这个文件在各个平台上都是同一种写法
    sums=""
    for n in "${names[@]}"; do
      h="$(cd "$dist" && sha256sum "$n" | awk '{ print $1 }')" || die "算不出 dist/$n 的 SHA-256" 1
      sums+="$h  $n"$'\n'
    done
    printf '%s' "$sums" > "$dist/SHA256SUMS" || die "写不了 dist/SHA256SUMS" 1

    echo "==> 产物在 dist/"
    ( cd "$dist" && ls -l "${names[@]}" | awk '{ printf "    %-17s %7d 字节\n", $NF, $5 }' && sed 's/^/    /' SHA256SUMS )
    if [ "$mode" = sign ]; then
      echo "    hue-init.signed 的签名方式：$sign_kind；打进安装包的是这一份"
    else
      echo "    （未签名：要签名用 scripts/build.sh --sign）"
      if [ -f "$dist/hue-init.signed" ]; then
        echo "    注意：dist/hue-init.signed 是以前运行 --sign 留下的，与这次的编译结果不对应，也不在这次的 SHA256SUMS 里"
      fi
    fi
    ;;
esac
