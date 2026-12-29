# 测试方案

[English](testing.md) | [简体中文](testing.zh-CN.md)

本文盘点 ohpcd-hue 现有的测试，说明每一类检查能在哪里做、现在能不能做，列出从代码和文档推导出的测试用例，以及测试工具和持续集成方面的建议。对象是版本 0.1.0（`VERSION` 文件）之后的 main 分支：路径转换部分已经拆到 `runtime/hue_path.c`，[修复方案](fix-plan.zh-CN.md)批次 1 的七项修复和 3.15 节的 PB-24 已经合并（`CHANGELOG.md` 的 Unreleased 一节）。依据是 `runtime/hue_path.c`、`runtime/hue_init.c`、`runtime/hue_shim.c`、`tests/test_hue_path.c`、`scripts/test_host.sh`、`scripts/build.sh`、`scripts/scan_before_commit.py`、`scripts/scan_before_commit_test.py`、`scripts/check_doc_pairs.py`、`tests/helper/hue-test-helper.c`、`.github/workflows/ci.yml` 和 `docs/` 下的构建、工作原理、镜像规范三份文档；路径相对于仓库根目录，「文件:行号」是 main 分支提交 d5b05ed（2026-12-30）上的行号。涉及 PolarisTerm 的地方依据它的 `src/main/hue.ts` 和 `docs/known-limitations.zh-CN.md`。

本文只写核实过的内容：在本机运行命令得到的结果写明命令和退出码（第 1.3 节、第 4.1 节、第 4.4 节）；路径转换部分的用例由 `scripts/test_host.sh` 在本机运行 `tests/test_hue_path.c` 核对，预期结果以测试程序里的写法为准（第 3.1 节）；其余由代码推导的结论都标明「按代码推导」；没有核实的写在预期结果里，并汇总在第 8 节。本文不给出可以直接利用的攻击步骤：涉及越出预期目录的输入，只写翻译函数的输出，以及它与文档是否一致。

## 1. 测试现状

### 1.1 仓库里有的测试

- `scripts/test_host.sh` 是宿主侧的测试入口，在本机用 gcc 做两件事，不需要 DevEco Studio，也不下载任何东西。第一，编译 `runtime/hue_path.c` 和单元测试 `tests/test_hue_path.c` 并运行编译出的测试程序：测的是读配置、正向翻译 `translate_path` 和反向翻译 `reverse_translate`，共 61 个用例、192 个输入，编号与本文第 3.3–3.6 节和第 3.11 节的 D-03 对应，预期结果按现行代码写成。它不覆盖 `runtime/hue_init.c` 里的 ptrace 跟踪部分：系统调用参数的改写、`getcwd` 返回时的处理、退出码、信号和子进程都不在其中（`hue-init` 在 `fork` 之前因为配置值放不下而以退出码 1 结束的那一段，本文另外做了一次本机核对，见第 4.4 节）。第二，用桩头文件 `tests/stub/asm/ptrace.h` 顶替 aarch64 的 `asm/ptrace.h`，对 `runtime/hue_init.c` 做语法检查；这只说明语法没有问题，不能代替目标工具链上的编译。
- 提交前扫描脚本自带 13 个测试（`scripts/scan_before_commit_test.py`，13 个 `test_` 方法），在一个临时的 git 仓库里核对扫描脚本报出什么。它们测的是扫描脚本本身，不是运行时。
- `scripts/build.sh --check` 核对编译产物：架构、类型、依赖的共享库、导出的动态符号和符号表（`scripts/build.sh:125–188`）。它只在有 DevEco Studio 的电脑上能运行，而且要先有产物。
- 持续集成（`.github/workflows/ci.yml:20–32`）运行十条命令，不编译：`bash -n scripts/build.sh`、`bash scripts/build.sh --help`、三条退出码核对（`-h` 应以 0 结束、`--no-such-option` 应以 2 结束、`--check` 在没有 DevEco Studio 的机器上应以 4 结束；退出码不对时那一步失败）、`python scripts/scan_before_commit.py --all`、`python scripts/scan_before_commit_test.py`、`bash scripts/test_host.sh`、`gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`（警告只报告）和 `python scripts/check_doc_pairs.py`。

### 1.2 仓库里没有的测试

- `runtime/hue_init.c` 的 ptrace 部分没有任何测试：系统调用参数的改写、`getcwd` 返回时的处理、退出码、信号处理、子进程跟踪都没有被自动核对过，只写在 `docs/how-it-works.zh-CN.md` 里。路径转换部分（`runtime/hue_path.c`）已有单元测试（第 1.1 节）；`runtime/hue_init.c` 只有语法检查，另有一项不进仓库的本机核对，只看它在 `fork` 之前因配置值放不下而退出的表现（第 4.4 节）。
- `runtime/hue_shim.c` 没有任何测试。
- 持续集成不编译（`.github/workflows/ci.yml:17–19` 的注释说明了原因：托管运行机上没有 DevEco Studio）。它现在运行宿主侧的单元测试和 `runtime/hue_init.c` 的语法检查（用桩头文件，随 `scripts/test_host.sh`）、扫描脚本的测试、垫片 `runtime/hue_shim.c` 的语法检查（两条原有警告只报告）；跟踪部分的行为仍然没有自动检查。
- `scripts/build.sh` 退出码 5（证书签名的环境变量没有给齐，`scripts/build.sh:223–225`）的路径在持续集成里没有检查；退出码 0、2、4 已经检查（第 1.1 节）。

### 1.3 本机运行仓库自带命令的结果

本机是 x86_64 的 PC，Ubuntu 26.04.1，Python 3.14.4，gcc 15.2.0，glibc 2.43；没有 clang、aarch64 交叉工具链、qemu-user 和 DevEco Studio。2026-12-29 在仓库根目录（main 分支当天的代码，被跟踪的文件没有改动）运行下面九条命令：

| 命令 | 退出码 | 输出要点 |
|---|---|---|
| `bash scripts/test_host.sh` | 0 | 61 个用例全部通过：`共 61 个用例、192 个输入：通过 61 个用例，不符合 0 个用例`；随后是 `runtime/hue_init.c` 的语法检查，最后一行 `==> 宿主侧检查通过`。脚本在 `/tmp`、`/root` 之外建一个临时目录（`scripts/test_host.sh:44–60`），结束时删除，仓库里不留下文件。编译 `runtime/hue_path.c` 时没有警告，标准错误没有输出（2026-12-30 在提交 d5b05ed 的独立工作树里重新运行；原来编译它时的那条 `-Wformat-truncation` 警告已经消失，第 4.3 节） |
| `gcc -fsyntax-only -I tests/stub runtime/hue_init.c` | 0 | 没有输出 |
| `gcc -fsyntax-only runtime/hue_shim.c` | 0 | 一条警告：`runtime/hue_shim.c:325` 把空指针传给声明为不允许为空的参数（`stat` 的第 2 个参数，`-Wnonnull`） |
| `bash -n scripts/build.sh` | 0 | 没有输出 |
| `bash scripts/build.sh --help` | 0 | 标准输出是三行用法（`scripts/build.sh:39–45`） |
| `bash scripts/build.sh` | 4 | 标准错误：`错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录`（`scripts/build.sh:76`）；没有生成 `dist/` |
| `python3 scripts/scan_before_commit.py --all` | 0 | `扫描范围：全部被跟踪的文件，共 47 个`，`命中 0 处`。另有三类只列出、不算命中的信息：「测试文件里的示例」10 处，都在 `scripts/scan_before_commit_test.py` 里；「其他地址」5 处，在 2 个文件里；「邮箱」8 处，在 5 个文件里 |
| `python3 scripts/scan_before_commit_test.py` | 0 | `Ran 13 tests in 1.746s`，`OK` |
| `python3 scripts/check_doc_pairs.py` | 0 | `文档配对检查：12 对，0 对不配对` |

运行 `python3 scripts/scan_before_commit_test.py` 会在 `scripts/` 下生成字节码缓存目录 `__pycache__/`（`.gitignore:20` 已把它排除）；运行后已经删除，工作区里没有被跟踪的文件改动。

为了核对第 3.12 节、第 3.13 节的用例，另外运行了下面几条命令。它们是上面脚本命令的另一种用法，同样不下载任何东西，在同一个版本的独立工作树里运行：

| 命令 | 退出码 | 输出要点 |
|---|---|---|
| `bash scripts/build.sh --check` | 4 | 与不带参数时相同的一行（`scripts/build.sh:76`）；没有生成 `dist/` |
| `bash scripts/build.sh -h` | 0 | 与 `--help` 相同（`scripts/build.sh:60`） |
| `bash scripts/build.sh --no-such-option` | 2 | 用法打到标准错误，最后一行 `错误：未知参数：--no-such-option`（`scripts/build.sh:61`） |
| `bash scripts/build.sh --check --sign` | 2 | 用法和 `错误：只接受一个参数`（`scripts/build.sh:54`）；到此停止，没有去找 DevEco Studio，也没有签名 |
| `python3 scripts/scan_before_commit.py`（暂存区里没有文件） | 0 | `暂存区里没有要提交的文件`（`scripts/scan_before_commit.py:368–371`） |

`bash scripts/build.sh --sign` 没有运行。

### 1.4 提交前扫描的基线

`python3 scripts/scan_before_commit.py --all` 对全部 47 个被跟踪的文件命中 0 处，所以仓库里原有的命中是 0 处，基线清单为空。

## 2. 可验证性矩阵

四种环境：

- 本机：第 1.3 节的电脑。没有 OpenHarmony SDK。
- 本机装了交叉工具链之后：本机加上 aarch64 交叉工具链（面向 glibc 或 musl 的编译器）和用户态模拟器 qemu-user。本机现在没有这些，安装它们要先决定是否允许下载（第 7.2 节）。
- 构建机：带 OpenHarmony SDK 的 DevEco Studio、Bash 和 `sha256sum`，在 Windows 上用 Git Bash（`docs/build.zh-CN.md:9–14`）。哪台电脑承担这个角色还没有定（第 7.1 节）。
- 真机：运行 HarmonyOS 的 aarch64 电脑，有签名后的 `hue-init`（`docs/build.zh-CN.md:62–66`）和按镜像规范布置的镜像根目录，至少有 `bin/sh`（`docs/image-spec.zh-CN.md:17–45`）。为测试另外编写的辅助程序要用用户证书签名（`docs/image-spec.zh-CN.md:105–113`）。

