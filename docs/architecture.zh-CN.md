# HUE 运行时的现状架构

[English](architecture.md) | [简体中文](architecture.zh-CN.md)

本文说明 ohpcd-hue 现在是什么：它由哪些部分组成、怎样运行、与北辰终端 PolarisTerm 之间有哪些约定、文档与代码在哪些地方不一致、已知的限制，以及可以怎样演进。内容来自只读评审：没有构建，也没有在设备上运行。依据的版本：本仓库提交 `8ee8462`（版本 0.1.0；初版评审依据 `5b07126`，之后路径转换部分拆到了 `runtime/hue_path.c`，修复方案批次 1 的七项修复合入，本文的行号和第 3 节的真值表已按 `8ee8462` 更新；修复方案 3.15（PB-24）实施之后，`runtime/hue_path.c` 的行号已按提交 `d5b05ed` 重新对照，第 2.1、2.4、2.6 节和第 7.2 节第 14 条写明了它带来的行为）；`.github/workflows/ci.yml` 在那之后改过，它的行号按 `3bc8be7`（第五波合并之后）；PolarisTerm 本机副本提交 `7559a50`（下文写作 `polaristerm/…`）；公司总体架构仓库的决定记录（下文提到时写作「公司总体架构仓库的决定记录」）。评审日期 2026-12-29。文中「行号」都指这些提交里的行号；第 8.1 到 8.9 节写于 2026-12-30，它们的行号另按 PolarisTerm 提交 `ca81710` 和 ohpcd-runner 提交 `e08e537`。没有核实的事项集中列在第 10 节。

## 1. 定位与边界

**现在是什么。** ohpcd-hue 是 HUE（Harmony Usermode Engine）的运行时仓库，包含两样东西（`README.zh-CN.md:5-12`）：

| 部分 | 产物 | 做什么 | 依据 |
|---|---|---|---|
| 路径转换跟踪器 | `hue-init`，可执行文件 | 以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用进入时改写路径参数 | `runtime/hue_init.c:1-13` |
| 垫片 | `libhueshim.so`，共享库 | 按 `LD_PRELOAD` 的方式接管 26 个 C 库函数 | `runtime/hue_shim.c:1-4`、`docs/how-it-works.zh-CN.md:175-185` |

`runtime/` 下是三个 C 源文件和一个头文件：`hue_init.c` 是 ptrace 跟踪部分；`hue_path.c` 和 `hue_path.h` 是路径转换部分（读配置、`translate_path`、`reverse_translate`），它和 `hue_init.c` 一起链接进 `hue-init`；`hue_shim.c` 是垫片。

除此之外，仓库里有构建、核对和签名脚本 `scripts/build.sh`，提交前扫描脚本 `scripts/scan_before_commit.py`，宿主侧的测试入口 `scripts/test_host.sh` 和它的用例 `tests/test_hue_path.c`（第 7.2 节第 13 条），以及构建、工作原理、镜像规范三份文档（`README.zh-CN.md:30-45`）。

**在 PolarisTerm 里的位置。** 镜像的拉取、导入、构建、任务管理和界面都在 PolarisTerm 主进程的 `polaristerm/src/main/hue.ts`（1,578 行）里。本仓库只提供运行时的两个文件，PolarisTerm 按「版本 + SHA-256」取用它们（`polaristerm/deps/hue.json:1-27`；公司总体架构仓库的决定记录）。

**不是什么。**

- 不是容器引擎的管理部分：镜像仓库、构建、任务列表、资源监控都不在本仓库（`polaristerm/src/main/hue.ts:1-12`、`polaristerm/src/preload/index.ts:128-147`）。
- 不是命令行工具：`hue-init` 只有运行一个程序这一种用法，没有子命令；`--version` 只打印版本（第 5.5 节；`runtime/hue_init.c:13`、`264-267`）。
- 不是安全边界：它不改变进程的身份和权限，没有命名空间、挂载点或 chroot；若干系统目录和真实主目录按原路径交给内核（第 7.3 节）。PolarisTerm 的文档也写明「HUE 环境以应用自己的权限运行」（`polaristerm/docs/security.zh-CN.md:108`）。
- 只支持 AArch64：代码使用 `struct user_pt_regs` 和 `asm/ptrace.h`（`runtime/hue_init.c:45`、`55`、`216`、`255`），系统调用编号也按 AArch64 写（`runtime/hue_init.c:80-93`）。
- 持续集成不编译：`.github/workflows/ci.yml:20-32` 运行十条命令，检查构建脚本的语法、用法输出和退出码，扫描入库的文件，运行扫描脚本的测试和宿主侧的单元测试，对 `runtime/hue_init.c` 和垫片做语法检查，检查中英文文档配对（第 7.2 节第 13 条）。

**与其他 ohpcd 仓库的关系。** 与 ohpcd-runner 没有代码往来：它的被跟踪文件里没有出现 HUE。ohpcd-artifacts 和 ohpcd-platform 对 HUE 有引用，引用的是制品清单里的 `image` 类别（说明是「HUE 镜像」）和版本条目里的 `hue_meta` 字段；PolarisTerm 的引擎从制品仓拉取镜像时读取 `hue_meta` 里的 shell 和环境变量（`polaristerm/src/main/hue.ts:390`、`432-438`）。这两处是制品清单上的约定，不是对本仓库代码的调用（检索方法见第 10 节第 12 条）。

## 2. 组成与运行方式

### 2.1 hue-init 的启动流程

<!-- 启动流程与跟踪选项：runtime/hue_init.c（main，第 263–297 行）。 -->
1. 没有给出命令时打印用法，退出码 1（`runtime/hue_init.c:264-267`）。第一个参数是 `--version` 时，向标准输出打印一行运行时的版本和接口的版本，以退出码 0 结束，不读环境变量，也不启动被跟踪的程序（第 5.5 节）。
2. 读环境变量，每个变量只读一次；有一个值放不下时，向标准错误打印一行写明变量名，以退出码 1 结束，不启动被跟踪的程序（第 2.4、2.6 节；`runtime/hue_path.c:25-61`、`runtime/hue_init.c:268`）。
3. `fork`。失败时退出码 1（`runtime/hue_init.c:270-271`）。
4. 子进程调用 `PTRACE_TRACEME`，失败时退出码 126；给自己发 `SIGSTOP`；用 `execvp` 运行命令，失败时退出码 127（`runtime/hue_init.c:273-283`）。子进程继承父进程的环境变量。
5. 父进程等到子进程的第一次停顿，设置跟踪选项，再用 `PTRACE_SYSCALL` 让子进程继续（`runtime/hue_init.c:285-297`）。

| 选项 | 作用 |
|---|---|
| `PTRACE_O_TRACESYSGOOD` | 系统调用停顿的信号编号是 `SIGTRAP` 加 `0x80` |
| `PTRACE_O_TRACEEXEC`、`PTRACE_O_TRACEEXIT` | 执行新程序之前、进程退出之前各停顿一次 |
| `PTRACE_O_TRACEFORK`、`PTRACE_O_TRACECLONE` | `fork`、`clone` 出来的子进程自动被跟踪 |
| `PTRACE_O_EXITKILL` | `hue-init` 退出时，被跟踪的进程也被结束 |

没有设置 `PTRACE_O_TRACEVFORK`（第 7.2 节第 6 条）。

### 2.2 跟踪循环与信号处理

父进程循环调用 `waitpid(-1, …, __WALL)`，每处理一次停顿就用 `PTRACE_SYSCALL` 让被跟踪的进程继续；没有被跟踪的进程时循环结束（`runtime/hue_init.c:300-305`、`361`）。最初那个子进程退出或被信号终止时，循环结束，其他被跟踪的进程不再等待（`runtime/hue_init.c:307-316`）。

<!-- 信号处理：runtime/hue_init.c 第 319–361 行。 -->
| 停顿时的信号 | 处理 | 依据 |
|---|---|---|
| `SIGTRAP` 加 `0x80`（系统调用停顿） | 按 2.3 节处理 | `runtime/hue_init.c:323-348` |
| `SIGTRAP`（执行新程序、退出、`fork`、`clone` 等事件，以及断点） | 丢弃，不转发 | `runtime/hue_init.c:349-353` |
| `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` | 丢弃，不转发 | `runtime/hue_init.c:354-356` |
| 其他信号 | 转发给被跟踪的进程 | `runtime/hue_init.c:357-361` |

`hue-init` 自己不处理信号：收到终止信号时按系统的默认方式退出，此时 `PTRACE_O_EXITKILL` 让被跟踪的进程一起结束（`runtime/hue_init.c:289-295`）。PolarisTerm 超时结束任务时向进程组发送 `SIGKILL`，`hue-init` 是这个进程组的组长（`polaristerm/src/main/hue.ts:787`、`823-826`）。

### 2.3 进入与返回的判断

每次系统调用停顿，代码先用 `PTRACE_GET_SYSCALL_INFO` 取系统调用信息：报告「进入」时处理路径参数；否则处理 `getcwd` 的返回，并按一张翻转表判断是否按进入处理（`runtime/hue_init.c:323-347`、`docs/how-it-works.zh-CN.md:64`）。

按代码阅读，这一调用有两处与手册不符。依据是评审机器上 `ptrace(2)` 手册对 `PTRACE_GET_SYSCALL_INFO` 的说明：结果写进 `data` 参数指向的结构体，`addr` 是它的大小，返回值是内核可写入的字节数。

- 传给 `data` 的是 `iov` 的地址，而不是 `info` 的地址；`iov` 是 16 字节，内核一次写入的字节数多于 16（`runtime/hue_init.c:327-328`）。
- 用返回值等于 0 判断成功，而手册说明成功时返回可写入的字节数（`runtime/hue_init.c:328`）。

由此推断，实际起作用的是翻转表：每个进程号第一次停顿按进入处理，之后进入、返回交替（`runtime/hue_init.c:173-182`）。翻转表最多记 64 个进程号（`runtime/hue_init.c:172-173`）。这个推断没有在设备上核实（第 10 节第 2 条）。

### 2.4 退出码

<!-- 退出码：runtime/hue_init.c（main，第 263–316 行）。 -->
| 退出码 | 何时 | 依据 |
|---|---|---|
| 0 | 第一个参数是 `--version`：向标准输出打印一行运行时的版本和接口的版本（第 5.5 节），不读环境变量，不启动被跟踪的程序 | `runtime/hue_init.c`（`main`） |
| 1 | 没有给出命令；`fork` 失败 | `runtime/hue_init.c:264-267`、`270-271` |
| 1 | 读环境变量时有一个值放不下。这时还没有 `fork`，被跟踪的程序没有启动，标准错误上有一行写明是哪个变量（第 2.6 节） | `runtime/hue_path.c:40-46`、`48-53`；`runtime/hue_init.c:268` |
| 126 | 子进程 `PTRACE_TRACEME` 失败 | `runtime/hue_init.c:274-277` |
| 127 | 子进程 `execvp` 失败 | `runtime/hue_init.c:280-282` |
| 最初那个子进程的退出码 | 子进程正常退出 | `runtime/hue_init.c:307-308` |
| 128 加信号编号 | 子进程被信号终止 | `runtime/hue_init.c:312-313` |

### 2.5 路径参数的改写方式

- 按进入处理时，读出路径参数指向的字符串；只有以 `/` 开头的路径才翻译，相对路径不改写（`runtime/hue_init.c:143-151`）。
- 翻译后的路径不覆盖原来的字符串，而是写进被跟踪进程栈上的一块暂存区（栈指针减 64 KiB，地址对齐到 8 字节），再把参数寄存器改成暂存区的地址（`runtime/hue_init.c:120-137`、`156-168`）。
- 暂存区写不进去时，保留原来的路径（`runtime/hue_init.c:156-157`）。
- 路径参数在 `PATH_MAX`（4096）个字节之内没有结尾的空字符，或者翻译结果放不进缓冲区时，不改写，并向标准错误打印一行日志（`runtime/hue_init.c:95-96`、`144-149`；`runtime/hue_path.c:63-81`）。
- `getcwd` 在进入时记下缓冲区地址，返回时把缓冲区里的物理路径反向翻译并改写返回值；新路径放不进缓冲区时保留物理路径（`runtime/hue_init.c:215-231`、`236`）。

### 2.6 环境变量

<!-- 环境变量：runtime/hue_path.c（load_config，第 25–61 行）。 -->
| 变量 | 没有设置时 | 用途 | 依据 |
|---|---|---|---|
| `HUE_IMAGE_ROOT` | 空，表示没有镜像 | 镜像根目录；为空时第 3.1 节的第 2 条不检查镜像里的同名路径，第 3、7、8、10 条不生效 | `runtime/hue_path.c:28`、`144`、`171`、`208` |
| `HUE_JOB_HOME` | `/tmp/hue-job-home` | `/root` 翻译到这里；它的 `.hue-upper` 子目录是上层目录 | `runtime/hue_path.c:29`、`48-55`、`162-163` |
| `HUE_JOB_TMP` | `/tmp/hue-job-tmp` | `/tmp` 翻译到这里 | `runtime/hue_path.c:30`、`167-168` |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | 真实主目录 | `runtime/hue_path.c:31`、`134` |
| `HUE_TRACE_DEBUG` | 关闭 | 未设置、空串或 `0` 时关闭，其他取值打开；打开后向标准错误打印改写日志 | `runtime/hue_path.c:57-59`；`runtime/hue_init.c:130`、`159`、`166`、`230` |

