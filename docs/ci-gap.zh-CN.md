# 持续集成里使用 HUE：现状盘点、差距清单与开发安排建议

[English](ci-gap.md) | [简体中文](ci-gap.zh-CN.md)

本文以代码和文档为依据，盘点在持续集成里使用 HUE 的现状，逐项对照老板 2026-12-30 00:51 给出的流程骨架列出差距，并给出开发安排的建议。只写文档，不改程序。

目标流程（老板指示的骨架）：一次代码提交或定时触发 → GitHub Actions → PolarisTerm 作为真机 runner 接入 → HUE 部署基础通用环境（可以复现）→ runner 执行 → 结果回传与环境清理。下文把这条流程分成七步，差距清单按它逐项对照：

| 步骤 | 内容 |
|---|---|
| ① 触发 | 一次代码提交，或定时触发 |
| ② 进入 GitHub Actions | 工作流被选中，作业排队 |
| ③ 真机 runner 接入 | PolarisTerm 作为 runner 登记，领到作业 |
| ④ 部署环境 | HUE 部署基础通用环境，可以复现 |
| ⑤ 执行 | runner 执行作业 |
| ⑥ 结果回传 | 结论、日志、测试结果回传 |
| ⑦ 清理 | 环境清理 |

目标态的完整流程和 HUE 一侧的接口契约由架构师写在[持续集成流程](ci-flow.zh-CN.md)里，本文不重复；差距清单里的「目标」按上面的骨架写。两份文档已于 2026-12-30 对照，结果见第 3 节。

核对时各仓库的提交号（2026-12-30）：ohpcd-hue 4c8b85a；ohpcd-runner e08e537；polaristerm 83522fb；ohpcd-ci 208d06f；ohpcd-platform 91678fc；ohpcd-artifacts 8fda841；公司总体架构仓库按 2026-12-30 的记录。文中「依据」写成「仓库 路径:行号」，行号指这些提交上的行号；本仓库 ohpcd-hue 的路径前省略仓库名。出自公司总体架构仓库的依据只写「公司总体架构仓库的决定记录」，不写它的文件名和行号。只写核对过的事实；没有找到的写「没有找到」；推断都标明是推断。没有核实的事项汇总在第 4 节。2026-12-30 与持续集成流程对照并更新本文时，流程文档是 c95e2cb、需求文档是 dfdc23d，都已合并进 main（bbd1551）；这次新引用的 ohpcd-runner 行号在 e08e537 上核对过。2026-12-30 按其他产品线的答复补充的内容（1.4 节的门户接口、G-06 到 G-09），行号取自各条答复，对应 PolarisTerm `ca81710`、ohpcd-ci `593fa51`、ohpcd-kernel `3c0779f`、ohpcd-runner `e08e537` 和门户仓库主线 `91678fc1`，在各处注明。

## 1. 现状盘点

### 1.1 HUE 现有的能力

HUE 现有的能力见[产品说明与需求](requirements.zh-CN.md)第 3 节的清单（A-01 到 A-14、B-01 到 B-17、C-01 到 C-14），这里不重复，只补充与持续集成有关的部分。

**`hue-init` 的命令行、环境变量和退出码。**

- 命令行只有一种：`hue-init <命令> [参数…]`。不带命令时向标准错误打印用法，以 1 退出（`runtime/hue_init.c:13`、`:263-267`）。它先读配置，配置值放不下时以 1 退出、不启动被跟踪的程序（`runtime/hue_init.c:268`；A-04、A-05）；然后 `fork`，子进程对自己执行 `PTRACE_TRACEME`、给自己发 `SIGSTOP`、再 `execvp` 运行命令，父进程设置跟踪选项后进入跟踪循环（`runtime/hue_init.c:270-297`）。
- 跟踪选项是 `TRACESYSGOOD`、`TRACEEXEC`、`TRACEFORK`、`TRACECLONE`、`TRACEEXIT`、`EXITKILL` 六个：子进程自动被跟踪；`hue-init` 自己退出时，被跟踪的进程一并结束（`runtime/hue_init.c:289-295`）。
- 环境变量 5 个（A-04、A-06）；退出码的约定见 A-05。
- 系统调用的编号只列了 aarch64 的一种（`runtime/hue_init.c:79-93`）。

**被跟踪的程序在系统调用上受到的限制。** 这些是 `hue-init` 的现行行为，持续集成里的构建和测试工具都会碰到：

- 只改写绝对路径；相对路径按原来的样子交给内核（`runtime/hue_init.c:151`；`runtime/hue_path.c:122`）。
- 只处理 11 个带路径参数的系统调用（A-03）。其中 `symlinkat` 没有参数被改写，`renameat` 只改旧路径（`runtime/hue_init.c:238-251`）；`truncate` 的编号有定义但没有对应的改写（`runtime/hue_init.c:88`、`:251`）。其余带路径的系统调用（如 `fchmodat`、`utimensat`、`statfs`）不改写。
- 翻译后的路径写在被跟踪线程栈指针之下 64 KiB 的位置；写不进去时按原路径执行（`runtime/hue_init.c:118-137`、`:156-157`）。
- `SIGSTOP`、`SIGTSTP`、`SIGTTIN`、`SIGTTOU` 被丢弃，被跟踪的程序不能用这些信号停下来；`SIGTRAP` 一律被吞掉，被跟踪程序自己的断点陷阱也一并吞掉；其余信号转发（`runtime/hue_init.c:349-359`）。
- 系统目录白名单之内的路径透传（`runtime/hue_path.c:193-205`）；以真实主目录开头的路径除 `usr/local` 和 `.hue` 之外不转换（`runtime/hue_path.c:150-158`）。HUE 不是安全边界（需求文档第 5 节）。
- PolarisTerm 的代码注释记着一条前提：经 `hue-init` 跟踪的外层程序必须是用户签名的二进制，系统自带的程序在跟踪下 `exec` 会得到 `EPERM`（polaristerm `src/main/hue.ts:721-723`）。这一条没有在代码之外核实（第 4 节）。

**镜像的来源和核对。** 四种来源和各自的核对办法见 B-03 到 B-06：从镜像仓库拉取时逐块核对 SHA-256（B-03）；从 tar 归档导入（B-04）；从网址下载后导入（B-05）；从通用制品仓拉取时，条目带有 `sha256` 才比对（B-06；polaristerm `src/main/hue.ts:421-427`）。镜像的元数据记录在应用数据目录下的 `meta/images.json`，字段有 `id`、`tag`、`created`、`size`、`layers`、`env`、`workdir`、`shell`、`source`、`history`（polaristerm `src/main/hue.ts:31-42`、`:56`）。其中 `id` 是导入时生成的随机串，不是内容的摘要（polaristerm `src/main/hue.ts:105`）；元数据里没有根文件系统的摘要，也没有记录运行时 `hue-init` 的版本（C-06）。也就是说，同一份元数据不能说明「镜像里的文件是不是同一份」。

**引擎逻辑在哪里、怎样被调用。** 导入、构建、运行任务、打开终端这些引擎逻辑都在 PolarisTerm 主进程的 `src/main/hue.ts` 里（B-01），以 `ipcMain.handle` 登记成 `hue:pull`、`hue:import`、`hue:run`、`hue:build`、`hue:rm-image` 等一组进程间接口，只提供给 PolarisTerm 自己的界面经预加载脚本调用（polaristerm `src/main/hue.ts:1498-1577`；`src/preload/index.ts:128-164`）。HUE 对外唯一的可执行入口是 `hue-init`，它没有「部署环境」「清理环境」这样的子命令，只负责启动并跟踪一个程序。镜像存放在应用数据目录下的 `hue/` 里（B-02；polaristerm `src/main/index.ts:1577`）。