| 检查 | 需要什么 | 本机 | 本机装了交叉工具链之后 | 构建机 | 真机 |
|---|---|---|---|---|---|
| `scripts/build.sh` 的语法、用法和退出码 2、4 | Bash | 能，已做（第 1.3 节） | 能 | 能 | 不适用 |
| 提交前扫描（`--all` 和暂存区） | Python 3 和 git | 能，已做（第 1.3 节、第 3.13 节） | 能 | 能；Git Bash 里的 Python，未核实 | 不适用 |
| 扫描脚本的 13 个测试 | Python 3 和 git | 能，已做 | 能 | 能，未核实 | 不适用 |
| `runtime/hue_shim.c` 的语法检查 | gcc | 能，已做（第 4 节） | 能，还可以换成面向 aarch64 的编译器 | 能，随构建一起编译 | 不适用 |
| 读配置、`translate_path`、`reverse_translate` 的单元测试（`tests/test_hue_path.c`） | gcc | 能，已做：`scripts/test_host.sh`，61 个用例、192 个输入（第 1.1 节、第 3.3–3.6 节、第 3.11 节的 D-03） | 能 | 不适用 | 不适用 |
| `runtime/hue_init.c` 的语法检查 | gcc 和 `tests/stub/asm/ptrace.h`（顶替 aarch64 的 `asm/ptrace.h`） | 能，已做（`scripts/test_host.sh`，第 1.3 节）；只说明语法没有问题 | 能，可以换成面向 aarch64 的编译器，结果更接近目标；能否通过未核实 | 能，随构建一起编译 | 不适用 |
| 编译正式产物 `dist/hue-init`、`dist/libhueshim.so` | DevEco Studio | 不能：没有 SDK | 不能：`scripts/build.sh` 只认 DevEco Studio 里的 SDK（`scripts/build.sh:67–76`） | 能 | 不适用 |
| `scripts/build.sh --check` 核对产物 | DevEco Studio 里的 `llvm-readelf`、`llvm-nm` 和产物 | 不能：没有产物，也没有这两个工具 | 不能直接运行：脚本先找 DevEco Studio，找不到就以退出码 4 结束（`scripts/build.sh:76`） | 能 | 不适用 |
| `scripts/build.sh --sign` 自签 | DevEco Studio 自带的签名工具 | 不能 | 不能 | 能 | 不适用 |
| `scripts/build.sh --sign` 证书签名 | 签名工具、证书链文件、密钥库文件和密钥别名（`docs/build.zh-CN.md:86–92`） | 不能 | 不能 | 能，还要有签名材料（第 7.3 节） | 不适用 |
| `hue-init` 的启动、退出码、信号、子进程、暂存区和日志 | aarch64 的 `hue-init`；允许 ptrace 的运行环境 | 不能：没有 aarch64 的 `hue-init` | 也许能：qemu-user 是否支持 `hue-init` 用到的 ptrace 功能，未核实 | 不能：构建机不运行 aarch64 的程序 | 能：需要签名后的 `hue-init` 和镜像 |
| `hue-init` 在 `fork` 之前检查四个变量的值：放不下时以退出码 1 结束、不启动被跟踪的程序（X-12、X-13、X-15）；取上限时不拒绝启动（X-14）；正常的值不受影响（X-16） | 本机：gcc 和 `tests/stub/asm/ptrace.h`；真机：签名后的 `hue-init` | 能，已做（第 4.4 节）：链接成 x86-64 的程序，只核对 `fork` 之前的一段，不代表目标平台 | 同左 | 不能：构建机不运行 aarch64 的程序 | 能，没有做：需要签名后的 `hue-init` 和镜像 |
| 路径翻译在真实程序里的效果 | 镜像里的工具 | 不能 | 不能：没有镜像里的工具 | 不能 | 能 |
| 与 PolarisTerm 的联调 | 装了 PolarisTerm 的设备 | 不能 | 不能 | 不能 | 能 |
| 垫片的功能（`LD_PRELOAD` 之后 26 个函数的行为） | 能加载垫片的程序 | 没有做；在 glibc 上用 `LD_PRELOAD` 可以做，但结果不能代表 musl（第 4.3 节） | 同左 | 不适用 | 不做：PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`） |

## 3. 测试用例清单

### 3.1 约定

每个用例有七项：编号、前置条件、步骤、预期结果、依据、运行位置、现在能不能跑。

前置条件里的几个说法：

- 本机：第 1.3 节的电脑。
- 运行位置写 `scripts/test_host.sh`（`tests/test_hue_path.c`）的用例是宿主侧单元测试里的用例，由脚本在本机用 gcc 编译并运行，预期结果以 `tests/test_hue_path.c` 里的写法为准。四个变量都设时，`HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值依次是脚本建出的临时目录下的 `image`、`job-home`、`job-tmp`、`home-real`；第 2 条规则用到的文件（T-04 到 T-06）在运行时建在这个临时目录里，用完删除（`tests/test_hue_path.c:194–223`、`597–612`）。临时目录不在 `/tmp`、`/root` 之下（E-24；`scripts/test_host.sh:44–60`）。这些用例最初是用一个不在仓库里的临时夹具核对出来的，那是它们的来历；现在不再需要夹具。
- 真机：第 2 节的真机。环境变量按 PolarisTerm 的做法设置 `HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL`（`src/main/hue.ts:762–765`）。下文用 `$IMAGE`、`$JOB_HOME`、`$JOB_TMP`、`$HOME_REAL` 代表这四个变量的值；「四个变量都设」指它们都按这个做法设置，「四个变量都不设」指它们都没有设置。X-12 到 X-16 里放不下的值和取上限的值，写法与 E-28 到 E-30 相同：`/j/` 后面接 `a`，总长度是写明的字节数。这几个用例不需要辅助程序，被跟踪的程序用镜像里的 `bin/sh`。
- 辅助程序：为测试另外编写、用 SDK 编译并签名的小程序，用来发出指定的系统调用。它的源码已经写好，在 `tests/helper/hue-test-helper.c`；本机能编译（命令见第 5.1 节第 3 项），用 SDK 编译、签名和在真机上运行要等构建机和真机。`--list` 列出 29 个子命令和各自对应的用例编号。

修复方案批次 1 改变了部分用例的预期结果，PB-24 新增了 E-28 到 E-30 和真机用例 X-12 到 X-16；这些用例在预期结果一栏注明对应的修复编号（PB-xx，见 `docs/fix-plan.zh-CN.md` 第 3 节）。

「现在能不能跑」一栏：写「能」的，预期结果已经在本机核对过；其余的写明缺什么。单元测试只验证函数的输出，不涉及系统调用、寄存器和暂存区；改写系统调用参数的那一部分（第 3.7 节、第 3.10 节）仍要等真机。

### 3.2 启动与退出码

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| X-01 | 真机 | 运行 `hue-init`，不带命令 | 标准错误打印 `Usage: hue-init <command> [args...]`，退出码 1 | `runtime/hue_init.c:264–267` | 真机 | 不能：缺真机和签名 |
| X-02 | 真机 | `hue-init /no/such/file` | 标准错误有 `hue-init: execvp` 和错误原因，退出码 127 | `runtime/hue_init.c:280–282` | 真机 | 不能：缺真机和签名 |
| X-03 | 真机；另有一个能跟踪 `hue-init` 的跟踪器 | 在那个跟踪器下运行 `hue-init /bin/sh -c true` | 标准错误有 `hue-init: TRACEME` 和错误原因，退出码 126 | `runtime/hue_init.c:274–277` | 真机 | 不能：缺真机和签名；设备上有没有可用的跟踪器，未核实 |
| X-04 | 真机 | `hue-init /bin/sh -c 'exit 7'` | 退出码 7 | `runtime/hue_init.c:307–308`、`365` | 真机 | 不能：缺真机和签名 |
| X-05 | 真机 | `hue-init /bin/sh -c 'exit 255'` | 退出码 255 | 同上 | 真机 | 不能：缺真机和签名 |
| X-06 | 真机 | `hue-init /bin/sh -c 'kill -TERM $$'` | 退出码 143，即 128 加 15 | `runtime/hue_init.c:312–313` | 真机 | 不能：缺真机和签名 |
| X-07 | 真机 | `hue-init /bin/sh -c 'kill -KILL $$'` | 退出码 137，即 128 加 9 | 同上 | 真机 | 不能：缺真机和签名 |
| X-08 | 真机 | `hue-init /bin/sh -c '(sleep 30; exit 9) & exit 5'`，并计时 | 退出码 5；`hue-init` 不等后台的 `sleep` 结束就返回。退出码取的是最初那个子进程的 | `runtime/hue_init.c:307–308` | 真机 | 不能：缺真机和签名 |
| X-09 | 真机；镜像里有 `bin/sh` | `hue-init /bin/sh -c 'echo ok'` | 打印 `ok`。按代码推导，运行的是镜像里的 `bin/sh`：这个 `execve` 的进入停顿同样被拦下，路径改写成 `$IMAGE/bin/sh` | `runtime/hue_init.c:241`、`297`；`runtime/hue_path.c:178–180` | 真机 | 不能：缺真机和签名 |
| X-10 | 真机；`ls` 只在镜像的 `usr/bin` 里 | `hue-init ls`，`PATH` 是 `/bin:/usr/bin` | 按代码推导，运行的是镜像里的 `ls`：`execvp` 依次尝试的 `/bin/ls`、`/usr/bin/ls` 在进入停顿时被改写成 `$IMAGE/bin/ls`、`$IMAGE/usr/bin/ls` | `runtime/hue_init.c:280`、`241` | 真机 | 不能：缺真机和签名 |
| X-11 | 真机；某个程序只在设备系统的 `/system/bin` 里有 | `PATH` 带上 `/system/bin`，运行 `hue-init <程序名>` | 未核实。按镜像规范，被跟踪的进程执行系统自带的程序会失败（`docs/image-spec.zh-CN.md:10`） | `runtime/hue_path.c:193–205` | 真机 | 不能：缺真机和签名 |
| X-12 | 真机；四个变量按第 3.1 节设置，再把 `HUE_JOB_HOME` 改成 4096 个字节；`$JOB_TMP/started` 和物理的 `/tmp/started` 都不存在 | ① `hue-init /bin/sh -c 'echo started > /tmp/started'`，然后看退出码、标准输出、标准错误，以及这两个位置的 `started` 文件。② 把 `HUE_JOB_HOME` 改成 4085 个字节，再做一遍 | 两次都是：退出码 1；标准错误恰好一行 `[hue] HUE_JOB_HOME is too long, not started`；标准输出没有内容；两个位置的 `started` 文件都不存在，即被跟踪的程序没有启动（PB-24；第 9 节 F-13）。① 是值本身放不下（`runtime/hue_path.c:38–46`），② 是值放得下、上层目录 `/.hue-upper` 放不下（`runtime/hue_path.c:48–55`；E-30）。修复方案 3.15 的真机步骤写的是 ①。本机在 x86_64 上核对过 `fork` 之前的这一段（第 4.4 节），不代表目标平台 | `runtime/hue_path.c:38–55`；`runtime/hue_init.c:268` | 真机 | 不能：缺真机和签名后的 `hue-init` |
| X-13 | 真机；四个变量按第 3.1 节设置；`$JOB_TMP/started` 和物理的 `/tmp/started` 都不存在 | 每次只把 `HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 中的一个改成 4096 个字节，运行 `hue-init /bin/sh -c 'echo started > /tmp/started'`；三个变量各一次 | 三次都是：退出码 1；标准错误恰好一行，写明这一次放不下的变量，如 `[hue] HUE_IMAGE_ROOT is too long, not started`；标准输出没有内容；两个位置的 `started` 文件都不存在（PB-24；F-13）。修复方案 3.15 的真机步骤要求 `HUE_IMAGE_ROOT` 核对一次，这里三个变量都核对。本机核对见第 4.4 节 | 同 X-12 | 真机 | 不能：缺真机和签名后的 `hue-init` |
| X-14 | 真机；镜像里有 `bin/sh` | ① `HUE_JOB_HOME` 取 4084 个字节，其余三个变量按第 3.1 节设置，运行 `hue-init /bin/sh -c 'echo ok'`。② 四个变量都取上限：`HUE_JOB_HOME` 4084 个字节，其余三个各 4095 个字节，运行 `hue-init /no/such/file` | ① 打印 `ok`，退出码 0，标准错误没有 `is too long, not started` 的行：`HUE_JOB_HOME` 连同上层目录正好放得下，`hue-init` 照常启动。② 退出码 127，标准错误有 `hue-init: execvp`（同 X-02），没有 `is too long, not started` 的行：`hue-init` 照常走到 `fork` 和 `execvp`，没有因为配置值放不下而拒绝启动。② 的命令不用 `/bin/sh`，是因为按代码推导，`HUE_IMAGE_ROOT` 取 4095 个字节时，`$IMAGE` 加上任何路径都放不进 `PATH_MAX` 个字节，`/bin/sh` 不会被改写（E-18），结果取决于设备上有没有物理的 `/bin/sh`（第 8 节）；`/no/such/file` 同样不被改写，标准错误另有一行 `[hue] path too long, not rewritten`。本机核对见第 4.4 节 | 同 X-12 | 真机 | 不能：缺真机和签名后的 `hue-init` |
| X-15 | 真机；四个变量按第 3.1 节设置，再把 `HUE_IMAGE_ROOT` 和 `HUE_HOME_REAL` 都改成 4096 个字节；`$JOB_TMP/started` 和物理的 `/tmp/started` 都不存在 | `hue-init /bin/sh -c 'echo started > /tmp/started'` | 退出码 1；标准错误恰好两行，依次是 `[hue] HUE_IMAGE_ROOT is too long, not started`、`[hue] HUE_HOME_REAL is too long, not started`：每个放不下的变量各占一行，先后同 `runtime/hue_path.c:27–32` 的表；标准输出没有内容；两个位置的 `started` 文件都不存在（PB-24；F-13）。本机核对见第 4.4 节 | 同 X-12 | 真机 | 不能：缺真机和签名后的 `hue-init` |
| X-16 | 真机；镜像里有 `bin/sh`；四个变量按第 3.1 节设置；`$JOB_TMP/started` 不存在 | 在 X-12、X-13、X-15 之后，用同样的命令运行一次：`hue-init /bin/sh -c 'echo started > /tmp/started'` | 退出码 0；标准错误没有 `is too long, not started` 的行；按代码推导，`$JOB_TMP/started` 被建出，内容是 `started`（第 6 条规则，T-10）。正常的值不受影响；X-12、X-13、X-15 里文件不存在，是因为被跟踪的程序没有启动 | `runtime/hue_path.c:40`、`48–55`；`runtime/hue_init.c:268–270` | 真机 | 不能：缺真机和签名后的 `hue-init` |

### 3.3 `translate_path` 的每一条规则

本组用例的前置条件相同：四个变量都设（另有说明的除外）。步骤相同：以「输入」一列的路径调用 `translate_path`，看返回值和输出；返回 1 表示有改写，返回 0 表示不改写。第 2 条规则用到的文件（T-04 到 T-06）在运行测试时建在临时目录里，用完删除。匹配规则之前，`translate_path` 先去掉路径里「.」这一段、把连续的斜杠合成一个、去掉紧跟在根后面的「..」（`runtime/hue_path.c:124–128`）；第 3.4 节的 E-16、E-17 测的就是这一步。

| 编号 | 前置条件 | 步骤（输入） | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| T-01 | 第 1 条 | `relative/file` | 返回 0，输出不变 | `runtime/hue_path.c:122` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-02 | 第 1 条 | 空串 | 返回 0，输出空串 | `runtime/hue_path.c:122` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-03 | 第 2 条；上层目录和镜像里都没有同名路径 | `$HOME_REAL/usr/local/bin/neither` | 返回 1，输出 `$JOB_HOME/.hue-upper/usr/local/bin/neither` | `runtime/hue_path.c:136–149` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-04 | 第 2 条；镜像里有 `usr/local/bin/lo-only` | `$HOME_REAL/usr/local/bin/lo-only` | 返回 1，输出 `$IMAGE/usr/local/bin/lo-only` | `runtime/hue_path.c:144–146` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-05 | 第 2 条；上层目录里有 `usr/local/bin/up-only` | `$HOME_REAL/usr/local/bin/up-only` | 返回 1，输出 `$JOB_HOME/.hue-upper/usr/local/bin/up-only` | `runtime/hue_path.c:139–140` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-06 | 第 2 条；上层目录和镜像里都有 `usr/local/bin/both` | `$HOME_REAL/usr/local/bin/both` | 返回 1，输出上层目录里的路径：上层目录优先 | `runtime/hue_path.c:140–146` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-07 | 第 3 条 | `$HOME_REAL/.hue/img1/x` | 返回 1，输出 `$IMAGE/img1/x` | `runtime/hue_path.c:151–153` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-08 | 第 4 条 | `$HOME_REAL/.config/app/cfg` | 返回 0，输出不变 | `runtime/hue_path.c:154–158` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-09 | 第 5 条 | `/root/.bashrc` | 返回 1，输出 `$JOB_HOME/.bashrc` | `runtime/hue_path.c:162–164` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-10 | 第 6 条 | `/tmp/run1/out.txt` | 返回 1，输出 `$JOB_TMP/run1/out.txt` | `runtime/hue_path.c:167–169` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-11 | 第 7 条 | `$IMAGE/bin/sh` | 返回 0，输出不变 | `runtime/hue_path.c:171–177` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-12 | 第 8 条 | `/bin/sh` | 返回 1，输出 `$IMAGE/bin/sh` | `runtime/hue_path.c:178–180` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-13 | 第 8 条 | `/usr/bin/env` | 返回 1，输出 `$IMAGE/usr/bin/env` | `runtime/hue_path.c:181–183` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-14 | 第 8 条 | `/usr/local/bin/clang` | 返回 1，输出 `$IMAGE/usr/local/bin/clang` | `runtime/hue_path.c:184–187` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-15 | 第 9 条 | 白名单里的 15 个目录（`runtime/hue_path.c:193–198`），各输入它本身和它下面的一个路径 | 30 个输入都返回 0，输出不变 | `runtime/hue_path.c:193–205` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-16 | 第 10 条 | `/var/log/app.log` | 返回 1，输出 `$IMAGE/var/log/app.log` | `runtime/hue_path.c:208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| T-17 | 第 11 条；四个变量都不设 | `/var/log/app.log` | 返回 0，输出不变 | `runtime/hue_path.c:212–214` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |

