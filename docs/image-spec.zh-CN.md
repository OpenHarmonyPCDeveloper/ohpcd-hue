# HUE 镜像规范（约束+格式+构建流程 v1.0）

> 2026-10-15 定稿。本文档是镜像制作、打包、部署的唯一约束来源。

## 一、平台约束（全部实测确认）

| 约束 | 原因 | 对镜像的要求 |
|---|---|---|
| **用户签名** | OHOS 仅允许 exec 同 SELinux 域（用户证书签名）的二进制 | 镜像内所有可执行文件必须用户证书签名 |
| **系统二进制不可 exec（ptrace 下）** | 跨域执行限制（seccomp/SELinux） | 镜像必须自带完整工具集（不能依赖 /system/bin/） |
| **系统库可读** | `/lib/` `/usr/lib/` 为透传区 | 镜像的 lib/ 仅放工具链自有库（clang 内部库等），系统 libc/ld-musl 不进镜像 |
| **无 mount/overlay/chroot** | 非特权进程 | 隔离由 ptrace 系统调用拦截层实现 |
| **LD_PRELOAD 不可用** | musl 动态链接器忽略 | 环境一致性由 hue-init（ptrace 包装器）保障 |

## 二、镜像格式

### 2.1 目录结构（完整根文件系统布局）

```
<image-root>/
├── bin/                              ← /bin/ 翻译目标（系统工具签名版）
│   ├── sh                             ← 必须存在（构建脚本依赖）
│   ├── ls, cp, mv, rm, cat           ← coreutils
│   ├── echo, mkdir, rmdir, ln        ← 基础操作
│   ├── test, true, false              ← shell 脚本
│   └── ...                            ← 按需补充
├── usr/
│   ├── bin/                           ← /usr/bin/ 翻译目标
│   │   ├── env, whoami, id           ← 环境工具
│   │   ├── expr, basename, dirname   ← 字符串工具
│   │   └── ...                        ← 按需补充
│   ├── lib/                           ← 扩展库（工具链自有 .so）
│   └── local/
│       ├── bin/                       ← 工具链可执行文件
│       │   ├── clang, clang++         ← 编译器
│       │   ├── cmake, ninja, make     ← 构建工具
│       │   ├── conan                  ← 包管理
│       │   └── ...
│       ├── lib/                       ← libclang.so, libLLVM 等
│       ├── etc/                       ← 工具链配置
│       └── pyenv/                     ← Python + conan 运行环境
├── lib/                               ← 工具链非系统依赖库
├── etc/                               ← 构建需要的配置文件
└── storage/Users/currentUser/          ← HOME 树模板（干净起点）
```

### 2.2 镜像格式

- 格式：OCI layout tar（与 docker save 兼容）或简单 tar.gz
- 元数据：`meta/manifest.json` 包含 tag、创建时间、工具清单、签名摘要
- 校验：sha256 清单（部署时校验 + hue verify 命令）

### 2.3 镜像命名与存储

```
设备存储路径（权威缓存，HOME 清理不影响）：
  /data/storage/el2/base/files/hue/roots/<id>/

物化路径（HOME 下的部署区）：
  /storage/Users/currentUser/.hue/<tag>/
    └── 完整目录结构（从 roots 解包 + 权限 chmod -R a-w）
```

## 三、二进制来源约束

| 工具类别 | 来源 | 签名 | 说明 |
|---|---|---|---|
| **基础工具**（sh、ls、cp、cat…） | **拷贝设备系统二进制** | 用户证书签名 | 保证与系统行为 100% 一致 |
| **构建工具**（make、cmake…） | 从 BOM 源编译 | 用户证书签名 | 工具链自有版本 |
| **编译器**（clang、llvm…） | ohos-sdk 提取 | 用户证书签名 | 编译核心 |
| **Python 环境**（python3、conan…） | OpenHarmony…ci_o.org 包 | 用户证书签名 | 自举环境 |
| **系统库**（libc.so、ld-musl…） | **不进镜像** | — | 透传使用系统版本（ABI 一致性） |

