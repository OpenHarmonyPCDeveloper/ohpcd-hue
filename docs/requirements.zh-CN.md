# HUE 产品说明与需求

[English](requirements.md) | [简体中文](requirements.zh-CN.md)

<!--
依据的版本（2026-12-29 核对）：ohpcd-hue 8ee8462；polaristerm ca96fc1；公司总体架构仓库 2026-12-29 的记录；
ohpcd-platform 7ebbf84c；ohpcd-artifacts 8fda841。文中「依据」写成「仓库 路径:行号」，行号指核对时该版本的行号。
出自公司总体架构仓库的依据只写「公司总体架构仓库的决定记录」这类说法，不写它的仓库名、文件名和行号。
2026-12-29 补充：本仓库已经把读配置、`translate_path`、`reverse_translate` 从 `runtime/hue_init.c` 移到 `runtime/hue_path.c`，
涉及这几个函数的依据指向 `runtime/hue_path.c`；ohpcd-hue 的行号已按 8ee8462 重新核对。
2026-12-29 补充：持续集成和真机测试辅助程序的现状按 3bc8be7 更新，`.github/workflows/ci.yml` 的行号以它为准；
3bc8be7 相对 8ee8462 没有改动 `runtime/` 下的文件、`scripts/build.sh` 和 `scripts/test_host.sh`，引用它们的行号不变；
3bc8be7 给 `CONTRIBUTING.zh-CN.md` 加了内容，引用它的行号已按 3bc8be7 重新核对。
2026-12-30 补充：修复方案 3.15（PB-24）实施之后（d5b05ed），读配置时四个路径变量的值放不下，`hue-init` 不启动被跟踪的程序，
向标准错误打印一行、以 1 退出（3.1 节 A-04、A-05）；`runtime/hue_path.c` 里 `load_config` 之后的函数都后移了 22 行，
引用它的行号已按 d5b05ed 重新核对；`runtime/hue_init.c` 只有第 268 行变了，行数没有变，引用它的行号不变；
`CHANGELOG.md` 的 Unreleased 一节多了一行（PB-24），引用它的行号已按 d5b05ed 重新核对；宿主侧单元测试的用例数和输入数按 d5b05ed 更新；
`scripts/test_host.sh` 和 `.github/workflows/ci.yml` 相对 3bc8be7 没有变，引用它们的行号不变。
本文件只做梳理，不改程序；没有用构建脚本构建，也没有在设备上运行。
-->

本文说明 HUE 是什么、给谁用、现在有哪些能力、还需要做什么，以及哪些事要等老板决定。文中只写核对过的事实，每条都注明依据；没有核实的列在第 9 节。

## 1. 定位

HUE（Harmony Usermode Engine）是用户态容器引擎：不使用挂载点、叠加文件系统或 chroot，在 HarmonyOS 个人电脑上运行 OCI 镜像里的软件。做法是由一个不带特权的进程跟踪这些软件，改写它们使用的路径，让路径落在镜像目录或任务的私有目录里（ohpcd-hue `README.zh-CN.md:5`）。

本仓库 ohpcd-hue 现在放的是 HUE 的运行时：路径转换跟踪器 `hue-init`、垫片 `libhueshim.so`、构建与提交前扫描的脚本，以及工作原理、镜像规范、构建三份文档（ohpcd-hue `README.zh-CN.md:9-12`、`:32-45`）。导入镜像、构建镜像、运行任务、在环境里打开终端这些引擎逻辑不在本仓库，在 PolarisTerm 主进程的 `src/main/hue.ts` 里（公司总体架构仓库的记录）。

直接取用运行时的是 PolarisTerm（ohpcd-hue `README.zh-CN.md:28`）。最终使用者是在 HarmonyOS 个人电脑上使用 PolarisTerm、需要在容器环境里运行或构建软件的开发者（polaristerm `README.zh-CN.md:18`）。PolarisTerm 以外的应用是否使用 HUE 还没有定（第 2.3 节）。

老板 2026-12-29 21:49 的指示（原话，开头的仓库目录路径按仓库规定不写进文档，换成「ohpcd-hue 仓库」，见 ohpcd-hue `CONTRIBUTING.zh-CN.md:64`）：「ohpcd-hue 仓库是一个我们定义的 HUE 用户态“容器”引擎，他的构成比较像 runner，是二进制形式，需要你按照 runner 的团队模式建立一个团队，整体归属于 ohpcd 大项目群」。据此设立了这条产品线，岗位有产品经理、架构师、开发、测试、构建与发布。

## 2. 使用者与使用场景

### 2.1 使用者

| 使用者 | 用 HUE 做什么 | 依据 |
|---|---|---|
| 最终使用者（开发者） | 在 PolarisTerm 的 HUE 环境里运行任务、构建镜像、打开终端、导入和导出镜像 | polaristerm `README.zh-CN.md:18`；`src/renderer/src/HuePanel.tsx:298-315` |
| 宿主应用 PolarisTerm | 取用 `hue-init` 和 `libhueshim.so`，启动 `hue-init` 子进程来运行任务、终端和构建中的 `RUN` | polaristerm `deps/hue.json:3-26`；`src/main/hue.ts:751-787`、`:835-907`、`:1186` |
| 镜像制作者 | 制作能在 HUE 里使用的镜像：可执行文件要签名，镜像自带工具 | ohpcd-hue `docs/image-spec.zh-CN.md:9-10`；polaristerm `docs/known-limitations.zh-CN.md:56` |
| 本仓库的贡献者和维护者 | 构建、核对、签名、提交前扫描、写中英文档 | ohpcd-hue `CONTRIBUTING.zh-CN.md:14-31`、`:46-64` |

### 2.2 使用场景

| 场景 | 现在在哪里实现 | 依据 |
|---|---|---|
| 在 HUE 环境里打开交互终端 | PolarisTerm：`hueShellEnv` 准备环境，终端会话以 `hue-init` 启动镜像里的 shell | polaristerm `src/main/hue.ts:832-908`；`src/main/index.ts:218-250`；`src/renderer/src/HuePanel.tsx:141-160` |
| 构建镜像 | PolarisTerm：用 Dockerfile 指令的一个子集构建，`RUN` 经 `hue-init` 执行 | polaristerm `src/main/hue.ts:1120-1316`；`src/renderer/src/HuePanel.tsx:163-170` |
| 运行一次性任务 | PolarisTerm：`hueRun` 在跟踪模式下经 `hue-init` 运行；接口在主进程和预加载脚本里都有，界面代码里没有找到调用它的地方 | polaristerm `src/main/hue.ts:730-830`、`:1556`；`src/preload/index.ts:142-143` |
| 导入镜像 | PolarisTerm：从镜像仓库拉取、从网址下载、从通用制品仓拉取、从 tar 归档导入 | polaristerm `src/main/hue.ts:464-536`、`:450-462`、`:382-445`、`:540-601` |
| 导出、删除镜像，回收不再使用的层 | PolarisTerm | polaristerm `src/main/hue.ts:296-326`、`:1547-1555`、`:1320-1340` |
| 查看容器内的进程、资源占用，停止容器 | PolarisTerm | polaristerm `src/main/hue.ts:1019-1080`；`src/renderer/src/HuePanel.tsx:347-353` |
| 用已安装的 Python 运行时生成基础镜像 | PolarisTerm | polaristerm `src/main/hue.ts:1348-1394` |
| 构建运行时并签名 | 本仓库 | ohpcd-hue `scripts/build.sh:4-13` |

### 2.3 其他应用是否使用 HUE（待定）

PolarisTerm 以外的应用（包括 ohpcd-runner）要不要在 HUE 环境里运行任务，现在没有定。理由：

- ohpcd-runner 的源码里没有出现 hue（第 6.2 节）。
- HUE 不是安全边界（第 5 节），不能代替 Runner 现有的隔离手段。
- 经 `hue-init` 运行有前提：只支持一种处理器架构的系统调用编号（ohpcd-hue `runtime/hue_init.c:79-93`）；PolarisTerm 的代码注释记着，被跟踪的外层程序必须是用户签名的二进制（polaristerm `src/main/hue.ts:721-723`）。
- Runner 有没有「必须使用容器镜像里的工具」的任务，没有核实。

这件事列在 8.4 节，等老板决定。

## 3. 现状能力清单

每条依据都写明所在的仓库：ohpcd-hue 是本仓库，polaristerm 是 PolarisTerm 的仓库。出自公司总体架构仓库的依据只写「公司总体架构仓库的决定记录」这类说法，不写它的文件名和行号。

### 3.1 本仓库里有的

<!-- 依据：runtime/hue_init.c、runtime/hue_path.c、runtime/hue_shim.c、scripts/build.sh、scripts/scan_before_commit.py、.github/workflows/ci.yml。 -->

