# HUE product description and requirements

[English](requirements.md) | [简体中文](requirements.zh-CN.md)

<!--
Versions checked (2026-12-29): ohpcd-hue 8ee8462; polaristerm ca96fc1; the records of the company's overall architecture
repository of 2026-12-29; ohpcd-platform 7ebbf84c; ohpcd-artifacts 8fda841. A "Basis" is written as
"repository path:line", where the line numbers are those of that version at the time of checking. A basis that comes from
the company's overall architecture repository is written only as "the decision records of the company's overall architecture
repository" or a phrase of that kind, without its repository name, file names and line numbers.
Addition of 2026-12-29: this repository has moved the reading of the configuration, `translate_path` and
`reverse_translate` from `runtime/hue_init.c` to `runtime/hue_path.c`; the bases that concern these functions point at
`runtime/hue_path.c`, and the line numbers of ohpcd-hue have been checked again against 8ee8462.
Addition of 2026-12-29: the current state of continuous integration and of the helper program for the tests on a real
device is updated against 3bc8be7, and the line numbers of `.github/workflows/ci.yml` are those of that commit. Compared
with 8ee8462, 3bc8be7 does not change the files under `runtime/`, `scripts/build.sh` or `scripts/test_host.sh`, so the
line numbers that refer to them are unchanged. 3bc8be7 adds content to `CONTRIBUTING.zh-CN.md`; the line numbers that
refer to it have been checked again against 3bc8be7.
Addition of 2026-12-30: after fix 3.15 of the fix plan (PB-24) was implemented (d5b05ed), when the value of one of the four
path variables does not fit while the configuration is read, `hue-init` does not start the traced program; it prints one line
on standard error and exits with 1 (section 3.1, A-04 and A-05). In `runtime/hue_path.c` every function after `load_config`
has moved down by 22 lines; the line numbers that refer to it have been checked again against d5b05ed. In `runtime/hue_init.c`
only line 268 changed and the number of lines is the same, so the line numbers that refer to it are unchanged. The Unreleased
section of `CHANGELOG.md` has one line more (PB-24); the line numbers that refer to it have been checked again against d5b05ed.
The numbers of test cases and inputs of the host-side unit tests are updated against d5b05ed. Compared
with 3bc8be7, `scripts/test_host.sh` and `.github/workflows/ci.yml` are unchanged, so the line numbers that refer to them are
unchanged. Addition of 2026-12-30: section 8.4 is rewritten following the boss's instruction of 00:51 (the question, the
options and the recommendation have all changed), and section 8.7 records the decision that has been answered. The current
state of the Runner cited in section 8.4 comes from the CI gap list (task OPE-916); that document has not been merged into
main yet, so this document refers to it in words only and adds no link to it. The basis of section 8.7 is the gist relayed
by the chief coordinator; the original text of the boss's answer has not been checked.
Addition of 2026-12-30: the CI gap list (task OPE-916) and the CI flow document (task OPE-915) have been merged into main (bbd1551),
and links to them have been added where this document mentions them. Section 8 gains sections 8.14 to 8.18 (matters that the two
documents raise for the boss or the chief architect to decide), sections 8.1 and 8.4 each gain a supplement, section 6.4 gains
R-3 and R-4, and section 7 gains steps 10 to 13; this content is quoted from the two documents and was not checked again here.
This file only describes; it changes no program. Nothing was built with the build
script or run on a device.
-->

This document says what HUE is, who uses it, what it can do today, what still has to be done, and which matters wait for the boss (the owner of the ohpcd project group). It states only facts that were checked, each with its basis; what was not verified is listed in section 9.

## 1. Positioning

HUE (Harmony Usermode Engine) is a user-space container engine: it runs the software of an OCI image on a HarmonyOS PC without mount points, an overlay file system or a chroot. An unprivileged process traces the software and rewrites the paths it uses, so that they fall inside the image directory or the private directory of a job (ohpcd-hue `README.zh-CN.md:5`).

This repository, ohpcd-hue, currently holds the runtime of HUE: the path-translation tracer `hue-init`, the shim `libhueshim.so`, the build and pre-commit scan scripts, and three documents (how it works, the image specification, build) (ohpcd-hue `README.zh-CN.md:9-12`, `:32-45`). The engine logic — importing images, building images, running jobs and opening a terminal in an environment — is not in this repository; it is in `src/main/hue.ts` in the main process of PolarisTerm (the records of the company's overall architecture repository).

The direct consumer of the runtime is PolarisTerm (ohpcd-hue `README.zh-CN.md:28`). The end users are developers who use PolarisTerm on a HarmonyOS PC and need to run or build software in a container environment (polaristerm `README.zh-CN.md:18`). Which of the Runner's jobs run in a HUE environment, and where to start, have not been decided (section 2.3).

The boss's instruction of 2026-12-29 21:49 (quoted verbatim; the directory path at the start of the original is not written into documents under the repository's rules, and is replaced with "the ohpcd-hue repository", see ohpcd-hue `CONTRIBUTING.zh-CN.md:64`; the original is in Chinese): 「ohpcd-hue 仓库是一个我们定义的 HUE 用户态“容器”引擎，他的构成比较像 runner，是二进制形式，需要你按照 runner 的团队模式建立一个团队，整体归属于 ohpcd 大项目群」. In English: the ohpcd-hue repository is a HUE user-space "container" engine of our own definition; its make-up is rather like that of runner, in binary form; a team is to be set up following the runner team model, and the whole belongs to the ohpcd project group. On this basis this product line was established, with the roles of product manager, architect, developer, tester, and build and release.

## 2. Users and use cases

### 2.1 Users

| User | What they do with HUE | Basis |
|---|---|---|
| End user (developer) | Runs jobs, builds images, opens a terminal, and imports and exports images in the HUE environment of PolarisTerm | polaristerm `README.zh-CN.md:18`; `src/renderer/src/HuePanel.tsx:298-315` |
| Host application PolarisTerm | Takes `hue-init` and `libhueshim.so`, and starts `hue-init` child processes to run jobs, terminals and the `RUN` step of builds | polaristerm `deps/hue.json:3-26`; `src/main/hue.ts:751-787`, `:835-907`, `:1186` |
| Image author | Makes images that can be used in HUE: executables must be signed and the image carries its own tools | ohpcd-hue `docs/image-spec.zh-CN.md:9-10`; polaristerm `docs/known-limitations.zh-CN.md:56` |
| Contributors and maintainers of this repository | Build, check, sign, run the pre-commit scan, write documents in Chinese and English | ohpcd-hue `CONTRIBUTING.zh-CN.md:14-31`, `:46-64` |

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

### 2.3 Which of the Runner's jobs run in a HUE environment (to be decided)

The boss's instruction of 2026-12-30 00:51 settles the direction: HUE provides a reproducible basic, general environment, and the Runner executes in it. Which of the Runner's jobs run in a HUE environment, and where to start, have not been decided (section 8.4). The current state that bears on it:

- hue does not appear in the source code of ohpcd-runner (section 6.2); there is no call between the Runner and HUE today, `hue-init` cannot run inside the Runner's job steps, and the Runner cannot reach the engine logic of HUE (section 8.4).
- HUE is not a security boundary (section 5) and cannot replace the isolation the Runner has today.
- Running through `hue-init` has preconditions: the system call numbers cover only one processor architecture (ohpcd-hue `runtime/hue_init.c:79-93`); a code comment in PolarisTerm records that the outer program being traced must be a binary signed with the user certificate (polaristerm `src/main/hue.ts:721-723`).
- Whether the Runner has jobs that must use the tools of a container image has not been verified.

Applications other than PolarisTerm and the Runner have no known users today, so "whether they use HUE" is no longer a question of its own; it is raised as a separate matter when the need arises.

This is listed in section 8.4: the question has been sent (by the chief coordinator, 2026-12-30, question 359), and the answer has not been relayed yet.

## 3. Current capabilities

The "repository" named with each basis is where the evidence is: ohpcd-hue is this repository and polaristerm is the repository of PolarisTerm. A basis that comes from the company's overall architecture repository is written only as "the decision records of the company's overall architecture repository" or a phrase of that kind, without its file names and line numbers.

### 3.1 What this repository has

<!-- Basis: runtime/hue_init.c, runtime/hue_path.c, runtime/hue_shim.c, scripts/build.sh, scripts/scan_before_commit.py, .github/workflows/ci.yml. -->

| No. | Capability | Basis |
|---|---|---|
| A-01 | `hue-init`: starts a program as `hue-init <command> [args...]` and traces it and its child processes with ptrace | ohpcd-hue `runtime/hue_init.c:3-13`, `:263-297` |
| A-02 | 11 path translation rules; only absolute paths are translated | ohpcd-hue `runtime/hue_path.c:120-215`; `docs/how-it-works.zh-CN.md:82-94` |
| A-03 | Handles 11 system calls that take a path argument (for `symlinkat` no argument is rewritten); translates the path back when `getcwd` returns | ohpcd-hue `runtime/hue_init.c:234-261`, `:214-231`; `docs/how-it-works.zh-CN.md:45-60` |
| A-04 | 5 environment variables: `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP`, `HUE_HOME_REAL`, `HUE_TRACE_DEBUG`. When the value of one of the first four, together with its terminating null, does not fit in `PATH_MAX` (4096) bytes, it is not read in: for each variable whose value does not fit, `hue-init` prints one line on standard error, `[hue] <variable name> is too long, not started`, exits with 1 and does not start the traced program. The limits are 4084 bytes for `HUE_JOB_HOME` (`/.hue-upper` is appended to it) and 4095 bytes for the other three | ohpcd-hue `runtime/hue_path.c:25-61`; `runtime/hue_init.c:268`; `docs/how-it-works.zh-CN.md:110-116` |
| A-05 | Exit codes: that of the traced program; 128 plus the signal number when it is killed by a signal; 126 when tracing cannot start; 127 when the command cannot be run; 1 when a configuration value does not fit — the traced program has not been started then, and one line on standard error names the variable (A-04). When the traced program itself exits with 1, the exit code is also 1; the difference is whether that line is on standard error | ohpcd-hue `runtime/hue_init.c:268`, `:273-282`, `:307-316`; `runtime/hue_path.c:25-61` |
| A-06 | Debug log switch `HUE_TRACE_DEBUG`: off when it is not set, empty or `0`; any other value turns it on, and every rewrite is then printed to standard error | ohpcd-hue `runtime/hue_path.c:57-59`; `runtime/hue_init.c:159` |
| A-07 | `libhueshim.so`: interposes 26 libc functions in the `LD_PRELOAD` way, with path mapping, a deny list and an overlay | ohpcd-hue `runtime/hue_shim.c:74-148`, `:181-421`; `scripts/build.sh:110-111` |
| A-08 | Build, check and sign script: cross-compiles the two outputs, checks their architecture, type, needed libraries and exported symbols; `--sign` signs `hue-init` and reads the signature back | ohpcd-hue `scripts/build.sh:54-62`, `:125-188`, `:204-258` |
| A-09 | Every build writes `dist/SHA256SUMS` | ohpcd-hue `scripts/build.sh:288-295` |
| A-10 | Pre-commit scan: looks for credentials, internal addresses, personal paths and file names that should not be committed; it has its own tests | ohpcd-hue `scripts/scan_before_commit.py:2-14`; `scripts/scan_before_commit_test.py:1-5` |
| A-11 | Continuous integration: checks the syntax, the usage output and the exit codes of the build script; scans all tracked files and runs the tests of the scanner itself; runs the host-side unit tests and the syntax check of `runtime/hue_init.c` (`scripts/test_host.sh`); checks the syntax of the shim (warnings are only reported); checks that the Chinese and English documents come in pairs. It does not compile | ohpcd-hue `.github/workflows/ci.yml:20-32` |
| A-12 | Documents: README, how it works, image specification and build, each in Chinese and English | ohpcd-hue `README.zh-CN.md:32-36` |
| A-13 | Version file, currently 0.1.0. The build script now compiles the version into `hue-init`, and `hue-init --version` prints it (task OPE-944) | ohpcd-hue `VERSION:1` |
| A-14 | Contribution rules: commits carry a Developer Certificate of Origin; documents under `docs/` come in Chinese and English; documents contain no personal paths or internal addresses | ohpcd-hue `CONTRIBUTING.zh-CN.md:61-64`, `:73-81` |

