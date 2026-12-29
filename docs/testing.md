# Test plan

[English](testing.md) | [简体中文](testing.zh-CN.md)

This document takes stock of the tests ohpcd-hue has, states where each kind of check can be done and whether it can be done now, lists test cases derived from the code and the documents, and suggests test tooling and continuous integration checks. The subject is the `main` branch after version 0.1.0 (the `VERSION` file): the path translation part has been split into `runtime/hue_path.c`, and the seven fixes of batch 1 of the [fix plan](fix-plan.md) and PB-24 in section 3.15 have been merged (the Unreleased section of `CHANGELOG.md`). The sources are `runtime/hue_path.c`, `runtime/hue_init.c`, `runtime/hue_shim.c`, `tests/test_hue_path.c`, `scripts/test_host.sh`, `scripts/build.sh`, `scripts/scan_before_commit.py`, `scripts/scan_before_commit_test.py`, `scripts/check_doc_pairs.py`, `tests/helper/hue-test-helper.c`, `.github/workflows/ci.yml` and the three documents under `docs/` on building, how it works and the image specification; paths are relative to the repository root, and "file:line" refers to the line numbers on the `main` branch at commit d5b05ed (2026-12-30). Where PolarisTerm is involved, the sources are its `src/main/hue.ts` and `docs/known-limitations.zh-CN.md`.

Only verified content is written down: results from running commands on the local machine come with the command and the exit code (section 1.3, section 4.1 and section 4.4); the cases of the path translation part are checked on the local machine by running `tests/test_hue_path.c` through `scripts/test_host.sh`, and the expected results follow the test program (section 3.1); every other conclusion derived from the code is marked "derived from the code"; what was not verified is stated in the expected result and collected in section 8. This document does not give attack steps that can be used directly: for inputs that reach outside the intended directory it only states the output of the translation function and whether it agrees with the documents.

## 1. Current state of testing

### 1.1 Tests the repository has

- `scripts/test_host.sh` is the entry point of the host-side tests. On the local machine it does two things with gcc and needs neither DevEco Studio nor any download. First, it compiles `runtime/hue_path.c` and the unit tests `tests/test_hue_path.c` and runs the compiled test program: they test reading the configuration, the forward translation `translate_path` and the reverse translation `reverse_translate`, 61 cases with 192 inputs in total, with IDs that correspond to sections 3.3–3.6 and D-03 in section 3.11 of this document; the expected results follow the current code. They do not cover the ptrace tracing part in `runtime/hue_init.c`: rewriting the arguments of system calls, handling the return of `getcwd`, exit codes, signals and child processes are not among them (the part where `hue-init` exits with code 1 before `fork` because a configuration value does not fit was checked separately on the local machine for this document, section 4.4). Second, it syntax-checks `runtime/hue_init.c` with the stub header `tests/stub/asm/ptrace.h` standing in for the aarch64 `asm/ptrace.h`; this only shows that the syntax is fine and does not replace a compile with the target toolchain.
- The pre-commit scan script comes with 13 tests (`scripts/scan_before_commit_test.py`, 13 `test_` methods), which check what the scan script reports in a temporary git repository. They test the scan script itself, not the runtime.
- `scripts/build.sh --check` checks the build outputs: architecture, type, shared libraries needed, exported dynamic symbols and the symbol table (`scripts/build.sh:125–188`). It runs only on a computer with DevEco Studio, and only after the outputs exist.
- Continuous integration (`.github/workflows/ci.yml:20–32`) runs ten commands and does not compile: `bash -n scripts/build.sh`, `bash scripts/build.sh --help`, three checks of exit codes (`-h` should end with 0, `--no-such-option` with 2, and `--check` with 4 on a machine without DevEco Studio; when the exit code is not the expected one, that step fails), `python scripts/scan_before_commit.py --all`, `python scripts/scan_before_commit_test.py`, `bash scripts/test_host.sh`, `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c` (warnings are only reported) and `python scripts/check_doc_pairs.py`.

### 1.2 Tests the repository does not have

- The ptrace part of `runtime/hue_init.c` has no tests at all: rewriting the arguments of system calls, handling the return of `getcwd`, exit codes, signal handling and child-process tracing have never been checked automatically; they are only described in `docs/how-it-works.md`. The path translation part (`runtime/hue_path.c`) has unit tests (section 1.1); `runtime/hue_init.c` has only a syntax check, plus a local check that is not part of the repository and only looks at how it exits before `fork` when a configuration value does not fit (section 4.4).
- `runtime/hue_shim.c` has no tests at all.
- Continuous integration does not compile (the comment at `.github/workflows/ci.yml:17–19` gives the reason: the hosted runner has no DevEco Studio). It now runs the host-side unit tests and the syntax check of `runtime/hue_init.c` (with the stub header, as part of `scripts/test_host.sh`), the tests of the scan script, and the syntax check of the shim `runtime/hue_shim.c` (the two existing warnings are only reported); the behaviour of the tracing part is still not checked automatically.
- The path that ends with exit code 5 of `scripts/build.sh` (the environment variables of certificate signing are incomplete, `scripts/build.sh:223–225`) is not checked in continuous integration; exit codes 0, 2 and 4 are checked (section 1.1).

### 1.3 Results of running the repository's own commands on the local machine

The local machine is an x86_64 PC with Ubuntu 26.04.1, Python 3.14.4, gcc 15.2.0 and glibc 2.43; it has no clang, no aarch64 cross toolchain, no qemu-user and no DevEco Studio. On 2026-12-29 the following nine commands were run in the repository root (the `main` branch as of that day, with no tracked file changed):

| Command | Exit code | Output |
|---|---|---|
| `bash scripts/test_host.sh` | 0 | All 61 cases pass: `共 61 个用例、192 个输入：通过 61 个用例，不符合 0 个用例`; then the syntax check of `runtime/hue_init.c`, whose last line is `==> 宿主侧检查通过`. The script creates a temporary directory outside `/tmp` and `/root` (`scripts/test_host.sh:44–60`) and removes it when it ends, so no file is left in the repository. Compiling `runtime/hue_path.c` produces no warning, and nothing is written to standard error (run again on 2026-12-30 in a separate working tree at commit d5b05ed; the `-Wformat-truncation` warning that compiling it used to produce is gone, section 4.3) |
| `gcc -fsyntax-only -I tests/stub runtime/hue_init.c` | 0 | No output |
| `gcc -fsyntax-only runtime/hue_shim.c` | 0 | One warning: at `runtime/hue_shim.c:325` a null pointer is passed to an argument declared as not nullable (the 2nd argument of `stat`, `-Wnonnull`) |
| `bash -n scripts/build.sh` | 0 | No output |
| `bash scripts/build.sh --help` | 0 | Three lines of usage on standard output (`scripts/build.sh:39–45`) |
| `bash scripts/build.sh` | 4 | On standard error: `错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录` (`scripts/build.sh:76`); no `dist/` directory was created |
| `python3 scripts/scan_before_commit.py --all` | 0 | `扫描范围：全部被跟踪的文件，共 47 个` and `命中 0 处`. It also lists three kinds of information that do not count as hits: 10 "examples in test files", all in `scripts/scan_before_commit_test.py`; 5 "other addresses" in 2 files; 8 "email addresses" in 5 files |
| `python3 scripts/scan_before_commit_test.py` | 0 | `Ran 13 tests in 1.746s`, `OK` |
| `python3 scripts/check_doc_pairs.py` | 0 | `文档配对检查：12 对，0 对不配对` |

Running `python3 scripts/scan_before_commit_test.py` creates the byte-code cache directory `__pycache__/` under `scripts/` (excluded by `.gitignore:20`); it was removed afterwards, and no tracked file in the working tree changed.

To check the cases in section 3.12 and section 3.13, the following commands were run as well. They are other uses of the same script commands, download nothing, and were run in a separate working tree of the same version:

| Command | Exit code | Output |
|---|---|---|
| `bash scripts/build.sh --check` | 4 | The same line as without arguments (`scripts/build.sh:76`); no `dist/` directory was created |
| `bash scripts/build.sh -h` | 0 | Same as `--help` (`scripts/build.sh:60`) |
| `bash scripts/build.sh --no-such-option` | 2 | Usage on standard error, then the last line `错误：未知参数：--no-such-option` (`scripts/build.sh:61`) |
| `bash scripts/build.sh --check --sign` | 2 | Usage and `错误：只接受一个参数` (`scripts/build.sh:54`); the script stops here: it does not look for DevEco Studio and signs nothing |
| `python3 scripts/scan_before_commit.py` (nothing staged) | 0 | `暂存区里没有要提交的文件` (`scripts/scan_before_commit.py:368–371`) |

`bash scripts/build.sh --sign` was not run.

### 1.4 Baseline of the pre-commit scan

`python3 scripts/scan_before_commit.py --all` reports 0 hits across all 47 tracked files, so the hits that existed in the repository are 0 and the baseline list is empty.

## 2. Verifiability matrix

Four environments:

- Local machine: the computer from section 1.3. It has no OpenHarmony SDK.
- Local machine with a cross toolchain: the local machine plus an aarch64 cross toolchain (a compiler targeting glibc or musl) and the user-mode emulator qemu-user. The local machine has neither now; installing them requires the decision on whether downloads are allowed (section 7.2).
- Build machine: DevEco Studio with the OpenHarmony SDK, Bash and `sha256sum`, with Git Bash on Windows (`docs/build.md:9–14`). Which computer takes this role has not been decided (section 7.1).
- Device: an aarch64 computer running HarmonyOS, with a signed `hue-init` (`docs/build.md:62–66`) and an image root directory laid out as the image specification requires, with at least `bin/sh` (`docs/image-spec.md:17–45`). Helper programs written for the tests must be signed with the user certificate (`docs/image-spec.md:105–113`).

| Check | What it needs | Local machine | Local machine with a cross toolchain | Build machine | Device |
|---|---|---|---|---|---|
| Syntax, usage and exit codes 2 and 4 of `scripts/build.sh` | Bash | Yes, done (section 1.3) | Yes | Yes | Not applicable |
| Pre-commit scan (`--all` and the index) | Python 3 and git | Yes, done (section 1.3, section 3.13) | Yes | Yes; Python under Git Bash, not verified | Not applicable |
| The 13 tests of the scan script | Python 3 and git | Yes, done | Yes | Yes, not verified | Not applicable |
| Syntax check of `runtime/hue_shim.c` | gcc | Yes, done (section 4) | Yes, or a compiler targeting aarch64 | Yes, compiled as part of the build | Not applicable |
| Unit tests of reading the configuration, `translate_path` and `reverse_translate` (`tests/test_hue_path.c`) | gcc | Yes, done: `scripts/test_host.sh`, 61 cases with 192 inputs (section 1.1, sections 3.3–3.6, D-03 in section 3.11) | Yes | Not applicable | Not applicable |
| Syntax check of `runtime/hue_init.c` | gcc and `tests/stub/asm/ptrace.h` (standing in for the aarch64 `asm/ptrace.h`) | Yes, done (`scripts/test_host.sh`, section 1.3); it only shows that the syntax is fine | Yes, or a compiler targeting aarch64, which is closer to the target; whether it passes is not verified | Yes, compiled as part of the build | Not applicable |
| Building the real outputs `dist/hue-init` and `dist/libhueshim.so` | DevEco Studio | No: no SDK | No: `scripts/build.sh` accepts only the SDK inside DevEco Studio (`scripts/build.sh:67–76`) | Yes | Not applicable |
| `scripts/build.sh --check` on the outputs | `llvm-readelf` and `llvm-nm` from DevEco Studio, and the outputs | No: no outputs and neither tool | Cannot be run as is: the script first looks for DevEco Studio and ends with exit code 4 when it is missing (`scripts/build.sh:76`) | Yes | Not applicable |
| `scripts/build.sh --sign` with a self-signature | The signing tool that comes with DevEco Studio | No | No | Yes | Not applicable |
| `scripts/build.sh --sign` with a certificate | The signing tool, the certificate chain file, the keystore file and the key alias (`docs/build.md:86–92`) | No | No | Yes, with the signing material as well (section 7.3) | Not applicable |
| Start-up, exit codes, signals, child processes, scratch area and logging of `hue-init` | An aarch64 `hue-init`; a runtime environment that allows ptrace | No: no aarch64 `hue-init` | Perhaps: whether qemu-user supports the ptrace features `hue-init` uses is not verified | No: the build machine does not run aarch64 programs | Yes: needs a signed `hue-init` and an image |
| `hue-init` checking the values of the four variables before `fork`: exiting with code 1 and not starting the traced program when a value does not fit (X-12, X-13, X-15); not refusing to start at the upper limits (X-14); normal values unaffected (X-16) | Local machine: gcc and `tests/stub/asm/ptrace.h`; device: a signed `hue-init` | Yes, done (section 4.4): linked into an x86-64 program, only the part before `fork` is checked, and it is not representative of the target platform | Same | No: the build machine does not run aarch64 programs | Yes, not done: needs a signed `hue-init` and an image |
| Effect of path translation in real programs | The tools of an image | No | No: no tools from an image | No | Yes |
| Integration with PolarisTerm | A device with PolarisTerm installed | No | No | No | Yes |
| Behaviour of the shim (the 26 functions after `LD_PRELOAD`) | A program that can load the shim | Not done; it can be done on glibc with `LD_PRELOAD`, but the results do not carry over to musl (section 4.3) | Same | Not applicable | Not done: PolarisTerm does not load the shim when it runs a task (`src/main/hue.ts:756–761`, `docs/known-limitations.zh-CN.md:54`) |