前四个变量的值在读入时检查长度（`runtime/hue_path.c:35-53`）：`HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值最多 4095 个字节；`HUE_JOB_HOME` 的值最多 4084 个字节，因为它后面还要接得下 `/.hue-upper`。值放不下时，`load_config` 向标准错误打印一行 `[hue] <变量名> is too long, not started`（每个放不下的变量一行；`HUE_JOB_HOME` 加上 `/.hue-upper` 放不下时也是这一行），返回 1；`hue-init` 随即以退出码 1 结束，这时还没有 `fork`，被跟踪的程序没有启动（第 2.4 节）。值放得下时读进来的值与设置的值相同。这是修复方案 3.15（PB-24）的做法；在此之前，放不下的值被截断后继续运行。

路径参数在 `PATH_MAX` 个字节之内没有结尾的空字符时不改写（`runtime/hue_init.c:95-96`、`144-149`）；翻译结果放不进缓冲区时也不改写（`runtime/hue_path.c:63-81`）。两种情况都向标准错误打印一行日志，不论 `HUE_TRACE_DEBUG` 是否打开。

### 2.7 垫片的加载方式与作用

垫片是共享库，靠 `LD_PRELOAD` 加载进进程；构造函数在加载时读配置（`runtime/hue_shim.c:423`、`35-50`）。只有设置了 `HUE_SHIM_ON`，并且 `HUE_HOME_REAL` 和 `HUE_HOME_PRIV` 都已设置时，它才改写路径（`runtime/hue_shim.c:36-49`）。它接管 26 个 C 库函数（`scripts/build.sh:109-111`），做三件事：路径映射、两层目录的覆盖层、目录列表合并（`docs/how-it-works.zh-CN.md:139-173`）。

PolarisTerm 现在运行任务时不用垫片：经 `hue-init` 运行之前删掉 `LD_PRELOAD` 和 `HUE_SHIM_ON`（`polaristerm/src/main/hue.ts:756-757`），它的文档写明 `libhueshim.so` 不参与（`polaristerm/docs/known-limitations.zh-CN.md:54`）。镜像规范也写明这个平台的动态链接器忽略 `LD_PRELOAD`（`docs/image-spec.zh-CN.md:13`）。垫片仍然被编译、核对和分发（第 6 节第 10 条）。

### 2.8 构建脚本

`scripts/build.sh` 用 DevEco Studio 自带的 OpenHarmony SDK 交叉编译两个产物（`scripts/build.sh:64-106`、`190-202`）。

<!-- 编译参数：scripts/build.sh 第 200、275、276 行。 -->
| 产物 | 源文件 | 编译参数 | 依据 |
|---|---|---|---|
| `dist/hue-init` | `runtime/hue_init.c`、`runtime/hue_path.c` | `--target=aarch64-linux-ohos`、`--sysroot=<SDK 的 sysroot>`、`-O2`、`-DHUE_VERSION="<VERSION 文件的内容>"` | `scripts/build.sh:200`、`275` |
| `dist/libhueshim.so` | `runtime/hue_shim.c` | 同上，另加 `-D__MUSL__ -O2 -fPIC -shared -ldl` | `scripts/build.sh:276` |

新编译的文件先在临时目录里核对：架构是 ELF64、小端、AArch64；`hue-init` 的程序解释器是 `/lib/ld-musl-aarch64.so.1`；只依赖 `libc.so`；`hue-init` 不导出程序自己的符号但保留符号表，`libhueshim.so` 导出的正是 26 个垫片函数（`scripts/build.sh:125-188`）。核对通过才写进 `dist/`，并写出 `dist/SHA256SUMS`（`scripts/build.sh:277-295`）。

`--sign` 另外给 `hue-init` 签名，签名后的文件是 `dist/hue-init.signed`；缺省自签，给出三个证书环境变量时用证书签名（`scripts/build.sh:204-258`、`281-283`）。安装包里的 `hue-init` 是签名后的那一份（`docs/build.zh-CN.md:62-65`）。

## 3. 路径转换规则真值表

### 3.1 translate_path

`translate_path` 在匹配规则之前先规范化路径，然后自上而下判断，命中一条即止（`runtime/hue_path.c:87-117`、`120-215`）。下表「顺序」「条件」「结果」三列与 `docs/how-it-works.zh-CN.md:86-96` 的表格逐行对应。「依据」是 `runtime/hue_path.c` 的行号；「用例」是 `scripts/test_host.sh` 运行的 `tests/test_hue_path.c` 里覆盖这一条的用例编号。`$IMAGE`、`$JOB_HOME`、`$JOB_TMP`、`$HOME_REAL` 分别是 `HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值；「上层目录」是 `$JOB_HOME/.hue-upper`（`runtime/hue_path.c:48-55`）。

| 顺序 | 条件 | 结果 | 依据（`runtime/hue_path.c`） | 用例 |
|---|---|---|---|---|
| 1 | 路径不以 `/` 开头 | 不变 | 121-122 | T-01、N-01 |
| 2 | 路径以 `$HOME_REAL` 开头，余下部分以 `/usr/local` 开头 | 上层目录里的同名路径存在，用它；否则，`HUE_IMAGE_ROOT` 已设置时，`$IMAGE` 里的同名路径存在，用它；否则用上层目录里的路径 | 134-140、144-148 | T-03 到 T-06、E-03、E-13 |
| 3 | 路径以 `$HOME_REAL` 开头，余下部分以 `/.hue` 开头，并且 `HUE_IMAGE_ROOT` 已设置 | `$IMAGE` 加上 `/.hue` 之后的部分 | 151-152 | T-07、E-03 |
| 4 | 路径以 `$HOME_REAL` 开头，其余情况（包括 `HUE_IMAGE_ROOT` 为空时余下部分以 `/.hue` 开头） | 不变 | 154-158 | T-08、E-04、E-12、E-21、E-26 |
| 5 | 路径是 `/root`，或以 `/root/` 开头 | `$JOB_HOME` 加上去掉 `/root` 后的部分 | 162-163 | T-09、E-01、E-10、E-16、E-25 |
| 6 | 路径是 `/tmp`，或以 `/tmp/` 开头 | `$JOB_TMP` 加上去掉 `/tmp` 后的部分 | 167-168 | T-10、E-01、E-10、E-24 |
| 7 | `HUE_IMAGE_ROOT` 已设置，路径以 `$IMAGE` 开头 | 不变 | 171-177 | T-11、E-02、N-03 |
| 8 | `HUE_IMAGE_ROOT` 已设置，路径是 `/bin`、`/usr/bin`，以 `/bin/`、`/usr/bin/` 开头，或以 `/usr/local/` 开头 | `$IMAGE` 加上原路径 | 178-186 | T-12 到 T-14、E-01、E-05、E-17 |
| 9 | 路径是下列之一，或以「下列之一加 `/`」开头：`/proc`、`/sys`、`/dev`、`/system`、`/storage`、`/data`、`/lib`、`/lib64`、`/usr/lib`、`/usr/lib64`、`/vendor`、`/chip_prod`、`/dlpi`、`/sys_prod`、`/etc` | 不变 | 193-205 | T-15、N-02、E-02 |
| 10 | `HUE_IMAGE_ROOT` 已设置，其余情况 | `$IMAGE` 加上原路径（`/` 本身也翻译成 `$IMAGE`） | 208-209 | T-16、E-14、E-06、E-07、E-15、E-16、E-20、E-22、E-23、E-26 |
| 11 | 其余情况 | 不变 | 213-214 | T-17、E-08、E-09、E-11 |

规则表之外，代码里还有下面这些判断。它们是修复方案批次 1 带来的，或者是规则表里没有写出来的细节；每一项都决定了上表某些用例的结果：

| 事项 | 规则 | 依据（`runtime/hue_path.c`） | 用例 |
|---|---|---|---|
| 规范化（匹配规则之前） | 去掉 `.` 这一段，把连续的斜杠合成一个，去掉紧跟在根后面的 `..`；其余的 `..` 保持原样，结尾的斜杠保留。规范化后的路径用来匹配规则；不改写时输出的是原路径，不是规范化之后的 | 87-117（`normalize`）、124-128；157、175、202、213 | E-15、E-16、E-17 |
| 前缀的边界 | 第 2、3、4 条要求 `$HOME_REAL` 后面是结尾或 `/`；第 2 条要求 `/usr/local` 后面是结尾或 `/`；第 3 条要求 `/.hue` 后面是结尾或 `/`；第 7 条要求 `$IMAGE` 后面是结尾或 `/`。前缀后面是别的字符的路径不算在这个前缀之下 | 134、136、151、174 | E-19、E-20、E-21、E-26 |
| 没有镜像时的第 2 条 | `HUE_IMAGE_ROOT` 为空时不检查 `$IMAGE` 里的同名路径：上层目录里有就用上层目录里的路径，否则仍用上层目录里的路径 | 144-148 | E-13 |
| 没有镜像时的第 3 条 | `HUE_IMAGE_ROOT` 为空时第 3 条不生效，`$HOME_REAL/.hue/…` 落到第 4 条，不变 | 151 | E-12 |
| 翻译结果放不进缓冲区 | 上层目录里的路径、`$IMAGE` 里的同名路径或 `$IMAGE` 加上原路径放不进 `PATH_MAX` 个字节时，不截断、不改写：返回 0，输出原路径，向标准错误打印一行日志 | 63-81（`join_fits`、`too_long`、`emit`）、139、145 | E-18 |
| 第 2 条的存在性检查 | 由跟踪器自己调用 `access` 完成，按跟踪器的身份和物理路径判断。上层和镜像里都没有时，新文件写进上层；上层没有而镜像里有时，改写的结果是镜像里的路径（第 7.2 节第 8 条） | 140、146、148 | T-03 到 T-06 |
| 第 9 条与镜像无关 | 第 9 条的判断不在「`HUE_IMAGE_ROOT` 已设置」（171 行）之内，没有镜像时也先于第 11 条判断 | 171、193-205 | 没有单独的用例：没有镜像时系统目录的路径按第 9 条和第 11 条都是不变 |

### 3.2 getcwd 的反向翻译

`getcwd` 返回时，`reverse_translate` 按下面的顺序判断（`runtime/hue_path.c:218-233`），下表与 `docs/how-it-works.zh-CN.md:102-107` 的表格逐行对应：

| 顺序 | 条件 | 结果 | 依据（`runtime/hue_path.c`） | 用例 |
|---|---|---|---|---|
| 1 | 以 `$JOB_HOME` 开头，其后是结尾或 `/` | `/root` 加上去掉 `$JOB_HOME` 后的部分 | 220-222 | G-01、G-09 |
| 2 | 以 `$JOB_TMP` 开头，其后是结尾或 `/` | `/tmp` 加上去掉 `$JOB_TMP` 后的部分 | 223-225 | G-02 |
| 3 | `HUE_IMAGE_ROOT` 已设置，以 `$IMAGE` 开头，其后是结尾或 `/` | 去掉 `$IMAGE` 后的部分；什么也不剩时（`cd /` 之后 `getcwd` 的结果）输出 `/` | 228-231（空结果是 230 行） | G-03、G-04、G-05 |
| 4 | 其余情况 | 不变 | 232 | G-06（前缀后面是别的字符）、G-07、G-08、G-10 |

前三条各自要求对应的前缀不为空（`runtime/hue_path.c:219-220`、`223`、`228`）。原来在第 2、3 条之间还有一条「以 `$IMAGE/storage/Users/currentUser` 开头就去掉这一前缀」，批次 1 已删掉（`runtime/hue_path.c:226-227` 的注释）：正向翻译不把任何路径翻译到这个位置之下，这类路径现在按第 3 条处理，去掉 `$IMAGE` 得到 `/storage/Users/currentUser/…`；没有镜像时按第 4 条不变（G-03、G-08、G-10）。反向翻译之后还要过两道检查才写回缓冲区：系统调用失败时不写；新路径连结尾的空字符在内超过返回的长度时不写，保留物理路径（`runtime/hue_init.c:220`、`225`）。

## 4. 系统调用覆盖清单

`handle_syscall_entry` 只处理下表里有编号定义的那些系统调用（`runtime/hue_init.c:80-93`、`234-261`）。「改写」指第 2.5 节的做法。「有编号但没有处理」指源文件里定义了编号，`switch` 里没有对应的分支。「没有处理」指既没有编号定义，也没有分支。没有在源文件里定义的编号，取自评审机器上的 Linux UAPI 头文件 `asm-generic/unistd.h`（AArch64 使用这份编号；源文件里定义的编号与它一致）。