### 1.2 PolarisTerm 内嵌的 Runner 与 HUE

**内嵌的 Runner 从哪里来。** `tools/embed-runner.js` 把 ohpcd-runner 的程序放进安装包的 `libs/arm64-v8a/ohpcd-runner/ohpcd-runner`，并登记进模块声明（polaristerm `tools/embed-runner.js:16-19`；`src/main/runner-host.ts:1-7`）。程序的来源按顺序是：环境变量 `OHPCD_RUNNER_BIN` 指定的文件；旁边的 ohpcd-runner 源码目录构建并签名的产物；`deps/runner.json` 记录的发布包（polaristerm `tools/embed-runner.js:209-230`；`docs/build.zh-CN.md:99-105`）。发布包现在记录的版本是 0.0.4，其中的程序没有代码签名，只在 `OHPCD_RUNNER_ALLOW_UNSIGNED=1` 时才嵌入，嵌入后在设备上不能运行（polaristerm `deps/runner.json`；`tools/embed-runner.js:15`、`:200-204`）。给领取持续集成任务的电脑构建安装包，需要一份带代码签名的 Runner 程序（polaristerm `docs/build.zh-CN.md:105`）。另外，用发布构建模式得到的安装包不可调试，系统不允许内嵌的 Runner 在其中运行（polaristerm `docs/build.zh-CN.md:113`、`:126`；`docs/architecture.zh-CN.md:180`）。

**怎样启动。** 主进程只在 HarmonyOS 上启动 Runner（polaristerm `src/main/runner-host.ts:1034`）。应用启动时 `init()` 建目录、读配置、找到内嵌的程序，然后先运行 `self-check --json` 和 `version --json`：自检不通过就不拉起，原因给页面（`src/main/runner-host.ts:493-529`、`:832-839`、`:890-906`）。拉起时 `spawn` 内嵌的程序，标准输出和标准错误接管道，环境变量只有 `PATH`、`HOME`、`LANG` 三个，`OHPCD_RUNNER_*` 一个也不传（`src/main/runner-host.ts:340-343`、`:1105-1113`）。控制面来源运行的命令是 `ohpcd-runner run`，带 `--url`、`--state-dir`、`--work-root`、`--log-file`、`--base-path`、`--drain 15s`、`--events`、`--log-level`，按配置再带 `--task-home`、`--max-concurrent`、`--task-types`、`--capabilities`，每个外部执行器一条 `--executor`；身份走身份通道时带 `--identity-fd`，否则带 `--ticket-file`（`src/main/runner-host.ts:962-994`）。Runner 退出后按退出码决定是否重新拉起（`src/main/runner-host.ts:29-31`；`docs/architecture.zh-CN.md:148-158`）。

**怎样登记。** 控制面来源：票据由用户录进设置页，主进程写成文件或存进系统的关键资产存储；Runner 自己向控制面登记，申报主机名、操作系统、能力、并发上限、协议版本、隔离级别和任务类型（ohpcd-runner `docs/architecture.zh-CN.md:83`）。GitHub 来源：用户在设置页粘贴登记令牌，主进程把它写成一个权限 0600 的临时文件，代为运行 `github register --repo … --name … --labels … --token-file … --state-dir … --json`，命令结束后无论成败都删掉这个文件（polaristerm `src/main/runner-github.ts:166-177`、`:199-223`；`src/main/runner-host.ts:1420-1454`）。设置里没有填标签时用缺省标签 `ohpcd`（polaristerm `src/main/runner-github.ts:47-48`、`:116-119`）。

**怎样停止。** 主进程先发 `SIGTERM`，Runner 用 `--drain 15s` 排空手里的任务后退出；超过宽限期没有退出就发 `SIGKILL`（polaristerm `src/main/runner-host.ts:1550-1565`、`:989`；`docs/architecture.zh-CN.md:160`）。用户点「停止」记进配置，重新打开应用后仍保持停止（`src/main/runner-host.ts:37`、`:1567-1569`）。

**作业目录在哪里。** 鸿蒙电脑上，作业的工作目录在用户主目录下的 `ohpcd-jobs/`；主目录下建不出目录或写不进去时，改用应用数据目录下 Runner 目录里的 `work/`（polaristerm `src/main/runner-policy.ts:157-166`；`src/main/runner-workdir.ts:26-32`）。两种任务来源共用这一个位置（`src/main/runner-host.ts:946-952`）。作业步骤的 `PATH` 缺省由用户已经装好的工具链目录（主目录下的 `.harmonybrew/bin` 和 `usr/local/<名字>/current/bin`）加上系统目录组成（`src/main/runner-host.ts:933-944`）。也就是说，现在给持续集成作业提供「环境」的是用户装在主目录里的工具链，不是 HUE 的镜像。

**界面提供什么。** Runner 工作台占一个终端页签，显示状态、当前作业、步骤、输出、事件、日志和设置；设置视图里可以改控制面地址、任务来源、GitHub 仓库与标签等（polaristerm `src/renderer/src/RunnerWorkspace.tsx:1-9`；`src/main/runner-policy.ts:17-31`）。主进程登记的接口有 `runner:status`、`runner:start`、`runner:stop`、`runner:config:get`、`runner:config:set`、`runner:ticket:write`、`runner:ticket:clear` 等（`src/main/runner-host.ts:522-529`；`src/preload/index.ts:296-372`）。

**HUE 的引擎逻辑提供给谁。** 只提供给 PolarisTerm 自己的界面：接口经预加载脚本暴露给页面（1.1 节；polaristerm `src/preload/index.ts:128-164`）。Runner 是独立的子进程，与这些接口不相通。

**Runner 与 HUE 之间现在有没有调用。** 没有。在 polaristerm 的 `src/main/runner-*.ts` 七个文件里检索 hue（不分大小写）没有命中；`src/main/hue.ts` 里检索 runner 只命中第 603 行的一处注释。主进程交给 Runner 的环境变量里也没有任何 HUE 的变量（polaristerm `src/main/runner-host.ts:340-343`）。ohpcd-runner 的源码里同样没有 hue（需求文档 6.2 节）。

### 1.3 ohpcd-runner 的接入方式

以下依据都在 ohpcd-runner 仓库，路径前省略仓库名。

**两处任务来源。** Runner 有两个任务来源：控制面和 GitHub（实验性）。两者共用同一套执行器和隔离后端（`docs/architecture.zh-CN.md:13`；`docs/adr/007-github-task-source.md:15`）。

- **控制面来源。** Runner 讲 runner-protocol：凭一次性票据登记，长轮询认领任务，执行，上传产物和作业日志，上报结果；验收服务据上报的结果写入 `completed` 或 `failed`（`docs/architecture.zh-CN.md:77-88`）。
- **GitHub 来源。** Runner 向一个 `github.com` 上的仓库登记成自托管 runner，直接从 GitHub 领取作业，不经过控制面；一次只跑一个作业，用到的 GitHub 接口没有公开文档，也没有兼容性承诺（`docs/architecture.zh-CN.md:248-261`）。已在鸿蒙电脑上核对过登记、领取作业、经 GitHub 接口检出、编译并运行 C++ 程序与它的测试用例、步骤状态、日志与结果、步骤以非零的退出码结束；还没有核对作业超时之后的结果上报、带表达式的值和远端动作（`docs/architecture.zh-CN.md:252`）。