## 3. Test cases

### 3.1 Conventions

Every case has seven items: an ID, preconditions, steps, expected result, basis, where it runs, and whether it can run now.

Some terms used in the preconditions:

- Local machine: the computer from section 1.3.
- The cases whose location is `scripts/test_host.sh` (`tests/test_hue_path.c`) are the cases of the host-side unit tests; the script compiles and runs them on the local machine with gcc, and the expected results follow `tests/test_hue_path.c`. With all four variables set, `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL` are `image`, `job-home`, `job-tmp` and `home-real` under the temporary directory the script creates; the files used by rule 2 (T-04 to T-06) are created in that temporary directory while the tests run and deleted afterwards (`tests/test_hue_path.c:194–223`, `597–612`). The temporary directory is not under `/tmp` or `/root` (E-24; `scripts/test_host.sh:44–60`). These cases were first checked with a temporary fixture that was not in the repository; that is where they come from, and the fixture is no longer needed.
- Device: the device from section 2. The environment variables `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL` are set the way PolarisTerm sets them (`src/main/hue.ts:762–765`). Below, `$IMAGE`, `$JOB_HOME`, `$JOB_TMP` and `$HOME_REAL` stand for the values of these four variables; "all four set" means they are all set this way, "none of the four set" means none of them is set. The values that do not fit and the values at the upper limits in X-12 to X-16 are written the same way as in E-28 to E-30: `/j/` followed by `a`, with the total length stated in bytes. These cases do not need the helper program; the traced program is the `bin/sh` of the image.
- Helper program: a small program written for the tests, compiled with the SDK and signed, which issues specified system calls. Its source is written, in `tests/helper/hue-test-helper.c`; it compiles on the local machine (the command is in item 3 of section 5.1), while compiling it with the SDK, signing it and running it on the device wait for the build machine and the device. `--list` prints 29 subcommands with the case each of them serves.

Batch 1 of the fix plan changed the expected results of some cases, and PB-24 added E-28 to E-30 and the device cases X-12 to X-16; the expected result of each of them names the fix concerned (PB-xx, see section 3 of `docs/fix-plan.md`).

The column "Can run now": where it says "Yes", the expected result has been checked on the local machine; otherwise it says what is missing. The unit tests only verify the output of the functions; they do not involve system calls, registers or the scratch area. The part that rewrites the arguments of system calls (section 3.7 and section 3.10) still has to wait for a device.

### 3.2 Start-up and exit codes

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| X-01 | Device | Run `hue-init` without a command | It prints `Usage: hue-init <command> [args...]` on standard error and exits with code 1 | `runtime/hue_init.c:264–267` | Device | No: needs a device and a signature |
| X-02 | Device | `hue-init /no/such/file` | Standard error contains `hue-init: execvp` followed by the reason; exit code 127 | `runtime/hue_init.c:280–282` | Device | No: needs a device and a signature |
| X-03 | Device; another tracer that can trace `hue-init` | Run `hue-init /bin/sh -c true` under that tracer | Standard error contains `hue-init: TRACEME` followed by the reason; exit code 126 | `runtime/hue_init.c:274–277` | Device | No: needs a device and a signature; whether a usable tracer exists on the device is not verified |
| X-04 | Device | `hue-init /bin/sh -c 'exit 7'` | Exit code 7 | `runtime/hue_init.c:307–308`, `365` | Device | No: needs a device and a signature |
| X-05 | Device | `hue-init /bin/sh -c 'exit 255'` | Exit code 255 | Same | Device | No: needs a device and a signature |
| X-06 | Device | `hue-init /bin/sh -c 'kill -TERM $$'` | Exit code 143, that is 128 plus 15 | `runtime/hue_init.c:312–313` | Device | No: needs a device and a signature |
| X-07 | Device | `hue-init /bin/sh -c 'kill -KILL $$'` | Exit code 137, that is 128 plus 9 | Same | Device | No: needs a device and a signature |
| X-08 | Device | `hue-init /bin/sh -c '(sleep 30; exit 9) & exit 5'`, and time it | Exit code 5; `hue-init` returns without waiting for the background `sleep`. The exit code is that of the first child | `runtime/hue_init.c:307–308` | Device | No: needs a device and a signature |
| X-09 | Device; the image has `bin/sh` | `hue-init /bin/sh -c 'echo ok'` | Prints `ok`. Derived from the code, the `sh` that runs is the one in the image: the entry stop of this `execve` is intercepted as well, and the path is rewritten to `$IMAGE/bin/sh` | `runtime/hue_init.c:241`, `297`; `runtime/hue_path.c:178–180` | Device | No: needs a device and a signature |
| X-10 | Device; `ls` exists only in `usr/bin` of the image | `hue-init ls`, with `PATH` set to `/bin:/usr/bin` | Derived from the code, the `ls` that runs is the one in the image: `/bin/ls` and `/usr/bin/ls`, which `execvp` tries in turn, are rewritten to `$IMAGE/bin/ls` and `$IMAGE/usr/bin/ls` at their entry stops | `runtime/hue_init.c:280`, `241` | Device | No: needs a device and a signature |
| X-11 | Device; a program exists only in `/system/bin` of the device | Put `/system/bin` into `PATH` and run `hue-init <program>` | Not verified. According to the image specification, a traced process fails to execute a program that comes with the system (`docs/image-spec.md:10`) | `runtime/hue_path.c:193–205` | Device | No: needs a device and a signature |
| X-12 | Device; all four variables set as in section 3.1, then `HUE_JOB_HOME` changed to 4096 bytes; neither `$JOB_TMP/started` nor the physical `/tmp/started` exists | 1. `hue-init /bin/sh -c 'echo started > /tmp/started'`, then look at the exit code, standard output, standard error and the `started` file at these two locations. 2. Change `HUE_JOB_HOME` to 4085 bytes and do it again | Both times: exit code 1; standard error has exactly one line, `[hue] HUE_JOB_HOME is too long, not started`; standard output is empty; the `started` file exists at neither location, that is, the traced program was not started (PB-24; F-13 in section 9). In 1 the value itself does not fit (`runtime/hue_path.c:38–46`); in 2 the value fits but the upper directory `/.hue-upper` does not (`runtime/hue_path.c:48–55`; E-30). The device step of section 3.15 of the fix plan describes 1. This part before `fork` was checked on the local machine on x86_64 (section 4.4); that is not representative of the target platform | `runtime/hue_path.c:38–55`; `runtime/hue_init.c:268` | Device | No: needs a device and a signed `hue-init` |
| X-13 | Device; all four variables set as in section 3.1; neither `$JOB_TMP/started` nor the physical `/tmp/started` exists | Each time change only one of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` to 4096 bytes and run `hue-init /bin/sh -c 'echo started > /tmp/started'`; once for each of the three variables | All three times: exit code 1; standard error has exactly one line naming the variable that did not fit this time, for example `[hue] HUE_IMAGE_ROOT is too long, not started`; standard output is empty; the `started` file exists at neither location (PB-24; F-13). The device step of section 3.15 of the fix plan asks for `HUE_IMAGE_ROOT` to be checked once; here all three variables are checked. The local check is in section 4.4 | Same as X-12 | Device | No: needs a device and a signed `hue-init` |
| X-14 | Device; the image has `bin/sh` | 1. `HUE_JOB_HOME` set to 4084 bytes and the other three variables set as in section 3.1; run `hue-init /bin/sh -c 'echo ok'`. 2. All four variables at their upper limits: `HUE_JOB_HOME` 4084 bytes and the other three 4095 bytes each; run `hue-init /no/such/file` | 1. Prints `ok`, exit code 0, and standard error has no `is too long, not started` line: `HUE_JOB_HOME` together with the upper directory just fits, and `hue-init` starts as usual. 2. Exit code 127, standard error contains `hue-init: execvp` (as in X-02) and no `is too long, not started` line: `hue-init` goes on to `fork` and `execvp` as usual and does not refuse to start because a configuration value does not fit. The command in 2 is not `/bin/sh` because, derived from the code, with `HUE_IMAGE_ROOT` at 4095 bytes `$IMAGE` plus any path does not fit into `PATH_MAX` bytes, so `/bin/sh` is not rewritten (E-18) and the result depends on whether the device has a physical `/bin/sh` (section 8); `/no/such/file` is not rewritten either, and standard error has one more line, `[hue] path too long, not rewritten`. The local check is in section 4.4 | Same as X-12 | Device | No: needs a device and a signed `hue-init` |
| X-15 | Device; all four variables set as in section 3.1, then `HUE_IMAGE_ROOT` and `HUE_HOME_REAL` both changed to 4096 bytes; neither `$JOB_TMP/started` nor the physical `/tmp/started` exists | `hue-init /bin/sh -c 'echo started > /tmp/started'` | Exit code 1; standard error has exactly two lines, `[hue] HUE_IMAGE_ROOT is too long, not started` and then `[hue] HUE_HOME_REAL is too long, not started`: one line for each variable that does not fit, in the order of the table at `runtime/hue_path.c:27–32`; standard output is empty; the `started` file exists at neither location (PB-24; F-13). The local check is in section 4.4 | Same as X-12 | Device | No: needs a device and a signed `hue-init` |
| X-16 | Device; the image has `bin/sh`; all four variables set as in section 3.1; `$JOB_TMP/started` does not exist | After X-12, X-13 and X-15, run the same command once more: `hue-init /bin/sh -c 'echo started > /tmp/started'` | Exit code 0; standard error has no `is too long, not started` line; derived from the code, `$JOB_TMP/started` is created with the content `started` (rule 6, T-10). Normal values are not affected; the file was absent in X-12, X-13 and X-15 because the traced program was not started | `runtime/hue_path.c:40`, `48–55`; `runtime/hue_init.c:268–270` | Device | No: needs a device and a signed `hue-init` |

### 3.3 Every rule of `translate_path`

The cases in this group share their preconditions: all four variables set (unless stated otherwise). They share their steps: call `translate_path` with the path in the "input" column and look at the return value and the output; a return value of 1 means the path was rewritten, 0 means it was left alone. The files used by rule 2 (T-04 to T-06) are created in the temporary directory while the tests run and deleted afterwards. Before the rules are matched, `translate_path` removes `.` components from the path, merges consecutive slashes into one and removes a `..` that directly follows the root (`runtime/hue_path.c:124–128`); E-16 and E-17 in section 3.4 test exactly this step.

| ID | Preconditions | Steps (input) | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| T-01 | Rule 1 | `relative/file` | Returns 0, output unchanged | `runtime/hue_path.c:122` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-02 | Rule 1 | The empty string | Returns 0, output empty | `runtime/hue_path.c:122` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-03 | Rule 2; the path exists neither in the upper directory nor in the image | `$HOME_REAL/usr/local/bin/neither` | Returns 1, output `$JOB_HOME/.hue-upper/usr/local/bin/neither` | `runtime/hue_path.c:136–149` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-04 | Rule 2; the image has `usr/local/bin/lo-only` | `$HOME_REAL/usr/local/bin/lo-only` | Returns 1, output `$IMAGE/usr/local/bin/lo-only` | `runtime/hue_path.c:144–146` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-05 | Rule 2; the upper directory has `usr/local/bin/up-only` | `$HOME_REAL/usr/local/bin/up-only` | Returns 1, output `$JOB_HOME/.hue-upper/usr/local/bin/up-only` | `runtime/hue_path.c:139–140` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-06 | Rule 2; both the upper directory and the image have `usr/local/bin/both` | `$HOME_REAL/usr/local/bin/both` | Returns 1, output the path in the upper directory: the upper directory wins | `runtime/hue_path.c:140–146` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-07 | Rule 3 | `$HOME_REAL/.hue/img1/x` | Returns 1, output `$IMAGE/img1/x` | `runtime/hue_path.c:151–153` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-08 | Rule 4 | `$HOME_REAL/.config/app/cfg` | Returns 0, output unchanged | `runtime/hue_path.c:154–158` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-09 | Rule 5 | `/root/.bashrc` | Returns 1, output `$JOB_HOME/.bashrc` | `runtime/hue_path.c:162–164` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-10 | Rule 6 | `/tmp/run1/out.txt` | Returns 1, output `$JOB_TMP/run1/out.txt` | `runtime/hue_path.c:167–169` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-11 | Rule 7 | `$IMAGE/bin/sh` | Returns 0, output unchanged | `runtime/hue_path.c:171–177` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-12 | Rule 8 | `/bin/sh` | Returns 1, output `$IMAGE/bin/sh` | `runtime/hue_path.c:178–180` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-13 | Rule 8 | `/usr/bin/env` | Returns 1, output `$IMAGE/usr/bin/env` | `runtime/hue_path.c:181–183` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-14 | Rule 8 | `/usr/local/bin/clang` | Returns 1, output `$IMAGE/usr/local/bin/clang` | `runtime/hue_path.c:184–187` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-15 | Rule 9 | Each of the 15 whitelisted directories (`runtime/hue_path.c:193–198`), once by itself and once with a path below it | All 30 inputs return 0 with the output unchanged | `runtime/hue_path.c:193–205` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-16 | Rule 10 | `/var/log/app.log` | Returns 1, output `$IMAGE/var/log/app.log` | `runtime/hue_path.c:208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| T-17 | Rule 11; none of the four set | `/var/log/app.log` | Returns 0, output unchanged | `runtime/hue_path.c:212–214` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |

### 3.4 Boundary cases

The steps are the same as in section 3.3. Where the preconditions do not mention the four variables, all four are set.

| ID | Preconditions | Steps (input) | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| E-01 | All four set | Exactly the prefix: `/root`, `/tmp`, `/bin`, `/usr/bin` | All return 1; the outputs are `$JOB_HOME`, `$JOB_TMP`, `$IMAGE/bin` and `$IMAGE/usr/bin` | `runtime/hue_path.c:162`, `167`, `178`, `181` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-02 | All four set | Exactly the prefix: `$IMAGE`, `/proc`, `/etc` | All return 0, output unchanged | `runtime/hue_path.c:174`, `201` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-03 | All four set; the path exists in neither layer | Exactly the prefix: `$HOME_REAL/usr/local`, `$HOME_REAL/.hue` | Both return 1; the outputs are `$JOB_HOME/.hue-upper/usr/local` and `$IMAGE` | `runtime/hue_path.c:136–153` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-04 | All four set | `$HOME_REAL` itself | Returns 0, output unchanged | `runtime/hue_path.c:134–158` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-05 | All four set | `/usr/local`, without the trailing slash | Returns 1, output `$IMAGE/usr/local`. It does not satisfy rule 8 (rule 8 requires the path to start with `/usr/local/`); the result comes from rule 10, and the output is the same | `runtime/hue_path.c:184`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-06 | All four set | `/rootx` | Returns 1, output `$IMAGE/rootx`: it does not go to `$JOB_HOME` | `runtime/hue_path.c:162`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-07 | All four set | `/binx`, `/usr/binx`, `/tmpx` | All return 1; the outputs are `$IMAGE/binx`, `$IMAGE/usr/binx` and `$IMAGE/tmpx` | `runtime/hue_path.c:167`, `178`, `181`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-08 | None of the four set | `/bin/sh`, `/usr/bin/env`, `/usr/local/bin/clang` | All return 0, output unchanged: rule 8 does not apply | `runtime/hue_path.c:171` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-09 | None of the four set | `/var/log/app.log`, `/` | Both return 0, output unchanged: rule 10 does not apply | `runtime/hue_path.c:208`, `212–214` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-10 | None of the four set | `/root/.bashrc`, `/tmp/x` | Both return 1; the outputs are `/tmp/hue-job-home/.bashrc` and `/tmp/hue-job-tmp/x`: rules 5 and 6 still apply, with the default values | `runtime/hue_path.c:29–31`, `37`, `162–169` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-11 | `HUE_IMAGE_ROOT` set to the empty string, the other three set | `/bin/sh`, `/var/log/app.log` | Both return 0, output unchanged: the same as with `HUE_IMAGE_ROOT` unset | `runtime/hue_path.c:28`, `37`, `171` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-12 | None of the four set | `$HOME_REAL/.hue/img1/x` | Returns 0, output unchanged: without an image, rule 3 does not apply and the path is handled by rule 4 (PB-18). Before batch 1 of the fix plan it was translated to `/img1/x`, a physical path at the top of the file system (F-05 in section 9) | `runtime/hue_path.c:151`, `154–158` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-13 | None of the four set | `$HOME_REAL/usr/local/bin/neither` | Returns 1, output `/tmp/hue-job-home/.hue-upper/usr/local/bin/neither`: without an image, rule 2 still goes to the upper directory and no longer checks whether the physical `/usr/local/…` contains the path (PB-18), so nothing is required of the computer that runs the tests | `runtime/hue_path.c:48–55`, `136–149` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-14 | All four set | `/` | Returns 1, output `$IMAGE/`, with the trailing slash | `runtime/hue_path.c:207–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-15 | All four set | `/root/../etc/passwd` | Returns 1, output `$JOB_HOME/../etc/passwd`: a `..` that directly follows the root is removed, other `..` components are not normalized and are left for the kernel to resolve as a physical path. How the other `..` components are to be handled is the subject of section 4.1 of `docs/fix-plan.md` | `runtime/hue_path.c:87–117`, `162–164` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-16 | All four set | `/bin/../x`, `/./root/.x`, `/x/../root/.x`, `/../root/.x` | All return 1; the outputs are `$IMAGE/bin/../x`, `$JOB_HOME/.x`, `$IMAGE/x/../root/.x` and `$JOB_HOME/.x`: before the rules are matched, `.` components and a `..` that directly follows the root are removed, and the other `..` components are kept as they are (PB-07, first step). `/./root/.x` and `/../root/.x` both become `/root/.x` first and are translated by rule 5; the `..` in `/bin/../x` and `/x/../root/.x` does not follow the root, is kept, and the paths are translated by rule 8 and rule 10 | `runtime/hue_path.c:124–128`, `162–164`, `178–180`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-17 | All four set | `//bin/sh`, `/bin//sh`, `/bin//sh/` | All return 1; the outputs are `$IMAGE/bin/sh`, `$IMAGE/bin/sh` and `$IMAGE/bin/sh/`: before the rules are matched, consecutive slashes are merged into one, and a trailing slash is kept (PB-07, first step) | `runtime/hue_path.c:87–117`, `178–180` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-18 | All four set | 1. A path of 4090 characters: `/` followed by 4089 `a`. 2. The rule that translates the remaining paths below `$IMAGE` (rule 10): the longest path that just fits, that is `$IMAGE` plus the path comes to 4095 characters; and the path one byte longer. 3. The rule that translates `$HOME_REAL/usr/local/…` into the upper directory (rule 2): an input whose path in the upper directory is exactly 4095 characters; and an input one byte longer | 1. Returns 0, output unchanged (still 4090 characters), and standard error has 1 line `[hue] path too long, not rewritten`. 2. When it just fits, returns 1 with the output `$IMAGE` followed by the path, and standard error has no such line; one byte longer, returns 0 with the output unchanged, and standard error has 1 line. 3. Likewise: when it just fits, returns 1 with the output of the upper directory and no such line; one byte longer, returns 0 with the output unchanged and 1 line. When the translated path does not fit into the buffer, it is not truncated but treated as not rewritten, and one line is logged (PB-12); before batch 1 of the fix plan the output was truncated to 4095 characters (F-06 in section 9) | `runtime/hue_path.c:63–81`, `138–148`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-19 | All four set | `$IMAGE` followed directly by `x`, then `/y` | Returns 1, output `$IMAGE` followed by the path: rule 7 requires the end of the string or `/` after `$IMAGE`, so this input does not count as starting with `$IMAGE`, and rule 10 rewrites it (PB-17) | `runtime/hue_path.c:174`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-20 | All four set | `$HOME_REAL` followed directly by `X` | Returns 1, output `$IMAGE` followed by the path: the end of the string or `/` is required after `$HOME_REAL`, so this input does not count as lying under `$HOME_REAL`, rules 2, 3 and 4 leave it alone, and rule 10 rewrites it in the end (PB-17) | `runtime/hue_path.c:134`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-21 | All four set | `$HOME_REAL/usr/localx`; `$HOME_REAL/.hue` followed directly by `x`; `$HOME_REAL/.hue-img/x` | All return 0, output unchanged: rules 2 and 3 require the end of the string or `/` after the prefix, which these three inputs do not satisfy, so they fall to rule 4 (PB-17) | `runtime/hue_path.c:136`, `151`, `154–158` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-22 | All four set | `/procx`, `/libx`, `/usr/libx`, `/usr/lib64x` | All return 1, output `$IMAGE` followed by the path: rule 9 requires the end of the string or `/` after the prefix, so these four inputs are not whitelisted | `runtime/hue_path.c:201`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-23 | All four set | `/usr`, `/usr/share/x` | Both return 1, output `$IMAGE` followed by the path: `/usr` itself is not whitelisted | `runtime/hue_path.c:193–198`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-24 | `HUE_IMAGE_ROOT` placed under `/tmp`, the other three set | `$IMAGE/bin/sh` | Returns 1; the output is `$JOB_TMP` followed by `$IMAGE` without the leading `/tmp`, then `/bin/sh`: rule 6 is checked before rule 7. Do not place the image root directory used for tests under `/tmp` or `/root` | `runtime/hue_path.c:167`, `174` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-25 | `HUE_JOB_HOME` and `HUE_IMAGE_ROOT` end with a slash | `/root/x`, `/bin/sh` | The outputs contain two consecutive slashes: `$JOB_HOME//x`, `$IMAGE//bin/sh` | `runtime/hue_path.c:163`, `179` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-26 | `HUE_HOME_REAL` set to a value other than the default | `$HOME_REAL/a`; `$HOME_REAL` followed directly by `x` | The first input returns 0 with the output unchanged; the second returns 1 with the output `$IMAGE` followed by the path (the same as E-20, PB-17) | `runtime/hue_path.c:134`, `154–158`, `208–210` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-27 | None of the four set | Read the configuration | The default values of `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL` are `/tmp/hue-job-home`, `/tmp/hue-job-tmp` and `/storage/Users/currentUser`; the upper directory is `/tmp/hue-job-home/.hue-upper` | `runtime/hue_path.c:29–31`, `37`, `48–55` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-28 | Each time only one of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` is set; the other three variables are not set | Set this variable to a value of 4095 bytes (`/j/` followed by `a`s) and call `load_config`; once for each of the three variables | All three calls return 0, the value read in is the value that was set, and standard error has no line that names the variable. The value together with its terminating null character just fits into `PATH_MAX` (4096) bytes, and the result of reading it in is the same as before the change (PB-24). The limit of `HUE_JOB_HOME` is 4084 bytes; see E-30 | `runtime/hue_path.c:38–40` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-29 | Each time only one of the four variables is set; the other three are not set | Set this variable to a value of 4096 bytes (`/j/` followed by `a`s) and call `load_config`; once for each of the four variables | All four calls return a non-zero value (1 in fact), and standard error has 1 line naming the variable each time: `[hue] <variable> is too long, not started`. A value that together with its terminating null character does not fit into `PATH_MAX` bytes is not read in. Before the change the first 4095 bytes were read in, nothing was printed, and the program went on with a different path (PB-24; F-13 in section 9). `hue-init` checks this return value before `fork` and, when it is not 0, exits with code 1 without starting the traced program; this step has only a syntax check and has not been checked on a device (section 8) | `runtime/hue_path.c:38–46`; `runtime/hue_init.c:268` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| E-30 | Each time only `HUE_JOB_HOME` is set; the other three variables are not set | Set it to a value of 4084, 4085 and 4095 bytes in turn (`/j/` followed by `a`s) and call `load_config` once each time | With 4084 bytes it returns 0, the value read in is the value that was set, the upper directory is that value plus `/.hue-upper`, and standard error has no line that names `HUE_JOB_HOME`; with 4085 or 4095 bytes it returns a non-zero value (1 in fact), and standard error has the 1 line `[hue] HUE_JOB_HOME is too long, not started`. `HUE_JOB_HOME` followed by `/.hue-upper` has to fit into `PATH_MAX` bytes as well, so its limit is 4084 bytes, 11 bytes less than that of the other three variables. Before the change a value of 4085 to 4095 bytes was read in as usual, the end of the upper directory was cut off, and nothing was printed (PB-24; F-13 in section 9). The exit code of `hue-init` is the same as in E-29 | `runtime/hue_path.c:48–55` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |

