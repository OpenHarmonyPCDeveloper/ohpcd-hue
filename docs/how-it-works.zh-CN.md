# HUE 运行时的工作原理

[English](how-it-works.md) | [简体中文](how-it-works.zh-CN.md)

本文说明 `runtime/` 里的源文件各做什么：路径转换跟踪器 `hue-init` 怎样翻译系统调用里的路径参数，垫片 `libhueshim.so` 拦截哪些函数，以及镜像遵守的目录约定。内容以 `runtime/hue_init.c`、`runtime/hue_path.c`、`runtime/hue_shim.c` 和[镜像规范](image-spec.zh-CN.md)为准；文中的路径相对于仓库根目录。

## 1. 组成

| 部分 | 源文件 | 产物 | 做什么 |
|---|---|---|---|
| 路径转换跟踪器 | `runtime/hue_init.c`（跟踪部分）、`runtime/hue_path.c` 和 `runtime/hue_path.h`（路径转换部分） | `hue-init`，可执行文件 | 以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用进入时改写路径参数（第 2 节） |
| 垫片 | `runtime/hue_shim.c` | `libhueshim.so`，共享库 | 拦截 26 个与文件、目录、运行程序有关的 libc 函数，先改写路径再调用真正的函数（第 3 节） |

垫片按 `LD_PRELOAD` 的方式使用。[镜像规范](image-spec.zh-CN.md)在「平台约束」里记有：这个平台的 musl 动态链接器忽略 `LD_PRELOAD`，环境一致性由 `hue-init` 保障。

镜像的目录约定见第 4 节。两个产物怎样编译见[构建](build.zh-CN.md)。

## 2. 路径转换跟踪器 `hue-init`

### 2.1 启动被跟踪的程序

命令行是 `hue-init <命令> [参数…]`。不带命令时，它在标准错误上打印用法（`Usage: <程序名> <command> [args...]`），退出码为 1。

第一个参数是 `--version` 时，它不运行命令，而是向标准输出打印一行 `hue-init runtime=<运行时的版本> interface=<接口的版本>`（例如 `hue-init runtime=0.1.0 interface=1`），以 0 退出：不读环境变量，也不启动被跟踪的程序。运行时的版本是仓库根目录 `VERSION` 文件的内容，构建时由构建脚本编进程序（[构建](build.zh-CN.md)第 2 节）；接口的版本是 `hue-init` 接口的版本号，现在是 1，接口包含什么见[现状架构](architecture.zh-CN.md)第 5.5 节。

1. 读环境变量（2.5 节）。有一个值放不下时，向标准错误打印一行写明变量名，以退出码 1 结束，不启动被跟踪的程序。然后 `fork`。
2. 子进程调用 `PTRACE_TRACEME` 让父进程跟踪自己。失败时打印 `hue-init: TRACEME` 和错误原因，以 126 退出。
3. 子进程给自己发 `SIGSTOP` 停下来，再用 `execvp` 运行命令。失败时打印 `hue-init: execvp` 和错误原因，以 127 退出。
4. 父进程等到子进程的第一次停顿，设置跟踪选项，用 `PTRACE_SYSCALL` 让子进程继续运行。
5. 父进程在循环里用 `waitpid(-1, …, __WALL)` 等待任何一个被跟踪的进程停顿，处理后再用 `PTRACE_SYSCALL` 让它继续。没有被跟踪的进程时循环结束。

跟踪选项：

| 选项 | 作用 |
|---|---|
| `PTRACE_O_TRACESYSGOOD` | 系统调用停顿的信号编号是 `SIGTRAP` 加 `0x80`，与其他停顿区分开 |
| `PTRACE_O_TRACEEXEC`、`PTRACE_O_TRACEEXIT` | 执行新程序之前、进程退出之前各停顿一次 |
| `PTRACE_O_TRACEFORK`、`PTRACE_O_TRACECLONE` | 被 `fork`、`clone` 出来的子进程自动成为被跟踪的进程 |
| `PTRACE_O_EXITKILL` | `hue-init` 退出时，被跟踪的进程也被结束 |

