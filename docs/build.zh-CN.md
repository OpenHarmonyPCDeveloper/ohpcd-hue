# 构建

[English](build.md) | [简体中文](build.zh-CN.md)

怎样编译、核对、签名 `hue-init` 和 `libhueshim.so`，以及北辰终端 PolarisTerm 怎样取用它们。

## 1. 需要的环境

- DevEco Studio，带 OpenHarmony SDK。脚本用到它的这几部分：
  - `sdk/default/openharmony/native/llvm/bin` 下的 `clang`、`llvm-readelf`、`llvm-nm`；
  - `sdk/default/openharmony/native/sysroot`；
  - 签名工具 `sdk/default/openharmony/toolchains/lib/binary-sign-tool.jar`，以及 `jbr` 目录里的 Java 运行时。只有 `--sign` 用到它们。
- 脚本先看环境变量 `DEVECO_HOME` 指向的目录，再看几个常见的安装位置，用第一个带 OpenHarmony SDK 的，并把它打印出来。
- Bash 和 `sha256sum`。在 Windows 上用 Git Bash 运行。

## 2. 编译

在仓库根目录运行：

```bash
scripts/build.sh
```

| 产物 | 源文件 | 传给 `clang` 的参数（`<sysroot>` 是 SDK 的 sysroot 目录） |
|---|---|---|
| `dist/hue-init` | `runtime/hue_init.c`、`runtime/hue_path.c` | `--target=aarch64-linux-ohos --sysroot=<sysroot> -O2 -DHUE_VERSION="<VERSION 文件的内容>"` |
| `dist/libhueshim.so` | `runtime/hue_shim.c` | `--target=aarch64-linux-ohos --sysroot=<sysroot> -D__MUSL__ -O2 -fPIC -shared -ldl` |

- 两个产物都是 AArch64 的 ELF 文件，动态链接系统的 `libc.so`。`hue-init` 是可执行文件，程序解释器是 `/lib/ld-musl-aarch64.so.1`；`libhueshim.so` 是共享库。
- 产物不裁剪，保留符号表。
- 新编译出的文件先放在临时目录里，按第 3 节的内容核对，通过的才写进 `dist/`。任何一步失败时 `dist/` 保持原样，脚本返回非 0。
- `dist/SHA256SUMS` 记录 `dist/` 里各个产物的 SHA-256，每行是「哈希、两个空格、文件名」。在 `dist/` 里运行 `sha256sum -c SHA256SUMS` 核对。
- `dist/` 不进仓库。
- 这条命令不签名。要在设备上运行的 `hue-init` 用 `--sign` 生成签名后的那一份（第 4 节）。`dist/` 里有以前运行 `--sign` 留下的 `hue-init.signed` 时，这条命令不动它，`SHA256SUMS` 也不记录它，脚本会给出提示。

## 3. 核对

```bash
scripts/build.sh --check
```

不编译，核对 `dist/hue-init` 和 `dist/libhueshim.so`：

| 项目 | 预期 |
|---|---|
| 架构 | ELF64，小端，AArch64 |
| 类型 | `hue-init`：带程序解释器 `/lib/ld-musl-aarch64.so.1` 的可执行文件。`libhueshim.so`：不带程序解释器的共享库 |
| 依赖的共享库 | 只有 `libc.so` |
| 导出的动态符号 | `hue-init`：只有 `_init` 和 `_fini`。`libhueshim.so`：`_init`、`_fini`，以及 `runtime/hue_shim.c` 里定义的 26 个垫片函数 |
| 符号表 | `hue-init` 的符号表保留，其中有 `main` |

有一项不符合时脚本的返回码是 1。在 DevEco Studio 里找不到 `llvm-readelf` 或 `llvm-nm` 时返回码是 4。已签名和未签名的文件都可以核对。

## 4. 签名

在仓库根目录运行：

```bash
scripts/build.sh --sign
```

`--sign` 先编译和核对，再给 `hue-init` 签名。签名后的文件另存为 `dist/hue-init.signed`；未签名的 `dist/hue-init` 和 `dist/libhueshim.so` 照常保留。`dist/SHA256SUMS` 记录这三个文件。