| 系统调用 | 编号 | 状态 | 改写哪个参数 | 依据 |
|---|---|---|---|---|
| `openat` | 56 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:240`、`89` |
| `execve` | 221 | 改写 | 第 1 个，程序路径 | `runtime/hue_init.c:241`、`92` |
| `newfstatat` | 79 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:242`、`91` |
| `statx` | 291 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:250`、`79` |
| `unlinkat` | 35 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:243`、`83` |
| `mkdirat` | 34 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:244`、`82` |
| `symlinkat` | 36 | 按第 2 个参数处理，但它是目录描述符，读不出路径，所以没有参数被改写；第 1 个（链接目标）和第 3 个（链接路径）不改写 | 无 | `runtime/hue_init.c:245`、`84`、`101-116` |
| `linkat` | 37 | 有编号，没有处理 | 无 | `runtime/hue_init.c:85`；`switch` 在 239-252 |
| `renameat` | 38 | 只改写第 2 个，旧路径；第 4 个（新路径）不改写 | 第 2 个 | `runtime/hue_init.c:246`、`86` |
| `renameat2` | 276 | 没有处理 | 无 | `runtime/hue_init.c:80-93` 里没有编号，239-252 里没有分支 |
| `faccessat` | 48 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:247`、`88` |
| `faccessat2` | 439 | 没有处理 | 无 | 同上 |
| `readlinkat` | 78 | 改写 | 第 2 个，路径 | `runtime/hue_init.c:248`、`90` |
| `chdir` | 49 | 改写 | 第 1 个，路径 | `runtime/hue_init.c:249`、`81` |
| `getcwd` | 17 | 不改写参数；返回时反向翻译缓冲区 | 无 | `runtime/hue_init.c:236`、`215-231`、`80` |
| `truncate` | 45 | 有编号，没有处理 | 无 | `runtime/hue_init.c:87`；`switch` 在 239-252 |
| `fchmodat` | 53 | 没有处理 | 无 | `runtime/hue_init.c:80-93` 里没有编号，239-252 里没有分支 |
| `fchmodat2` | 452 | 没有处理 | 无 | 同上 |
| `fchownat` | 54 | 没有处理 | 无 | 同上 |
| `utimensat` | 88 | 没有处理 | 无 | 同上 |
| `mknodat` | 33 | 没有处理 | 无 | 同上 |
| `execveat` | 281 | 没有处理 | 无 | 同上 |
| `openat2` | 437 | 没有处理 | 无 | 同上 |

其他带路径参数的系统调用（例如 `statfs`、`name_to_handle_at`）同样没有处理。所有改写都只针对以 `/` 开头的路径：带目录描述符的相对路径不改写（`runtime/hue_init.c:151`）。C 库的各个函数实际发出哪个系统调用（例如 `rename` 发出 `renameat` 还是 `renameat2`）没有核实（第 10 节第 4 条）。

## 5. 与 PolarisTerm 的接口契约

### 5.1 hue-init 的存放路径与提取

- PolarisTerm 把签名后的 `hue-init` 放在应用目录的 `out/hue-init`（`polaristerm/deps/hue.json:9-16`）。
- 应用启动时，主进程把它复制到用户主目录下的 `.hue-bin/hue-init` 并设为可执行；目标文件的大小和内容都相同时不重复复制（`polaristerm/src/main/hue.ts:1418-1458`）。
- 主进程只从 `.hue-bin/hue-init` 启动它（`polaristerm/src/main/hue.ts:751`、`835`、`1186`）。
- `.hue-bin/hue-init` 不存在时，环境里的终端会话报错；任务不经 `hue-init`，直接用系统的 shell 运行（`polaristerm/src/main/hue.ts:836`、`752-753`、`781-784`）。其中任务直接用系统的 shell 运行这一处，已决定改为报错（需求文档 8.7 节）；改动在 PolarisTerm 一侧，是否已经实施以 PolarisTerm 线的记录为准。

### 5.2 命令行与退出码

<!-- 命令行与退出码：polaristerm/src/main/hue.ts（hueRunGo、hueShellEnv、构建的 RUN 步骤）。 -->
| 用法 | 启动的命令 | 依据 |
|---|---|---|
| 任务 | 页面给了参数数组时是 `hue-init <程序> <参数…>`；否则是 `hue-init <镜像的 shell，缺省 /bin/sh> -c <命令>` | `polaristerm/src/main/hue.ts:774-780` |
| 环境里的终端会话 | `hue-init <镜像的 shell> -c "cat /root/.hue/welcome …; exec <镜像的 shell> -i"` | `polaristerm/src/main/hue.ts:907` |
| 构建的 `RUN` 步骤 | `hue-init <SHELL 指令的值，缺省 /bin/sh> -c <指令>` | `polaristerm/src/main/hue.ts:1186` |

任务的退出码就是 `hue-init` 的退出码：0 记为完成，其他记为失败（`polaristerm/src/main/hue.ts:811-816`）。构建的 `RUN` 步骤退出码不是 0 时，构建失败（`polaristerm/src/main/hue.ts:1194`）。

### 5.3 环境变量

<!-- 环境变量：polaristerm/src/main/hue.ts（buildEnv、hueRunGo、hueShellEnv、构建的 RUN 步骤、hueTmpBacking）；读取它们的是 runtime/hue_path.c 第 25–61 行。 -->
| 变量 | 任务 | 环境里的终端会话 | 构建的 `RUN` 步骤 | 依据（`polaristerm/src/main/hue.ts`） |
|---|---|---|---|---|
| `HUE_IMAGE_ROOT` | 应用数据目录下 `hue/roots/<镜像编号>` | 同左 | 正在构建的镜像的根目录 | 55、60、762、860、1180 |
| `HUE_JOB_HOME` | 任务目录下的 `home/` | 应用数据目录下 `hue/shells/<镜像标签>` | 镜像根目录下的 `root/` | 740-742、763、842、861、1181 |
| `HUE_JOB_TMP` | 临时目录的落点（见下） | 同左 | 镜像根目录下的 `tmp/` | 748、764、844、862、1182 |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | `/storage/Users/currentUser` | 不设置，`hue-init` 用缺省值 | 765、863、1176-1183 |
| `HUE_TRACE_DEBUG` | 只在应用自己的环境里有 `AITERM_E2E_DIRECT=1` 时设为 `1` | 不设置 | 不设置 | 768 |

临时目录的落点：系统的 `/tmp` 可写时是 `/tmp/hue/<任务编号>/tmp`（终端会话用 `shell-<镜像标签>` 代替任务编号），否则是任务目录下的 `tmp/`（`polaristerm/src/main/hue.ts:612-636`）。任务目录在应用数据目录下的 `hue/tmp/` 里（`polaristerm/src/main/hue.ts:740`）。

任务经 `hue-init` 运行时，PolarisTerm 从环境里删掉 `LD_PRELOAD`、`HUE_SHIM_ON`、`HUE_DENY`、`HUE_HOME_PRIV`、`HUE_TMP_PHYS`（`polaristerm/src/main/hue.ts:756-761`）。`buildEnv` 设置的 `HUE_OV_VIEW`、`HUE_OV_LOWER`、`HUE_OV_UPPER` 没有删掉，`hue-init` 不读它们（`polaristerm/src/main/hue.ts:693-700`、`runtime/hue_path.c:25-61`）。任务的 `HOME` 是任务目录下 `home/` 的物理路径，`TMPDIR` 是 `/tmp`（`polaristerm/src/main/hue.ts:677`、`689`）。终端会话的 `HOME` 是 `/storage/Users/currentUser`（`polaristerm/src/main/hue.ts:853`）。

### 5.4 deps/hue.json 的取用方式

`polaristerm/deps/hue.json` 记录 ohpcd-hue 的版本（0.1.0）、下载地址（`null`），以及两个文件各自的大小、SHA-256 和存放位置（`polaristerm/deps/hue.json:4-25`）。`tools/stage-hue.ps1` 依次从四个地方取文件（`polaristerm/tools/stage-hue.ps1:122-159`）：

| 顺序 | 来源 | 对文件的要求 |
|---|---|---|
| 1 | 环境变量 `OHPCD_HUE_DIR` 指的目录 | 两个文件都在 |
| 2 | 本仓库旁边的 `ohpcd-hue/dist`，其中要有签名后的 `hue-init.signed` | 两个文件都在；版本不同时只提示 |
| 3 | 缓存目录 | 每个文件的 SHA-256 与记录相同 |
| 4 | 记录的下载地址 | 下载到的每个文件的 SHA-256 与记录相同 |

前两处是本地构建：文件照用，与记录的 SHA-256 不同时只给出提示（`polaristerm/tools/stage-hue.ps1:173-175`）；目录里有 `SHA256SUMS` 时，其中记录的哈希必须与文件一致（`polaristerm/tools/stage-hue.ps1:62-74`）。产物的 SHA-256 与编译所用的 DevEco Studio 有关，源文件相同也可能不同（`docs/build.zh-CN.md:114`）。

### 5.5 必须保持兼容的部分

PolarisTerm 依赖下面这些，改动它们就要同时改 PolarisTerm 并重新出包。这五条就是 `hue-init` 接口版本 1 的内容，`--version` 打印的接口版本指它；改动怎样分类见[持续集成流程](ci-flow.zh-CN.md)第 4.3 节：

1. 命令行 `hue-init <命令> [参数…]`，以及退出码的约定：最初那个子进程的退出码，被信号终止时是 128 加信号编号（`runtime/hue_init.c:11`、`13`）。第一个参数是 `--version` 时是另一种用法：向标准输出打印一行 `hue-init runtime=<运行时的版本> interface=<接口的版本>`（例如运行时的版本是 0.1.0 时打印 `hue-init runtime=0.1.0 interface=1`），以退出码 0 结束，不读环境变量，不启动被跟踪的程序。运行时的版本是仓库根目录 `VERSION` 文件的内容，构建时由 `scripts/build.sh` 编进程序（第 2.8 节）；接口的版本是本节这五条的版本号，现在是 1。两个版本分别是 `runtime=` 和 `interface=` 后面到空格为止的文本，可以直接用文本匹配取出来。这一行只是方便排错，核对运行时仍然以 SHA-256 为准。
2. 环境变量的名字和含义：`HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL`、`HUE_TRACE_DEBUG`（第 5.3 节）。
3. 路径转换里 PolarisTerm 明确依赖的几条：`/bin`、`/usr/bin`、`/usr/local/` 翻译进镜像，任务的 `PATH` 只有这几处（`polaristerm/src/main/hue.ts:769-773`）；`/root` 翻译到 `$JOB_HOME`，PolarisTerm 往 `$JOB_HOME/.hue/` 里写终端会话的欢迎文件和帮助文件（`polaristerm/src/main/hue.ts:867-903`）；`$HOME_REAL/usr/local` 优先用上层目录（`polaristerm/src/main/hue.ts:693-700`）；`$HOME_REAL` 的其余路径不变，终端会话的 `HOME` 和 `PWD` 是真实主目录（`polaristerm/src/main/hue.ts:853-854`）。
4. 产物形态：AArch64 可执行文件，程序解释器是 `/lib/ld-musl-aarch64.so.1`，只依赖 `libc.so`（`scripts/build.sh:139-156`）；带代码签名（`docs/image-spec.zh-CN.md:9`）。
5. 文件名和记录方式：`hue-init`、`libhueshim.so`、`dist/SHA256SUMS` 的格式（`scripts/build.sh:275-290`、`polaristerm/deps/hue.json:9-25`）。

## 6. 文档与代码不一致清单

下表把镜像规范、工作原理、PolarisTerm 的文档和代码四方对照。「规范」指 `docs/image-spec.zh-CN.md`，「原理」指 `docs/how-it-works.zh-CN.md`，「终端」指 PolarisTerm 的文档或代码。规范在 2026-10-15 定稿（`docs/image-spec.zh-CN.md:3`），`hue-init` 的文件头写的是 2026-10-16 的 v2（`runtime/hue_init.c:1`）：代码在规范定稿之后又改过，下表多数条目由此而来。

