# ohpcd-hue

[English](README.md) | [简体中文](README.zh-CN.md)

ohpcd-hue 是 HUE（Harmony Usermode Engine）的运行时。HUE 是 [PolarisTerm](https://github.com/OpenHarmonyPCDeveloper/polaristerm) 的用户态容器引擎：不用挂载点、叠加文件系统或 chroot，就在 HarmonyOS 个人电脑上运行 OCI 镜像里的软件。做法是由一个不带特权的进程跟踪这些软件，改写它们使用的路径，让路径落在镜像目录或任务的私有目录里。

## 组成

| 产物 | 源文件 | 作用 |
|---|---|---|
| `hue-init` | `runtime/hue_init.c` | 以 `hue-init <命令> [参数…]` 启动一个程序，用 ptrace 跟踪它和它的子进程，在系统调用进入时改写路径参数。 |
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

## 目录结构

| 路径 | 内容 |
|---|---|
| [`runtime/`](runtime/) | 三个 C 源文件和一个头文件 |
| [`scripts/build.sh`](scripts/build.sh) | 构建、核对和签名 |
| [`docs/`](docs/) | 文档 |
| [`VERSION`](VERSION) | 仓库的版本号 |

## 开发

```bash
scripts/build.sh --check
python scripts/scan_before_commit.py
```

参见 [CONTRIBUTING.zh-CN.md](CONTRIBUTING.zh-CN.md)。

## 安全

漏洞请私下报告，见 [SECURITY.zh-CN.md](SECURITY.zh-CN.md)。

## 许可证

MIT，见 [LICENSE](LICENSE)。文档采用 CC-BY-4.0 许可证。第三方组件列在 [NOTICE](NOTICE) 里，商标见 [TRADEMARKS.md](TRADEMARKS.md)。
