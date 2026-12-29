# HUE product description and requirements

[English](requirements.md) | [简体中文](requirements.zh-CN.md)

<!--
Versions checked (2026-12-29): ohpcd-hue 5b07126; polaristerm ca96fc1; ohpcd-architecture 061cb00;
ohpcd-platform 7ebbf84c; ohpcd-artifacts 8fda841. A "Basis" is written as "repository path:line", where the line
numbers are those of that version at the time of checking. This file only describes; it changes no program.
Nothing was built or run on a device.
-->

This document says what HUE is, who uses it, what it can do today, what still has to be done, and which matters wait for the boss (the owner of the ohpcd project group). It states only facts that were checked, each with its basis; what was not verified is listed in section 9.

## 1. Positioning

HUE (Harmony Usermode Engine) is a user-space container engine: it runs the software of an OCI image on a HarmonyOS PC without mount points, an overlay file system or a chroot. An unprivileged process traces the software and rewrites the paths it uses, so that they fall inside the image directory or the private directory of a job (ohpcd-hue `README.zh-CN.md:5`).

This repository, ohpcd-hue, currently holds the runtime of HUE: the path-translation tracer `hue-init`, the shim `libhueshim.so`, the build and pre-commit scan scripts, and three documents (how it works, the image specification, build) (ohpcd-hue `README.zh-CN.md:9-12`, `:32-45`). The engine logic — importing images, building images, running jobs and opening a terminal in an environment — is not in this repository; it is in `src/main/hue.ts` in the main process of PolarisTerm (ohpcd-architecture `07-模块分解.md:378`).

The direct consumer of the runtime is PolarisTerm (ohpcd-hue `README.zh-CN.md:28`). The end users are developers who use PolarisTerm on a HarmonyOS PC and need to run or build software in a container environment (polaristerm `README.zh-CN.md:18`). Whether applications other than PolarisTerm use HUE has not been decided (section 2.3).

The boss's instruction of 2026-12-29 21:49 (quoted verbatim; the directory path at the start of the original is not written into documents under the repository's rules, and is replaced with "the ohpcd-hue repository", see ohpcd-hue `CONTRIBUTING.zh-CN.md:48`; the original is in Chinese): 「ohpcd-hue 仓库是一个我们定义的 HUE 用户态“容器”引擎，他的构成比较像 runner，是二进制形式，需要你按照 runner 的团队模式建立一个团队，整体归属于 ohpcd 大项目群」. In English: the ohpcd-hue repository is a HUE user-space "container" engine of our own definition; its make-up is rather like that of runner, in binary form; a team is to be set up following the runner team model, and the whole belongs to the ohpcd project group. On this basis this product line was established, with the roles of product manager, architect, developer, tester, and build and release.

## 2. Users and use cases

### 2.1 Users

| User | What they do with HUE | Basis |
|---|---|---|
| End user (developer) | Runs jobs, builds images, opens a terminal, and imports and exports images in the HUE environment of PolarisTerm | polaristerm `README.zh-CN.md:18`; `src/renderer/src/HuePanel.tsx:298-315` |
| Host application PolarisTerm | Takes `hue-init` and `libhueshim.so`, and starts `hue-init` child processes to run jobs, terminals and the `RUN` step of builds | polaristerm `deps/hue.json:3-26`; `src/main/hue.ts:751-787`, `:835-907`, `:1186` |
| Image author | Makes images that can be used in HUE: executables must be signed and the image carries its own tools | ohpcd-hue `docs/image-spec.zh-CN.md:9-10`; polaristerm `docs/known-limitations.zh-CN.md:56` |
| Contributors and maintainers of this repository | Build, check, sign, run the pre-commit scan, write documents in Chinese and English | ohpcd-hue `CONTRIBUTING.zh-CN.md:14-26`, `:41-48` |

### 2.2 Use cases

| Use case | Where it is implemented today | Basis |
|---|---|---|
| Open an interactive terminal in a HUE environment | PolarisTerm: `hueShellEnv` prepares the environment; the terminal session starts the shell of the image through `hue-init` | polaristerm `src/main/hue.ts:832-908`; `src/main/index.ts:218-250`; `src/renderer/src/HuePanel.tsx:141-160` |
| Build an image | PolarisTerm: builds with a subset of the Dockerfile instructions; `RUN` runs through `hue-init` | polaristerm `src/main/hue.ts:1120-1316`; `src/renderer/src/HuePanel.tsx:163-170` |
| Run a one-off job | PolarisTerm: `hueRun` runs through `hue-init` in trace mode; the interface exists in the main process and in the preload script, and no caller was found in the user-interface code | polaristerm `src/main/hue.ts:730-830`, `:1556`; `src/preload/index.ts:142-143` |
| Import an image | PolarisTerm: pull from a registry, download from a URL, pull from the general artifact repository, import from a tar archive | polaristerm `src/main/hue.ts:464-536`, `:450-462`, `:382-445`, `:540-601` |
| Export or delete an image, reclaim unused layers | PolarisTerm | polaristerm `src/main/hue.ts:296-326`, `:1547-1555`, `:1320-1340` |
| View processes and resource usage inside a container, stop a container | PolarisTerm | polaristerm `src/main/hue.ts:1019-1080`; `src/renderer/src/HuePanel.tsx:347-353` |
| Make a base image from an installed Python runtime | PolarisTerm | polaristerm `src/main/hue.ts:1348-1394` |
| Build and sign the runtime | This repository | ohpcd-hue `scripts/build.sh:4-13` |

### 2.3 Whether other applications use HUE (to be decided)

Whether applications other than PolarisTerm (including ohpcd-runner) should run jobs in a HUE environment has not been decided. Reasons:

- hue does not appear in the source code of ohpcd-runner (section 6.2).
- HUE is not a security boundary (section 5) and cannot replace the isolation the Runner has today.
- Running through `hue-init` has preconditions: the system call numbers cover only one processor architecture (ohpcd-hue `runtime/hue_init.c:78-92`); a code comment in PolarisTerm records that the outer program being traced must be a binary signed with the user certificate (polaristerm `src/main/hue.ts:721-723`).
- Whether the Runner has jobs that must use the tools of a container image has not been verified.

This is listed in section 8.4 and waits for the boss's decision.

## 3. Current capabilities