| 编号 | 事项 | 规范 | 原理 | 终端 | 代码实际怎样 |
|---|---|---|---|---|---|
| 1 | HOME 的翻译 | `~/` 翻译到 `$JOB/home/`（86 行） | `/root` 翻译到 `$JOB_HOME`（90 行）；`$HOME_REAL` 的其余路径不变（89 行） | 终端会话的 `HOME` 是真实主目录（`polaristerm/src/main/hue.ts:853`）；任务的 `HOME` 是任务目录下 `home/` 的物理路径（同文件 677 行） | 与原理一致（`runtime/hue_path.c:154-158`、`162-163`） |
| 2 | `/tmp` 的落点 | 择优：`/tmp`、`el2/base/cache`、`$HOME/tmp`（87 行） | `$JOB_TMP`（91 行） | 系统 `/tmp` 可写时是 `/tmp/hue/<编号>/tmp`，否则是任务目录下的 `tmp/`（`polaristerm/src/main/hue.ts:612-636`） | 与原理一致（`runtime/hue_path.c:167-168`） |
| 3 | `/etc` | 透传，可覆盖（90 行）；镜像里有 `etc/`（43 行） | 第 9 条列为不变（94 行）；镜像的目录约定里也有 `etc/`（202 行） | 没有涉及 | `/etc` 在透传名单里（`runtime/hue_path.c:196`），没有覆盖的机制；镜像里的 `etc/` 不会经 `/etc/…` 的路径用到 |
| 4 | 应用沙箱目录 | 屏蔽，返回 `EACCES`（92 行、141 行） | 没有写 | 垫片模式下设置 `HUE_DENY`（`polaristerm/src/main/hue.ts:691`），经 `hue-init` 运行时删掉它（同文件 759 行） | `/data` 在透传名单里（`runtime/hue_path.c:194`）；源文件里没有任何拒绝访问的代码 |
| 5 | `~/.hue/` | 只读飞地，ptrace 拒写（88 行、148 行） | 翻译到镜像根目录之下（88 行、208 行） | 终端会话往 `$JOB_HOME/.hue/` 里写文件（`polaristerm/src/main/hue.ts:867-903`）；在环境里那是 `/root/.hue/`，按第 5 条翻译 | `$HOME_REAL/.hue/…` 翻译到 `$IMAGE/…`，返回「有改写」，不拒绝写入（`runtime/hue_path.c:151-152`） |
| 6 | 其余路径 | 透传，原生行为（93 行） | 翻译到镜像根目录之下（95 行） | 帮助文字写「其余路径 镜像内（根语义）」（`polaristerm/src/main/hue.ts:884`） | 与原理一致（`runtime/hue_path.c:208-209`） |
| 7 | 两层目录（`~/usr/local`） | 写已有文件先复制到上层；删除下层文件写删除标记；目录列表合并（95-103 行） | 先看上层，再看镜像（87 行、209 行） | 没有涉及 | 只做路径选择：上层有就用上层，否则镜像里有就用镜像，都没有用上层；没有复制、删除标记和目录合并（`runtime/hue_path.c:136-148`）。这些只在垫片里实现（`runtime/hue_shim.c:111-148`、`214-228`），垫片不参与运行 |
| 8 | 构建流程与管理命令 | HUE 面板、Huefile、`hue run`、`hue verify`、镜像注册（115-131 行、51 行、149-150 行）；自称「唯一约束来源」（3 行） | 没有写 | 构建由主进程解释 Dockerfile 的一部分指令完成（`polaristerm/src/main/hue.ts:9-10`、`1167-1209`、`polaristerm/docs/known-limitations.zh-CN.md:55`）；管理功能是主进程里的函数和进程间通道（`polaristerm/src/preload/index.ts:128-147`） | 本仓库里没有这些命令和面板；这些词只出现在规范里 |
| 9 | 镜像的存放位置 | 设备存储路径 `…/files/hue/roots/<id>/`，以及用户主目录下的 `.hue/<tag>/`（53-62 行） | 没有写 | 应用数据目录下的 `hue/`（`polaristerm/docs/security.zh-CN.md:108`、`polaristerm/src/main/index.ts:1577`）；旧位置已经迁移（`polaristerm/src/main/hue.ts:1477-1479`） | 本仓库不存放镜像。公司总体架构仓库的图集把这一条记为没有解决 |
| 10 | 垫片 | `LD_PRELOAD` 不可用，环境一致性由 `hue-init` 保障（13 行） | 垫片是两个组成部分之一（9-14 行、121-190 行） | 文档写明垫片不参与（`polaristerm/docs/known-limitations.zh-CN.md:54`），仍然分发它（`polaristerm/deps/hue.json:17-25`）；`buildEnv` 在垫片文件存在时设置 `LD_PRELOAD`（`polaristerm/src/main/hue.ts:680-683`），经 `hue-init` 运行前删掉（同文件 756-757 行） | 垫片被编译、核对（`scripts/build.sh:185`、`271`）；运行任务的路径上没有加载它的步骤 |
| 11 | 终端文档里的一处 | 没有涉及 | 没有涉及 | 终端的架构文档写，经 `hue-init` 运行时把垫片的变量都删掉（`polaristerm/docs/architecture.zh-CN.md:226`） | 只删掉五个（`polaristerm/src/main/hue.ts:756-761`）；`HUE_OV_VIEW`、`HUE_OV_LOWER`、`HUE_OV_UPPER` 留在环境里 |
| 12 | 源文件注释里的一处 | 没有涉及 | 没有涉及 | 终端会话的 `HOME` 是真实主目录（`polaristerm/src/main/hue.ts:853`） | `runtime/hue_path.c:155` 的注释写「hueShellEnv 设 HOME=/root」，与终端的代码不符 |
| 13 | 进入与返回的判断 | 没有涉及 | 先用 `PTRACE_GET_SYSCALL_INFO` 判断，没有报告进入时再用翻转表（64 行） | 没有涉及 | 调用的参数和返回值判断与手册不符；按代码阅读，实际靠翻转表（第 2.3 节；`runtime/hue_init.c:325-347`）。没有在设备上核实 |

## 7. 已知限制与风险

### 7.1 对项目经理提出的六个疑点的结论

| 疑点 | 结论 | 依据 |
|---|---|---|
| A. 镜像规范第四、八节与 `translate_path` 不一致 | 成立 | 第 6 节第 1-7 条 |
| B. 规范第六节写到面板、Huefile、`hue run`、`hue verify` 和镜像注册，这些都不在本仓库 | 成立 | 第 6 节第 8 条；这些词在本仓库里只出现在 `docs/image-spec.zh-CN.md` 和 `docs/image-spec.md` |
| C. 垫片被编译、核对、分发，但运行任务时不加载 | 成立 | 第 2.7 节、第 6 节第 10 条 |
| D. 垫片的三处缺陷 | 成立 | `runtime/hue_shim.c:325` 把空指针当作 `stat` 的缓冲区（评审机器上 `gcc -fsyntax-only` 报 `-Wnonnull` 警告）；197-200 行的 `openat` 对相对路径调用真正的 `openat` 时没有传 `mode`；323 行的 `access` 不看 `mode` 参数。垫片不参与运行，这三处现在不影响任务 |
| E. 路径转换只按字符串前缀判断 | 成立 | 除紧跟在根后面的 `..` 之外，`..` 没有规范化；绝对符号链接、相对路径和目录描述符、`renameat` 只改旧路径、`symlinkat` 不改参数、`linkat` 和 `truncate` 没有处理、暂存区写不进去时放行：第 7.2 节第 1-5 条，第 4 节 |
| E 的后半：`vfork` 或 `posix_spawn` 产生的子进程是否被自动跟踪 | 无法确认 | 跟踪选项里没有 `PTRACE_O_TRACEVFORK`（`runtime/hue_init.c:289-295`）；没有在设备上核实 |
| F. 终端的文档写明 HUE 环境以应用自己的权限运行 | 成立 | `polaristerm/docs/security.zh-CN.md:108`；`hue-init` 没有改变身份或权限的代码（`runtime/hue_init.c`、`runtime/hue_path.c` 全文） |

### 7.2 限制与风险