**登记时申报的标签和隔离级别。**

- 控制面来源下，鸿蒙构建（`-tags ohos`）的缺省申报是：操作系统 `harmonyos`，能力 `harmonyos` 和 `shell`，隔离级别 `degraded`，`PATH` 由系统目录组成（`internal/config/defaults_ohos.go:11-16`）。`degraded` 工位按 `workspace` 后端运行，登记为更低的级别；HarmonyOS 上没有内核级的隔离边界（`docs/architecture.zh-CN.md:139-143`）。控制面派任务时按「任务类型 + 能力子集 + 隔离级别够用」匹配，`degraded` 工位只领 `degraded` 的任务（`protocol/PROTOCOL.md:124`）。任务的隔离要求缺省是 `strong`；受信任来源的运行可以用仓库调低后的最低隔离级别，需要人工放行的运行（fork 来源、无写权限）一律 `strong`（`docs/known-limitations.zh-CN.md:10-13`；`docs/adr/004-isolation-levels.md:29-31`）。
- GitHub 来源下，登记时报给 GitHub 的标签是 `self-hosted`、系统标签、架构标签三个缺省标签，加上用户标签（`internal/ghsource/register.go:120-139`）。鸿蒙构建的缺省系统标签是 `HarmonyOS`；GitHub 只认 `Linux`、`Windows`、`macOS` 三个名字是系统标签，`HarmonyOS` 按自定义标签登记，所以鸿蒙工位登记的标签里没有 `Linux`，`runs-on: linux` 选不中它（`internal/ghsource/register.go:120-122`、`:141-148`；`cmd/ohpcd-runner/github.go:69-80`）。工作流要用 `runs-on: [self-hosted, harmonyos]` 这样的写法选中它（`docs/deployment.zh-CN.md:230-235`）。这种写法在平台来源上同样选中鸿蒙工位：控制面把 `self-hosted` 当作标记丢弃，不产生能力（1.4 节）；GitHub 来源上则必须带 `self-hosted` 才能选中自托管 runner，这是 GitHub Actions 的规则，持续集成线没有在 GitHub 上验证（持续集成线 2026-12-30 的答复）。本文里 `runs-on` 的示例统一用这种写法。`github run` 不指定隔离级别时只用工作目录后端，登记的级别是它在本地如实达到的级别，鸿蒙电脑上是 `degraded`（`docs/adr/007-github-task-source.md:24`；`docs/deployment.zh-CN.md:245`）。

**作业和步骤怎样执行。**

- 隔离后端为每个任务建一个一次性目录：控制面来源是 `<工作根目录>/task-<任务编号>/`，GitHub 来源是 `task-gh-<作业编号>/`；旁边另建一个辅助目录 `<任务目录>.etc/`，放 Runner 自己的文件（`internal/isolation/types.go:67-92`；`internal/isolation/workspace.go:133-169`；`docs/architecture.zh-CN.md:205-208`）。
- 步骤的 `run` 写进脚本文件再交给 shell：`ci.job` 用 `sh -c`，`ci.actions` 不写 `shell` 时是 `bash -e {0}`，没有 `bash` 时退到 `sh -e {0}`（`docs/job-runtime.zh-CN.md:72`；`docs/architecture.zh-CN.md:126`）。鸿蒙电脑上没有 `bash`，步骤要写 `shell: sh`（`docs/deployment.zh-CN.md:241`）。
- 步骤进程的环境从零开始：`PATH`、`LANG`、`LC_ALL`、`TERM`、`CI`、`OHPCD_SANDBOX`，再加任务标识、作业的 `env` 和密钥；`HOME` 与 `TMPDIR` 排在最后，作业改不了（`internal/isolation/workspace.go:97-103`、`:204-209`；`docs/job-runtime.zh-CN.md:31-46`）。每一步单独建进程组，超时或取消时结束整个进程组（`internal/isolation/workspace.go:281-285`）。

**作业步骤经 seal 包装对 ptrace 的影响。** 工作目录后端启动的每一个作业步骤都先经 `ohpcd-runner seal --status-fd 3 -- <命令…>` 启动：seal 在子进程里先设置 `PR_SET_NO_NEW_PRIVS`，再安装 seccomp 过滤器，让 `ptrace`、`process_vm_readv`、`process_vm_writev`、`pidfd_getfd` 四个系统调用一律返回 `EPERM`，其余调用放行；过滤器随 `exec` 继承（`internal/isolation/workspace.go:268-304`；`internal/seal/seal.go:11-17`、`:53`；`internal/seal/install_linux.go:26-47`）。装不上时这一步不过滤、照原方式重新启动，并留下提醒（`internal/isolation/workspace.go:226-255`）。只有外部执行器的处理程序声明了不装过滤（`internal/executor/external.go:130-134`；`internal/isolation/types.go:539-541`）；`ci.actions` 的步骤没有声明（`internal/executor/ciactions.go:1747`、`ciactions_action.go:819`）。按代码推导：在作业步骤里运行 `hue-init`，它的子进程调用 `PTRACE_TRACEME` 会得到 `EPERM`，`hue-init` 打印 `hue-init: TRACEME` 并以 126 退出（`runtime/hue_init.c:274-277`）。这一条没有实测（第 4 节）。

**凭据怎样注入和失效。**

- 控制面来源：注册票据一次使用，登记后删除；工位令牌 24 小时有效并续期；每个任务的凭据授权换成明文后只进入该步骤的环境变量，并登记进日志的遮蔽表；任务级凭据只在 Runner 进程的内存里，任务一离开工位就失效（`docs/architecture.zh-CN.md:88`、`:151-158`；`protocol/PROTOCOL.md:1172-1243`）。工位令牌、任务凭据从不进入任务目录、步骤的环境变量和日志（`docs/architecture.zh-CN.md:147`）。
- GitHub 来源：登记令牌一次使用、一小时后失效；runner 的登记凭据长期保存在状态目录的 `github.json`（权限 0600）；作业令牌每个作业一枚，只有用到 `${{ github.token }}` 的那一步才拿到（`docs/architecture.zh-CN.md:159-161`）。工作目录后端上，作业进程读得到本机保存的 GitHub 登记（`docs/known-limitations.zh-CN.md:73-74`）。

**日志和结果怎样回传。**

- 控制面来源：成功时先上传产物，再上传作业日志（尽力而为），然后上报结果；`ci.job` 可以声明 `json` 或 `junit` 格式的测试报告，由 Runner 解析成测试摘要；`ci.actions` 写一份结果文件 `.ohpcd-ci/job-result.json`（`.ohpcd-ci/` 由 `internal/executor/ciactions.go:84` 定义），含结论、每一步的退出码与输出尾部、注解、输出和摘要，没有测试结果这一项（`docs/architecture.zh-CN.md:87`、`:129-130`；`docs/job-runtime.zh-CN.md:169-178`）。
- GitHub 来源：每一步开始、结束时更新它在 GitHub 上的状态；日志按 2 MiB 一块上传，攒够一块或这一步结束才传；作业结束时上报结论与输出。上报是尽力而为的，没有实时日志，也没有作业摘要与诊断日志（`docs/architecture.zh-CN.md:261`、`:269`；`internal/ghsource/results_reporter.go:19-20`；`docs/known-limitations.zh-CN.md:65-66`）。