| 编号 | 能力 | 依据 |
|---|---|---|
| A-01 | `hue-init`：以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程 | ohpcd-hue `runtime/hue_init.c:3-13`、`:263-297` |
| A-02 | 路径转换规则 11 条，只转换绝对路径 | ohpcd-hue `runtime/hue_path.c:120-215`；`docs/how-it-works.zh-CN.md:82-94` |
| A-03 | 处理 11 个带路径参数的系统调用（其中 `symlinkat` 没有参数被改写）；`getcwd` 返回时把路径翻译回去 | ohpcd-hue `runtime/hue_init.c:234-261`、`:214-231`；`docs/how-it-works.zh-CN.md:45-60` |
| A-04 | 5 个环境变量：`HUE_IMAGE_ROOT`、`HUE_JOB_HOME`、`HUE_JOB_TMP`、`HUE_HOME_REAL`、`HUE_TRACE_DEBUG`。前四个变量的值连结尾的空字符放不进 `PATH_MAX`（4096）个字节时不读进来，`hue-init` 为每个放不下的变量向标准错误打印一行 `[hue] <变量名> is too long, not started`，以 1 退出，不启动被跟踪的程序；上限是 `HUE_JOB_HOME` 4084 个字节（它后面还要接上 `/.hue-upper`），其余三个 4095 个字节 | ohpcd-hue `runtime/hue_path.c:25-61`；`runtime/hue_init.c:268`；`docs/how-it-works.zh-CN.md:110-116` |
| A-05 | 退出码：被跟踪程序的退出码；被信号终止时是 128 加信号编号；无法开始跟踪时 126；无法运行命令时 127；配置值放不下时 1，这时被跟踪的程序没有启动，标准错误上有一行写明是哪个变量（A-04）。被跟踪的程序自己以 1 退出时，退出码也是 1，区别在标准错误上有没有这一行 | ohpcd-hue `runtime/hue_init.c:268`、`:273-282`、`:307-316`；`runtime/hue_path.c:25-61` |
| A-06 | 调试日志开关 `HUE_TRACE_DEBUG`：没有设置、是空串或是 `0` 时关闭，其他取值打开；打开后向标准错误打印每次改写 | ohpcd-hue `runtime/hue_path.c:57-59`；`runtime/hue_init.c:159` |
| A-07 | `libhueshim.so`：按 `LD_PRELOAD` 的方式接管 26 个 C 库函数，带有路径映射、屏蔽名单和覆盖层 | ohpcd-hue `runtime/hue_shim.c:74-148`、`:181-421`；`scripts/build.sh:110-111` |
| A-08 | 构建、核对、签名脚本：交叉编译两个产物，核对架构、类型、依赖库、导出符号，`--sign` 给 `hue-init` 签名并读回核对 | ohpcd-hue `scripts/build.sh:54-62`、`:125-188`、`:204-258` |
| A-09 | 每次构建写出 `dist/SHA256SUMS` | ohpcd-hue `scripts/build.sh:288-295` |
| A-10 | 提交前扫描：查凭据、内部地址、个人路径和不合适入库的文件名；有它自己的测试 | ohpcd-hue `scripts/scan_before_commit.py:2-14`；`scripts/scan_before_commit_test.py:1-5` |
| A-11 | 持续集成：检查构建脚本的语法、用法输出和退出码；扫描全部被跟踪的文件，并运行扫描脚本自己的测试；运行宿主侧的单元测试和 `runtime/hue_init.c` 的语法检查（`scripts/test_host.sh`）；检查垫片的语法（警告只报告）；检查中英文文档是否配对。不编译 | ohpcd-hue `.github/workflows/ci.yml:20-32` |
| A-12 | 文档：README、工作原理、镜像规范、构建，都是中英文各一份 | ohpcd-hue `README.zh-CN.md:32-36` |
| A-13 | 版本号文件，现在是 0.1.0 | ohpcd-hue `VERSION:1` |
| A-14 | 贡献规定：提交带开发者原创声明，`docs/` 下中英文成对，文档不写个人路径和内部地址 | ohpcd-hue `CONTRIBUTING.zh-CN.md:61-64`、`:73-81` |

### 3.2 在 PolarisTerm 里的（引擎逻辑）

<!-- 依据：polaristerm src/main/hue.ts、src/main/index.ts、src/renderer/src/HuePanel.tsx、deps/hue.json、tools/stage-hue.ps1。 -->

| 编号 | 能力 | 依据 |
|---|---|---|
| B-01 | 引擎模块 `src/main/hue.ts`（1,578 行）：管理镜像的导入、构建和任务的运行 | polaristerm `src/main/hue.ts:1-12`；公司总体架构仓库的记录 |
| B-02 | 镜像存在应用数据目录下的 `hue/` 里，子目录有 `blobs/sha256`、`roots`、`meta`、`tmp`、`cache`、`transfer` | polaristerm `src/main/index.ts:1577`；`src/main/hue.ts:59-61`、`:174`；`docs/architecture.zh-CN.md:116` |
| B-03 | 从镜像仓库拉取：取清单或清单列表（优先选 arm64），下载各个数据块并核对 SHA-256，逐层解包 | polaristerm `src/main/hue.ts:464-536`、`:356-380`、`:122-149` |
| B-04 | 导入 tar 归档：`docker save` 格式、OCI 布局、没有清单的根文件系统归档 | polaristerm `src/main/hue.ts:540-601` |
| B-05 | 从网址直接下载 tar 后导入 | polaristerm `src/main/hue.ts:450-462` |
| B-06 | 从通用制品仓拉取：读制品清单里类别为 `image` 的条目，下载、校验、导入，并读取 `hue_meta` 里的 shell 和环境变量 | polaristerm `src/main/hue.ts:382-445` |
| B-07 | 导出为与 `docker save` 兼容的 tar | polaristerm `src/main/hue.ts:296-326` |
| B-08 | 构建镜像：支持 `FROM`（空的基础或本地已有的基础镜像）、`RUN`、`COPY`、`ADD`、`ENV`、`WORKDIR`、`SHELL`，记录 `LABEL`、`ARG`、`USER`，其他指令跳过并报告；按指令做内容寻址的缓存 | polaristerm `src/main/hue.ts:1096-1223` |
| B-09 | 一次性任务：`hueRun`。请求跟踪、系统是 HarmonyOS、并且 `hue-init` 已提取时经 `hue-init` 运行，否则直接用系统的 shell 运行 | polaristerm `src/main/hue.ts:730-830` |
| B-10 | 交互终端：`hueShellEnv` 准备环境，经 `hue-init` 启动镜像里的 shell | polaristerm `src/main/hue.ts:832-908`；`src/main/index.ts:218-250` |
| B-11 | 应用启动时把安装包里的 `hue-init` 提取到用户主目录下的 `.hue-bin/hue-init` | polaristerm `src/main/hue.ts:1422-1458` |
| B-12 | 按 `deps/hue.json` 记录的版本、大小和 SHA-256 取用两个产物；没有记录下载地址，只能从环境变量指明的目录、旁边的本地构建目录或缓存目录取 | polaristerm `deps/hue.json:3-26`；`tools/stage-hue.ps1:1-17`；`docs/build.zh-CN.md:88-95` |
| B-13 | 容器监控：进程树、CPU、内存、读写量；按进程树停止容器 | polaristerm `src/main/hue.ts:1019-1080` |
| B-14 | 界面：HUE 面板，有导入、构建、拉取、运行、导出、删除、回收、日志等操作 | polaristerm `src/renderer/src/HuePanel.tsx:119`、`:206`、`:298-315`、`:509-512` |
| B-15 | 用已安装的 Python 运行时生成基础镜像 | polaristerm `src/main/hue.ts:1348-1394` |
| B-16 | 电脑浏览器与设备之间的文件传输服务，用于上传构建材料和下载导出的镜像 | polaristerm `src/main/hue.ts:169-275` |
| B-17 | 日志：任务的输出写进任务目录里的 `hue.log`，主进程的调试日志用 `hue` 标签 | polaristerm `src/main/hue.ts:797-810`、`:1559`；`docs/troubleshooting.zh-CN.md:12` |

### 3.3 文档提到但实际没有的（缺口）

<!-- 依据：docs/image-spec.zh-CN.md 与 runtime/hue_init.c、runtime/hue_path.c、runtime/hue_shim.c、polaristerm src/main/hue.ts 的对照。 -->

