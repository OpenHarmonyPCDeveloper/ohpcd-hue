# 测试方案

[English](testing.md) | [简体中文](testing.zh-CN.md)

本文盘点 ohpcd-hue 现有的测试，说明每一类检查能在哪里做、现在能不能做，列出从代码和文档推导出的测试用例，以及测试工具和持续集成方面的建议。对象是版本 0.1.0（`VERSION` 文件）的提交 `5b07126`。依据是 `runtime/hue_init.c`、`runtime/hue_shim.c`、`scripts/build.sh`、`scripts/scan_before_commit.py`、`scripts/scan_before_commit_test.py`、`.github/workflows/ci.yml` 和 `docs/` 下的三份文档；路径相对于仓库根目录，「文件:行号」是这个提交里的行号。涉及 PolarisTerm 的地方依据它的 `src/main/hue.ts` 和 `docs/known-limitations.zh-CN.md`。

本文只写核实过的内容：在本机运行命令得到的结果写明命令和退出码（第 1.3 节、第 4.1 节）；纯函数用例的预期结果是在本机用临时夹具运行源文件里的函数得到的（第 3.1 节）；其余由代码推导的结论都标明「按代码推导」；没有核实的写在预期结果里，并汇总在第 8 节。本文不给出可以直接利用的攻击步骤：涉及越出预期目录的输入，只写翻译函数的输出，以及它与文档是否一致。

## 1. 测试现状

### 1.1 仓库里有的测试

- 提交前扫描脚本自带 13 个测试（`scripts/scan_before_commit_test.py`，13 个 `test_` 方法），在一个临时的 git 仓库里核对扫描脚本报出什么。它们测的是扫描脚本本身，不是运行时。
- `scripts/build.sh --check` 核对编译产物：架构、类型、依赖的共享库、导出的动态符号和符号表（`scripts/build.sh:125–188`）。它只在有 DevEco Studio 的电脑上能运行，而且要先有产物。
- 持续集成（`.github/workflows/ci.yml:20–22`）运行三条命令：`bash -n scripts/build.sh`、`bash scripts/build.sh --help`、`python scripts/scan_before_commit.py --all`。

### 1.2 仓库里没有的测试

- `runtime/hue_init.c` 没有任何测试：路径翻译规则、退出码、信号处理、子进程跟踪都没有被自动核对过，只写在 `docs/how-it-works.zh-CN.md` 里。
- `runtime/hue_shim.c` 没有任何测试。
- 持续集成不编译（`.github/workflows/ci.yml:17–19` 的注释说明了原因：托管运行机上没有 DevEco Studio），所以 `runtime/` 下的两个源文件在持续集成里连语法都没有检查过。
- 扫描脚本的 13 个测试没有在持续集成里运行（`.github/workflows/ci.yml:20–22` 没有这一步）。
- `scripts/build.sh` 在持续集成里只运行了 `--help`；退出码 2、4、5 的路径没有检查。
- 没有检查 `docs/` 下中英文文档是否成对、小节是否相同的工具。

### 1.3 本机运行仓库自带命令的结果

本机是 x86_64 的 PC，Ubuntu 26.04.1，Python 3.14.4，gcc 15.2.0，glibc 2.43；没有 clang、aarch64 交叉工具链、qemu-user 和 DevEco Studio。2026-12-29 在仓库根目录（提交 `5b07126`，被跟踪的文件没有改动）运行下面五条命令：

| 命令 | 退出码 | 输出要点 |
|---|---|---|
| `bash -n scripts/build.sh` | 0 | 没有输出 |
| `bash scripts/build.sh --help` | 0 | 标准输出是三行用法（`scripts/build.sh:39–45`） |
| `bash scripts/build.sh --check` | 4 | 标准错误：`错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录`（`scripts/build.sh:76`）；没有生成 `dist/` |
| `python3 scripts/scan_before_commit.py --all` | 0 | `扫描范围：全部被跟踪的文件，共 30 个`，`命中 0 处`。另有三类只列出、不算命中的信息：「测试文件里的示例」10 处，都在 `scripts/scan_before_commit_test.py` 里；「其他地址」5 处，在 2 个文件里；「邮箱」8 处，在 5 个文件里 |
| `python3 scripts/scan_before_commit_test.py` | 0 | `Ran 13 tests in 1.440s`，`OK` |

运行 `python3 scripts/scan_before_commit_test.py` 会在 `scripts/` 下生成字节码缓存目录 `__pycache__/`（`.gitignore:20` 已把它排除）；运行后已经删除，工作区里没有被跟踪的文件改动。

为了核对第 3.12 节、第 3.13 节的用例，另外运行了下面几条命令。它们是上面三条脚本命令的另一种用法，同样不下载任何东西，在同一个提交的独立工作区里运行：

| 命令 | 退出码 | 输出要点 |
|---|---|---|
| `bash scripts/build.sh -h` | 0 | 与 `--help` 相同（`scripts/build.sh:60`） |
| `bash scripts/build.sh --no-such-option` | 2 | 用法打到标准错误，最后一行 `错误：未知参数：--no-such-option`（`scripts/build.sh:61`） |
| `bash scripts/build.sh --check --sign` | 2 | 用法和 `错误：只接受一个参数`（`scripts/build.sh:54`）；到此停止，没有去找 DevEco Studio，也没有签名 |
| `bash scripts/build.sh` | 4 | 与 `--check` 相同的一行（`scripts/build.sh:76`）；没有生成 `dist/` |
| `python3 scripts/scan_before_commit.py`（暂存区里没有文件） | 0 | `暂存区里没有要提交的文件`（`scripts/scan_before_commit.py:368–371`） |

`bash scripts/build.sh --sign` 没有运行。

### 1.4 提交前扫描的基线