**超时、取消和清理。** 作业超过 `timeout_sec`（缺省 21600 秒）或某一步超过 `timeout-minutes` 时结束进程组，结论是 `timed_out`。收到取消请求时，正在跑的步骤终止，`if: always()` 的收尾步骤照跑，宽限期缺省 300 秒（GitHub 来源是 60 秒），超过后强制停止（`docs/job-runtime.zh-CN.md:138-151`；`docs/architecture.zh-CN.md:267`）。任务结束时，隔离后端先结束任务留下的进程，再删除任务目录与辅助目录；控制面来源下删不掉时先补权限再重试，仍删不掉就暂停接新任务、定时再清，再清 3 轮仍删不掉的目录改名（`leftover-` 开头）挪到一边；GitHub 来源下只删一次，删不掉只记一条告警（`docs/architecture.zh-CN.md:131`；`docs/job-runtime.zh-CN.md:14`；`protocol/PROTOCOL.md:1296-1302`）。

**现有的扩展点。**

| 扩展点 | 约定 | 依据 |
|---|---|---|
| 隔离后端 | `isolation.Backend` 接口：`Prepare`、`Run`、`Cleanup`、`SelfCheck`、`Caps`、`Level` 等。内置 `bwrap` 和 `workspace` 两个 | `docs/architecture.zh-CN.md:276-278`；`internal/isolation/types.go:574-598` |
| 编进二进制的执行器 | `executor.Executor`：`Type()` 和 `Run(*Context)`。内置 `ci.job`、`ci.actions` | `docs/architecture.zh-CN.md:279` |
| 外部执行器 | 以 `/bin/sh -c <命令>` 启动的一个命令；任务描述经标准输入传入，结果是标准输出上最后一个 JSON 对象；退出码 0 成功、3 是基础设施失败、其余是任务失败。由集成方提供，接入不需要改 Runner | `docs/architecture.zh-CN.md:280`；`internal/executor/external.go:18-31` |
| 取源码的方式、表达式的宿主函数、身份存储 | 各有接口或函数类型 | `docs/architecture.zh-CN.md:281-283` |

新增隔离后端、内置执行器或新的任务来源需要改动 Runner 仓库（`docs/architecture.zh-CN.md:285`）。隔离后端的接口里只有准备目录、运行一步、清理三件事，没有「作业开始之前」「作业结束之后」的钩子（`internal/isolation/types.go:574-598`）。Runner 里能找到的钩子只有动作（action）声明的 `pre` / `post`，而且不执行，只在步骤的备注里写一句「动作声明的 pre / post 钩子不执行」（`internal/executor/ciactions_action.go:407-409`）。

**对 `container:` 的支持。** 不支持。作业声明了容器（`jobs.<作业>.container`）或服务容器时，作业在「Set up job」这一步失败，结论 `failure`，一步都不跑；工位上有 Docker 时也是这样，因为执行器还不能在容器里执行作业（`internal/executor/ciactions_container.go:5-13`、`:112-131`；`docs/architecture.zh-CN.md:33`、`:270`）。

### 1.4 持续集成的现状

**本仓库的 `.github/workflows/ci.yml`。** 在 GitHub 托管的 `ubuntu-latest` 上运行，推送到 `main` 和提出合并请求时触发（`.github/workflows/ci.yml:2-10`）。它做的是：构建脚本的语法、用法输出和退出码；扫描全部入库的文件和扫描脚本自己的测试；宿主侧的单元测试和 `runtime/hue_init.c` 的语法检查；垫片的语法检查；中英文文档配对检查（`.github/workflows/ci.yml:20-32`；A-11）。它不做的是：不编译（托管运行机上没有 DevEco Studio，`.github/workflows/ci.yml:17-19`），不在 HarmonyOS 上运行任何东西，不运行 `hue-init` 的跟踪部分（测试文档 1.2 节）。

**公司持续集成线的接入层。** 接入层把代码托管平台（AtomGit、GitHub）的 webhook 翻译成控制面的运行，再把结果写回平台的合并请求评论；它自己不执行任何东西，只做验签落库、翻译事件、建运行、回写评论四件事（ohpcd-ci `docs/ingress.md:6-21`）。GitHub 来源投递到 `/webhook/github`（ohpcd-ci `docs/ingress.md:48-57`）。工作流里的 `runs-on` 标签换算成任务的能力要求：`ubuntu-*` 换成 `linux`，`macos-*`、`windows-*` 同理；`self-hosted` 丢弃；其余标签（`harmonyos`、`arm64` 等）原样当作能力（ohpcd-ci `internal/control/runs/workflow.go:1114-1160`）。工作流里作业的 `container`、`services`、`environment` 三个键由持续集成线只认写法、原样下发（ohpcd-ci `internal/control/runs/workflow.go:8`、`:48`、`:289-290`；协议 §3.13）。派发时任务的隔离要求缺省 `strong`，只有不需要人工放行的运行才用仓库调低后的级别（ohpcd-ci `internal/control/runs/service.go:1931-1940`）。

**平台门户的持续集成页面。** 仓库的工位页有「添加工位」对话框，分四步：选设备类型（鸿蒙电脑或 Linux 服务器）；取一张一次性登记票据，十分钟内有效、只能用一次，明文只显示一次；鸿蒙电脑把票据粘贴到 PolarisTerm 设置页的 Runner 一栏；等工位上线（ohpcd-platform `web/src/components/repo/AddWorkerDialog.tsx:3-16`）。工位名单里有鸿蒙工位时，页面说明：鸿蒙工位在作业里是 `HarmonyOS`，挑选它要写 `runs-on: harmonyos`，或者用工位组；`ubuntu-latest` 这类标签换算成能力 `linux`，鸿蒙工位的缺省能力里没有它，这类作业要由别的工位来接（ohpcd-platform `web/src/app/repo-access/[repoId]/workers/page.tsx:219-229`）。门户有镜像目录的数据接口 `GET /api/runtimes/catalog?category=image`（ohpcd-platform `server/internal/routes/resources/runtimes.go:45-60`），返回制品清单里类别为 `image` 的制品，前端只做展示；`/images` 页面在 `web/next.config.mjs:169` 被重定向到 `/ecosystem`，主导航里没有它的入口，重定向在构建后是否生效没有核对（平台门户 2026-12-30 的答复；行号对应门户仓库主线 `91678fc1`）。在门户的仓库接入页面（`web/src/app/repo-access/` 与 `web/src/components/repo/` 下的文件）里检索 hue 和 image 没有命中；`hue_meta` 只出现在镜像目录面板 `web/src/components/PkgCatalogBoard.tsx` 里。也就是说，没有找到「把某个 HUE 镜像绑定到某个仓库的持续集成」的入口。

**本仓库在托管运行机上的持续集成结果有没有人看到过。** 仓库里没有找到看到过结果的记录。需求文档 C-14 写的是「在托管运行机上的结果还没有看到」；修复方案第 5 节的「流程」一行写的是「托管运行机上的持续集成通过（要等推送）」（`docs/fix-plan.zh-CN.md:304`）。本文没有访问 GitHub 上的运行记录（第 4 节）。

## 2. 差距清单

严重程度按下面的口径判断：**高**，会让流程走不通，或者会让结果不可信；**中**，流程能走通，但结果的可信度或者效率受影响；**低**，只影响效率。「依赖」一栏写补上这项差距要等什么：老板或总架构师的决定写需求文档第 8 节的小节编号（8.14 到 8.18 节是 2026-12-30 两份文档对照后新增的）；其他产品线写明是哪条线、需要它提供什么。