| 编号 | 文档的说法 | 实际情况 | 依据 |
|---|---|---|---|
| C-01 | 有 `hue verify` 命令，用于校验镜像 | 本仓库没有这个命令；PolarisTerm 的引擎里也没有 | ohpcd-hue `docs/image-spec.zh-CN.md:51`、`:149`；仓库文件清单；polaristerm `src/main/hue.ts:1498-1574`（接口清单里没有校验） |
| C-02 | 有 `hue run <镜像> <命令>` | 本仓库没有这个命令；PolarisTerm 里只在一条进度提示的文字里出现 | ohpcd-hue `docs/image-spec.zh-CN.md:130`；polaristerm `src/main/hue.ts:1391` |
| C-03 | 可以「从 Huefile 构建（声明式）」 | 本仓库没有；PolarisTerm 里只有同名的指令解析函数，构建内容来自面板里的文本 | ohpcd-hue `docs/image-spec.zh-CN.md:122`；polaristerm `src/main/hue.ts:1096`；`src/renderer/src/HuePanel.tsx:168-169` |
| C-04 | 在「HUE 面板」选择「构建镜像」，来源可以是「从设备采集」 | 面板在 PolarisTerm 里，不在本仓库；面板的构建不传上下文目录，没有「从设备采集」 | ohpcd-hue `docs/image-spec.zh-CN.md:118-121`；polaristerm `src/renderer/src/HuePanel.tsx:169` |
| C-05 | 构建完成后「镜像注册到 HUE 仓库」，镜像可以从仓库重新取得 | 没有这样的仓库；镜像只记录在本机的 `meta/images.json` 里 | ohpcd-hue `docs/image-spec.zh-CN.md:129`、`:150`；polaristerm `src/main/hue.ts:56`、`:102-104` |
| C-06 | 镜像元数据是 `meta/manifest.json`，含标签、创建时间、工具清单、签名摘要 | PolarisTerm 记录的是 `meta/images.json`，字段里没有工具清单和签名摘要 | ohpcd-hue `docs/image-spec.zh-CN.md:50`；polaristerm `src/main/hue.ts:31-42`、`:56` |
| C-07 | 镜像存放在设备的 `/data/storage/el2/base/files/hue/roots/<编号>/` 和用户主目录下的 `.hue/<标签>/` | PolarisTerm 的代码把镜像放在应用数据目录下的 `hue/`，交互环境的私有目录是其中的 `shells/<标签>`；两处不一致，没有解决 | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`；polaristerm `src/main/index.ts:1577`；`src/main/hue.ts:524`、`:842`；公司总体架构仓库的记录 |
| C-08 | 路径转换规则表写「其余：透传，原路径」 | 代码把系统目录白名单之外的其余路径都翻译进镜像根目录 | ohpcd-hue `docs/image-spec.zh-CN.md:93`；`runtime/hue_path.c:190-210` |
| C-09 | 应用数据目录「屏蔽」，访问返回 `EACCES`；「应用沙箱屏蔽（不可访问）」 | `hue-init` 没有屏蔽逻辑；屏蔽名单只在垫片里 | ohpcd-hue `docs/image-spec.zh-CN.md:92`、`:141`；`runtime/hue_shim.c:43-47`、`:77`；`runtime/hue_init.c`、`runtime/hue_path.c`（两个文件全文都没有屏蔽名单） |
| C-10 | 覆盖层的读、写时复制、删除标记、目录合并 | `hue-init` 只做「上层有就用上层，否则镜像里有就用镜像，否则写进上层」；写时复制、删除标记、目录合并只在垫片里 | ohpcd-hue `docs/image-spec.zh-CN.md:95-103`；`runtime/hue_path.c:132-149`；`runtime/hue_shim.c:85-148`、`:335-400` |
| C-11 | 防篡改：部署后去掉写权限；`~/.hue` 是只读区域，运行时拒绝写入；镜像激活时校验 sha256 | 本仓库的代码里都没有；`hue-init` 对 `~/.hue` 只做路径映射 | ohpcd-hue `docs/image-spec.zh-CN.md:143-150`；`runtime/hue_path.c:150-153` |
| C-12 | 基础工具「拷贝设备系统二进制」再签名 | PolarisTerm 的代码注释记着相反的实测结果：系统二进制的拷贝副本无法执行 | ohpcd-hue `docs/image-spec.zh-CN.md:68`；polaristerm `src/main/hue.ts:1343-1345`、`:1265-1267` |
| C-13 | 变更记录 | 只有模板和 Unreleased 一节（记拆分、批次 1 的改动和 PB-24），没有 0.1.0 的条目 | ohpcd-hue `CHANGELOG.md:1-51` |
| C-14 | 运行时的测试 | 路径转换部分已有单元测试：`tests/test_hue_path.c` 由 `scripts/test_host.sh` 用 gcc 编译并运行，在 d5b05ed 上是 61 个用例、192 个输入，覆盖读配置（含值放不下时的返回值和写到标准错误的那一行）和路径转换（含 `getcwd` 用的反向翻译），不覆盖跟踪部分；在 3bc8be7 上持续集成也运行这些测试，在托管运行机上的结果还没有看到 | ohpcd-hue `tests/test_hue_path.c`；`scripts/test_host.sh:64-78`；`.github/workflows/ci.yml:28` |

镜像规范与代码不一致的地方，架构师正在另行评审；这里只列出对照结果。

## 4. 需求清单

优先级分三种：必须、应当、可以。现状分三种：已有、部分、缺口。括号里写现在实现在哪里。

| 编号 | 需求 | 优先级 | 现状 |
|---|---|---|---|
| REQ-01 | 运行任务 | 必须 | 已有（本仓库） |
| REQ-02 | 路径转换规则 | 必须 | 部分 |
| REQ-03 | 系统调用的覆盖范围 | 应当 | 部分 |
| REQ-04 | 支持的平台范围 | 应当 | 部分 |
| REQ-05 | 镜像导入 | 必须 | 已有（PolarisTerm） |
| REQ-06 | 镜像构建 | 必须 | 已有（PolarisTerm） |
| REQ-07 | 镜像格式、元数据与存放位置 | 必须 | 缺口 |
| REQ-08 | 镜像校验 | 必须 | 部分 |
| REQ-09 | 镜像的导出、删除与回收 | 应当 | 已有（PolarisTerm） |
| REQ-10 | `hue-init` 的签名 | 必须 | 已有（本仓库） |
| REQ-11 | 镜像内可执行文件的签名 | 必须 | 部分 |
| REQ-12 | 签名材料与口令的保护 | 必须 | 已有（本仓库） |
| REQ-13 | 版本号与变更记录 | 必须 | 部分 |
| REQ-14 | 分发方式 | 必须 | 部分 |
| REQ-15 | 可复现的构建与产物清单 | 应当 | 部分 |
| REQ-16 | 与宿主应用的接口 | 必须 | 部分 |
| REQ-17 | `libhueshim.so` 的去留 | 必须 | 部分 |
| REQ-18 | 宿主应用的取用流程 | 应当 | 已有（PolarisTerm） |
| REQ-19 | 文档与代码一致 | 必须 | 缺口 |
| REQ-20 | 文档中英文成对 | 必须 | 已有（本仓库） |
| REQ-21 | 运行时的测试 | 必须 | 部分 |
| REQ-22 | 构建产物的核对 | 应当 | 已有（本仓库） |
| REQ-23 | 日志与排错 | 应当 | 部分 |
| REQ-24 | 边界说明 | 必须 | 部分 |
| REQ-25 | 引擎逻辑的分层与迁入 | 应当 | 缺口 |

### 4.1 运行任务与路径转换

**REQ-01 运行任务**　优先级：必须　现状：已有（本仓库）

- 说明：以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用进入时改写路径参数。
- 验收标准：不带命令时打印用法并以 1 退出；退出码与被跟踪程序相同；被信号终止时是 128 加信号编号；用 `fork`、`clone` 产生的子进程同样被跟踪。
- 依据：ohpcd-hue `runtime/hue_init.c:263-297`、`:300-366`；`docs/how-it-works.zh-CN.md:22-39`。

**REQ-02 路径转换规则**　优先级：必须　现状：部分

- 说明：按工作原理文档 2.4 节的 11 条规则，把绝对路径翻译到镜像目录或任务的私有目录；相对路径不改写。
- 验收标准：每条规则至少有一个自动化用例；工作原理文档的规则表与代码逐条对应；镜像规范第四节的规则表与代码一致。
- 依据：ohpcd-hue `runtime/hue_path.c:120-215`；`docs/how-it-works.zh-CN.md:82-94`；`docs/image-spec.zh-CN.md:82-93`（与代码不一致，见 C-08、C-09）。

**REQ-03 系统调用的覆盖范围**　优先级：应当　现状：部分

- 说明：写明带路径参数的系统调用（现在列了 11 个，其中 `symlinkat` 实际没有参数被改写）和只在返回时处理的 `getcwd`；对不改写的参数（`renameat` 的新路径、`symlinkat` 的链接路径、`linkat`、`truncate`）说明影响。
- 验收标准：文档的表格与代码里的处理分支一致；每个列出的系统调用有自动化用例；已知不改写的情形写进已知限制。
- 依据：ohpcd-hue `runtime/hue_init.c:234-261`；`docs/how-it-works.zh-CN.md:43-60`。

**REQ-04 支持的平台范围**　优先级：应当　现状：部分

- 说明：写明运行时支持的处理器架构（AArch64）、目标系统（HarmonyOS，musl）和构建环境；在不支持的平台上给出清楚的失败方式。
- 验收标准：README 写明支持范围；「系统调用编号只覆盖一种架构」在文档里写明。
- 依据：ohpcd-hue `runtime/hue_init.c:79-93`；`docs/build.zh-CN.md:26-29`；`README.zh-CN.md:5`。

### 4.2 镜像

**REQ-05 镜像导入**　优先级：必须　现状：已有（PolarisTerm）

- 说明：能从镜像仓库拉取镜像，也能从 tar 归档导入（`docker save` 格式、OCI 布局、没有清单的根文件系统归档）。
- 验收标准：每种来源都有成功和失败两种情况的记录；导入后镜像出现在镜像列表里，带有层、环境变量和工作目录。
- 依据：polaristerm `src/main/hue.ts:464-536`、`:540-601`；`docs/architecture.zh-CN.md:117`。

**REQ-06 镜像构建**　优先级：必须　现状：已有（PolarisTerm）

- 说明：用 Dockerfile 指令的一个子集构建镜像，不支持的指令跳过并报告；`RUN` 经 `hue-init` 在镜像里执行。
- 验收标准：支持的指令清单在文档和代码里一致；`FROM scratch` 之后使用 `RUN` 时给出明确的错误；构建出的镜像能直接运行。
- 依据：polaristerm `src/main/hue.ts:1120-1223`、`:1167-1194`；`docs/known-limitations.zh-CN.md:55`（清单与代码有出入，见 6.4 节 P-2）。

**REQ-07 镜像格式、元数据与存放位置**　优先级：必须　现状：缺口

- 说明：镜像规范写的格式、元数据和存放位置与实际实现一致。
- 验收标准：镜像规范里的存放位置、元数据文件、格式与代码一致，或者标明是规划；架构仓库登记的「HUE 镜像的存放位置」可以结案。
- 依据：ohpcd-hue `docs/image-spec.zh-CN.md:47-62`；polaristerm `src/main/index.ts:1577`；`src/main/hue.ts:31-42`；公司总体架构仓库的记录。

**REQ-08 镜像校验**　优先级：必须　现状：部分

- 说明：导入镜像时核对内容摘要；并明确运行镜像之前是否重新校验。
- 验收标准：从镜像仓库拉取时，摘要不符的数据块被拒绝；从 tar 导入时记录每一层的摘要；从通用制品仓拉取时，条目没有摘要的情况有明确处理；「运行前是否校验」有结论并写进文档。
- 依据：polaristerm `src/main/hue.ts:356-380`、`:513-521`、`:586-591`、`:421-427`；ohpcd-hue `docs/image-spec.zh-CN.md:51`、`:149`（写了校验，没有实现）。

**REQ-09 镜像的导出、删除与回收**　优先级：应当　现状：已有（PolarisTerm）

- 验收标准：导出的归档能在另一台设备上导入；删除镜像后它的根目录被删除；回收不影响仍在使用的镜像。
- 依据：polaristerm `src/main/hue.ts:296-326`、`:1547-1555`、`:1320-1340`。

### 4.3 签名

**REQ-10 `hue-init` 的签名**　优先级：必须　现状：已有（本仓库）

- 说明：`scripts/build.sh --sign` 给 `hue-init` 签名并另存为 `dist/hue-init.signed`；签名后读回核对；证书变量不齐时停止，不退回自签。
- 验收标准：读回的签名方式与预期不符时脚本失败；证书变量缺任何一个时返回码是 5；脚本的输出里不出现口令。
- 依据：ohpcd-hue `scripts/build.sh:204-258`；`docs/build.zh-CN.md:54-98`。

**REQ-11 镜像内可执行文件的签名**　优先级：必须　现状：部分

- 说明：镜像里的每个可执行文件用用户证书签名，镜像自带所需的工具（平台约束）。
- 验收标准：镜像规范写明怎样检查签名；制作镜像的流程里有核对签名这一步，并留下记录。
- 依据：ohpcd-hue `docs/image-spec.zh-CN.md:9-10`、`:105-113`；polaristerm `docs/known-limitations.zh-CN.md:56`。

**REQ-12 签名材料与口令的保护**　优先级：必须　现状：已有（本仓库）

- 验收标准：证书与口令只从环境变量读；仓库里没有签名材料；提交前扫描能拦住误提交。
- 依据：ohpcd-hue `scripts/build.sh:22-27`、`:239-251`；`.gitignore:8-17`；`scripts/scan_before_commit.py:16-21`。

### 4.4 版本与分发

**REQ-13 版本号与变更记录**　优先级：必须　现状：部分

- 说明：每次发布更新 `VERSION` 和 `CHANGELOG.md`。
- 验收标准：`CHANGELOG.md` 有 0.1.0 的条目；之后每次发布都有对应的条目。
- 依据：ohpcd-hue `VERSION:1`；`CHANGELOG.md:1-51`。

**REQ-14 分发方式**　优先级：必须　现状：部分（等老板决定，见 8.3 节）

- 说明：宿主应用按「版本 + SHA-256」取用 `hue-init` 和 `libhueshim.so`；是否提供正式的下载地址或 Release 要有结论。
- 验收标准：PolarisTerm 的 `deps/hue.json` 记录的版本和 SHA-256 对应本仓库的某一次发布；在没有本地构建目录的电脑上也能按文档取得产物（如果决定提供下载地址）。
- 依据：polaristerm `deps/hue.json:3-6`；`tools/stage-hue.ps1:1-17`；`docs/build.zh-CN.md:88-95`；ohpcd-hue `docs/build.zh-CN.md:112-113`。

**REQ-15 可复现的构建与产物清单**　优先级：应当　现状：部分

- 说明：每次构建写出 `SHA256SUMS`；同一源码、同一个 DevEco Studio 下重新构建得到相同的 SHA-256。
- 验收标准：连续两次构建的 `SHA256SUMS` 相同；发布记录写明所用的 DevEco Studio 版本。
- 依据：ohpcd-hue `scripts/build.sh:288-295`；`docs/build.zh-CN.md:114`（SHA-256 与编译所用的 DevEco Studio 有关）。

### 4.5 与宿主应用的接口

**REQ-16 与宿主应用的接口**　优先级：必须　现状：部分

- 说明：`hue-init` 的命令行、环境变量和退出码是宿主应用依赖的接口；改动时在同一个合并请求里更新文档，并提前告知 PolarisTerm。
- 验收标准：接口有专门的文档小节；环境变量与退出码的增、删、改都有记录；PolarisTerm 运行任务、打开终端、执行构建这三处的调用方式与文档一致。
- 依据：ohpcd-hue `runtime/hue_init.c:13-19`；`docs/how-it-works.zh-CN.md:106-116`；polaristerm `src/main/hue.ts:749-780`、`:860-865`、`:1180-1186`。

**REQ-17 `libhueshim.so` 的去留**　优先级：必须　现状：部分（等老板决定，见 8.2 节）

- 说明：明确继续随安装包分发，还是停止分发。
- 验收标准：文档、构建脚本、PolarisTerm 的取用记录三处一致；如果决定停止分发，安装包里不再有这个文件。
- 依据：ohpcd-hue `README.zh-CN.md:12`；polaristerm `src/main/hue.ts:750-761`；`deps/hue.json:18-23`；`docs/known-limitations.zh-CN.md:54`。

**REQ-18 宿主应用的取用流程**　优先级：应当　现状：已有（PolarisTerm）

- 验收标准：取用脚本在找不到产物、或产物的 SHA-256 与记录不符时停止构建，并说明原因。
- 依据：polaristerm `tools/stage-hue.ps1:1-17`；`docs/build.zh-CN.md:88-95`。记录的 SHA-256 是否与本仓库当前源码的构建结果对应，没有核实（第 9 节）。

### 4.6 文档、测试、日志

**REQ-19 文档与代码一致**　优先级：必须　现状：缺口（以哪一方为准等老板决定，见 8.6 节）

- 说明：文档只写代码确实做了的事；规范里写了但没有实现的内容，改正或者标明是规划。
- 验收标准：3.3 节列出的每一项都有处理结果（改正、标明规划或删除）；架构师对镜像规范的评审结论得到落实。
- 依据：ohpcd-hue `CONTRIBUTING.zh-CN.md:63`；本文 3.3 节。

**REQ-20 文档中英文成对**　优先级：必须　现状：已有（本仓库）

- 验收标准：`docs/` 下每份文档有中英文两份，小节与顺序相同；改了其中一份，同一个合并请求里改另一份。
- 依据：ohpcd-hue `CONTRIBUTING.zh-CN.md:61`。

**REQ-21 运行时的测试**　优先级：必须　现状：部分

- 说明：读配置（含值放不下时返回非 0 并打印一行的情形，E-28 到 E-30）、路径转换规则和 `getcwd` 用的反向翻译已有单元测试（`tests/test_hue_path.c`，由 `scripts/test_host.sh` 用 gcc 编译并运行，不需要 DevEco Studio，在 d5b05ed 上是 61 个用例、192 个输入）；跟踪部分（系统调用进入时的改写、`getcwd` 返回时写回、退出码、信号、子进程）还没有自动化测试，要在有 DevEco Studio 的机器上编译、在设备上运行。
- 验收标准：每条转换规则有对应用例（已有）；测试能用一条命令运行（路径转换部分已满足：`scripts/test_host.sh`）；跟踪部分在设备上有自动化用例；持续集成运行宿主侧的测试（已加进持续集成的配置，在托管运行机上的结果还没有看到）；测试结果写进合并请求。
- 依据：ohpcd-hue `tests/test_hue_path.c`；`scripts/test_host.sh:64-78`；`.github/workflows/ci.yml:28`（持续集成运行宿主侧的测试，不编译）。

**REQ-22 构建产物的核对**　优先级：应当　现状：已有（本仓库）

- 验收标准：架构、类型、依赖的共享库、导出的符号、符号表五项都核对；有一项不符时不写进 `dist/`。
- 依据：ohpcd-hue `scripts/build.sh:125-188`、`:277`。

**REQ-23 日志与排错**　优先级：应当　现状：部分

- 说明：`hue-init` 的调试日志有开关；翻译结果放不下、或路径长到在 `PATH_MAX` 之内找不到结尾时不改写，并向标准错误打印一行日志（不受开关控制）；配置值放不下时不启动被跟踪的程序，向标准错误打印一行写明变量名（A-04、A-05）；宿主应用能把一次任务和它的日志对应起来；常见问题有排错说明。
- 验收标准：打开开关后能看到每一次路径改写；任务的输出和退出码能在宿主应用里查到；排错文档覆盖「看不到镜像里的文件」「终端启动失败」等问题。
- 依据：ohpcd-hue `runtime/hue_path.c:57-59`、`:69-75`；`runtime/hue_init.c:145-149`、`:159`；polaristerm `src/main/hue.ts:766-768`、`:797-810`、`:1559`；`docs/troubleshooting.zh-CN.md:43`、`:72-77`。

**REQ-24 边界说明**　优先级：必须　现状：部分（HUE 是否作为安全边界等老板决定，见 8.5 节）

- 说明：文档写明 HUE 不承诺什么（第 5 节）；本仓库的 README 也要写。
- 验收标准：README 有一节写明 HUE 不是安全边界；镜像规范不再出现「屏蔽」「只读」这类没有实现的说法。
- 依据：polaristerm `docs/security.zh-CN.md:108`；`src/main/hue.ts:891-893`；ohpcd-hue `docs/image-spec.zh-CN.md:141`、`:148`。

### 4.7 引擎逻辑

**REQ-25 引擎逻辑的分层与迁入**　优先级：应当　现状：缺口（时间和形态等老板决定，见 8.1 节）

- 说明：导入、构建、运行、终端这些引擎逻辑现在在 PolarisTerm 的主进程里；按已经确认的方案，分层之后作为第二步进入本仓库。
- 验收标准：迁入后本仓库有引擎部分的模块说明和测试；PolarisTerm 经明确的接口使用引擎；两边的文档同步更新。
- 依据：公司总体架构仓库的决定记录和模块划分记录；polaristerm `src/main/hue.ts:1-12`。

## 5. 非目标与边界

以现有文档和代码为准，HUE 现在不承诺下面这些事。

- **不是安全边界。** HUE 环境以应用自己的权限运行，不使用挂载点、叠加文件系统或 chroot；程序能看到镜像里的文件，是因为 `hue-init` 改写了它发出的系统调用的路径参数（polaristerm `docs/security.zh-CN.md:108`）。PolarisTerm 写进环境的帮助文字也说明：环境里能看到设备的进程表，没有 CPU 和内存配额，网络直接使用设备的网络协议栈（polaristerm `src/main/hue.ts:891-893`）。
- **不隔离主目录。** 路径以真实主目录开头时，除 `usr/local` 和 `.hue` 之外都不转换；没有设置 `HUE_IMAGE_ROOT` 时 `.hue` 这一条也不转换（ohpcd-hue `runtime/hue_path.c:150-158`）。交互终端里的 `HOME` 就是设备上真实的 `HOME`（polaristerm `src/main/hue.ts:853`）；一次性任务的 `HOME` 是任务的私有目录（polaristerm `src/main/hue.ts:677`、`:763`）。
- **只转换绝对路径。** 相对路径不改写（ohpcd-hue `docs/how-it-works.zh-CN.md:65`）。
- **只处理列出的系统调用。** 工作原理文档 2.2 节表格之外的系统调用不处理（ohpcd-hue `docs/how-it-works.zh-CN.md:43`）。
- **暂存区写不进去时保留原路径。** 翻译后的路径写不进被跟踪进程的栈时，程序按原来的路径继续运行（ohpcd-hue `docs/how-it-works.zh-CN.md:66`）。
- **不提供系统的 C 库和动态链接器。** 系统的 libc 和动态链接器不放进镜像，镜像里的程序使用系统的这一份（ohpcd-hue `docs/how-it-works.zh-CN.md:197`）。
- **构建只支持一部分指令。** 只支持 `FROM`、`RUN`、`COPY`、`ADD`、`ENV`、`WORKDIR`、`LABEL`、`ARG`，其他指令跳过并报告（polaristerm `docs/known-limitations.zh-CN.md:55`）。
- **`libhueshim.so` 不参与运行任务。** 这个平台的 C 库上 `LD_PRELOAD` 不起作用，任务只经 `hue-init` 运行（polaristerm `docs/known-limitations.zh-CN.md:54`）。
- **不代替 Runner 的隔离。** 两者现在没有关系（第 6.2 节）。
- **构建结果不保证跨工具链一致。** 两个产物的 SHA-256 与编译所用的 DevEco Studio 有关（ohpcd-hue `docs/build.zh-CN.md:114`）；构建脚本不检查签名后的 `hue-init` 能不能在设备上运行（ohpcd-hue `docs/build.zh-CN.md:98`）。

## 6. 与相关产品线的关系

### 6.1 PolarisTerm

PolarisTerm 是 HUE 现在唯一的宿主应用。它取用本仓库的两个产物，引擎逻辑在它的主进程里，界面是它的 HUE 面板。两个仓库之间按「版本 + SHA-256」引用产物，不用子模块，也不保存源码副本（公司总体架构仓库的决定记录）。PolarisTerm 的文档把运行时的路径转换归到本仓库（polaristerm `docs/architecture.zh-CN.md:114`）。

### 6.2 ohpcd-runner

用关键字 hue（不分大小写）检索 ohpcd-runner、ohpcd-ai、ohpcd-kernel、ohpcd、ohpcd-platform、ohpcd-ci、ohpcd-artifacts 七个仓库的被跟踪文件，结果是：

| 仓库 | 结果 |
|---|---|
| ohpcd-runner | 没有出现 |
| ohpcd-ai、ohpcd-kernel、ohpcd、ohpcd-ci | 只有校验和、测试数据里碰巧含有这几个字母的行，不是对 HUE 的引用 |
| ohpcd-platform、ohpcd-artifacts | 有实质引用，见 6.3 节 |

Runner 的源码里没有 hue。架构仓库的图稿也记着：Runner 的强隔离在 Linux 上靠别的机制实现，不靠 HUE；鸿蒙上构建的 Runner 按缺省申报降级运行（公司总体架构仓库的图稿）。Runner 的任务是否在 HUE 环境里运行，等老板决定（8.4 节）。

### 6.3 ohpcd 平台

制品清单的类别里有一类是 `image`，说明文字是「HUE 镜像」（ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`）。制品的版本条目带有 `hue_meta` 字段（ohpcd-artifacts `internal/readers/portal.go:147-148`；ohpcd-platform `server/internal/routes/resources/runtimes.go:405-407`）。PolarisTerm 的引擎从通用制品仓拉取镜像时读取这两个字段里的 shell 和环境变量（polaristerm `src/main/hue.ts:382-445`）。除此之外，关键字检索没有找到平台调用 HUE、或 HUE 调用平台的地方。