`python3 scripts/scan_before_commit.py --all` 对全部 30 个被跟踪的文件命中 0 处，所以仓库里原有的命中是 0 处，基线清单为空。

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
| `runtime/hue_init.c` 的语法检查 | aarch64 的头文件 | 不能：x86_64 的头文件里没有 `struct user_pt_regs`（第 4.1 节） | 装了工具链后能；能否通过未核实 | 能，随构建一起编译 | 不适用 |
| 编译正式产物 `dist/hue-init`、`dist/libhueshim.so` | DevEco Studio | 不能：没有 SDK | 不能：`scripts/build.sh` 只认 DevEco Studio 里的 SDK（`scripts/build.sh:67–76`） | 能 | 不适用 |
| `scripts/build.sh --check` 核对产物 | DevEco Studio 里的 `llvm-readelf`、`llvm-nm` 和产物 | 不能：没有产物，也没有这两个工具 | 不能直接运行：脚本先找 DevEco Studio，找不到就以退出码 4 结束（`scripts/build.sh:76`） | 能 | 不适用 |
| `scripts/build.sh --sign` 自签 | DevEco Studio 自带的签名工具 | 不能 | 不能 | 能 | 不适用 |
| `scripts/build.sh --sign` 证书签名 | 签名工具、证书链文件、密钥库文件和密钥别名（`docs/build.zh-CN.md:86–92`） | 不能 | 不能 | 能，还要有签名材料（第 7.3 节） | 不适用 |
| `translate_path`、`reverse_translate` 的函数逻辑 | gcc | 能，用临时夹具（第 3.3–3.6 节）；正式的单元测试要先改程序（第 5.1 节） | 同左 | 不适用 | 不适用 |
| `hue-init` 的启动、退出码、信号、子进程、暂存区和日志 | aarch64 的 `hue-init`；允许 ptrace 的运行环境 | 不能：没有 aarch64 的 `hue-init` | 也许能：qemu-user 是否支持 `hue-init` 用到的 ptrace 功能，未核实 | 不能：构建机不运行 aarch64 的程序 | 能：需要签名后的 `hue-init` 和镜像 |
| 路径翻译在真实程序里的效果 | 镜像里的工具 | 不能 | 不能：没有镜像里的工具 | 不能 | 能 |
| 与 PolarisTerm 的联调 | 装了 PolarisTerm 的设备 | 不能 | 不能 | 不能 | 能 |
| 垫片的功能（`LD_PRELOAD` 之后 26 个函数的行为） | 能加载垫片的程序 | 没有做；在 glibc 上用 `LD_PRELOAD` 可以做，但结果不能代表 musl（第 4.3 节） | 同左 | 不适用 | 不做：PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`） |

## 3. 测试用例清单

### 3.1 约定

每个用例有七项：编号、前置条件、步骤、预期结果、依据、运行位置、现在能不能跑。

前置条件里的几个说法：

- 本机：第 1.3 节的电脑。
- 夹具：在本机上，把 `runtime/hue_init.c` 第 94–114 行（配置）、第 155–245 行（`translate_path`）和第 290–308 行（`reverse_translate`）原样取出来，接一个读环境变量、调用函数、打印返回值和输出的 `main` 函数，用 gcc 编译后运行。夹具不在仓库里。运行位置写「本机（夹具）」的用例，预期结果就是这样得到的。夹具只说明函数对某个输入的输出，不涉及系统调用、寄存器和暂存区。
- 真机：第 2 节的真机。环境变量按 PolarisTerm 的做法设置 `HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL`（`src/main/hue.ts:762–765`）。下文用 `$IMAGE`、`$JOB_HOME`、`$JOB_TMP`、`$HOME_REAL` 代表这四个变量的值；「四个变量都设」指它们都按这个做法设置，「四个变量都不设」指它们都没有设置。
- 辅助程序：为测试另外编写、用 SDK 编译并签名的小程序，用来发出指定的系统调用。现在没有这样的程序。

「现在能不能跑」一栏：写「能」的，预期结果已经在本机核对过；其余的写明缺什么。运行位置写「本机（夹具）」的用例验证的是函数的输出；改写系统调用参数的那一部分（第 3.7 节、第 3.10 节）仍要等真机。

### 3.2 启动与退出码

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| X-01 | 真机 | 运行 `hue-init`，不带命令 | 标准错误打印 `Usage: hue-init <command> [args...]`，退出码 1 | `runtime/hue_init.c:387–390` | 真机 | 不能：缺真机和签名 |
| X-02 | 真机 | `hue-init /no/such/file` | 标准错误有 `hue-init: execvp` 和错误原因，退出码 127 | `runtime/hue_init.c:403–405` | 真机 | 不能：缺真机和签名 |
| X-03 | 真机；另有一个能跟踪 `hue-init` 的跟踪器 | 在那个跟踪器下运行 `hue-init /bin/sh -c true` | 标准错误有 `hue-init: TRACEME` 和错误原因，退出码 126 | `runtime/hue_init.c:397–400` | 真机 | 不能：缺真机和签名；设备上有没有可用的跟踪器，未核实 |
| X-04 | 真机 | `hue-init /bin/sh -c 'exit 7'` | 退出码 7 | `runtime/hue_init.c:430–431`、`488` | 真机 | 不能：缺真机和签名 |
| X-05 | 真机 | `hue-init /bin/sh -c 'exit 255'` | 退出码 255 | 同上 | 真机 | 不能：缺真机和签名 |
| X-06 | 真机 | `hue-init /bin/sh -c 'kill -TERM $$'` | 退出码 143，即 128 加 15 | `runtime/hue_init.c:435–436` | 真机 | 不能：缺真机和签名 |
| X-07 | 真机 | `hue-init /bin/sh -c 'kill -KILL $$'` | 退出码 137，即 128 加 9 | 同上 | 真机 | 不能：缺真机和签名 |
| X-08 | 真机 | `hue-init /bin/sh -c '(sleep 30; exit 9) & exit 5'`，并计时 | 退出码 5；`hue-init` 不等后台的 `sleep` 结束就返回。退出码取的是最初那个子进程的 | `runtime/hue_init.c:430–431` | 真机 | 不能：缺真机和签名 |
| X-09 | 真机；镜像里有 `bin/sh` | `hue-init /bin/sh -c 'echo ok'` | 打印 `ok`。按代码推导，运行的是镜像里的 `bin/sh`：这个 `execve` 的进入停顿同样被拦下，路径改写成 `$IMAGE/bin/sh` | `runtime/hue_init.c:364`、`204–206`、`420` | 真机 | 不能：缺真机和签名 |
| X-10 | 真机；`ls` 只在镜像的 `usr/bin` 里 | `hue-init ls`，`PATH` 是 `/bin:/usr/bin` | 按代码推导，运行的是镜像里的 `ls`：`execvp` 依次尝试的 `/bin/ls`、`/usr/bin/ls` 在进入停顿时被改写成 `$IMAGE/bin/ls`、`$IMAGE/usr/bin/ls` | `runtime/hue_init.c:403`、`364` | 真机 | 不能：缺真机和签名 |
| X-11 | 真机；某个程序只在设备系统的 `/system/bin` 里有 | `PATH` 带上 `/system/bin`，运行 `hue-init <程序名>` | 未核实。按镜像规范，被跟踪的进程执行系统自带的程序会失败（`docs/image-spec.zh-CN.md:10`） | `runtime/hue_init.c:222–234` | 真机 | 不能：缺真机和签名 |

### 3.3 `translate_path` 的每一条规则

本组用例的前置条件相同：夹具，四个变量都设（另有说明的除外）。步骤相同：以「输入」一列的路径调用 `translate_path`，看返回值和输出；返回 1 表示有改写，返回 0 表示不改写。第 2 条规则用到的文件在夹具里事先建好。

| 编号 | 前置条件 | 步骤（输入） | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| T-01 | 夹具；第 1 条 | `relative/file` | 返回 0，输出不变 | `runtime/hue_init.c:157` | 本机（夹具） | 能 |
| T-02 | 夹具；第 1 条 | 空串 | 返回 0，输出空串 | `runtime/hue_init.c:157` | 本机（夹具） | 能 |
| T-03 | 夹具；第 2 条；上层目录和镜像里都没有同名路径 | `$HOME_REAL/usr/local/bin/neither` | 返回 1，输出 `$JOB_HOME/.hue-upper/usr/local/bin/neither` | `runtime/hue_init.c:162–173` | 本机（夹具） | 能 |
| T-04 | 夹具；第 2 条；镜像里有 `usr/local/bin/lo-only` | `$HOME_REAL/usr/local/bin/lo-only` | 返回 1，输出 `$IMAGE/usr/local/bin/lo-only` | `runtime/hue_init.c:171` | 本机（夹具） | 能 |
| T-05 | 夹具；第 2 条；上层目录里有 `usr/local/bin/up-only` | `$HOME_REAL/usr/local/bin/up-only` | 返回 1，输出 `$JOB_HOME/.hue-upper/usr/local/bin/up-only` | `runtime/hue_init.c:170` | 本机（夹具） | 能 |
| T-06 | 夹具；第 2 条；上层目录和镜像里都有 `usr/local/bin/both` | `$HOME_REAL/usr/local/bin/both` | 返回 1，输出上层目录里的路径：上层目录优先 | `runtime/hue_init.c:170–171` | 本机（夹具） | 能 |
| T-07 | 夹具；第 3 条 | `$HOME_REAL/.hue/img1/x` | 返回 1，输出 `$IMAGE/img1/x` | `runtime/hue_init.c:175–178` | 本机（夹具） | 能 |
| T-08 | 夹具；第 4 条 | `$HOME_REAL/.config/app/cfg` | 返回 0，输出不变 | `runtime/hue_init.c:180–183` | 本机（夹具） | 能 |
| T-09 | 夹具；第 5 条 | `/root/.bashrc` | 返回 1，输出 `$JOB_HOME/.bashrc` | `runtime/hue_init.c:187–189` | 本机（夹具） | 能 |
| T-10 | 夹具；第 6 条 | `/tmp/run1/out.txt` | 返回 1，输出 `$JOB_TMP/run1/out.txt` | `runtime/hue_init.c:193–195` | 本机（夹具） | 能 |
| T-11 | 夹具；第 7 条 | `$IMAGE/bin/sh` | 返回 0，输出不变 | `runtime/hue_init.c:198–203` | 本机（夹具） | 能 |
| T-12 | 夹具；第 8 条 | `/bin/sh` | 返回 1，输出 `$IMAGE/bin/sh` | `runtime/hue_init.c:204–206` | 本机（夹具） | 能 |
| T-13 | 夹具；第 8 条 | `/usr/bin/env` | 返回 1，输出 `$IMAGE/usr/bin/env` | `runtime/hue_init.c:208–210` | 本机（夹具） | 能 |
| T-14 | 夹具；第 8 条 | `/usr/local/bin/clang` | 返回 1，输出 `$IMAGE/usr/local/bin/clang` | `runtime/hue_init.c:212–215` | 本机（夹具） | 能 |
| T-15 | 夹具；第 9 条 | 白名单里的 15 个目录（`runtime/hue_init.c:222–227`），各输入它本身和它下面的一个路径 | 30 个输入都返回 0，输出不变 | `runtime/hue_init.c:222–234` | 本机（夹具） | 能 |
| T-16 | 夹具；第 10 条 | `/var/log/app.log` | 返回 1，输出 `$IMAGE/var/log/app.log` | `runtime/hue_init.c:237–239` | 本机（夹具） | 能 |
| T-17 | 夹具；第 11 条；四个变量都不设 | `/var/log/app.log` | 返回 0，输出不变 | `runtime/hue_init.c:242–244` | 本机（夹具） | 能 |

### 3.4 边界情况

步骤与第 3.3 节相同。

| 编号 | 前置条件 | 步骤（输入） | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| E-01 | 夹具 | 正好等于前缀：`/root`、`/tmp`、`/bin`、`/usr/bin` | 都返回 1，输出依次是 `$JOB_HOME`、`$JOB_TMP`、`$IMAGE/bin`、`$IMAGE/usr/bin` | `runtime/hue_init.c:187`、`193`、`204`、`208` | 本机（夹具） | 能 |
| E-02 | 夹具 | 正好等于前缀：`$IMAGE`、`/proc`、`/etc` | 都返回 0，输出不变 | `runtime/hue_init.c:200`、`230` | 本机（夹具） | 能 |
| E-03 | 夹具；两边都没有同名路径 | 正好等于前缀：`$HOME_REAL/usr/local`、`$HOME_REAL/.hue` | 都返回 1，输出依次是 `$JOB_HOME/.hue-upper/usr/local`、`$IMAGE` | `runtime/hue_init.c:164–173`、`175–178` | 本机（夹具） | 能 |
| E-04 | 夹具 | `$HOME_REAL` 本身 | 返回 0，输出不变 | `runtime/hue_init.c:162–183` | 本机（夹具） | 能 |
| E-05 | 夹具 | `/usr/local`，没有结尾的斜杠 | 返回 1，输出 `$IMAGE/usr/local`。它不满足第 8 条（第 8 条要求以 `/usr/local/` 开头），结果来自第 10 条，输出相同 | `runtime/hue_init.c:212`、`237–239` | 本机（夹具） | 能 |
| E-06 | 夹具 | `/rootx` | 返回 1，输出 `$IMAGE/rootx`：不进 `$JOB_HOME` | `runtime/hue_init.c:187`、`237–239` | 本机（夹具） | 能 |
| E-07 | 夹具 | `/binx`、`/usr/binx`、`/tmpx` | 都返回 1，输出依次是 `$IMAGE/binx`、`$IMAGE/usr/binx`、`$IMAGE/tmpx` | `runtime/hue_init.c:193`、`204`、`208`、`237–239` | 本机（夹具） | 能 |
| E-08 | 夹具；四个变量都不设 | `/bin/sh`、`/usr/bin/env`、`/usr/local/bin/clang` | 都返回 0，输出不变：第 8 条不生效 | `runtime/hue_init.c:198` | 本机（夹具） | 能 |
| E-09 | 夹具；四个变量都不设 | `/var/log/app.log`、`/` | 都返回 0，输出不变：第 10 条不生效 | `runtime/hue_init.c:237`、`242–244` | 本机（夹具） | 能 |
| E-10 | 夹具；四个变量都不设 | `/root/.bashrc`、`/tmp/x` | 都返回 1，输出依次是 `/tmp/hue-job-home/.bashrc`、`/tmp/hue-job-tmp/x`：第 5、6 条仍然生效，用的是默认值 | `runtime/hue_init.c:106–109`、`187–195` | 本机（夹具） | 能 |
| E-11 | 夹具；`HUE_IMAGE_ROOT` 设成空串，其余三个变量都设 | `/bin/sh`、`/var/log/app.log` | 都返回 0，输出不变：与不设 `HUE_IMAGE_ROOT` 相同 | `runtime/hue_init.c:104–105`、`198` | 本机（夹具） | 能 |
| E-12 | 夹具；四个变量都不设 | `$HOME_REAL/.hue/img1/x` | 返回 1，输出 `/img1/x`：`$IMAGE` 为空时，第 3 条把路径翻译到文件系统顶层的物理路径。是否缺陷由开发判断 | `runtime/hue_init.c:175–178` | 本机（夹具） | 能 |
| E-13 | 夹具；四个变量都不设；运行夹具的电脑上没有 `/usr/local/bin/neither` | `$HOME_REAL/usr/local/bin/neither` | 返回 1，输出 `/tmp/hue-job-home/.hue-upper/usr/local/bin/neither`：没有镜像时，下层按物理路径 `/usr/local/…` 判断是否存在 | `runtime/hue_init.c:112`、`162–173` | 本机（夹具） | 能 |
| E-14 | 夹具 | `/` | 返回 1，输出 `$IMAGE/`，带结尾的斜杠 | `runtime/hue_init.c:236–239` | 本机（夹具） | 能 |
| E-15 | 夹具 | `/root/../etc/passwd` | 返回 1，输出 `$JOB_HOME/../etc/passwd`：`..` 不做规范化，交给内核按物理路径解析。是否应当先规范化，由开发判断 | `runtime/hue_init.c:187–189` | 本机（夹具） | 能 |
| E-16 | 夹具 | `/bin/../x`、`/./root/.x`、`/x/../root/.x` | 都返回 1，输出依次是 `$IMAGE/bin/../x`、`$IMAGE/./root/.x`、`$IMAGE/x/../root/.x`：`.` 和 `..` 在匹配之后原样保留。后两个输入不经翻译时与 `/root/.x` 是同一个文件，经翻译后落在不同位置 | `runtime/hue_init.c:204–206`、`237–239` | 本机（夹具） | 能 |
| E-17 | 夹具 | `//bin/sh`、`/bin//sh` | 都返回 1，输出依次是 `$IMAGE//bin/sh`、`$IMAGE/bin//sh` | `runtime/hue_init.c:204–206`、`237–239` | 本机（夹具） | 能 |
| E-18 | 夹具 | 4090 个字符的路径：`/` 加 4089 个 `a` | 返回 1，输出只有 4095 个字符：`$IMAGE` 加原路径超过了 `PATH_MAX`，`snprintf` 截断了输出，没有报告。是否缺陷由开发判断 | `runtime/hue_init.c:238`、`251` | 本机（夹具） | 能 |
| E-19 | 夹具 | `$IMAGE` 后面紧跟 `x`，再接 `/y` | 返回 0，输出不变：第 7 条只比较前缀，不看前缀后面是什么字符 | `runtime/hue_init.c:200` | 本机（夹具） | 能 |
| E-20 | 夹具 | `$HOME_REAL` 后面紧跟 `X` | 返回 0，输出不变：先被第 4 条接住，走不到白名单那一步 | `runtime/hue_init.c:162–183` | 本机（夹具） | 能 |
| E-21 | 夹具 | `$HOME_REAL/usr/localx`；`$HOME_REAL/.hue` 后面紧跟 `x`；`$HOME_REAL/.hue-img/x` | 都返回 1，输出依次是 `$JOB_HOME/.hue-upper/usr/localx`、`$IMAGE` 后面紧跟 `x`、`$IMAGE-img/x`：第 2、3 条也只比较前缀 | `runtime/hue_init.c:164`、`175` | 本机（夹具） | 能 |
| E-22 | 夹具 | `/procx`、`/libx`、`/usr/libx`、`/usr/lib64x` | 都返回 1，输出是 `$IMAGE` 加原路径：第 9 条要求前缀后面是结尾或 `/`，这四个输入不在白名单里 | `runtime/hue_init.c:230`、`237–239` | 本机（夹具） | 能 |
| E-23 | 夹具 | `/usr`、`/usr/share/x` | 都返回 1，输出是 `$IMAGE` 加原路径：`/usr` 本身不在白名单里 | `runtime/hue_init.c:222–227`、`237–239` | 本机（夹具） | 能 |
| E-24 | 夹具；测试用的 `$IMAGE` 设在 `/tmp` 之下 | `$IMAGE/bin/sh` | 返回 1，输出是 `$JOB_TMP` 加上 `$IMAGE` 去掉 `/tmp` 之后的部分，再加 `/bin/sh`：第 6 条先于第 7 条判断。测试用的镜像根目录不要放在 `/tmp`、`/root` 之下 | `runtime/hue_init.c:193`、`200` | 本机（夹具） | 能 |
| E-25 | 夹具；`HUE_JOB_HOME`、`HUE_IMAGE_ROOT` 的值带结尾的斜杠 | `/root/x`、`/bin/sh` | 输出里出现两个连续的斜杠：`$JOB_HOME//x`、`$IMAGE//bin/sh` | `runtime/hue_init.c:188`、`205` | 本机（夹具） | 能 |
| E-26 | 夹具；`HUE_HOME_REAL` 设成默认值以外的值 | `$HOME_REAL/a`；`$HOME_REAL` 后面紧跟 `x` | 都返回 0，输出不变 | `runtime/hue_init.c:162–183` | 本机（夹具） | 能 |
| E-27 | 夹具；四个变量都不设 | 读取配置 | `HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的默认值依次是 `/tmp/hue-job-home`、`/tmp/hue-job-tmp`、`/storage/Users/currentUser`，上层目录是 `/tmp/hue-job-home/.hue-upper` | `runtime/hue_init.c:106–112` | 本机（夹具） | 能 |

### 3.5 不改写的情况

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| N-01 | 夹具 | 输入 `./x`、`../x`、`relative/file` | 都返回 0，输出不变 | `runtime/hue_init.c:157`、`253` | 本机（夹具） | 能 |
| N-02 | 夹具 | 输入白名单里的 15 个目录本身和它们下面的路径 | 都返回 0，输出不变（同 T-15） | `runtime/hue_init.c:222–234` | 本机（夹具） | 能 |
| N-03 | 夹具 | 输入 `$IMAGE`、`$IMAGE/`、`$IMAGE/bin/sh` | 都返回 0，输出不变 | `runtime/hue_init.c:200–203` | 本机（夹具） | 能 |
| N-04 | 真机 | `hue-init /bin/sh -c 'cd /root && echo hi > ./rel.txt && cat ./rel.txt'` | 打印 `hi`：相对路径不改写，按物理的当前目录（这里是 `$JOB_HOME`）解析 | `runtime/hue_init.c:253` | 真机 | 不能：缺真机和签名 |
| N-05 | 真机 | `hue-init /bin/sh -c 'cat /etc/hostname'` | 读到的是设备上的 `/etc/hostname`：白名单里的目录透传 | `runtime/hue_init.c:222–234` | 真机 | 不能：缺真机和签名 |
| N-06 | 真机；`$IMAGE/opt/from-image.txt` 存在 | `hue-init /bin/sh -c "cat $IMAGE/opt/from-image.txt"` | 读到镜像里的文件：`$IMAGE` 之下的路径不改写 | `runtime/hue_init.c:200–203` | 真机 | 不能：缺真机和签名 |

### 3.6 `getcwd` 的反向翻译

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| G-01 | 夹具；四个变量都设 | 以 `$JOB_HOME/proj`、`$JOB_HOME` 调用 `reverse_translate` | 都返回 1，输出依次是 `/root/proj`、`/root` | `runtime/hue_init.c:292–293` | 本机（夹具） | 能 |
| G-02 | 夹具；四个变量都设 | `$JOB_TMP/run1`、`$JOB_TMP` | 都返回 1，输出依次是 `/tmp/run1`、`/tmp` | `runtime/hue_init.c:295–296` | 本机（夹具） | 能 |
| G-03 | 夹具；四个变量都设 | `$IMAGE/storage/Users/currentUser/proj`、`$IMAGE/storage/Users/currentUser` | 都返回 1，输出依次是 `/proj`、空串 | `runtime/hue_init.c:298–302` | 本机（夹具） | 能 |
| G-04 | 夹具；四个变量都设 | `$IMAGE/usr/bin` | 返回 1，输出 `/usr/bin` | `runtime/hue_init.c:304–305` | 本机（夹具） | 能 |
| G-05 | 夹具；四个变量都设 | `$IMAGE` 本身 | 返回 1，输出空串：去掉 `$IMAGE` 之后什么也不剩（见 G-15） | `runtime/hue_init.c:304–305` | 本机（夹具） | 能 |
| G-06 | 夹具；四个变量都设 | `$JOB_HOME` 后面紧跟 `x`，再接 `/y`；`$IMAGE` 后面紧跟 `x`，再接 `/y` | 都返回 0，输出不变：反向翻译要求前缀后面是结尾或 `/` | `runtime/hue_init.c:292`、`304` | 本机（夹具） | 能 |
| G-07 | 夹具；四个变量都设 | `/other/path`、`/proc/self` | 都返回 0，输出不变 | `runtime/hue_init.c:307` | 本机（夹具） | 能 |
| G-08 | 夹具；四个变量都不设 | `/storage/Users/currentUser/proj`、`/storage/Users/currentUser` | 都返回 1，输出依次是 `/proj`、空串：没有镜像时，真实 HOME 之下的物理路径也被去掉前缀，而 `translate_path` 对它不改写（第 4 条），两边不互逆。是否缺陷由开发判断 | `runtime/hue_init.c:298–302`、`180–183` | 本机（夹具） | 能 |
| G-09 | 夹具；四个变量都设 | `$JOB_HOME/.hue-upper/usr/local/bin/x` | 返回 1，输出 `/root/.hue-upper/usr/local/bin/x` | `runtime/hue_init.c:292–293` | 本机（夹具） | 能 |
| G-10 | 夹具；四个变量都不设 | `/storage/Users/currentUser/usr/local/x` | 返回 1，输出 `/usr/local/x`（原因同 G-08） | `runtime/hue_init.c:298–302` | 本机（夹具） | 能 |
| G-11 | 真机 | `hue-init /bin/sh -c 'cd /root && /bin/pwd'` | 打印 `/root`：`chdir` 的路径改写成 `$JOB_HOME`，`getcwd` 返回时翻译回去 | `runtime/hue_init.c:359`、`372`、`457–458` | 真机 | 不能：缺真机和签名 |
| G-12 | 真机 | `hue-init /bin/sh -c 'cd /tmp && /bin/pwd'` | 打印 `/tmp` | 同上 | 真机 | 不能：缺真机和签名 |
| G-13 | 真机 | `hue-init /bin/sh -c 'cd /bin && /bin/pwd'` | 打印 `/bin` | 同上 | 真机 | 不能：缺真机和签名 |
| G-14 | 真机 | `hue-init /bin/sh -c 'cd /storage && /bin/pwd'` | 打印 `/storage`：不在任何前缀之下，保留物理路径 | `runtime/hue_init.c:307` | 真机 | 不能：缺真机和签名 |
| G-15 | 真机 | `hue-init /bin/sh -c 'cd / && /bin/pwd'` | 按代码推导，打印一个空行：`/` 翻译成 `$IMAGE/`，内核记下的当前目录是 `$IMAGE`，反向翻译去掉它之后是空串（G-05）。文档写的是「`/` 本身也翻译成 `$IMAGE`」（`docs/how-it-works.zh-CN.md:93`），没有提到这个结果；是否要改成输出 `/` 由开发判断 | `runtime/hue_init.c:237–239`、`304–305`、`348–350` | 真机 | 不能：缺真机和签名 |
| G-16 | 真机；辅助程序 | 辅助程序进入 `$JOB_HOME` 后，用长度为 1 的缓冲区调用 getcwd | 调用失败，`errno` 是 `ERANGE`，与没有 `hue-init` 时相同：系统调用的返回值不大于 0 时不处理 | `runtime/hue_init.c:343` | 真机 | 不能：缺辅助程序、真机和签名 |
| G-17 | 真机；辅助程序 | 辅助程序在 `$JOB_HOME/proj` 里发出原始的 getcwd 系统调用 | 系统调用的返回值是 11，即 `/root/proj` 的长度加 1 | `runtime/hue_init.c:347–350` | 真机 | 不能：缺辅助程序、真机和签名 |
| G-18 | 有 `hue-init` 的 aarch64 环境；`HUE_JOB_HOME` 是一个名字比 `/root` 短的真实目录（或 `HUE_JOB_TMP` 的名字比 `/tmp` 短）；辅助程序 | 辅助程序在这个目录里调用 getcwd，缓冲区的大小正好放得下物理路径 | 缓冲区里仍是物理路径，系统调用的返回值不变：新路径连结尾的空字符比返回的长度长时不写回。用默认值时（`/tmp/hue-job-home`、`/tmp/hue-job-tmp`）新路径总是比物理路径短或相等，这个分支走不到；PolarisTerm 传来的两个路径是任务目录之下的路径（`src/main/hue.ts:763–764`），长度没有逐一核对。名字比 `/root` 短的目录只能在文件系统的顶层；按镜像规范，`hue-init` 是不带特权的进程（`docs/image-spec.zh-CN.md:12`），在真机上能否建成这样的目录未核实 | `runtime/hue_init.c:348` | 装了交叉工具链之后的本机，或有 root 权限的 aarch64 环境 | 不能：缺工具链或环境；更实际的办法见第 5.1 节 |
| G-19 | 真机；镜像里有 `usr/local`，上层目录里没有 | `hue-init /bin/sh -c 'cd $HOME_REAL/usr/local && /bin/pwd'` | 按代码推导，打印 `/usr/local`，不是原来的路径：这个目录在物理上是 `$IMAGE/usr/local`，反向翻译按 `$IMAGE` 处理。是否缺陷由开发判断 | `runtime/hue_init.c:169–171`、`304–305` | 真机 | 不能：缺真机和签名 |
| G-20 | 真机；上层目录里也有 `usr/local` | 同 G-19 | 按代码推导，打印 `/root/.hue-upper/usr/local`（见 G-09） | `runtime/hue_init.c:170`、`292–293` | 真机 | 不能：缺真机和签名 |

### 3.7 哪些系统调用的哪个参数被改写

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| Y-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | 列出的是镜像 `bin/` 里的内容，不是设备系统的 | `runtime/hue_init.c:363`、`204–206` | 真机 | 不能：缺真机和签名 |
| Y-02 | 真机 | `hue-init /bin/sh -c 'ls'` | 按代码推导，shell 用 `newfstatat`、`faccessat`、`statx` 一类的调用在 `/bin`、`/usr/bin` 里找到镜像里的 `ls`，再用 `execve` 运行它 | `runtime/hue_init.c:364`、`370–373` | 真机 | 不能：缺真机和签名 |
| Y-03 | 真机；任务目录里有 `$JOB_TMP/a` | `hue-init /bin/sh -c 'mv /tmp/a /tmp/b'`，然后在设备上查看 `$JOB_TMP` 和物理的 `/tmp` | 按代码推导，`renameat` 只改写旧路径：旧路径是 `$JOB_TMP/a`，新路径仍是 `/tmp/b`。文件最后在哪里取决于设备上物理的 `/tmp` 能不能写，未核实。这与 `docs/how-it-works.zh-CN.md:53` 的说明一致 | `runtime/hue_init.c:369` | 真机 | 不能：缺真机和签名 |
| Y-04 | 真机 | `hue-init /bin/sh -c 'ln -s /bin/sh /tmp/link'` | 按代码推导，没有参数被改写：`symlinkat` 的第 2 个参数是目录描述符，读不出路径；链接本身的路径是第 3 个参数，不改写。链接建在物理的 `/tmp/link`，能否建成未核实（`docs/how-it-works.zh-CN.md:52`） | `runtime/hue_init.c:368`、`376`、`252` | 真机 | 不能：缺真机和签名 |
| Y-05 | 真机 | `rm /tmp/a`、`mkdir /tmp/d`、`rmdir /tmp/d`、`test -e /bin/sh`、`ls -l /bin/sh`，以及 `/bin/sh` 是符号链接时的 `readlink /bin/sh` | `unlinkat`、`mkdirat`、`faccessat`、`newfstatat`、`statx`、`readlinkat` 的路径都被改写，操作落在镜像或任务目录里 | `runtime/hue_init.c:365–373` | 真机 | 不能：缺真机和签名 |
| Y-06 | 真机；`/tmp/f` 存在 | `hue-init /bin/sh -c 'chmod 600 /tmp/f'` | 按代码推导，路径不改写：`fchmodat` 不在处理的系统调用表里，`chmod` 作用在物理的 `/tmp/f` 上。其他带路径而不在表里的系统调用（如 `utimensat`、`statfs`、`mknod`）同样不改写。镜像里的工具用到这些调用的地方有多少，未核实 | `runtime/hue_init.c:361–375` | 真机 | 不能：缺真机和签名 |
| Y-07 | 真机；镜像里有 `truncate` | `truncate -s 0 /tmp/f` | 路径不改写：`truncate`（45）的编号有定义，但没有对应的改写（`docs/how-it-works.zh-CN.md:60`） | `runtime/hue_init.c:87`、`374` | 真机 | 不能：缺真机和签名 |
| Y-08 | 真机；镜像里有 `opt/` | `hue-init /bin/sh -c 'cd /opt && ls'` | `chdir` 的路径改写成 `$IMAGE/opt`，列出的是镜像 `opt/` 的内容 | `runtime/hue_init.c:372`、`237–239` | 真机 | 不能：缺真机和签名 |

### 3.8 信号与停顿

处理的规则见 `docs/how-it-works.zh-CN.md:71–76` 的表，代码在 `runtime/hue_init.c:442–482`。

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| S-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | 系统调用停顿（`SIGTRAP` 加 `0x80`）只在进入时改写，返回时除 `getcwd` 外不做处理：Y-01 的结果成立，程序正常运行 | `runtime/hue_init.c:446–471` | 真机 | 不能：缺真机和签名 |
| S-02 | 真机 | 同上；shell 要先 `fork` 再 `execve` | 退出码 0，shell 没有因为 `SIGTRAP` 被终止：执行新程序、`fork`、`clone`、退出这些事件的停顿被丢弃，不转发 | `runtime/hue_init.c:472–476` | 真机 | 不能：缺真机和签名 |
| S-03 | 真机；辅助程序 | 辅助程序给自己发 `SIGTRAP`，然后打印一行并正常退出 | 按代码推导，打印那一行，退出码 0：断点陷阱同样被丢弃 | `runtime/hue_init.c:472–476` | 真机 | 不能：缺辅助程序、真机和签名 |
| S-04 | 真机 | `hue-init /bin/sh -c 'kill -STOP $$; echo after'` | 按代码推导，打印 `after`，退出码 0：`SIGSTOP` 被丢弃，程序不停下来。`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 相同。这意味着被跟踪的程序不能用这些信号停下来 | `runtime/hue_init.c:477–479` | 真机 | 不能：缺真机和签名 |
| S-05 | 真机 | `hue-init /bin/sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo done'` | 按代码推导，依次打印 `caught`、`done`：其他信号转发给被跟踪的程序 | `runtime/hue_init.c:480–482` | 真机 | 不能：缺真机和签名 |
| S-06 | 真机 | `hue-init /bin/sh -c 'sleep 60'` 运行时，从另一个终端向被跟踪的进程发 `SIGTERM` | `hue-init` 的退出码是 143 | `runtime/hue_init.c:435–436`、`480–482` | 真机 | 不能：缺真机和签名 |
| S-07 | 真机 | `hue-init /bin/sh -c 'kill -INT $$'` | 退出码 130，即 128 加 2 | 同上 | 真机 | 不能：缺真机和签名 |