| 编号 | 目标里的哪一步 | 现状（依据） | 差距 | 严重程度（依据） | 依赖什么才能补上 | 本线现在能不能独立开工 |
|---|---|---|---|---|---|---|
| G-01 | ④ 部署环境、⑦ 清理 | 部署环境、运行任务、清理的引擎逻辑只在 PolarisTerm 主进程的 `src/main/hue.ts` 里，以进程间接口只提供给它自己的界面；`hue-init` 只会启动并跟踪一个程序，没有部署和清理的子命令（1.1 节；polaristerm `src/main/hue.ts:1498-1577`；`src/preload/index.ts:128-164`）。Runner 与 HUE 之间没有任何调用（1.2 节） | Runner 没有办法让 HUE 部署环境，也没有办法在作业结束后清理环境 | 高：第 ④ 步走不通 | 老板的决定：需求文档 8.1 节（引擎逻辑是否以及何时迁入本仓库、做成什么形态）。接口契约已由架构师写在持续集成流程第 4 节：环境描述、四个操作和存放处的划分已于 2026-12-30 定稿（契约版本 1），`hue-init` 接口的版本约定也与形态无关；调用形式和引擎的构建、签名、分发方式要等 8.1 节（流程文档第 4.4 节） | 否。不依赖形态的事：N-1、N-2、N-4 已完成；契约里与形态无关的部分已经定稿，可以先做设计和测试（3.1 节） |
| G-02 | ⑤ 执行 | 工作目录后端启动的每一个作业步骤都经 `ohpcd-runner seal` 包装，`ptrace` 返回 `EPERM`，过滤器随 `exec` 继承；只有外部执行器的处理程序不装过滤（1.3 节；ohpcd-runner `internal/seal/seal.go:11-17`、`:53`；`internal/executor/external.go:133`）。按代码推导，在作业步骤里运行 `hue-init` 会以 126 退出 | 在普通的作业步骤里运行不了 `hue-init`。要让任务在 HUE 环境里执行，`hue-init` 必须在装过滤之前启动，或者由不过滤的进程启动它 | 高：第 ⑤ 步走不通 | 老板或总架构师的决定：需求文档 8.14 节（HUE 环境里的步骤不装 seal 时，怎样补回对作业进程的保护）；候选办法见持续集成流程第 5.2.1 节。其他产品线：ohpcd-runner 线按决定改启动步骤的逻辑（不装过滤的条件，核对 `hue-init` 的 SHA-256） | 否 |
| G-03 | ⑤ 执行 | 作业步骤由 Runner 以系统的 shell 启动：`ci.actions` 缺省 `bash -e {0}`，没有 `bash` 时 `sh -e {0}`（ohpcd-runner `docs/job-runtime.zh-CN.md:72`）。经 `hue-init` 跟踪的外层程序必须是用户签名的二进制（polaristerm `src/main/hue.ts:721-723`，代码注释） | 步骤脚本现在交给系统自带的 `sh`；在 HUE 环境里执行时要改成经 `hue-init` 交给镜像里的 shell。启动方式由谁决定、怎样配置，没有约定 | 高：与 G-02 一起使第 ⑤ 步走不通 | 与 G-01、G-02、G-04 相同。启动方式已由持续集成流程第 3.5 节、第 4.2.3 节给出：命令行是 `hue-init /bin/sh -e <脚本>`，实际运行的是镜像里带签名的 shell | 否 |
| G-04 | ④ 部署环境、⑦ 清理 | 隔离后端的接口只有准备目录、运行一步、清理三件事，没有作业前后的钩子；Runner 里只有动作声明的 `pre` / `post` 钩子，而且不执行（1.3 节；ohpcd-runner `internal/isolation/types.go:574-598`；`internal/executor/ciactions_action.go:407-409`）。工作流里作业的 `container` 由持续集成线原样下发（1.4 节），Runner 收到后在「Set up job」这一步失败（`internal/executor/ciactions_container.go:112-131`） | 没有地方放「部署环境」「清理环境」这两件事；工作流里声明镜像的唯一写法 `container:` 现在以失败告终，不能借它让作业跑在镜像里。接在哪个位置的候选办法和比较见持续集成流程第 5.2.2 节 | 高：第 ④ 步和第 ⑦ 步没有着落 | 老板或总架构师的决定：需求文档 8.15 节（HUE 接进 Runner 的位置）。持续集成流程的建议是新的隔离后端，由 ohpcd-runner 线评估工作量和同一台工位上不用 HUE 的作业怎样运行 | 否 |
| G-05 | ④ 部署环境 | 镜像的元数据里 `id` 是随机串，没有根文件系统的摘要，也不记录运行时 `hue-init` 的版本（polaristerm `src/main/hue.ts:31-42`、`:105`；C-06）。制品清单里 `image` 类条目带有 `hue_meta`，PolarisTerm 从中读取的只有 shell 和环境变量两个字段（B-06）。工作流里声明镜像的写法只有 `container:`（持续集成线原样下发，1.4 节），没有为 HUE 环境声明镜像和运行时版本的写法；门户里也没有把镜像绑定到仓库的入口（1.4 节） | 目标态的环境描述和「可以复现」的定义、检查办法已经由持续集成流程给出（第 4.1 节、第 3.4 节、第 4.2.1 节），但都是设计稿，没有实施：引擎现在不认环境描述，镜像元数据里没有根文件系统的摘要，工作流里没有为 HUE 环境声明镜像和运行时版本的写法，门户里也没有把镜像绑定到仓库的入口。一次任务的结果因此说不清是在哪个环境里得到的 | 高：结果不可信 | 环境描述的字段（持续集成流程第 4.1 节）和「可以复现」的定义与检查办法（第 3.4 节、第 4.2.1 节）已经给出。剩下的：实现引擎，等需求文档 8.1 节（3.1 节）；运行时版本要指向一次发布，等需求文档 8.3 节；镜像元数据记录根文件系统的摘要，要 PolarisTerm 线配合（3.3 节的 E-4）；工作流里的写法要持续集成线配合（E-5） | 部分（N-1、N-2 已由持续集成流程完成；接着做按契约写一致性测试，见 3.1 节） |
| G-06 | ③ 真机 runner 接入 | 鸿蒙构建缺省申报 `degraded`，只领隔离要求为 `degraded` 的任务（ohpcd-runner `internal/config/defaults_ohos.go:11-16`；`protocol/PROTOCOL.md:124`）。任务的隔离要求缺省 `strong`，要由管理员把仓库的最低隔离级别降下来，鸿蒙工位才领得到；需要人工放行的运行一律 `strong`（`docs/known-limitations.zh-CN.md:10-13`）。持续集成线 2026-12-30 的答复（ohpcd-kernel `3c0779f`、ohpcd-ci `593fa51`、ohpcd-runner `e08e537`；只读代码和文档）：最低隔离级别是仓库级的设置，缺省 `strong`，能改的是仓库负责人或平台管理员；往下降到 `strong` 以下之前，仓库要先有一台能接降级任务的工位，否则被拒绝（ohpcd-kernel `control/repos/service_pg.go:1116-1134`、`:1138-1146`）。降到 `degraded` 以后，对这个仓库所有不需要人工放行的运行生效，不是只对个别作业生效（ohpcd-ci `internal/control/runs/service.go:1931-1941`）。隔离要求低于 `strong` 的任务只派给仓库负责人自己登记的工位，或者平台运营的公共机器（ohpcd-runner `protocol/PROTOCOL.md:124`） | 缺省配置下，仓库的作业派不到鸿蒙工位；合并请求的检查只有不需要人工放行、并且仓库已经降级的运行才能派过去。GitHub 来源没有控制面的这层把关（持续集成流程第 5.2.8 节） | 高：缺省情况下第 ③ 步之后接不上 | 老板或总架构师的决定：需求文档 8.16 节（鸿蒙工位承接哪些持续集成任务；HUE 工位上的合并请求检查怎样定位）。另见公司总体架构仓库的决定记录（2026-12-17：平台运营的公共机器只提供降级隔离） | 否 |
| G-07 | ② 进入 GitHub Actions、③ 真机 runner 接入 | 控制面来源下鸿蒙工位的能力是 `harmonyos`，`runs-on: harmonyos` 和 `runs-on: [self-hosted, harmonyos]` 都选中它，因为控制面把 `self-hosted` 丢弃、不产生能力（1.3 节、1.4 节）。GitHub 来源下鸿蒙工位的系统标签 `HarmonyOS` 按自定义标签登记，`runs-on: linux` 选不中（ohpcd-runner `internal/ghsource/register.go:120-148`）。PolarisTerm 登记时不传系统标签，用缺省值（polaristerm `src/main/runner-github.ts:166-177`） | 只写 `runs-on: harmonyos` 在 GitHub 来源下选不中鸿蒙工位，因为 GitHub 来源要求带 `self-hosted`；写 `runs-on: linux` 的工作流在 GitHub 来源下也不会落到鸿蒙工位。两种来源都能选中鸿蒙工位的写法是 `runs-on: [self-hosted, harmonyos]`（1.3 节） | 中：流程能走通，但工作流要为鸿蒙单独写标签，各处说明的写法要统一 | 持续集成线已答复（2026-12-30）：两条路径可以统一成 `runs-on: [self-hosted, harmonyos]`，持续集成线不用改程序。其他产品线：ohpcd-runner 线说明鸿蒙工位要不要同时登记 `linux` 标签，或者由宿主传入系统标签 | 否 |
| G-08 | ③ 真机 runner 接入 | 用发布构建模式得到的安装包不可调试，系统不允许内嵌的 Runner 在其中运行；发布包里的 Runner 本身没有代码签名，装进应用包后在设备上不能运行（polaristerm `docs/build.zh-CN.md:103`、`:113`、`:126`；`tools/embed-runner.js:200-204`；持续集成流程第 5.2.7 节）。PolarisTerm 线 2026-12-30 的答复（提交 `ca81710`；只读代码和文档）：试用调试 Profile 有效期 5 天，每个应用最多 5 个（该线任务 OPE-884 核对过）；正式签名的安装包里 PolarisTerm 永远使用包内内置的 Runner（`src/main/runner-host.ts:803`） | 真机 runner 怎样分发没有定：现在只有带代码签名的程序、并且用可调试的安装包才能运行 | 高：正式分发时第 ③ 步走不通 | 老板的决定：需求文档 8.17 节（真机 runner 怎样分发）；安装包的构建方式属于 PolarisTerm 线，先请它说明每种做法的可行性和成本 | 否 |
| G-09 | ④ 部署环境 | 镜像里的每个可执行文件要用用户证书签名，镜像自带所需的工具（`docs/image-spec.zh-CN.md:9-10`、`:105-113`；REQ-11）。构建、签名和真机还没有安排（需求文档 8.11、8.12 节） | 没有签名后的镜像，也没有构建和签名的机器，环境部署不了 | 高：第 ④ 步走不通 | 老板的决定：8.11 节（构建和签名放在哪台电脑上做）、8.12 节（真机核对和签名材料怎样安排）；基础通用环境的镜像由谁制作、用哪个证书签名、放在哪里，等 8.18 节；制品产品线没有可以指定的签名证书（它不制作镜像，也不保管签名证书；2026-12-30 的答复） | 否 |
| G-10 | ⑤ 执行 | 本仓库的持续集成不编译，`hue-init` 的跟踪部分只有语法检查，没有在目标平台上验证过（`.github/workflows/ci.yml:17-19`；测试文档 1.2 节）。开发正在实施修复方案第 9 节的准备步骤和批次 2，让跟踪循环在本机 x86_64 上运行（任务 OPE-906） | 跟踪部分的行为在 HarmonyOS 上没有任何运行过的记录；在这个基础上安排持续集成，结果不可信 | 高：结果不可信 | 老板的决定：8.11 节、8.12 节（构建机、签名和真机），8.13 节（是否允许下载交叉工具链） | 否（本机 x86_64 的验证已在进行，不重复安排） |
| G-11 | ④ 部署环境 | 运行时没有正式的发布渠道，PolarisTerm 只能从本地构建目录或缓存目录取用（B-12；需求文档 8.3 节）。镜像的发布情况没有核实：通用制品仓里现在有没有 HUE 镜像的条目、条目的实际内容，没有核实（需求文档第 9 节） | 环境描述里的「运行时版本」没有一次发布可以对应；镜像的来源不稳定，环境无法复现 | 中：流程能走通，但结果不可复现 | 老板的决定：8.3 节（是否建立正式的发布渠道） | 否 |
| G-12 | ⑥ 结果回传 | `ci.actions` 的结果文件没有测试结果这一项，只有 `ci.job` 能声明测试报告（ohpcd-runner `docs/job-runtime.zh-CN.md:173-174`）。GitHub 来源的日志按 2 MiB 一块上传，没有实时日志；作业超时之后的结果上报还没有对着 GitHub 核对过（`docs/architecture.zh-CN.md:252`、`:261`） | 测试结果没有机器可读的文件，持续集成线没法按测试用例展示结果；日志不是实时的 | 中：影响结果的可信度和排错效率 | 其他产品线：ohpcd-runner 线提供 `ci.actions` 的机器可读测试结果（或约定产物路径）；GitHub 来源的实时日志由那条线决定做不做 | 否 |
| G-13 | ⑦ 清理 | Runner 的作业目录在用户主目录下的 `ohpcd-jobs/`，任务结束时删除；HUE 的任务目录和镜像缓存在应用数据目录下的 `hue/` 里，任务目录在任务结束后删除，镜像和缓存留待手动回收（polaristerm `src/main/runner-policy.ts:157-166`；`src/main/hue.ts:819-820`；B-02、B-09） | 清理的分工已由持续集成流程给出（第 3.7 节、第 5.2.6 节）：作业的 HUE 目录放在 Runner 的任务目录里，由 Runner 按现有规则删除；镜像缓存由引擎的清理操作删除，宿主定期调用。但这是设计稿：现在 HUE 的任务目录和镜像缓存在应用数据目录下，与 Runner 的作业目录分属两个进程，没有统一的清理规则 | 中：不影响单次流程，但长期运行会积累文件 | 与 G-01 相同（需求文档 8.1 节）。清理的分工已在持续集成流程第 3.7 节给出；要 Runner 线确认的两点（结束残留进程时能不能找到没被跟踪的子进程；GitHub 来源要不要采用同样的「清不掉就暂停接任务」规则）见那一节 | 部分 |