引用文件数的核对方法（2026-12-29，在 ohpcd-platform 7ebbf84c 和 ohpcd-artifacts 8fda841 的被跟踪文件里）：用关键字 `hue_meta`、`hue-init`、`ohpcd-hue`、「HUE 镜像」、「HUE 容器」检索（区分大小写），再逐条看命中的内容。ohpcd-platform 命中 8 个文件：服务端的接口实现、它的测试和测试数据、生成测试数据的脚本、一份接口说明（共 5 个），以及网页里镜像下载页的页面文件、镜像目录面板和页面索引（共 3 个）；ohpcd-artifacts 命中 2 个文件，就是上面提到的两处。如果只用 hue 一个词不分大小写检索，ohpcd-platform 会命中 18 个文件，多出的 10 个是界面配色里的色相（hue）和三个图片文件，不是对 HUE 的引用。

### 6.4 需要其他产品线配合的事项

这些事项由总调度转达，本产品线不直接到别的产品线的任务下留言。

| 编号 | 对方 | 要做什么 | 为什么 | 依据 |
|---|---|---|---|---|
| P-1 | PolarisTerm | 核对 `deps/hue.json` 记录的两个产物的 SHA-256 与本仓库哪一次构建对应，并把结果告诉本产品线 | 产物与编译所用的 DevEco Studio 有关，现在没有发布记录可以对照 | polaristerm `deps/hue.json:14-15`、`:23-24`；ohpcd-hue `docs/build.zh-CN.md:114` |
| P-2 | PolarisTerm | 把文档里「构建支持的指令」改成与代码一致：代码还处理 `SHELL`，并记录 `USER` | 文档列了 8 个指令，代码处理的不是这 8 个 | polaristerm `docs/known-limitations.zh-CN.md:55`；`docs/architecture.zh-CN.md:118`；`src/main/hue.ts:1212-1216` |
| P-3 | PolarisTerm | 与本产品线一起确定镜像的存放位置，并写进两边的文档 | 镜像规范和 PolarisTerm 的写法不一致，没有解决 | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`；polaristerm `src/main/index.ts:1577`；公司总体架构仓库的记录 |
| P-4 | PolarisTerm | 确认一次性任务（`hueRun`）是不是仍然保留的产品功能：保留就在界面上提供入口，不保留就说明接口只供内部使用 | 接口在主进程和预加载脚本里都有，界面代码里没有找到调用它的地方 | polaristerm `src/main/hue.ts:1556`；`src/preload/index.ts:142-143` |
| P-5 | PolarisTerm | 老板对 `libhueshim.so` 做出决定后，同步修改取用记录和构建脚本 | 现在安装包里带着这个文件，运行任务时不用它 | polaristerm `deps/hue.json:18-23`；`src/main/hue.ts:750-761` |
| P-6 | PolarisTerm | 引擎逻辑迁入本仓库时（如果决定迁入），按新接口改为取用本仓库的引擎，并更新它的架构文档 | 引擎逻辑现在在它的主进程里 | 公司总体架构仓库的决定记录；polaristerm `docs/architecture.zh-CN.md:114-120` |
| P-7 | PolarisTerm | 导入或部署镜像时去掉镜像目录的写权限（镜像规范第八节已经有这个要求） | 对 `~/usr/local` 之下、上层目录没有而镜像里有的文件，任务现在的写入和删除会直接改动所有任务共用的镜像；去掉写权限后这类写入以 `EACCES` 失败。这一步不依赖任何待决定的事项；覆盖层要不要搬进跟踪器等 8.6 节的决定 | 修复方案第 2 节 PB-10、第 7.5 节；ohpcd-hue `docs/image-spec.zh-CN.md:147`；本文 3.3 节 C-11 |
| P-8 | PolarisTerm | `.hue-bin/hue-init` 缺失时按决定修改任务的行为：任务也报错，或者在任务记录和日志里标明「这次任务没有经过翻译」 | 现在同一情况下任务直接用系统的 shell 运行、不做路径转换，终端会话却报错，两者不一致；行为怎样改等本文 8.7 节的决定 | 本文 8.7 节；修复方案第 7.3 节、第 7.5 节；polaristerm `src/main/hue.ts:730-830` |
| P-9 | PolarisTerm | 如果决定在导入时改写链接：导入镜像时把指向绝对路径的符号链接改写成相对链接 | 镜像里指向绝对路径的符号链接在 HUE 里解析到设备上的路径，程序找不到文件；要不要在导入时改写等本文 8.8 节的决定 | 本文 8.8 节；修复方案第 7.2 节、第 7.5 节 |
| P-10 | PolarisTerm | 运行时的下一个版本签名之后，更新 `deps/hue.json` 里的版本和 SHA-256，并保留上一个版本的产物以便回退 | 修复方案建议缺陷修复集中到下一个次版本一次发布，一次签名、一次更新取用记录；没有上一个版本的产物，回退就做不了。发布方式与本文 8.3 节有关 | 修复方案第 4.5 节、第 7.5 节；发布流程第 8 节；polaristerm `deps/hue.json:3-26` |
| R-1 | ohpcd-runner | 老板对「Runner 的任务是否在 HUE 环境里运行」做出决定后，告知有没有必须在容器镜像里运行的任务 | 现在两边没有往来，是否需要使用取决于任务的需要 | 6.2 节 |
| R-2 | ohpcd-runner | 如果决定使用：按 `hue-init` 的命令行和环境变量启动任务，并确认被跟踪的外层程序是用户签名的二进制 | PolarisTerm 的代码注释把它记为经 `hue-init` 运行的前提 | ohpcd-hue `runtime/hue_init.c:13-19`；polaristerm `src/main/hue.ts:721-723` |
| A-1 | ohpcd-artifacts、ohpcd-platform | 与本产品线、PolarisTerm 一起写明 `image` 类制品的清单格式：`hue_meta` 有哪些字段、是否必填 | 现在 `hue_meta` 的字段只在 PolarisTerm 的代码里出现，制品清单的格式说明里只有一句「image=HUE 镜像」 | ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`；polaristerm `src/main/hue.ts:390`、`:432-441` |
| A-2 | ohpcd-artifacts | 明确 `image` 类制品的版本条目是否必须带 `sha256` | PolarisTerm 只在条目带有摘要时才比对 | polaristerm `src/main/hue.ts:421-427` |