### 3.9 子进程

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| C-01 | 真机 | `hue-init /bin/sh -c 'ls /bin'` | `ls` 是 `fork` 出来的子进程，它的路径调用同样被改写：Y-01 的结果成立 | `runtime/hue_init.c:415` | 真机 | 不能：缺真机和签名 |
| C-02 | 真机 | `hue-init /bin/sh -c 'sh -c "ls /bin"'` | 孙进程也被跟踪，结果同 Y-01 | `runtime/hue_init.c:415` | 真机 | 不能：缺真机和签名 |
| C-03 | 真机；辅助程序 | 辅助程序创建一个线程，在线程里对 `/bin/sh` 调用 `newfstatat` | 按代码推导，线程里的路径调用也被改写：`clone` 出来的进程自动被跟踪 | `runtime/hue_init.c:416` | 真机 | 不能：缺辅助程序、真机和签名 |
| C-04 | 真机 | `hue-init /bin/sh -c 'sleep 300 & exit 0'`，返回后用 `ps` 查看 | 退出码 0，立即返回；那个 `sleep` 进程已经不存在：`hue-init` 退出时被跟踪的进程被结束 | `runtime/hue_init.c:418`、`430–431` | 真机 | 不能：缺真机和签名 |
| C-05 | 真机 | `hue-init /bin/sh -c 'sleep 5 & wait'` | 大约 5 秒后退出，退出码 0：其他被跟踪的进程退出时 `hue-init` 继续循环，直到最初那个子进程退出 | `runtime/hue_init.c:430–433` | 真机 | 不能：缺真机和签名 |
| C-06 | 真机；辅助程序同时产生 65 个以上的进程，每个都调用 getcwd | 运行后逐个查看结果 | 未核实。按代码推导，记录 getcwd 缓冲区的表最多 64 项（`HUE_MAX_PIDS`），第 65 个进程的 getcwd 不做反向翻译，得到物理路径 | `runtime/hue_init.c:274`、`324–329` | 真机 | 不能：缺辅助程序、真机和签名 |
| C-07 | 真机；辅助程序用 `vfork` 或 `posix_spawn` 产生子进程 | 子进程对 `/bin/sh` 调用 `newfstatat` | 未核实：跟踪选项里没有 `PTRACE_O_TRACEVFORK`，这样的子进程是否被自动跟踪取决于内核 | `runtime/hue_init.c:412–418` | 真机 | 不能：缺辅助程序、真机和签名 |