## 3. 开发安排建议

以下只是建议，派不派、派给谁由项目经理决定。大小的口径：小，一个提交以内、不需要真机；中，要改多个文件或者要写规范，可能需要真机；大，跨仓库，或者要等决定。

本线正在进行的一个任务不在这里重复安排：开发-hue 正在实施修复方案第 9 节的准备步骤（让跟踪循环在本机 x86_64 上运行）和批次 2（任务 OPE-906）。持续集成加「编译并运行 x86_64 的 `hue-init`」这一条命令（修复方案 3.12 节和 9.3 节建议的「第十一条命令」）也在那件事的范围里，由测试岗位安排时间。

### 3.1 现在就能开工的

不依赖老板的任何决定，也不依赖其他产品线。

| 编号 | 要做什么 | 验收标准 | 建议岗位 | 大小 | 先后关系 |
|---|---|---|---|---|---|
| N-1 | **已完成**（2026-12-30，由持续集成流程完成）：环境描述的字段表在第 4.1 节——镜像的来源、引用和摘要，平台、shell、环境变量、运行时版本；规则是不认识的字段拒绝、摘要必填、不允许出现凭证、环境的编号是描述全部字节的 SHA-256。与原来设想的差别：「传给 `hue-init` 的四个变量的取值」不在环境描述里，而在部署记录和第 3.5 节的环境变量表里 | 字段表见持续集成流程第 4.1 节；与接口契约对照没有冲突（它就是契约的一部分） | 架构师-ARCH-hue | 小 | 无前置。G-05 的第一步 |
| N-2 | **已完成**（2026-12-30，由持续集成流程完成）：「可以复现」的定义在第 3.4 节——内容相同、运行不改、下一次部署得到同样的结果；检查办法是部署时核对镜像摘要、计算镜像目录内容的摘要（算法在第 4.2.1 节）、去掉镜像目录的写权限、查询操作可以重新计算。两台设备上的检查要在真机上做，现在没有做 | 定义和检查办法见持续集成流程第 3.4 节、第 4.2.1 节、第 4.2.2 节；在真机上走一遍检查步骤没有做（等真机，需求文档 8.11、8.12 节） | 架构师-ARCH-hue | 中 | 无前置。G-05 的第二步 |
| N-3 | 在本机复现 G-02：把 `hue-init` 链接成 x86-64 的程序（做法同测试文档 4.4 节），在一个拦截 `ptrace` 的 seccomp 过滤下启动它，记录退出码和标准错误 | 记录命令、退出码和输出；结论写回本文 G-02 的「现状」一栏，并注明是 x86_64 上的结果、不代表目标平台 | 测试-QA-hue | 小 | 无前置 |
| N-4 | **已完成**（2026-12-30，开发-hue，提交 `57c0994`，任务 OPE-944）：`hue-init --version` 打印一行 `hue-init runtime=<运行时的版本> interface=<接口的版本>`，以 0 退出，不读环境变量，不启动被跟踪的程序。部署操作靠它取得部署记录里的 `runtime.version`（持续集成流程 4.2.1 节、4.3 节），所以它不只是方便排错；使用者核对运行时仍然以 SHA-256 为准 | `hue-init --version` 打印一行运行时的版本和接口的版本，以 0 退出；不启动任何子进程；宿主侧单元测试有用例（`scripts/test_host.sh` 的用例 V-01）；退出码约定写进了现状架构 2.4 节，需求文档的 A-05 还没有写到 `--version` | 开发-hue | 小 | 无前置 |
| N-5 | **已完成**（2026-12-30）：项目经理把两份文档对照了一遍，13 条差距与持续集成流程第 5 节的接缝分析一一对应，没有互相矛盾的事实；产品经理据此更新了「依赖什么才能补上」一栏和第 4 节 | 两份文档互相引用的编号一致；对照结果写进本文的这一个版本 | 产品经理-PO-hue | 小 | 无前置 |