### 3.4 边界情况

步骤与第 3.3 节相同。前置条件一栏没有提到四个变量时，指四个变量都设。

| 编号 | 前置条件 | 步骤（输入） | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| E-01 | 四个变量都设 | 正好等于前缀：`/root`、`/tmp`、`/bin`、`/usr/bin` | 都返回 1，输出依次是 `$JOB_HOME`、`$JOB_TMP`、`$IMAGE/bin`、`$IMAGE/usr/bin` | `runtime/hue_path.c:162`、`167`、`178`、`181` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-02 | 四个变量都设 | 正好等于前缀：`$IMAGE`、`/proc`、`/etc` | 都返回 0，输出不变 | `runtime/hue_path.c:174`、`201` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-03 | 四个变量都设；两边都没有同名路径 | 正好等于前缀：`$HOME_REAL/usr/local`、`$HOME_REAL/.hue` | 都返回 1，输出依次是 `$JOB_HOME/.hue-upper/usr/local`、`$IMAGE` | `runtime/hue_path.c:136–153` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-04 | 四个变量都设 | `$HOME_REAL` 本身 | 返回 0，输出不变 | `runtime/hue_path.c:134–158` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-05 | 四个变量都设 | `/usr/local`，没有结尾的斜杠 | 返回 1，输出 `$IMAGE/usr/local`。它不满足第 8 条（第 8 条要求以 `/usr/local/` 开头），结果来自第 10 条，输出相同 | `runtime/hue_path.c:184`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-06 | 四个变量都设 | `/rootx` | 返回 1，输出 `$IMAGE/rootx`：不进 `$JOB_HOME` | `runtime/hue_path.c:162`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-07 | 四个变量都设 | `/binx`、`/usr/binx`、`/tmpx` | 都返回 1，输出依次是 `$IMAGE/binx`、`$IMAGE/usr/binx`、`$IMAGE/tmpx` | `runtime/hue_path.c:167`、`178`、`181`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-08 | 四个变量都不设 | `/bin/sh`、`/usr/bin/env`、`/usr/local/bin/clang` | 都返回 0，输出不变：第 8 条不生效 | `runtime/hue_path.c:171` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-09 | 四个变量都不设 | `/var/log/app.log`、`/` | 都返回 0，输出不变：第 10 条不生效 | `runtime/hue_path.c:208`、`212–214` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-10 | 四个变量都不设 | `/root/.bashrc`、`/tmp/x` | 都返回 1，输出依次是 `/tmp/hue-job-home/.bashrc`、`/tmp/hue-job-tmp/x`：第 5、6 条仍然生效，用的是默认值 | `runtime/hue_path.c:29–31`、`37`、`162–169` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-11 | `HUE_IMAGE_ROOT` 设成空串，其余三个变量都设 | `/bin/sh`、`/var/log/app.log` | 都返回 0，输出不变：与不设 `HUE_IMAGE_ROOT` 相同 | `runtime/hue_path.c:28`、`37`、`171` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-12 | 四个变量都不设 | `$HOME_REAL/.hue/img1/x` | 返回 0，输出不变：没有镜像时第 3 条不生效，这个路径按第 4 条处理（PB-18）。修复方案批次 1 之前它被翻译成 `/img1/x`，即文件系统顶层的物理路径（第 9 节 F-05） | `runtime/hue_path.c:151`、`154–158` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-13 | 四个变量都不设 | `$HOME_REAL/usr/local/bin/neither` | 返回 1，输出 `/tmp/hue-job-home/.hue-upper/usr/local/bin/neither`：没有镜像时第 2 条仍然指向上层目录，不再去检查物理的 `/usr/local/…` 里有没有同名路径（PB-18），所以对运行测试的电脑没有要求 | `runtime/hue_path.c:48–55`、`136–149` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-14 | 四个变量都设 | `/` | 返回 1，输出 `$IMAGE/`，带结尾的斜杠 | `runtime/hue_path.c:207–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-15 | 四个变量都设 | `/root/../etc/passwd` | 返回 1，输出 `$JOB_HOME/../etc/passwd`：紧跟在根后面的「..」会被去掉，其余的「..」不做规范化，交给内核按物理路径解析。其余「..」怎样处理，见 `docs/fix-plan.zh-CN.md` 第 4.1 节 | `runtime/hue_path.c:87–117`、`162–164` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-16 | 四个变量都设 | `/bin/../x`、`/./root/.x`、`/x/../root/.x`、`/../root/.x` | 都返回 1，输出依次是 `$IMAGE/bin/../x`、`$JOB_HOME/.x`、`$IMAGE/x/../root/.x`、`$JOB_HOME/.x`：匹配规则之前先去掉「.」这一段、去掉紧跟在根后面的「..」，其余的「..」原样保留（PB-07 第一步）。`/./root/.x` 和 `/../root/.x` 都先变成 `/root/.x`，按第 5 条翻译；`/bin/../x`、`/x/../root/.x` 里的「..」不在根的后面，保留下来，按第 8 条、第 10 条翻译 | `runtime/hue_path.c:124–128`、`162–164`、`178–180`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-17 | 四个变量都设 | `//bin/sh`、`/bin//sh`、`/bin//sh/` | 都返回 1，输出依次是 `$IMAGE/bin/sh`、`$IMAGE/bin/sh`、`$IMAGE/bin/sh/`：匹配规则之前先把连续的斜杠合成一个，结尾的斜杠保留（PB-07 第一步） | `runtime/hue_path.c:87–117`、`178–180` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-18 | 四个变量都设 | ① 4090 个字符的路径：`/` 加 4089 个 `a`。② 其余路径改写到 `$IMAGE` 之下的那条规则（第 10 条）：正好放得下的最长路径，即 `$IMAGE` 加原路径共 4095 个字符；以及比它长一个字节的路径。③ `$HOME_REAL/usr/local/…` 改写到上层目录的那条规则（第 2 条）：上层目录里的路径正好是 4095 个字符的输入；以及比它长一个字节的输入 | ① 返回 0，输出不变（仍是 4090 个字符），标准错误有 1 行 `[hue] path too long, not rewritten`。② 正好放得下时返回 1，输出 `$IMAGE` 加原路径，标准错误没有这样的行；长一个字节时返回 0，输出不变，标准错误有 1 行。③ 正好放得下时返回 1，输出上层目录里的路径，没有这样的行；长一个字节时返回 0，输出不变，有 1 行。翻译结果放不进缓冲区时不截断，按不改写处理，并打印一行日志（PB-12）；修复方案批次 1 之前输出被截断成 4095 个字符（第 9 节 F-06） | `runtime/hue_path.c:63–81`、`138–148`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-19 | 四个变量都设 | `$IMAGE` 后面紧跟 `x`，再接 `/y` | 返回 1，输出 `$IMAGE` 加原路径：第 7 条要求 `$IMAGE` 后面是结尾或 `/`，这个输入不算以 `$IMAGE` 开头，由第 10 条改写（PB-17） | `runtime/hue_path.c:174`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-20 | 四个变量都设 | `$HOME_REAL` 后面紧跟 `X` | 返回 1，输出 `$IMAGE` 加原路径：`$HOME_REAL` 后面要求是结尾或 `/`，这个输入不算在 `$HOME_REAL` 之下，第 2、3、4 条都不处理它，最后由第 10 条改写（PB-17） | `runtime/hue_path.c:134`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-21 | 四个变量都设 | `$HOME_REAL/usr/localx`；`$HOME_REAL/.hue` 后面紧跟 `x`；`$HOME_REAL/.hue-img/x` | 都返回 0，输出不变：第 2、3 条要求前缀后面是结尾或 `/`，这三个输入都不满足，落在第 4 条（PB-17） | `runtime/hue_path.c:136`、`151`、`154–158` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-22 | 四个变量都设 | `/procx`、`/libx`、`/usr/libx`、`/usr/lib64x` | 都返回 1，输出是 `$IMAGE` 加原路径：第 9 条要求前缀后面是结尾或 `/`，这四个输入不在白名单里 | `runtime/hue_path.c:201`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-23 | 四个变量都设 | `/usr`、`/usr/share/x` | 都返回 1，输出是 `$IMAGE` 加原路径：`/usr` 本身不在白名单里 | `runtime/hue_path.c:193–198`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-24 | `HUE_IMAGE_ROOT` 设在 `/tmp` 之下，其余三个变量都设 | `$IMAGE/bin/sh` | 返回 1，输出是 `$JOB_TMP` 加上 `$IMAGE` 去掉 `/tmp` 之后的部分，再加 `/bin/sh`：第 6 条先于第 7 条判断。测试用的镜像根目录不要放在 `/tmp`、`/root` 之下 | `runtime/hue_path.c:167`、`174` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-25 | `HUE_JOB_HOME`、`HUE_IMAGE_ROOT` 的值带结尾的斜杠 | `/root/x`、`/bin/sh` | 输出里出现两个连续的斜杠：`$JOB_HOME//x`、`$IMAGE//bin/sh` | `runtime/hue_path.c:163`、`179` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-26 | `HUE_HOME_REAL` 设成默认值以外的值 | `$HOME_REAL/a`；`$HOME_REAL` 后面紧跟 `x` | 第一个输入返回 0，输出不变；第二个输入返回 1，输出 `$IMAGE` 加原路径（同 E-20，PB-17） | `runtime/hue_path.c:134`、`154–158`、`208–210` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-27 | 四个变量都不设 | 读取配置 | `HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的默认值依次是 `/tmp/hue-job-home`、`/tmp/hue-job-tmp`、`/storage/Users/currentUser`，上层目录是 `/tmp/hue-job-home/.hue-upper` | `runtime/hue_path.c:29–31`、`37`、`48–55` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-28 | 每次只设 `HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 中的一个，其余三个变量不设 | 把这个变量的值设成 4095 个字节（`/j/` 后面接 `a`），调用 `load_config`；三个变量各一次 | 三次都返回 0，读进来的值与设置的值相同，标准错误没有写明这个变量的行。值连结尾的空字符正好放得下 `PATH_MAX`（4096）个字节，读进来的结果与修改之前相同（PB-24）。`HUE_JOB_HOME` 的上限是 4084 个字节，见 E-30 | `runtime/hue_path.c:38–40` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-29 | 每次只设四个变量中的一个，其余三个变量不设 | 把这个变量的值设成 4096 个字节（`/j/` 后面接 `a`），调用 `load_config`；四个变量各一次 | 四次都返回非 0（实际是 1），标准错误各有 1 行写明变量名：`[hue] <变量名> is too long, not started`。值连结尾的空字符放不进 `PATH_MAX` 个字节时不读进来。修改之前读进来的是前 4095 个字节，没有任何输出，程序拿着另一个路径继续运行（PB-24；第 9 节 F-13）。`hue-init` 在 `fork` 之前检查这个返回值，非 0 时以退出码 1 结束，不启动被跟踪的程序；这一步只有语法检查，没有在真机上核对（第 8 节） | `runtime/hue_path.c:38–46`；`runtime/hue_init.c:268` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| E-30 | 每次只设 `HUE_JOB_HOME`，其余三个变量不设 | 把它的值依次设成 4084、4085、4095 个字节（`/j/` 后面接 `a`），各调用一次 `load_config` | 取 4084 个字节时返回 0，读进来的值与设置的值相同，上层目录是它加上 `/.hue-upper`，标准错误没有写明 `HUE_JOB_HOME` 的行；取 4085 个或 4095 个字节时返回非 0（实际是 1），标准错误有 1 行 `[hue] HUE_JOB_HOME is too long, not started`。`HUE_JOB_HOME` 加上 `/.hue-upper` 之后也要放得下 `PATH_MAX` 个字节，所以它的上限是 4084 个字节，比其余三个变量少 11 个字节。修改之前取 4085 到 4095 个字节时照常读入，上层目录的结尾被截掉，没有任何输出（PB-24；第 9 节 F-13）。`hue-init` 的退出码同 E-29 | `runtime/hue_path.c:48–55` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |

### 3.5 不改写的情况

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| N-01 | 四个变量都设 | 输入 `./x`、`../x`、`relative/file` | 都返回 0，输出不变 | `runtime/hue_path.c:122`；`runtime/hue_init.c:151` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| N-02 | 四个变量都设 | 输入白名单里的 15 个目录本身和它们下面的路径 | 都返回 0，输出不变（同 T-15） | `runtime/hue_path.c:193–205` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| N-03 | 四个变量都设 | 输入 `$IMAGE`、`$IMAGE/`、`$IMAGE/bin/sh` | 都返回 0，输出不变 | `runtime/hue_path.c:174–177` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| N-04 | 真机 | `hue-init /bin/sh -c 'cd /root && echo hi > ./rel.txt && cat ./rel.txt'` | 打印 `hi`：相对路径不改写，按物理的当前目录（这里是 `$JOB_HOME`）解析 | `runtime/hue_init.c:151` | 真机 | 不能：缺真机和签名 |
| N-05 | 真机 | `hue-init /bin/sh -c 'cat /etc/hostname'` | 读到的是设备上的 `/etc/hostname`：白名单里的目录透传 | `runtime/hue_path.c:193–205` | 真机 | 不能：缺真机和签名 |
| N-06 | 真机；`$IMAGE/opt/from-image.txt` 存在 | `hue-init /bin/sh -c "cat $IMAGE/opt/from-image.txt"` | 读到镜像里的文件：`$IMAGE` 之下的路径不改写 | `runtime/hue_path.c:174–177` | 真机 | 不能：缺真机和签名 |

### 3.6 `getcwd` 的反向翻译

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| G-01 | 四个变量都设 | 以 `$JOB_HOME/proj`、`$JOB_HOME` 调用 `reverse_translate` | 都返回 1，输出依次是 `/root/proj`、`/root` | `runtime/hue_path.c:220–221` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-02 | 四个变量都设 | `$JOB_TMP/run1`、`$JOB_TMP` | 都返回 1，输出依次是 `/tmp/run1`、`/tmp` | `runtime/hue_path.c:223–224` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-03 | 四个变量都设 | `$IMAGE/storage/Users/currentUser/proj`、`$IMAGE/storage/Users/currentUser` | 都返回 1，输出依次是 `/storage/Users/currentUser/proj`、`/storage/Users/currentUser`：反向翻译里不再有单独处理 `$IMAGE/storage/Users/currentUser` 的一条，这类路径按「以 `$IMAGE` 开头」处理，去掉 `$IMAGE`（PB-16） | `runtime/hue_path.c:228–231` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-04 | 四个变量都设 | `$IMAGE/usr/bin` | 返回 1，输出 `/usr/bin` | `runtime/hue_path.c:228–231` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-05 | 四个变量都设 | `$IMAGE` 本身 | 返回 1，输出 `/`：去掉 `$IMAGE` 之后什么也不剩时输出 `/`（PB-15；见 G-15） | `runtime/hue_path.c:228–231` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-06 | 四个变量都设 | `$JOB_HOME` 后面紧跟 `x`，再接 `/y`；`$IMAGE` 后面紧跟 `x`，再接 `/y` | 都返回 0，输出不变：反向翻译要求前缀后面是结尾或 `/` | `runtime/hue_path.c:220`、`228` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-07 | 四个变量都设 | `/other/path`、`/proc/self` | 都返回 0，输出不变 | `runtime/hue_path.c:232` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-08 | 四个变量都不设 | `/storage/Users/currentUser/proj`、`/storage/Users/currentUser` | 都返回 0，输出不变：没有镜像时，「以 `$IMAGE` 开头」的一条不生效，与 `translate_path` 的第 4 条一致（PB-16）。修复方案批次 1 之前输出依次是 `/proj` 和空串（第 9 节 F-02） | `runtime/hue_path.c:219`、`228–232` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-09 | 四个变量都设 | `$JOB_HOME/.hue-upper/usr/local/bin/x` | 返回 1，输出 `/root/.hue-upper/usr/local/bin/x` | `runtime/hue_path.c:220–221` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-10 | 四个变量都不设 | `/storage/Users/currentUser/usr/local/x` | 返回 0，输出不变（原因同 G-08，PB-16） | `runtime/hue_path.c:219`、`228–232` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| G-11 | 真机 | `hue-init /bin/sh -c 'cd /root && /bin/pwd'` | 打印 `/root`：`chdir` 的路径改写成 `$JOB_HOME`，`getcwd` 返回时翻译回去 | `runtime/hue_init.c:236`、`249`、`334–335` | 真机 | 不能：缺真机和签名 |
| G-12 | 真机 | `hue-init /bin/sh -c 'cd /tmp && /bin/pwd'` | 打印 `/tmp` | 同上 | 真机 | 不能：缺真机和签名 |
| G-13 | 真机 | `hue-init /bin/sh -c 'cd /bin && /bin/pwd'` | 打印 `/bin` | 同上 | 真机 | 不能：缺真机和签名 |
| G-14 | 真机 | `hue-init /bin/sh -c 'cd /storage && /bin/pwd'` | 打印 `/storage`：不在任何前缀之下，保留物理路径 | `runtime/hue_path.c:232` | 真机 | 不能：缺真机和签名 |
| G-15 | 真机 | `hue-init /bin/sh -c 'cd / && /bin/pwd'` | 按代码推导，打印 `/`：`/` 翻译成 `$IMAGE/`，内核记下的当前目录是 `$IMAGE`，反向翻译去掉它之后什么也不剩，输出 `/`（G-05，PB-15）。修复方案批次 1 之前输出的是空字符串（第 9 节 F-01）。文档写的是「`/` 本身也翻译成 `$IMAGE`」（`docs/how-it-works.zh-CN.md:93`） | `runtime/hue_path.c:208–210`、`228–231`；`runtime/hue_init.c:223–226` | 真机 | 不能：缺真机和签名 |
| G-16 | 真机；辅助程序（`syscall getcwd`） | 辅助程序进入 `$JOB_HOME` 后，用长度为 1 的缓冲区调用 getcwd | 调用失败，`errno` 是 `ERANGE`，与没有 `hue-init` 时相同：系统调用的返回值不大于 0 时不处理 | `runtime/hue_init.c:220` | 真机 | 不能：缺辅助程序、真机和签名 |
| G-17 | 真机；辅助程序（`syscall getcwd`） | 辅助程序在 `$JOB_HOME/proj` 里发出原始的 getcwd 系统调用 | 系统调用的返回值是 11，即 `/root/proj` 的长度加 1 | `runtime/hue_init.c:224–227` | 真机 | 不能：缺辅助程序、真机和签名 |
| G-18 | 有 `hue-init` 的 aarch64 环境；`HUE_JOB_HOME` 是一个名字比 `/root` 短的真实目录（或 `HUE_JOB_TMP` 的名字比 `/tmp` 短）；辅助程序（`syscall getcwd`） | 辅助程序在这个目录里调用 getcwd，缓冲区的大小正好放得下物理路径 | 缓冲区里仍是物理路径，系统调用的返回值不变：新路径连结尾的空字符比返回的长度长时不写回。用默认值时（`/tmp/hue-job-home`、`/tmp/hue-job-tmp`）新路径总是比物理路径短或相等，这个分支走不到；PolarisTerm 传来的两个路径是任务目录之下的路径（`src/main/hue.ts:763–764`），长度没有逐一核对。名字比 `/root` 短的目录只能在文件系统的顶层；按镜像规范，`hue-init` 是不带特权的进程（`docs/image-spec.zh-CN.md:12`），在真机上能否建成这样的目录未核实 | `runtime/hue_init.c:225` | 装了交叉工具链之后的本机，或有 root 权限的 aarch64 环境 | 不能：缺工具链或环境；更实际的办法见第 5.1 节 |
| G-19 | 真机；镜像里有 `usr/local`，上层目录里没有 | `hue-init /bin/sh -c 'cd $HOME_REAL/usr/local && /bin/pwd'` | 按代码推导，打印 `/usr/local`，不是原来的路径：这个目录在物理上是 `$IMAGE/usr/local`，反向翻译按 `$IMAGE` 处理。是否缺陷由开发判断 | `runtime/hue_path.c:140–146`、`228–231` | 真机 | 不能：缺真机和签名 |
| G-20 | 真机；上层目录里也有 `usr/local` | 同 G-19 | 按代码推导，打印 `/root/.hue-upper/usr/local`（见 G-09） | `runtime/hue_path.c:140`、`220–221` | 真机 | 不能：缺真机和签名 |