### 3.10 暂存区

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| W-01 | 真机；辅助程序在一个线程里发出系统调用，这个线程的栈指针之下已映射的内存不足 64 KiB | 线程里用绝对路径 `/bin/sh` 调用 `newfstatat` | 按代码推导，系统调用带着原来的路径 `/bin/sh` 执行：暂存区（栈指针减 64 KiB）写不进去时保留原路径 | `runtime/hue_init.c:133–152`、`258–259` | 真机 | 不能：缺辅助程序、真机和签名 |
| W-02 | 同 W-01，并设置 `HUE_TRACE_DEBUG` | 同 W-01 | 标准错误有一行以 `[hue] scratch poke failed` 开头的日志 | `runtime/hue_init.c:144–147` | 真机 | 不能：缺辅助程序、真机和签名 |
| W-03 | 真机；辅助程序 | 辅助程序在主线程里用 `/bin/sh` 调用 `newfstatat` | 系统调用看到的是 `$IMAGE/bin/sh`：参数寄存器指向暂存区里的新路径，原来的字符串没有被覆盖 | `runtime/hue_init.c:258–269` | 真机 | 不能：缺辅助程序、真机和签名 |

### 3.11 `HUE_TRACE_DEBUG` 的日志

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| D-01 | 真机 | 不设 `HUE_TRACE_DEBUG`，运行 `hue-init /bin/sh -c 'ls /bin'` | 标准错误里没有以 `[hue]` 开头的行 | `runtime/hue_init.c:113` | 真机 | 不能：缺真机和签名 |
| D-02 | 真机 | `HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'ls /bin'` | 按代码推导，标准错误依次有 `[hue] TRACEME ok`、`[hue] child <进程号> initial stop sig=19`（19 是 `SIGSTOP` 的编号）、若干行 `[hue] pid=<进程号> sc-path <原路径> → <新路径>`（如 `/bin/ls` 到 `$IMAGE/bin/ls`），最后一行 `[hue] done, exit=0` | `runtime/hue_init.c:401`、`410`、`261`、`487` | 真机 | 不能：缺真机和签名 |
| D-03 | 夹具 | `HUE_TRACE_DEBUG` 设成空串；另一次设成 `0` | 两种情况日志开关都是打开的：只看这个变量有没有设置 | `runtime/hue_init.c:113` | 本机（夹具） | 能 |
| D-04 | 真机 | `HUE_TRACE_DEBUG=1`，运行 `hue-init /bin/sh -c 'cd /root && /bin/pwd'` | 标准错误有一行 `[hue] pid=<进程号> getcwd rev /root` | `runtime/hue_init.c:353` | 真机 | 不能：缺真机和签名 |
| D-05 | 真机 | `HUE_TRACE_DEBUG=1`，把标准输出和标准错误分别重定向到两个文件 | 日志只出现在标准错误的文件里 | `runtime/hue_init.c:145`、`261`、`268`、`353`、`401`、`410`、`487` | 真机 | 不能：缺真机和签名 |

