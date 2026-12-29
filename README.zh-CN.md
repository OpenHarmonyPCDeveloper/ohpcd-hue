# ohpcd-hue

[English](README.md) | [简体中文](README.zh-CN.md)

ohpcd-hue 是 HUE（Harmony Usermode Engine）的运行时。HUE 是 [PolarisTerm](https://github.com/OpenHarmonyPCDeveloper/polaristerm) 的用户态容器引擎：不用挂载点、叠加文件系统或 chroot，就在 HarmonyOS 个人电脑上运行 OCI 镜像里的软件。做法是由一个不带特权的进程跟踪这些软件，改写它们使用的路径，让路径落在镜像目录或任务的私有目录里。

## 组成

| 产物 | 源文件 | 作用 |
|---|---|---|
| `hue-init` | `runtime/hue_init.c`、`runtime/hue_path.c`、`runtime/hue_pidtab.c` | 以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用进入时改写路径参数。路径转换的部分在 `runtime/hue_path.c`。 |
| `libhueshim.so` | `runtime/hue_shim.c` | 接管 26 个处理文件、目录和运行程序的 C 库函数，改写传给它们的路径。 |

转换规则、涉及的系统调用和函数见[工作原理](docs/how-it-works.zh-CN.md)，镜像的目录约定见[镜像规范](docs/image-spec.zh-CN.md)。

## 构建

构建需要带 OpenHarmony SDK 的 DevEco Studio、Bash 和 `sha256sum`。详细说明见[构建文档](docs/build.zh-CN.md)。

```bash
scripts/build.sh           # 生成 dist/hue-init、dist/libhueshim.so、dist/SHA256SUMS
scripts/build.sh --check   # 核对 dist/ 里的两个产物，不编译
scripts/build.sh --sign    # 另外给 hue-init 签名，生成 dist/hue-init.signed
```

## 在 PolarisTerm 里的使用

PolarisTerm 把这两个文件放进它的应用安装包。PolarisTerm 的 `deps/hue.json` 记录 ohpcd-hue 的版本，以及每个文件的大小和 SHA-256。PolarisTerm 构建时从存放本地构建结果的目录、缓存目录或下载地址取得这两个文件；来自缓存和下载的文件必须与记录的 SHA-256 一致。

## 文档

| 文档 | 内容 | 语言 |
|---|---|---|
| [docs/build.md](docs/build.md) | 环境要求、构建、核对、签名 | [English](docs/build.md)、[简体中文](docs/build.zh-CN.md) |
| [docs/how-it-works.md](docs/how-it-works.md) | 转换规则、系统调用、被接管的函数、镜像的目录约定 | [English](docs/how-it-works.md)、[简体中文](docs/how-it-works.zh-CN.md) |
| [docs/image-spec.md](docs/image-spec.md) | 平台约束、镜像格式、构建流程 | [English](docs/image-spec.md)、[简体中文](docs/image-spec.zh-CN.md) |
| [docs/architecture.md](docs/architecture.md) | 运行时的组成、运行方式、与 PolarisTerm 的约定、已知限制、引擎逻辑的分层方案、工作量与迁移路径 | [English](docs/architecture.md)、[简体中文](docs/architecture.zh-CN.md) |
| [docs/testing.md](docs/testing.md) | 测试方案：现有的检查、测试用例、持续集成的建议 | [English](docs/testing.md)、[简体中文](docs/testing.zh-CN.md) |
| [docs/requirements.md](docs/requirements.md) | HUE 的产品说明和需求 | [English](docs/requirements.md)、[简体中文](docs/requirements.zh-CN.md) |
| [docs/ci-flow.md](docs/ci-flow.md) | 持续集成里使用 HUE 的完整流程：目标态的流程与 HUE 一侧的接口契约（设计稿，尚未实施） | [English](docs/ci-flow.md)、[简体中文](docs/ci-flow.zh-CN.md) |
| [docs/ci-gap.md](docs/ci-gap.md) | 在持续集成里使用 HUE：现状盘点、差距清单与开发安排建议 | [English](docs/ci-gap.md)、[简体中文](docs/ci-gap.zh-CN.md) |
| [docs/release.md](docs/release.md) | 发布流程、产物清单、版本号和变更记录 | [English](docs/release.md)、[简体中文](docs/release.zh-CN.md) |
| [docs/fix-plan.md](docs/fix-plan.md) | 运行时缺陷和限制的修复方案 | [English](docs/fix-plan.md)、[简体中文](docs/fix-plan.zh-CN.md) |

## 目录结构

| 路径 | 内容 |
|---|---|
| [`runtime/`](runtime/) | 四个 C 源文件和两个头文件 |
| [`runtime/hue_path.c`](runtime/hue_path.c) | `hue-init` 的路径转换部分：转换规则和读取配置 |
| [`runtime/hue_path.h`](runtime/hue_path.h) | 它的头文件 |
| [`runtime/hue_pidtab.c`](runtime/hue_pidtab.c) | `hue-init` 按被跟踪的线程记录状态的表：判断系统调用进入还是返回用的翻转状态、尚未返回的 `getcwd` 的缓冲区地址；项数没有上限 |
| [`runtime/hue_pidtab.h`](runtime/hue_pidtab.h) | 它的头文件 |
| [`scripts/build.sh`](scripts/build.sh) | 构建、核对和签名 |
| [`scripts/test_host.sh`](scripts/test_host.sh) | 宿主侧的检查，只需要 gcc：路径转换单元和进程号表的单元测试、`runtime/hue_init.c` 的语法检查、`hue-init --version` 的检查 |
| [`scripts/test_trace_host.sh`](scripts/test_trace_host.sh) | 把 `hue-init` 编成 x86_64 的（`-DHUE_HOST_TEST` 让 `runtime/hue_init.c` 里寄存器的布局和系统调用编号用 x86_64 的一份），在本机运行它的跟踪循环，用例是修复方案的 H-01 到 H-14；需要 x86_64 的本机和 gcc。它不代替目标工具链上的编译和真机上的测试 |
| [`tests/`](tests/) | 宿主侧的单元测试（`tests/test_hue_path.c`、`tests/test_hue_pidtab.c`）、检查 `hue-init` 语法用的桩头文件，和 `tests/helper/hue-test-helper.c`：真机测试用的辅助程序源码，本机用 gcc 能编译；用 SDK 编译、签名和在真机上运行要等构建机和真机 |
| [`docs/`](docs/) | 文档 |
| [`VERSION`](VERSION) | 仓库的版本号 |

## 开发

宿主侧的测试只需要 gcc，不需要 OpenHarmony SDK。提交之前先运行它和扫描：

```bash
bash scripts/test_host.sh             # 路径转换单元和进程号表的单元测试、语法检查、--version 检查
bash scripts/test_trace_host.sh       # x86_64 的 hue-init 在本机运行跟踪循环（只在 x86_64 上）
scripts/build.sh --check
python scripts/scan_before_commit.py
python scripts/check_doc_pairs.py     # 中英文文档的小节相同
```

参见 [CONTRIBUTING.zh-CN.md](CONTRIBUTING.zh-CN.md)。

## 安全

漏洞请私下报告，见 [SECURITY.zh-CN.md](SECURITY.zh-CN.md)。

## 许可证

MIT，见 [LICENSE](LICENSE)。文档采用 CC-BY-4.0 许可证。第三方组件列在 [NOTICE](NOTICE) 里，商标见 [TRADEMARKS.md](TRADEMARKS.md)。