### 3.7 哪些系统调用的哪个参数被改写

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| Y-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | 列出的是镜像 `bin/` 里的内容，不是设备系统的 | `runtime/hue_init.c:240`；`runtime/hue_path.c:178–180` | 真机 | 不能：缺真机和签名 |
| Y-02 | 真机 | `hue-init /bin/sh -c 'ls'` | 按代码推导，shell 用 `newfstatat`、`faccessat`、`statx` 一类的调用在 `/bin`、`/usr/bin` 里找到镜像里的 `ls`，再用 `execve` 运行它 | `runtime/hue_init.c:241`、`247–250` | 真机 | 不能：缺真机和签名 |
| Y-03 | 真机；任务目录里有 `$JOB_TMP/a` | `hue-init /bin/sh -c 'mv /tmp/a /tmp/b'`，然后在设备上查看 `$JOB_TMP` 和物理的 `/tmp` | 按代码推导，`renameat` 只改写旧路径：旧路径是 `$JOB_TMP/a`，新路径仍是 `/tmp/b`。文件最后在哪里取决于设备上物理的 `/tmp` 能不能写，未核实。这与 `docs/how-it-works.zh-CN.md:53` 的说明一致 | `runtime/hue_init.c:246` | 真机 | 不能：缺真机和签名 |
| Y-04 | 真机 | `hue-init /bin/sh -c 'ln -s /bin/sh /tmp/link'` | 按代码推导，没有参数被改写：`symlinkat` 的第 2 个参数是目录描述符，读不出路径；链接本身的路径是第 3 个参数，不改写。链接建在物理的 `/tmp/link`，能否建成未核实（`docs/how-it-works.zh-CN.md:52`） | `runtime/hue_init.c:245`、`253`、`144–150` | 真机 | 不能：缺真机和签名 |
| Y-05 | 真机 | `rm /tmp/a`、`mkdir /tmp/d`、`rmdir /tmp/d`、`test -e /bin/sh`、`ls -l /bin/sh`，以及 `/bin/sh` 是符号链接时的 `readlink /bin/sh` | `unlinkat`、`mkdirat`、`faccessat`、`newfstatat`、`statx`、`readlinkat` 的路径都被改写，操作落在镜像或任务目录里 | `runtime/hue_init.c:243–250` | 真机 | 不能：缺真机和签名 |
| Y-06 | 真机；`/tmp/f` 存在 | `hue-init /bin/sh -c 'chmod 600 /tmp/f'` | 按代码推导，路径不改写：`fchmodat` 不在处理的系统调用表里，`chmod` 作用在物理的 `/tmp/f` 上。其他带路径而不在表里的系统调用（如 `utimensat`、`statfs`、`mknod`）同样不改写。镜像里的工具用到这些调用的地方有多少，未核实 | `runtime/hue_init.c:238–252` | 真机 | 不能：缺真机和签名 |
| Y-07 | 真机；镜像里有 `truncate` | `truncate -s 0 /tmp/f` | 路径不改写：`truncate`（45）的编号有定义，但没有对应的改写（`docs/how-it-works.zh-CN.md:60`） | `runtime/hue_init.c:88`、`251` | 真机 | 不能：缺真机和签名 |
| Y-08 | 真机；镜像里有 `opt/` | `hue-init /bin/sh -c 'cd /opt && ls'` | `chdir` 的路径改写成 `$IMAGE/opt`，列出的是镜像 `opt/` 的内容 | `runtime/hue_init.c:249`；`runtime/hue_path.c:208–210` | 真机 | 不能：缺真机和签名 |

### 3.8 信号与停顿

处理的规则见 `docs/how-it-works.zh-CN.md:71–76` 的表，代码在 `runtime/hue_init.c:319–359`。

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| S-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | 系统调用停顿（`SIGTRAP` 加 `0x80`）只在进入时改写，返回时除 `getcwd` 外不做处理：Y-01 的结果成立，程序正常运行 | `runtime/hue_init.c:323–348` | 真机 | 不能：缺真机和签名 |
| S-02 | 真机 | 同上；shell 要先 `fork` 再 `execve` | 退出码 0，shell 没有因为 `SIGTRAP` 被终止：执行新程序、`fork`、`clone`、退出这些事件的停顿被丢弃，不转发 | `runtime/hue_init.c:349–353` | 真机 | 不能：缺真机和签名 |
| S-03 | 真机；辅助程序（`sigtrap`） | 辅助程序给自己发 `SIGTRAP`，然后打印一行并正常退出 | 按代码推导，打印那一行，退出码 0：断点陷阱同样被丢弃 | `runtime/hue_init.c:349–353` | 真机 | 不能：缺辅助程序、真机和签名 |
| S-04 | 真机 | `hue-init /bin/sh -c 'kill -STOP $$; echo after'` | 按代码推导，打印 `after`，退出码 0：`SIGSTOP` 被丢弃，程序不停下来。`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 相同。这意味着被跟踪的程序不能用这些信号停下来 | `runtime/hue_init.c:354–356` | 真机 | 不能：缺真机和签名 |
| S-05 | 真机 | `hue-init /bin/sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo done'` | 按代码推导，依次打印 `caught`、`done`：其他信号转发给被跟踪的程序 | `runtime/hue_init.c:357–359` | 真机 | 不能：缺真机和签名 |
| S-06 | 真机 | `hue-init /bin/sh -c 'sleep 60'` 运行时，从另一个终端向被跟踪的进程发 `SIGTERM` | `hue-init` 的退出码是 143 | `runtime/hue_init.c:312–313`、`357–359` | 真机 | 不能：缺真机和签名 |
| S-07 | 真机 | `hue-init /bin/sh -c 'kill -INT $$'` | 退出码 130，即 128 加 2 | 同上 | 真机 | 不能：缺真机和签名 |

### 3.9 子进程

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| C-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | `ls` 是 `fork` 出来的子进程，它的路径调用同样被改写：Y-01 的结果成立 | `runtime/hue_init.c:292` | 真机 | 不能：缺真机和签名 |
| C-02 | 真机 | `hue-init /bin/sh -c 'sh -c "ls /bin"'` | 孙进程也被跟踪，结果同 Y-01 | `runtime/hue_init.c:292` | 真机 | 不能：缺真机和签名 |
| C-03 | 真机；辅助程序（`thread`） | 辅助程序创建一个线程，在线程里对 `/bin/sh` 调用 `newfstatat` | 按代码推导，线程里的路径调用也被改写：`clone` 出来的进程自动被跟踪 | `runtime/hue_init.c:293` | 真机 | 不能：缺辅助程序、真机和签名 |
| C-04 | 真机 | `hue-init /bin/sh -c 'sleep 300 & exit 0'`，返回后用 `ps` 查看 | 退出码 0，立即返回；那个 `sleep` 进程已经不存在：`hue-init` 退出时被跟踪的进程被结束 | `runtime/hue_init.c:295`、`307–308` | 真机 | 不能：缺真机和签名 |
| C-05 | 真机 | `hue-init /bin/sh -c 'sleep 5 & wait'` | 大约 5 秒后退出，退出码 0：其他被跟踪的进程退出时 `hue-init` 继续循环，直到最初那个子进程退出 | `runtime/hue_init.c:307–310` | 真机 | 不能：缺真机和签名 |
| C-06 | 真机；辅助程序（`fork-getcwd`）同时产生 65 个以上的进程，每个都调用 getcwd | 运行后逐个查看结果 | 未核实。按代码推导，记录 getcwd 缓冲区的表最多 64 项（`HUE_MAX_PIDS`），第 65 个进程的 getcwd 不做反向翻译，得到物理路径 | `runtime/hue_init.c:172`、`201–206` | 真机 | 不能：缺辅助程序、真机和签名 |
| C-07 | 真机；辅助程序（`vfork-fstat`、`spawn`）用 `vfork` 或 `posix_spawn` 产生子进程 | 子进程对 `/bin/sh` 调用 `newfstatat` | 未核实：跟踪选项里没有 `PTRACE_O_TRACEVFORK`，这样的子进程是否被自动跟踪取决于内核 | `runtime/hue_init.c:289–295` | 真机 | 不能：缺辅助程序、真机和签名 |

### 3.10 暂存区

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| W-01 | 真机；辅助程序（`thread`）在一个线程里发出系统调用，这个线程的栈指针之下已映射的内存不足 64 KiB | 线程里用绝对路径 `/bin/sh` 调用 `newfstatat` | 按代码推导，系统调用带着原来的路径 `/bin/sh` 执行：暂存区（栈指针减 64 KiB）写不进去时保留原路径 | `runtime/hue_init.c:118–137`、`156–157` | 真机 | 不能：缺辅助程序、真机和签名 |
| W-02 | 同 W-01，并设置 `HUE_TRACE_DEBUG` | 同 W-01 | 标准错误有一行以 `[hue] scratch poke failed` 开头的日志 | `runtime/hue_init.c:129–131` | 真机 | 不能：缺辅助程序、真机和签名 |
| W-03 | 真机；辅助程序（`syscall newfstatat`） | 辅助程序在主线程里用 `/bin/sh` 调用 `newfstatat` | 系统调用看到的是 `$IMAGE/bin/sh`：参数寄存器指向暂存区里的新路径，原来的字符串没有被覆盖 | `runtime/hue_init.c:156–168` | 真机 | 不能：缺辅助程序、真机和签名 |

### 3.11 `HUE_TRACE_DEBUG` 的日志

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| D-01 | 真机 | 不设 `HUE_TRACE_DEBUG`，运行 `hue-init /bin/sh -c 'ls /bin'` | 标准错误里没有以 `[hue]` 开头的行 | `runtime/hue_path.c:58–59` | 真机 | 不能：缺真机和签名 |
| D-02 | 真机 | `HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'ls /bin'` | 按代码推导，标准错误依次有 `[hue] TRACEME ok`、`[hue] child <进程号> initial stop sig=19`（19 是 `SIGSTOP` 的编号）、若干行 `[hue] pid=<进程号> sc-path <原路径> → <新路径>`（如 `/bin/ls` 到 `$IMAGE/bin/ls`），最后一行 `[hue] done, exit=0` | `runtime/hue_init.c:278`、`287`、`159`、`364` | 真机 | 不能：缺真机和签名 |
| D-03 | 四个变量任意 | `HUE_TRACE_DEBUG` 依次设成空串、`0`、`1`，再不设，各读一次配置 | 空串、`0` 和不设时日志开关都是关闭的；设成 `1` 时打开。只有空串和 `0` 以外的取值才打开日志（PB-20） | `runtime/hue_path.c:57–59` | `scripts/test_host.sh`（`tests/test_hue_path.c`） | 能 |
| D-04 | 真机 | `HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'cd /root && /bin/pwd'` | 标准错误有一行 `[hue] pid=<进程号> getcwd rev /root` | `runtime/hue_init.c:230` | 真机 | 不能：缺真机和签名 |
| D-05 | 真机 | `HUE_TRACE_DEBUG=1`，把标准输出和标准错误分别重定向到两个文件 | 日志只出现在标准错误的文件里 | `runtime/hue_init.c:130`、`159`、`166`、`230`、`278`、`287`、`364` | 真机 | 不能：缺真机和签名 |