### 3.12 构建脚本

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| B-01 | 本机 | `bash -n scripts/build.sh` | 退出码 0，没有输出 | `scripts/build.sh:1`；`.github/workflows/ci.yml:20` | 本机 | 能 |
| B-02 | 本机 | `bash scripts/build.sh --help`、`bash scripts/build.sh -h` | 退出码 0，标准输出是三行用法 | `scripts/build.sh:60` | 本机 | 能 |
| B-03 | 本机 | `bash scripts/build.sh --no-such-option` | 用法打到标准错误，最后一行 `错误：未知参数：--no-such-option`，退出码 2 | `scripts/build.sh:61` | 本机 | 能 |
| B-04 | 本机 | `bash scripts/build.sh --check --sign` | 用法和 `错误：只接受一个参数`，退出码 2；没有去找 DevEco Studio，也没有签名 | `scripts/build.sh:54` | 本机 | 能 |
| B-05 | 本机，没有 DevEco Studio | `bash scripts/build.sh`、`bash scripts/build.sh --check` | 标准错误是 `错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录`，退出码 4；没有生成 `dist/` | `scripts/build.sh:76` | 本机 | 能 |
| B-06 | 本机，没有 DevEco Studio | `bash scripts/build.sh --sign` | 按代码推导，与 B-05 相同，退出码 4：脚本先找 DevEco Studio，之后才检查签名的环境变量，所以不编译、不签名。本文没有运行这条命令 | `scripts/build.sh:76`、`265` | 本机 | 能，没有运行 |
| B-07 | 构建机 | `scripts/build.sh` | 退出码 0；生成 `dist/hue-init`、`dist/libhueshim.so`、`dist/SHA256SUMS`；输出里有 `核对通过` 和 `产物在 dist/` | `scripts/build.sh:270–293` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-08 | 构建机；已有产物 | `scripts/build.sh --check` | 退出码 0；两个产物各有若干行 `ok`（架构、类型、依赖的共享库、导出的动态符号，`hue-init` 另有符号表一项），最后是 `核对通过` | `scripts/build.sh:125–188` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-09 | 构建机；没有 `dist/` 目录 | `scripts/build.sh --check` | `不符合 hue-init 不存在`、`不符合 libhueshim.so 不存在`，最后一行 `核对不通过`，退出码 1 | `scripts/build.sh:128`、`186`、`259` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-10 | 构建机；把一个 x86-64 的 ELF 文件复制成 `dist/hue-init` | `scripts/build.sh --check` | 一行 `不符合 hue-init 的架构：预期 … 实际 …`，退出码 1 | `scripts/build.sh:131–135` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-11 | 构建机；已有产物 | 在 `dist/` 里运行 `sha256sum -c SHA256SUMS` | 每个文件都是 `OK`，退出码 0 | `docs/build.zh-CN.md:32` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-12 | 构建机 | 连续运行两次 `scripts/build.sh`，比较两次的 `dist/SHA256SUMS` | 未核实。文档只说明 SHA-256 与所用的 DevEco Studio 有关（`docs/build.zh-CN.md:114`），同一台电脑上两次编译的结果是否相同没有说明 | `docs/build.zh-CN.md:114` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-13 | 构建机 | `scripts/build.sh --sign`，不给出证书的环境变量 | 退出码 0；生成 `dist/hue-init.signed`；输出里有 `签名已核对：self-sign`；`dist/SHA256SUMS` 有三行 | `scripts/build.sh:238–252`；`docs/build.zh-CN.md:62`、`72` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-14 | 构建机 | 只设置三个证书环境变量中的一个（值随便填，不指向真实的文件），运行 `--sign` | `证书签名要同时给出 …；不退回自签`，退出码 5；在编译之前停止，`dist/` 不变 | `scripts/build.sh:218–221`；`docs/build.zh-CN.md:94` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-15 | 构建机 | 三个证书环境变量都设置，前两个指向的文件不存在 | 退出码 5 | `scripts/build.sh:222–223` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-16 | 构建机；有证书链文件、密钥库文件和密钥别名 | `scripts/build.sh --sign` | 退出码 0；输出里有 `签名已核对：certificate` | `scripts/build.sh:231–252`；`docs/build.zh-CN.md:73`、`96` | 构建机 | 不能：缺签名材料（第 7.3 节） |
| B-17 | 构建机；运行过 `--sign` | 再运行不带参数的 `scripts/build.sh` | 输出里有以 `注意：dist/hue-init.signed 是以前运行 --sign 留下的` 开头的一行；`dist/SHA256SUMS` 只有两行 | `scripts/build.sh:294–301` | 构建机 | 不能：缺带 DevEco Studio 的电脑 |
| B-18 | 构建机；证书和密钥库设有口令 | 运行 `--sign`，查看输出 | 签名工具输出的最后三行里，口令被换成 `***` | `scripts/build.sh:243–246`；`docs/build.zh-CN.md:97` | 构建机 | 不能：缺签名材料（第 7.3 节） |