- 只有 `hue-init` 签名。`libhueshim.so` 不单独签名。
- 安装包里的 `hue-init` 是签名后的那一份。
- 签名用的是 DevEco Studio 自带的 `binary-sign-tool`。脚本不传权限文件（`-moduleFile`）。

签名方式由环境变量决定，约定与 ohpcd-runner 的 `scripts/sign-ohos.sh` 相同：

| 签名方式 | 什么时候用 | 传给签名工具的参数 |
|---|---|---|
| 自签 | 没有给出 `OHPCD_SIGN_CERTFILE`、`OHPCD_SIGN_KEYSTORE`、`OHPCD_SIGN_KEYALIAS` 这三个环境变量（缺省） | `-selfSign 1` |
| 证书签名 | 同时给出了这三个环境变量 | `-keyAlias … -signAlg SHA256withECDSA -appCertFile … -keystoreFile …`，设置了口令时再加 `-keyPwd`、`-keystorePwd` |

用证书签名时，先设置环境变量：

```bash
export OHPCD_SIGN_CERTFILE=<证书链文件>
export OHPCD_SIGN_KEYSTORE=<密钥库文件>
export OHPCD_SIGN_KEYALIAS=<密钥别名>
export OHPCD_SIGN_KEYPWD=<密钥的口令>          # 密钥没有口令时不设
export OHPCD_SIGN_KEYSTOREPWD=<密钥库的口令>   # 密钥库没有口令时不设
scripts/build.sh --sign
```

| 变量 | 内容 | 什么时候必须 |
|---|---|---|
| `OHPCD_SIGN_CERTFILE` | 证书链文件 | 用证书签名时 |
| `OHPCD_SIGN_KEYSTORE` | 密钥库文件 | 用证书签名时 |
| `OHPCD_SIGN_KEYALIAS` | 密钥别名 | 用证书签名时 |
| `OHPCD_SIGN_KEYPWD` | 密钥的口令 | 密钥有口令时 |
| `OHPCD_SIGN_KEYSTOREPWD` | 密钥库的口令 | 密钥库有口令时 |

- 三个证书变量只要给出了任何一个，就必须三个齐全，前两个指向的文件必须存在。做不到时脚本在编译之前就停止，返回码是 5，`dist/` 不变。这时不退回自签。
- 证书和口令只从这些环境变量读。
- 签名后脚本用 `display-sign` 读回 `hue-init.signed` 的签名。自签时读回的结果应是自签（`code signature is self-sign`）；证书签名时读回的结果应不是自签。与签名方式对不上时返回码是 1。
- 签名工具只接受命令行参数形式的口令。脚本只打印签名工具输出的最后三行，并把其中的口令换成 `***`；但在签名工具运行的那一小段时间里，同一台电脑上同一用户的别的进程可以在进程列表里看到口令。签名要在自己的开发机上做。
- 脚本不检查签名后的 `hue-init` 能不能在设备上运行。

## 5. 退出码

| 退出码 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 编译、核对或签名失败 |
| 2 | 用法错误。`scripts/build.sh -h` 打印用法 |
| 4 | 在 DevEco Studio 里找不到要用的工具 |
| 5 | 证书签名的环境变量没有给齐，或它指向的文件不存在 |

## 6. 版本与北辰终端的取用

- 版本号在仓库根目录的 `VERSION` 文件里。构建脚本把它编进 `hue-init`：`hue-init --version` 向标准输出打印一行 `hue-init runtime=<版本号> interface=<接口的版本>`（接口的版本现在是 1），以 0 退出，不读环境变量，也不运行命令。它只是方便排错；核对运行时仍然以 SHA-256 为准。
- 北辰终端 PolarisTerm 按版本和 SHA-256 取用 `dist/` 里的产物。安装包里的 `hue-init` 是签名后的那一份，`libhueshim.so` 是未签名的那一份。终端那边的记录文件是 `deps/hue.json`，记着版本和每个文件的 SHA-256，由终端的构建脚本读取。
- 两个产物不裁剪，带有编译器的标识字符串和 SDK 自带目标文件的调试信息，所以它们的 SHA-256 与编译所用的 DevEco Studio 有关：换一个 DevEco Studio 重新编译，即使源文件相同，SHA-256 也可能不同。签名后的文件还取决于签名工具。