### 关键约束：为什么基础工具必须拷贝系统版本

HUE 内外一致性契约要求：在 HUE 里验证通过的构建流程，在非 HUE 环境部署同样工具链后表现一致。如果 HUE 内的 `/bin/sh` 和系统的 `/bin/sh` 是不同实现（如 bash vs 轻量 sh），构建脚本行为可能不同。

**拷贝系统二进制 + 签名**确保 HUE 内执行的是与系统完全相同的二进制。

## 四、路径翻译规则（ptrace 层）

| 原路径前缀 | 策略 | 翻译目标 | 说明 |
|---|---|---|---|
| `/bin/` | **翻译** | `$IMAGE/bin/` | 基础工具（用户签名版） |
| `/usr/bin/` | **翻译** | `$IMAGE/usr/bin/` | 扩展工具 |
| `~/`（HOME 树） | **翻译** | `$JOB/home/` | HOME 私有化（含 usr/local 符号链接物化） |
| `/tmp/` | **翻译** | 择优物理路径 | /tmp > el2/base/cache > $HOME/tmp |
| `~/.hue/` | **翻译例外** | 只读飞地 | 镜像存储区，跨 Job 共享只读 |
| `/lib/` `/usr/lib/` | **透传** | 原路径 | 系统 libc/动态链接器（ABI 一致性生命线） |
| `/etc/` | **透传**（可覆盖） | 原路径或镜像 | 系统配置只读 |
| `/system/` `/vendor/` | **透传** | 原路径 | 系统区 |
| `/data/storage/el2/base/files/` | **屏蔽** | EACCES | 应用沙箱保护 |
| 其余 | **透传** | 原路径 | 原生行为 |

### 4.1 Overlay（~/usr/local/ 树）

| 操作 | 行为 |
|---|---|
| 读 | upper 有 → upper；否则 lower（镜像）；whiteout → ENOENT |
| 写新文件 | 写入 upper（copy-on-write） |
| 写已有文件 | copy-up（lower → upper 复制后修改） |
| 删除 lower 文件 | whiteout 标记（.wh.<name>） |
| 目录列表 | lower ∪ upper − whiteout |

## 五、签名流程

```
1. 准备二进制（从系统拷贝或从源码编译）
2. 使用 OHOS 签名工具签名（用户证书）
3. 验证：ls -Z <binary> 确认 SELinux context 正确
4. 验证：设备上直接执行确认可用
5. 打包进镜像
```

## 六、镜像构建流程（用 HUE 自身构建——自举验证）

```
步骤 1：在 HUE 面板选择「构建镜像」
步骤 2：选择来源
   ├── 从设备采集（拷贝系统工具 + 签名）
   ├── 从 tar 导入（用户准备的签名工具包）
   └── 从 Huefile 构建（声明式）
步骤 3：HUE 引擎执行构建 Job（在 HUE 隔离环境内）
   ├── 采集/导入工具二进制
   ├── 验证签名
   ├── 组装目录结构
   ├── 生成 sha256 清单
   └── 打包为 OCI tar
步骤 4：镜像注册到 HUE 仓库
步骤 5：测试运行（hue run <image> 'echo hello'）
```

## 七、多实例共享

| 资源 | 共享方式 |
|---|---|
| 镜像（lower 层） | 多 Job 共享同一份（只读，零拷贝） |
| HOME | 每 Job 私有 |
| /tmp | 每 Job 私有（物理隔离） |
| Overlay upper | 每 Job 私有 |
| 应用沙箱 | 屏蔽（不可访问） |

## 八、防篡改

| 层 | 机制 |
|---|---|
| 部署后 | chmod -R a-w（防 pip/conan 自升级污染） |
| HUE 运行时 | ~/.hue/ 只读飞地（ptrace 拒写） |
| 完整性 | 镜像激活时 sha256 校验 + hue verify |
| 重新部署 | 镜像可从 registry/roots 重取（可复现） |
