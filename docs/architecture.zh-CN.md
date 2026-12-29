# HUE 运行时的现状架构

[English](architecture.md) | [简体中文](architecture.zh-CN.md)

本文说明 ohpcd-hue 现在是什么：它由哪些部分组成、怎样运行、与北辰终端 PolarisTerm 之间有哪些约定、文档与代码在哪些地方不一致、已知的限制，以及可以怎样演进。内容来自只读评审：没有构建，也没有在设备上运行。依据的版本：本仓库提交 `8ee8462`（版本 0.1.0；初版评审依据 `5b07126`，之后路径转换部分拆到了 `runtime/hue_path.c`，修复方案批次 1 的七项修复合入，本文的行号和第 3 节的真值表已按 `8ee8462` 更新；修复方案 3.15（PB-24）实施之后，`runtime/hue_path.c` 的行号已按提交 `d5b05ed` 重新对照，第 2.1、2.4、2.6 节和第 7.2 节第 14 条写明了它带来的行为）；`.github/workflows/ci.yml` 在那之后改过，它的行号按 `3bc8be7`（第五波合并之后）；PolarisTerm 本机副本提交 `7559a50`（下文写作 `polaristerm/…`）；公司总体架构仓库的决定记录（下文提到时写作「公司总体架构仓库的决定记录」）。评审日期 2026-12-29。文中「行号」都指这些提交里的行号。没有核实的事项集中列在第 10 节。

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
- 不是命令行工具：`hue-init` 只有一种用法，没有子命令（`runtime/hue_init.c:13`、`264-267`）。
- 不是安全边界：它不改变进程的身份和权限，没有命名空间、挂载点或 chroot；若干系统目录和真实主目录按原路径交给内核（第 7.3 节）。PolarisTerm 的文档也写明「HUE 环境以应用自己的权限运行」（`polaristerm/docs/security.zh-CN.md:108`）。
- 只支持 AArch64：代码使用 `struct user_pt_regs` 和 `asm/ptrace.h`（`runtime/hue_init.c:45`、`55`、`216`、`255`），系统调用编号也按 AArch64 写（`runtime/hue_init.c:80-93`）。
- 持续集成不编译：`.github/workflows/ci.yml:20-32` 运行十条命令，检查构建脚本的语法、用法输出和退出码，扫描入库的文件，运行扫描脚本的测试和宿主侧的单元测试，对 `runtime/hue_init.c` 和垫片做语法检查，检查中英文文档配对（第 7.2 节第 13 条）。

**与其他 ohpcd 仓库的关系。** 与 ohpcd-runner 没有代码往来：它的被跟踪文件里没有出现 HUE。ohpcd-artifacts 和 ohpcd-platform 对 HUE 有引用，引用的是制品清单里的 `image` 类别（说明是「HUE 镜像」）和版本条目里的 `hue_meta` 字段；PolarisTerm 的引擎从制品仓拉取镜像时读取 `hue_meta` 里的 shell 和环境变量（`polaristerm/src/main/hue.ts:390`、`432-438`）。这两处是制品清单上的约定，不是对本仓库代码的调用（检索方法见第 10 节第 12 条）。

## 2. 组成与运行方式

### 2.1 hue-init 的启动流程

<!-- 启动流程与跟踪选项：runtime/hue_init.c（main，第 263–297 行）。 -->
1. 没有给出命令时打印用法，退出码 1（`runtime/hue_init.c:264-267`）。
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
| `dist/hue-init` | `runtime/hue_init.c`、`runtime/hue_path.c` | `--target=aarch64-linux-ohos`、`--sysroot=<SDK 的 sysroot>`、`-O2` | `scripts/build.sh:200`、`275` |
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

PolarisTerm 依赖下面这些，改动它们就要同时改 PolarisTerm 并重新出包：

1. 命令行 `hue-init <命令> [参数…]`，以及退出码的约定：最初那个子进程的退出码，被信号终止时是 128 加信号编号（`runtime/hue_init.c:11`、`13`）。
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