### 3.13 提交前扫描脚本

| 编号 | 前置条件 | 步骤 | 预期结果 | 依据 | 运行位置 | 现在能不能跑 |
|---|---|---|---|---|---|---|
| P-01 | 本机 | `python3 scripts/scan_before_commit.py --all` | `命中 0 处`，退出码 0 | `scripts/scan_before_commit.py:385–386` | 本机 | 能 |
| P-02 | 本机 | `python3 scripts/scan_before_commit_test.py` | `Ran 13 tests`、`OK`，退出码 0 | `scripts/scan_before_commit_test.py`（13 个 `test_` 方法） | 本机 | 能 |
| P-03 | 本机；暂存区里只有本文的两份文档 | `python3 scripts/scan_before_commit.py` | `扫描范围：暂存区里的 2 个文件`，`命中 0 处`，退出码 0 | `scripts/scan_before_commit.py:367–373`、`385–386` | 本机 | 能 |
| P-04 | 本机；暂存区里没有文件 | `python3 scripts/scan_before_commit.py` | `暂存区里没有要提交的文件`，退出码 0 | `scripts/scan_before_commit.py:368–371` | 本机 | 能 |
| P-05 | 本机；暂存区里放着一个含内部地址写法的文件（用测试文件里的示例写法） | `python3 scripts/scan_before_commit.py` | 输出 `命中` 的处数，退出码 1 | `scripts/scan_before_commit.py:13`、`386`；`scripts/scan_before_commit_test.py:188–197` | 本机 | 能 |
| P-06 | 本机；工作区里有未入库、没有被忽略的文件 | `python3 scripts/scan_before_commit.py --worktree` | 这些文件也被扫描；加 `--all` 时它们不在扫描范围里 | `scripts/scan_before_commit.py:8–9`、`247–252`；`scripts/scan_before_commit_test.py:234–249` | 本机 | 能 |