N-1、N-2、N-4、N-5 完成之后，接着要做两件事：

1. **按契约写一致性测试**：环境描述的校验，部署、查询、运行、清理四个操作的输入、输出和退出码，`hue-init --version`。前置已经满足：接口契约版本 1 已定稿（2026-12-30，任务 OPE-931），可以开工；`hue-init --version` 已实现（任务 OPE-944）。其中目录内容摘要的算法和测试向量已派出（任务 OPE-945，进行中），四个操作的一致性用例等有空位再派。先在宿主侧做，要在真机上运行的部分等需求文档 8.11、8.12 节。不依赖老板的任何决定，由项目经理另行安排给测试岗位。
2. **实现引擎**（按持续集成流程第 4 节的契约实现四个操作）：要等需求文档 8.1 节（引擎的形态），就是 3.2 节的 D-1；分层方案见[现状架构](architecture.zh-CN.md)第 8 节（任务 OPE-921），三条路径见它的 8.6 节。如果 8.1 节定为独立的程序，先走哪一条路径是需求文档 8.19 节。

### 3.2 要等老板决定的

| 编号 | 要做什么 | 验收标准 | 建议岗位 | 大小 | 等的是哪一项 | 先后关系 |
|---|---|---|---|---|---|---|
| D-1 | 引擎逻辑（导入、部署、运行、清理）做成 Runner 可以调用的形态：按老板决定的形态迁入本仓库或者留在 PolarisTerm，并按架构师的接口契约提供命令行或进程间接口 | Runner 的作业在真机上经这个接口部署环境、运行任务、清理环境各走通一次；接口有文档和测试；PolarisTerm 的取用记录和架构文档同步更新 | 架构师-ARCH-hue 定方案，开发-hue 实施 | 大 | 8.1 节；形态定为独立的程序时，先走哪条路径是 8.19 节 | 在 8.1 节的决定之后（接口契约版本 1 已定稿）；G-01、G-13 随之解决 |
| D-2 | 给运行时建立正式的发布渠道，或者明确继续从本地构建目录取用；环境描述里的运行时版本指向一次发布 | 有一次发布记录和归档的产物；PolarisTerm 的 `deps/hue.json` 对应这一次发布；环境描述可以引用它 | 构建与发布-REL-hue | 中 | 8.3 节 | 在 8.11 节之后（需求文档 8.3 节的建议）；G-11 随之解决 |
| D-3 | 制作并签名一个用于持续集成的基础镜像：镜像里的可执行文件用用户证书签名；在真机上部署并运行一次 | 镜像有 SHA-256 清单和签名核对记录；真机上的运行结果有记录；镜像的元数据按持续集成流程第 4.1 节的环境描述补全 | 构建与发布-REL-hue 构建，测试-QA-hue 核对 | 大 | 8.11 节、8.12 节；由谁制作、用哪个证书签名、放在哪里，等 8.18 节 | 在 8.11 节、8.12 节之后；G-09 随之解决 |
| D-4 | 让持续集成能为 aarch64 编译 `hue-init`（安装交叉工具链，或者用构建机），把目标平台上的编译检查加进持续集成 | 持续集成为 aarch64 编译 `hue-init` 并通过；结果注明不是正式的构建（如果用的是发行版的工具链） | 构建与发布-REL-hue | 中 | 8.13 节，或者 8.11 节 | 在相应的决定之后；与任务 OPE-906 的真机验证衔接 |

两项差距需要老板决定。需求文档第 8 节原来没有对应的小节，2026-12-30 已新增，可以安排发问：

- **鸿蒙工位承接哪些持续集成任务；HUE 工位上的合并请求检查怎样定位（G-06）。** 现在只有把仓库的最低隔离级别降到 `degraded` 的仓库，不需要人工放行的运行才能派到鸿蒙工位。要不要为持续集成放宽、放宽到哪一步，是需求文档 8.16 节；流程文档第 9.6 节、第 5.2.8 节的建议是不放宽，HUE 工位只运行仓库自己成员的代码，并且只用专门的电脑。
- **真机 runner 怎样分发（G-08）。** 用发布构建模式得到的安装包里，内嵌的 Runner 不能运行。分发方式是需求文档 8.17 节；安装包怎样构建属于 PolarisTerm 线。