## 7. 路线建议

按先后排列。「要先等老板决定」的步骤同时写出对应第 8 节里的小节编号。

| 顺序 | 要做的事 | 对应需求 | 要不要先等老板决定 |
|---|---|---|---|
| 1 | 把镜像规范里与代码不一致的地方改正，或者标明是规划；先等架构师的评审结论 | REQ-07、REQ-19、REQ-24 | 需要：8.6 节 |
| 2 | 在 README 里写明支持范围和边界；把本文件加进 README 的文档表；补上 0.1.0 的变更记录 | REQ-04、REQ-13、REQ-24 | 不需要 |
| 3 | 路径转换规则的自动化测试已有（`scripts/test_host.sh`，在本机运行）；再为系统调用的改写建立自动化测试，在有 DevEco Studio 的机器上编译、在设备上运行 | REQ-02、REQ-03、REQ-21 | 不需要（在哪台电脑上运行、真机和签名材料怎样安排，见本节末尾） |
| 4 | 与 PolarisTerm 对齐：镜像的存放位置、构建支持的指令、一次性任务的去留（6.4 节 P-2 到 P-4） | REQ-06、REQ-07、REQ-16 | 不需要，由总调度转达 |
| 5 | 写出 `hue-init` 接口的版本约定：哪些改动需要提前告知宿主应用 | REQ-16 | 不需要 |
| 6 | 确定引擎逻辑的分层方案，然后迁入本仓库 | REQ-25 | 需要：8.1 节 |
| 7 | 按 `libhueshim.so` 的决定修改构建脚本、文档和取用记录 | REQ-17 | 需要：8.2 节 |
| 8 | 建立正式的发布渠道，或者明确继续从本地构建目录取用 | REQ-14、REQ-15 | 需要：8.3 节 |
| 9 | 如果决定 Runner 使用 HUE：与 Runner 产品线一起定义接口和验收 | 6.4 节 R-1、R-2 | 需要：8.4 节 |