`hue-init` 的退出码是最初那个子进程的退出码；子进程被信号终止时是 128 加信号编号。

### 2.2 翻译路径参数的系统调用

下表之外的系统调用不处理。路径参数指以 `x0` 到 `x5` 传入的参数。

| 系统调用（aarch64 编号） | 被改写的参数 | 说明 |
|---|---|---|
| `openat`（56） | 第 2 个，路径 | |
| `execve`（221） | 第 1 个，程序路径 | |
| `newfstatat`（79） | 第 2 个，路径 | |
| `unlinkat`（35） | 第 2 个，路径 | |
| `mkdirat`（34） | 第 2 个，路径 | |
| `symlinkat`（36） | 第 2 个，不是路径 | 第 2 个参数是目录描述符，读不出路径，所以没有参数被改写；链接本身的路径是第 3 个参数，不改写 |
| `renameat`（38） | 第 2 个，旧路径 | 第 3 个参数（新路径）不改写 |
| `faccessat`（48） | 第 2 个，路径 | |
| `readlinkat`（78） | 第 2 个，路径 | |
| `chdir`（49） | 第 1 个，路径 | |
| `statx`（291） | 第 2 个，路径 | |
| `getcwd`（17） | 不改写参数 | 返回时把缓冲区里的路径翻译回去（2.4 节） |

`linkat`（37）和 `truncate`（45）的编号在源码里有定义，没有对应的改写。

### 2.3 改写的方式

- 每次系统调用停顿先用 `PTRACE_GET_SYSCALL_INFO` 判断是进入还是返回。它没有报告「进入」时，另按一张按进程号记录的翻转表（最多 64 项）判断是否按进入处理。
- 按进入处理时，读出路径参数指向的字符串。只有以 `/` 开头的绝对路径才会被翻译；相对路径不改写。字符串在 `PATH_MAX`（4096）个字节之内没有结尾的空字符时不改写，并向标准错误打印一行日志（2.4 节）。
- 翻译后的路径不覆盖原来的字符串。它被写进被跟踪进程栈上的一块暂存区（栈指针减 64 KiB，地址向下对齐到 8 的倍数），对应的参数寄存器改成暂存区的地址。暂存区写不进去时，保留原来的路径。
- 返回时的处理只针对 `getcwd`：把内核写进缓冲区的物理路径翻译回程序里使用的写法（2.4 节）。新路径连结尾的空字符在内不超过系统调用返回的长度时才写回缓冲区，并把返回值改成新路径的长度加 1；放不下时保留物理路径。

停顿时附带信号的处理：

| 停顿时的信号 | 处理 |
|---|---|
| `SIGTRAP` 加 `0x80`（系统调用停顿） | 按 2.2 节处理 |
| `SIGTRAP`（执行新程序、退出、`fork`、`clone` 等事件，以及断点） | 丢弃，不转发 |
| `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` | 丢弃，不转发 |
| 其他信号 | 转发给被跟踪的进程 |

### 2.4 翻译规则

`translate_path` 先对路径做一次规范化，再按下面的顺序判断，命中一条就得出结果。规范化只做三件不改变路径所指文件的事：去掉 `.` 这一段（`/./root` 变成 `/root`）；把连续的斜杠合成一个（`//bin/sh` 变成 `/bin/sh`）；去掉紧跟在根后面的 `..`（`/../root` 变成 `/root`）。其余的 `..` 保持原样，由内核按物理目录解析；结尾的斜杠保留。