The "repository" named with each basis is where the evidence is: ohpcd-hue is this repository, polaristerm is the repository of PolarisTerm, and ohpcd-architecture is the company's overall architecture repository.

### 3.1 What this repository has

<!-- Basis: runtime/hue_init.c, runtime/hue_shim.c, scripts/build.sh, scripts/scan_before_commit.py, .github/workflows/ci.yml. -->

| No. | Capability | Basis |
|---|---|---|
| A-01 | `hue-init`: starts a program as `hue-init <command> [args...]` and traces it and its child processes with ptrace | ohpcd-hue `runtime/hue_init.c:3-13`, `:386-420` |
| A-02 | 11 path translation rules; only absolute paths are translated | ohpcd-hue `runtime/hue_init.c:155-245`; `docs/how-it-works.zh-CN.md:82-94` |
| A-03 | Handles 11 system calls that take a path argument (for `symlinkat` no argument is rewritten); translates the path back when `getcwd` returns | ohpcd-hue `runtime/hue_init.c:357-384`, `:337-354`; `docs/how-it-works.zh-CN.md:45-60` |
| A-04 | 5 environment variables: `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP`, `HUE_HOME_REAL`, `HUE_TRACE_DEBUG` | ohpcd-hue `runtime/hue_init.c:102-114`; `docs/how-it-works.zh-CN.md:110-116` |
| A-05 | Exit codes: that of the traced program; 128 plus the signal number when it is killed by a signal; 126 when tracing cannot start; 127 when the command cannot be run | ohpcd-hue `runtime/hue_init.c:396-405`, `:430-439` |
| A-06 | Debug log switch `HUE_TRACE_DEBUG`; when set, every rewrite is printed to standard error | ohpcd-hue `runtime/hue_init.c:113`, `:261` |
| A-07 | `libhueshim.so`: interposes 26 libc functions in the `LD_PRELOAD` way, with path mapping, a deny list and an overlay | ohpcd-hue `runtime/hue_shim.c:74-148`, `:181-421`; `scripts/build.sh:110-111` |
| A-08 | Build, check and sign script: cross-compiles the two outputs, checks their architecture, type, needed libraries and exported symbols; `--sign` signs `hue-init` and reads the signature back | ohpcd-hue `scripts/build.sh:54-62`, `:125-188`, `:199-253` |
| A-09 | Every build writes `dist/SHA256SUMS` | ohpcd-hue `scripts/build.sh:283-290` |
| A-10 | Pre-commit scan: looks for credentials, internal addresses, personal paths and file names that should not be committed; it has its own tests | ohpcd-hue `scripts/scan_before_commit.py:2-14`; `scripts/scan_before_commit_test.py:1-5` |
| A-11 | Continuous integration: checks the script's syntax and usage output, and scans all tracked files; it does not compile | ohpcd-hue `.github/workflows/ci.yml:17-22` |
| A-12 | Documents: README, how it works, image specification and build, each in Chinese and English | ohpcd-hue `README.zh-CN.md:32-36` |
| A-13 | Version file, currently 0.1.0 | ohpcd-hue `VERSION:1` |
| A-14 | Contribution rules: commits carry a Developer Certificate of Origin; documents under `docs/` come in Chinese and English; documents contain no personal paths or internal addresses | ohpcd-hue `CONTRIBUTING.zh-CN.md:45-48`, `:57-65` |

### 3.2 What is in PolarisTerm (the engine logic)

<!-- Basis: polaristerm src/main/hue.ts, src/main/index.ts, src/renderer/src/HuePanel.tsx, deps/hue.json, tools/stage-hue.ps1. -->

| No. | Capability | Basis |
|---|---|---|
| B-01 | Engine module `src/main/hue.ts` (1,578 lines): manages image import, image build and job execution | polaristerm `src/main/hue.ts:1-12`; ohpcd-architecture `07-模块分解.md:378` |
| B-02 | Images are stored under `hue/` in the application data directory, with the sub-directories `blobs/sha256`, `roots`, `meta`, `tmp`, `cache` and `transfer` | polaristerm `src/main/index.ts:1577`; `src/main/hue.ts:59-61`, `:174`; `docs/architecture.zh-CN.md:116` |
| B-03 | Pull from a registry: fetches the manifest or manifest list (preferring arm64), downloads each blob and checks its SHA-256, and unpacks the layers one by one | polaristerm `src/main/hue.ts:464-536`, `:356-380`, `:122-149` |
| B-04 | Import a tar archive: `docker save` format, OCI layout, or a root filesystem archive without a manifest | polaristerm `src/main/hue.ts:540-601` |
| B-05 | Download a tar directly from a URL and import it | polaristerm `src/main/hue.ts:450-462` |
| B-06 | Pull from the general artifact repository: reads the entry of category `image` in the artifact manifest, downloads, checks and imports it, and reads the shell and environment variables from `hue_meta` | polaristerm `src/main/hue.ts:382-445` |
| B-07 | Export as a tar compatible with `docker save` | polaristerm `src/main/hue.ts:296-326` |
| B-08 | Build an image: supports `FROM` (an empty base or a local base image), `RUN`, `COPY`, `ADD`, `ENV`, `WORKDIR` and `SHELL`, records `LABEL`, `ARG` and `USER`, and skips and reports other instructions; keeps a content-addressed cache per instruction | polaristerm `src/main/hue.ts:1096-1223` |
| B-09 | One-off job: `hueRun`. When tracing is requested, the system is HarmonyOS and `hue-init` has been extracted, it runs through `hue-init`; otherwise it runs directly with the system shell | polaristerm `src/main/hue.ts:730-830` |
| B-10 | Interactive terminal: `hueShellEnv` prepares the environment and starts the shell of the image through `hue-init` | polaristerm `src/main/hue.ts:832-908`; `src/main/index.ts:218-250` |
| B-11 | At application start, extracts the `hue-init` of the application package to `.hue-bin/hue-init` in the user's home directory | polaristerm `src/main/hue.ts:1422-1458` |
| B-12 | Takes the two outputs according to the version, size and SHA-256 recorded in `deps/hue.json`; no download address is recorded, so they can only come from the directory named by an environment variable, the local build directory next to the repository, or the cache directory | polaristerm `deps/hue.json:3-26`; `tools/stage-hue.ps1:1-17`; `docs/build.zh-CN.md:88-95` |
| B-13 | Container monitoring: process tree, CPU, memory, read and write volume; stops a container by its process tree | polaristerm `src/main/hue.ts:1019-1080` |
| B-14 | User interface: the HUE panel, with import, build, pull, run, export, delete, reclaim, log and other operations | polaristerm `src/renderer/src/HuePanel.tsx:119`, `:206`, `:298-315`, `:509-512` |
| B-15 | Makes a base image from an installed Python runtime | polaristerm `src/main/hue.ts:1348-1394` |
| B-16 | File transfer service between a PC browser and the device, used to upload build material and download exported images | polaristerm `src/main/hue.ts:169-275` |
| B-17 | Logs: a job's output is written to `hue.log` in the job directory; the debug log of the main process uses the `hue` tag | polaristerm `src/main/hue.ts:797-810`, `:1559`; `docs/troubleshooting.zh-CN.md:12` |