出安装包和真机核对现在只能在有 Windows 和签名材料的电脑上做，放在哪台电脑上做还没有定（8.11 节）；真机核对由谁做、签名材料怎样安排，也没有定（8.12 节）。第 3 步的测试如果要覆盖真机，也受这两项影响。

## 8. 需要老板决定的事项

每项末尾的「对应的章节」注明同一件事在[现状架构](architecture.zh-CN.md)、[修复方案](fix-plan.zh-CN.md)、[测试方案](testing.zh-CN.md)和[发布流程](release.zh-CN.md)里的位置，方便互相查找；写「没有对应项」的，表示那份文档没有列这一项。

### 8.1 引擎逻辑是否以及何时从 PolarisTerm 迁入本仓库，做成什么形态

- **背景。** 2026-12-20 已经确认：ohpcd-hue 分两步迁入，这次只搬运行时（两个 C 源文件）和镜像规范，引擎逻辑分层之后作为第二步进入，时间另行安排（公司总体架构仓库的决定记录）。引擎逻辑现在在 PolarisTerm 主进程的 `src/main/hue.ts` 里，1,578 行（公司总体架构仓库的记录；3.2 节 B-01）。老板 12-29 的指示说这个仓库「是二进制形式」「构成比较像 runner」。
- **选项。**
  1. 不迁。本仓库只放运行时，引擎逻辑留在 PolarisTerm。
  2. 迁入，做成独立的引擎程序：随安装包分发，PolarisTerm 经命令行或进程间接口使用它。它也要像 `hue-init` 一样构建、签名和取用（REQ-10、REQ-14），发布流程和 PolarisTerm 的取用记录都要多一项产物。
  3. 迁入，做成 PolarisTerm 引用的代码库（模块或软件包），不单独分发。
- **建议。** 按已经确认的方案迁入。形态上先由架构师提出分层方案再定；从老板的指示和「其他应用也可能使用」来看，选项 2 更符合，但它的成本最高，需要先有分层方案和工作量估计。
- **拖着不决定的影响。** 引擎代码继续留在应用仓库里：本仓库的文档和测试覆盖不到引擎；PolarisTerm 以外的应用无法使用引擎；8.4 节的决定也没有前提。
- **对应的章节。** 现状架构 9.4 节；修复方案、测试方案和发布流程里没有对应项。

### 8.2 `libhueshim.so` 是继续随安装包分发，还是停止分发

- **背景。** 本仓库构建这个产物（ohpcd-hue `scripts/build.sh:276`），PolarisTerm 把它放进安装包的两个位置（polaristerm `deps/hue.json:18-23`）。PolarisTerm 的文档写明：这个平台的 C 库上 `LD_PRELOAD` 不起作用，任务只经 `hue-init` 运行，`libhueshim.so` 不参与（polaristerm `docs/known-limitations.zh-CN.md:54`）；运行任务时代码会删掉 `LD_PRELOAD` 和垫片用的环境变量（polaristerm `src/main/hue.ts:750-761`）。但引擎里仍然保留着设置 `LD_PRELOAD` 的分支，只有跟踪模式会把它删掉，不经 `hue-init` 运行时这些变量会留在环境里（polaristerm `src/main/hue.ts:678-702`、`:756-761`）。发布流程规定：这一项决定之前，发布的每个版本都带着它；决定停止分发时，要先评审通过两类改动，再发布不带它的版本——本仓库的构建脚本不再编译和核对它，PolarisTerm 同步修改取用记录和取用脚本；取用脚本现在要求记录里至少有两个文件，只删掉记录里的一项会使它停止（发布流程第 5.3 节）。垫片里一个已知缺陷（把空指针传给 `stat`）要不要修，也等这一项（修复方案第 4.3 节）。
- **选项。**
  1. 停止分发：PolarisTerm 不再把它放进安装包；本仓库保留源码，是否删除另行评审。
  2. 继续随安装包分发，在文档里写明它现在不参与运行任务。
  3. 继续分发，并在某些场景下恢复使用。
  4. 保留源码，但构建脚本不再默认编译它，需要时作为可选产物（现状架构 9.3 节的选项 2）。
- **建议。** 选项 1。它不参与运行任务，继续分发只会增加安装包的体积和核对的工作量；源码的去留交给架构师评审镜像规范时一起看。
- **拖着不决定的影响。** 每次发布都要构建、核对、打包一个没有使用的文件；本仓库的 README 说它是运行时的一部分，PolarisTerm 的文档说它不参与，两边的说法继续不一致；修复方案第 5 节的批次 7 排不进计划。
- **对应的章节。** 现状架构 9.3 节；修复方案第 1.1 节、第 4.3 节、第 5 节批次 7；发布流程第 5.3 节、第 9 节的 D-4；测试方案 7.4 节。

### 8.3 是否建立正式的发布渠道

- **背景。** 2026-12-20 确认两个仓库之间按「版本 + SHA-256」引用产物，第一个 Release 之前从本机同级目录的构建结果取（公司总体架构仓库的决定记录）。PolarisTerm 的 `deps/hue.json` 没有记录下载地址，只能从环境变量指明的目录、旁边的本地构建目录或缓存目录取用（polaristerm `deps/hue.json:5`；`docs/build.zh-CN.md:92-95`）。推送、打标签、建 Release 都要等用户同意（公司总体架构仓库的决定记录）。2026-12-29 两个仓库第一次推送到 GitHub，没有打标签，也没有建 Release（公司总体架构仓库的决定记录）。发布流程把「要不要建 Release、在取用记录里填下载地址」列为 D-3，并把另外两件事和它放在一起：构建机定下来之前要不要先推送本地 `main`（D-9），第一次发布的版本号和标签名（D-5）。后一件的事由是：取用记录里已经写着 0.1.0，它对应哪一次构建不明，发布流程建议第一次发布不沿用 0.1.0，标签名用 `v` 加版本号（发布流程第 5.4 节）。修复方案建议运行时的缺陷修复集中到下一个次版本（建议 0.2.0）一次发布，一次签名、一次更新取用记录（修复方案第 4.5 节）。
- **选项。**
  1. 维持现状：继续从本机同级目录取用。
  2. 在本仓库建 Release，提供下载地址，PolarisTerm 的 `deps/hue.json` 填上这个地址。
  3. 把运行时作为制品放到公司制品仓里，与 HUE 镜像同一类渠道。