### 3.5 Cases that are not rewritten

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| N-01 | All four set | Input `./x`, `../x`, `relative/file` | All return 0, output unchanged | `runtime/hue_path.c:122`; `runtime/hue_init.c:151` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| N-02 | All four set | Input the 15 whitelisted directories themselves and paths below them | All return 0, output unchanged (same as T-15) | `runtime/hue_path.c:193–205` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| N-03 | All four set | Input `$IMAGE`, `$IMAGE/`, `$IMAGE/bin/sh` | All return 0, output unchanged | `runtime/hue_path.c:174–177` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| N-04 | Device | `hue-init /bin/sh -c 'cd /root && echo hi > ./rel.txt && cat ./rel.txt'` | Prints `hi`: relative paths are not rewritten and are resolved against the physical current directory (here `$JOB_HOME`) | `runtime/hue_init.c:151` | Device | No: needs a device and a signature |
| N-05 | Device | `hue-init /bin/sh -c 'cat /etc/hostname'` | The file read is `/etc/hostname` on the device: whitelisted directories are passed through | `runtime/hue_path.c:193–205` | Device | No: needs a device and a signature |
| N-06 | Device; `$IMAGE/opt/from-image.txt` exists | `hue-init /bin/sh -c "cat $IMAGE/opt/from-image.txt"` | The file read is the one in the image: paths under `$IMAGE` are not rewritten | `runtime/hue_path.c:174–177` | Device | No: needs a device and a signature |

### 3.6 Reverse translation for `getcwd`

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| G-01 | All four set | Call `reverse_translate` with `$JOB_HOME/proj` and `$JOB_HOME` | Both return 1; the outputs are `/root/proj` and `/root` | `runtime/hue_path.c:220–221` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-02 | All four set | `$JOB_TMP/run1`, `$JOB_TMP` | Both return 1; the outputs are `/tmp/run1` and `/tmp` | `runtime/hue_path.c:223–224` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-03 | All four set | `$IMAGE/storage/Users/currentUser/proj`, `$IMAGE/storage/Users/currentUser` | Both return 1; the outputs are `/storage/Users/currentUser/proj` and `/storage/Users/currentUser`: the reverse translation no longer has a separate rule for `$IMAGE/storage/Users/currentUser`; such paths are handled by the rule for paths starting with `$IMAGE`, which removes `$IMAGE` (PB-16) | `runtime/hue_path.c:228–231` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-04 | All four set | `$IMAGE/usr/bin` | Returns 1, output `/usr/bin` | `runtime/hue_path.c:228–231` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-05 | All four set | `$IMAGE` itself | Returns 1, output `/`: when nothing is left after `$IMAGE` is removed, the output is `/` (PB-15; see G-15) | `runtime/hue_path.c:228–231` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-06 | All four set | `$JOB_HOME` followed directly by `x`, then `/y`; `$IMAGE` followed directly by `x`, then `/y` | Both return 0, output unchanged: the reverse translation requires the end of the string or `/` after the prefix | `runtime/hue_path.c:220`, `228` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-07 | All four set | `/other/path`, `/proc/self` | Both return 0, output unchanged | `runtime/hue_path.c:232` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-08 | None of the four set | `/storage/Users/currentUser/proj`, `/storage/Users/currentUser` | Both return 0, output unchanged: without an image, the rule for paths starting with `$IMAGE` does not apply, which agrees with rule 4 of `translate_path` (PB-16). Before batch 1 of the fix plan the outputs were `/proj` and the empty string (F-02 in section 9) | `runtime/hue_path.c:219`, `228–232` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-09 | All four set | `$JOB_HOME/.hue-upper/usr/local/bin/x` | Returns 1, output `/root/.hue-upper/usr/local/bin/x` | `runtime/hue_path.c:220–221` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-10 | None of the four set | `/storage/Users/currentUser/usr/local/x` | Returns 0, output unchanged (same reason as G-08, PB-16) | `runtime/hue_path.c:219`, `228–232` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| G-11 | Device | `hue-init /bin/sh -c 'cd /root && /bin/pwd'` | Prints `/root`: the path of `chdir` is rewritten to `$JOB_HOME`, and the result of `getcwd` is translated back | `runtime/hue_init.c:236`, `249`, `334–335` | Device | No: needs a device and a signature |
| G-12 | Device | `hue-init /bin/sh -c 'cd /tmp && /bin/pwd'` | Prints `/tmp` | Same | Device | No: needs a device and a signature |
| G-13 | Device | `hue-init /bin/sh -c 'cd /bin && /bin/pwd'` | Prints `/bin` | Same | Device | No: needs a device and a signature |
| G-14 | Device | `hue-init /bin/sh -c 'cd /storage && /bin/pwd'` | Prints `/storage`: it is under none of the prefixes, so the physical path is kept | `runtime/hue_path.c:232` | Device | No: needs a device and a signature |
| G-15 | Device | `hue-init /bin/sh -c 'cd / && /bin/pwd'` | Derived from the code, it prints `/`: `/` is translated to `$IMAGE/`, the current directory recorded by the kernel is `$IMAGE`, the reverse translation removes it and nothing is left, so the output is `/` (G-05, PB-15). Before batch 1 of the fix plan the output was the empty string (F-01 in section 9). The document says "`/` itself is translated to `$IMAGE`" (`docs/how-it-works.md:93`) | `runtime/hue_path.c:208–210`, `228–231`; `runtime/hue_init.c:223–226` | Device | No: needs a device and a signature |
| G-16 | Device; helper program (`syscall getcwd`) | The helper program enters `$JOB_HOME` and calls getcwd with a buffer of length 1 | The call fails with `errno` set to `ERANGE`, as it would without `hue-init`: a return value of the system call that is not greater than 0 is not handled | `runtime/hue_init.c:220` | Device | No: needs a helper program, a device and a signature |
| G-17 | Device; helper program (`syscall getcwd`) | The helper program issues the raw getcwd system call in `$JOB_HOME/proj` | The return value of the system call is 11, that is the length of `/root/proj` plus 1 | `runtime/hue_init.c:224–227` | Device | No: needs a helper program, a device and a signature |
| G-18 | An aarch64 environment that has `hue-init`; `HUE_JOB_HOME` is a real directory whose name is shorter than `/root` (or `HUE_JOB_TMP` is shorter than `/tmp`); helper program (`syscall getcwd`) | The helper program calls getcwd in that directory with a buffer that is just large enough for the physical path | The buffer still contains the physical path and the return value of the system call is unchanged: the new path is not written back when, including the terminating null character, it is longer than the returned length. With the default values (`/tmp/hue-job-home` and `/tmp/hue-job-tmp`) the new path is always as long as or shorter than the physical path, so this branch cannot be reached; the two paths PolarisTerm passes are paths under the job directory (`src/main/hue.ts:763–764`), whose lengths were not checked one by one. A directory with a name shorter than `/root` can only exist at the top of the file system; according to the image specification `hue-init` is a process without privileges (`docs/image-spec.md:12`), and whether such a directory can be created on the device is not verified | `runtime/hue_init.c:225` | The local machine with a cross toolchain, or an aarch64 environment with root | No: needs the toolchain or the environment; the more practical way is in section 5.1 |
| G-19 | Device; the image has `usr/local`, the upper directory does not | `hue-init /bin/sh -c 'cd $HOME_REAL/usr/local && /bin/pwd'` | Derived from the code, it prints `/usr/local`, not the original path: physically this directory is `$IMAGE/usr/local`, and the reverse translation handles it as such. Whether this is a defect is for development to decide | `runtime/hue_path.c:140–146`, `228–231` | Device | No: needs a device and a signature |
| G-20 | Device; the upper directory also has `usr/local` | Same as G-19 | Derived from the code, it prints `/root/.hue-upper/usr/local` (see G-09) | `runtime/hue_path.c:140`, `220–221` | Device | No: needs a device and a signature |