表中 `$IMAGE`、`$JOB_HOME`、`$JOB_TMP`、`$HOME_REAL` 分别是 `HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值；上层目录是 `$JOB_HOME/.hue-upper`。「以 `$HOME_REAL` 开头」指规范化后的路径等于 `$HOME_REAL`，或以「`$HOME_REAL` 加 `/`」开头；前缀后面是别的字符时（例如 `$HOME_REALX/a`）不算。「余下部分以 `/usr/local` 开头」也是同样的意思。`HUE_IMAGE_ROOT` 已设置指它的值不为空：没有设置或设成空串都按没有镜像处理。

| 顺序 | 条件 | 结果 |
|---|---|---|
| 1 | 路径不以 `/` 开头 | 不变 |
| 2 | 路径以 `$HOME_REAL` 开头，余下部分以 `/usr/local` 开头 | 上层目录里的同名路径存在，用它；否则，`HUE_IMAGE_ROOT` 已设置时，`$IMAGE` 里的同名路径存在，用它；否则用上层目录里的路径（新文件写进上层） |
| 3 | 路径以 `$HOME_REAL` 开头，余下部分以 `/.hue` 开头，并且 `HUE_IMAGE_ROOT` 已设置 | `$IMAGE` 加上 `/.hue` 之后的部分 |
| 4 | 路径以 `$HOME_REAL` 开头，其余情况（包括 `HUE_IMAGE_ROOT` 为空时余下部分以 `/.hue` 开头） | 不变 |
| 5 | 路径是 `/root`，或以 `/root/` 开头 | `$JOB_HOME` 加上去掉 `/root` 后的部分 |
| 6 | 路径是 `/tmp`，或以 `/tmp/` 开头 | `$JOB_TMP` 加上去掉 `/tmp` 后的部分 |
| 7 | `HUE_IMAGE_ROOT` 已设置，路径以 `$IMAGE` 开头 | 不变 |
| 8 | `HUE_IMAGE_ROOT` 已设置，路径是 `/bin`、`/usr/bin`，以 `/bin/`、`/usr/bin/` 开头，或以 `/usr/local/` 开头 | `$IMAGE` 加上原路径 |
| 9 | 路径是下列之一，或以「下列之一加 `/`」开头：`/proc`、`/sys`、`/dev`、`/system`、`/storage`、`/data`、`/lib`、`/lib64`、`/usr/lib`、`/usr/lib64`、`/vendor`、`/chip_prod`、`/dlpi`、`/sys_prod`、`/etc` | 不变 |
| 10 | `HUE_IMAGE_ROOT` 已设置，其余情况 | `$IMAGE` 加上原路径（`/` 本身也翻译成 `$IMAGE`） |
| 11 | 其余情况 | 不变 |

翻译结果连结尾的空字符在内放不进 `PATH_MAX` 个字节的缓冲区时，不截断、不改写：`translate_path` 返回「没有改写」，输出原路径，并向标准错误打印一行日志（不论 `HUE_TRACE_DEBUG` 是否打开）。没有改写时，交给内核的是原来的路径，不是规范化之后的。

`getcwd` 返回时的反向翻译（`reverse_translate`），按顺序判断：

| 条件 | 结果 |
|---|---|
| 以 `$JOB_HOME` 开头，其后是结尾或 `/` | `/root` 加上去掉 `$JOB_HOME` 后的部分 |
| 以 `$JOB_TMP` 开头，其后是结尾或 `/` | `/tmp` 加上去掉 `$JOB_TMP` 后的部分 |
| `HUE_IMAGE_ROOT` 已设置，以 `$IMAGE` 开头，其后是结尾或 `/` | 去掉 `$IMAGE` 后的部分；什么也不剩时（`cd /` 之后）得到 `/` |
| 其余情况 | 不变 |

### 2.5 环境变量

跟踪器在启动时读一次这些变量。被跟踪的程序是跟踪器的子进程，继承同一套环境变量。

| 变量 | 没有设置时 | 用途 |
|---|---|---|
| `HUE_IMAGE_ROOT` | 空，表示没有镜像 | 镜像的根目录。为空时第 2 条不检查 `$IMAGE` 里的同名路径，第 3、7、8、10 条规则不适用 |
| `HUE_JOB_HOME` | `/tmp/hue-job-home` | 这项任务私有的 HOME，`/root` 翻译到这里；它的 `.hue-upper` 子目录是上层目录 |
| `HUE_JOB_TMP` | `/tmp/hue-job-tmp` | `/tmp` 对应的物理目录 |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | 设备上真实的 HOME |
| `HUE_TRACE_DEBUG` | 关闭 | 设成空串或 `0` 时也关闭，其他取值打开。打开后，每改写一个路径、每次 `getcwd` 的反向翻译，以及暂存区或寄存器写失败时，都向标准错误打印一行以 `[hue]` 开头的日志 |

前四个变量的值有上限：`HUE_IMAGE_ROOT`、`HUE_JOB_TMP`、`HUE_HOME_REAL` 的值最多 4095 个字节，`HUE_JOB_HOME` 的值最多 4084 个字节（它的后面还要接得下 `/.hue-upper`）。值放不下时，跟踪器向标准错误打印一行 `[hue] <变量名> is too long, not started`（每个放不下的变量一行，不论 `HUE_TRACE_DEBUG` 是否打开），以退出码 1 结束，不启动被跟踪的程序。

## 3. 垫片 `libhueshim.so`

### 3.1 加载与开关

- 垫片是共享库，按 `LD_PRELOAD` 的方式加载到进程里。加载时由构造函数把配置读一次（`pthread_once`）。
- 只有 `HUE_SHIM_ON` 已设置，并且 `HUE_HOME_REAL` 和 `HUE_HOME_PRIV` 都已设置时，垫片才改写路径。否则每个被拦截的函数都用原来的参数调用真正的函数。
- 真正的函数用 `dlsym(RTLD_NEXT, 名称)` 取得。

### 3.2 环境变量

| 变量 | 用途 |
|---|---|
| `HUE_SHIM_ON` | 设置了垫片才生效（3.1 节） |
| `HUE_HOME_REAL`、`HUE_HOME_PRIV` | 设备上真实的 HOME，和这项任务私有的 HOME。`HUE_HOME_REAL` 之下的路径改到 `HUE_HOME_PRIV` 之下。两个都设置垫片才生效 |
| `HUE_TMP_PHYS` | `/tmp` 对应的物理目录。没有设置时 `/tmp` 不改写 |
| `HUE_OV_VIEW`、`HUE_OV_LOWER`、`HUE_OV_UPPER` | 覆盖层里程序看到的目录、镜像所在的只读下层、可写的上层。三个都设置时覆盖层才生效（3.4 节） |
| `HUE_DENY` | 用冒号分隔的路径前缀，最多 16 项。访问这些前缀之下的路径时函数返回失败，`errno` 是 `EACCES` |

### 3.3 路径映射

带路径参数的函数先对路径做一次映射（`hue_map`），按下面的顺序判断：

| 顺序 | 条件 | 结果 |
|---|---|---|
| 1 | 垫片没有生效，或路径不以 `/` 开头 | 不变 |
| 2 | 路径在 `HUE_DENY` 的某一项之下 | 不调用真正的函数，返回失败，`errno` 是 `EACCES` |
| 3 | 路径是 `/tmp` 或以 `/tmp/` 开头，并且设置了 `HUE_TMP_PHYS` | `HUE_TMP_PHYS` 加上去掉 `/tmp` 后的部分 |
| 4 | 路径在 `HUE_HOME_REAL` 之下 | `HUE_HOME_PRIV` 加上其余部分 |
| 5 | 其余情况 | 不变 |

「在某一项之下」指路径等于这一项，或以「这一项加 `/`」开头。

映射后的路径的上级目录不存在时，创建文件的 `open`（带 `O_CREAT`）、`mkdir`、`symlink`、`link`，以及 `rename` 的新路径，会先把缺少的上级目录建出来（权限 0755）。

### 3.4 覆盖层

路径在 `HUE_OV_VIEW` 之下时，函数改用两层目录：

| 层 | 位置 |
|---|---|
| 上层，可写 | `HUE_OV_UPPER` 加上去掉 `HUE_OV_VIEW` 后的部分 |
| 下层，镜像，只读 | `HUE_OV_LOWER` 加上去掉 `HUE_OV_VIEW` 后的部分 |
| 删除标记 | 上层里与被删除的文件同一目录的 `.wh.<文件名>` |

| 操作 | 行为 |
|---|---|
| 读：不带写入标志的 `open` 和 `fopen`、`stat`、`lstat`、`readlink`、`execve`、`opendir` | 有删除标记时返回失败，`errno` 是 `ENOENT`；上层有同名路径，用上层；否则下层有同名路径，用下层 |
| 写：带写入标志的 `open` 和 `fopen`、`mkdir`、`symlink`、`link`、`chmod`、`chown`、`lchown`、`truncate` | 上层没有而下层有时，先把下层的内容复制到上层（目录建目录，普通文件复制内容，符号链接原样重建），再用上层 |
| `unlink`、`rmdir` | 只在下层有时，在上层写删除标记；上层有时，删除上层里的文件或目录 |
| `rename` | 两个路径只有一个在 `HUE_OV_VIEW` 之下时返回失败，`errno` 是 `EXDEV`；旧路径只存在于下层时同样返回 `EXDEV`；其余情况在上层里改名 |
| `opendir`、`readdir`、`rewinddir`、`closedir` | 把下层和上层的条目合并成一个列表，去掉以 `.` 开头的条目和有删除标记的条目。三个后续函数对这个列表工作；最多同时代理 64 个这样的目录。列表里的条目只有名字，其余字段是 0 |

`open` 的写入标志是 `O_WRONLY`、`O_RDWR`、`O_CREAT`、`O_TRUNC`、`O_APPEND` 之一；`fopen` 的写入标志是模式字符串里有 `w`、`a` 或 `+`。

### 3.5 拦截的函数

| 类别 | 函数 |
|---|---|
| 打开、创建文件 | `open`、`openat`、`creat`、`fopen` |
| 目录 | `mkdir`、`mkdirat`、`rmdir`、`opendir`、`readdir`、`rewinddir`、`closedir` |
| 删除、改名、链接 | `unlink`、`unlinkat`、`rename`、`symlink`、`link` |
| 属性与链接 | `chmod`、`chown`、`lchown`、`truncate`、`stat`、`lstat`、`access`、`faccessat`、`readlink` |
| 运行程序 | `execve` |

共 26 个。

- `creat` 调用 `open`；`access` 用 `stat` 判断路径是否存在，不看它的 `mode` 参数。
- `openat`、`mkdirat`、`unlinkat`、`faccessat` 收到绝对路径时，交给不带目录描述符的函数处理：依次是 `open`、`mkdir`、`unlink`（带 `AT_REMOVEDIR` 时是 `rmdir`）和 `stat`。收到相对路径时，连同目录描述符一起交给真正的函数。
- `rename` 的旧路径和新路径都映射。`symlink` 和 `link` 只映射新路径，`symlink` 的第一个参数和 `link` 的第一个参数不映射。
- 垫片没有生效，或路径是相对路径时，函数用原来的参数调用真正的函数。

## 4. 镜像的目录约定

跟踪器把程序里的路径翻译到镜像根目录之下。镜像根目录的布局：

| 目录 | 内容 |
|---|---|
| `bin/` | 基础工具，其中必须有 `sh` |
| `usr/bin/` | 扩展工具 |
| `usr/lib/`、`lib/` | 工具链自带的库。系统的 libc 和动态链接器不放进镜像 |
| `usr/local/` | 工具链：`bin/`、`lib/`、`etc/`、`pyenv/` |
| `etc/` | 构建需要的配置文件 |
| `storage/Users/currentUser/` | HOME 目录树的模板 |

跟踪器与这些目录的对应关系（2.4 节）：

- `/bin/…`、`/usr/bin/…`、`/usr/local/…`，以及 2.4 节第 9 条列出的系统目录之外的所有路径，都翻译到镜像根目录之下。
- 设置了 `HUE_IMAGE_ROOT` 时，`$HOME_REAL/.hue/…` 翻译到镜像根目录之下。
- `$HOME_REAL/usr/local/…` 由两层目录提供：先看这项任务的上层目录，再看镜像。

完整的目录结构、镜像在设备上的存放位置、签名流程和镜像的构建流程见[镜像规范](image-spec.zh-CN.md)。