- **建议。** 先维持选项 1，等出安装包和真机核对放在哪台电脑上做确定之后（8.11 节），再改为选项 2。原因是产物的 SHA-256 与编译所用的 DevEco Studio 有关（ohpcd-hue `docs/build.zh-CN.md:114`），签名还取决于签名工具；构建的地方定下来，发布的产物才稳定。第一次发布用新的版本号，不沿用 0.1.0；标签名用 `v` 加版本号（发布流程第 5.4 节的建议）。
- **拖着不决定的影响。** 没有 `ohpcd-hue` 本地构建目录和缓存的电脑无法构建 PolarisTerm；`deps/hue.json` 记录的 SHA-256 没有一次发布可以对应；没有发布记录和归档的产物，出了问题回退不了（发布流程第 8 节）。
- **对应的章节。** 发布流程第 1 节、第 6 节、第 8 节、第 9 节的 D-1、D-3、D-5、D-9；修复方案第 1.1 节的 D-1、D-5、第 4.5 节。发布流程第 9 节的 D-6（取用记录由哪一侧的岗位修改）和 D-8（发布记录和归档的产物放在哪里）是岗位分工和流程上的事，与产品需求无关，这里不列。

### 8.4 PolarisTerm 以外的应用（包括 Runner）是否在 HUE 环境里运行任务

- **背景。** Runner 的源码里没有 hue（6.2 节）。HUE 不是安全边界（第 5 节）；PolarisTerm 的代码注释记着，经 `hue-init` 运行要求被跟踪的外层程序是用户签名的二进制（polaristerm `src/main/hue.ts:721-723`）。Runner 有没有必须使用容器镜像里工具的任务，没有核实。
- **选项。**
  1. 不使用。HUE 只为 PolarisTerm 服务，Runner 保持现有的做法。
  2. 只在 HarmonyOS 上、只在需要容器镜像里工具的任务中使用。
  3. Runner 的任务都在 HUE 环境里运行。
- **建议。** 选项 1。等出现确实需要容器镜像里工具的任务类型，再评估选项 2。
- **拖着不决定的影响。** 影响不大：两边现在没有往来，接口可以继续只按 PolarisTerm 的需要演进；以后如果要用，再补接口约定和验收。
- **对应的章节。** 现状架构、修复方案、测试方案和发布流程里没有对应项。

### 8.5 HUE 是否作为安全边界

- **背景。** HUE 现在不是安全边界：环境以应用自己的权限运行，不使用挂载点、叠加文件系统或 chroot；真实主目录下的路径除 `usr/local` 和 `.hue` 之外都按原路径访问，系统目录白名单之内的路径也不转换（第 5 节、3.3 节 C-08）。镜像规范里却写着「屏蔽」「拒写」这类隔离用语（3.3 节 C-09 到 C-11），读者会以为有隔离。修复方案把四项修复排在「作为安全边界」之后：路径里 `..` 的完整处理、符号链接的解析、相对路径和目录描述符、翻译不了时让系统调用失败而不是按原路径执行。它们会改变程序看到的文件，其中符号链接的处理要先做可行性评估（修复方案第 4.1 节）。
- **选项。**
  1. 明确不作为安全边界：文档如实说明边界（第 5 节、REQ-24），镜像规范里的隔离用语改成对现状的描述；修复方案第 4.1 节的四项不做，写进已知限制。
  2. 作为安全边界：补齐路径规范化、符号链接处理、全部带路径的系统调用和拒绝名单，并给出威胁模型和测试。靠 ptrace 改写路径的做法有固有的上限，能不能达到要求要先评估。
- **建议。** 选项 1。HUE 的定位是让镜像里的软件在设备上运行的环境兼容层（第 1 节）；需要隔离的任务应当走别的机制。第 5 节的边界说明和 8.4 节的建议都以选项 1 为前提。
- **拖着不决定的影响。** 文档不知道按哪种口径写，REQ-19 和 REQ-24 无法结案；每加一项功能都要重新争论隔离到什么程度；用户按镜像规范的理解使用 HUE，可能把不该暴露的文件暴露给任务；修复方案第 4.1 节的四项一直排不进计划。
- **对应的章节。** 现状架构 9.1 节；修复方案第 1.1 节的 D-3、第 4.1 节；测试方案和发布流程里没有对应项。

### 8.6 镜像规范与代码不一致时以哪一方为准

- **背景。** 3.3 节列出 14 处文档提到而实际没有或不一致的地方，多数是镜像规范描述了后来没有实现或改了的做法（REQ-19）。镜像规范 2026-10-15 定稿，`hue-init` 的文件头写的是 2026-10-16 的版本（现状架构 9.2 节）。其中镜像的存放位置一处，规范写了两处，PolarisTerm 实际放在第三处（3.3 节 C-07、6.4 节 P-3）。修复方案里，覆盖层要不要搬进跟踪器、镜像规范第四节的翻译表怎样改，都等这一项（修复方案第 4.2 节、第 6 节）。
- **选项。**
  1. 以代码为准，重写镜像规范：转换规则只在工作原理文档里维护，规范只保留镜像的目录布局、格式和平台约束；没有实现的部分（覆盖层的删除标记、`/etc` 覆盖、屏蔽）标为规划或删去。
  2. 以规范为准，改代码去实现规范里的做法：覆盖层要搬进跟踪器（修复方案第 4.2 节），屏蔽名单和路径的完整解析与 8.5 节的选项 2 是同一批工作。
  3. 两份都保留，各加说明。
- **建议。** 选项 1。镜像的存放位置以 PolarisTerm 的实现为准修改规范（现状架构 9.6 节）。
- **拖着不决定的影响。** 制作镜像的人按规范准备的 `etc/` 用不上；新加入的开发者要靠读代码才知道真实行为；3.3 节的不一致随着两边各自修改继续增加；第 7 节第 1 步和修复方案第 4.2 节不能开始。
- **对应的章节。** 现状架构 9.2 节、9.6 节；修复方案第 1.1 节的 D-4、第 4.2 节、第 6 节；测试方案和发布流程里没有对应项。

### 8.7 `hue-init` 缺失时任务怎样处理

- **背景。** PolarisTerm 运行一次性任务时，如果 `.hue-bin/hue-init` 不存在，就直接用系统的 shell 运行，不做任何路径转换（3.2 节 B-09）；同一情况下终端会话会报错，两者不一致。任务的退出码看起来正常，但它运行在设备的文件系统上（修复方案第 2 节 PB-11、第 7.3 节）。
- **选项。**
  1. 任务也报错，与终端会话一致：任务以明确的错误结束，日志里写明原因。
  2. 保持回退，但在任务记录和日志里标明「这次任务没有经过翻译」。
  3. 保持现状。
- **建议。** 选项 1。这是行为变化，改动在 PolarisTerm 一侧，决定之后由总调度转达（修复方案第 7.5 节）。
- **拖着不决定的影响。** 任务结果不可信的时候，没有任何提示；任务和终端会话在同一情况下的行为继续不一致。
- **对应的章节。** 修复方案第 7.3 节、第 7.5 节；现状架构 5.1 节写了现状；测试方案和发布流程里没有对应项。

### 8.8 镜像里指向绝对路径的符号链接怎样处理

- **背景。** 跟踪器只在系统调用入口改写参数，内核解析符号链接时不再经过它。常见 Linux 发行版的镜像里有大量指向绝对路径的符号链接（例如 `/usr/bin` 下的命令指向 `/etc/alternatives` 下的文件），这些链接在 HUE 里会解析到设备上的路径，程序找不到文件。这是现有做法的边界，不是某一处的疏漏（修复方案第 2 节 PB-08、第 7.2 节）。
- **选项。**
  1. 在镜像规范里要求符号链接用相对路径，并由 PolarisTerm 在导入镜像时把绝对链接改写成相对链接；`hue-init` 不改。这需要 PolarisTerm 配合，导入时怎样保留链接要先确认。
  2. 作为安全边界的一部分，由跟踪器逐段解析路径（8.5 节的选项 2）。
  3. 接受现状，写进已知限制。
- **建议。** 先按选项 3 如实写进文档（第 5 节、REQ-24）；8.5 节决定为不作为安全边界之后，再评估选项 1。导入时改写链接只对镜像里已有的链接有效，任务运行时新建的链接由修复方案第 3.10 节处理。
- **拖着不决定的影响。** 这类镜像里的部分命令在 HUE 里不能用，用户不知道原因；镜像规范（REQ-07）要不要写对符号链接的要求也没有依据。
- **对应的章节。** 修复方案第 7.2 节、第 7.5 节；现状架构 7.3 节写了这是现有做法的边界；测试方案和发布流程里没有对应项。

### 8.9 是否支持用 `SIGSTOP`、`SIGTSTP` 让程序停下来