### 3.2 What is in PolarisTerm (the engine logic)

<!-- Basis: polaristerm src/main/hue.ts, src/main/index.ts, src/renderer/src/HuePanel.tsx, deps/hue.json, tools/stage-hue.ps1. -->

| No. | Capability | Basis |
|---|---|---|
| B-01 | Engine module `src/main/hue.ts` (1,578 lines): manages image import, image build and job execution | polaristerm `src/main/hue.ts:1-12`; the records of the company's overall architecture repository |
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

<!-- Basis: docs/image-spec.zh-CN.md compared with runtime/hue_init.c, runtime/hue_path.c, runtime/hue_shim.c and polaristerm src/main/hue.ts. -->

| No. | What the document says | What is actually the case | Basis |
|---|---|---|---|
| C-01 | There is a `hue verify` command for checking an image | This repository has no such command; neither does the engine in PolarisTerm | ohpcd-hue `docs/image-spec.zh-CN.md:51`, `:149`; the repository's file list; polaristerm `src/main/hue.ts:1498-1574` (no check among the interfaces) |
| C-02 | There is `hue run <image> <command>` | This repository has no such command; in PolarisTerm it appears only in the text of one progress message | ohpcd-hue `docs/image-spec.zh-CN.md:130`; polaristerm `src/main/hue.ts:1391` |
| C-03 | Images can be built "from a Huefile (declarative)" | Not in this repository; PolarisTerm only has a parsing function of that name, and the build input is the text typed into the panel | ohpcd-hue `docs/image-spec.zh-CN.md:122`; polaristerm `src/main/hue.ts:1096`; `src/renderer/src/HuePanel.tsx:168-169` |
| C-04 | Choose "build image" in the "HUE panel"; one source is "collect from the device" | The panel is in PolarisTerm, not in this repository; the panel's build passes no context directory, and there is no "collect from the device" | ohpcd-hue `docs/image-spec.zh-CN.md:118-121`; polaristerm `src/renderer/src/HuePanel.tsx:169` |
| C-05 | After a build the "image is registered in the HUE repository", and images can be fetched again from the repository | There is no such repository; images are only recorded in the local `meta/images.json` | ohpcd-hue `docs/image-spec.zh-CN.md:129`, `:150`; polaristerm `src/main/hue.ts:56`, `:102-104` |
| C-06 | Image metadata is `meta/manifest.json`, containing the tag, creation time, tool list and signature digest | PolarisTerm records `meta/images.json`; its fields have no tool list and no signature digest | ohpcd-hue `docs/image-spec.zh-CN.md:50`; polaristerm `src/main/hue.ts:31-42`, `:56` |
| C-07 | Images are stored in `/data/storage/el2/base/files/hue/roots/<id>/` on the device and in `.hue/<tag>/` in the user's home directory | The code of PolarisTerm keeps images under `hue/` in the application data directory, and the private directory of an interactive environment is `shells/<tag>` inside it; the two disagree, and it is unresolved | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`; polaristerm `src/main/index.ts:1577`; `src/main/hue.ts:524`, `:842`; the records of the company's overall architecture repository |
| C-08 | The path translation table says "the rest: pass through, original path" | The code translates every other path outside the system directory whitelist into the image root | ohpcd-hue `docs/image-spec.zh-CN.md:93`; `runtime/hue_path.c:190-210` |
| C-09 | The application data directory is "blocked" and access returns `EACCES`; "application sandbox: blocked (not accessible)" | `hue-init` has no blocking logic; a deny list exists only in the shim | ohpcd-hue `docs/image-spec.zh-CN.md:92`, `:141`; `runtime/hue_shim.c:43-47`, `:77`; `runtime/hue_init.c` and `runtime/hue_path.c` (no deny list in either file) |
| C-10 | Overlay: read, copy-on-write, whiteout, merged directory listing | `hue-init` only does "use the upper layer if it has the path, otherwise the image if it has it, otherwise write to the upper layer"; copy-on-write, whiteout and merged listing exist only in the shim | ohpcd-hue `docs/image-spec.zh-CN.md:95-103`; `runtime/hue_path.c:132-149`; `runtime/hue_shim.c:85-148`, `:335-400` |
| C-11 | Tamper protection: write permission removed after deployment; `~/.hue` is a read-only area that the runtime refuses to write to; sha256 is checked when an image is activated | None of these are in the code of this repository; `hue-init` only maps the path of `~/.hue` | ohpcd-hue `docs/image-spec.zh-CN.md:143-150`; `runtime/hue_path.c:150-153` |
| C-12 | Basic tools are "copies of the device's system binaries", then signed | A code comment in PolarisTerm records the opposite measurement: copies of system binaries cannot be executed | ohpcd-hue `docs/image-spec.zh-CN.md:68`; polaristerm `src/main/hue.ts:1343-1345`, `:1265-1267` |
| C-13 | Change log | Only the template and an Unreleased section (recording the split, the changes of batch 1 and PB-24); there is no entry for 0.1.0 | ohpcd-hue `CHANGELOG.md:1-51` |
| C-14 | Tests of the runtime | The path translation part has unit tests: `tests/test_hue_path.c` is compiled and run with gcc by `scripts/test_host.sh`; at d5b05ed it has 61 test cases with 192 inputs and covers the reading of the configuration (including the return value and the line written to standard error when a value does not fit) and the path translation (including the reverse translation used by `getcwd`), but not the tracing part. At 3bc8be7 continuous integration runs these tests as well; their result on the hosted runner has not been seen yet | ohpcd-hue `tests/test_hue_path.c`; `scripts/test_host.sh:64-78`; `.github/workflows/ci.yml:28` |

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
| REQ-21 | Tests of the runtime | Must | Partly |
| REQ-22 | Checking the build outputs | Should | Present (this repository) |
| REQ-23 | Logging and troubleshooting | Should | Partly |
| REQ-24 | Statement of boundaries | Must | Partly |
| REQ-25 | Layering and moving of the engine logic | Should | Missing |

### 4.1 Running jobs and path translation

**REQ-01 Running a job**　Priority: Must　Status: Present (this repository)

- Description: start a program as `hue-init <command> [args...]`, trace it and its child processes with ptrace, and rewrite path arguments when a system call is entered.
- Acceptance criteria: with no command it prints the usage and exits with 1; the exit code is that of the traced program; when the program is killed by a signal it is 128 plus the signal number; child processes created with `fork` or `clone` are traced as well.
- Basis: ohpcd-hue `runtime/hue_init.c:263-297`, `:300-366`; `docs/how-it-works.zh-CN.md:22-39`.

**REQ-02 Path translation rules**　Priority: Must　Status: Partly

- Description: translate absolute paths into the image directory or the job's private directory by the 11 rules in section 2.4 of the how-it-works document; relative paths are not rewritten.
- Acceptance criteria: every rule has at least one automated test case; the rule table in the how-it-works document corresponds to the code rule by rule; the rule table in section 4 of the image specification agrees with the code.
- Basis: ohpcd-hue `runtime/hue_path.c:120-215`; `docs/how-it-works.zh-CN.md:82-94`; `docs/image-spec.zh-CN.md:82-93` (disagrees with the code, see C-08 and C-09).

**REQ-03 Coverage of system calls**　Priority: Should　Status: Partly

- Description: state which system calls take a path argument (11 are listed today; for `symlinkat` no argument is actually rewritten) and that only `getcwd` is handled on return; explain the effect for the arguments that are not rewritten (the new path of `renameat`, the link path of `symlinkat`, `linkat`, `truncate`).
- Acceptance criteria: the table in the document matches the branches in the code; every listed system call has an automated test case; the known cases that are not rewritten are written into the known limitations.
- Basis: ohpcd-hue `runtime/hue_init.c:234-261`; `docs/how-it-works.zh-CN.md:43-60`.

**REQ-04 Supported platforms**　Priority: Should　Status: Partly

- Description: state the processor architecture the runtime supports (AArch64), the target system (HarmonyOS, musl) and the build environment; fail clearly on unsupported platforms.
- Acceptance criteria: the README states the supported range; "the system call numbers cover only one architecture" is stated in the documentation.
- Basis: ohpcd-hue `runtime/hue_init.c:79-93`; `docs/build.zh-CN.md:26-29`; `README.zh-CN.md:5`.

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
- Basis: ohpcd-hue `docs/image-spec.zh-CN.md:47-62`; polaristerm `src/main/index.ts:1577`; `src/main/hue.ts:31-42`; the records of the company's overall architecture repository.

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
- Basis: ohpcd-hue `scripts/build.sh:204-258`; `docs/build.zh-CN.md:54-98`.

**REQ-11 Signing the executables inside an image**　Priority: Must　Status: Partly

- Description: every executable in an image is signed with the user certificate, and the image carries the tools it needs (a platform constraint).
- Acceptance criteria: the image specification states how to check a signature; the process of making an image has a step that checks signatures and leaves a record.
- Basis: ohpcd-hue `docs/image-spec.zh-CN.md:9-10`, `:105-113`; polaristerm `docs/known-limitations.zh-CN.md:56`.

**REQ-12 Protection of signing material and passphrases**　Priority: Must　Status: Present (this repository)

- Acceptance criteria: certificates and passphrases are read only from environment variables; there is no signing material in the repository; the pre-commit scan stops an accidental commit.
- Basis: ohpcd-hue `scripts/build.sh:22-27`, `:239-251`; `.gitignore:8-17`; `scripts/scan_before_commit.py:16-21`.

### 4.4 Version and distribution

**REQ-13 Version number and change log**　Priority: Must　Status: Partly

- Description: every release updates `VERSION` and `CHANGELOG.md`.
- Acceptance criteria: `CHANGELOG.md` has an entry for 0.1.0; every later release has an entry.
- Basis: ohpcd-hue `VERSION:1`; `CHANGELOG.md:1-51`.