### 3.3 What the documents mention but does not exist (gaps)

<!-- Basis: docs/image-spec.zh-CN.md compared with runtime/hue_init.c, runtime/hue_shim.c and polaristerm src/main/hue.ts. -->

| No. | What the document says | What is actually the case | Basis |
|---|---|---|---|
| C-01 | There is a `hue verify` command for checking an image | This repository has no such command; neither does the engine in PolarisTerm | ohpcd-hue `docs/image-spec.zh-CN.md:51`, `:149`; the repository's file list; polaristerm `src/main/hue.ts:1498-1574` (no check among the interfaces) |
| C-02 | There is `hue run <image> <command>` | This repository has no such command; in PolarisTerm it appears only in the text of one progress message | ohpcd-hue `docs/image-spec.zh-CN.md:130`; polaristerm `src/main/hue.ts:1391` |
| C-03 | Images can be built "from a Huefile (declarative)" | Not in this repository; PolarisTerm only has a parsing function of that name, and the build input is the text typed into the panel | ohpcd-hue `docs/image-spec.zh-CN.md:122`; polaristerm `src/main/hue.ts:1096`; `src/renderer/src/HuePanel.tsx:168-169` |
| C-04 | Choose "build image" in the "HUE panel"; one source is "collect from the device" | The panel is in PolarisTerm, not in this repository; the panel's build passes no context directory, and there is no "collect from the device" | ohpcd-hue `docs/image-spec.zh-CN.md:118-121`; polaristerm `src/renderer/src/HuePanel.tsx:169` |
| C-05 | After a build the "image is registered in the HUE repository", and images can be fetched again from the repository | There is no such repository; images are only recorded in the local `meta/images.json` | ohpcd-hue `docs/image-spec.zh-CN.md:129`, `:150`; polaristerm `src/main/hue.ts:56`, `:102-104` |
| C-06 | Image metadata is `meta/manifest.json`, containing the tag, creation time, tool list and signature digest | PolarisTerm records `meta/images.json`; its fields have no tool list and no signature digest | ohpcd-hue `docs/image-spec.zh-CN.md:50`; polaristerm `src/main/hue.ts:31-42`, `:56` |
| C-07 | Images are stored in `/data/storage/el2/base/files/hue/roots/<id>/` on the device and in `.hue/<tag>/` in the user's home directory | The code of PolarisTerm keeps images under `hue/` in the application data directory, and the private directory of an interactive environment is `shells/<tag>` inside it; the two disagree, and it is unresolved | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`; polaristerm `src/main/index.ts:1577`; `src/main/hue.ts:524`, `:842`; ohpcd-architecture `08-详细架构图集.md:119` |
| C-08 | The path translation table says "the rest: pass through, original path" | The code translates every other path outside the system directory whitelist into the image root | ohpcd-hue `docs/image-spec.zh-CN.md:93`; `runtime/hue_init.c:219-240` |
| C-09 | The application data directory is "blocked" and access returns `EACCES`; "application sandbox: blocked (not accessible)" | `hue-init` has no blocking logic; a deny list exists only in the shim | ohpcd-hue `docs/image-spec.zh-CN.md:92`, `:141`; `runtime/hue_shim.c:43-47`, `:77`; `runtime/hue_init.c` (no deny list in the whole file) |
| C-10 | Overlay: read, copy-on-write, whiteout, merged directory listing | `hue-init` only does "use the upper layer if it has the path, otherwise the image if it has it, otherwise write to the upper layer"; copy-on-write, whiteout and merged listing exist only in the shim | ohpcd-hue `docs/image-spec.zh-CN.md:95-103`; `runtime/hue_init.c:161-174`; `runtime/hue_shim.c:85-148`, `:335-400` |
| C-11 | Tamper protection: write permission removed after deployment; `~/.hue` is a read-only area that the runtime refuses to write to; sha256 is checked when an image is activated | None of these are in the code of this repository; `hue-init` only maps the path of `~/.hue` | ohpcd-hue `docs/image-spec.zh-CN.md:143-150`; `runtime/hue_init.c:175-178` |
| C-12 | Basic tools are "copies of the device's system binaries", then signed | A code comment in PolarisTerm records the opposite measurement: copies of system binaries cannot be executed | ohpcd-hue `docs/image-spec.zh-CN.md:68`; polaristerm `src/main/hue.ts:1343-1345`, `:1265-1267` |
| C-13 | Change log | Only an empty template; there is no entry for 0.1.0 | ohpcd-hue `CHANGELOG.md:1-8` |
| C-14 | Tests of the runtime | The only tests in the repository are those of the scan script; continuous integration does not compile | ohpcd-hue `scripts/scan_before_commit_test.py:1-5`; `.github/workflows/ci.yml:17-22` |

The places where the image specification disagrees with the code are being reviewed separately by the architect; this section only lists the comparison.

## 4. Requirements

Priority is one of three: Must, Should, May. Status is one of three: Present, Partly, Missing. Parentheses say where the implementation is today.