### 3.12 构建脚本

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| B-01 | 本机 | `bash -n scripts/build.sh` | 退出码 0，没有输出 | `scripts/build.sh:1`；`.github/workflows/ci.yml:20` | 本机 | 能 |
| B-02 | 本机 | `bash scripts/build.sh --help`、`bash scripts/build.sh -h` | 退出码 0，标准输出是三行用法 | `scripts/build.sh:60` | 本机 | 能 |
| B-03 | 本机 | `bash scripts/build.sh --no-such-option` | 用法打到标准错误，最后一行 `错误：未知参数：--no-such-option`，退出码 2 | `scripts/build.sh:61` | 本机 | 能 |
| B-04 | 本机 | `bash scripts/build.sh --check --sign` | 用法和 `错误：只接受一个参数`，退出码 2；没有去找 DevEco Studio，也没有签名 | `scripts/build.sh:54` | 本机 | 能 |
| B-05 | 本机，没有 DevEco Studio | `bash scripts/build.sh`、`bash scripts/build.sh --check` | 标准错误是 `错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录`，退出码 4；没有生成 `dist/` | `scripts/build.sh:76` | 本机 | 能 |
| B-06 | 本机，没有 DevEco Studio | `bash scripts/build.sh --sign` | 按代码推导，与 B-05 相同，退出码 4：脚本先找 DevEco Studio，之后才检查签名的环境变量，所以不编译、不签名。本文没有运行这条命令 | `scripts/build.sh:76`、`270` | 本机 | 能，没有运行 |
| B-07 | 构建机 | `scripts/build.sh` | 退出码 0；生成 `dist/hue-init`、`dist/libhueshim.so`、`dist/SHA256SUMS`；输出里有 `核对通过` 和 `产物在 dist/` | `scripts/build.sh:275–298` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-08 | 构建机；已有产物 | `scripts/build.sh --check` | 退出码 0；两个产物各有若干行 `ok`（架构、类型、依赖的共享库、导出的动态符号，`hue-init` 另有符号表一项），最后是 `核对通过` | `scripts/build.sh:125–188` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-09 | 构建机；没有 `dist/` 目录 | `scripts/build.sh --check` | `不符合 hue-init 不存在`、`不符合 libhueshim.so 不存在`，最后一行 `核对不通过`，退出码 1 | `scripts/build.sh:128`、`186`、`264` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-10 | 构建机；把一个 x86-64 的 ELF 文件复制成 `dist/hue-init` | `scripts/build.sh --check` | 一行 `不符合 hue-init 的架构：预期 … 实际 …`，退出码 1 | `scripts/build.sh:131–135` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-11 | 构建机；已有产物 | 在 `dist/` 里运行 `sha256sum -c SHA256SUMS` | 每个文件都是 `OK`，退出码 0 | `docs/build.zh-CN.md:32` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-12 | 构建机 | 连续运行两次 `scripts/build.sh`，比较两次的 `dist/SHA256SUMS` | 未核实。文档只说明 SHA-256 与所用的 DevEco Studio 有关（`docs/build.zh-CN.md:114`），同一台电脑上两次编译的结果是否相同没有说明 | `docs/build.zh-CN.md:114` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-13 | 构建机 | `scripts/build.sh --sign`，不给出证书的环境变量 | 退出码 0；生成 `dist/hue-init.signed`；输出里有 `签名已核对：self-sign`；`dist/SHA256SUMS` 有三行 | `scripts/build.sh:243–257`；`docs/build.zh-CN.md:62`、`72` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-14 | 构建机 | 只设置三个证书环境变量中的一个（值随便填，不指向真实的文件），运行 `--sign` | `证书签名要同时给出 …；不退回自签`，退出码 5；在编译之前停止，`dist/` 不变 | `scripts/build.sh:223–225`；`docs/build.zh-CN.md:94` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-15 | 构建机 | 三个证书环境变量都设置，前两个指向的文件不存在 | 退出码 5 | `scripts/build.sh:227–228` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-16 | 构建机；有证书链文件、密钥库文件和密钥别名 | `scripts/build.sh --sign` | 退出码 0；输出里有 `签名已核对：certificate` | `scripts/build.sh:236–257`；`docs/build.zh-CN.md:73`、`96` | 构建机 | 不能：缺签名材料（第 7.3 节） |
| B-17 | 构建机；运行过 `--sign` | 再运行不带参数的 `scripts/build.sh` | 输出里有以 `注意：dist/hue-init.signed 是以前运行 --sign 留下的` 开头的一行；`dist/SHA256SUMS` 只有两行 | `scripts/build.sh:299–306` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-18 | 构建机；证书和密钥库设有口令 | 运行 `--sign`，查看输出 | 签名工具输出的最后三行里，口令被换成 `***` | `scripts/build.sh:248–251`；`docs/build.zh-CN.md:97` | 构建机 | 不能：缺签名材料（第 7.3 节） |

### 3.13 提交前扫描脚本

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| P-01 | 本机 | `python3 scripts/scan_before_commit.py --all` | `命中 0 处`，退出码 0 | `scripts/scan_before_commit.py:385–386` | 本机 | 能 |
| P-02 | 本机 | `python3 scripts/scan_before_commit_test.py` | `Ran 13 tests`、`OK`，退出码 0 | `scripts/scan_before_commit_test.py`（13 个 `test_` 方法） | 本机 | 能 |
| P-03 | 本机；暂存区里只有本文的两份文档 | `python3 scripts/scan_before_commit.py` | `扫描范围：暂存区里的 2 个文件`，`命中 0 处`，退出码 0 | `scripts/scan_before_commit.py:367–373`、`385–386` | 本机 | 能 |
| P-04 | 本机；暂存区里没有文件 | `python3 scripts/scan_before_commit.py` | `暂存区里没有要提交的文件`，退出码 0 | `scripts/scan_before_commit.py:368–371` | 本机 | 能 |
| P-05 | 本机；暂存区里放着一个含内部地址写法的文件（用测试文件里的示例写法） | `python3 scripts/scan_before_commit.py` | 输出 `命中` 的处数，退出码 1 | `scripts/scan_before_commit.py:13`、`386`；`scripts/scan_before_commit_test.py:188–197` | 本机 | 能 |
| P-06 | 本机；工作区里有未入库、没有被忽略的文件 | `python3 scripts/scan_before_commit.py --worktree` | 这些文件也被扫描；加 `--all` 时它们不在扫描范围里 | `scripts/scan_before_commit.py:8–9`、`247–252`；`scripts/scan_before_commit_test.py:234–249` | 本机 | 能 |

## 4. 宿主侧检查：垫片 `libhueshim.so`，以及 `hue-init` 在 `fork` 之前的表现

### 4.1 命令与结果

在本机（第 1.3 节）运行，2026-12-29：

| 命令 | 退出码 | 结果 |
|---|---|---|
| `gcc -fsyntax-only runtime/hue_shim.c` | 0 | 一条警告：`runtime/hue_shim.c:325` 把空指针传给声明为不允许为空的参数（`stat` 的第 2 个参数，`-Wnonnull`） |
| `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c` | 0 | 两条警告：`runtime/hue_shim.c:323` 参数 `mode` 没有用到（`-Wunused-parameter`）；`runtime/hue_shim.c:325` 同上 |
| `gcc -fsyntax-only -D__MUSL__ runtime/hue_shim.c` | 0 | 与第一条相同：源文件里没有用到 `__MUSL__`，只有 `scripts/build.sh:276` 传了这个定义 |
| `gcc -O2 -fPIC -shared -o libhueshim.so runtime/hue_shim.c -ldl`（输出放在仓库之外，核对后删除） | 0 | 能链接成 x86-64 的共享库。`nm -D --defined-only` 列出的已定义符号正好是 26 个垫片函数名，与 `scripts/build.sh:110–111` 的清单相同；依赖的共享库是 `libc.so.6`。它不满足 `scripts/build.sh --check` 的预期（有 `_init`、`_fini`，依赖 `libc.so`；`scripts/build.sh:152`、`171–177`），所以 `--check` 的核对不能原样用在宿主的 gcc 产物上 |
| `gcc -fsyntax-only -I tests/stub runtime/hue_init.c` | 0 | 没有输出。`-I tests/stub` 让编译器用 `tests/stub/asm/ptrace.h` 顶替 aarch64 的 `asm/ptrace.h`，这个桩头文件只定义了 `struct user_pt_regs`（`tests/stub/asm/ptrace.h:11–16`）。这是 `scripts/test_host.sh` 做的语法检查（`scripts/test_host.sh:73–78`），只说明语法没有问题 |
| `gcc -fsyntax-only runtime/hue_init.c` | 1 | 不通过：第 142 行先有一条警告，随后有 5 条错误，在第 163、164、216、255、338 行，原因都是 x86_64 的头文件里没有 `struct user_pt_regs`。这是体系结构不同造成的，不是代码的错误；用 aarch64 的编译器能否通过，本文没有核对 |

### 4.2 两条警告说明什么

- 第 323 行：`access` 没有用到参数 `mode`。这是文档写明的行为：`access` 只判断路径是否存在，不看 `mode`（`docs/how-it-works.zh-CN.md:184`）。这条警告不影响行为。
- 第 325 行：`faccessat` 收到绝对路径时执行的是 `stat(p, 0)`，把空指针当作 `stat` 的缓冲区。按代码推导，这一处调用不会成功，无论路径是否存在 `faccessat` 都返回 -1；这与 `docs/how-it-works.zh-CN.md:185` 的说明（交给 `stat` 判断路径是否存在）不一致。在目标平台上的实际结果未核实。是否缺陷由开发判断。

### 4.3 这种检查的局限

- 宿主的头文件是 glibc 的，目标是 musl。语法检查只能说明源文件能通过 glibc 头文件的检查，不能说明它能通过 musl 头文件的检查，更不能说明链接之后的行为相同。
- 本文看到的具体差异：第 325 行的警告来自 glibc 头文件里 `stat` 的属性声明；musl 的头文件里有没有同样的声明，本文没有核对，所以这条警告在目标工具链上会不会出现也未核实；宿主产物依赖 `libc.so.6`，目标产物依赖 `libc.so`；宿主 gcc 产物的已定义动态符号里没有 `_init`、`_fini`；`scripts/build.sh` 用的是 clang，参数是 `--target=aarch64-linux-ohos` 和 `-D__MUSL__ -O2 -fPIC -shared -ldl`（`scripts/build.sh:200`、`276`），与 gcc 不同。
- 本文没有核对、只有用 SDK 编译并在真机上运行才能核对的：musl 头文件下 `struct dirent` 的大小和字段（垫片在 `readdir` 里自己填写这个结构，`runtime/hue_shim.c:383–392`）；`dlsym(RTLD_NEXT, …)` 在目标动态链接器上的行为；glibc 内部不经过垫片的调用（例如 `fopen` 在内部打开文件时不一定经过垫片接管的 `open`）。
- 在 `-O2` 下链接时多出一条警告：`runtime/hue_shim.c:99` 的 `snprintf` 可能截断输出（`-Wformat-truncation`）；再加 `-Wall -Wextra` 时警告共有 24 条，本文没有逐条查看。
- `scripts/test_host.sh` 用 `-O2 -Wall -Wextra` 编译 `runtime/hue_path.c` 和 `tests/test_hue_path.c`（`scripts/test_host.sh:66`），现在没有警告，标准错误没有输出（2026-12-30 在提交 d5b05ed 上运行，第 1.3 节）。原来编译 `runtime/hue_path.c` 时有一条同类警告：`load_config` 里拼接上层目录的 `snprintf` 可能截断输出（`-Wformat-truncation`）；PB-24 实施之后这一处改为先检查长度再用 `memcpy` 复制（`runtime/hue_path.c:48–55`），这条警告已经消失。`runtime/hue_init.c` 的语法检查没有打开 `-Wall`。`scripts/build.sh` 编译时也没有打开 `-Wall`（`scripts/build.sh:275–276`），正式构建不会报告这些警告。
- `-fsyntax-only` 不产生任何文件。
- PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`），所以垫片的检查优先级低于 `hue-init`。要不要给垫片做功能测试，见第 7.4 节。

### 4.4 `hue-init` 在 `fork` 之前的表现

这一项核对的是 `runtime/hue_init.c:268`：`load_config` 返回非 0 时，`hue-init` 以退出码 1 结束，不启动被跟踪的程序（PB-24）。单元测试只到 `load_config` 这一层（E-28 到 E-30），这一行此前只有语法检查。做法是用桩头文件顶替 aarch64 的 `asm/ptrace.h`，把 `runtime/hue_init.c` 和 `runtime/hue_path.c` 链接成一个程序再运行。

它只覆盖 `fork` 之前的一段，不代表目标平台，也不能代替目标工具链上的编译。`fork` 之后的跟踪部分在 x86_64 上不起作用：按代码推导，`runtime/hue_init.c` 里的系统调用编号（`runtime/hue_init.c:79–93`）和寄存器结构都是 aarch64 的，x86_64 上的系统调用对不上号；本机运行时（下表最后两行），`HUE_TRACE_DEBUG=1` 下标准错误只有三行日志，没有改写路径的日志，被跟踪的程序在给出的路径上建出了文件。真机上的行为见第 3.2 节的 X-12 到 X-16，还没有核对过。

在本机（第 1.3 节）运行，2026-12-30，在提交 c7d3553 的独立工作树里；编译产物和运行时建出的文件放在工作树之外的临时目录里，核对后删除：

| 命令 | 退出码 | 结果 |
|---|---|---|
| `gcc -O2 -Wall -Wextra -I tests/stub runtime/hue_init.c runtime/hue_path.c -o <临时目录>/hue-init` | 0 | 链接成 x86-64 的可执行文件。一条警告：`runtime/hue_init.c:320` 的变量 `event` 没有用到（`-Wunused-variable`）；`scripts/test_host.sh` 的语法检查没有打开 `-Wall`（第 4.3 节），所以那里看不到它 |
| `HUE_JOB_HOME` 设成 4096 个字节，运行 `hue-init /bin/sh -c 'echo started > <临时目录>/started'`；`HUE_JOB_HOME` 换成 4085 个字节再做一次 | 1、1 | 两次的标准错误都恰好一行 `[hue] HUE_JOB_HOME is too long, not started`，标准输出没有内容，`started` 文件不存在 |
| 每次只把 `HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 中的一个设成 4096 个字节，命令同上；三个变量各一次 | 1、1、1 | 标准错误各恰好一行，分别写明 `HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL`；标准输出没有内容，`started` 文件不存在 |
| `HUE_IMAGE_ROOT` 和 `HUE_HOME_REAL` 同时设成 4096 个字节，命令同上 | 1 | 标准错误恰好两行，依次写明 `HUE_IMAGE_ROOT`、`HUE_HOME_REAL`；`started` 文件不存在 |
| `HUE_JOB_HOME` 取 4084 个字节，其余三个变量各取 4095 个字节，`HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'echo started > <临时目录>/started'` | 0 | 标准错误依次是 `[hue] TRACEME ok`、`[hue] child <进程号> initial stop sig=19`、`[hue] done, exit=0`，没有 `is too long, not started` 的行：值取上限时 `hue-init` 不拒绝启动，照常 `fork` 并运行被跟踪的程序。`fork` 之后的结果不代表真机（见本节开头） |
| 四个变量都不设，`HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'echo hi'` | 0 | 标准输出一行 `hi`；标准错误是同样三行日志（进程号不同），没有 `is too long, not started` 的行 |

