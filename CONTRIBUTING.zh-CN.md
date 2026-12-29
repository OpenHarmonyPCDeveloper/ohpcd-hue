# 贡献指南

[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

感谢你参与 ohpcd-hue 的开发。

## 开始之前

- 先读 `README.zh-CN.md`、[工作原理](docs/how-it-works.zh-CN.md)和[镜像规范](docs/image-spec.zh-CN.md)。
- 改一条转换规则，就会改变程序在 HUE 环境里看到的文件。这类改动和较大的改动一样，先开一个议题写清楚问题和做法，再写代码。

## 开发

构建需要带 OpenHarmony SDK 的 DevEco Studio、Bash 和 `sha256sum`。在 Windows 上用 Git Bash 运行下面的命令。环境要求见[构建文档](docs/build.zh-CN.md)。

```bash
bash scripts/test_host.sh
scripts/build.sh
scripts/build.sh --check
scripts/build.sh --sign
python scripts/scan_before_commit.py
python scripts/scan_before_commit_test.py
python scripts/check_doc_pairs.py
```

- `scripts/test_host.sh` 做四件事：
  1. 用 gcc 编译 `runtime/hue_path.c` 和 `tests/test_hue_path.c`，运行路径转换单元的单元测试。
  2. 用 gcc 编译 `runtime/hue_pidtab.c` 和 `tests/test_hue_pidtab.c`，运行进程号表的单元测试。
  3. 用桩头文件 `tests/stub/asm/ptrace.h` 顶替 aarch64 的那个，检查 `runtime/hue_init.c` 的语法。
  4. 把 `runtime/hue_init.c` 编译成宿主侧的 `hue-init`（`-DHUE_HOST_TEST`），运行 `hue-init --version`（用例 V-01）。

  它只需要 gcc，不需要 DevEco Studio；每次提交改动了 `runtime/` 之前都运行它。它不能代替构建。
- `scripts/build.sh` 编译 `runtime/` 下的三个源文件，核对结果并写出 `dist/SHA256SUMS`。`--check` 只核对 `dist/` 里已有的文件。`--sign` 另外给 `hue-init` 签名，它读取的证书变量列在[构建文档](docs/build.zh-CN.md)里。
- 签名工具只接受命令行参数形式的密钥库口令和密钥口令。签名要在自己的开发机上做，不要在多人同时使用的机器上做。
- `scripts/scan_before_commit.py` 扫描将要提交的文件，发现凭据、带具体取值的令牌或口令赋值、内部地址、个人路径或不该入库的文件名时，以退出码 1 结束。它只输出 `路径:行号 [类别]`，类别清单写在脚本开头。持续集成用 `--all` 扫描全部被跟踪的文件。
- `scripts/scan_before_commit_test.py` 是扫描脚本的测试。改了 `scripts/scan_before_commit.py` 之后运行它。持续集成也运行它。
- 一行里带有标记 `scan-allow` 时，「赋值」「内部地址」「个人路径」三类不再报告。这个标记用在注释里的示例或工具里的模式上；它不能跳过「凭据」「文档里的口令」「不该入库的文件名」三类。

<!-- 退出码：scripts/build.sh 文件开头的注释。 -->
`scripts/build.sh` 的退出码如下：

| 退出码 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 编译、核对或签名失败 |
| 2 | 用法错误 |
| 4 | 在 DevEco Studio 里找不到工具 |
| 5 | 证书签名的环境变量没有给齐，或它指向的文件不存在 |

持续集成运行在托管机器上，那里没有 DevEco Studio，所以不编译。它检查 `scripts/build.sh` 的语法、用法输出和退出码，运行扫描和扫描脚本的测试，运行 `scripts/test_host.sh`，用 `-Wall -Wextra` 检查垫片的语法（警告只报告，不使检查失败），并运行文档配对检查。编译出的文件在有 DevEco Studio 的机器上生成。

## 文档

文档放在 `docs/` 下：

- [构建文档](docs/build.zh-CN.md)：环境要求、构建、核对、签名。
- [工作原理](docs/how-it-works.zh-CN.md)：转换规则、系统调用、被接管的函数、镜像的目录约定。
- [镜像规范](docs/image-spec.zh-CN.md)：平台约束、镜像格式、构建流程。
- [架构文档](docs/architecture.zh-CN.md)：运行时的组成、运行方式、与 PolarisTerm 的约定、已知限制。
- [测试方案](docs/testing.zh-CN.md)：现有的检查、测试用例、持续集成的建议。
- [产品说明和需求](docs/requirements.zh-CN.md)：HUE 的产品说明和需求。
- [发布流程](docs/release.zh-CN.md)：发布流程、产物清单、版本号和变更记录。
- [修复方案](docs/fix-plan.zh-CN.md)：运行时缺陷和限制的修复方案。

文档遵守下面几条：

- `docs/` 下的每份文档都有中英文两份：英文版用不带后缀的文件名，中文版的文件名以 `.zh-CN.md` 结尾。两份的小节与顺序相同，改了其中一份，同一个合并请求里改另一份。`scripts/check_doc_pairs.py` 检查 `docs/` 下的文档和顶层的四对（`README`、`CONTRIBUTING`、`CODE_OF_CONDUCT`、`SECURITY`）是否做到这一条；改了文档的合并请求之前运行它。
- 行为变了，文档就要跟着变。改行为的同一个合并请求里更新对应的文档。
- 只写代码确实做了的事。枚举参数、环境变量、退出码的表格旁边用 HTML 注释标出依据的源文件。
- 文档里不出现个人路径和内部地址，扫描脚本会报告这两类。

## 合并请求

1. 一个合并请求只做一件事。
2. 在合并请求里写明怎样核对的：`scripts/build.sh --check` 的输出，以及在 HUE 环境里运行了什么。
3. 不要提交凭据、内网地址或个人数据。不要提交 `dist/` 里的文件，`.gitignore` 已把它们排除在外。
4. 沿用现有的代码风格，注释的语言与详略和周围保持一致。

## 开发者原创声明

本项目用开发者原创声明（DCO）代替贡献者许可协议。每个提交都要带一行 `Signed-off-by:`：

```
git commit -s -m "your message"
```

签署即表示你有权按本项目的许可证提交这份补丁（全文见 https://developercertificate.org/ ）。

## 行为准则

参与本项目须遵守[行为准则](CODE_OF_CONDUCT.zh-CN.md)。