| No. | Requirement | Priority | Status |
|---|---|---|---|
| REQ-01 | Running a job | Must | Present (this repository) |
| REQ-02 | Path translation rules | Must | Partly |
| REQ-03 | Coverage of system calls | Should | Partly |
| REQ-04 | Supported platforms | Should | Partly |
| REQ-05 | Image import | Must | Present (PolarisTerm) |
| REQ-06 | Image build | Must | Present (PolarisTerm) |
| REQ-07 | Image format, metadata and storage location | Must | Missing |
| REQ-08 | Image verification | Must | Partly |
| REQ-09 | Image export, deletion and reclaiming | Should | Present (PolarisTerm) |
| REQ-10 | Signing `hue-init` | Must | Present (this repository) |
| REQ-11 | Signing the executables inside an image | Must | Partly |
| REQ-12 | Protection of signing material and passphrases | Must | Present (this repository) |
| REQ-13 | Version number and change log | Must | Partly |
| REQ-14 | Distribution | Must | Partly |
| REQ-15 | Reproducible build and list of outputs | Should | Partly |
| REQ-16 | Interface with the host application | Must | Partly |
| REQ-17 | Keeping or dropping `libhueshim.so` | Must | Partly |
| REQ-18 | How the host application takes the outputs | Should | Present (PolarisTerm) |
| REQ-19 | Documents agree with the code | Must | Missing |
| REQ-20 | Documents in Chinese and English | Must | Present (this repository) |
| REQ-21 | Tests of the runtime | Must | Missing |
| REQ-22 | Checking the build outputs | Should | Present (this repository) |
| REQ-23 | Logging and troubleshooting | Should | Partly |
| REQ-24 | Statement of boundaries | Must | Partly |
| REQ-25 | Layering and moving of the engine logic | Should | Missing |

### 4.1 Running jobs and path translation

**REQ-01 Running a job**　Priority: Must　Status: Present (this repository)

- Description: start a program as `hue-init <command> [args...]`, trace it and its child processes with ptrace, and rewrite path arguments when a system call is entered.
- Acceptance criteria: with no command it prints the usage and exits with 1; the exit code is that of the traced program; when the program is killed by a signal it is 128 plus the signal number; child processes created with `fork` or `clone` are traced as well.
- Basis: ohpcd-hue `runtime/hue_init.c:386-420`, `:423-489`; `docs/how-it-works.zh-CN.md:22-39`.

**REQ-02 Path translation rules**　Priority: Must　Status: Partly

- Description: translate absolute paths into the image directory or the job's private directory by the 11 rules in section 2.4 of the how-it-works document; relative paths are not rewritten.
- Acceptance criteria: every rule has at least one automated test case; the rule table in the how-it-works document corresponds to the code rule by rule; the rule table in section 4 of the image specification agrees with the code.
- Basis: ohpcd-hue `runtime/hue_init.c:155-245`; `docs/how-it-works.zh-CN.md:82-94`; `docs/image-spec.zh-CN.md:82-93` (disagrees with the code, see C-08 and C-09).

**REQ-03 Coverage of system calls**　Priority: Should　Status: Partly

- Description: state which system calls take a path argument (11 are listed today; for `symlinkat` no argument is actually rewritten) and that only `getcwd` is handled on return; explain the effect for the arguments that are not rewritten (the new path of `renameat`, the link path of `symlinkat`, `linkat`, `truncate`).
- Acceptance criteria: the table in the document matches the branches in the code; every listed system call has an automated test case; the known cases that are not rewritten are written into the known limitations.
- Basis: ohpcd-hue `runtime/hue_init.c:357-384`; `docs/how-it-works.zh-CN.md:43-60`.

**REQ-04 Supported platforms**　Priority: Should　Status: Partly

- Description: state the processor architecture the runtime supports (AArch64), the target system (HarmonyOS, musl) and the build environment; fail clearly on unsupported platforms.
- Acceptance criteria: the README states the supported range; "the system call numbers cover only one architecture" is stated in the documentation.
- Basis: ohpcd-hue `runtime/hue_init.c:78-92`; `docs/build.zh-CN.md:26-29`; `README.zh-CN.md:5`.

### 4.2 Images

**REQ-05 Image import**　Priority: Must　Status: Present (PolarisTerm)

- Description: images can be pulled from a registry and imported from tar archives (the `docker save` format, the OCI layout, and a root filesystem archive without a manifest).
- Acceptance criteria: each source has a record of both a success and a failure; after an import the image appears in the image list with its layers, environment variables and working directory.
- Basis: polaristerm `src/main/hue.ts:464-536`, `:540-601`; `docs/architecture.zh-CN.md:117`.

**REQ-06 Image build**　Priority: Must　Status: Present (PolarisTerm)

- Description: build an image with a subset of the Dockerfile instructions; unsupported instructions are skipped and reported; `RUN` runs inside the image through `hue-init`.
- Acceptance criteria: the list of supported instructions is the same in the documentation and the code; using `RUN` after `FROM scratch` gives a clear error; a built image can be run directly.
- Basis: polaristerm `src/main/hue.ts:1120-1223`, `:1167-1194`; `docs/known-limitations.zh-CN.md:55` (the list differs from the code, see P-2 in section 6.4).

**REQ-07 Image format, metadata and storage location**　Priority: Must　Status: Missing

- Description: the format, metadata and storage location described in the image specification agree with the actual implementation.
- Acceptance criteria: the storage location, metadata file and format in the image specification agree with the code or are marked as planned; the item "storage location of HUE images" recorded in the architecture repository can be closed.
- Basis: ohpcd-hue `docs/image-spec.zh-CN.md:47-62`; polaristerm `src/main/index.ts:1577`; `src/main/hue.ts:31-42`; ohpcd-architecture `08-详细架构图集.md:119`.

**REQ-08 Image verification**　Priority: Must　Status: Partly

- Description: check the content digest when an image is imported; and decide whether an image is checked again before it is run.
- Acceptance criteria: when pulling from a registry, a blob whose digest does not match is rejected; when importing from a tar, the digest of every layer is recorded; when pulling from the general artifact repository, an entry without a digest is handled in a defined way; "check before running or not" has a conclusion that is written into the documentation.
- Basis: polaristerm `src/main/hue.ts:356-380`, `:513-521`, `:586-591`, `:421-427`; ohpcd-hue `docs/image-spec.zh-CN.md:51`, `:149` (a check is described but not implemented).

**REQ-09 Image export, deletion and reclaiming**　Priority: Should　Status: Present (PolarisTerm)