值是 `/j/` 后面接 `a`，总长度是写明的字节数（同 E-28 到 E-30）。

## 5. 测试工具的建议

### 5.1 要先改程序才能做的

由项目经理和开发决定。

1. （已实施）把 `translate_path`、`reverse_translate` 和读配置的代码拆到单独的编译单元 `runtime/hue_path.c` 和头文件 `runtime/hue_path.h` 里，`runtime/hue_init.c` 只保留 ptrace 的部分；同时加上单元测试 `tests/test_hue_path.c` 和运行它的 `scripts/test_host.sh`，`scripts/build.sh` 的编译命令也加上了新的源文件（`scripts/build.sh:275`）。第 3.3–3.6 节和第 3.11 节 D-03 的 61 个用例因此能在本机自动运行，不用再靠不在仓库里的夹具。
2. 给「新路径放不进缓冲区」（`runtime/hue_init.c:225`）和「暂存区写不进去」（`runtime/hue_init.c:156–157`）这两个分支各拆出一个可以单独调用的小函数，或者加一个只用于测试的开关。现在这两个分支在真机上很难走到（G-18、W-01）。同样只有语法检查、没有单元测试的还有 `runtime/hue_init.c:140–169` 的 `rewrite_path_arg`：路径过长时不改写并打印一行日志的处理（E-18 只测了 `translate_path` 这一层）。
3. 测试用的辅助程序的源码已经写好，在 `tests/helper/hue-test-helper.c`，本机能编译；用 SDK 编译和签名要等构建机（第 7.1 节）。它能发出指定的系统调用、在栈很小的线程里运行、创建线程和大量子进程、用 `vfork` 和 `posix_spawn` 产生子进程；每个子命令对应的用例编号写在文件开头的注释里，运行时的参数是 `--list` 时打印同一份清单。本机编译：`gcc -Wall -Wextra -std=c11 -pthread -o hue-test-helper tests/helper/hue-test-helper.c`。S-03、C-03、C-06、C-07、G-16 到 G-18、W-01 到 W-03，以及修复方案（`docs/fix-plan.zh-CN.md`）3.5、3.8、3.10、3.11、3.14 节新增的真机用例都要用它。
4. `scripts/build.sh --check` 预期的符号清单（`scripts/build.sh:110–111`）和 `runtime/hue_shim.c` 里的函数定义是手工保持一致的。可以加一个检查，从源文件里数出函数定义再比较。本文核对过：现在两边都是 26 个，名字相同（第 4.1 节）。

### 5.2 要先下载工具的

是否允许下载，由老板决定（第 7.2 节）。

1. 带 OpenHarmony SDK 的 DevEco Studio：编译、核对和签名的正式环境。写这份方案的电脑上没有。
2. aarch64 交叉工具链和 qemu-user：有了它们，本机可以检查 `runtime/hue_init.c` 能否为 aarch64 编译，也可以试着在 qemu-user 里运行 `hue-init`。它们不是正式的构建环境，结果不能代替 DevEco Studio 的产物；qemu-user 能不能支持 `hue-init` 用到的 ptrace 功能，未核实。
3. 检查 shell 脚本的静态工具（如 ShellCheck）：用来检查 `scripts/build.sh`。不是必需。

### 5.3 要真机和签名材料的

由老板决定（第 7.3 节）。

1. 一台 HarmonyOS 电脑，能安装带调试功能的 PolarisTerm，或者能把文件放进应用的目录。
2. 签名材料：给 `hue-init` 签名（自签或证书签名）；给辅助程序和镜像里的每个可执行文件用用户证书签名（`docs/image-spec.zh-CN.md:105–113`）。
3. 一个按镜像规范布置的最小测试镜像，至少有 `bin/sh`、`bin/ls` 等，连同它的 SHA-256 清单。
4. 有人操作设备、记录结果：由谁承担要定下来。

## 6. 持续集成的建议

### 6.1 加进 `ci.yml` 的检查：五项已实施，一项没有加

都不需要 OpenHarmony SDK，用的是 `ubuntu-latest` 自带的工具或 `ci.yml` 已经装好的 Python。第 1 到第 5 项已经在提交 93c1182（合并提交 f8836a8）里加进 `ci.yml`；第 6 项没有加。

1. （已实施）`bash scripts/test_host.sh`：宿主侧的单元测试（`tests/test_hue_path.c`，61 个用例、192 个输入）和 `runtime/hue_init.c` 的语法检查（第 1.1 节），只需要 gcc。持续集成现在运行它（`.github/workflows/ci.yml:28`）。
2. （已实施）`python scripts/scan_before_commit_test.py`：扫描脚本的 13 个测试。持续集成现在运行它（`.github/workflows/ci.yml:27`）。
3. （已实施）`gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`：垫片的语法检查，带 `-Wall -Wextra`，警告只报告、不使这一步失败（`.github/workflows/ci.yml:29–31`）；第 4.2 节的两条警告处理之后再决定是否拦截。
4. （已实施）`scripts/build.sh` 退出码的检查：`bash scripts/build.sh -h` 应以 0 结束（`.github/workflows/ci.yml:23`）；`bash scripts/build.sh --no-such-option` 应以 2 结束（`.github/workflows/ci.yml:24`）；`bash scripts/build.sh --check` 在托管运行机上应以 4 结束（`.github/workflows/ci.yml:25`；那里没有 DevEco Studio，`scripts/build.sh:76`）。退出码不是预期的那一个时，那一步失败。
5. （已实施）文档配对的检查：`scripts/check_doc_pairs.py` 检查 `docs/` 下每个 `.zh-CN.md` 文件都有同名的不带后缀的文件、两份的小节标题数量和级别序列相同，顶层的 README、CONTRIBUTING、CODE_OF_CONDUCT、SECURITY 四对也在检查范围里（`.github/workflows/ci.yml:32`）。
6. （没有加）`git diff --check`：检查空白符。没有加进 `ci.yml`：持续集成检出的工作区里，不带提交范围的 `git diff --check` 什么都不检查；要加这一项，需要让检出带上足够的提交历史，再对提交范围运行它。

### 6.2 要等决定之后才能加的检查

1. 用 DevEco Studio 的 SDK 编译并运行 `scripts/build.sh --check`：要么在托管运行机上下载 SDK（许可证、体积和下载地址是否稳定，未核实），要么用一台带 SDK 的自托管运行机。等第 7.1 节、第 7.2 节的决定。
2. 用 aarch64 交叉工具链做 `runtime/hue_init.c` 的编译检查：等是否允许下载工具链的决定（第 7.2 节）。`scripts/test_host.sh` 里的语法检查用的是替代的头文件，只能说明语法没有问题。
3. （已实施）宿主侧测试进持续集成：已经加进 `ci.yml`（第 6.1 节第 1 到第 3 项）。持续集成现在对 `runtime/` 下的三个源文件都有检查（`hue_path.c` 随单元测试编译并运行，`hue_init.c` 和 `hue_shim.c` 只做语法检查），仍然不编译，跟踪部分的行为仍然没有自动检查（第 1.2 节）。
4. `--sign` 不适合放在多人共用的托管运行机上：签名工具运行时，同一台电脑上同一用户的别的进程可以在进程列表里看到口令（`scripts/build.sh:25–26`）。签名只在指定的构建机上做。
5. 真机上的测试不能放进持续集成。可以在合并请求的说明里要求写明在哪台设备上运行了什么；`.github/PULL_REQUEST_TEMPLATE.md` 已有「How it was tested」一栏。

## 7. 需要决定或协调的事项

### 7.1 构建和签名放在哪台电脑上做

由老板决定，总调度协调。

- 背景：`scripts/build.sh` 只认 DevEco Studio 自带的 OpenHarmony SDK（`scripts/build.sh:67–76`）。写这份方案的电脑是 x86_64 的 Ubuntu，没有它，`scripts/build.sh` 和 `--check` 都以退出码 4 结束（第 1.3 节）。持续集成也不编译（`.github/workflows/ci.yml:17–19`）。写这份方案时没有在带 DevEco Studio 的电脑上运行过它，本文也没有它的运行结果可以引用。
- 选项：
  - A. 指定一台带 DevEco Studio 的 Windows 电脑负责构建、核对和签名，把产物连同 `dist/SHA256SUMS` 交给测试。
  - B. 在现在这台 Ubuntu 电脑上安装 DevEco Studio。它有没有 Linux 版本，未核实；签名材料要不要也放在这台电脑上，要另外决定。
  - C. 在持续集成的运行机上安装 SDK，每次提交自动构建，不签名。
- 建议：A。签名材料只放在那一台电脑上（`docs/build.zh-CN.md:97` 要求签名在自己的开发机上做）。A 和 C 可以同时采用。
- 拖着不决定的影响：没有产物，第 3 节里所有要在真机上运行的用例都不能开始；`scripts/build.sh` 的成功路径和 `--check` 的核对都没有人验证过。

### 7.2 是否允许下载交叉工具链

由老板决定。

- 背景：本机只有 gcc。装上 aarch64 交叉工具链之后，可以在本机检查 `runtime/hue_init.c` 能否为 aarch64 编译，也可以试着在 qemu-user 里运行 `hue-init`。现在 `runtime/hue_init.c` 在本机能用替代的头文件做语法检查（第 4.1 节），也能用它链接成 x86-64 的程序、核对 `fork` 之前的表现（第 4.4 节），但不能为 aarch64 编译，`fork` 之后的跟踪部分在本机也核对不了；持续集成也不编译。
- 选项：
  - A. 不下载。`runtime/hue_init.c` 的编译问题只能等到有 DevEco Studio 的电脑上才会发现。
  - B. 允许在持续集成或本机安装发行版自带的 aarch64 工具链和 qemu-user。它们面向 glibc，不是目标平台，只用来发现编译错误和做粗略的运行试验。
  - C. 另外找面向 musl 的 aarch64 工具链。它更接近目标，但来源需要另行审查。