1. **路径只做部分规范化。** 匹配规则之前去掉 `.` 这一段、合并连续的斜杠、去掉紧跟在根后面的 `..`（`runtime/hue_path.c:87-117`、`124-128`）；其余的 `..` 保持原样，规则只比较字符串前缀（`runtime/hue_path.c:120-215`）。中间带有 `..` 的路径按剩下的部分匹配规则，例如 `/root/../etc/passwd` 翻译成 `$JOB_HOME/../etc/passwd`，内核按物理目录解析它。
2. **符号链接。** 跟踪器只在系统调用入口改写参数，看不到内核解析符号链接的过程（`runtime/hue_init.c:234-261`）。镜像里指向绝对路径的符号链接，其目标按物理路径解析。在设备上的表现没有核实。
3. **相对路径和目录描述符。** 不以 `/` 开头的路径一律不改写（`runtime/hue_init.c:151`）。相对路径按进程当前的工作目录解析，工作目录是 PolarisTerm 给出的物理目录（`polaristerm/src/main/hue.ts:787`、`907`、`1186`）。
4. **没有处理的系统调用。** 第 4 节里「有编号但没有处理」和「没有处理」的各项，路径按原样交给内核。`renameat` 的新路径、`symlinkat` 的链接路径和目标也不改写。
5. **暂存区写不进去时放行。** 暂存区在栈指针之下 64 KiB（`runtime/hue_init.c:121`）；这个地址不能写入时，系统调用按原路径执行（`runtime/hue_init.c:156-157`）。什么情况下会写不进去，没有核实。
6. **`vfork`。** 没有设置 `PTRACE_O_TRACEVFORK`（`runtime/hue_init.c:289-295`）。用 `vfork` 或 `posix_spawn` 启动的子进程是否被跟踪，取决于 C 库发出的 `clone` 参数，没有核实。
7. **表的大小。** 翻转表和 `getcwd` 的缓冲区表各记 64 个进程号（`runtime/hue_init.c:173`、`201`）；设置了 `PTRACE_O_TRACECLONE`，每个线程单独占一项（`runtime/hue_init.c:293`）。超过 64 项时，新进程号的每次停顿都按进入处理（`runtime/hue_init.c:181`），`getcwd` 不再反向翻译（`runtime/hue_init.c:202-212`）。
8. **镜像的下层会被直接改动。** `$HOME_REAL/usr/local` 下的路径，上层没有而镜像里有时，改写的结果是镜像里的路径（`runtime/hue_path.c:144-146`），读写和删除都作用在所有任务共用的镜像文件上。复制到上层和删除标记只在垫片里实现（`runtime/hue_shim.c:111-148`），垫片不参与运行。PolarisTerm 的 `polaristerm/src/main/hue.ts` 里只有给工具加执行权限的 `chmod`（129、1380 行），没有去掉写权限的代码；其他环节没有核实（第 10 节第 8 条）。
9. **进入与返回的判断。** 第 2.3 节：`PTRACE_GET_SYSCALL_INFO` 的调用方式与手册不符，推断实际靠翻转表工作，并且每次系统调用停顿都会在跟踪器自己的栈上越界写入。影响没有核实。
10. **`hue-init` 缺失时没有翻译。** `.hue-bin/hue-init` 不存在时，任务直接用系统的 shell 运行，不做任何路径转换（`polaristerm/src/main/hue.ts:752-753`、`781-784`）。已决定改为报错（需求文档 8.7 节），改动在 PolarisTerm 一侧，是否已经实施以 PolarisTerm 线的记录为准。
11. **路径过长。** 路径参数在 `PATH_MAX` 个字节之内没有结尾的空字符，或者翻译结果放不进缓冲区时，不改写，系统调用按原路径执行，并向标准错误打印一行日志（`runtime/hue_init.c:95-96`、`144-149`；`runtime/hue_path.c:63-81`）。评审时的做法是截断后翻译，批次 1 已改掉。
12. **只支持 AArch64。** 第 1 节。
13. **持续集成不编译；宿主侧的检查只覆盖路径转换部分。** 第五波之后，`.github/workflows/ci.yml:20-32` 运行十条命令（提交 `93c1182`，合并提交 `f8836a8`；命令之间夹着说明注释，在 17-19、22、29-30 行）：`bash -n scripts/build.sh` 和 `bash scripts/build.sh --help`，检查构建脚本的语法和用法输出；三条退出码核对，`-h` 应以 0 结束、`--no-such-option` 应以 2 结束、`--check` 应以 4 结束（托管运行机上没有 DevEco Studio，构建脚本找不到它的工具），不是这个退出码时那一步失败；`python scripts/scan_before_commit.py --all`，扫描全部入库的文件；`python scripts/scan_before_commit_test.py`，扫描脚本自己的测试；`bash scripts/test_host.sh`，它用 gcc 编译并运行 `tests/test_hue_path.c`（读配置、正向翻译、反向翻译，61 个用例、192 个输入），再用桩头文件对 `runtime/hue_init.c` 做语法检查；`gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`，垫片的语法检查，警告只报告、不拦截；`python scripts/check_doc_pairs.py`，检查中英文文档的小节标题一一对应（`docs/` 下和顶层共 12 对，现在 0 对不配对）。它仍然不编译。跟踪部分的行为——ptrace 跟踪、系统调用参数的改写、`getcwd` 返回时的处理——仍然没有任何自动检查：对 `runtime/hue_init.c` 只做了语法检查，没有编译，也没有运行。这十条命令在本机（一台 x86-64 Linux 机器，用 `python3` 代替 `python`）逐条运行，退出码都是 0（2026-12-29、2026-12-30 各核对一次）；在托管运行机上的结果还没有看到（第 10 节第 14 条）。
14. **环境变量的值过长时 `hue-init` 不启动被跟踪的程序。** `HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值超过 4095 个字节，或者 `HUE_JOB_HOME` 的值超过 4084 个字节时，`hue-init` 向标准错误打印一行写明变量名，以退出码 1 结束，被跟踪的程序没有启动（第 2.4、2.6 节；`runtime/hue_path.c:35-53`、`runtime/hue_init.c:268`）。这是修复方案 3.15（PB-24）的做法，取代了原来的「截断后继续运行」。PolarisTerm 给出的值由应用数据目录加几级短的目录名拼成，离这个长度很远；应用数据目录在设备上的实际路径没有核实（第 10 节第 10 条）。

### 7.3 程序会看到或改到镜像之外文件的情况

综合上面各条，在 HUE 环境里运行的程序在下列情况下访问的是设备上的文件，而不是镜像或任务私有目录里的文件：

- 路径在透传名单里的系统目录之下（第 3.1 节第 9 条）；
- 路径在 `$HOME_REAL` 之下，但不在 `usr/local` 或 `.hue` 之下（第 3.1 节第 4 条）；
- 路径里有 `..`（紧跟在根后面的除外），或经过符号链接（第 7.2 节第 1、2 条）；
- 路径是相对路径（第 7.2 节第 3 条）；
- 系统调用不在改写范围内，或参数不止一个路径而只改了其中一个（第 4 节）；
- 暂存区写不进去（第 7.2 节第 5 条）；
- 子进程没有被跟踪（第 7.2 节第 6 条）；
- 没有经 `hue-init` 启动（第 7.2 节第 10 条）。

反方向也有一种：任务会改动共用的镜像文件（第 7.2 节第 8 条）。

这些是 `hue-init` 现有做法的边界，不是某一处的疏漏。在「HUE 是不是安全边界」定下来之前（第 9.1 节），文档应当如实说明这些边界。

## 8. 候选架构

老板 2026-12-29 的指示是：ohpcd-hue 是 HUE 用户态「容器」引擎，构成比较像 runner，是二进制形式，供其他应用集成。按这个方向，下面给出三个方案。三个方案都不改变第 5.5 节列出的兼容部分。

| 方案 | 一句话 | 改动范围 | 风险 | 对 PolarisTerm 的影响 | 需要先决定的事 |
|---|---|---|---|---|---|
| A. 保持现状 | 运行时和规范留在本仓库，引擎逻辑留在 PolarisTerm | 不改程序；修正文档（第 6 节） | 第 7 节的限制继续存在；引擎逻辑与运行时分在两个仓库，接口只靠 `deps/hue.json` 和文档约束；其他应用要集成 HUE，需要自己实现引擎部分 | 没有 | 第 9.2、9.3 节 |
| B. 引擎逻辑抽成库，分两步迁入本仓库 | 把 `hue.ts` 拆成不依赖界面的核心和薄薄的一层适配，核心迁入本仓库 | PolarisTerm：拆分 `hue.ts`（1,578 行），对外的通道不变。本仓库：新增一个 TypeScript 包、它的构建和测试，持续集成加类型检查和单元测试；`hue-init` 不变 | 拆分期间行为变化，需要先留下基线（现有单元测试和真机核对）；两个仓库的发布节奏靠「版本 + SHA-256」绑定；鸿蒙上应用不能把 Node.js 程序作为子进程启动（`polaristerm/docs/known-limitations.zh-CN.md:63`），所以核心只能以库的形式进入应用，不能做成供应用调用的独立命令行程序 | 大：重构主进程模块；界面和通道不变 | 第 9.4、9.5 节 |
| C. 引擎做成独立的命令行程序 | 用 C 实现带子命令的 `hue`（拉取、导入、构建、运行等），`hue-init` 成为其中的子命令 | 本仓库：用 C 在 musl 上实现镜像拉取（需要 HTTP 和 TLS）、归档解包、构建和任务管理；PolarisTerm 改为调用命令行并解析输出 | 开发量最大；目标平台上可用的网络和 TLS 库没有核实；现有引擎的全部功能要重写；签名和分发的文件变大 | 大：替换主进程模块的实现方式 | 第 9.4 节；是否有不在 Electron 应用里使用 HUE 的需求 |

**建议的路线。** 先做方案 A 里的文档修正和第 7 节缺陷的修复（作为运行时的下一个版本），再按方案 B 分两步迁入引擎逻辑：第一步在 PolarisTerm 里拆分并补测试，不改行为；第二步把核心搬进本仓库，按版本引用。方案 C 等出现「不在 Electron 应用里使用 HUE」的需求时再评估。

方案 B 与公司总体架构仓库的决定记录一致：引擎逻辑分层之后作为第二步进入，时间另行安排。

下面 8.1 到 8.9 节写于 2026-12-30，是为需求文档 8.1 节（待决事项 D1）准备的决定输入：引擎逻辑迁不迁入本仓库、做成什么形态。它只比较，不替老板或总架构师选；需要决定的事列在 8.9 节。依据的提交是 PolarisTerm `ca81710`、ohpcd-runner `e08e537`；只读了代码和文档，没有构建，也没有在设备上运行。与它有关的接口契约在[持续集成流程](ci-flow.zh-CN.md)第 4 节。

### 8.1 引擎逻辑的现状分解

依据 PolarisTerm 提交 `ca81710`。本节和 8.2 节的行号都指这个提交，路径省略仓库名。

这个提交上 `src/main/hue.ts` 是 1,598 行（第 8 节开头表格和需求文档 3.2 节写的 1,578 行是更早的提交）。另有两个模块只被 `hue.ts` 和单元测试使用：`src/main/hue-pull-check.ts`（80 行，按摘要取回清单和 config 数据块，核对镜像仓库的地址）和 `src/main/hue-task-launch.ts`（28 行，决定任务是否经 `hue-init` 运行）。单元测试只有这两个模块的（`tests/unit/hue-pull-check.test.mjs`、`tests/unit/hue-task-launch.test.mjs`）；`hue.ts` 里的引擎函数没有单元测试。

下表按功能列出 `src/main/hue.ts` 里的引擎逻辑。「约行数」是行号范围的长度，含空行和注释。

| 功能 | 行号 | 约行数 | 用到的接口、库和命令 |
|---|---|---|---|
| 元数据管理 | 类型 33-55；路径和读写 57-70；镜像表 104-107；目录大小 108-119；任务表 630-632；构建缓存 1145、1243；镜像仓库列表 164-169、278-284 | 70 | `fs`、`path`、`crypto`（107：镜像编号是随机串）；三个 JSON 文件 `meta/images.json`、`meta/jobs.json`、`meta/build-cache.json` |
| 从镜像仓库拉取 | `ociGet`、`ociToken`、`fetchToFile` 333-382；`huePull` 472-559 | 138 | 全局的 `fetch`；`crypto`（366）；`fs` 的流（367-379）；`fetchVerified`（511、523；`src/main/hue-pull-check.ts:22`）；本表的「从本地归档导入」里的解包 |
| 从通用制品仓拉取 | `huePullGeneric` 387-451 | 65 | 全局的 `fetch`；`os.release`（409）；`fetchToFile`（424）；`crypto`（428）；本地归档导入（435） |
| 从网址下载 | `huePullUrl` 456-469 | 14 | `fetchToFile`（462）；本地归档导入（465） |
| 从本地归档导入 | `applyLayer` 121-152；`hueImport` 560-623 | 96 | 系统的 `tar`（125、128、569）；`fs`（609：整层读进内存）；`crypto`（610）；`shell`（78-92，经系统的 shell 运行命令，71-76） |
| 构建镜像 | `parseHuefile`、`splitStep`、`hueBuild` 1112-1336；`hueBasePython` 1362-1414 | 278 | `hue-init`（1206）；系统的 `cp`、`find`、`xargs`、`md5sum`、`ln`、`chmod`（1159、1184、1223、1393-1400）；`crypto`（1162）；`fs` 的符号链接操作（1245-1330）；镜像表 |
| 运行一次性任务 | `buildEnv` 689-736；`HueRunOpts` 738-748；`hueRun`、`hueRunGo` 750-850；任务表和临时目录 627-687；`hueKillJob` 1102-1110 | 230 | `child_process.spawn`（807，在新进程组里启动）；`hue-init`（762）；`process.kill`（844，结束进程组）；`fs`（771、822）；`setTimeout`（843-846）；输出经 `send` 交给页面（817-830） |
| 打开终端会话 | `hueShellEnv` 852-928；会话登记 931-979；进程树和资源统计 981-1100 | 246 | `hue-init`（855、927）；`fs`（886-926，写帮助文件）；`/proc`（990-1031）；`process.kill`（1060）；页面事件 `send`（93-96）。启动在 `src/main/index.ts:218-249`，由 node-pty 完成（244） |
| 删除镜像 | `hue:rm-image` 1567-1575 | 9 | 镜像表；`shell` 的 `rm -rf`（1573） |
| 回收不再使用的层 | `hueGc` 1338-1360 | 23 | 镜像表（1342-1344）；`dirSize`；`shell` 的 `rm -rf`（1353）；进度行 `prog` |
| 导出归档 | `hueExport` 299-331 | 33 | 系统的 `tar`（313、323） |
| 电脑与设备之间的文件传输服务 | 171-275 | 105 | `http.createServer`（215），在所有网络接口上监听（252）；`os.networkInterfaces`（178）；`fs` 的流 |
| 镜像仓库地址的设置和测试 | 277-298 | 22 | `fs`；全局的 `fetch`（291）；`registryBase`（286-288；`src/main/hue-pull-check.ts:66`） |
| 选择文件 | `huePickTar`、`huePickFile` 1417-1436 | 20 | Electron 的 `dialog.showOpenDialog`（1426） |
| 提取 `hue-init` | 1438-1478（`extractSignedBinaries` 1442-1478） | 41 | `__dirname`（1444）；`fs`（1470-1471）；`crypto` 的 md5（1465） |
| 初始化和进程间通道 | `hueInit` 1480-1598 | 119 | Electron 的 `ipcMain.handle`（1518-1597，27 个通道）；`require('node-pty')`（1492）；`execSync`（1504-1505，迁移旧位置）；`orphanSweep`（1512） |

合计：与持续集成流程第 4.2 节的四个操作直接相关的部分（拉取、下载、导入、解包、运行、删除、回收、元数据）约 650 行；只给 PolarisTerm 自己的界面用的部分（构建、终端会话、导出、传输服务、仓库地址设置、选择文件）约 600 行；宿主事务（提取 `hue-init`、初始化和进程间通道）约 160 行；其余是文件头、导入和辅助函数。

Electron 的接口只出现在四处：向页面发事件的 `webContents.send`（93-96）、进程间通道 `ipcMain.handle`（1518-1597）、文件选择对话框 `dialog.showOpenDialog`（1426）、用 `__dirname` 找安装包里的文件（702、1444）。另外 `src/main/index.ts` 用 `app.getPath('userData')` 决定存放位置（1577），用 node-pty 启动终端会话（244）。拉取、导入、解包、回收、删除这些函数不调用 Electron 的接口，只经 `prog` 和 `send` 报告进度（98-100、93-96）。

用到的 Node 标准库和全局函数：`fs`、`path`、`crypto`（`randomBytes` 107、957；`createHash` 366、428、610、1162、1465）、`child_process`（`spawn` 83、807、1206；`execSync` 1505）、`http`（215）、`os`（178、409）、全局的 `fetch`、`process.kill`（632、844、1060、1104-1105）、`process.platform`（72-73、763）、`process.env`（788、870、1197）。

解包、复制、删除、改权限没有用 Node 实现，而是经 `shell` 函数交给系统的 shell 执行（鸿蒙上是 `/system/bin/sh -c`，71-92），用到 `tar`、`rm`、`cp`、`chmod`、`mkdir`、`ln`、`find`、`xargs`、`md5sum`、`head`、`ls`。现在的引擎因此依赖设备上这些系统命令的行为；这对方案 B 有影响（第 8.4 节）。

### 8.2 与接口契约的对应

持续集成流程第 4.2 节的四个操作，与上表功能的对应和差别如下。行号同 8.1 节，指 `polaristerm src/main/hue.ts`。

| 契约的操作 | 现在承担这个功能的部分 | 现在的行为与契约的差别 |
|---|---|---|
| 部署 | 四种来源：333-382、387-451、456-469、472-559、560-623；解包 121-152；镜像表 104-107 | 没有环境描述：镜像按名字和标签登记在 `meta/images.json`，编号是随机串（105、107、545）。摘要核对因来源而异：从镜像仓库按标签取回的清单没有摘要可比，清单列表里选出的清单、config 数据块和各层的数据块按摘要核对（508、511、523、541）；通用制品仓的条目有 `sha256` 才在下载之后比较（427-433）；从网址下载的归档不核对（461-462）。没有计算镜像目录内容的摘要，没有部署记录，没有去掉镜像目录的写权限，元数据里不记录 `hue-init` 的版本（33-44） |
| 查询 | `hue:images`（1520-1526，带 `hasSh`）、`hue:env-check`（1529-1533）、`hue:info`（1519） | 只读元数据、检查几个路径在不在；不核对 `hue-init` 的 SHA-256，不重新计算目录内容的摘要，输出不是契约里的部署记录 |
| 运行 | `hueRun`、`hueRunGo`（750-850），`buildEnv`（689-736），临时目录的选择（637-662） | 作业目录由引擎建在应用数据目录的 `hue/tmp/<任务编号>`（769-771），契约里由调用方给出；输出转给页面并写进任务目录的 `hue.log`（817-830），契约里原样接给调用方、不写日志；超时最长 30 分钟（843-846），契约的运行操作不设超时；没有结果文件，也没有契约的退出码；`hue-init` 不存在时任务不运行并给出原因（762-768），与契约退出码 6 的意思相近 |
| 清理 | `hueGc`（1338-1360）、`hue:rm-image`（1567-1575）、任务结束时删除任务目录（839-840）、`hueKillJob` 和 `hue:rm-job`（1102-1110、1578）、启动时清理孤儿任务（665-687） | 回收只删除没有任何镜像引用的目录和数据块，没有按天数清理临时文件；结果只有进度行，没有「删掉了什么、没删掉什么」的结构化输出；没有「正在使用」的锁，现在只有主进程一个写者 |

持续集成流程第 8 节第 8 项写的是：通用制品仓和网址两种来源传给下载函数的摘要是空串，下载这一步会失败。按提交 `ca81710` 的代码，下载函数只在给了摘要时才比较（361、378），这两种来源调用它时没有给摘要（424、462），所以下载不会失败，而是在下载这一步不核对；通用制品仓的条目另有 `sha256` 时在下载之后比较（427-433）。这是读代码的结论，没有运行验证。

PolarisTerm 自己的界面用到、契约里没有的功能：

| 功能 | 行号 | 与四个操作的关系 |
|---|---|---|
| 构建镜像；用已安装的 Python 运行时生成镜像 | 1112-1336；1362-1414 | `FROM` 读已有镜像的目录（1178-1185），`RUN` 用 `hue-init` 在正在构建的目录里执行命令（1206）。与部署共用解包，但产物是一个新的、可写的目录 |
| 终端会话；会话登记、进程树和资源统计 | 852-1100 | 需要镜像目录、shell 和环境变量，这些都在部署记录里；启动由 node-pty 完成（`src/main/index.ts:244`），不经引擎的运行操作 |
| 导出、文件传输服务、镜像仓库地址设置、选择文件 | 171-331、1417-1436 | 与四个操作无关 |
| 任务列表、任务日志、结束任务 | 1102-1110、1534、1577-1579 | 一次性任务的附属功能；契约的运行操作不保存任务 |

这些功能怎样安排，有三种做法；选哪一种要随形态一起定（8.9 节第 6 项）：

1. 留在 PolarisTerm 的主进程。方案 A 和 C 下引擎本来就在主进程里，这些功能照旧。方案 B 下主进程继续用 TypeScript 实现它们，只把四个操作交给引擎程序；代价是解包和镜像目录有两处写法（构建在主进程，部署在引擎程序），构建出的镜像要另外交给引擎程序登记，才能在持续集成里使用。
2. 也交给引擎程序。引擎程序增加构建、导出等子命令；代价是方案 B 的工作量大约增加一半（构建和导出约 310 行要改用原生语言重写）。
3. 构建留在主进程，与镜像目录有关的步骤经引擎完成：基础镜像取自引擎的部署记录，构建产物经「从本地归档导入」进入引擎的存放处。代价是导入操作要多一个登记构建产物的用法，契约要多一项。

终端会话在三种做法下都留在 PolarisTerm：它从查询操作的输出里取镜像目录、shell 和环境变量，引擎不需要为它增加功能。

### 8.3 候选的分层方案

下文的方案 A、B、C 沿用持续集成流程 5.2.4 节的编号，与第 8 节开头表格的方案编号不是一组：开头表格的方案 B（做成代码库）对应下文的 C，开头表格的方案 C（独立的命令行程序）对应下文的 B，开头表格的方案 A（保持现状）是下文的 A 和 C 都不做的情形。开头表格写于 2026-12-29，那时还没有「Runner 要使用引擎」这项要求；下文按这项要求重新比较。

三个方案都要遵守持续集成流程 2.3 节的第 4 条原则（契约与引擎的形态无关）。所以先把引擎分成几层，再看每个方案把各层放在哪里。第 5.5 节列出的兼容部分在三个方案下都不变。

| 层 | 做什么 | 对应现在的代码（`polaristerm src/main/hue.ts`） |
|---|---|---|
| 来源层 | 四种来源各一个取法，输出核对过摘要的归档或数据块 | 333-382、387-559、560-623 |
| 内容层 | 存放处：`blobs/` 按内容存归档，`roots/` 按镜像摘要存解包后的目录；解包（含删除标记）；计算目录内容的摘要；去掉写权限 | `applyLayer`（121-152）、`ensureDirs`（61-63） |
| 记录层 | 部署记录（`deployments/<环境编号>`），以及它与 PolarisTerm 现有镜像表的关系 | 镜像表（104-107） |
| 操作层 | 部署、查询、运行、清理：输入、输出、退出码、幂等性、锁 | `hueRunGo` 里启动之前的部分（762-807）、`hueGc`、`hue:rm-image` |
| 调用层 | 给 Runner 的入口；给 PolarisTerm 界面的入口 | `ipcMain.handle` 的通道（1518-1593） |
| 宿主事务 | 取用 `hue-init` 和引擎程序，核对 SHA-256，把位置告诉 Runner；界面 | `extractSignedBinaries`（1438-1478）、`hueInit`（1480-1598）；`src/main/runner-host.ts` |

| 层 | A：留在主进程，加本地接口 | B：独立的程序 | C：代码库，Runner 经本地接口 |
|---|---|---|---|
| 来源层、内容层、记录层、操作层 | PolarisTerm 主进程（TypeScript） | 本仓库的引擎程序（原生语言） | 本仓库的包（TypeScript），运行在 PolarisTerm 主进程 |
| 给 Runner 的入口 | 主进程的本地接口 | 命令行：每次操作启动一个进程 | 主进程的本地接口 |
| 给界面的入口 | 主进程里的函数调用 | 主进程作为命令行的调用方 | 主进程里的函数调用 |
| 宿主事务 | PolarisTerm | PolarisTerm（安装包多一个程序） | PolarisTerm |
| Runner 能不能脱离 PolarisTerm 使用引擎 | 不能 | 能 | 不能 |
| 存放处同时有几个写者 | 一个（主进程） | 两个以上（引擎程序的每个进程各是一个），要有锁 | 一个 |

**A. 引擎留在主进程，增加供 Runner 使用的本地接口**

- 做法：按 8.2 节的差别改造主进程里的引擎，使它实现四个操作；主进程增加一个给 Runner 的入口。入口的传输方式有三种候选，都没有在设备上验证过用于这个目的：
  1. 回环地址上的 HTTP 接口。先例：远程访问服务可以只监听回环网络接口（`polaristerm docs/security.zh-CN.md:88`）；主进程用 `http.createServer` 提供传输服务（`src/main/hue.ts:215-252`）。本机的任何进程都能连接，所以要验证调用方：主进程生成一次性令牌，启动 Runner 时交给它，Runner 每次请求都带上。
  2. 启动 Runner 时把一对套接字的一端作为文件描述符交给它。先例：身份通道就是这样把 3 号描述符交给 Runner 的（`polaristerm src/main/runner-host.ts:1105-1113`；`docs/architecture.zh-CN.md:126`、`:129`；ohpcd-runner `docs/architecture.zh-CN.md:167`）。套接字只有这个子进程持有，不需要另外验证；Runner 要增加一个参数和一种通道，描述符编号也不能再用 3。
  3. 存放处里的套接字文件。鸿蒙的应用数据目录里能不能创建套接字文件、Runner 能不能连接，没有核实。
- 前置条件：总架构师认可持续集成流程第 4 节的契约；Runner 一侧定下接入的位置（持续集成流程 5.2.2 节）；PolarisTerm 一侧同意在主进程增加入口，并选定传输方式。
- 风险：主进程退出时入口不可用（Runner 也是主进程启动的，实际使用中两者同时存在）；主进程保管着 Runner 的登记身份（`polaristerm docs/architecture.zh-CN.md:121`），入口越多，主进程暴露的面越大；引擎逻辑继续在 PolarisTerm 的仓库里，本仓库的测试覆盖不到；Runner 不能脱离 PolarisTerm 使用引擎。
- 对现有安全措施的影响：新增一个本机入口，要设计验证方式；现有的 `ipcMain.handle` 通道不变。

**B. 引擎做成独立的程序，PolarisTerm 和 Runner 都调用它**

- 做法：在本仓库实现一个带子命令的程序（部署、查询、运行、清理），像 `hue-init` 一样构建、签名，按「版本 + SHA-256」取用（需求文档 REQ-10、REQ-14）。PolarisTerm 和 Runner 都把它作为子进程启动，读它的标准输出。主进程启动原生的程序是这个平台上的现有做法：主进程启动 `hue-init`（`polaristerm src/main/hue.ts:807`）和内嵌的 Runner（`src/main/runner-host.ts:703`、`:1105-1113`）；「应用不能把 Node.js 程序作为子进程启动」（`docs/known-limitations.zh-CN.md:63`）限制的是 Node 程序，不包括原生的可执行文件。程序放在安装包的哪里有两个先例：内嵌的 Runner 放在 `libs/arm64-v8a/` 下，并在模块声明里登记（`tools/embed-runner.js:16-18`、`:235-238`）；`hue-init` 放在资源目录里，应用启动时复制到用户主目录下再执行（`src/main/hue.ts:1438-1478`）。
- 前置条件：需求文档 8.1 节选定「迁入并做成独立的引擎程序」；实现语言定下来（8.4 节）；构建、签名和发布有安排（需求文档 8.3、8.11、8.12 节）；Runner 一侧定下接入的位置；PolarisTerm 一侧同意把主进程里的实现换成调用方，并定下界面功能怎样安排（8.2 节）。
- 风险：开发量最大；原生实现在这个平台上有若干项没有验证（8.4 节）；PolarisTerm 替换主进程里的实现期间，新旧两种实现并存；两个调用方同时写存放处，要实现锁；发布流程和取用记录多一项产物，安装包变大。
- 对现有安全措施的影响：引擎以启动它的用户的权限运行，与现在相同；程序带代码签名，调用方可以核对它的 SHA-256；Runner 直接启动它，不经过主进程。

**C. 引擎的核心做成代码库，由 PolarisTerm 引用，Runner 仍经本地接口调用**

- 做法：把来源层到操作层做成 TypeScript 的包，放在本仓库；PolarisTerm 的主进程引用这个包，`hue.ts` 只保留界面适配和给 Runner 的入口；Runner 的调用方式与 A 相同。
- 前置条件：需求文档 8.1 节选定「迁入并做成代码库」，或者虽然没有选定、总架构师同意先按这个办法把核心抽出来；PolarisTerm 一侧定下怎样引用这个包（现在两个仓库之间只按「版本 + SHA-256」传二进制文件，`polaristerm deps/hue.json:8-26`；传源码包或经包管理器引用没有先例）；本仓库的持续集成要增加 Node 的构建和测试。
- 风险：入口和验证的问题与 A 相同；Runner 不能脱离 PolarisTerm 使用引擎；拆分期间行为可能变化，而 `hue.ts` 现在没有单元测试，要先留下基线；包的版本与 PolarisTerm 的版本要对应。
- 对现有安全措施的影响：与 A 相同。

### 8.4 方案 B 的实现语言

只有方案 B 需要定实现语言。`hue-init` 在三个方案下都不变（只增加持续集成流程 4.3 节建议的 `--version`），所以用 Go 实现引擎时，仓库里会同时有 C 写的 `hue-init` 和 Go 写的引擎。

| 事项 | C | Go |
|---|---|---|
| 已有的先例 | `hue-init` 用 DevEco Studio 自带的 OpenHarmony SDK 交叉编译，C 库是 musl（`scripts/build.sh:64-106`、`:200`、`:275`）；产物 27,072 字节，只依赖 `libc.so`（第 2.8 节；`polaristerm deps/hue.json:14`） | ohpcd-runner 只用 Go 的标准库（ohpcd-runner `scripts/build.sh:2`；`docs/architecture.zh-CN.md:11`），以 `GOOS=linux GOARCH=arm64 -tags ohos`、`CGO_ENABLED=0` 构建（`scripts/build.sh:22`、`:54`；`docs/architecture.zh-CN.md:222`）；安装包里的程序 9,502,880 字节（`polaristerm deps/runner.json:12`） |
| 签名 | 构建脚本的 `--sign`，用 DevEco Studio 的 `binary-sign-tool`，不传权限文件（`docs/build.zh-CN.md:66`） | `scripts/sign-ohos.sh` 用同一个工具，另外写入权限节，其中声明了联网权限（ohpcd-runner `scripts/sign-ohos.sh:2`、`:18`；`scripts/ohos-perm.json:1-5`） |
| 在这个平台上核对过的行为 | PolarisTerm 在设备上使用 `hue-init`，代码注释里记有真机实测的结果（`polaristerm src/main/hue.ts:28-29`、`:739-741`）；本仓库的记录里没有跟踪部分在目标平台上运行的结果（`docs/ci-gap.zh-CN.md` 第 2 节 G-10） | Runner 在鸿蒙电脑上核对过登记、领取作业、经 GitHub 接口检出源码包、编译并运行 C++ 程序、上报步骤状态和日志（ohpcd-runner `docs/architecture.zh-CN.md:252`）。检出源码包就是在设备上经 HTTPS 下载，再用 `archive/tar` 和 `compress/gzip` 解包、写出目录（`internal/executor/ciactions_archive.go:8-9`、`:77`） |
| 引擎需要、语言自带的 | 只有 C 库。HTTP、TLS、JSON、SHA-256、tar 的读取都要自己写或引入第三方代码；本仓库现在没有这些代码 | 标准库都有：`net/http`、`crypto/tls`、`crypto/sha256`、`encoding/json`、`archive/tar`、`compress/gzip`、`os/exec`。Runner 的非测试代码已经在用其中的 HTTP、TLS 和 SHA-256（`pkg/protocol/client.go:10-11`、`:19`；`internal/task/fetch.go:9`、`:14`） |
| 构建和持续集成 | 与 `hue-init` 相同：需要 DevEco Studio 的 SDK，本仓库的持续集成不能编译（`.github/workflows/ci.yml:17-19`）；宿主侧只能做语法检查和单元测试 | 交叉编译不需要 DevEco Studio，只有签名需要；托管运行机上有没有 Go 1.27（ohpcd-runner `go.mod:3`）没有核对 |
| 产物的大小 | 与 `hue-init` 同一量级，除非引入 TLS 库 | 与 Runner 同一量级（约 10 MB） |

没有验证的事项，按语言分列（持续集成流程第 8 节第 14 项是其中 Go 的第一项）：

两种语言都有的：

1. 解包镜像层。现在由系统的 `tar` 完成（`polaristerm src/main/hue.ts:128`）。镜像层要保留权限位、符号链接和硬链接，并处理删除标记。Runner 的解包把权限统一成 0644 或 0755，拒绝硬链接和设备文件（ohpcd-runner `internal/executor/ciactions_archive.go:38`），不能直接照搬。自己写的解包在这个平台上得到的结果是否与 `tar` 相同，没有验证。
2. 去掉写权限。镜像目录在应用数据目录下，那里的文件系统是否按预期响应去掉写权限的操作，没有验证；这一项与语言无关，三个方案都需要。
3. 设备文件。镜像里的设备文件要以应用的权限创建，现在经 `tar` 解包时怎样处理，没有核对。

C 有的：

4. 目标平台上可用的 HTTP 和 TLS 库（第 10 节第 9 条）。一个减少依赖的做法是引擎程序不联网，下载由调用方完成并核对摘要，引擎只处理本地归档；代价是契约里镜像仓库、通用制品仓、网址三种来源要由 PolarisTerm 和 Runner 各自实现，或者契约只保留本地归档一种来源。
5. JSON 和 SHA-256 的实现从哪里来；在 musl 上的构建和签名要多一项产物。

Go 有的：

6. 用 `archive/tar` 解包镜像层并保留权限位和链接（持续集成流程第 8 节第 14 项）。
7. 带权限节的程序从哪里能启动。Runner 是从安装包的 `libs/` 下启动的，`hue-init` 是从用户主目录启动的，两者都没有与对方情形组合的先例。
8. 根证书。Runner 有报告根证书来源的自检（ohpcd-runner `docs/deployment.zh-CN.md:276-283`）；引擎访问镜像仓库时读到的是不是同一批根证书，没有核对。
9. 进程组、结束进程组、等待 `hue-init` 退出并取回退出码。Runner 的做法可以参照（ohpcd-runner `internal/isolation/workspace.go:281-285`），引擎里没有验证。
10. 每次操作都要启动一个 Go 程序，在设备上要多久，没有测量。

### 8.5 每个方案的工作量

大小的口径：**小**，一个仓库，改动不超过约 300 行，不新建模块；**中**，一个仓库，新建一到两个模块，或者改动约 300 到 1,500 行；**大**，新建程序或重写现有的实现（超过约 1,500 行），或者要改构建、签名、发布的流程，或者要改两个以上仓库的核心路径。估计的依据是现有代码的行数、要新建的模块数和同类模块的规模，不是实测。

**方案 A**

| 步骤 | 仓库 | 做什么 | 大小 | 依据 |
|---|---|---|---|---|
| A-1 | PolarisTerm | 拆分 `hue.ts`：把界面事件从引擎函数里分离，不改行为 | 中 | 约 650 行引擎函数里散布着 `prog`、`send` 的调用（`polaristerm src/main/hue.ts:93-100`）；没有单元测试作基线，要先补 |
| A-2 | PolarisTerm | 按契约改造引擎：环境描述的校验、摘要必填、目录内容的摘要、去掉写权限、部署记录、退出码和 JSON 输出、运行操作的锁 | 大 | 新建 5 个左右的模块，估计 800 到 1,200 行；契约要求的能力里，现在已经有的只有拉取时的摘要核对和解包 |
| A-3 | PolarisTerm | 给 Runner 的本地接口：传输方式、调用方的验证、四个操作的路由 | 中到大 | 新建 1 到 2 个模块，估计 300 到 600 行；可以参照身份通道（`polaristerm src/main/runner-channel.ts`，126 行） |
| A-4 | PolarisTerm | 启动 Runner 时把引擎的调用方式，以及 `hue-init` 的位置和 SHA-256 交给它 | 小 | 改启动参数（`polaristerm src/main/runner-host.ts:341-342`、`:1105-1113`） |
| A-5 | Runner | 本地接口的调用方：部署、查询 | 中 | 新建 1 个包，估计 300 到 500 行；身份通道在 Runner 一侧是 `internal/identchan/`（7 个文件，约 1,300 行，含测试） |
| A-6 | 本仓库 | 目录内容摘要的测试向量和四个操作的一致性用例（8.7 节第 2、3 项） | 中 | 新增测试数据和脚本 |
| A-7 | 本仓库 | `hue-init --version` | 小 | `runtime/hue_init.c` 改一处，文档同步 |

**方案 B**

| 步骤 | 仓库 | 做什么 | 大小 | 依据 |
|---|---|---|---|---|
| B-1 | 本仓库 | 引擎程序：来源层、内容层、记录层、操作层、命令行 | 大 | 用 Go 估计 2,000 到 3,000 行，用 C 估计 4,000 行以上（8.4 节）；现有 TypeScript 实现里对应的约 650 行，但解包、下载、JSON、摘要都靠系统命令和标准库 |
| B-2 | 本仓库 | 构建、签名、发布流程增加一项产物；持续集成增加引擎的编译和测试 | 中 | `scripts/build.sh`、`docs/release.zh-CN.md`、`.github/workflows/ci.yml` 都要改 |
| B-3 | PolarisTerm | 安装包多嵌入一个程序；取用记录和取用脚本多一项 | 中 | `deps/hue.json`、`tools/stage-hue.ps1`；嵌入方式参照内嵌 Runner 或 `hue-init` 的做法 |
| B-4 | PolarisTerm | 主进程改为调用引擎程序完成四个操作；界面不变 | 大 | `hue.ts` 里对应的约 650 行换成调用方；构建、导出等功能按 8.2 节的安排处理 |
| B-5 | Runner | 核对引擎程序的 SHA-256，按操作启动它，解析输出 | 中 | 新建 1 个包，估计 200 到 400 行；每次操作是一个进程，不需要常驻的连接 |
| B-6 | 本仓库 | 一致性用例 | 中 | 同 A-6 |

**方案 C**

| 步骤 | 仓库 | 做什么 | 大小 | 依据 |
|---|---|---|---|---|
| C-1 | 本仓库 | TypeScript 包：来源层到操作层，以及按契约的改造 | 大 | 工作量与 A-1、A-2 相同，改在本仓库做；本仓库要增加 Node 的构建和测试 |
| C-2 | 本仓库 | 包的打包和取用方式 | 中 | 没有先例（8.3 节 C 的前置条件） |
| C-3 | PolarisTerm | 引用这个包；`hue.ts` 只保留界面适配 | 大 | 与 A-1 相同的拆分，加上引用方式的改动 |
| C-4 | PolarisTerm | 给 Runner 的本地接口 | 中到大 | 同 A-3 |
| C-5 | Runner | 本地接口的调用方 | 中 | 同 A-5 |

**汇总**

| 方案 | 本仓库 | PolarisTerm | Runner | 让持续集成流程跑通之前必须完成的步骤 |
|---|---|---|---|---|
| A | 中 | 大 | 中 | A-1 到 A-5 |
| B | 大 | 中到大 | 中 | B-1、B-2、B-3、B-5；B-4 可以放到流程跑通之后 |
| C | 大 | 大 | 中 | C-1 到 C-5 |

三个方案里，Runner 一侧的工作量都只算调用引擎的那一部分。Runner 在执行路径里接入的位置还没有定（持续集成流程 5.2.2 节），那部分的工作量不在上表里。

方案 B 下 B-4 可以放到后面的前提是：流程跑通之前，PolarisTerm 只需要把引擎程序装进安装包并交给 Runner（B-3），它自己的界面继续用主进程里的旧实现。并存期间两种实现怎样互不干扰（各用一个存放处，或者新引擎不动不属于它的目录），要在 B 的设计里定。

### 8.6 迁移的步骤和先后

**无论最后选哪个方案都要先做的。** 契约定稿；目录内容摘要的算法和测试向量；四个操作的一致性用例；部署记录的格式；存放处的目录划分；`hue-init --version`。这些就是 8.7 节的第 1 到 5 项。

**先做 A 让流程跑通、以后再做 B，是可行的。** 两者实现的是同一份契约。Runner 在执行路径里的位置不随形态变：作业的第一步之前部署，步骤经 `hue-init` 直接启动，作业结束后由 Runner 删除任务目录。PolarisTerm 的界面不变。从 A 换到 B 时要换掉的是 A-2（契约新增部分的 TypeScript 实现）、A-3（本地接口）和 A-5（Runner 的接口调用方）；保留的是契约、用例、记录格式、Runner 的接入位置，以及 PolarisTerm 把引擎和 `hue-init` 交给 Runner 的做法（交给 Runner 的内容从「入口的地址和令牌」换成「程序的路径和 SHA-256」，形式相近）。

**会让前期工作作废的地方，以及做 A 时怎样避免：**

| 会作废的地方 | 做 A 时怎样避免 |
|---|---|
| 部署记录和存放处如果按主进程的习惯设计（例如并进 `meta/images.json`、按标签登记），B 的引擎程序用不上，设备上已有的状态要迁移 | A 从一开始就按契约的布局写 `deployments/<环境编号>`，镜像目录按镜像摘要命名 |
| 目录内容的摘要如果用了 JavaScript 特有的行为（排序规则、权限位的格式），B 的实现算出的值会不同，升级后已有的部署会被判为「复核不通过」 | 算法在本仓库用测试向量固定，两种实现都要通过同一组向量 |
| A 里的运行操作如果由主进程实现并让 Runner 使用，换到 B 时输出转发、进程组和结果文件都要重写 | Runner 按持续集成流程 3.5 节的建议直接启动 `hue-init`，运行操作不放在 A 的必经路径上 |
| A 里如果 PolarisTerm 的界面继续绕过四个操作、直接改存放处，换到 B 时界面也要改为经引擎程序，否则同一个存放处有两个写者 | A 里界面的导入、删除、回收也经四个操作完成，只是不经过本地接口 |
| 构建功能按标签查镜像表、得到随机编号的目录（`polaristerm src/main/hue.ts:1178-1185`），B 的引擎程序里没有这张表 | 按 8.2 节的第 3 种做法，构建经部署记录取基础镜像；或者在 B 里保留镜像表作为界面的索引 |

**先做 C 再做 B 不划算。** C 的 TypeScript 核心在 B 里要整体换成原生语言，只有拆分时补的测试和契约文档能留下。如果最终可能选 B，C 不是通往 B 的路径。

三条路径的比较（选哪一条是 8.9 节第 3 项）：

| 路径 | 顺序 | 持续集成流程什么时候能跑通 | 作废的风险 |
|---|---|---|---|
| 一：先 A，再按决定做 B | 现在：8.7 节的事；然后 A；需求文档 8.1 节如果选了 B，再做 B | A 完成之后 | 按上表的约束做，只有 A-2、A-3、A-5 在做 B 时换掉 |
| 二：直接做 B | 现在：8.7 节的事和 8.4 节的验证；然后 B | B 的部署和查询两个操作可用、Runner 的调用方完成之后 | 引擎的实现不作废；但要先等形态的决定和语言的验证，流程开始得最晚 |
| 三：先 C | 只在需求文档 8.1 节的决定倾向代码库时合适 | C 完成之后 | 之后改做 B 时，C-1 的核心整体换掉 |

### 8.7 现在就能开始的部分

以下各事不等需求文档 8.1 节的决定。[现状盘点与差距清单](ci-gap.zh-CN.md)3.1 节的 N-1 到 N-5 不在这里重复。

| 编号 | 做什么 | 放在哪里 | 前置条件 | 大小 |
|---|---|---|---|---|
| 1 | 契约定稿：环境描述的字段、四个操作的输入输出和退出码、存放处的划分（持续集成流程 4.1、4.2 节） | `docs/ci-flow.*.md` | 本线评审 | 小 |
| 2 | 目录内容摘要的算法：写明排序按字节的顺序、权限位的格式、符号链接的写法，并给出一组测试向量（一组文件和期望的摘要） | 本仓库的测试数据；参考实现可以写成 Python 脚本，与扫描脚本同一个运行环境 | 由实现这个算法的一方复核（持续集成流程 4.4 节） | 中 |
| 3 | 四个操作的一致性用例：每个操作的输入、期望的退出码和输出里必须有的字段，写成数据文件；任何实现都可以用一个小的驱动程序运行它（方案 A 的接口和方案 B 的命令行各写一个驱动） | `tests/` | 第 1 项 | 中 |
| 4 | `hue-init --version`：打印运行时的版本和接口的版本，以 0 退出（持续集成流程 4.3 节） | `runtime/hue_init.c`；第 2.4 节、需求文档 A-05 | 走运行时的改动流程（REQ-16：更新文档，提前告知 PolarisTerm）；先核对与修复方案的改动不冲突 | 小 |
| 5 | 部署记录的格式（`hue.deployment/1`）与 PolarisTerm 现有镜像表字段的对照表 | 本仓库的文档 | 无 | 小 |
| 6 | 8.4 节第 1 到 3 项和第 6、7 项的验证：用自己的代码解包一个镜像层、去掉写权限、带权限节的程序从哪里能启动 | 设备上的试验，不改入库的程序 | 一台鸿蒙电脑和签名材料（需求文档 8.11、8.12 节）；或者并入本线真机测试的安排 | 中 |

第 2、3 项是先做 A 以后再做 B 时保值的主要部分：它们把「实现必须算出什么、答出什么」固定在本仓库里，与实现的语言无关。

### 8.8 风险和没有核实的事项

风险：

1. **没有行为的基线。** `hue.ts` 的引擎函数没有单元测试（8.1 节）；拆分、改造或重写时，行为变化只能靠真机核对发现。
2. **同一个存放处有多个写者。** 方案 B 下，Runner 的几个作业和 PolarisTerm 可能同时使用存放处，要实现锁。方案 A 和 C 下虽然只有主进程一个写者，但 Runner 直接启动的 `hue-init` 进程在读镜像目录时，清理操作可能删掉正在使用的镜像和归档（持续集成流程 4.2.4 节已经指出）。
3. **现有行为与契约的差别较大**（8.2 节）。摘要必填之后，PolarisTerm 现在的按标签拉取、没有摘要的制品仓拉取和网址下载，在契约的路径上都不可用；界面的这些功能要么保留原来的路径，要么改为要求摘要。
4. **并存与升级。** 先做 A 再做 B 时，设备上已有的部署记录要能被 B 的引擎程序沿用；方案 B 下新旧两种实现并存时，存放处要互不干扰（8.5 节）。
5. **三个仓库的版本要配合。** Runner 的调用方、PolarisTerm 交接引擎的方式、引擎的版本三者要对应；按「版本 + SHA-256」取用可以发现不匹配，但任何一方单独升级都会让流程走不通，直到另外两方跟上。
6. **平台上的限制没有验证**（8.4 节）。其中「去掉写权限」一项与语言和形态无关，它不成立时，「可以复现」的目标就缺少一个检查办法。

没有核实的事项：

1. 本文只读了代码和文档，没有构建，也没有在设备上运行。行号对应 PolarisTerm `ca81710` 和 ohpcd-runner `e08e537`；核对期间 PolarisTerm 的提交从 `055a73d` 前进到了 `ca81710`，本文按后者。
2. 工作量是按行数和模块数做的估计，没有实测。
3. 方案 A 的三种传输方式用于这个目的是否可行。回环地址上的 HTTP 服务和套接字对各有先例，但用途不同；套接字文件没有先例。
4. 8.4 节列出的各项。
5. 方案 C 下 PolarisTerm 怎样引用一个 TypeScript 包；托管运行机上有没有 Node 和 Go 1.27。
6. 引擎程序需要联网时，签名时的权限节怎样写才不超出宿主应用包已申请的权限（ohpcd-runner `scripts/sign-ohos.sh:18`）；PolarisTerm 的模块声明里申请了哪些权限，本文没有核对。
7. 设备能不能访问镜像仓库和通用制品仓（持续集成流程第 8 节已经列出）。

### 8.9 需要决定的事项

本文只为需求文档 8.1 节（第 9.4 节是它在本文里的对应项）提供比较，不改变那一项的内容。与它有关、需要决定的事：

| 编号 | 要决定的事 | 谁决定 | 本文的输入 |
|---|---|---|---|
| 1 | 引擎逻辑迁不迁入本仓库，做成什么形态（需求文档 8.1 节，待决事项 D1） | 老板；总架构师给分层方面的意见 | 8.3 节的比较，8.5 节的工作量 |
| 2 | 如果选 B：实现语言；引擎程序只做四个操作，还是也做构建和导出；程序放在安装包的哪里 | 总架构师牵头，本线实施之前定 | 8.4 节；8.2 节的三种做法；8.3 节 B 的两个先例 |
| 3 | 先做 A 让流程跑通、以后再做 B，还是直接做 B；做不做 C | 老板（成本和方向），项目经理（排期） | 8.6 节的三条路径和保值的部分 |
| 4 | 方案 A 或 C 下，本地接口的传输方式和调用方的验证 | PolarisTerm 线和 Runner 线一起定；本线提供契约 | 8.3 节 A 的三种候选 |
| 5 | 方案 C 下，包怎样交给 PolarisTerm 引用 | PolarisTerm 线 | 8.3 节 C 的前置条件 |
| 6 | PolarisTerm 界面的构建、导出等功能怎样安排 | 随第 1 项一起定；PolarisTerm 线实施 | 8.2 节的三种做法 |
| 7 | 8.7 节的第 2 到 6 项做不做、由谁做、什么时候做 | 项目经理 | 8.7 节 |

## 9. 需要老板或总架构师决定的事项

### 9.1 HUE 要不要成为安全边界

- **背景。** HUE 现在不是安全边界：程序以应用自己的权限运行（`polaristerm/docs/security.zh-CN.md:108`），若干系统目录和真实主目录按原路径访问（第 7.3 节）。镜像规范里却写着「屏蔽」「拒写」这类隔离用语（`docs/image-spec.zh-CN.md:92`、`148`），读者会以为有隔离。
- **选项。** （1）明确不作为安全边界：文档如实说明边界，规范里的隔离用语改成对现状的描述。（2）作为安全边界：需要补齐路径规范化、符号链接处理、全部带路径的系统调用和拒绝名单，并给出威胁模型和测试；靠 ptrace 改写路径的做法有固有的上限，能不能达到要求需要先评估。
- **建议。** （1）。HUE 的定位是让镜像里的软件在设备上运行的环境兼容层；需要隔离的任务应当走别的机制。
- **拖着不决定的影响。** 文档不知道按哪种口径写；每加一项功能都要重新争论隔离到什么程度；用户按规范的理解使用 HUE，可能把不该暴露的文件暴露给任务。

### 9.2 规范与代码不一致时以哪一方为准

- **背景。** 镜像规范 2026-10-15 定稿（`docs/image-spec.zh-CN.md:3`），`hue-init` 的文件头写的是 2026-10-16 的 v2（`runtime/hue_init.c:1`）。第 6 节列出的不一致，多数是规范描述了后来没有实现或改了的做法。
- **选项。** （1）以代码为准，重写镜像规范：转换规则只在工作原理和本文里维护，规范只保留镜像的目录布局、格式和平台约束。（2）以规范为准，改代码去实现规范里的做法。（3）两份都保留，各加说明。
- **建议。** （1）。规范里没有实现的部分（覆盖层的删除标记、`/etc` 覆盖、屏蔽）移到「规划」一节，或者删去。
- **拖着不决定的影响。** 制作镜像的人按规范准备的 `etc/` 用不上；新加入的开发者要靠读代码才知道真实行为；第 6 节的不一致会随着两边各自修改继续增加。

### 9.3 垫片是保留还是去掉

- **背景。** `libhueshim.so` 被编译、核对、分发，但运行任务时不加载（第 2.7 节），还带着已知缺陷（第 7.1 节 D）。
- **选项。** （1）从产物里去掉：构建脚本不再编译它，PolarisTerm 的 `deps/hue.json` 只记 `hue-init`，文档相应修改。（2）保留源文件但不默认编译，作为可选产物。（3）保持现状。
- **建议。** （1）。平台已经确认 `LD_PRELOAD` 不可用（`docs/image-spec.zh-CN.md:13`），没有使用它的路径。
- **拖着不决定的影响。** 每次出包都多带一个用不到的文件；构建和核对多一项；文档里垫片的篇幅让读者误以为有两种机制。

### 9.4 引擎逻辑怎样进入本仓库

- **背景。** 引擎逻辑在 PolarisTerm 的 `hue.ts`（1,578 行），与本仓库只靠「版本 + SHA-256」联系（公司总体架构仓库的决定记录）。老板的方向是二进制形式、像 runner 一样、供其他应用集成。
- **选项。** 第 8 节的 A、B、C。
- **建议。** B，分两步；`hue-init` 的接口保持第 5.5 节的兼容部分不变。
- **拖着不决定的影响。** 本仓库继续只有运行时的三个 C 源文件和一个头文件；`hue.ts` 继续在 PolarisTerm 里增长，拆分的成本随之增加。

### 9.5 运行时缺陷的修复怎样发布

- **背景。** 第 7.2 节的缺陷修改后会改变程序看到的文件，属于行为变化。任何改动都要重新签名，并更新 `deps/hue.json` 里记录的 SHA-256（`polaristerm/deps/hue.json:9-25`）；真机核对只能在有开发工具、签名材料和设备的电脑上做（公司总体架构仓库的决定记录）。
- **选项。** （1）把修复集中到下一个次版本（0.2.0），一次签名、一次真机核对、一次更新 `deps/hue.json`。（2）发现一个修一个，每个都单独发布。
- **建议。** （1）。先修进入与返回的判断（第 7.2 节第 9 条），再补齐带路径的系统调用（第 4 节）。
- **拖着不决定的影响。** 缺陷留在已分发的版本里；镜像规范与代码的差距无法收敛。

### 9.6 镜像的存放位置以哪一份为准

- **背景。** 镜像规范写了两处（`docs/image-spec.zh-CN.md:53-62`），PolarisTerm 实际放在应用数据目录下的 `hue/`（`polaristerm/docs/security.zh-CN.md:108`）；公司总体架构仓库的图集把这一条记为没有解决。
- **选项。** （1）以 PolarisTerm 的实现为准，修改规范。（2）改 PolarisTerm 去符合规范。
- **建议。** （1）。规范里用户主目录下的 `.hue/<tag>/` 是迁移前的位置（`polaristerm/src/main/hue.ts:1477-1479`）。
- **拖着不决定的影响。** 图集里的这一条一直挂着。

## 10. 没有核实的事项

1. 没有构建，没有在设备上运行：本文关于 `hue-init` 行为的结论都来自读代码。
2. `PTRACE_GET_SYSCALL_INFO` 的调用在设备上的实际后果（第 2.3 节）；目标平台的 C 库是否原样返回内核给出的值。
3. `vfork`、`posix_spawn` 产生的子进程是否被跟踪；目标平台的 C 库怎样实现它们。
4. C 库的各个函数实际发出哪个系统调用（第 4 节）。
5. 绝对符号链接、带 `..` 的路径在设备上的实际表现。
6. 暂存区在什么情况下写不进去。
7. 镜像里的可执行文件在设备上怎样找到依赖的库（PolarisTerm 设置的 `LD_LIBRARY_PATH` 与镜像布局的关系）。
8. 镜像是否以只读方式分发：规范要求部署后去掉写权限（`docs/image-spec.zh-CN.md:61`、`147`），PolarisTerm 的主进程代码里没有对应的步骤，其他环节没有核实。
9. 目标平台上可用的 HTTP 和 TLS 库（第 8 节方案 C 的前提）。
10. 应用数据目录在设备上的实际路径；规范里的设备存储路径与它是否相同。
11. 翻转表超过 64 项时的实际表现。
12. 其他 ohpcd 仓库是否引用 HUE：第 1 节的说法来自本文的检索——在七个相关仓库（ohpcd-runner、ohpcd-platform、ohpcd-artifacts、ohpcd、ohpcd-ai、ohpcd-ci、ohpcd-kernel）的被跟踪文件里，用关键字 `hue`（不分大小写、按整词）以及 `hue_meta`、`hue-init`、`ohpcd-hue`、`HUE 镜像`、`HUE 容器` 检索，再逐条看命中的内容：色相、校验和等碰巧含有这几个字母的行不算引用。只有 ohpcd-platform 和 ohpcd-artifacts 有引用，内容见第 1 节；其余五个仓库没有。检索没有覆盖没有被跟踪的文件，也没有检索 PolarisTerm 以外的应用仓库。
13. 本文的行号和第 3 节的真值表对应提交 `8ee8462`，也就是路径转换部分拆分、修复方案批次 1 实施之后的代码；`runtime/hue_path.c` 的行号已按提交 `d5b05ed`（修复方案 3.15 实施之后）重新对照，`runtime/hue_init.c` 在这两个提交之间只有 268 行的内容变了，行号不受影响。修复方案其余各项（3.7 起）实施时还会改动 `runtime/hue_init.c` 和 `runtime/hue_path.c`，行号要随之重算。
14. 持续集成在托管运行机上的结果：第 7.2 节第 13 条的十条命令只在本机逐条运行过；本地 `main` 还没有推送，托管运行机上的结果还没有看到。
15. 环境变量的值放不下时 `hue-init` 的表现（第 2.4、2.6 节，第 7.2 节第 14 条）：本机只核对了 `load_config` 的返回值、读进来的值和它打印的行（单元测试 E-28 到 E-30），以及 `runtime/hue_init.c` 的语法检查（含第 268 行对返回值的检查）；`hue-init` 没有编译，也没有在设备上运行，退出码 1 和那一行日志在设备上的表现没有核实。