- Acceptance criteria: an exported archive can be imported on another device; after an image is deleted its root directory is deleted; reclaiming does not affect images still in use.
- Basis: polaristerm `src/main/hue.ts:296-326`, `:1547-1555`, `:1320-1340`.

### 4.3 Signing

**REQ-10 Signing `hue-init`**　Priority: Must　Status: Present (this repository)

- Description: `scripts/build.sh --sign` signs `hue-init` and saves it as `dist/hue-init.signed`; the signature is read back and checked; when the certificate variables are incomplete the script stops and does not fall back to self-signing.
- Acceptance criteria: the script fails when the signature read back does not match the expected kind; when any certificate variable is missing the exit code is 5; no passphrase appears in the script's output.
- Basis: ohpcd-hue `scripts/build.sh:199-253`; `docs/build.zh-CN.md:54-98`.

**REQ-11 Signing the executables inside an image**　Priority: Must　Status: Partly

- Description: every executable in an image is signed with the user certificate, and the image carries the tools it needs (a platform constraint).
- Acceptance criteria: the image specification states how to check a signature; the process of making an image has a step that checks signatures and leaves a record.
- Basis: ohpcd-hue `docs/image-spec.zh-CN.md:9-10`, `:105-113`; polaristerm `docs/known-limitations.zh-CN.md:56`.

**REQ-12 Protection of signing material and passphrases**　Priority: Must　Status: Present (this repository)

- Acceptance criteria: certificates and passphrases are read only from environment variables; there is no signing material in the repository; the pre-commit scan stops an accidental commit.
- Basis: ohpcd-hue `scripts/build.sh:22-27`, `:234-246`; `.gitignore:8-17`; `scripts/scan_before_commit.py:16-21`.

### 4.4 Version and distribution

**REQ-13 Version number and change log**　Priority: Must　Status: Partly

- Description: every release updates `VERSION` and `CHANGELOG.md`.
- Acceptance criteria: `CHANGELOG.md` has an entry for 0.1.0; every later release has an entry.
- Basis: ohpcd-hue `VERSION:1`; `CHANGELOG.md:1-8`.