**REQ-14 Distribution**　Priority: Must　Status: Partly (waits for the boss's decision, see section 8.3)

- Description: the host application takes `hue-init` and `libhueshim.so` by "version + SHA-256"; whether to provide an official download address or Release needs a conclusion.
- Acceptance criteria: the version and SHA-256 recorded in `deps/hue.json` of PolarisTerm correspond to one release of this repository; the outputs can be obtained as documented on a computer that has no local build directory (if an official address is decided).
- Basis: polaristerm `deps/hue.json:3-6`; `tools/stage-hue.ps1:1-17`; `docs/build.zh-CN.md:88-95`; ohpcd-hue `docs/build.zh-CN.md:112-113`.

**REQ-15 Reproducible build and list of outputs**　Priority: Should　Status: Partly

- Description: every build writes `SHA256SUMS`; rebuilding from the same source with the same DevEco Studio gives the same SHA-256.
- Acceptance criteria: two consecutive builds produce the same `SHA256SUMS`; the release record states the DevEco Studio version used.
- Basis: ohpcd-hue `scripts/build.sh:288-295`; `docs/build.zh-CN.md:114` (the SHA-256 depends on the DevEco Studio used to compile).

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

**REQ-19 Documents agree with the code**　Priority: Must　Status: Missing (which side is authoritative waits for the boss's decision, see section 8.6)

- Description: documents state only what the code actually does; what the specification describes but is not implemented is corrected or marked as planned.
- Acceptance criteria: every item in section 3.3 has an outcome (corrected, marked as planned, or removed); the architect's review conclusions on the image specification are carried out.
- Basis: ohpcd-hue `CONTRIBUTING.zh-CN.md:63`; section 3.3 of this document.

**REQ-20 Documents in Chinese and English**　Priority: Must　Status: Present (this repository)

- Acceptance criteria: every document under `docs/` exists in Chinese and in English with the same sections and order; when one is changed, the other is changed in the same pull request.
- Basis: ohpcd-hue `CONTRIBUTING.zh-CN.md:61`.

**REQ-21 Tests of the runtime**　Priority: Must　Status: Partly

- Description: the reading of the configuration (including the cases where a value does not fit, in which `load_config` returns a non-zero value and prints one line, E-28 to E-30), the path translation rules and the reverse translation used by `getcwd` have unit tests (`tests/test_hue_path.c`, compiled and run with gcc by `scripts/test_host.sh`; no DevEco Studio is needed; at d5b05ed it has 61 test cases with 192 inputs). The tracing part (the rewriting when a system call is entered, writing back when `getcwd` returns, exit codes, signals, child processes) has no automated tests yet; they have to be compiled on a computer that has DevEco Studio and run on a device.
- Acceptance criteria: every translation rule has a test case (done); the tests can be run with one command (met for the path translation part: `scripts/test_host.sh`); the tracing part has automated test cases on a device; continuous integration runs the host-side tests (added to the continuous integration configuration; their result on the hosted runner has not been seen yet); the test results are written into the pull request.
- Basis: ohpcd-hue `tests/test_hue_path.c`; `scripts/test_host.sh:64-78`; `.github/workflows/ci.yml:28` (continuous integration runs the host-side tests and does not compile).

**REQ-22 Checking the build outputs**　Priority: Should　Status: Present (this repository)

- Acceptance criteria: all five items — architecture, type, needed shared libraries, exported symbols and symbol table — are checked; when one fails nothing is written into `dist/`.
- Basis: ohpcd-hue `scripts/build.sh:125-188`, `:277`.

**REQ-23 Logging and troubleshooting**　Priority: Should　Status: Partly

- Description: the debug log of `hue-init` has a switch; when the translated path does not fit, or when the path is so long that no terminating null is found within `PATH_MAX`, the path is not rewritten and one line is printed on standard error (not controlled by the switch); when a configuration value does not fit, the traced program is not started and one line naming the variable is printed on standard error (A-04, A-05); the host application can match a job with its log; common problems have troubleshooting notes.
- Acceptance criteria: with the switch on, every path rewrite can be seen; a job's output and exit code can be looked up in the host application; the troubleshooting document covers problems such as "a file of the image cannot be seen" and "the terminal fails to start".
- Basis: ohpcd-hue `runtime/hue_path.c:57-59`, `:69-75`; `runtime/hue_init.c:145-149`, `:159`; polaristerm `src/main/hue.ts:766-768`, `:797-810`, `:1559`; `docs/troubleshooting.zh-CN.md:43`, `:72-77`.

**REQ-24 Statement of boundaries**　Priority: Must　Status: Partly (whether HUE is to be a security boundary waits for the boss's decision, see section 8.5)

- Description: the documentation states what HUE does not promise (section 5); the README of this repository must say so too.
- Acceptance criteria: the README has a section stating that HUE is not a security boundary; the image specification no longer contains "blocked" or "read-only" claims that are not implemented.
- Basis: polaristerm `docs/security.zh-CN.md:108`; `src/main/hue.ts:891-893`; ohpcd-hue `docs/image-spec.zh-CN.md:141`, `:148`.

### 4.7 Engine logic

**REQ-25 Layering and moving of the engine logic**　Priority: Should　Status: Missing (when and in what form wait for the boss's decision, see section 8.1)

- Description: the engine logic — importing, building, running jobs and terminals — is now in the main process of PolarisTerm; under the plan already confirmed it enters this repository as the second step, after layering.
- Acceptance criteria: after the move this repository has a module description and tests for the engine part; PolarisTerm uses the engine through a defined interface; the documentation on both sides is updated together.
- Basis: the decision records and the module break-down records of the company's overall architecture repository; polaristerm `src/main/hue.ts:1-12`.

## 5. Non-goals and boundaries

Going by the existing documentation and code, HUE does not promise the following today.

- **It is not a security boundary.** A HUE environment runs with the application's own permissions and uses no mount points, overlay file system or chroot; a program can see the files of an image because `hue-init` rewrites the path arguments of the system calls it issues (polaristerm `docs/security.zh-CN.md:108`). The help text that PolarisTerm writes into the environment also says that the process table of the device is visible inside the environment, that there are no CPU or memory quotas, and that the network uses the device's network stack directly (polaristerm `src/main/hue.ts:891-893`).
- **It does not isolate the home directory.** A path that starts with the real home directory is left untranslated except under `usr/local` and `.hue`; when `HUE_IMAGE_ROOT` is not set, `.hue` is left untranslated too (ohpcd-hue `runtime/hue_path.c:150-158`). In an interactive terminal `HOME` is the real `HOME` of the device (polaristerm `src/main/hue.ts:853`); in a one-off job `HOME` is the job's private directory (polaristerm `src/main/hue.ts:677`, `:763`).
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

PolarisTerm is the only host application of HUE today. It takes the two outputs of this repository, its main process holds the engine logic, and its HUE panel is the user interface. The two repositories refer to the outputs by "version + SHA-256", without submodules and without keeping a copy of the source (the decision records of the company's overall architecture repository). The documentation of PolarisTerm attributes the runtime's path translation to this repository (polaristerm `docs/architecture.zh-CN.md:114`).

### 6.2 ohpcd-runner

Searching the tracked files of the seven repositories ohpcd-runner, ohpcd-ai, ohpcd-kernel, ohpcd, ohpcd-platform, ohpcd-ci and ohpcd-artifacts for the keyword hue (case-insensitive) gives:

| Repository | Result |
|---|---|
| ohpcd-runner | Does not occur |
| ohpcd-ai, ohpcd-kernel, ohpcd, ohpcd-ci | Only lines of checksums and test data that happen to contain these letters; not references to HUE |
| ohpcd-platform, ohpcd-artifacts | Substantive references, see section 6.3 |

hue does not occur in the source code of the Runner. The diagram drafts of the architecture repository also record that the strong isolation of the Runner rests on other mechanisms on Linux, not on HUE, and that a Runner built for HarmonyOS declares itself degraded by default (the diagram drafts of the company's overall architecture repository). Which of the Runner's jobs run in a HUE environment, and where to start, wait for the boss's answer (section 8.4).

### 6.3 The ohpcd platform

One of the categories in the artifact manifest is `image`, described as "HUE image" (ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`). The version entries of an artifact carry a `hue_meta` field (ohpcd-artifacts `internal/readers/portal.go:147-148`; ohpcd-platform `server/internal/routes/resources/runtimes.go:405-407`). When the engine of PolarisTerm pulls an image from the general artifact repository it reads the shell and the environment variables from these two fields (polaristerm `src/main/hue.ts:382-445`). Apart from this, the keyword search found no place where the platform calls HUE or HUE calls the platform.

How the number of referring files was checked (2026-12-29, in the tracked files of ohpcd-platform 7ebbf84c and ohpcd-artifacts 8fda841): search for the keywords `hue_meta`, `hue-init`, `ohpcd-hue`, "HUE 镜像" and "HUE 容器" (case-sensitive), then read every hit. In ohpcd-platform, 8 files match: the server-side implementation of the interface, its tests and test data, the script that generates the test data and one interface description (5 files); and, in the web pages, the page file of the image download page, the image catalogue panel and the page index (3 files). In ohpcd-artifacts, 2 files match: the two places mentioned above. Searching with the single word hue, case-insensitive, matches 18 files in ohpcd-platform; the 10 extra ones are the colour hue in the user interface's colour scheme and three image files, not references to HUE.

### 6.4 Matters that need the cooperation of other product lines

These matters are passed on by the chief coordinator; this product line does not leave comments under the tasks of other product lines.

| No. | Other party | What they need to do | Why | Basis |
|---|---|---|---|---|
| P-1 | PolarisTerm | Check which build of this repository the SHA-256 values of the two outputs recorded in `deps/hue.json` correspond to, and tell this product line | The outputs depend on the DevEco Studio used to compile, and there is no release record to compare against today | polaristerm `deps/hue.json:14-15`, `:23-24`; ohpcd-hue `docs/build.zh-CN.md:114` |
| P-2 | PolarisTerm | Change the documentation's "instructions supported by the build" to match the code: the code also handles `SHELL` and records `USER` | The documentation lists 8 instructions; the code does not handle exactly those 8 | polaristerm `docs/known-limitations.zh-CN.md:55`; `docs/architecture.zh-CN.md:118`; `src/main/hue.ts:1212-1216` |
| P-3 | PolarisTerm | Agree with this product line on where images are stored, and write it into the documentation on both sides | The image specification and what PolarisTerm writes disagree, and it is unresolved | ohpcd-hue `docs/image-spec.zh-CN.md:55-62`; polaristerm `src/main/index.ts:1577`; the records of the company's overall architecture repository |
| P-4 | PolarisTerm | Confirm whether the one-off job (`hueRun`) is still a product feature: if so, provide an entry point in the user interface; if not, state that the interface is for internal use only | The interface exists in the main process and the preload script, and no caller was found in the user-interface code | polaristerm `src/main/hue.ts:1556`; `src/preload/index.ts:142-143` |
| P-5 | PolarisTerm | After the boss decides on `libhueshim.so`, change the record of what is taken and the build script to match | The application package carries the file today, and it is not used when jobs run | polaristerm `deps/hue.json:18-23`; `src/main/hue.ts:750-761` |
| P-6 | PolarisTerm | When the engine logic moves into this repository (if that is decided), change to taking the engine from this repository through the new interface, and update its architecture document | The engine logic is in its main process today | the decision records of the company's overall architecture repository; polaristerm `docs/architecture.zh-CN.md:114-120` |
| P-7 | PolarisTerm | Remove write permission from the image directory when an image is imported or deployed (section 8 of the image specification already requires this) | For files under `~/usr/local` that the upper directory does not have but the image does, writes and deletions by a job today change the image shared by all jobs directly; without write permission such writes fail with `EACCES`. This step depends on no pending decision; whether the overlay moves into the tracer waits for the decision in section 8.6 | PB-10 in section 2 and section 7.5 of the fix plan; ohpcd-hue `docs/image-spec.zh-CN.md:147`; C-11 in section 3.3 of this document |
| P-8 | PolarisTerm | When `.hue-bin/hue-init` is missing, have the job report an error too, consistent with terminal sessions (decided; see section 8.7). It is the same matter as item 10 of the decision list of the PolarisTerm line, and when it is carried out follows that line's decision on "when program changes may start" | Today in the same situation a job runs directly with the system's shell, without path translation, while a terminal session reports an error, so the two are inconsistent | Section 8.7 of this document; sections 7.3 and 7.5 of the fix plan; polaristerm `src/main/hue.ts:730-830` |
| P-9 | PolarisTerm | If it is decided to rewrite links at import time: when importing an image, rewrite symbolic links that point at absolute paths into relative links | Symbolic links in an image that point at absolute paths resolve to paths on the device in HUE, and programs cannot find the files; whether to rewrite at import time waits for the decision in section 8.8 of this document | Section 8.8 of this document; sections 7.2 and 7.5 of the fix plan |
| P-10 | PolarisTerm | Once the next version of the runtime is signed, update the version and the SHA-256 in `deps/hue.json`, and keep the artifacts of the previous version so that a rollback is possible | The fix plan suggests that the defect fixes are released together as the next minor version, with one signing and one update of the record of what is taken; without the artifacts of the previous version a rollback is impossible. The way of releasing bears on section 8.3 of this document | Section 4.5 and section 7.5 of the fix plan; section 8 of the release process; polaristerm `deps/hue.json:3-26` |
| R-1 | ohpcd-runner | After the boss answers "which of the Runner's jobs run in a HUE environment", say whether there are jobs that must run inside a container image | The two have no contact today, and which jobs need it depends on the jobs | Section 6.2; section 8.4 |
| R-2 | ohpcd-runner | After the boss's answer: for the jobs that run in a HUE environment, start them with the command line and environment variables of `hue-init`, and confirm that the outer program being traced is a binary signed with the user certificate | A code comment in PolarisTerm records this as a precondition for running through `hue-init` | ohpcd-hue `runtime/hue_init.c:13-19`; polaristerm `src/main/hue.ts:721-723` |
| R-3 | ohpcd-runner | Provide a preparation entry before a job starts and a cleanup entry after it ends (hooks), or state explicitly that a new isolation backend carries deployment, running and cleanup; which place is used waits for the decision in section 8.15 | A job that runs in a HUE environment has to deploy the environment before its first step and clean it up after its last step; the Runner's isolation backend interface covers only three things today — preparing the directory, running one step, cleaning up — and has no hooks before or after a job | [CI flow](ci-flow.md), section 5.1 and section 5.2.2 |
| R-4 | ohpcd-runner | State how the system call filter (seal) and `hue-init` can coexist: on what condition steps in the HUE environment go without the filter (for example only for a `hue-init` whose SHA-256 matches the registered one), and how the protection of job processes is restored; the condition waits for the decision in section 8.14 | The filter that the workspace backend installs in every job step makes `ptrace` return `EPERM`, while `hue-init` works through ptrace; the two cannot hold at the same time, so steps in the HUE environment cannot run | [CI flow](ci-flow.md), section 5.1 and section 5.2.1 |
| A-1 | ohpcd-artifacts, ohpcd-platform | Together with this product line and PolarisTerm, write down the manifest format of artifacts of category `image`: which fields `hue_meta` has and whether they are mandatory | Today the fields of `hue_meta` appear only in the code of PolarisTerm; the format description of the artifact manifest says only "image = HUE image" | ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`; polaristerm `src/main/hue.ts:390`, `:432-441` |
| A-2 | ohpcd-artifacts | State whether a version entry of an `image` artifact must carry `sha256` | PolarisTerm compares only when the entry carries a digest | polaristerm `src/main/hue.ts:421-427` |

## 7. Suggested roadmap

In order. A step that "waits for the boss's decision" also names the corresponding item in section 8.

| Order | What to do | Requirements | Waits for the boss's decision first? |
|---|---|---|---|
| 1 | Correct the places where the image specification disagrees with the code, or mark them as planned; wait for the architect's review conclusions first | REQ-07, REQ-19, REQ-24 | Yes: section 8.6 |
| 2 | State the supported range and the boundaries in the README; add this document to the README's table of documents; add the entry for 0.1.0 to the change log | REQ-04, REQ-13, REQ-24 | No |
| 3 | Automated tests for the path translation rules exist (`scripts/test_host.sh`, run on the local machine); next, build automated tests for the rewriting of system calls, compiled on a computer that has DevEco Studio and run on a device | REQ-02, REQ-03, REQ-21 | No (which computer runs them, and how checks on a real device and the signing material are arranged, are at the end of this section) |
| 4 | Align with PolarisTerm: the storage location of images, the instructions supported by the build, and keeping or dropping the one-off job (P-2 to P-4 in section 6.4) | REQ-06, REQ-07, REQ-16 | No; passed on by the chief coordinator |
| 5 | Write down a versioning convention for the interface of `hue-init`: which changes must be told to the host application in advance | REQ-16 | No |
| 6 | Settle the layering plan for the engine logic, then move it into this repository | REQ-25 | Yes: section 8.1 |
| 7 | Following the decision on `libhueshim.so`, change the build script, the documentation and the record of what is taken | REQ-17 | Yes: section 8.2 |
| 8 | Set up an official release channel, or state explicitly that the outputs keep being taken from the local build directory | REQ-14, REQ-15 | Yes: section 8.3 |
| 9 | After the boss's answer: as section 8.4 recommends, first run this repository's own tests on a real device as a pilot, then define the interface and the acceptance together with the Runner product line | R-1, R-2 in section 6.4 | Yes: section 8.4 |
| 10 | The layering plan for the engine logic (written by the architect in task OPE-921; see section 8 of the [architecture](architecture.md)): following section 4.4 of the [CI flow](ci-flow.md), separate the parts of the interface contract that do not depend on the form (the environment description, the four operations, the versioning convention of the `hue-init` interface, the directory layout of the store) from the parts that wait for section 8.1 (the form of the calls, how a local interface verifies its caller, and how the engine is built, signed and distributed); the layering plan takes "the Runner has to use the engine" as an input (the supplement to section 8.1) | REQ-25 | The layering plan does not; the form of the calls and the move do: section 8.1 |
| 11 | Write conformance tests for the interface contract in section 4 of the [CI flow](ci-flow.md): validation of the environment description, the inputs, outputs and exit codes of the four operations, and `hue-init --version`. Do the host-side part first; the part that has to run on a real device waits for the build machine and a device | REQ-16, REQ-21 | No (the interface contract, version 1, is final, so this can start; done by testing, scheduled by the project manager). The part on a real device is at the end of this section |
| 12 | After the decisions in sections 8.14 and 8.15, attach to the Runner together with the Runner product line: implement the place decided in section 8.15 (the isolation backend, or hooks before and after a job), with the condition for steps in the HUE environment going without the system call filter per section 8.14; on a real device, walk through "deploy the environment before the job, execute inside the job, clean up after the job" once | R-3, R-4 in section 6.4 | Yes: sections 8.14 and 8.15. The part on a real device also waits for sections 8.11 and 8.12 |
| 13 | After the decisions in sections 8.16 to 8.18: settle the use of HUE workstations and the dispatch rules per section 8.16 (carried out by the Runner product line with the continuous-integration line); settle how the real-device runner is distributed per section 8.17 (the PolarisTerm product line); make and sign the image of the base common environment per section 8.18 | REQ-11 | Yes: sections 8.16 to 8.18. Making the image also waits for sections 8.11 and 8.12 |

Building the application package and checking on a real device can today only be done on a computer that has Windows and the signing material, and which computer that is has not been decided (section 8.11); who checks on the device and how the signing material is arranged have not been decided either (section 8.12). Step 3 is affected by these two items if its tests are to cover a real device.

Following section 8.7 of the [architecture](architecture.md), the items below do not depend on the decision in section 8.1. Their state item by item (2026-12-30): finalising the contract, done (interface contract version 1, task OPE-931); `hue-init --version`, done (task OPE-944); the format of the deployment record and its comparison with the PolarisTerm image table, done (section 4.2.1 of the CI flow); the algorithm and the test vectors of the content digest of a directory, in progress (task OPE-945); the conformance cases of the four operations, to be assigned when there is a free slot. Whether to do them, who does them and when is arranged by the project manager (item 7 of section 8.9 of the architecture).

## 8. Matters that need the boss's decision

The "Corresponding sections" at the end of each item say where the same matter is in the [architecture](architecture.md), the [fix plan](fix-plan.md), the [test plan](testing.md) and the [release process](release.md), so that the documents can be looked up in one another; "no counterpart" means that document does not list the item.

Sections 8.14 to 8.18 come from section 9 of the [CI flow](ci-flow.md) and from the [CI gap list](ci-gap.md); they are matters added after the two documents were compared. The D14 to D18 in the headings are the numbers the project manager gave these matters when drawing them up. Compared with the first thirteen items, these five have one more item, "Who may decide", which says who may decide besides the boss. Section 8.19 (D19) was added on 2026-12-30; it comes from the layering plan in section 8 of the [architecture](architecture.md) and also has the item "Who may decide".

### 8.1 Whether and when the engine logic moves from PolarisTerm into this repository, and in what form

- **Background.** It was confirmed on 2026-12-20 that ohpcd-hue moves in two steps: this time only the runtime (two C source files) and the image specification were moved; the engine logic enters as the second step after layering, at a time to be arranged (the decision records of the company's overall architecture repository). The engine logic is in `src/main/hue.ts` in the main process of PolarisTerm, 1,578 lines (the records of the company's overall architecture repository; B-01 in section 3.2). The boss's instruction of 12-29 says this repository is "in binary form" and "its make-up is rather like that of runner".
- **Options.**
  1. Do not move it. This repository holds only the runtime; the engine logic stays in PolarisTerm.
  2. Move it and make it a stand-alone engine program: distributed with the application package and used by PolarisTerm through a command line or an inter-process interface. Like `hue-init`, it then has to be built, signed and taken by the host application (REQ-10, REQ-14), and the release process and the dependency record of PolarisTerm each gain one more artifact.
  3. Move it and make it a code library (a module or package) that PolarisTerm references, without separate distribution.
- **Recommendation.** Move it as already confirmed. For the form, have the architect propose a layering plan first; judged by the boss's instruction and by "other applications may use it too", option 2 fits better, but it costs the most and needs a layering plan and an effort estimate first.
- **Impact of leaving it undecided.** The engine code stays in the application repository: the documentation and tests of this repository cannot cover the engine; applications other than PolarisTerm cannot use the engine; and once section 8.4 is answered it cannot be carried out either — the Runner cannot reach the engine logic, so there is no way to deploy the environment before a job or to clean it up afterwards.
- **Corresponding sections.** Section 9.4 of the architecture; no counterpart in the fix plan, the test plan or the release process.
- **Supplement (2026-12-30).** So that the Runner can use the engine in continuous integration, is the engine required to be callable by processes other than PolarisTerm (section 9.4 and section 5.2.4 of the [CI flow](ci-flow.md))? If it is required, the engine is either made a stand-alone program, or PolarisTerm provides a local interface in its main process for the Runner to use; if it is not required, the CI flow can start only after this section has been decided. The CI flow recommends "require it" and takes "the Runner has to use the engine" as an input when deciding this section. This is an input to question 358 (this section), not a decision item of its own.
- **Second supplement (2026-12-30, section 8 of the architecture).** The layering plan for the engine logic, the effort and the migration paths are written in sections 8.1 to 8.9 of the [architecture](architecture.md) (task OPE-921). The three layerings are: the engine stays in the main process of PolarisTerm and gains a local interface for the Runner to use; it is made a stand-alone program that both PolarisTerm and the Runner call; or it is made a code library that PolarisTerm references. The architect suggests that the project manager submit this plan to the chief architect for review before it becomes an input to the decision in this section (the report of task OPE-921). If this section decides on a stand-alone program, which path to take first is section 8.19.

### 8.2 Whether `libhueshim.so` keeps being distributed with the application package, or stops being distributed

- **Background.** This repository builds the output (ohpcd-hue `scripts/build.sh:276`), and PolarisTerm puts it into two places of the application package (polaristerm `deps/hue.json:18-23`). The documentation of PolarisTerm states that `LD_PRELOAD` has no effect on this platform's C library, that jobs run only through `hue-init`, and that `libhueshim.so` takes no part (polaristerm `docs/known-limitations.zh-CN.md:54`); when running jobs the code removes `LD_PRELOAD` and the environment variables the shim uses (polaristerm `src/main/hue.ts:750-761`). But the engine still keeps the branch that sets `LD_PRELOAD`; only trace mode removes it, and without `hue-init` these variables stay in the environment (polaristerm `src/main/hue.ts:678-702`, `:756-761`). The release process provides that, until this item is decided, every release carries the file; and that when distribution is to stop, two kinds of change are reviewed and passed first, and only then is a version without it released — the build script of this repository no longer compiles and checks it, and PolarisTerm changes its dependency record and staging script to match; the staging script today requires at least two files in the record, so deleting only one entry of the record makes it stop (section 5.3 of the release process). Whether to fix a known defect of the shim (it passes a null pointer to `stat`) also waits for this item (section 4.3 of the fix plan).
- **Options.**
  1. Stop distributing it: PolarisTerm no longer puts it into the application package; this repository keeps the source, and whether to delete it is reviewed separately.
  2. Keep distributing it with the application package, and state in the documentation that it takes no part in running jobs today.
  3. Keep distributing it and bring it back into use in some scenarios.
  4. Keep the source, but the build script no longer compiles it by default; it is an optional artifact when needed (option 2 of section 9.3 of the architecture).
- **Recommendation.** Option 1. It takes no part in running jobs, so distributing it only adds to the size of the application package and to the checking work; whether to keep the source is left to the architect's review of the image specification.
- **Impact of leaving it undecided.** Every release builds, checks and packages a file that is not used; the README of this repository calls it part of the runtime while the documentation of PolarisTerm says it takes no part, and the two keep disagreeing; batch 7 in section 5 of the fix plan cannot be scheduled.
- **Corresponding sections.** Section 9.3 of the architecture; section 1.1, section 4.3 and batch 7 of section 5 of the fix plan; section 5.3 and D-4 of section 9 of the release process; section 7.4 of the test plan.

### 8.3 Whether to set up an official release channel

- **Background.** On 2026-12-20 it was confirmed that the two repositories refer to the outputs by "version + SHA-256", and that before the first Release they are taken from the build results in the sibling directory on the local machine (the decision records of the company's overall architecture repository). `deps/hue.json` of PolarisTerm records no download address, so the outputs can only be taken from the directory named by an environment variable, the local build directory next to the repository, or the cache directory (polaristerm `deps/hue.json:5`; `docs/build.zh-CN.md:92-95`). Pushing, tagging and creating a Release all wait for the user's consent (the decision records of the company's overall architecture repository). On 2026-12-29 the two repositories were pushed to GitHub for the first time; no tag was created and no Release was made (the decision records of the company's overall architecture repository). The release process lists "whether to create a Release and fill in a download address in the dependency record" as D-3, and puts two other matters with it: whether to push the local `main` before the build machine has been decided (D-9), and the version number and tag name of the first release (D-5). The reason for the latter is that the dependency record already says 0.1.0, the build it corresponds to is unknown, and the release process suggests that the first release does not reuse 0.1.0 and that the tag is named `v` followed by the version number (section 5.4 of the release process). The fix plan suggests that the fixes of the runtime's defects are released together as the next minor version (0.2.0 suggested), with one signing and one update of the dependency record (section 4.5 of the fix plan).
- **Options.**
  1. Keep the status quo: keep taking the outputs from the sibling directory on the local machine.
  2. Create a Release in this repository, provide a download address, and record that address in `deps/hue.json` of PolarisTerm.
  3. Put the runtime into the company's artifact repository as an artifact, through the same kind of channel as HUE images.
- **Recommendation.** Keep option 1 for now, and change to option 2 once it is settled which computer builds the application package and checks on the real device (section 8.11). The reason is that the SHA-256 of the outputs depends on the DevEco Studio used to compile (ohpcd-hue `docs/build.zh-CN.md:114`) and that signing depends on the signing tool; only when the place of building is settled are the released outputs stable. The first release takes a new version number and does not reuse 0.1.0; the tag is named `v` followed by the version number (the suggestion of section 5.4 of the release process).
- **Impact of leaving it undecided.** A computer that has neither the local build directory nor the cache of `ohpcd-hue` cannot build PolarisTerm; the SHA-256 recorded in `deps/hue.json` corresponds to no release; without release records and archived artifacts, a rollback is impossible when something goes wrong (section 8 of the release process).
- **Corresponding sections.** Sections 1, 6, 8 and D-1, D-3, D-5 and D-9 of section 9 of the release process; D-1 and D-5 of section 1.1 and section 4.5 of the fix plan. D-6 of section 9 of the release process (which side's role changes the dependency record) and D-8 (where the release records and the archived artifacts are kept) are matters of roles and process, not of product requirements, and are not listed here.

### 8.4 Which of the Runner's jobs run in a HUE environment, and where to start

- **Background.** The boss's instruction of 2026-12-30 00:51 (quoted verbatim; the original is in Chinese): 「另外hue的能力还要继续加强，真正的要考虑面临CI下polaristerm作为真机runner接入后，hue提供基础通用环境部署，可以复现的，runner进行执行，结合github action，完整的流程应该是什么杨的，目前有什么差距，要安排分析和开发」. In English: HUE's capabilities are to be strengthened further; what must really be considered now is that, after polaristerm is connected as a real-device runner under CI, HUE provides the deployment of a basic, general-purpose environment that can be reproduced, the runner does the executing, and this is combined with GitHub Actions — what the complete flow should look like, what the gaps are at present; analysis and development are to be arranged. The direction is settled on this basis: HUE provides a reproducible basic, general environment, and the Runner executes in it. As written on 2026-12-29 this section asked "whether applications other than PolarisTerm (including the Runner) run jobs in a HUE environment" and recommended "do not use it", which does not agree with this direction; it was rewritten on 2026-12-30 following the instruction. What has to be settled now is which of the Runner's jobs run in a HUE environment and where to start. The current state that bears on it (the [CI gap list](ci-gap.md), task OPE-916): the Runner's job steps are wrapped by seal, `ptrace` is forbidden, and `hue-init` therefore cannot run in an ordinary job step today; the engine logic of HUE (importing, deploying, running, cleaning up) lives only in the main process of PolarisTerm, so the Runner cannot call it. Running through `hue-init` still has preconditions: HUE is not a security boundary (section 5) and cannot replace the Runner's existing isolation, and the outer program being traced must be a binary signed with the user certificate (polaristerm `src/main/hue.ts:721-723`). Whether the Runner has jobs that must use the tools of a container image has not been verified.
- **Options.**
  1. A: a job runs in a HUE environment only when the job or the repository explicitly declares that it uses the HUE environment.
  2. B: all jobs on HarmonyOS workers run in a HUE environment.
- **Recommendation.** A, starting with this repository's own tests on a real device as a pilot. Reasons: making this repository's own device tests a job that explicitly declares that it uses the HUE environment keeps the scope small — walk through "deploy the environment before the job, execute inside the job, clean up after the job" with it first, then extend to other jobs; HUE is not a security boundary (section 5), so putting every job inside adds no isolation; and A does not depend on the unverified matter of whether the Runner has jobs that must use the tools of a container image.
- **Supplement (2026-12-30).** Which task source (the platform source or the GitHub source) uses the HUE environment first: following the recommendation of section 5.2.3 of the [CI flow](ci-flow.md), design for "both sources are supported", with the order of verification arranged by the project manager; this is not a decision item of its own.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 359); the answer has not been relayed yet.
- **Impact of leaving it undecided.** The work on the Runner side has no basis and cannot start: until it is known which jobs are to run in a HUE environment, the interface for deploying the environment before a job and cleaning it up afterwards cannot be defined.
- **Corresponding sections.** The [CI gap list](ci-gap.md) (task OPE-916) records the two parts of the current state above and the corresponding gaps; no counterpart in the architecture, the fix plan, the test plan or the release process.

### 8.5 Whether HUE is to be a security boundary

- **Background.** HUE is not a security boundary today: the environment runs with the application's own permissions and uses no mount points, overlay file system or chroot; paths under the real home directory are left untranslated except under `usr/local` and `.hue`, and paths inside the system directory whitelist are not translated either (section 5, C-08 in section 3.3). Yet the image specification uses isolation terms such as "blocked" and "refuses to write" (C-09 to C-11 in section 3.3), so that readers assume there is isolation. The fix plan places four fixes behind "being a security boundary": the complete handling of `..` in paths, the resolution of symbolic links, relative paths and directory descriptors, and making a system call fail instead of running it with the original path when it cannot be translated. They change which files programs see, and the resolution of symbolic links needs a feasibility assessment first (section 4.1 of the fix plan).
- **Options.**
  1. State explicitly that it is not a security boundary: the documentation states the boundaries truthfully (section 5, REQ-24), and the isolation terms in the image specification are changed into descriptions of the current state; the four fixes in section 4.1 of the fix plan are not done and are written into the known limits.
  2. Make it a security boundary: complete path normalisation, the handling of symbolic links, all system calls that take a path and a deny list, and provide a threat model and tests. Rewriting paths with ptrace has an inherent ceiling, and whether the requirement can be met has to be assessed first.
- **Recommendation.** Option 1. HUE is positioned as a compatibility layer that lets the software of an image run on the device (section 1); jobs that need isolation should use another mechanism. The statement of boundaries in section 5 takes option 1 as its premise; so does the recommendation in section 8.4 (run in a HUE environment only when that is explicitly declared).
- **Impact of leaving it undecided.** The documentation does not know which wording to use, and REQ-19 and REQ-24 cannot be closed; every new feature restarts the argument over how much isolation there should be; users who rely on the image specification may expose files to jobs that should not be exposed; the four fixes in section 4.1 of the fix plan never get scheduled.
- **Corresponding sections.** Section 9.1 of the architecture; D-3 of section 1.1 and section 4.1 of the fix plan; no counterpart in the test plan or the release process.

### 8.6 Which side is authoritative when the image specification and the code disagree

- **Background.** Section 3.3 lists 14 places where the documents describe something that does not exist or is different; most of them are places where the image specification describes a practice that was later not implemented or changed (REQ-19). The image specification was finalised on 2026-10-15, and the file header of `hue-init` names a version of 2026-10-16 (section 9.2 of the architecture). One of them is where images are stored: the specification gives two places, and PolarisTerm actually uses a third (C-07 in section 3.3, P-3 in section 6.4). In the fix plan, whether the overlay moves into the tracer and how the translation table in section 4 of the image specification is changed both wait for this item (sections 4.2 and 6 of the fix plan).
- **Options.**
  1. The code is authoritative; rewrite the image specification: the translation rules are maintained only in the how-it-works document, and the specification keeps only the directory layout, format and platform constraints of images; what is not implemented (the whiteout of the overlay, the `/etc` overlay, blocking) is marked as planned or removed.
  2. The specification is authoritative; change the code to implement what it describes: the overlay has to move into the tracer (section 4.2 of the fix plan), and the deny list and the complete resolution of paths are the same batch of work as option 2 of section 8.5.
  3. Keep both, each with a note.
- **Recommendation.** Option 1. For where images are stored, the specification is changed to match the implementation of PolarisTerm (section 9.6 of the architecture).
- **Impact of leaving it undecided.** The `etc/` that image authors prepare according to the specification is not used; new developers have to read the code to know the real behaviour; the inconsistencies in section 3.3 keep growing as the two sides change separately; step 1 of section 7 and section 4.2 of the fix plan cannot start.
- **Corresponding sections.** Sections 9.2 and 9.6 of the architecture; D-4 of section 1.1, section 4.2 and section 6 of the fix plan; no counterpart in the test plan or the release process.

### 8.7 What should happen to a job when `hue-init` is missing

- **Background.** When PolarisTerm runs a one-off job and `.hue-bin/hue-init` does not exist, it runs the job directly with the system's shell, without any path translation (B-09 in section 3.2); in the same situation a terminal session reports an error, so the two are inconsistent. The exit code of the job looks normal, but the job ran on the device's file system (PB-11 in section 2 and section 7.3 of the fix plan).
- **Options.**
  1. The job reports an error too, consistent with terminal sessions: the job ends with a clear error, and the log states the reason.
  2. Keep the fallback, but mark "this job did not go through translation" in the job record and the log.
  3. Keep the current behaviour.
- **Decision.** Option 1: when `hue-init` is missing, the job reports an error too and does not fall back to the system shell, consistent with terminal sessions. The basis is the boss's answer of 2026-12-30 01:03 to question 340 of the PolarisTerm line (the boss chose "B"); what this product line received is the gist relayed by the chief coordinator — "change the documents, and have jobs always run through `hue-init`" — which corresponds to option 1. The original text of the answer has not arrived yet; once it has, the project manager will arrange a check against it. This item is the same matter as item 10 of the decision list of the PolarisTerm line; the change is on the PolarisTerm side, and when it is carried out follows that line's decision on "when program changes may start" (P-8 in section 6.4).
- **Corresponding sections.** Sections 7.3 and 7.5 of the fix plan; section 5.1 of the architecture describes the current state; no counterpart in the test plan or the release process.

### 8.8 How to handle absolute symbolic links in images

- **Background.** The tracer rewrites arguments only at the entry of the system call, and the kernel does not pass it again when it resolves a symbolic link. Images of common Linux distributions contain many symbolic links that point at absolute paths (for example commands under `/usr/bin` pointing at files under `/etc/alternatives`); in HUE these links resolve to paths on the device, and programs cannot find the files. This is a boundary of the current approach, not an oversight in one place (PB-08 in section 2 and section 7.2 of the fix plan).
- **Options.**
  1. The image specification requires symbolic links to be relative, and PolarisTerm rewrites absolute links into relative ones when it imports an image; `hue-init` does not change. This needs PolarisTerm's cooperation, and how links are kept at import time has to be confirmed first.
  2. As part of being a security boundary, the tracer resolves paths component by component (option 2 of section 8.5).
  3. Accept the current state and write it into the known limits.
- **Recommendation.** First write it into the documentation truthfully as in option 3 (section 5, REQ-24); once section 8.5 is decided as "not a security boundary", evaluate option 1. Rewriting links at import time only affects the links already in the image; links created while a job runs are handled by section 3.10 of the fix plan.
- **Impact of leaving it undecided.** Some commands in images of this kind cannot be used in HUE, and users do not know why; whether the image specification (REQ-07) should state a requirement on symbolic links has no basis either.
- **Corresponding sections.** Sections 7.2 and 7.5 of the fix plan; section 7.3 of the architecture records this as a boundary of the current approach; no counterpart in the test plan or the release process.

### 8.9 Whether `SIGSTOP` and `SIGTSTP` should be able to stop a program

- **Background.** The tracer drops the four signals `SIGSTOP`, `SIGTSTP`, `SIGTTIN` and `SIGTTOU`, so Ctrl-Z has no effect in a terminal session and programs cannot stop by these signals (PB-19 in section 2 and section 7.4 of the fix plan). The reason is that tracing started the way it is today cannot tell "the `SIGSTOP` that comes with a newly traced process" from "a `SIGSTOP` the program received itself"; to support it, tracing has to start another way and group stops have to be observed, and the change is in the core of the trace loop.
- **Options.**
  1. Do not support it; write it into the known limits.
  2. Support it, as a separate change after batch 3 of the fix plan.
- **Recommendation.** Decide by what terminal sessions actually need; until then, treat it as option 1. The suggestion of the fix plan is for the project manager to decide it, and the boss may also decide it directly.
- **Impact of leaving it undecided.** Ctrl-Z has no effect in a terminal session; nothing else is affected.
- **Corresponding sections.** Section 7.4 of the fix plan; no counterpart in the architecture, the test plan or the release process.

### 8.10 Whether `hue-init` may make a traced process call `mmap` to allocate the scratch area

- **Background.** When `hue-init` rewrites a path, it keeps the translated path in a scratch area below the stack pointer of the traced thread; when it cannot be written, the call goes ahead with the original path (section 5). In threads with a small stack, that address range may also fall onto other memory and corrupt other data (section 3.11 of the fix plan). The fix has two stages: the first stage makes sure no other memory is corrupted any more, at the price that in threads with a small stack the path is not rewritten and the call runs with the original path and is reported; in the second stage the tracer saves the registers, turns the call into `mmap` and restores them afterwards, so that the scratch area gets memory of its own. The second stage is a common technique for debuggers and uses the same ptrace features as today, but it is a new mechanism for this repository and has not been tried on a device (section 7.1 of the fix plan).
- **Options.**
  1. Agree; carry it out as batch 4 of section 5 of the fix plan and verify it on a device first.
  2. Do not agree; stop at the first stage and write "not rewritten in threads with small stacks" into the known limits.
- **Recommendation.** Option 1, after batch 3: first count on a device how often the first stage reports the situation, then decide whether it is worth doing. This item may be decided by the boss or confirmed by the chief architect (the premise of batch 4 in section 5 of the fix plan).
- **Impact of leaving it undecided.** Path calls in threads with small stacks keep running with the original path; until the first stage is merged, there is not even a report of how common the situation is.
- **Corresponding sections.** Section 3.11, batch 4 of section 5 and section 7.1 of the fix plan; no counterpart in the architecture, the test plan or the release process.

### 8.11 On which computer building and signing are done

- **Background.** The build script accepts only the OpenHarmony SDK that comes with DevEco Studio. The computer used for developing and committing today does not have it, so the build script and its check both end with exit code 4 (section 1.3 of the test plan), and continuous integration does not compile either (A-11 in section 3.1). So no new artifact can be produced today, and the SHA-256 in the dependency record corresponds to no release (section 8.3). If the build machine is another computer, it takes the commit from the remote repository, so pushing has to move to before the build (section 2.2 of the release process).
- **Options.**
  1. Designate a Windows computer with DevEco Studio to build, check and sign, and hand the artifacts together with `SHA256SUMS` to testing.
  2. Install DevEco Studio on the computer used today. Whether it has a Linux version has not been verified; whether the signing material is to be kept on that computer as well has to be decided separately (section 8.12).
  3. Install the SDK on the continuous integration runners and build automatically on every commit, without signing. This can be adopted together with option 1.
- **Recommendation.** Option 1. Only once it is settled can section 8.3 (the release channel) and section 8.12 (checks on a real device) be arranged.
- **Impact of leaving it undecided.** There are no artifacts: the acceptance criteria of REQ-14 and REQ-15 and the tests of REQ-21 that have to run on a real device cannot start; nobody has verified the success path and the checks of the build script; the fixes in section 3 of the fix plan that concern the tracing part can only be coded and reviewed, not compile-checked or verified on a real device (section 4.4 of the fix plan).
- **Corresponding sections.** Section 7.1 of the test plan; section 2.2, section 6 and D-1 of section 9 of the release process; D-1 of section 1.1 and section 4.4 of the fix plan.

### 8.12 How checks on a real device and the signing material are arranged

- **Background.** Tests on a real device need the signed `hue-init`, an image laid out according to the image specification, and helper programs written for the tests; the source of the helper program is written (`tests/helper/hue-test-helper.c`, which uses only the C library and pthread and compiles without warnings with gcc on the host), while compiling it with the SDK and signing it have to wait for the build machine; every executable in an image must be signed with the user certificate (REQ-11). Whether a self-signed `hue-init` can run on a device is not stated in the documentation and has not been verified (section 9). The build script supports both self-signing and signing with a certificate, and the certificate and the passphrase are read only from environment variables (REQ-10, REQ-12); which of them a release uses, who keeps the material, and who checks on which device have not been settled.
- **Options.**
  1. Designate a test device and a person who keeps the signing material, and have that person sign the programs used in the tests on the build machine; releases are signed with a certificate.
  2. At first use only a self-signed `hue-init` and find out whether it can run on a device. The helper programs cannot be used without signing, so some test cases cannot be done.
  3. Move the tests on a real device as a whole to the stage of integration with PolarisTerm, done by the people responsible for PolarisTerm.
- **Recommendation.** First take the first step of option 2 and find out whether a self-signed `hue-init` can run on a device; then proceed as in option 1, arranged together with section 8.11 (the suggestions of section 7.3 of the test plan and of D-2 and D-7 in section 9 of the release process).
- **Impact of leaving it undecided.** The core behaviour of `hue-init` — path translation, exit codes, signals and child processes — today rests only on documentation and code reading, and this product line has no record of ever running it (section 7.3 of the test plan); the runtime requirements of this document (REQ-01 to REQ-04) have not been verified on a device.
- **Corresponding sections.** Section 7.3 of the test plan; section 3 and D-2 and D-7 of section 9 of the release process; section 5 of the fix plan states what verification on a real device needs after its batch table but does not list it as an item; no counterpart in the architecture.

### 8.13 Whether a cross tool chain may be downloaded onto the local machine

- **Background.** Since the split, the path translation part can be unit-tested on the local machine, and the syntax of `runtime/hue_init.c` can be checked with a stand-in header (`scripts/test_host.sh`); but the tracing part cannot be compiled for AArch64 and cannot run on the local machine, and continuous integration does not compile either. With an aarch64 cross tool chain installed, whether `runtime/hue_init.c` compiles for aarch64 can be checked on the local machine, and `hue-init` can be tried in qemu-user (section 7.2 of the test plan).
- **Options.**
  1. Do not download it. Compilation problems are found only once there is a build machine (section 8.11).
  2. Allow the aarch64 tool chain and qemu-user that come with the distribution to be installed in continuous integration or on the local machine. They target glibc, not the target platform, and serve only to find compilation errors and to make rough trial runs.
  3. Look for an aarch64 tool chain that targets musl. It is closer to the target, but its source has to be reviewed separately.
- **Recommendation.** Option 2, as a low-cost check, with a note in the result that it is not the official build (the suggestion of section 7.2 of the test plan).
- **Impact of leaving it undecided.** Compilation errors that appear only under the aarch64 or musl headers cannot be found by any check today; continuous integration only checks the syntax of `runtime/hue_init.c` (with a stand-in header, `scripts/test_host.sh`) and does not compile it for aarch64. This item bears on product requirements only through the verification of REQ-21 (tests of the runtime) and REQ-04 (supported platforms).
- **Corresponding sections.** Section 7.2 and section 6.2 of the test plan; D-2 of section 1.1 of the fix plan; no counterpart in the architecture or the release process.

### 8.14 (D14) How to restore the protection of job processes when steps in the HUE environment go without seal

- **Background.** `hue-init` traces a program through ptrace; the Runner's workspace backend installs a system call filter (seal) in every job step, which makes `ptrace` return `EPERM`, and the filter survives `exec`. The two cannot hold at the same time: `hue-init` run inside a filtered step exits with 126, so steps in the HUE environment cannot run (section 5.2.1 of the [CI flow](ci-flow.md)). The Runner makes itself non-dumpable, so job processes cannot read the Runner's memory; but other processes of the same user may be traced, for example the main process of PolarisTerm, which keeps the registration identity.
- **Options.**
  1. A: no filter only for steps in the HUE environment, and only when the SHA-256 of `hue-init` matches the registered one; all other steps keep the seal wrapper.
  2. B: on top of A, have `hue-init` install the same filter on the traced program (`hue-init` itself is not filtered and can still trace). This changes `runtime/hue_init.c` in this repository and is a new mechanism that has not been tried on a device; it has to be verified on a device first.
  3. C: turn the filter off for the whole workstation (set the environment variable `OHPCD_RUNNER_NO_SEAL=1`). Every step of every job on this workstation loses the interception.
  4. D: leave it to the chief architect together with the Runner product line.
- **Recommendation.** A; do B once the verification on a device passes (a `hue-init` started by the Runner can trace the program it starts, the Runner's non-dumpable setting takes effect on HarmonyOS, and an application process on HarmonyOS can install a filter on itself; see section 9). C is used only during verification and is not the target state.
- **Supplement (2026-12-30).** The answer of the PolarisTerm line (commit `ca81710`; obtained by reading code and documentation only, nothing was run on a device): when `hue-init` is extracted from the application package's resources, only an MD5 comparison of the content decides whether it is copied again (around polaristerm `src/main/hue.ts:1465`); it is not checked against the registered SHA-256. So the side that has to check the SHA-256 is the Runner or another caller; PolarisTerm's extraction step cannot be counted on. When the embedded Runner is available, the main process of PolarisTerm makes itself non-dumpable (polaristerm `src/main/runner-host.ts:585`); whether this takes effect on a HarmonyOS device has not been verified. The PolarisTerm line has no debug device today and schedules nothing on a real device until the boss provides a certificate and a debug device.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 366); the answer has not been relayed yet.
- **Impact of leaving it undecided.** Steps in the HUE environment cannot run, and the whole flow cannot start.
- **Who may decide.** The boss, or the chief architect together with the Runner product line.
- **Corresponding sections.** Section 9.1, section 5.2.1 and section 3.5 of the [CI flow](ci-flow.md); G-02 of the [CI gap list](ci-gap.md). The option letters in section 5.2.1 of the CI flow are now aligned with this section (a separate task of the architect, merged in the same batch as this sync). It is related to section 8.5 (whether HUE is a security boundary) but is not the same matter; no counterpart in the architecture, the fix plan, the test plan or the release process.

### 8.15 (D15) Where HUE is attached to the Runner

- **Background.** The Runner has no hooks for preparation and cleanup before and after a job today; deploying the environment, running steps and cleaning up the environment have to live somewhere in the Runner. The place decides whether the GitHub source is covered automatically and which cleanup rule applies (section 5.2.2 of the [CI flow](ci-flow.md)). The interface contract (the environment description and the four operations) does not depend on the place and is already given in section 4 of the CI flow.
- **Options.**
  1. A: a new isolation backend. Implement a HUE isolation backend: deploy when the task directory is prepared, wrap steps with `hue-init` when they run, delete when cleaning up. Both task sources share the backend, so the GitHub source needs no separate attachment; how jobs on the same workstation that do not use HUE run has to be settled.
  2. B: hooks for preparation and cleanup before and after a job. The `ci.actions` executor calls deploy before the first step of the job and clean up after the last step; how the hooks are written into a workflow has to be settled with the continuous-integration line.
  3. C: an external executor. No change to the Runner, but an external executor program has to be written; only `run` of the platform source has this parameter, the GitHub source cannot use it, and the workflow cannot write steps as usual.
  4. D: orchestrated by the workflow itself, with the filter turned off for the whole workstation. The execution path of the Runner is unchanged, but steps of this kind are still wrapped by seal, so D has to be adopted together with C of section 8.14 and the whole workstation loses its protection; it is suitable only for the earliest verification.
  5. E: leave it to the chief architect together with the Runner product line.
- **Recommendation.** A as the target state, with the Runner product line assessing the effort and how jobs on the same workstation that do not use HUE run; D only for the earliest verification.
- **Supplement (2026-12-30).** The answer of the continuous-integration line (ohpcd-ci `593fa51`, ohpcd-runner `e08e537`; obtained by reading code and documentation only, nothing was run on a device): the control plane checks only the shape of the three keys `container`, `services` and `environment` of a job in a workflow and passes them through unchanged, without interpreting them (ohpcd-ci `internal/control/runs/workflow.go:8-10`, `:252-254`, `:289-290`; `workflow_container.go:17-27`, `:78-86`); keys it does not recognise inside the `container` object are rejected; the task payload has no field such as an "environment description" (ohpcd-ci `internal/control/runs/service.go:1982-1987`). The continuous-integration line leans towards carrying the environment description separately in the task payload and not reusing `container:`: the image source and the digest are mandatory in the environment description, and reusing the key would change what `container` originally meant. Where the key is written is to be settled together with the Runner line, and it waits for the decision in this section. This is only that line's opinion, not a decision.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 367); the answer has not been relayed yet.
- **Impact of leaving it undecided.** Development cannot start on the Runner side; this line can do the design and the tests first, following the contract.
- **Who may decide.** The boss, or the chief architect together with the Runner product line.
- **Corresponding sections.** Section 9.2 and section 5.2.2 of the [CI flow](ci-flow.md); G-04 of the [CI gap list](ci-gap.md); R-3 in section 6.4 of this document. No counterpart in the architecture, the fix plan, the test plan or the release process.

### 8.16 (D16) Which continuous-integration jobs HarmonyOS workstations take on; how merge request checks on HUE workstations are positioned

- **Background.** HUE provides no isolation: the environment runs with the permissions of the process that runs it, the code in a step runs with the permissions of the user on the workstation, and it can see the process table and the home directory of the device (section 5; section 5.2.8 of the [CI flow](ci-flow.md)). A HarmonyOS workstation is always in degraded isolation and must not report otherwise. With the default settings of the platform source, the isolation requirement of a task is `strong` and a HarmonyOS worker claims `degraded` tasks only, so a repository's jobs are not dispatched to HarmonyOS workstations; runs that need manual approval (fork sources, no write permission) always require `strong` and are not dispatched to HarmonyOS workstations either. The GitHub source has no such check by a control plane: the workflow of any repository that writes the matching label can select this workstation.
- **Options.**
  1. A: keep the existing dispatch rules and relax nothing for continuous integration. A HUE workstation runs only the code of a repository's own members (with the GitHub source, register HUE workstations only with one's own private repositories), and only dedicated computers are used as HUE workstations.
  2. B: keep the dispatch rules, but put no restriction on which code may run on HUE workstations; each repository decides for itself.
  3. C: relax the dispatch rules for continuous integration, with the extent of the relaxation to be settled separately.
- **Recommendation.** A. A merge request check on a HUE workstation can only say "whether this code builds and its tests pass in this environment", not "whether this code is safe"; whether such a check is made a required check of the repository is decided by each repository's owner, and this line does not recommend making it required.
- **Supplement (2026-12-30).** Each answer was obtained by reading code and documentation only; nothing was run on a device. The commits the line numbers refer to are given in brackets.
  - The answer of the continuous-integration line (ohpcd-kernel `3c0779f`, ohpcd-ci `593fa51`, ohpcd-runner `e08e537`). The minimum isolation level is a repository-level setting; it defaults to `strong` and may be `strong`, `workspace` or `degraded`; it may be changed by the repository's owner or a platform administrator (ohpcd-kernel `control/repos/service_pg.go:1116-1134`). Before it is lowered below `strong`, the repository must first have a worker that can take degraded tasks, otherwise the change is rejected (`service_pg.go:1138-1146`). Once it is lowered to `degraded`, every run of that repository that needs no manual approval may be dispatched to degraded workers; it does not take effect only for individual jobs. Runs that need manual approval (fork sources, no write permission) always require `strong` (ohpcd-ci `internal/control/runs/service.go:1931-1941`). A task whose isolation requirement is below `strong` and which belongs to a repository is dispatched only to "a worker registered by the repository's owner" or "a public machine operated by the platform" (ohpcd-runner `protocol/PROTOCOL.md:124`). Whether any repository has been lowered to `degraded` today was not checked by that line.
  - The answer of the platform portal (portal repository main line `91678fc1`). The portal has no entry for "binding a HUE image to a repository's continuous integration". The portal line suggests that an entry for binding an image (if there is one) does not change the minimum isolation level automatically.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 368); the answer has not been relayed yet.
- **Impact of leaving it undecided.** Untrusted code may be run on a HUE workstation; or the dispatch rules may be relaxed piecemeal just to get the flow working.
- **Who may decide.** The boss; carried out by the Runner product line together with the continuous-integration line.
- **Corresponding sections.** G-06 of the [CI gap list](ci-gap.md); section 9.6 and section 5.2.8 of the [CI flow](ci-flow.md); section 8.5 of this document. It is related to the open item in the company's overall architecture repository about whether merge requests from external repositories may run on public machines.

### 8.17 (D17) How the real-device runner is distributed

- **Background.** A package built in release mode is not debuggable, and the system does not allow the embedded Runner to run in it; the Runner in the release package itself carries no code signature and does not run on a device once embedded (section 5.2.7 of the [CI flow](ci-flow.md); G-08 of the [CI gap list](ci-gap.md)). Today the Runner runs on a device only with a code-signed Runner program and a debuggable package. How the computers that act as real-device runners get a package that runs has not been settled; how debuggable packages are distributed, how many there are and how long they are valid were not checked by this line.
- **Options.**
  1. A: the computers that act as real-device runners use debuggable packages, as today.
  2. B: let packages built in release mode run the embedded Runner as well: apply to the system for the corresponding permission or signing method. Whether the system offers such a way has not been verified.
  3. C: the Runner is not shipped with the package but installed as a stand-alone signed program, and PolarisTerm only starts it. This needs a distribution and signing channel.
- **Recommendation.** This line does not choose for the PolarisTerm product line: the target-state flow holds under all three approaches, as long as the Runner can run on the workstation. Ask the PolarisTerm product line first to state the feasibility and the cost of each approach.
- **Supplement (2026-12-30).** A partial answer of the PolarisTerm line (commit `ca81710`; obtained by reading code and documentation only, nothing was run on a device): a trial debug Profile is valid for 5 days, with at most 5 per application (checked by that line in task OPE-884); option C (the Runner installed as a stand-alone signed program) requires program changes on that line, because in a formally signed package PolarisTerm always uses the Runner built into the package (polaristerm `src/main/runner-host.ts:803`). The feasibility, cost and risk of the three approaches are to be checked by that line's task OPE-928 and relayed afterwards.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 369); the answer has not been relayed yet.
- **Impact of leaving it undecided.** In a formal distribution, the step of attaching the real-device runner does not work.
- **Who may decide.** The boss (it concerns signing and the distribution channel); how the package is built belongs to the PolarisTerm product line.
- **Corresponding sections.** G-08 of the [CI gap list](ci-gap.md); section 5.2.7 and section 3.3 of the [CI flow](ci-flow.md); no counterpart in the architecture, the fix plan, the test plan or the release process.

### 8.18 (D18) Who makes the image of the base common environment, with which certificate it is signed, and where it is kept

- **Background.** Every executable in an image must be signed with the user certificate (REQ-11; the [image specification](image-spec.md)). On which devices an image signed with a given certificate can run has not been verified: if such a certificate is bound to one device or one developer, an image signed by one person cannot run on another device, and "reproducible" cannot be achieved (section 7.3 of the [CI flow](ci-flow.md)). There are four candidates for where the image comes from: the `image` category of the general artifact repository, a registry, preinstallation with PolarisTerm, and a download by the Runner handed to the engine (section 5.2.5 of the same document). There is no usable base environment today; building, signing and the real device are not arranged yet either (sections 8.11 and 8.12).
- **Options.**
  1. A: this line makes one base environment, signs it with a certificate designated by the artifacts product line, and keeps it in the `image` category of the general artifact repository.
  2. B: each repository makes its own.
  3. C: preinstall one with PolarisTerm first to verify the flow, and do A later.
- **Recommendation.** First find out whether an executable signed with a user certificate can run on another device (this needs a real device and bears on section 8.12); until then use C to verify the flow.
- **Supplement (2026-12-30).** The answer of the artifacts product line (obtained by reading code and documentation, plus one read-only request made without credentials; nothing was run on a device):
  - The artifacts line makes no images and keeps no signing certificate. "Signed with a certificate designated by the artifacts product line" in option A has no basis; which certificate is used has to be considered together with section 8.11 (the build machine) and section 8.12 (the real device and the signing material). The wording of the option is unchanged.
  - The schema of the general artifact repository requires every version entry to carry a `sha256` (64 lower-case hexadecimal characters), alike for the three categories `runtime`, `tool` and `image`. Between 01:38 and 01:40 on 2026-12-30 it was read without credentials from the artifacts line's own machine: the manifest lists 73 packages, of which 0 are of category `image`; fetching the manifest and an artifact file needs no authentication. Whether a HarmonyOS worker can reach it has not been verified.
  - "Whether an executable signed with a user certificate can run on another device": the artifacts line has not verified this either.
- **Status.** The question has been sent (by the chief coordinator, 2026-12-30, question 370); the answer has not been relayed yet.
- **Impact of leaving it undecided.** There is no usable base environment, and the flow can only be verified with temporarily made images.
- **Who may decide.** The boss; it is related to section 8.3 (the release channel) and to sections 8.11 and 8.12 (where building and signing are done, and how the real device is arranged).
- **Corresponding sections.** Section 9.5, section 5.2.5 and section 7.3 of the [CI flow](ci-flow.md); G-09, G-11 and D-3 of section 3.2 of the [CI gap list](ci-gap.md); A-1 and A-2 in section 6.4 of this document. No counterpart in the architecture, the fix plan, the test plan or the release process.

### 8.19 (D19) Which path to take if the target form of the engine is a stand-alone program

- **Background.** Sections 8.3 to 8.6 of the [architecture](architecture.md) compare three paths. Path 1: do "the engine stays in the main process and gains a local interface" first; the flow works earliest, but the PolarisTerm line has to make large changes in the main process, and three pieces of work are replaced when the stand-alone program is made later. Path 2: make the stand-alone program directly; no work is wasted and most of the effort is in this line, but several verifications on the platform have to be completed first (they need devices), so the flow works last. Path 3: first make the engine core into a code library; when the stand-alone program is made later the core has to be replaced as a whole, which does not pay off. The contract, the test vectors of the content digest of a directory, the conformance cases of the four operations and `hue-init --version` have to be done first on all three paths and are not affected by this item (sections 8.6 and 8.7 of the architecture).
- **Options.**
  1. A: path 1. First add a local interface in PolarisTerm so that the flow works, and make the stand-alone program later.
  2. B: path 2. Make the stand-alone program directly.
  3. C: path 3. First make the engine core into a code library.
- **Recommendation.** B. It agrees with the direction of "HUE provides the deployment of a base common environment" (section 8.4). If getting the flow to work as early as possible matters most, and the PolarisTerm line can start changing the main process soon, choose A. C is not recommended.
- **Status.** Sent to the chief coordinator on 2026-12-30 for asking; the question number is to be assigned.
- **Impact of leaving it undecided.** The step "implement the engine" cannot start: this line does not know whether to start writing a stand-alone program, and the PolarisTerm line does not know whether to add an interface in the main process.
- **Who may decide.** The boss (cost and direction); the schedule is arranged by the project manager. It needs to be decided only if section 8.1 chooses "a stand-alone engine program".
- **Corresponding sections.** Sections 8.3, 8.5 and 8.6 of the [architecture](architecture.md) and item 3 of section 8.9; section 3.1 of the [CI gap list](ci-gap.md) (implementing the engine). No counterpart in section 9 of the architecture, the fix plan, the test plan or the release process.

## 9. What has not been verified

- The checks for this document only read code and documents, and ran the host-side `scripts/test_host.sh` on the local machine (in the first round it passed at 8ee8462; on 2026-12-30 it was run at d5b05ed and all 61 test cases with 192 inputs passed); nothing was built with the build script or run on a device.
- That `hue-init` exits with 1 and does not start the traced program when a configuration value does not fit (A-04, A-05) rests on the code (`runtime/hue_init.c:268`). The host-side unit tests cover the return value of `load_config` and the line it writes to standard error, not the `main` of `hue-init`. On 2026-12-30 `hue-init` was compiled on the local machine with `tests/stub/asm/ptrace.h` in place of the real header and run there (x86_64 host, not the target platform): with a value that does not fit it printed that line, exited with 1 and did not start the traced program; it has not been run on a device.
- Whether the SHA-256 values recorded in `deps/hue.json` of PolarisTerm correspond to a build of the current source of this repository has not been verified.
- Whether `libhueshim.so` takes effect on this platform when loaded in the `LD_PRELOAD` way rests on documentation and code comments; it was not measured.
- Section 1 of the image specification says its platform constraints are "all confirmed by measurement"; this document cites those constraints and did not verify them again.
- The actual behaviour on a device of the inconsistencies listed in section 3.3 has not been verified.
- For callers of the one-off job (`hueRun`), only the tracked files of the PolarisTerm repository were searched; untracked files were not searched and the application was not run.
- Whether the general artifact repository currently has entries for HUE images, and what those entries contain, has not been verified: it was not accessed in this round; only the part of the code that reads these fields was read. On 2026-12-30 the manifest read by the artifacts product line from its own machine had 0 entries of category `image` (the supplement to section 8.18); this is that line's result and was not verified by this line.
- How the Runner executes jobs on HarmonyOS rests on the diagram drafts of the architecture repository; the Runner's code was not read to verify it.
- The current state of the Runner given in sections 2.3 and 8.4 (job steps are wrapped by seal and `ptrace` is forbidden; the engine logic lives only in the main process of PolarisTerm) is quoted from the [CI gap list](ci-gap.md) (task OPE-916) and was not checked again for this document; in that list, "`hue-init` cannot run in an ordinary job step" is inferred from the code and has not been run on a device.
- The supplements to sections 8.1 and 8.4, sections 8.14 to 8.18, R-3 and R-4 in section 6.4, and steps 10 to 13 in section 7 are quoted from the [CI flow](ci-flow.md) and the [CI gap list](ci-gap.md) and were not checked again for this document. For the line numbers in the Runner's code, whether a `hue-init` started by the Runner can trace, and the like, the bases listed in those two documents apply.
- Of the unverified matters listed in section 8 of the [CI flow](ci-flow.md), those that concern this repository and are not listed here are governed by that section and are not repeated here: item 1 (the target-state flow, operations and fields have not been implemented), item 2 (whether a `hue-init` started by the Runner process can trace the program it starts), item 4 (whether the Runner's system call filter is actually installed on a HarmonyOS workstation), item 6 (whether an application process on HarmonyOS can install a seccomp filter on itself), item 7 (whether an executable signed with a user certificate can run on another device), item 8 (whether the download step fails when PolarisTerm downloads an image from the general artifact repository or from a URL), item 12 (`hue-init` does not trace child processes produced by `vfork` and `posix_spawn` automatically, and whether common tools leave untraced processes because of this), item 13 (which common steps are affected once write permission is removed from the image directory), and item 14 (whether Go's standard library can carry image pulling and unpacking on this platform).
- The decision in section 8.7 is recorded from the gist relayed by the chief coordinator; the original text of the boss's answer has not arrived and has not been checked.
- The supplements to sections 8.14 to 8.18 quote the answers of 2026-12-30 from the continuous-integration line, the platform portal, the PolarisTerm line and the artifacts product line. Those answers were each obtained by the lines themselves from code and documentation; this line did not check again the line numbers they cite.
- Of the records about HUE in the company's overall architecture repository, only the lines that mention HUE were checked; the files were not read in full.
- The number and numbering of the section headings of the English and Chinese versions were checked with a script; whether the two correspond paragraph by paragraph was checked by hand, not with a tool.