- **背景。** 跟踪器丢弃 `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 这四个信号，所以终端会话里 Ctrl-Z 不起作用，程序也不能靠这些信号停下来（修复方案第 2 节 PB-19、第 7.4 节）。原因是用现在的办法开始跟踪时，分不清「自动跟踪的新进程带来的 `SIGSTOP`」和「程序自己收到的 `SIGSTOP`」；要支持，得换一种开始跟踪的办法并观察组停顿，改动在跟踪循环的核心部分。
- **选项。**
  1. 不支持，写进已知限制。
  2. 支持，作为单独的一项改动，排在修复方案批次 3 之后。
- **建议。** 按终端会话的实际需要决定；在此之前按选项 1 处理。修复方案的建议是由项目经理定，老板也可以直接定。
- **拖着不决定的影响。** 终端会话里 Ctrl-Z 不起作用；其他方面没有影响。
- **对应的章节。** 修复方案第 7.4 节；现状架构、测试方案和发布流程里没有对应项。

### 8.10 是否同意让被跟踪的进程调用 `mmap` 来分配暂存区

- **背景。** `hue-init` 改写路径时，把翻译后的路径暂存在被跟踪线程的栈指针之下；写不进去时按原路径放行（第 5 节）。栈较小的线程里，这块地址还可能落在别的内存上，把别的数据改坏（修复方案第 3.11 节）。修复分两步：第一步先保证不再改坏别的内存，代价是栈较小的线程里不改写、按原路径执行并报告；第二步让跟踪器保存寄存器、把系统调用改成 `mmap`、再恢复，给暂存区另找一块内存。第二步是调试器常用的做法，用的 ptrace 功能与现在相同，但对本仓库是新的机制，在设备上没有试过（修复方案第 7.1 节）。
- **选项。**
  1. 同意，按修复方案第 5 节的批次 4 实施，先在真机上验证。
  2. 不同意，停在第一步，把「栈较小的线程里不改写」写成已知限制。
- **建议。** 选项 1，并且排在批次 3 之后：先在真机上统计第一步报告出来的次数，再决定值不值得做。这一项可以由老板定，也可以由总架构师确认（修复方案第 5 节批次 4 的前提）。
- **拖着不决定的影响。** 栈较小的线程里的路径调用继续按原路径执行；第一步合入之前，连这种情况有多常见都没有报告。
- **对应的章节。** 修复方案第 3.11 节、第 5 节批次 4、第 7.1 节；现状架构、测试方案和发布流程里没有对应项。

### 8.11 构建和签名放在哪台电脑上做

- **背景。** 构建脚本只认 DevEco Studio 自带的 OpenHarmony SDK。现在用来开发和提交的电脑上没有它，构建脚本和核对都以退出码 4 结束（测试方案 1.3 节），持续集成也不编译（3.1 节 A-11）。所以现在产不出新的产物，取用记录里的 SHA-256 也没有一次发布可以对应（8.3 节）。构建机如果是另一台电脑，它要从远程仓库取提交，推送就要提到构建之前（发布流程第 2.2 节）。
- **选项。**
  1. 指定一台带 DevEco Studio 的 Windows 电脑负责构建、核对和签名，产物连同 `SHA256SUMS` 交给测试。
  2. 在现在这台电脑上安装 DevEco Studio。它有没有 Linux 版本，没有核实；签名材料要不要也放在这台电脑上，要另外决定（8.12 节）。
  3. 在持续集成的运行机上安装 SDK，每次提交自动构建，不签名。可以和选项 1 同时采用。
- **建议。** 选项 1。它定下来之后，8.3 节（发布渠道）和 8.12 节（真机核对）才能安排。
- **拖着不决定的影响。** 没有产物：REQ-14、REQ-15 的验收标准和 REQ-21 里要在真机上运行的测试都不能开始；构建脚本的成功路径和核对没有人验证过；修复方案第 3 节涉及跟踪部分的修复只能编码和评审，不能编译检查和真机验证（修复方案第 4.4 节）。
- **对应的章节。** 测试方案 7.1 节；发布流程第 2.2 节、第 6 节、第 9 节的 D-1；修复方案第 1.1 节的 D-1、第 4.4 节。

### 8.12 真机核对和签名材料怎么安排

- **背景。** 真机上的测试需要签名后的 `hue-init`、按镜像规范布置的镜像，以及为测试另外编写的辅助程序；辅助程序的源码已经写好（`tests/helper/hue-test-helper.c`，只用 C 库和 pthread，在宿主侧用 gcc 编译没有警告），用 SDK 编译和签名要等构建机；镜像里的每个可执行文件都要用用户证书签名（REQ-11）。自签的 `hue-init` 能不能在设备上运行，文档没有说明，也没有核实（第 9 节）。构建脚本支持自签和证书签名两种方式，证书和口令只从环境变量读（REQ-10、REQ-12）；发布用哪一种、材料由谁保管、真机核对由谁在哪台设备上做，都没有定。
- **选项。**
  1. 指定一台测试设备和一个保管签名材料的人，由他在构建机上给测试用的程序签名；发布用证书签名。
  2. 先只用自签的 `hue-init`，弄清它能不能在设备上运行。辅助程序不签名就不能用，一部分测试用例做不了。
  3. 把真机上的测试整体放到 PolarisTerm 联调的阶段，由负责 PolarisTerm 的人兼做。
- **建议。** 先做选项 2 里的第一步，弄清自签的 `hue-init` 能不能在设备上运行；然后按选项 1 进行，和 8.11 节一起安排（测试方案 7.3 节、发布流程第 9 节 D-2 和 D-7 的建议）。
- **拖着不决定的影响。** `hue-init` 的路径翻译、退出码、信号和子进程这些核心行为，现在只有文档和代码推导，本产品线没有任何运行过的记录（测试方案 7.3 节）；本文的运行时需求（REQ-01 到 REQ-04）都没有在设备上验证过。
- **对应的章节。** 测试方案 7.3 节；发布流程第 3 节、第 9 节的 D-2、D-7；修复方案第 5 节在批次表后面写了真机验证需要的条件，没有单独列出；现状架构里没有对应项。

### 8.13 是否允许在本机下载交叉工具链

- **背景。** 拆分之后，路径转换部分可以在本机做单元测试，`runtime/hue_init.c` 也能用替代的头文件做语法检查（`scripts/test_host.sh`）；但跟踪部分不能为 AArch64 编译，也不能在本机运行，持续集成也不编译。装上 aarch64 交叉工具链之后，可以在本机检查 `runtime/hue_init.c` 能否为 aarch64 编译，也可以试着在 qemu-user 里运行 `hue-init`（测试方案 7.2 节）。
- **选项。**
  1. 不下载。编译问题只能等到有构建机（8.11 节）之后才会发现。
  2. 允许在持续集成或本机安装发行版自带的 aarch64 工具链和 qemu-user。它们面向 glibc，不是目标平台，只用来发现编译错误和做粗略的运行试验。
  3. 另外找面向 musl 的 aarch64 工具链。它更接近目标，但来源需要另行审查。
- **建议。** 选项 2，作为成本低的检查，并在结果里注明它不是正式的构建（测试方案 7.2 节的建议）。
- **拖着不决定的影响。** 只在 aarch64 或 musl 的头文件下才会出现的编译错误，现在没有任何一道检查能发现；持续集成对 `runtime/hue_init.c` 只做语法检查（用替代的头文件，`scripts/test_host.sh`），不为 aarch64 编译。这一项与产品需求的关系只在 REQ-21（运行时的测试）和 REQ-04（支持的平台范围）的验证上。
- **对应的章节。** 测试方案 7.2 节、第 6.2 节；修复方案第 1.1 节的 D-2；现状架构和发布流程里没有对应项。

## 9. 没有核实的事项

- 本文的核对只读了代码和文档，并在本机运行了宿主侧的 `scripts/test_host.sh`（第一轮在 8ee8462 上运行通过；2026-12-30 在 d5b05ed 上运行，61 个用例、192 个输入全部通过）；没有用构建脚本构建，也没有在设备上运行过。
- 配置值放不下时 `hue-init` 以 1 退出、不启动被跟踪的程序（A-04、A-05），依据是代码（`runtime/hue_init.c:268`）。宿主侧的单元测试覆盖的是 `load_config` 的返回值和它写到标准错误的那一行，不包括 `hue-init` 的 `main`。2026-12-30 在本机用 `tests/stub/asm/ptrace.h` 顶替后把 `hue-init` 编译出来运行过（x86_64 宿主，不是目标平台）：值放不下时打印那一行、以 1 退出、被跟踪的程序没有被启动；在设备上没有运行过。
- PolarisTerm 的 `deps/hue.json` 记录的 SHA-256 是否与本仓库当前源码的构建结果对应，没有核实。
- `libhueshim.so` 以 `LD_PRELOAD` 方式加载时在这个平台上是否生效，依据是文档和代码注释，没有实测。
- 镜像规范第一节写「全部实测确认」的平台约束，本轮引用了这些约束，没有重新验证。
- 3.3 节列出的不一致之处在设备上的实际表现，没有核实。
- 一次性任务（`hueRun`）的调用方，只检索了 PolarisTerm 仓库里被跟踪的文件；没有检索未跟踪的文件，也没有运行应用。
- 通用制品仓里现在有没有 HUE 镜像的条目、条目的实际内容，没有核实：本轮没有访问它，只读了代码里读取这些字段的部分。
- Runner 在 HarmonyOS 上的任务执行方式，依据是架构仓库的图稿脚本，没有读 Runner 的代码核实。
- 公司总体架构仓库里关于 HUE 的记录，只核对了提到 HUE 的行，没有通读。
- 英文版与中文版的小节标题数量和编号序列用脚本核对过；是否逐段对应，靠人工对照，没有用工具核对。