**REQ-14 Distribution**　Priority: Must　Status: Partly (waits for the boss's decision, see section 8.3)

- Description: the host application takes `hue-init` and `libhueshim.so` by "version + SHA-256"; whether to provide an official download address or Release needs a conclusion.
- Acceptance criteria: the version and SHA-256 recorded in `deps/hue.json` of PolarisTerm correspond to one release of this repository; the outputs can be obtained as documented on a computer that has no local build directory (if an official address is decided).
- Basis: polaristerm `deps/hue.json:3-6`; `tools/stage-hue.ps1:1-17`; `docs/build.zh-CN.md:88-95`; ohpcd-hue `docs/build.zh-CN.md:112-113`.

**REQ-15 Reproducible build and list of outputs**　Priority: Should　Status: Partly

- Description: every build writes `SHA256SUMS`; rebuilding from the same source with the same DevEco Studio gives the same SHA-256.
- Acceptance criteria: two consecutive builds produce the same `SHA256SUMS`; the release record states the DevEco Studio version used.
- Basis: ohpcd-hue `scripts/build.sh:283-290`; `docs/build.zh-CN.md:114` (the SHA-256 depends on the DevEco Studio used to compile).

### 4.5 Interface with the host application

**REQ-16 Interface with the host application**　Priority: Must　Status: Partly

- Description: the command line, environment variables and exit codes of `hue-init` are the interface the host application depends on; a change updates the documentation in the same pull request and is told to PolarisTerm in advance.
- Acceptance criteria: the interface has its own section in the documentation; every addition, removal and change of an environment variable or exit code is recorded; the way PolarisTerm calls it — for jobs, terminals and builds — agrees with the documentation.
- Basis: ohpcd-hue `runtime/hue_init.c:13-19`; `docs/how-it-works.zh-CN.md:106-116`; polaristerm `src/main/hue.ts:749-780`, `:860-865`, `:1180-1186`.

**REQ-17 Keeping or dropping `libhueshim.so`**　Priority: Must　Status: Partly (waits for the boss's decision, see section 8.2)

- Description: decide whether it keeps being distributed with the application package or stops being distributed.
- Acceptance criteria: the documentation, the build script and the record of PolarisTerm agree; if distribution stops, the file is no longer in the application package.
- Basis: ohpcd-hue `README.zh-CN.md:12`; polaristerm `src/main/hue.ts:750-761`; `deps/hue.json:18-23`; `docs/known-limitations.zh-CN.md:54`.

**REQ-18 How the host application takes the outputs**　Priority: Should　Status: Present (PolarisTerm)

- Acceptance criteria: when the outputs are not found, or their SHA-256 differs from the record, the staging script stops the build and says why.
- Basis: polaristerm `tools/stage-hue.ps1:1-17`; `docs/build.zh-CN.md:88-95`. Whether the recorded SHA-256 corresponds to a build of the current source of this repository has not been verified (section 9).

### 4.6 Documentation, tests, logs

**REQ-19 Documents agree with the code**　Priority: Must　Status: Missing

- Description: documents state only what the code actually does; what the specification describes but is not implemented is corrected or marked as planned.
- Acceptance criteria: every item in section 3.3 has an outcome (corrected, marked as planned, or removed); the architect's review conclusions on the image specification are carried out.
- Basis: ohpcd-hue `CONTRIBUTING.zh-CN.md:47`; section 3.3 of this document.

**REQ-20 Documents in Chinese and English**　Priority: Must　Status: Present (this repository)

- Acceptance criteria: every document under `docs/` exists in Chinese and in English with the same sections and order; when one is changed, the other is changed in the same pull request.
- Basis: ohpcd-hue `CONTRIBUTING.zh-CN.md:45`.

**REQ-21 Tests of the runtime**　Priority: Must　Status: Missing

- Description: build automated tests for the path translation rules, the rewriting of system calls and the reverse translation of `getcwd`, and run them on a computer that has DevEco Studio.
- Acceptance criteria: every translation rule has a test case; the tests can be run with one command; the test results are written into the pull request.
- Basis: ohpcd-hue `scripts/scan_before_commit_test.py:1-5` (the only tests in the repository); `.github/workflows/ci.yml:17-22` (continuous integration does not compile).

**REQ-22 Checking the build outputs**　Priority: Should　Status: Present (this repository)

- Acceptance criteria: all five items — architecture, type, needed shared libraries, exported symbols and symbol table — are checked; when one fails nothing is written into `dist/`.
- Basis: ohpcd-hue `scripts/build.sh:125-188`, `:272`.

**REQ-23 Logging and troubleshooting**　Priority: Should　Status: Partly

- Description: the debug log of `hue-init` has a switch; the host application can match a job with its log; common problems have troubleshooting notes.
- Acceptance criteria: with the switch on, every path rewrite can be seen; a job's output and exit code can be looked up in the host application; the troubleshooting document covers problems such as "a file of the image cannot be seen" and "the terminal fails to start".
- Basis: ohpcd-hue `runtime/hue_init.c:113`, `:261`; polaristerm `src/main/hue.ts:766-768`, `:797-810`, `:1559`; `docs/troubleshooting.zh-CN.md:43`, `:72-77`.

**REQ-24 Statement of boundaries**　Priority: Must　Status: Partly

- Description: the documentation states what HUE does not promise (section 5); the README of this repository must say so too.
- Acceptance criteria: the README has a section stating that HUE is not a security boundary; the image specification no longer contains "blocked" or "read-only" claims that are not implemented.
- Basis: polaristerm `docs/security.zh-CN.md:108`; `src/main/hue.ts:891-893`; ohpcd-hue `docs/image-spec.zh-CN.md:141`, `:148`.

### 4.7 Engine logic

**REQ-25 Layering and moving of the engine logic**　Priority: Should　Status: Missing (when and in what form wait for the boss's decision, see section 8.1)

- Description: the engine logic — importing, building, running jobs and terminals — is now in the main process of PolarisTerm; under the plan already confirmed it enters this repository as the second step, after layering.
- Acceptance criteria: after the move this repository has a module description and tests for the engine part; PolarisTerm uses the engine through a defined interface; the documentation on both sides is updated together.
- Basis: ohpcd-architecture `06-决定记录.md:55`; `07-模块分解.md:378`; polaristerm `src/main/hue.ts:1-12`.

## 5. Non-goals and boundaries

Going by the existing documentation and code, HUE does not promise the following today.

- **It is not a security boundary.** A HUE environment runs with the application's own permissions and uses no mount points, overlay file system or chroot; a program can see the files of an image because `hue-init` rewrites the path arguments of the system calls it issues (polaristerm `docs/security.zh-CN.md:108`). The help text that PolarisTerm writes into the environment also says that the process table of the device is visible inside the environment, that there are no CPU or memory quotas, and that the network uses the device's network stack directly (polaristerm `src/main/hue.ts:891-893`).
- **It does not isolate the home directory.** A path that starts with the real home directory is left untranslated except under `usr/local` and `.hue` (ohpcd-hue `runtime/hue_init.c:180-183`). In an interactive terminal `HOME` is the real `HOME` of the device (polaristerm `src/main/hue.ts:853`); in a one-off job `HOME` is the job's private directory (polaristerm `src/main/hue.ts:677`, `:763`).
- **Only absolute paths are translated.** Relative paths are not rewritten (ohpcd-hue `docs/how-it-works.zh-CN.md:65`).
- **Only the listed system calls are handled.** System calls outside the table in section 2.2 of the how-it-works document are not processed (ohpcd-hue `docs/how-it-works.zh-CN.md:43`).
- **The original path is kept when the scratch area cannot be written.** When the translated path cannot be written onto the stack of the traced process, the program continues with its original path (ohpcd-hue `docs/how-it-works.zh-CN.md:66`).
- **It does not provide the system's C library or dynamic linker.** The system libc and dynamic linker are not put into the image; programs in the image use the system's copy (ohpcd-hue `docs/how-it-works.zh-CN.md:197`).
- **Builds support only some instructions.** Only `FROM`, `RUN`, `COPY`, `ADD`, `ENV`, `WORKDIR`, `LABEL` and `ARG` are supported; other instructions are skipped and reported (polaristerm `docs/known-limitations.zh-CN.md:55`).
- **`libhueshim.so` takes no part in running jobs.** `LD_PRELOAD` has no effect on this platform's C library, and jobs run only through `hue-init` (polaristerm `docs/known-limitations.zh-CN.md:54`).
- **It does not replace the Runner's isolation.** The two have no relationship today (section 6.2).
- **Build results are not guaranteed to be the same across tool chains.** The SHA-256 of the two outputs depends on the DevEco Studio used to compile (ohpcd-hue `docs/build.zh-CN.md:114`); the build script does not check whether the signed `hue-init` can run on a device (ohpcd-hue `docs/build.zh-CN.md:98`).

## 6. Relationship with related product lines

### 6.1 PolarisTerm

PolarisTerm is the only host application of HUE today. It takes the two outputs of this repository, its main process holds the engine logic, and its HUE panel is the user interface. The two repositories refer to the outputs by "version + SHA-256", without submodules and without keeping a copy of the source (ohpcd-architecture `06-决定记录.md:55`). The documentation of PolarisTerm attributes the runtime's path translation to this repository (polaristerm `docs/architecture.zh-CN.md:114`).

### 6.2 ohpcd-runner

Searching the tracked files of the seven repositories ohpcd-runner, ohpcd-ai, ohpcd-kernel, ohpcd, ohpcd-platform, ohpcd-ci and ohpcd-artifacts for the keyword hue (case-insensitive) gives:

| Repository | Result |
|---|---|
| ohpcd-runner | Does not occur |
| ohpcd-ai, ohpcd-kernel, ohpcd, ohpcd-ci | Only lines of checksums and test data that happen to contain these letters; not references to HUE |
| ohpcd-platform, ohpcd-artifacts | Substantive references, see section 6.3 |

hue does not occur in the source code of the Runner. The diagram drafts of the architecture repository also record that the strong isolation of the Runner rests on other mechanisms on Linux, not on HUE, and that a Runner built for HarmonyOS declares itself degraded by default (ohpcd-architecture `图/详细架构/dg_07_worker_app_internals.py:430-431`). Whether the Runner's jobs run in a HUE environment waits for the boss's decision (section 8.4).

### 6.3 The ohpcd platform

One of the categories in the artifact manifest is `image`, described as "HUE image" (ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`). The version entries of an artifact carry a `hue_meta` field (ohpcd-artifacts `internal/readers/portal.go:147-148`; ohpcd-platform `server/internal/routes/resources/runtimes.go:405-407`). When the engine of PolarisTerm pulls an image from the general artifact repository it reads the shell and the environment variables from these two fields (polaristerm `src/main/hue.ts:382-445`). Apart from this, the keyword search found no place where the platform calls HUE or HUE calls the platform.

### 6.4 Matters that need the cooperation of other product lines

These matters are passed on by the chief coordinator; this product line does not leave comments under the tasks of other product lines.

| No. | Other party | What they need to do | Why | Basis |
|---|---|---|---|---|
| P-1 | PolarisTerm | Check which build of this repository the SHA-256 values of the two outputs recorded in `deps/hue.json` correspond to, and tell this product line | The outputs depend on the DevEco Studio used to compile, and there is no release record to compare against today | polaristerm `deps/hue.json:14-15`, `:23-24`; ohpcd-hue `docs/build.zh-CN.md:114` |
| P-2 | PolarisTerm | Change the documentation's "instructions supported by the build" to match the code: the code also handles `SHELL` and records `USER` | The documentation lists 8 instructions; the code does not handle exactly those 8 | polaristerm `docs/known-limitations.zh-CN.md:55`; `docs/architecture.zh-CN.md:118`; `src/main/hue.ts:1212-1216` |
| P-3 | PolarisTerm | Agree with this product line on where images are stored, and write it into the documentation on both sides | The image specification and what PolarisTerm writes disagree, and it is unresolved | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`; polaristerm `src/main/index.ts:1577`; ohpcd-architecture `08-详细架构图集.md:119` |
| P-4 | PolarisTerm | Confirm whether the one-off job (`hueRun`) is still a product feature: if so, provide an entry point in the user interface; if not, state that the interface is for internal use only | The interface exists in the main process and the preload script, and no caller was found in the user-interface code | polaristerm `src/main/hue.ts:1556`; `src/preload/index.ts:142-143` |
| P-5 | PolarisTerm | After the boss decides on `libhueshim.so`, change the record of what is taken and the build script to match | The application package carries the file today, and it is not used when jobs run | polaristerm `deps/hue.json:18-23`; `src/main/hue.ts:750-761` |
| P-6 | PolarisTerm | When the engine logic moves into this repository (if that is decided), change to taking the engine from this repository through the new interface, and update its architecture document | The engine logic is in its main process today | ohpcd-architecture `06-决定记录.md:55`; polaristerm `docs/architecture.zh-CN.md:114-120` |
| R-1 | ohpcd-runner | After the boss decides whether "the Runner's jobs run in a HUE environment", say whether there are jobs that must run inside a container image | The two have no contact today, and whether HUE is needed depends on the jobs | Section 6.2 |
| R-2 | ohpcd-runner | If HUE is to be used: start jobs with the command line and environment variables of `hue-init`, and confirm that the outer program being traced is a binary signed with the user certificate | A code comment in PolarisTerm records this as a precondition for running through `hue-init` | ohpcd-hue `runtime/hue_init.c:13-19`; polaristerm `src/main/hue.ts:721-723` |
| A-1 | ohpcd-artifacts, ohpcd-platform | Together with this product line and PolarisTerm, write down the manifest format of artifacts of category `image`: which fields `hue_meta` has and whether they are mandatory | Today the fields of `hue_meta` appear only in the code of PolarisTerm; the format description of the artifact manifest says only "image = HUE image" | ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`; polaristerm `src/main/hue.ts:390`, `:432-441` |
| A-2 | ohpcd-artifacts | State whether a version entry of an `image` artifact must carry `sha256` | PolarisTerm compares only when the entry carries a digest | polaristerm `src/main/hue.ts:421-427` |

## 7. Suggested roadmap

In order. A step that "waits for the boss's decision" also names the corresponding item in section 8.

| Order | What to do | Requirements | Waits for the boss's decision first? |
|---|---|---|---|
| 1 | Correct the places where the image specification disagrees with the code, or mark them as planned; wait for the architect's review conclusions first | REQ-07, REQ-19, REQ-24 | No |
| 2 | State the supported range and the boundaries in the README; add this document to the README's table of documents; add the entry for 0.1.0 to the change log | REQ-04, REQ-13, REQ-24 | No |
| 3 | Build automated tests for the path translation rules and the rewriting of system calls, and run them on a computer that has DevEco Studio | REQ-02, REQ-03, REQ-21 | No (which computer runs them is at the end of this section) |
| 4 | Align with PolarisTerm: the storage location of images, the instructions supported by the build, and keeping or dropping the one-off job (P-2 to P-4 in section 6.4) | REQ-06, REQ-07, REQ-16 | No; passed on by the chief coordinator |
| 5 | Write down a versioning convention for the interface of `hue-init`: which changes must be told to the host application in advance | REQ-16 | No |
| 6 | Settle the layering plan for the engine logic, then move it into this repository | REQ-25 | Yes: section 8.1 |
| 7 | Following the decision on `libhueshim.so`, change the build script, the documentation and the record of what is taken | REQ-17 | Yes: section 8.2 |
| 8 | Set up an official release channel, or state explicitly that the outputs keep being taken from the local build directory | REQ-14, REQ-15 | Yes: section 8.3 |
| 9 | If the Runner is to use HUE: define the interface and the acceptance together with the Runner product line | R-1, R-2 in section 6.4 | Yes: section 8.4 |

Building the application package and checking on a real device can today only be done on a computer that has Windows and the signing material, and which computer that is has not been decided (ohpcd-architecture `06-决定记录.md:327`). Step 3 is affected by this if its tests are to cover a real device.

## 8. Matters that need the boss's decision

### 8.1 Whether and when the engine logic moves from PolarisTerm into this repository, and in what form

- **Background.** It was confirmed on 2026-12-20 that ohpcd-hue moves in two steps: this time only the runtime (two C source files) and the image specification were moved; the engine logic enters as the second step after layering, at a time to be arranged (ohpcd-architecture `06-决定记录.md:55`). The engine logic is in `src/main/hue.ts` in the main process of PolarisTerm, 1,578 lines (ohpcd-architecture `07-模块分解.md:378`). The boss's instruction of 12-29 says this repository is "in binary form" and "its make-up is rather like that of runner".
- **Options.**
  1. Do not move it. This repository holds only the runtime; the engine logic stays in PolarisTerm.
  2. Move it and make it a stand-alone engine program: distributed with the application package and used by PolarisTerm through a command line or an inter-process interface.
  3. Move it and make it a code library (a module or package) that PolarisTerm references, without separate distribution.
- **Recommendation.** Move it as already confirmed. For the form, have the architect propose a layering plan first; judged by the boss's instruction and by "other applications may use it too", option 2 fits better, but it costs the most and needs a layering plan and an effort estimate first.
- **Impact of leaving it undecided.** The engine code stays in the application repository: the documentation and tests of this repository cannot cover the engine; applications other than PolarisTerm cannot use the engine; and the decision in section 8.4 has no premise either.

### 8.2 Whether `libhueshim.so` keeps being distributed with the application package, or stops being distributed

- **Background.** This repository builds the output (ohpcd-hue `scripts/build.sh:271`), and PolarisTerm puts it into two places of the application package (polaristerm `deps/hue.json:18-23`). The documentation of PolarisTerm states that `LD_PRELOAD` has no effect on this platform's C library, that jobs run only through `hue-init`, and that `libhueshim.so` takes no part (polaristerm `docs/known-limitations.zh-CN.md:54`); when running jobs the code removes `LD_PRELOAD` and the environment variables the shim uses (polaristerm `src/main/hue.ts:750-761`). But the engine still keeps the branch that sets `LD_PRELOAD`; only trace mode removes it, and without `hue-init` these variables stay in the environment (polaristerm `src/main/hue.ts:678-702`, `:756-761`).
- **Options.**
  1. Stop distributing it: PolarisTerm no longer puts it into the application package; this repository keeps the source, and whether to delete it is reviewed separately.
  2. Keep distributing it with the application package, and state in the documentation that it takes no part in running jobs today.
  3. Keep distributing it and bring it back into use in some scenarios.
- **Recommendation.** Option 1. It takes no part in running jobs, so distributing it only adds to the size of the application package and to the checking work; whether to keep the source is left to the architect's review of the image specification.
- **Impact of leaving it undecided.** Every release builds, checks and packages a file that is not used; the README of this repository calls it part of the runtime while the documentation of PolarisTerm says it takes no part, and the two keep disagreeing.

### 8.3 Whether to set up an official release channel

- **Background.** On 2026-12-20 it was confirmed that the two repositories refer to the outputs by "version + SHA-256", and that before the first Release they are taken from the build results in the sibling directory on the local machine (ohpcd-architecture `06-决定记录.md:55`). `deps/hue.json` of PolarisTerm records no download address, so the outputs can only be taken from the directory named by an environment variable, the local build directory next to the repository, or the cache directory (polaristerm `deps/hue.json:5`; `docs/build.zh-CN.md:92-95`). Pushing, tagging and creating a Release all wait for the user's consent (ohpcd-architecture `06-决定记录.md:55`). On 2026-12-29 the two repositories were pushed to GitHub for the first time; no tag was created and no Release was made (ohpcd-architecture `06-决定记录.md:327`).
- **Options.**
  1. Keep the status quo: keep taking the outputs from the sibling directory on the local machine.
  2. Create a Release in this repository, provide a download address, and record that address in `deps/hue.json` of PolarisTerm.
  3. Put the runtime into the company's artifact repository as an artifact, through the same kind of channel as HUE images.
- **Recommendation.** Keep option 1 for now, and change to option 2 once it is settled which computer builds the application package and checks on the real device. The reason is that the SHA-256 of the outputs depends on the DevEco Studio used to compile (ohpcd-hue `docs/build.zh-CN.md:114`) and that signing depends on the signing tool; only when the place of building is settled are the released outputs stable.
- **Impact of leaving it undecided.** A computer that has neither the local build directory nor the cache of `ohpcd-hue` cannot build PolarisTerm; the SHA-256 recorded in `deps/hue.json` corresponds to no release.

### 8.4 Whether applications other than PolarisTerm (including the Runner) run jobs in a HUE environment

- **Background.** hue does not occur in the source code of the Runner (section 6.2). HUE is not a security boundary (section 5); a code comment in PolarisTerm records that running through `hue-init` requires the outer program being traced to be a binary signed with the user certificate (polaristerm `src/main/hue.ts:721-723`). Whether the Runner has jobs that must use the tools of a container image has not been verified.
- **Options.**
  1. Do not use it. HUE serves only PolarisTerm, and the Runner keeps its current practice.
  2. Use it only on HarmonyOS, and only for jobs that need the tools of a container image.
  3. Run all of the Runner's jobs in a HUE environment.
- **Recommendation.** Option 1. When a kind of job that really needs the tools of a container image appears, evaluate option 2.
- **Impact of leaving it undecided.** The impact is small: the two have no contact today, and the interface can keep evolving only as PolarisTerm needs; if HUE is to be used later, the interface convention and the acceptance can be added then.

## 9. What has not been verified

- This round only read code and documents; nothing was built or run on a device.
- Whether the SHA-256 values recorded in `deps/hue.json` of PolarisTerm correspond to a build of the current source of this repository has not been verified.
- Whether `libhueshim.so` takes effect on this platform when loaded in the `LD_PRELOAD` way rests on documentation and code comments; it was not measured.
- Section 1 of the image specification says its platform constraints are "all confirmed by measurement"; this document cites those constraints and did not verify them again.
- The actual behaviour on a device of the inconsistencies listed in section 3.3 has not been verified.
- For callers of the one-off job (`hueRun`), only the tracked files of the PolarisTerm repository were searched; untracked files were not searched and the application was not run.
- Whether the general artifact repository currently has entries for HUE images, and what those entries contain, has not been verified: it was not accessed in this round; only the part of the code that reads these fields was read.
- How the Runner executes jobs on HarmonyOS rests on the diagram drafts of the architecture repository; the Runner's code was not read to verify it.
- Of the records about HUE in the architecture repository, only the lines that mention HUE in files 06, 07, 08 and others were checked; the files were not read in full.
- Whether the English and Chinese versions correspond paragraph by paragraph was checked by hand, not with a tool.