- 建议：B，作为成本低的冒烟检查，并在结果里注明它不是正式的构建。
- 拖着不决定的影响：只在 aarch64 或 musl 的头文件下才会出现的编译错误，现在没有任何一道检查能发现；持续集成对 `runtime/hue_init.c` 只有用桩头文件做的语法检查，没有编译。

### 7.3 真机和签名材料怎么安排

由老板决定。

- 背景：真机上的测试需要签名后的 `hue-init`（`docs/build.zh-CN.md:62–66`）、按镜像规范布置的镜像，以及为测试另外编写的辅助程序；镜像里的每个可执行文件都要用用户证书签名（`docs/image-spec.zh-CN.md:105–113`）。自签的 `hue-init` 能不能在设备上运行，文档没有说明（`docs/build.zh-CN.md:98`：脚本不检查这一点），未核实。
- 选项：
  - A. 指定一台测试设备和一个保管签名材料的人，由他在构建机上给测试用的程序签名。
  - B. 只用自签的 `hue-init`，先弄清它能不能在设备上运行。辅助程序不签名就不能用，S-03、C-03、C-06、C-07、G-16、G-17、W-01 到 W-03 这些用例做不了。
  - C. 把真机上的测试整体放到 PolarisTerm 联调的阶段，由负责 PolarisTerm 的人兼做。
- 建议：先做 B 里的第一步，弄清自签的 `hue-init` 能不能在设备上运行；然后按 A 进行。
- 拖着不决定的影响：`hue-init` 的路径翻译现在只有本机的单元测试（只到函数这一层），退出码、信号和子进程这些核心行为只有文档和代码推导，在设备上都没有运行过的记录；第 3 节里写「缺真机和签名」的用例都不能开始。

### 7.4 要不要给垫片做功能测试

由项目经理决定。

- 背景：PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`）。垫片现在只有本文第 4.1 节到第 4.3 节的宿主侧语法检查。
- 选项：
  - A. 不做功能测试，只保留语法检查，在文档里说明垫片没有经过运行验证。
  - B. 在本机用 gcc 编译垫片，在 glibc 上用 `LD_PRELOAD` 做功能测试。不需要下载；但结果不能代表 musl，要另写说明。
  - C. 等有了真机和签名材料，在真机上做。
- 建议：A，等 PolarisTerm 重新用到垫片时再按 B 或 C 安排；第 4.2 节第 325 行的问题交给开发处理。
- 拖着不决定的影响：不影响 `hue-init` 的测试；测试的人力会不确定要不要投到垫片上。

### 7.5 拆分纯函数以便做单元测试：已实施

这一项原来请项目经理和开发决定，现在已经实施；编号保留，记录原来的问题和结果。

- 原来的背景：`translate_path`、`reverse_translate` 和读配置的代码在 `runtime/hue_init.c` 里，与 ptrace 部分在一起，本机没法编译，第 3.3–3.6 节的用例只能靠不在仓库里的夹具核对。
- 已实施的内容：这三段代码拆到了 `runtime/hue_path.c` 和 `runtime/hue_path.h`，`runtime/hue_init.c` 只保留 ptrace 的部分，行为不变；单元测试 `tests/test_hue_path.c`（61 个用例、192 个输入）由 `scripts/test_host.sh` 在本机运行，全部通过（第 1.3 节）。拆分之后，修复方案批次 1 的七项修复改变了部分用例的预期结果，PB-24 又新增了 E-28 到 E-30 和真机用例 X-12 到 X-16，本文已按现行代码更新（第 3 节、第 9 节）。
- 后续：`scripts/test_host.sh` 已经加进持续集成（第 6.1 节第 1 项）。`runtime/hue_init.c` 的编译检查和跟踪部分的自动测试还没有做：前者要等第 7.1 节、第 7.2 节的决定，后者要等真机（第 7.3 节）。

## 8. 没有核实的事项

- `hue-init` 在 HarmonyOS 上的全部行为：应用进程里 `PTRACE_TRACEME` 能否成功，设备内核是否支持 `PTRACE_GET_SYSCALL_INFO`，自动跟踪的子进程是否继承 `PTRACE_O_EXITKILL`，`vfork` 出来的子进程是否被自动跟踪。第 3 节里运行位置是真机的用例，预期结果都是按代码和文档推导的。
- 修复方案批次 1 在真机上的效果：`cd /` 之后 `getcwd` 得到 `/`（G-15）、路径过长时不改写并打印日志，都没有在设备上运行过。`runtime/hue_init.c` 里读出被跟踪进程的路径、改写参数时对过长路径的处理（`runtime/hue_init.c:140–169`）只有语法检查，没有测试。
- PB-24 在真机上的效果：四个变量里有一个的值放不下时，`hue-init` 向标准错误打印一行、以退出码 1 结束、不启动被跟踪的程序（`runtime/hue_init.c:268`；X-12 到 X-16）。本机用单元测试核对了 `load_config` 的返回值和标准错误上的那一行（E-28 到 E-30），又用 x86-64 的 `hue-init` 核对了 `fork` 之前的一段：打印的行、退出码 1 和被跟踪的程序没有启动（第 4.4 节）；后一个结果不代表目标平台。这些在设备上都没有运行过。
- 自签的 `hue-init` 能否在设备上运行（`docs/build.zh-CN.md:98`）。
- 设备上有没有物理的 `/bin/sh`、`/usr/bin`；`hue-init` 运行命令时 `execvp` 在设备上实际找到的是什么。
- 设备上物理的 `/tmp` 能否写入（影响 Y-03、Y-04 的结果）。
- qemu-user 能否运行 `hue-init` 所依赖的 ptrace 功能。
- aarch64 交叉工具链（面向 glibc 或 musl）能否编译 `runtime/hue_init.c`；DevEco Studio 有没有 Linux 版本。
- `scripts/build.sh` 在构建机上的全部结果：成功时的输出、`--check` 的逐项结果、`--sign` 的自签和证书签名、同一台电脑上两次编译的 SHA-256 是否相同。`scripts/build.sh` 现在把 `runtime/hue_init.c` 和 `runtime/hue_path.c` 一起编译（`scripts/build.sh:275`），这条命令还没有在构建机上运行过。
- 第 4.2 节第 325 行的问题在目标平台上的实际结果；垫片在 musl 上的行为。
- 镜像里的工具实际发出哪些系统调用（影响 Y-02、Y-06 的判断）。
- 扫描脚本在持续集成使用的 Python 3.12 上的结果（本机是 3.14.4）。
- `scripts/test_host.sh` 和 `.github/workflows/ci.yml` 里其余几条命令在持续集成使用的 `ubuntu-latest` 上的结果（本机是 Ubuntu 26.04.1、gcc 15.2.0；十条命令 2026-12-29 在本机逐条运行，用 `python3` 代替 `python`，退出码都是 0）。
- 辅助程序 `tests/helper/hue-test-helper.c` 只在本机用 gcc 编译过（x86_64，没有警告）；用 SDK 为 aarch64 编译、签名和在真机上运行，都没有做。
- `docs/image-spec.zh-CN.md` 第 4 节的路径翻译表与 `runtime/hue_path.c` 的规则并不完全相同（例如 `/etc`：规范写的是透传或镜像，代码是透传；其余路径：规范写的是透传，代码是翻译到镜像根目录）。以代码为准的测试用例见第 3.3 节；两份文档要不要统一，由维护者判断。

## 9. 核对时看到的现行行为

下面这些是核对用例时看到的、与文档不完全一致或出乎意料的现行行为。它们不一定是缺陷；是否修改由开发和项目经理判断。测试方案按现行代码写预期结果，并在这里逐条列出，修改之后对应的用例要跟着改。其中 F-01、F-02、F-03、F-05、F-06、F-10 和 F-04 的一部分已经在修复方案批次 1 里修改，F-13 已经在 PB-24（修复方案 3.15 节）里修改：这几条的「现象」一栏先写修改前看到的行为，再写现在的行为；F-01 到 F-12 的编号保留，供 `docs/fix-plan.zh-CN.md` 对照；其余条目仍是现行的行为。

| 编号 | 现象 | 依据 | 相关用例 |
|---|---|---|---|
| F-01 | 已修改（PB-15）。原来 `cd /` 之后调用 getcwd 得到空字符串；现在去掉 `$IMAGE` 之后什么也不剩时输出 `/` | `runtime/hue_path.c:228–231` | G-05、G-15 |
| F-02 | 已修改（PB-16）。原来没有设置 `HUE_IMAGE_ROOT` 时，`getcwd` 的反向翻译把真实 HOME 之下的物理路径去掉前缀，而正向翻译不改写它，两边不互逆；现在删掉了单独处理 `$IMAGE/storage/Users/currentUser` 的一条，这类路径按「以 `$IMAGE` 开头」处理，没有镜像时不变 | `runtime/hue_path.c:226–231` | G-03、G-08、G-10 |
| F-03 | 已修改（PB-17）。原来第 2、3、7 条规则只比较前缀，不看前缀后面是什么字符；现在以 `$HOME_REAL`、`$HOME_REAL/usr/local`、`$HOME_REAL/.hue`、`$IMAGE` 开头的判断都要求前缀后面是结尾或 `/` | `runtime/hue_path.c:134`、`136`、`151`、`174` | E-19、E-20、E-21、E-26 |
| F-04 | 部分修改（PB-07 第一步）。原来路径里的 `.` 和 `..` 都不做规范化；现在匹配规则之前先去掉「.」这一段、合并连续的斜杠、去掉紧跟在根后面的「..」，其余的 `..` 仍然保持原样，`/root/../…` 这样的输入翻译之后还带着 `..` | `runtime/hue_path.c:87–117`、`162–164` | E-15、E-16、E-17 |
| F-05 | 已修改（PB-18）。原来没有设置 `HUE_IMAGE_ROOT` 时，`$HOME_REAL/.hue/…` 被翻译到文件系统顶层的物理路径；现在这一条不生效，路径不变 | `runtime/hue_path.c:151`、`154–158` | E-12 |
| F-06 | 已修改（PB-12）。原来路径加上前缀之后超过 `PATH_MAX` 时，输出被截断，没有报告；现在翻译结果放不进缓冲区时不截断，按不改写处理，并向标准错误打印一行日志。跟踪部分读出的路径在 `PATH_MAX` 之内找不到结尾的空字符时，同样不改写并打印一行日志 | `runtime/hue_path.c:71–81`；`runtime/hue_init.c:115`、`144–149` | E-18 |
| F-07 | `renameat` 只改写旧路径，`symlinkat` 不改写任何参数 | `runtime/hue_init.c:245–246` | Y-03、Y-04 |
| F-08 | 不在处理表里的带路径的系统调用（如 `fchmodat`、`utimensat`）不改写 | `runtime/hue_init.c:238–252` | Y-06 |
| F-09 | `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 被丢弃，被跟踪的程序不能用这些信号停下来 | `runtime/hue_init.c:354–356` | S-04 |
| F-10 | 已修改（PB-20）。原来 `HUE_TRACE_DEBUG` 设成空串或 `0` 也会打开日志；现在只有空串和 `0` 以外的取值才打开 | `runtime/hue_path.c:57–59` | D-03 |
| F-11 | 「新路径放不进缓冲区」的分支，用默认值时走不到 | `runtime/hue_init.c:225` | G-18 |
| F-12 | 垫片的 `faccessat` 把空指针传给 `stat` | `runtime/hue_shim.c:325` | 第 4.2 节 |
| F-13 | 已修改（PB-24）。原来读配置时，`HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值连结尾的空字符放不进 `PATH_MAX` 个字节的话，只读进前 4095 个字节；`HUE_JOB_HOME` 超过 4084 个字节时，上层目录的结尾被截掉。两种情况都没有任何输出，程序拿着另一个路径继续运行。现在值放不下时 `load_config` 向标准错误打印一行写明变量名并返回 1，`hue-init` 在 `fork` 之前以退出码 1 结束，不启动被跟踪的程序；值放得下时读进来的结果与原来相同 | `runtime/hue_path.c:38–55`；`runtime/hue_init.c:268` | E-28、E-29、E-30 |