原来列在这里的另一项（需求文档 8.4 节写于 2026-12-29、当时的建议是「不使用」，与老板 12-30 的指示方向不一致）已经处理：8.4 节在 2026-12-30 按指示改写（任务 OPE-920），已发问（第 359 问）。

### 3.3 要等或其他产品线的

每件事写明对方是哪条线、需要它提供什么。这些问题由项目经理请总调度转达，本线不直接到其他产品线的任务下留言。

| 编号 | 要做什么 | 验收标准 | 建议岗位 | 大小 | 等谁、要什么 | 先后关系 |
|---|---|---|---|---|---|---|
| E-1 | 与 ohpcd-runner 线一起确定「部署环境」「清理环境」放在 Runner 的哪个位置：作业开始之前的准备入口、作业结束之后的清理入口，或者由外部执行器承载整个作业；并确定系统调用过滤与 `hue-init` 怎样并存 | Runner 侧有文档写明入口的约定；在鸿蒙真机上，一个作业经这个入口在 HUE 环境里运行一个步骤并成功；作业步骤仍带着系统调用过滤（或者写明为什么可以不带） | 架构师-ARCH-hue 与 Runner 线的架构师一起定；开发-hue 配合 | 大 | 先等老板或总架构师的决定：需求文档 8.14 节、8.15 节（候选办法和本线的建议见持续集成流程第 5.2.1 节、第 5.2.2 节）。然后 ohpcd-runner 线：按决定实现（新的隔离后端，或作业前后的钩子），并说明 `hue-init` 在过滤之外启动的条件和核对办法 | 接口契约已有（持续集成流程第 4 节）；在 8.14 节、8.15 节的决定之后；G-02、G-03、G-04 随之解决 |
| E-2 | 与 ohpcd-runner 线约定 `ci.actions` 作业的机器可读测试结果：结果文件里加一项，或者约定一个产物路径和格式 | 在鸿蒙工位上运行一个产出测试结果的作业，持续集成线能读到逐个用例的结果 | 产品经理-PO-hue 提出需求，测试-QA-hue 写用例 | 中 | ohpcd-runner 线：在 `ci.actions` 的结果文件或产物里提供测试结果 | 在 E-1 之后；G-12 的一部分随之解决 |
| E-3 | 与 ohpcd-runner 线、PolarisTerm 线确定鸿蒙工位在两条接入路径下的标签写法，并写进本仓库的文档 | 一份工作流在控制面来源和 GitHub 来源下都能选中鸿蒙工位，或者文档写明两条路径各怎样写 | 产品经理-PO-hue | 小 | 持续集成线已答复（2026-12-30）：两条路径的写法可以统一成 `runs-on: [self-hosted, harmonyos]`。ohpcd-runner 线：说明鸿蒙工位要不要同时登记 `linux` 标签；PolarisTerm 线：登记时是否传入系统标签 | 无前置；G-07 随之解决 |
| E-4 | 与 PolarisTerm 线确定镜像元数据怎样记录根文件系统的摘要，使环境描述里的「摘要」有出处 | 导入或构建镜像时计算出摘要并写进元数据；两次导入同一份归档得到相同的摘要 | 架构师-ARCH-hue 定字段，PolarisTerm 线实施 | 中 | PolarisTerm 线：在镜像的元数据里记录根文件系统的摘要（引擎逻辑在它的仓库里，或者等 8.1 节迁入之后在本仓库做） | 无前置（N-1 已完成，环境描述要求镜像摘要必填）；G-05 的其余部分随之解决 |
| E-5 | 与持续集成线、平台门户确定工作流或者仓库设置里怎样声明「这个作业用哪个 HUE 镜像」：沿用 `container:` 的写法，还是另加一项 | 一个仓库在门户或者工作流里指定镜像后，派到鸿蒙工位的任务带着这份环境描述 | 产品经理-PO-hue | 中 | 持续集成线：`container:` 已经原样下发，说明是否沿用它，或者任务载荷里另带环境描述；平台门户：说明要不要在仓库接入页加一项 | 环境描述已有（持续集成流程第 4.1 节）；在 E-1 之后 |

## 4. 没有核实的事项

- **没有运行过的东西。** 本文只读了代码和文档，没有构建，没有在设备上运行 `hue-init`，没有运行 Runner，也没有运行 PolarisTerm。G-02 里「作业步骤内 `ptrace` 返回 `EPERM`，`hue-init` 以 126 退出」是按代码推导的（3.1 节的 N-3 就是为了在本机补一次核对）；鸿蒙真机上系统调用过滤是否真的装上了，仓库里没有找到记录——如果鸿蒙上本来就装不上，G-02 的冲突表现会与本文写的不同（持续集成流程第 8 节第 4 项）。
- **只在文档或代码注释里看到、没有在代码之外核对的：** GitHub 来源在鸿蒙电脑上核对过的那些情形（ohpcd-runner `docs/architecture.zh-CN.md:252`）；鸿蒙电脑上没有 `bash`（ohpcd-runner `docs/deployment.zh-CN.md:241`）；「经 `hue-init` 跟踪的外层程序必须是用户签名的二进制」（polaristerm `src/main/hue.ts:721-723` 的代码注释）。
- **没有访问的：** GitHub 上本仓库的持续集成运行记录（1.4 节据此只能说「仓库里没有找到记录」）；通用制品仓（本线只读了代码里读取这些字段的部分；2026-12-30 01:38 到 01:40 制品产品线从它自己的机器上不带凭据读取，清单里 73 个包中 `image` 类 0 个，这是那条线的结果，本线没有核实）；平台门户的线上页面（只读了页面代码；`/images` 页面的重定向在构建后是否生效没有核对）。
- **引自其他产品线答复的：** 2026-12-30 按持续集成线、平台门户、PolarisTerm 线和制品产品线的答复补充了 1.4 节（门户的镜像目录接口）和 G-06 到 G-09。这些答复都是各条线自己只读代码和文档得到的，没有在设备上运行；本线没有重新核对其中引用的行号，它们对应的提交在各处注明，与文首列出的不同。鸿蒙工位能不能连上通用制品仓，没有核实。
- **没有通读的：** ohpcd-runner 只读了与差距有关的源文件和文档，没有通读；ohpcd-ci 只读了 `docs/ingress.md` 和两处源码；ohpcd-platform 只读了三个页面文件，并在仓库接入页面的目录里检索了 hue 和 image，没有通读整个仓库；公司总体架构仓库只检索了提到 HUE、真机和自托管的记录。
- **流程文档另外列出的、与本文的差距有关而没有核实的**（以持续集成流程第 8 节为准，这里不重复）：由 Runner 进程启动的 `hue-init` 能不能跟踪它启动的程序（第 2 项，整个流程最关键的前提）；Runner 把自己设成不可转储在鸿蒙设备上是否生效（第 3 项）；保管登记身份的 PolarisTerm 主进程能不能被同一个用户的进程跟踪（第 5 项）；鸿蒙上应用进程能不能给自己安装 seccomp 过滤器（第 6 项）；用用户证书签名的可执行文件能不能在另一台设备上运行（第 7 项）；PolarisTerm 从通用制品仓和网址下载镜像时，下载这一步会不会失败（第 8 项）。
- **行号可能偏移。** 各仓库都在继续提交，引用的行号以文首列出的提交号为准。
- **英文版与中文版**的小节标题数量和级别序列用脚本核对；是否逐段对应靠人工对照。