### 3.7 Which argument of which system calls is rewritten

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| Y-01 | Device | `hue-init /bin/sh -c 'ls /bin'` | The listing is the content of `bin/` in the image, not the one of the device's system | `runtime/hue_init.c:240`; `runtime/hue_path.c:178–180` | Device | No: needs a device and a signature |
| Y-02 | Device | `hue-init /bin/sh -c 'ls'` | Derived from the code, the shell finds the `ls` of the image in `/bin` and `/usr/bin` with calls such as `newfstatat`, `faccessat` and `statx`, then runs it with `execve` | `runtime/hue_init.c:241`, `247–250` | Device | No: needs a device and a signature |
| Y-03 | Device; `$JOB_TMP/a` exists | `hue-init /bin/sh -c 'mv /tmp/a /tmp/b'`, then look at `$JOB_TMP` and at the physical `/tmp` on the device | Derived from the code, `renameat` rewrites only the old path: the old path is `$JOB_TMP/a`, the new path is still `/tmp/b`. Where the file ends up depends on whether the physical `/tmp` on the device can be written; not verified. This agrees with the description at `docs/how-it-works.md:53` | `runtime/hue_init.c:246` | Device | No: needs a device and a signature |
| Y-04 | Device | `hue-init /bin/sh -c 'ln -s /bin/sh /tmp/link'` | Derived from the code, no argument is rewritten: the 2nd argument of `symlinkat` is a directory descriptor, so no path can be read from it; the path of the link itself is the 3rd argument and is not rewritten. The link is created at the physical `/tmp/link`; whether that succeeds is not verified (`docs/how-it-works.md:52`) | `runtime/hue_init.c:245`, `253`, `144–150` | Device | No: needs a device and a signature |
| Y-05 | Device | `rm /tmp/a`, `mkdir /tmp/d`, `rmdir /tmp/d`, `test -e /bin/sh`, `ls -l /bin/sh`, and `readlink /bin/sh` when `/bin/sh` is a symbolic link | The paths of `unlinkat`, `mkdirat`, `faccessat`, `newfstatat`, `statx` and `readlinkat` are all rewritten, and the operations land in the image or the job directory | `runtime/hue_init.c:243–250` | Device | No: needs a device and a signature |
| Y-06 | Device; `/tmp/f` exists | `hue-init /bin/sh -c 'chmod 600 /tmp/f'` | Derived from the code, the path is not rewritten: `fchmodat` is not in the table of handled system calls, so `chmod` acts on the physical `/tmp/f`. Other system calls that take a path and are not in the table (`utimensat`, `statfs`, `mknod`, for example) are not rewritten either. How much the tools in an image rely on these calls is not verified | `runtime/hue_init.c:238–252` | Device | No: needs a device and a signature |
| Y-07 | Device; the image has `truncate` | `truncate -s 0 /tmp/f` | The path is not rewritten: the number of `truncate` (45) is defined, but no rewriting is attached to it (`docs/how-it-works.md:60`) | `runtime/hue_init.c:88`, `251` | Device | No: needs a device and a signature |
| Y-08 | Device; the image has `opt/` | `hue-init /bin/sh -c 'cd /opt && ls'` | The path of `chdir` is rewritten to `$IMAGE/opt`, and the listing is the content of `opt/` in the image | `runtime/hue_init.c:249`; `runtime/hue_path.c:208–210` | Device | No: needs a device and a signature |

### 3.8 Signals and stops

The handling is in the table at `docs/how-it-works.md:71–76`; the code is at `runtime/hue_init.c:319–359`.

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| S-01 | Device | `hue-init /bin/sh -c 'ls /bin'` | A system call stop (`SIGTRAP` plus `0x80`) leads to rewriting only on entry; on return nothing is done except for `getcwd`: the result of Y-01 holds and the program runs normally | `runtime/hue_init.c:323–348` | Device | No: needs a device and a signature |
| S-02 | Device | Same; the shell has to `fork` and then `execve` | Exit code 0; the shell is not killed by `SIGTRAP`: the stops for events such as executing a new program, `fork`, `clone` and exit are discarded and not forwarded | `runtime/hue_init.c:349–353` | Device | No: needs a device and a signature |
| S-03 | Device; helper program (`sigtrap`) | The helper program sends itself `SIGTRAP`, then prints a line and exits normally | Derived from the code, it prints the line and exits with code 0: breakpoint traps are discarded as well | `runtime/hue_init.c:349–353` | Device | No: needs a helper program, a device and a signature |
| S-04 | Device | `hue-init /bin/sh -c 'kill -STOP $$; echo after'` | Derived from the code, it prints `after` and exits with code 0: `SIGSTOP` is discarded and the program is not stopped. `SIGTSTP`, `SIGTTIN` and `SIGTTOU` are handled the same way. This means a traced program cannot be stopped with these signals | `runtime/hue_init.c:354–356` | Device | No: needs a device and a signature |
| S-05 | Device | `hue-init /bin/sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo done'` | Derived from the code, it prints `caught` and then `done`: other signals are forwarded to the traced program | `runtime/hue_init.c:357–359` | Device | No: needs a device and a signature |
| S-06 | Device | While `hue-init /bin/sh -c 'sleep 60'` runs, send `SIGTERM` to the traced process from another terminal | The exit code of `hue-init` is 143 | `runtime/hue_init.c:312–313`, `357–359` | Device | No: needs a device and a signature |
| S-07 | Device | `hue-init /bin/sh -c 'kill -INT $$'` | Exit code 130, that is 128 plus 2 | Same | Device | No: needs a device and a signature |

### 3.9 Child processes

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| C-01 | Device | `hue-init /bin/sh -c 'ls /bin'` | `ls` is a child created with `fork`, and its path calls are rewritten as well: the result of Y-01 holds | `runtime/hue_init.c:292` | Device | No: needs a device and a signature |
| C-02 | Device | `hue-init /bin/sh -c 'sh -c "ls /bin"'` | The grandchild is traced as well; the result is the same as Y-01 | `runtime/hue_init.c:292` | Device | No: needs a device and a signature |
| C-03 | Device; helper program (`thread`) | The helper program creates a thread and calls `newfstatat` with `/bin/sh` in that thread | Derived from the code, the path call in the thread is rewritten as well: processes created with `clone` are traced automatically | `runtime/hue_init.c:293` | Device | No: needs a helper program, a device and a signature |
| C-04 | Device | `hue-init /bin/sh -c 'sleep 300 & exit 0'`; after it returns, check with `ps` | Exit code 0 and an immediate return; the `sleep` process no longer exists: the traced processes are killed when `hue-init` exits | `runtime/hue_init.c:295`, `307–308` | Device | No: needs a device and a signature |
| C-05 | Device | `hue-init /bin/sh -c 'sleep 5 & wait'` | It exits after about 5 seconds with code 0: when other traced processes exit, `hue-init` keeps looping until the first child exits | `runtime/hue_init.c:307–310` | Device | No: needs a device and a signature |
| C-06 | Device; a helper program (`fork-getcwd`) that creates more than 65 processes at the same time, each of which calls getcwd | Run it and check every result | Not verified. Derived from the code, the table that records the getcwd buffers has at most 64 entries (`HUE_MAX_PIDS`); getcwd of the 65th process is not translated back and returns the physical path | `runtime/hue_init.c:172`, `201–206` | Device | No: needs a helper program, a device and a signature |
| C-07 | Device; a helper program (`vfork-fstat`, `spawn`) that creates a child with `vfork` or `posix_spawn` | The child calls `newfstatat` with `/bin/sh` | Not verified: `PTRACE_O_TRACEVFORK` is not among the trace options, so whether such a child is traced automatically depends on the kernel | `runtime/hue_init.c:289–295` | Device | No: needs a helper program, a device and a signature |

### 3.10 Scratch area

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| W-01 | Device; the helper program (`thread`) issues a system call in a thread that has less than 64 KiB of mapped memory below its stack pointer | In that thread, call `newfstatat` with the absolute path `/bin/sh` | Derived from the code, the system call runs with the original path `/bin/sh`: when the scratch area (stack pointer minus 64 KiB) cannot be written, the original path is kept | `runtime/hue_init.c:118–137`, `156–157` | Device | No: needs a helper program, a device and a signature |
| W-02 | Same as W-01, with `HUE_TRACE_DEBUG` set | Same as W-01 | Standard error contains a line that starts with `[hue] scratch poke failed` | `runtime/hue_init.c:129–131` | Device | No: needs a helper program, a device and a signature |
| W-03 | Device; helper program (`syscall newfstatat`) | The helper program calls `newfstatat` with `/bin/sh` in its main thread | The system call sees `$IMAGE/bin/sh`: the argument register points to the new path in the scratch area, and the original string was not overwritten | `runtime/hue_init.c:156–168` | Device | No: needs a helper program, a device and a signature |

### 3.11 The log of `HUE_TRACE_DEBUG`

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| D-01 | Device | Run `hue-init /bin/sh -c 'ls /bin'` without `HUE_TRACE_DEBUG` | Standard error contains no line that starts with `[hue]` | `runtime/hue_path.c:58–59` | Device | No: needs a device and a signature |
| D-02 | Device | Run `hue-init /bin/sh -c 'ls /bin'` with `HUE_TRACE_DEBUG=1` | Derived from the code, standard error contains in this order `[hue] TRACEME ok`, `[hue] child <pid> initial stop sig=19` (19 is the number of `SIGSTOP`), several lines of `[hue] pid=<pid> sc-path <original path> → <new path>` (for example `/bin/ls` to `$IMAGE/bin/ls`), and finally `[hue] done, exit=0` | `runtime/hue_init.c:278`, `287`, `159`, `364` | Device | No: needs a device and a signature |
| D-03 | Any values for the four variables | Set `HUE_TRACE_DEBUG` to the empty string, to `0` and to `1` in turn, then unset it, reading the configuration each time | With the empty string, with `0` and unset, the log is turned off; with `1` it is turned on. Only a value other than the empty string and `0` turns on the log (PB-20) | `runtime/hue_path.c:57–59` | `scripts/test_host.sh` (`tests/test_hue_path.c`) | Yes |
| D-04 | Device | Run `hue-init /bin/sh -c 'cd /root && /bin/pwd'` with `HUE_TRACE_DEBUG=1` | Standard error contains the line `[hue] pid=<pid> getcwd rev /root` | `runtime/hue_init.c:230` | Device | No: needs a device and a signature |
| D-05 | Device | With `HUE_TRACE_DEBUG=1`, redirect standard output and standard error to two separate files | The log appears only in the file for standard error | `runtime/hue_init.c:130`, `159`, `166`, `230`, `278`, `287`, `364` | Device | No: needs a device and a signature |