## 4. 垫片 `libhueshim.so` 的宿主侧检查

### 4.1 命令与结果

在本机（第 1.3 节）运行，2026-12-29：

| 命令 | 退出码 | 结果 |
|---|---|---|
| `gcc -fsyntax-only runtime/hue_shim.c` | 0 | 一条警告：`runtime/hue_shim.c:325` 把空指针传给声明为不允许为空的参数（`stat` 的第 2 个参数，`-Wnonnull`） |
| `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c` | 0 | 两条警告：`runtime/hue_shim.c:323` 参数 `mode` 没有用到（`-Wunused-parameter`）；`runtime/hue_shim.c:325` 同上 |
| `gcc -fsyntax-only -D__MUSL__ runtime/hue_shim.c` | 0 | 与第一条相同：源文件里没有用到 `__MUSL__`，只有 `scripts/build.sh:271` 传了这个定义 |
| `gcc -O2 -fPIC -shared -o libhueshim.so runtime/hue_shim.c -ldl`（输出放在仓库之外，核对后删除） | 0 | 能链接成 x86-64 的共享库。`nm -D --defined-only` 列出的已定义符号正好是 26 个垫片函数名，与 `scripts/build.sh:110–111` 的清单相同；依赖的共享库是 `libc.so.6`。它不满足 `scripts/build.sh --check` 的预期（有 `_init`、`_fini`，依赖 `libc.so`；`scripts/build.sh:152`、`171–177`），所以 `--check` 的核对不能原样用在宿主的 gcc 产物上 |
| `gcc -fsyntax-only runtime/hue_init.c` | 1 | 不通过：第 250 行先有一条警告，从第 265 行起有 5 条错误，原因都是 x86_64 的头文件里没有 `struct user_pt_regs`。这是体系结构不同造成的，不是代码的错误；用 aarch64 的编译器能否通过，本文没有核对 |

### 4.2 两条警告说明什么

- 第 323 行：`access` 没有用到参数 `mode`。这是文档写明的行为：`access` 只判断路径是否存在，不看 `mode`（`docs/how-it-works.zh-CN.md:184`）。这条警告不影响行为。
- 第 325 行：`faccessat` 收到绝对路径时执行的是 `stat(p, 0)`，把空指针当作 `stat` 的缓冲区。按代码推导，这一处调用不会成功，无论路径是否存在 `faccessat` 都返回 -1；这与 `docs/how-it-works.zh-CN.md:185` 的说明（交给 `stat` 判断路径是否存在）不一致。在目标平台上的实际结果未核实。是否缺陷由开发判断。

### 4.3 这种检查的局限