### 3.12 The build script

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| B-01 | Local machine | `bash -n scripts/build.sh` | Exit code 0, no output | `scripts/build.sh:1`; `.github/workflows/ci.yml:20` | Local machine | Yes |
| B-02 | Local machine | `bash scripts/build.sh --help`, `bash scripts/build.sh -h` | Exit code 0, three lines of usage on standard output | `scripts/build.sh:60` | Local machine | Yes |
| B-03 | Local machine | `bash scripts/build.sh --no-such-option` | Usage on standard error, then the last line `错误：未知参数：--no-such-option`; exit code 2 | `scripts/build.sh:61` | Local machine | Yes |
| B-04 | Local machine | `bash scripts/build.sh --check --sign` | Usage and `错误：只接受一个参数`, exit code 2; DevEco Studio is not looked for and nothing is signed | `scripts/build.sh:54` | Local machine | Yes |
| B-05 | Local machine without DevEco Studio | `bash scripts/build.sh`, `bash scripts/build.sh --check` | Standard error is `错误：找不到 DevEco Studio；用环境变量 DEVECO_HOME 指到它的安装目录`, exit code 4; no `dist/` directory is created | `scripts/build.sh:76` | Local machine | Yes |
| B-06 | Local machine without DevEco Studio | `bash scripts/build.sh --sign` | Derived from the code, the same as B-05 with exit code 4: the script looks for DevEco Studio before it checks the signing environment variables, so it neither compiles nor signs. This command was not run for this document | `scripts/build.sh:76`, `270` | Local machine | Yes, not run |
| B-07 | Build machine | `scripts/build.sh` | Exit code 0; `dist/hue-init`, `dist/libhueshim.so` and `dist/SHA256SUMS` are created; the output contains `核对通过` and `产物在 dist/` | `scripts/build.sh:275–298` | Build machine | No: needs a computer with DevEco Studio |
| B-08 | Build machine; the outputs exist | `scripts/build.sh --check` | Exit code 0; several `ok` lines for each output (architecture, type, shared libraries needed, exported dynamic symbols, plus the symbol table for `hue-init`), then `核对通过` | `scripts/build.sh:125–188` | Build machine | No: needs a computer with DevEco Studio |
| B-09 | Build machine; there is no `dist/` directory | `scripts/build.sh --check` | `不符合 hue-init 不存在`, `不符合 libhueshim.so 不存在`, then the last line `核对不通过`; exit code 1 | `scripts/build.sh:128`, `186`, `264` | Build machine | No: needs a computer with DevEco Studio |
| B-10 | Build machine; an x86-64 ELF file is copied to `dist/hue-init` | `scripts/build.sh --check` | One line `不符合 hue-init 的架构：预期 … 实际 …`; exit code 1 | `scripts/build.sh:131–135` | Build machine | No: needs a computer with DevEco Studio |
| B-11 | Build machine; the outputs exist | Run `sha256sum -c SHA256SUMS` inside `dist/` | Every file is `OK`, exit code 0 | `docs/build.md:32` | Build machine | No: needs a computer with DevEco Studio |
| B-12 | Build machine | Run `scripts/build.sh` twice in a row and compare the two `dist/SHA256SUMS` files | Not verified. The document only says that the SHA-256 depends on the DevEco Studio in use (`docs/build.md:114`); it does not say whether two builds on the same computer give the same result | `docs/build.md:114` | Build machine | No: needs a computer with DevEco Studio |
| B-13 | Build machine | `scripts/build.sh --sign`, without the certificate environment variables | Exit code 0; `dist/hue-init.signed` is created; the output contains `签名已核对：self-sign`; `dist/SHA256SUMS` has three lines | `scripts/build.sh:243–257`; `docs/build.md:62`, `72` | Build machine | No: needs a computer with DevEco Studio |
| B-14 | Build machine | Set only one of the three certificate environment variables (to any value that does not point to a real file) and run `--sign` | `证书签名要同时给出 …；不退回自签`, exit code 5; the script stops before compiling and `dist/` is unchanged | `scripts/build.sh:223–225`; `docs/build.md:94` | Build machine | No: needs a computer with DevEco Studio |
| B-15 | Build machine | Set all three certificate environment variables, with the first two pointing to files that do not exist | Exit code 5 | `scripts/build.sh:227–228` | Build machine | No: needs a computer with DevEco Studio |
| B-16 | Build machine; a certificate chain file, a keystore file and a key alias are available | `scripts/build.sh --sign` | Exit code 0; the output contains `签名已核对：certificate` | `scripts/build.sh:236–257`; `docs/build.md:73`, `96` | Build machine | No: needs the signing material (section 7.3) |
| B-17 | Build machine; `--sign` has been run before | Run `scripts/build.sh` again without arguments | The output contains a line that starts with `注意：dist/hue-init.signed 是以前运行 --sign 留下的`; `dist/SHA256SUMS` has two lines | `scripts/build.sh:299–306` | Build machine | No: needs a computer with DevEco Studio |
| B-18 | Build machine; the certificate and the keystore are protected with passwords | Run `--sign` and look at the output | In the last three lines of the signing tool's output, the passwords are replaced by `***` | `scripts/build.sh:248–251`; `docs/build.md:97` | Build machine | No: needs the signing material (section 7.3) |

### 3.13 The pre-commit scan script

| ID | Preconditions | Steps | Expected result | Basis | Where | Can run now |
|---|---|---|---|---|---|---|
| P-01 | Local machine | `python3 scripts/scan_before_commit.py --all` | `命中 0 处`, exit code 0 | `scripts/scan_before_commit.py:385–386` | Local machine | Yes |
| P-02 | Local machine | `python3 scripts/scan_before_commit_test.py` | `Ran 13 tests`, `OK`, exit code 0 | `scripts/scan_before_commit_test.py` (13 `test_` methods) | Local machine | Yes |
| P-03 | Local machine; only the two versions of this document are staged | `python3 scripts/scan_before_commit.py` | `扫描范围：暂存区里的 2 个文件`, `命中 0 处`, exit code 0 | `scripts/scan_before_commit.py:367–373`, `385–386` | Local machine | Yes |
| P-04 | Local machine; nothing is staged | `python3 scripts/scan_before_commit.py` | `暂存区里没有要提交的文件`, exit code 0 | `scripts/scan_before_commit.py:368–371` | Local machine | Yes |
| P-05 | Local machine; a file containing an internal-address pattern is staged (written the way the examples in the test file are written) | `python3 scripts/scan_before_commit.py` | The output states the number of hits, exit code 1 | `scripts/scan_before_commit.py:13`, `386`; `scripts/scan_before_commit_test.py:188–197` | Local machine | Yes |
| P-06 | Local machine; the working tree has files that are neither tracked nor ignored | `python3 scripts/scan_before_commit.py --worktree` | These files are scanned as well; with `--all` they are not in the scope | `scripts/scan_before_commit.py:8–9`, `247–252`; `scripts/scan_before_commit_test.py:234–249` | Local machine | Yes |

## 4. Host-side checks: the shim `libhueshim.so`, and `hue-init` before `fork`

### 4.1 Commands and results

Run on the local machine (section 1.3) on 2026-12-29:

| Command | Exit code | Result |
|---|---|---|
| `gcc -fsyntax-only runtime/hue_shim.c` | 0 | One warning: at `runtime/hue_shim.c:325` a null pointer is passed to an argument declared as not nullable (the 2nd argument of `stat`, `-Wnonnull`) |
| `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c` | 0 | Two warnings: at `runtime/hue_shim.c:323` the parameter `mode` is not used (`-Wunused-parameter`); at `runtime/hue_shim.c:325` the same warning as above |
| `gcc -fsyntax-only -D__MUSL__ runtime/hue_shim.c` | 0 | Same as the first command: the source file does not use `__MUSL__`; only `scripts/build.sh:276` passes this definition |
| `gcc -O2 -fPIC -shared -o libhueshim.so runtime/hue_shim.c -ldl` (the output is written outside the repository and deleted after the check) | 0 | It links into an x86-64 shared library. `nm -D --defined-only` lists exactly the 26 shim function names as defined symbols, the same names as the list at `scripts/build.sh:110–111`; the shared library it needs is `libc.so.6`. It does not meet what `scripts/build.sh --check` expects (the symbols `_init` and `_fini`, and `libc.so`; `scripts/build.sh:152`, `171–177`), so the checks of `--check` cannot be applied as they are to an output of the host's gcc |
| `gcc -fsyntax-only -I tests/stub runtime/hue_init.c` | 0 | No output. `-I tests/stub` makes the compiler use `tests/stub/asm/ptrace.h` instead of the aarch64 `asm/ptrace.h`; the stub header only defines `struct user_pt_regs` (`tests/stub/asm/ptrace.h:11–16`). This is the syntax check done by `scripts/test_host.sh` (`scripts/test_host.sh:73–78`); it only shows that the syntax is fine |
| `gcc -fsyntax-only runtime/hue_init.c` | 1 | Does not pass: a warning at line 142 first, then 5 errors at lines 163, 164, 216, 255 and 338, all because the x86_64 headers have no `struct user_pt_regs`. This is caused by the different architecture, not by an error in the code; whether it passes with an aarch64 compiler was not checked for this document |

### 4.2 What the two warnings mean

- Line 323: `access` does not use its parameter `mode`. This is the documented behaviour: `access` only tells whether the path exists and does not look at `mode` (`docs/how-it-works.md:184`). The warning does not affect the behaviour.
- Line 325: when `faccessat` receives an absolute path it runs `stat(p, 0)`, passing a null pointer as the buffer of `stat`. Derived from the code, this call does not succeed, and `faccessat` returns -1 whether the path exists or not; this does not agree with the description at `docs/how-it-works.md:185` (the path is handed to `stat` to find out whether it exists). The actual result on the target platform was not verified. Whether this is a defect is for development to decide.

### 4.3 Limits of this kind of check

- The headers on the host are glibc's; the target is musl. A syntax check only shows that the source file passes the glibc headers; it does not show that it passes the musl headers, and even less that it behaves the same after linking.
- Differences seen for this document: the warning at line 325 comes from the attribute declaration of `stat` in the glibc headers; whether the musl headers carry the same declaration was not checked, so whether this warning appears with the target toolchain is not verified either. The host output needs `libc.so.6`, the target output `libc.so`. The defined dynamic symbols of the host's gcc output do not include `_init` and `_fini`. `scripts/build.sh` uses clang with `--target=aarch64-linux-ohos` and `-D__MUSL__ -O2 -fPIC -shared -ldl` (`scripts/build.sh:200`, `276`), which differs from gcc.
- Not checked for this document; only compiling with the SDK and running on a device can check them: the size and fields of `struct dirent` with the musl headers (the shim fills in this structure itself in `readdir`, `runtime/hue_shim.c:383–392`); the behaviour of `dlsym(RTLD_NEXT, …)` with the target's dynamic linker; calls inside glibc that bypass the shim (for example, `fopen` does not necessarily go through the shim's `open` when it opens a file internally).
- Linking at `-O2` adds one warning: the `snprintf` at `runtime/hue_shim.c:99` may truncate its output (`-Wformat-truncation`); with `-Wall -Wextra` added there are 24 warnings in total, which were not examined one by one.
- `scripts/test_host.sh` compiles `runtime/hue_path.c` and `tests/test_hue_path.c` with `-O2 -Wall -Wextra` (`scripts/test_host.sh:66`); there is no warning now, and nothing is written to standard error (run on 2026-12-30 at commit d5b05ed, section 1.3). Compiling `runtime/hue_path.c` used to produce one warning of the same kind: the `snprintf` in `load_config` that builds the upper directory might truncate its output (`-Wformat-truncation`). Since PB-24 this place checks the length first and then copies with `memcpy` (`runtime/hue_path.c:48–55`), and the warning is gone. The syntax check of `runtime/hue_init.c` does not turn on `-Wall`. `scripts/build.sh` does not turn on `-Wall` when it compiles either (`scripts/build.sh:275–276`), so the real build does not report these warnings.
- `-fsyntax-only` does not produce any file.
- PolarisTerm does not load the shim when it runs a task (`src/main/hue.ts:756–761`, `docs/known-limitations.zh-CN.md:54`), so the checks of the shim have lower priority than those of `hue-init`. Whether to do functional tests of the shim is the subject of section 7.4.

### 4.4 The behaviour of `hue-init` before `fork`

This item checks `runtime/hue_init.c:268`: when `load_config` returns a non-zero value, `hue-init` exits with code 1 and does not start the traced program (PB-24). The unit tests only reach the level of `load_config` (E-28 to E-30), and this line had only a syntax check before. The method is to link `runtime/hue_init.c` and `runtime/hue_path.c` into one program, with the stub header standing in for the aarch64 `asm/ptrace.h`, and to run it.

It covers only the part before `fork`; it is not representative of the target platform and does not replace a compile with the target toolchain. The tracing part after `fork` does not work on x86_64: derived from the code, the system call numbers in `runtime/hue_init.c` (`runtime/hue_init.c:79–93`) and the register structure are those of aarch64, so the system calls made on x86_64 are not recognised. In the local runs (the last two rows of the table below), with `HUE_TRACE_DEBUG=1` standard error held only three lines of log, there was no log of a rewritten path, and the traced program created the file at the path it was given. The behaviour on the device is the subject of X-12 to X-16 in section 3.2 and has not been checked.

Run on the local machine (section 1.3) on 2026-12-30, in a separate working tree at commit c7d3553; the compiled program and the file created while running were put in a temporary directory outside the working tree and deleted after the check:

| Command | Exit code | Result |
|---|---|---|
| `gcc -O2 -Wall -Wextra -I tests/stub runtime/hue_init.c runtime/hue_path.c -o <temporary directory>/hue-init` | 0 | Links into an x86-64 executable. One warning: the variable `event` at `runtime/hue_init.c:320` is not used (`-Wunused-variable`); the syntax check of `scripts/test_host.sh` does not turn on `-Wall` (section 4.3), so it does not show there |
| `HUE_JOB_HOME` set to 4096 bytes, run `hue-init /bin/sh -c 'echo started > <temporary directory>/started'`; then again with `HUE_JOB_HOME` set to 4085 bytes | 1, 1 | Both times standard error has exactly one line, `[hue] HUE_JOB_HOME is too long, not started`; standard output is empty and the `started` file does not exist |
| Each time only one of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` set to 4096 bytes, same command; once for each of the three variables | 1, 1, 1 | Standard error has exactly one line each time, naming `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` respectively; standard output is empty and the `started` file does not exist |
| `HUE_IMAGE_ROOT` and `HUE_HOME_REAL` both set to 4096 bytes, same command | 1 | Standard error has exactly two lines, naming `HUE_IMAGE_ROOT` and then `HUE_HOME_REAL`; the `started` file does not exist |
| `HUE_JOB_HOME` set to 4084 bytes and the other three variables to 4095 bytes each, `HUE_TRACE_DEBUG=1`, run `hue-init /bin/sh -c 'echo started > <temporary directory>/started'` | 0 | Standard error is, in order, `[hue] TRACEME ok`, `[hue] child <pid> initial stop sig=19` and `[hue] done, exit=0`, with no `is too long, not started` line: with the values at their upper limits `hue-init` does not refuse to start and goes on to `fork` and run the traced program. What happens after `fork` is not representative of the device (see the start of this subsection) |
| None of the four variables set, `HUE_TRACE_DEBUG=1`, run `hue-init /bin/sh -c 'echo hi'` | 0 | One line `hi` on standard output; standard error is the same three lines of log (with a different pid) and no `is too long, not started` line |

The values are `/j/` followed by `a`, with the total length stated in bytes (as in E-28 to E-30).

## 5. Suggestions for test tooling

### 5.1 What needs a change to the program first

Decided by the project manager and development.

1. (Implemented) Move `translate_path`, `reverse_translate` and the code that reads the configuration into a separate compilation unit `runtime/hue_path.c` and a header file `runtime/hue_path.h`, so that `runtime/hue_init.c` keeps only the ptrace part; the unit tests `tests/test_hue_path.c` and the script that runs them, `scripts/test_host.sh`, were added at the same time, and the compile command of `scripts/build.sh` includes the new source file as well (`scripts/build.sh:275`). The 61 cases of sections 3.3–3.6 and D-03 in section 3.11 can therefore run automatically on the local machine, without a fixture that is not in the repository.
2. For the branches "the new path does not fit into the buffer" (`runtime/hue_init.c:225`) and "the scratch area cannot be written" (`runtime/hue_init.c:156–157`), either split out a small function that can be called on its own, or add a switch used only for tests. On a device these two branches are hard to reach now (G-18, W-01). `rewrite_path_arg` at `runtime/hue_init.c:140–169` likewise has only a syntax check and no unit tests: the handling of a path that is too long, where it is not rewritten and one line is logged (E-18 only tests the `translate_path` layer).
3. The source of the helper program for the tests is written, in `tests/helper/hue-test-helper.c`, and compiles on the local machine; compiling it with the SDK and signing it wait for the build machine (section 7.1). It can issue specified system calls, run in a thread with a very small stack, create threads and many child processes, and create children with `vfork` and `posix_spawn`; the comment at the top of the file lists the case each subcommand serves, and running it with `--list` prints the same list. Local build: `gcc -Wall -Wextra -std=c11 -pthread -o hue-test-helper tests/helper/hue-test-helper.c`. S-03, C-03, C-06, C-07, G-16 to G-18, W-01 to W-03, and the new device cases in sections 3.5, 3.8, 3.10, 3.11 and 3.14 of the fix plan (`docs/fix-plan.md`) all need it.
4. The list of symbols that `scripts/build.sh --check` expects (`scripts/build.sh:110–111`) and the function definitions in `runtime/hue_shim.c` are kept in step by hand. A check could be added that counts the function definitions in the source file and compares. Checked for this document: both sides have 26 entries with the same names (section 4.1).

### 5.2 What needs tools to be downloaded first

Whether downloads are allowed is decided by the project owner (section 7.2).

1. DevEco Studio with the OpenHarmony SDK: the official environment for compiling, checking and signing. The computer on which this document was written does not have it.
2. An aarch64 cross toolchain and qemu-user: with them, the local machine can check whether `runtime/hue_init.c` compiles for aarch64, and `hue-init` can be tried in qemu-user. They are not the official build environment, and their results do not replace the outputs of DevEco Studio; whether qemu-user can support the ptrace features `hue-init` uses is not verified.
3. A static checker for shell scripts (ShellCheck, for example): to check `scripts/build.sh`. Not required.

### 5.3 What needs a device and signing material

Decided by the project owner (section 7.3).

1. A HarmonyOS computer on which a PolarisTerm build with debugging features can be installed, or on which files can be placed in the app's directory.
2. Signing material: a signature for `hue-init` (a self-signature or a certificate); the user certificate for signing the helper program and every executable file in the image (`docs/image-spec.md:105–113`).
3. A minimal test image laid out as the image specification requires, with at least `bin/sh`, `bin/ls` and a few more, together with its SHA-256 list.
4. Someone to operate the device and record the results: who that is has to be decided.

## 6. Suggestions for continuous integration

### 6.1 Checks for `ci.yml`: five implemented, one not added

None of them needs the OpenHarmony SDK; they use tools that come with `ubuntu-latest` or the Python that `ci.yml` already sets up. Items 1 to 5 were added to `ci.yml` in commit 93c1182 (merge commit f8836a8); item 6 was not added.

1. (Implemented) `bash scripts/test_host.sh`: the host-side unit tests (`tests/test_hue_path.c`, 61 cases with 192 inputs) and the syntax check of `runtime/hue_init.c` (section 1.1); it only needs gcc. Continuous integration runs it now (`.github/workflows/ci.yml:28`).
2. (Implemented) `python scripts/scan_before_commit_test.py`: the 13 tests of the scan script. Continuous integration runs it now (`.github/workflows/ci.yml:27`).
3. (Implemented) `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`: a syntax check of the shim with `-Wall -Wextra`; the warnings are only reported and do not fail the step (`.github/workflows/ci.yml:29–31`). Whether to make them fatal is decided after the two warnings in section 4.2 have been dealt with.
4. (Implemented) Checks of the exit codes of `scripts/build.sh`: `bash scripts/build.sh -h` should end with 0 (`.github/workflows/ci.yml:23`); `bash scripts/build.sh --no-such-option` should end with 2 (`.github/workflows/ci.yml:24`); `bash scripts/build.sh --check` should end with 4 on the hosted runner (`.github/workflows/ci.yml:25`; it has no DevEco Studio, `scripts/build.sh:76`). When the exit code is not the expected one, that step fails.
5. (Implemented) A check that the documents come in pairs: `scripts/check_doc_pairs.py` checks that every `.zh-CN.md` file under `docs/` has a file of the same name without the suffix, that the two have the same number of section headings and the same sequence of levels, and that the same holds for the four top-level pairs README, CONTRIBUTING, CODE_OF_CONDUCT and SECURITY (`.github/workflows/ci.yml:32`).
6. (Not added) `git diff --check`: checks for whitespace errors. It was not added to `ci.yml`: in the working tree that continuous integration checks out, `git diff --check` without a commit range checks nothing; to add it, the checkout has to fetch enough history and the command has to be run on a commit range.

### 6.2 Checks that have to wait for a decision

1. Compiling with the SDK of DevEco Studio and running `scripts/build.sh --check` in continuous integration: either the SDK is downloaded on the hosted runner (its licence, size and whether the download location is stable were not verified), or a self-hosted runner with the SDK is used. This waits for the decisions in section 7.1 and section 7.2.
2. A compile check of `runtime/hue_init.c` with an aarch64 cross toolchain: waits for the decision on whether downloads are allowed (section 7.2). The syntax check in `scripts/test_host.sh` uses a stand-in header and only shows that the syntax is fine.
3. (Implemented) The host-side tests in continuous integration: they have been added to `ci.yml` (items 1 to 3 of section 6.1). Continuous integration now checks all three source files under `runtime/` (`hue_path.c` is compiled and run with the unit tests; `hue_init.c` and `hue_shim.c` only get a syntax check); it still does not compile, and the behaviour of the tracing part is still not checked automatically (section 1.2).
4. `--sign` does not belong on a hosted runner shared by many people: while the signing tool runs, other processes of the same user on the same computer can see the passwords in the process list (`scripts/build.sh:25–26`). Signing is done only on the designated build machine.
5. Tests on a device cannot go into continuous integration. The description of a pull request can be required to state on which device what was run; `.github/PULL_REQUEST_TEMPLATE.md` already has a "How it was tested" section.

## 7. Matters that need a decision or coordination

### 7.1 Which computer does the build and the signing

Decided by the project owner; coordinated by the dispatcher.

- Background: `scripts/build.sh` accepts only the OpenHarmony SDK that comes with DevEco Studio (`scripts/build.sh:67–76`). The computer on which this document was written is an x86_64 Ubuntu machine without it, so `scripts/build.sh` and `--check` both end with exit code 4 (section 1.3). Continuous integration does not compile either (`.github/workflows/ci.yml:17–19`). The script was not run on a computer with DevEco Studio while this document was written, and this document has no run of it to quote.
- Options:
  - A. Designate a Windows computer with DevEco Studio to do the build, the checks and the signing, and hand the outputs together with `dist/SHA256SUMS` to testing.
  - B. Install DevEco Studio on the Ubuntu machine used now. Whether it has a Linux version was not verified; whether the signing material is also kept on this machine has to be decided separately.
  - C. Install the SDK on the continuous integration runner and build automatically on every commit, without signing.
- Recommendation: A. The signing material is kept only on that computer (`docs/build.md:97` asks for signing to be done on one's own development machine). A and C can be adopted together.
- Impact of leaving it undecided: without outputs, none of the cases in section 3 that run on a device can start; the success path of `scripts/build.sh` and the checks of `--check` have not been verified by anyone.

### 7.2 Whether downloading a cross toolchain is allowed

Decided by the project owner.

- Background: the local machine has only gcc. With an aarch64 cross toolchain installed, the local machine can check whether `runtime/hue_init.c` compiles for aarch64, and `hue-init` can be tried in qemu-user. Today `runtime/hue_init.c` can be syntax-checked on the local machine with a stand-in header (section 4.1) and linked with it into an x86-64 program to check its behaviour before `fork` (section 4.4), but it cannot be compiled for aarch64, and the tracing part after `fork` cannot be checked on the local machine either; continuous integration does not compile either.
- Options:
  - A. No downloads. Compile problems in `runtime/hue_init.c` are found only once a computer with DevEco Studio is used.
  - B. Allow installing the aarch64 toolchain and qemu-user that come with the distribution, on the continuous integration runner or on the local machine. They target glibc, not the target platform, and are used only to find compile errors and to try running the program roughly.
  - C. Look for an aarch64 toolchain that targets musl. It is closer to the target, but its source has to be reviewed separately.
- Recommendation: B, as a low-cost smoke check, with the result marked as not being the official build.
- Impact of leaving it undecided: compile errors that appear only with the aarch64 or musl headers cannot be found by any check today, and continuous integration only syntax-checks `runtime/hue_init.c` with the stub header and does not compile it.

### 7.3 How the device and the signing material are arranged

Decided by the project owner.

- Background: tests on the device need a signed `hue-init` (`docs/build.md:62–66`), an image laid out as the image specification requires, and helper programs written for the tests; every executable file in the image has to be signed with the user certificate (`docs/image-spec.md:105–113`). Whether a self-signed `hue-init` can run on the device is not stated by the documents (`docs/build.md:98`: the script does not check this); not verified.
- Options:
  - A. Designate a test device and a person who keeps the signing material and signs the programs used for testing on the build machine.
  - B. Use only a self-signed `hue-init` and first find out whether it can run on the device. Without a signature the helper programs cannot be used, so the cases S-03, C-03, C-06, C-07, G-16, G-17 and W-01 to W-03 cannot be done.
  - C. Move the tests on the device to the integration stage with PolarisTerm as a whole, done by the people responsible for PolarisTerm.
- Recommendation: first take the first step of B and find out whether a self-signed `hue-init` can run on the device; then proceed with A.
- Impact of leaving it undecided: the path translation of `hue-init` today has only the unit tests on the local machine (at the level of the functions), and the core behaviour of `hue-init` — exit codes, signals and child processes — exists only as documents and conclusions derived from the code, without any record of having been run on a device; none of the cases marked "needs a device and a signature" in section 3 can start.

### 7.4 Whether to do functional tests of the shim

Decided by the project manager.

- Background: PolarisTerm does not load the shim when it runs a task (`src/main/hue.ts:756–761`, `docs/known-limitations.zh-CN.md:54`). Today the shim has only the host-side syntax check of sections 4.1 to 4.3.
- Options:
  - A. No functional tests; keep only the syntax check and state in the documents that the shim has not been verified by running it.
  - B. Compile the shim with gcc on the local machine and test it on glibc with `LD_PRELOAD`. No download is needed; but the results do not carry over to musl, which has to be stated separately.
  - C. Wait for a device and signing material and do it on the device.
- Recommendation: A; arrange B or C when PolarisTerm uses the shim again. The problem at line 325 in section 4.2 is handed to development.
- Impact of leaving it undecided: it does not affect the tests of `hue-init`; the testing effort does not know whether to invest in the shim.

### 7.5 Splitting off the pure functions for unit tests: implemented

This item used to be for the project manager and development to decide; it has now been implemented. The number is kept, and the original question and its outcome are recorded here.

- The original background: `translate_path`, `reverse_translate` and the code that reads the configuration were in `runtime/hue_init.c` together with the ptrace part, which cannot be compiled on the local machine, so the cases of sections 3.3–3.6 could only be checked with a fixture that was not in the repository.
- What was implemented: the three parts were moved into `runtime/hue_path.c` and `runtime/hue_path.h`, and `runtime/hue_init.c` keeps only the ptrace part, without a change of behaviour; the unit tests `tests/test_hue_path.c` (61 cases with 192 inputs) are run on the local machine by `scripts/test_host.sh`, and all of them pass (section 1.3). After the split, the seven fixes of batch 1 of the fix plan changed the expected results of some cases, and PB-24 added E-28 to E-30 and the device cases X-12 to X-16; this document has been updated to the current code (section 3 and section 9).
- What follows: `scripts/test_host.sh` has been added to continuous integration (item 1 of section 6.1). The compile check of `runtime/hue_init.c` and automatic tests of the tracing part are still not done: the former waits for the decisions in section 7.1 and section 7.2, the latter for a device (section 7.3).

## 8. What was not verified

- The whole behaviour of `hue-init` on HarmonyOS: whether `PTRACE_TRACEME` succeeds in an app process, whether the kernel of the device supports `PTRACE_GET_SYSCALL_INFO`, whether automatically traced child processes inherit `PTRACE_O_EXITKILL`, and whether a child created with `vfork` is traced automatically. For the cases in section 3 whose location is the device, the expected results are derived from the code and the documents.
- The effect of batch 1 of the fix plan on a device: `getcwd` returning `/` after `cd /` (G-15), and not rewriting a path that is too long while logging one line, have not been run on a device. In `runtime/hue_init.c`, the handling of paths that are too long when the path is read from the traced process and the argument is rewritten (`runtime/hue_init.c:140–169`) has only a syntax check and no tests.
- The effect of PB-24 on a device: when the value of one of the four variables does not fit, `hue-init` prints one line on standard error, exits with code 1 and does not start the traced program (`runtime/hue_init.c:268`; X-12 to X-16). On the local machine the return value of `load_config` and the line on standard error were checked with the unit tests (E-28 to E-30), and the part before `fork` was checked with an x86-64 `hue-init`: the lines printed, exit code 1 and the traced program not being started (section 4.4); the latter result is not representative of the target platform. None of this has been run on a device.
- Whether a self-signed `hue-init` can run on the device (`docs/build.md:98`).
- Whether the device has a physical `/bin/sh` and `/usr/bin`, and what `execvp` actually finds on the device when `hue-init` runs a command.
- Whether the physical `/tmp` on the device can be written (this affects the results of Y-03 and Y-04).
- Whether qemu-user can run the ptrace features `hue-init` depends on.
- Whether an aarch64 cross toolchain (targeting glibc or musl) can compile `runtime/hue_init.c`; whether DevEco Studio has a Linux version.
- All the results of `scripts/build.sh` on the build machine: the output when it succeeds, the results of each check of `--check`, self-signing and certificate signing with `--sign`, and whether two builds on the same computer give the same SHA-256. `scripts/build.sh` now compiles `runtime/hue_init.c` and `runtime/hue_path.c` together (`scripts/build.sh:275`); this command has not been run on a build machine yet.
- The actual result on the target platform of the problem at line 325 in section 4.2; the behaviour of the shim on musl.
- Which system calls the tools in an image actually issue (this affects the judgement in Y-02 and Y-06).
- The results of the scan script with Python 3.12, which continuous integration uses (the local machine has 3.14.4).
- The results of `scripts/test_host.sh` and of the other commands in `.github/workflows/ci.yml` on the `ubuntu-latest` used by continuous integration (the local machine runs Ubuntu 26.04.1 with gcc 15.2.0; the ten commands were run one by one on the local machine on 2026-12-29, with `python3` in place of `python`, and all ended with exit code 0).
- The helper program `tests/helper/hue-test-helper.c` has only been compiled on the local machine with gcc (x86_64, no warnings); compiling it for aarch64 with the SDK, signing it and running it on the device have not been done.
- The path translation table in section 4 of `docs/image-spec.md` and the rules in `runtime/hue_path.c` are not quite the same (for example `/etc`: the specification says pass through or image, the code passes through; other paths: the specification says pass through, the code translates them to the image root directory). The test cases in section 3.3 follow the code; whether the two documents should be brought in line is for the maintainers to decide.

## 9. Current behaviour seen while checking

The following is current behaviour that was seen while checking the test cases and that does not quite agree with the documents or is unexpected. They are not necessarily defects; whether to change them is for development and the project manager to decide. The test plan states the expected results according to the current code and lists them here; when something is changed, the related cases have to change with it. F-01, F-02, F-03, F-05, F-06, F-10 and part of F-04 have since been changed in batch 1 of the fix plan, and F-13 has been changed in PB-24 (section 3.15 of the fix plan); for these entries the column "What happens" first states the behaviour seen before the change and then the behaviour now; the numbers F-01 to F-12 are kept so that `docs/fix-plan.md` can refer to them, and the other entries are still current behaviour.

| ID | What happens | Basis | Related cases |
|---|---|---|---|
| F-01 | Changed (PB-15). After `cd /`, a call to getcwd used to return the empty string; now the output is `/` when nothing is left after `$IMAGE` is removed | `runtime/hue_path.c:228–231` | G-05, G-15 |
| F-02 | Changed (PB-16). When `HUE_IMAGE_ROOT` was not set, the reverse translation for `getcwd` removed the prefix from physical paths under the real HOME, while the forward translation left them alone, so the two were not inverse; the separate rule for `$IMAGE/storage/Users/currentUser` has been removed, such paths are handled by the rule for paths starting with `$IMAGE`, and without an image they are left unchanged | `runtime/hue_path.c:226–231` | G-03, G-08, G-10 |
| F-03 | Changed (PB-17). Rules 2, 3 and 7 used to compare only the prefix and not look at the character after it; now the checks for a path starting with `$HOME_REAL`, `$HOME_REAL/usr/local`, `$HOME_REAL/.hue` or `$IMAGE` all require the end of the string or `/` after the prefix | `runtime/hue_path.c:134`, `136`, `151`, `174` | E-19, E-20, E-21, E-26 |
| F-04 | Partly changed (PB-07, first step). `.` and `..` in a path used not to be normalized at all; now, before the rules are matched, `.` components are removed, consecutive slashes are merged and a `..` that directly follows the root is removed, while the other `..` components are still kept as they are, so an input such as `/root/../…` still contains `..` after translation | `runtime/hue_path.c:87–117`, `162–164` | E-15, E-16, E-17 |
| F-05 | Changed (PB-18). When `HUE_IMAGE_ROOT` was not set, `$HOME_REAL/.hue/…` used to be translated to a physical path at the top of the file system; now this rule does not apply and the path is left unchanged | `runtime/hue_path.c:151`, `154–158` | E-12 |
| F-06 | Changed (PB-12). When the prefix plus the path exceeded `PATH_MAX`, the output used to be truncated without a report; now a translated path that does not fit into the buffer is not truncated but treated as not rewritten, and one line is printed on standard error. When no terminating null is found within `PATH_MAX` for a path read by the tracing part, the path is likewise not rewritten and one line is printed | `runtime/hue_path.c:71–81`; `runtime/hue_init.c:115`, `144–149` | E-18 |
| F-07 | `renameat` rewrites only the old path, and `symlinkat` rewrites no argument | `runtime/hue_init.c:245–246` | Y-03, Y-04 |
| F-08 | System calls that take a path and are not in the table of handled calls (`fchmodat`, `utimensat`, for example) are not rewritten | `runtime/hue_init.c:238–252` | Y-06 |
| F-09 | `SIGSTOP`, `SIGTSTP`, `SIGTTIN` and `SIGTTOU` are discarded, so a traced program cannot be stopped with these signals | `runtime/hue_init.c:354–356` | S-04 |
| F-10 | Changed (PB-20). Setting `HUE_TRACE_DEBUG` to the empty string or to `0` used to turn on the log as well; now only a value other than the empty string and `0` turns it on | `runtime/hue_path.c:57–59` | D-03 |
| F-11 | The branch "the new path does not fit into the buffer" cannot be reached with the default values | `runtime/hue_init.c:225` | G-18 |
| F-12 | `faccessat` of the shim passes a null pointer to `stat` | `runtime/hue_shim.c:325` | Section 4.2 |
| F-13 | Changed (PB-24). When the configuration was read, a value of `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` or `HUE_HOME_REAL` that together with its terminating null character did not fit into `PATH_MAX` bytes used to be read in as its first 4095 bytes only, and when `HUE_JOB_HOME` was longer than 4084 bytes the end of the upper directory was cut off. Neither case printed anything, and the program went on with a different path. Now, when a value does not fit, `load_config` prints one line on standard error that names the variable and returns 1, and `hue-init` exits with code 1 before `fork` without starting the traced program; when the values fit, the result of reading them in is the same as before | `runtime/hue_path.c:38–55`; `runtime/hue_init.c:268` | E-28, E-29, E-30 |