- 宿主的头文件是 glibc 的，目标是 musl。语法检查只能说明源文件能通过 glibc 头文件的检查，不能说明它能通过 musl 头文件的检查，更不能说明链接之后的行为相同。
- 本文看到的具体差异：第 325 行的警告来自 glibc 头文件里 `stat` 的属性声明；musl 的头文件里有没有同样的声明，本文没有核对，所以这条警告在目标工具链上会不会出现也未核实；宿主产物依赖 `libc.so.6`，目标产物依赖 `libc.so`；宿主 gcc 产物的已定义动态符号里没有 `_init`、`_fini`；`scripts/build.sh` 用的是 clang，参数是 `--target=aarch64-linux-ohos` 和 `-D__MUSL__ -O2 -fPIC -shared -ldl`（`scripts/build.sh:195`、`271`），与 gcc 不同。
- 本文没有核对、只有用 SDK 编译并在真机上运行才能核对的：musl 头文件下 `struct dirent` 的大小和字段（垫片在 `readdir` 里自己填写这个结构，`runtime/hue_shim.c:383–392`）；`dlsym(RTLD_NEXT, …)` 在目标动态链接器上的行为；glibc 内部不经过垫片的调用（例如 `fopen` 在内部打开文件时不一定经过垫片接管的 `open`）。
- 在 `-O2` 下链接时多出一条警告：`runtime/hue_shim.c:99` 的 `snprintf` 可能截断输出（`-Wformat-truncation`）；再加 `-Wall -Wextra` 时警告共有 24 条，本文没有逐条查看。
- `runtime/hue_init.c` 第 94–114 行和第 290–308 行在夹具里用 `-Wall` 编译时，第 112 行和第 299 行的 `snprintf` 各有一条同类警告。`scripts/build.sh` 编译时没有打开 `-Wall`（`scripts/build.sh:270`），正式构建不会报告它们。
- `-fsyntax-only` 不产生任何文件。
- PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`），所以垫片的检查优先级低于 `hue-init`。要不要给垫片做功能测试，见第 7.4 节。

## 5. 测试工具的建议

### 5.1 要先改程序才能做的

由项目经理和开发决定。

1. 把 `translate_path`、`reverse_translate` 和读配置的代码（`runtime/hue_init.c:94–114`、`155–245`、`290–308`）拆到单独的编译单元和一个头文件里，`runtime/hue_init.c` 只保留 ptrace 的部分。这样本机就能用 gcc 做单元测试，第 3.3–3.6 节里写「本机（夹具）」的用例可以原样变成自动运行的测试；`scripts/build.sh:270` 的编译命令要加上新的源文件。第 3.1 节的夹具说明这条路可行：取出来的三段不依赖 ptrace 和体系结构专有的头文件，在 gcc 下直接编译通过。
2. 给「新路径放不进缓冲区」（`runtime/hue_init.c:348`）和「暂存区写不进去」（`runtime/hue_init.c:258–259`）这两个分支各拆出一个可以单独调用的小函数，或者加一个只用于测试的开关。现在这两个分支在真机上很难走到（G-18、W-01）。
3. 编写一个测试用的辅助程序，随镜像一起用 SDK 编译并签名。它要能发出指定的系统调用、在栈很小的线程里运行、创建线程和大量子进程、用 `vfork` 产生子进程。S-03、C-03、C-06、C-07、G-16、G-17、W-01 到 W-03 都要用它。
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

### 6.1 现在就能加进 `ci.yml` 的检查

都不需要 OpenHarmony SDK，用的是 `ubuntu-latest` 自带的工具或 `ci.yml` 已经装好的 Python。

1. `python scripts/scan_before_commit_test.py`：仓库里仅有的测试，现在 `ci.yml` 没有运行它（`.github/workflows/ci.yml:20–22`）。
2. `gcc -fsyntax-only runtime/hue_shim.c`：垫片的语法检查。可以加 `-Wall -Wextra`，先只报告、不让它使检查失败；等第 4.2 节的两条警告处理之后再决定是否拦截。
3. `scripts/build.sh` 退出码的检查：`bash scripts/build.sh -h` 应以 0 结束；`bash scripts/build.sh --no-such-option` 应以 2 结束；`bash scripts/build.sh --check` 在托管运行机上应以 4 结束（那里没有 DevEco Studio，`scripts/build.sh:76`）。现在 `ci.yml` 只运行了 `--help`。
4. 文档配对的检查：`docs/` 下每个 `.zh-CN.md` 文件都有同名的不带后缀的文件，两份的小节标题数量相同。这需要加一个几行的脚本，属于改程序，由维护者决定。
5. `git diff --check`：检查空白符。可选。

### 6.2 要等决定之后才能加的检查

1. 用 DevEco Studio 的 SDK 编译并运行 `scripts/build.sh --check`：要么在托管运行机上下载 SDK（许可证、体积和下载地址是否稳定，未核实），要么用一台带 SDK 的自托管运行机。等第 7.1 节、第 7.2 节的决定。
2. 用 aarch64 交叉工具链做 `runtime/hue_init.c` 的编译检查：等是否允许下载工具链的决定（第 7.2 节）。
3. 第 5.1 节第 1 项的单元测试：等拆分编译单元的改动。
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

- 背景：本机只有 gcc。装上 aarch64 交叉工具链之后，可以在本机检查 `runtime/hue_init.c` 能否为 aarch64 编译，也可以试着在 qemu-user 里运行 `hue-init`。现在 `runtime/hue_init.c` 在本机连语法检查都做不了（第 4.1 节），持续集成也不编译。
- 选项：
  - A. 不下载。`runtime/hue_init.c` 的编译问题只能等到有 DevEco Studio 的电脑上才会发现。
  - B. 允许在持续集成或本机安装发行版自带的 aarch64 工具链和 qemu-user。它们面向 glibc，不是目标平台，只用来发现编译错误和做粗略的运行试验。
  - C. 另外找面向 musl 的 aarch64 工具链。它更接近目标，但来源需要另行审查。
- 建议：B，作为成本低的冒烟检查，并在结果里注明它不是正式的构建。
- 拖着不决定的影响：只在 aarch64 或 musl 的头文件下才会出现的编译错误，现在没有任何一道检查能发现；持续集成对 `runtime/hue_init.c` 完全没有覆盖。

### 7.3 真机和签名材料怎么安排

由老板决定。

- 背景：真机上的测试需要签名后的 `hue-init`（`docs/build.zh-CN.md:62–66`）、按镜像规范布置的镜像，以及为测试另外编写的辅助程序；镜像里的每个可执行文件都要用用户证书签名（`docs/image-spec.zh-CN.md:105–113`）。自签的 `hue-init` 能不能在设备上运行，文档没有说明（`docs/build.zh-CN.md:98`：脚本不检查这一点），未核实。
- 选项：
  - A. 指定一台测试设备和一个保管签名材料的人，由他在构建机上给测试用的程序签名。
  - B. 只用自签的 `hue-init`，先弄清它能不能在设备上运行。辅助程序不签名就不能用，S-03、C-03、C-06、C-07、G-16、G-17、W-01 到 W-03 这些用例做不了。
  - C. 把真机上的测试整体放到 PolarisTerm 联调的阶段，由负责 PolarisTerm 的人兼做。
- 建议：先做 B 里的第一步，弄清自签的 `hue-init` 能不能在设备上运行；然后按 A 进行。
- 拖着不决定的影响：`hue-init` 的路径翻译、退出码、信号和子进程这些核心行为，现在只有文档和代码推导，没有任何运行过的记录；第 3 节里写「缺真机和签名」的用例都不能开始。

### 7.4 要不要给垫片做功能测试

由项目经理决定。

- 背景：PolarisTerm 运行任务时不加载垫片（`src/main/hue.ts:756–761`、`docs/known-limitations.zh-CN.md:54`）。垫片现在只有本文第 4 节的宿主侧语法检查。
- 选项：
  - A. 不做功能测试，只保留语法检查，在文档里说明垫片没有经过运行验证。
  - B. 在本机用 gcc 编译垫片，在 glibc 上用 `LD_PRELOAD` 做功能测试。不需要下载；但结果不能代表 musl，要另写说明。
  - C. 等有了真机和签名材料，在真机上做。
- 建议：A，等 PolarisTerm 重新用到垫片时再按 B 或 C 安排；第 4.2 节第 325 行的问题交给开发处理。
- 拖着不决定的影响：不影响 `hue-init` 的测试；测试的人力会不确定要不要投到垫片上。

### 7.5 是否同意拆分纯函数以便做单元测试

由项目经理和开发决定。

- 背景：第 5.1 节第 1 项。拆分之后，运行位置写「本机（夹具）」的 58 个用例可以在本机和持续集成里自动运行；现在它们只能靠不在仓库里的夹具核对。
- 选项：
  - A. 安排一次只做拆分、不改行为的改动，同时加上单元测试。
  - B. 不拆分，继续靠文档和人工核对。
- 建议：A。拆分的改动不改变行为，可以用现有的文档逐条对照。
- 拖着不决定的影响：路径翻译规则以后每次改动都没有自动检查，只能靠人工重做这 58 个用例的核对。

## 8. 没有核实的事项

- `hue-init` 在 HarmonyOS 上的全部行为：应用进程里 `PTRACE_TRACEME` 能否成功，设备内核是否支持 `PTRACE_GET_SYSCALL_INFO`，自动跟踪的子进程是否继承 `PTRACE_O_EXITKILL`，`vfork` 出来的子进程是否被自动跟踪。第 3 节里运行位置是真机的用例，预期结果都是按代码和文档推导的。
- 自签的 `hue-init` 能否在设备上运行（`docs/build.zh-CN.md:98`）。
- 设备上有没有物理的 `/bin/sh`、`/usr/bin`；`hue-init` 运行命令时 `execvp` 在设备上实际找到的是什么。
- 设备上物理的 `/tmp` 能否写入（影响 Y-03、Y-04 的结果）。
- qemu-user 能否运行 `hue-init` 所依赖的 ptrace 功能。
- aarch64 交叉工具链（面向 glibc 或 musl）能否编译 `runtime/hue_init.c`；DevEco Studio 有没有 Linux 版本。
- `scripts/build.sh` 在构建机上的全部结果：成功时的输出、`--check` 的逐项结果、`--sign` 的自签和证书签名、同一台电脑上两次编译的 SHA-256 是否相同。
- 第 4.2 节第 325 行的问题在目标平台上的实际结果；垫片在 musl 上的行为。
- 镜像里的工具实际发出哪些系统调用（影响 Y-02、Y-06 的判断）。
- 扫描脚本在持续集成使用的 Python 3.12 上的结果（本机是 3.14.4）。
- `docs/image-spec.zh-CN.md` 第 4 节的路径翻译表与 `runtime/hue_init.c` 的规则并不完全相同（例如 `/etc`：规范写的是透传或镜像，代码是透传；其余路径：规范写的是透传，代码是翻译到镜像根目录）。以代码为准的测试用例见第 3.3 节；两份文档要不要统一，由维护者判断。

## 9. 核对时看到的现行行为

下面这些是核对用例时看到的、与文档不完全一致或出乎意料的现行行为。它们不一定是缺陷；是否修改由开发和项目经理判断。测试方案按现行代码写预期结果，并在这里逐条列出，修改之后对应的用例要跟着改。

| 编号 | 现象 | 依据 | 相关用例 |
|---|---|---|---|
| F-01 | `cd /` 之后调用 getcwd 得到空字符串 | `runtime/hue_init.c:237–239`、`304–305` | G-05、G-15 |
| F-02 | 没有设置 `HUE_IMAGE_ROOT` 时，`getcwd` 的反向翻译把真实 HOME 之下的物理路径去掉前缀，而正向翻译不改写它，两边不互逆 | `runtime/hue_init.c:298–302`、`180–183` | G-08、G-10 |
| F-03 | 第 2、3、7 条规则只比较前缀，不看前缀后面是什么字符 | `runtime/hue_init.c:164`、`175`、`200` | E-19、E-21 |
| F-04 | 路径里的 `.` 和 `..` 不做规范化；`/root/../…` 这样的输入翻译之后仍然带着 `..` | `runtime/hue_init.c:187–189` | E-15、E-16 |
| F-05 | 没有设置 `HUE_IMAGE_ROOT` 时，`$HOME_REAL/.hue/…` 被翻译到文件系统顶层的物理路径 | `runtime/hue_init.c:175–178` | E-12 |
| F-06 | 路径加上前缀之后超过 `PATH_MAX` 时，输出被截断，没有报告 | `runtime/hue_init.c:238` | E-18 |
| F-07 | `renameat` 只改写旧路径，`symlinkat` 不改写任何参数 | `runtime/hue_init.c:368–369` | Y-03、Y-04 |
| F-08 | 不在处理表里的带路径的系统调用（如 `fchmodat`、`utimensat`）不改写 | `runtime/hue_init.c:361–375` | Y-06 |
| F-09 | `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 被丢弃，被跟踪的程序不能用这些信号停下来 | `runtime/hue_init.c:477–479` | S-04 |
| F-10 | `HUE_TRACE_DEBUG` 设成空串或 `0` 也会打开日志 | `runtime/hue_init.c:113` | D-03 |
| F-11 | 「新路径放不进缓冲区」的分支，用默认值时走不到 | `runtime/hue_init.c:348` | G-18 |
| F-12 | 垫片的 `faccessat` 把空指针传给 `stat` | `runtime/hue_shim.c:325` | 第 4.2 节 |
