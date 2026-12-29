# Architecture of the HUE runtime (current state)

[English](architecture.md) | [简体中文](architecture.zh-CN.md)

This document describes what ohpcd-hue is today: what it consists of, how it runs, what it agrees on with the PolarisTerm terminal, where its documents and its code disagree, its known limits, and how it could evolve. It comes from a read-only review: nothing was built and nothing was run on a device. Versions used as the basis: commit `8ee8462` of this repository (version 0.1.0; the first review was based on `5b07126`, since then the path translation part was split into `runtime/hue_path.c` and the seven fixes of batch 1 of the fix plan were merged, and the line numbers and the truth tables of section 3 of this document were updated to `8ee8462`; after fix 3.15 of the fix plan (PB-24) was carried out, the line numbers of `runtime/hue_path.c` were matched again against commit `d5b05ed`, and sections 2.1, 2.4 and 2.6 and section 7.2, item 14 describe the behaviour it brought); `.github/workflows/ci.yml` was changed after that, and its line numbers refer to `3bc8be7` (after the fifth wave was merged); commit `7559a50` of the local copy of PolarisTerm (written below as `polaristerm/…`); the decision records of the company-wide architecture repository. Review date: 2026-12-29. Line numbers refer to these commits. The things that were not verified are collected in section 10.

## 1. What it is, and what it is not

**What it is.** ohpcd-hue is the runtime repository of HUE (Harmony Usermode Engine). It contains two parts (`README.zh-CN.md:5-12`):

| Part | Artifact | What it does | Basis |
|---|---|---|---|
| Path-translation tracer | `hue-init`, an executable | Starts a program as `hue-init <command> [args...]`, traces it and its child processes with ptrace, and rewrites path arguments when a system call is entered | `runtime/hue_init.c:1-13` |
| Shim | `libhueshim.so`, a shared library | Interposes 26 libc functions in the `LD_PRELOAD` way | `runtime/hue_shim.c:1-4`, `docs/how-it-works.zh-CN.md:175-185` |

`runtime/` holds three C source files and one header file: `hue_init.c` is the ptrace tracing part; `hue_path.c` and `hue_path.h` are the path translation part (reading the configuration, `translate_path`, `reverse_translate`), which is linked into `hue-init` together with `hue_init.c`; `hue_shim.c` is the shim.

Besides these, the repository holds the build, check and signing script `scripts/build.sh`, the pre-commit scanner `scripts/scan_before_commit.py`, the host-side test entry point `scripts/test_host.sh` with its cases in `tests/test_hue_path.c` (section 7.2, item 13), and three documents (build, how it works, image specification) (`README.zh-CN.md:30-45`).

**Where it sits in PolarisTerm.** Pulling, importing and building images, job management and the user interface all live in the main process of PolarisTerm, in `polaristerm/src/main/hue.ts` (1,578 lines). This repository provides only the two runtime files, which PolarisTerm takes "by version plus SHA-256" (`polaristerm/deps/hue.json:1-27`; the decision records of the company-wide architecture repository).

**What it is not.**

- Not the management part of a container engine: the image registry, building, the job list and resource monitoring are not in this repository (`polaristerm/src/main/hue.ts:1-12`, `polaristerm/src/preload/index.ts:128-147`).
- Not a command-line tool: `hue-init` has a single form of use, running one program, and no subcommands; `--version` only prints the version (section 5.5; `runtime/hue_init.c:13`, `264-267`).
- Not a security boundary: it does not change the identity or privileges of a process and has no namespaces, mount points or chroot; several system directories and the real home directory are handed to the kernel under their original paths (section 7.3). The documentation of PolarisTerm also states that "the HUE environment runs with the application's own privileges" (`polaristerm/docs/security.zh-CN.md:108`).
- AArch64 only: the code uses `struct user_pt_regs` and `asm/ptrace.h` (`runtime/hue_init.c:45`, `55`, `216`, `255`), and its system call numbers are the AArch64 ones (`runtime/hue_init.c:80-93`).
- Not compiled in continuous integration: `.github/workflows/ci.yml:20-32` runs ten commands that check the syntax, the usage output and the exit codes of the build script, scan the committed files, run the tests of the scanner and the host-side unit tests, check the syntax of `runtime/hue_init.c` and of the shim, and check that the Chinese and English documents are paired (section 7.2, item 13).

**Relation to the other ohpcd repositories.** There is no code relationship with ohpcd-runner: HUE does not occur in its tracked files. ohpcd-artifacts and ohpcd-platform do refer to HUE: the artifact manifest has an `image` category (described as "HUE images") and its version entries carry a `hue_meta` field; when the engine of PolarisTerm pulls an image from the artifact repository it reads the shell and the environment variables from `hue_meta` (`polaristerm/src/main/hue.ts:390`, `432-438`). These two are conventions of the artifact manifest, not calls into the code of this repository (the search is described in section 10, item 12).

## 2. Parts and how they run

### 2.1 How hue-init starts

<!-- Start-up and trace options: runtime/hue_init.c (main, lines 263-297). -->
1. Without a command it prints the usage and exits with code 1 (`runtime/hue_init.c:264-267`). When the first argument is `--version`, it prints one line with the version of the runtime and the version of the interface on standard output and exits with code 0; it reads no environment variables and does not start the traced program (section 5.5).
2. It reads the environment variables, each once. When one of the values does not fit, it prints one line on standard error that names the variable and exits with code 1 without starting the traced program (sections 2.4 and 2.6; `runtime/hue_path.c:25-61`, `runtime/hue_init.c:268`).
3. It calls `fork`. When that fails the exit code is 1 (`runtime/hue_init.c:270-271`).
4. The child calls `PTRACE_TRACEME` (exit code 126 when it fails), sends itself `SIGSTOP`, then runs the command with `execvp` (exit code 127 when that fails) (`runtime/hue_init.c:273-283`). The child inherits the environment of the parent.
5. The parent waits for the first stop of the child, sets the trace options and resumes the child with `PTRACE_SYSCALL` (`runtime/hue_init.c:285-297`).

| Option | Effect |
|---|---|
| `PTRACE_O_TRACESYSGOOD` | A system call stop is reported with the signal number `SIGTRAP` plus `0x80` |
| `PTRACE_O_TRACEEXEC`, `PTRACE_O_TRACEEXIT` | One stop before a new program is executed and one before a process exits |
| `PTRACE_O_TRACEFORK`, `PTRACE_O_TRACECLONE` | Children created by `fork` or `clone` are traced automatically |
| `PTRACE_O_EXITKILL` | The traced processes are also killed when `hue-init` exits |

`PTRACE_O_TRACEVFORK` is not set (section 7.2, item 6).

### 2.2 The trace loop and signal handling

The parent loops over `waitpid(-1, …, __WALL)` and resumes the stopped traced process with `PTRACE_SYSCALL` after each stop; the loop ends when no traced process is left (`runtime/hue_init.c:300-305`, `361`). When the first child exits or is killed by a signal, the loop ends and the other traced processes are no longer waited for (`runtime/hue_init.c:307-316`).

<!-- Signal handling: runtime/hue_init.c, lines 319-361. -->
| Signal at the stop | Handling | Basis |
|---|---|---|
| `SIGTRAP` plus `0x80` (a system call stop) | Handled as in section 2.3 | `runtime/hue_init.c:323-348` |
| `SIGTRAP` (events such as executing a new program, exiting, `fork` and `clone`, and breakpoints) | Discarded, not forwarded | `runtime/hue_init.c:349-353` |
| `SIGSTOP`, `SIGTSTP`, `SIGTTIN`, `SIGTTOU` | Discarded, not forwarded | `runtime/hue_init.c:354-356` |
| Any other signal | Forwarded to the traced process | `runtime/hue_init.c:357-361` |

`hue-init` does not handle signals itself: a terminating signal ends it the way the system handles it by default, and `PTRACE_O_EXITKILL` then ends the traced processes with it (`runtime/hue_init.c:289-295`). When a job times out, PolarisTerm sends `SIGKILL` to the process group, and `hue-init` is the leader of that group (`polaristerm/src/main/hue.ts:787`, `823-826`).

### 2.3 Telling an entry from a return

At every system call stop the code first asks `PTRACE_GET_SYSCALL_INFO` for information about the system call: when it reports an entry, the path arguments are handled; otherwise the return of `getcwd` is handled and a toggle table decides whether to treat the stop as an entry (`runtime/hue_init.c:323-347`, `docs/how-it-works.zh-CN.md:64`).

Reading the code, this call disagrees with the manual in two places. The basis is the description of `PTRACE_GET_SYSCALL_INFO` in the `ptrace(2)` manual on the review machine: the result is written into the structure the `data` argument points to, `addr` is its size, and the return value is the number of bytes the kernel can write.

- What is passed as `data` is the address of `iov`, not of `info`; `iov` is 16 bytes and the kernel writes more than 16 bytes at a time (`runtime/hue_init.c:327-328`).
- Success is tested with a return value of 0, while the manual says that on success the return value is the number of bytes that can be written (`runtime/hue_init.c:328`).

It follows that the toggle table is what actually does the work: the first stop of each process ID is treated as an entry, and entry and return alternate after that (`runtime/hue_init.c:173-182`). The toggle table holds at most 64 process IDs (`runtime/hue_init.c:172-173`). This inference was not verified on a device (section 10, item 2).

### 2.4 Exit codes

<!-- Exit codes: runtime/hue_init.c (main, lines 263-316). -->
| Exit code | When | Basis |
|---|---|---|
| 0 | The first argument is `--version`: one line with the version of the runtime and the version of the interface is printed on standard output (section 5.5); no environment variables are read and the traced program is not started | `runtime/hue_init.c` (`main`) |
| 1 | No command given; `fork` failed | `runtime/hue_init.c:264-267`, `270-271` |
| 1 | One of the environment variables has a value that does not fit while they are read. `fork` has not been called yet, so the traced program is not started; one line on standard error names the variable (section 2.6) | `runtime/hue_path.c:40-46`, `48-53`; `runtime/hue_init.c:268` |
| 126 | `PTRACE_TRACEME` failed in the child | `runtime/hue_init.c:274-277` |
| 127 | `execvp` failed in the child | `runtime/hue_init.c:280-282` |
| The exit code of the first child | The child exited normally | `runtime/hue_init.c:307-308` |
| 128 plus the signal number | The child was killed by a signal | `runtime/hue_init.c:312-313` |

### 2.5 How a path argument is rewritten

- On an entry it reads the string the path argument points to; only paths that start with `/` are translated, relative paths are left alone (`runtime/hue_init.c:143-151`).
- The translated path does not overwrite the original string. It is written to a scratch area on the stack of the traced process (stack pointer minus 64 KiB, rounded to a multiple of 8), and the argument register is then changed to the address of the scratch area (`runtime/hue_init.c:120-137`, `156-168`).
- When the scratch area cannot be written, the original path is kept (`runtime/hue_init.c:156-157`).
- When the path argument has no terminating null character within `PATH_MAX` (4096) bytes, or when the translated path does not fit in the buffer, the path is not rewritten and one line is printed on standard error (`runtime/hue_init.c:95-96`, `144-149`; `runtime/hue_path.c:63-81`).
- On the entry of `getcwd` the buffer address is remembered; on its return the physical path in the buffer is translated back and the return value is rewritten. When the new path does not fit in the buffer, the physical path is kept (`runtime/hue_init.c:215-231`, `236`).

### 2.6 Environment variables

<!-- Environment variables: runtime/hue_path.c (load_config, lines 25-61). -->
| Variable | When not set | Purpose | Basis |
|---|---|---|---|
| `HUE_IMAGE_ROOT` | Empty, meaning there is no image | The root directory of the image; when it is empty, rule 2 of section 3.1 does not look for the same path in the image, and rules 3, 7, 8 and 10 do not apply | `runtime/hue_path.c:28`, `144`, `171`, `208` |
| `HUE_JOB_HOME` | `/tmp/hue-job-home` | `/root` is translated here; its subdirectory `.hue-upper` is the upper directory | `runtime/hue_path.c:29`, `48-55`, `162-163` |
| `HUE_JOB_TMP` | `/tmp/hue-job-tmp` | `/tmp` is translated here | `runtime/hue_path.c:30`, `167-168` |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | The real home directory | `runtime/hue_path.c:31`, `134` |
| `HUE_TRACE_DEBUG` | Off | Off when not set, empty or `0`; on for other values. When on, prints a line on standard error for every rewrite | `runtime/hue_path.c:57-59`; `runtime/hue_init.c:130`, `159`, `166`, `230` |

The values of the first four variables are checked for length when they are read (`runtime/hue_path.c:35-53`): the values of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` may be at most 4095 bytes long; the value of `HUE_JOB_HOME` may be at most 4084 bytes long, because `/.hue-upper` has to fit after it. When a value does not fit, `load_config` prints one line on standard error, `[hue] <variable name> is too long, not started` (one line for each variable that does not fit; the same line is printed when `/.hue-upper` does not fit after `HUE_JOB_HOME`), and returns 1; `hue-init` then exits with code 1. `fork` has not been called yet, so the traced program is not started (section 2.4). When every value fits, each value that is read equals the value that was set. This is what fix 3.15 of the fix plan (PB-24) does; before it, a value that did not fit was truncated and execution went on.

When the path argument has no terminating null character within `PATH_MAX` bytes, the path is not rewritten (`runtime/hue_init.c:95-96`, `144-149`); the same holds when the translated path does not fit in the buffer (`runtime/hue_path.c:63-81`). In both cases one line is printed on standard error, whether or not `HUE_TRACE_DEBUG` is on.

### 2.7 How the shim is loaded and what it does

The shim is a shared library that is loaded into a process through `LD_PRELOAD`; a constructor reads the configuration when the library is loaded (`runtime/hue_shim.c:423`, `35-50`). It rewrites paths only when `HUE_SHIM_ON` is set and both `HUE_HOME_REAL` and `HUE_HOME_PRIV` are set (`runtime/hue_shim.c:36-49`). It interposes 26 libc functions (`scripts/build.sh:109-111`) and does three things: path mapping, an overlay of two directory layers, and merged directory listings (`docs/how-it-works.zh-CN.md:139-173`).

PolarisTerm does not use the shim when it runs jobs today: before running through `hue-init` it deletes `LD_PRELOAD` and `HUE_SHIM_ON` (`polaristerm/src/main/hue.ts:756-757`), and its documentation states that `libhueshim.so` takes no part (`polaristerm/docs/known-limitations.zh-CN.md:54`). The image specification also records that the dynamic linker on this platform ignores `LD_PRELOAD` (`docs/image-spec.zh-CN.md:13`). The shim is still compiled, checked and shipped (section 6, item 10).

### 2.8 The build script

`scripts/build.sh` cross-compiles the two artifacts with the OpenHarmony SDK that comes with DevEco Studio (`scripts/build.sh:64-106`, `190-202`).

<!-- Compiler arguments: scripts/build.sh, lines 200, 275 and 276. -->
| Artifact | Source file | Compiler arguments | Basis |
|---|---|---|---|
| `dist/hue-init` | `runtime/hue_init.c`, `runtime/hue_path.c` | `--target=aarch64-linux-ohos`, `--sysroot=<the SDK's sysroot>`, `-O2`, `-DHUE_VERSION="<the content of the VERSION file>"` | `scripts/build.sh:200`, `275` |
| `dist/libhueshim.so` | `runtime/hue_shim.c` | The same, plus `-D__MUSL__ -O2 -fPIC -shared -ldl` | `scripts/build.sh:276` |

The freshly compiled files are first checked in a temporary directory: the architecture is ELF64, little endian, AArch64; the program interpreter of `hue-init` is `/lib/ld-musl-aarch64.so.1`; they depend only on `libc.so`; `hue-init` exports no symbols of its own but keeps its symbol table, and `libhueshim.so` exports exactly the 26 shim functions (`scripts/build.sh:125-188`). Only files that pass are written to `dist/`, and `dist/SHA256SUMS` is written as well (`scripts/build.sh:277-295`).

`--sign` additionally signs `hue-init`; the signed file is `dist/hue-init.signed`. Self-signing is the default; certificate signing is used when the three certificate environment variables are given (`scripts/build.sh:204-258`, `281-283`). The `hue-init` in the application package is the signed one (`docs/build.zh-CN.md:62-65`).

## 3. Truth tables of the path translation rules

### 3.1 translate_path

Before the rules are matched, `translate_path` normalises the path; it then applies its checks from top to bottom and stops at the first match (`runtime/hue_path.c:87-117`, `120-215`). The "Order", "Condition" and "Result" columns of the table below correspond row by row to the table in `docs/how-it-works.zh-CN.md:86-96`. "Basis" is a line number of `runtime/hue_path.c`; "Cases" are the IDs of the cases in `tests/test_hue_path.c`, run by `scripts/test_host.sh`, that cover the row. `$IMAGE`, `$JOB_HOME`, `$JOB_TMP` and `$HOME_REAL` are the values of `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL`; the "upper directory" is `$JOB_HOME/.hue-upper` (`runtime/hue_path.c:48-55`).

| Order | Condition | Result | Basis (`runtime/hue_path.c`) | Cases |
|---|---|---|---|---|
| 1 | The path does not start with `/` | Unchanged | 121-122 | T-01, N-01 |
| 2 | The path starts with `$HOME_REAL`, and the rest starts with `/usr/local` | The same path in the upper directory, when it exists; otherwise, when `HUE_IMAGE_ROOT` is set, the same path under `$IMAGE`, when that exists; otherwise the path in the upper directory | 134-140, 144-148 | T-03 to T-06, E-03, E-13 |
| 3 | The path starts with `$HOME_REAL`, the rest starts with `/.hue`, and `HUE_IMAGE_ROOT` is set | `$IMAGE` followed by the part after `/.hue` | 151-152 | T-07, E-03 |
| 4 | The path starts with `$HOME_REAL`, any other case (including a rest that starts with `/.hue` when `HUE_IMAGE_ROOT` is empty) | Unchanged | 154-158 | T-08, E-04, E-12, E-21, E-26 |
| 5 | The path is `/root` or starts with `/root/` | `$JOB_HOME` followed by the part after `/root` | 162-163 | T-09, E-01, E-10, E-16, E-25 |
| 6 | The path is `/tmp` or starts with `/tmp/` | `$JOB_TMP` followed by the part after `/tmp` | 167-168 | T-10, E-01, E-10, E-24 |
| 7 | `HUE_IMAGE_ROOT` is set and the path starts with `$IMAGE` | Unchanged | 171-177 | T-11, E-02, N-03 |
| 8 | `HUE_IMAGE_ROOT` is set, and the path is `/bin` or `/usr/bin`, starts with `/bin/` or `/usr/bin/`, or starts with `/usr/local/` | `$IMAGE` followed by the path | 178-186 | T-12 to T-14, E-01, E-05, E-17 |
| 9 | The path is one of the following, or starts with one of them followed by `/`: `/proc`, `/sys`, `/dev`, `/system`, `/storage`, `/data`, `/lib`, `/lib64`, `/usr/lib`, `/usr/lib64`, `/vendor`, `/chip_prod`, `/dlpi`, `/sys_prod`, `/etc` | Unchanged | 193-205 | T-15, N-02, E-02 |
| 10 | `HUE_IMAGE_ROOT` is set, any other case | `$IMAGE` followed by the path (`/` itself is translated to `$IMAGE` too) | 208-209 | T-16, E-14, E-06, E-07, E-15, E-16, E-20, E-22, E-23, E-26 |
| 11 | Any other case | Unchanged | 213-214 | T-17, E-08, E-09, E-11 |

Besides the rules table, the code contains the checks below. They were added by batch 1 of the fix plan, or they are details the rules table does not spell out; each of them decides the outcome of some of the cases above:

| Matter | Rule | Basis (`runtime/hue_path.c`) | Cases |
|---|---|---|---|
| Normalisation (before the rules are matched) | The component `.` is removed, consecutive slashes are merged into one, and a `..` that directly follows the root is removed; all other occurrences of `..` stay as they are, and a trailing slash is kept. The normalised path is matched against the rules; when a path is not rewritten, the output is the original path, not the normalised one | 87-117 (`normalize`), 124-128; 157, 175, 202, 213 | E-15, E-16, E-17 |
| Boundaries of the prefixes | Rules 2, 3 and 4 require `/` or the end of the path after `$HOME_REAL`; rule 2 requires it after `/usr/local`; rule 3 requires it after `/.hue`; rule 7 requires it after `$IMAGE`. A path where other characters follow the prefix does not count as lying under that prefix | 134, 136, 151, 174 | E-19, E-20, E-21, E-26 |
| Rule 2 without an image | When `HUE_IMAGE_ROOT` is empty, the same path under `$IMAGE` is not looked for: the path in the upper directory is used when it exists, and otherwise the path in the upper directory is used as well | 144-148 | E-13 |
| Rule 3 without an image | When `HUE_IMAGE_ROOT` is empty, rule 3 does not apply and `$HOME_REAL/.hue/…` falls through to rule 4, unchanged | 151 | E-12 |
| Translated path does not fit in the buffer | When the path in the upper directory, the same path under `$IMAGE`, or `$IMAGE` followed by the path does not fit in `PATH_MAX` bytes, nothing is truncated or rewritten: the return value is 0, the output is the original path, and one line is printed on standard error | 63-81 (`join_fits`, `too_long`, `emit`), 139, 145 | E-18 |
| Existence check of rule 2 | Done by the tracer itself calling `access`, judged with the tracer's identity and physical paths. When neither the upper directory nor the image has the path, a new file goes to the upper directory; when the upper directory does not have it and the image does, the rewrite yields the path in the image (section 7.2, item 8) | 140, 146, 148 | T-03 to T-06 |
| Rule 9 does not depend on the image | The check of rule 9 lies outside the test "`HUE_IMAGE_ROOT` is set" (line 171), so it comes before rule 11 even without an image | 171, 193-205 | No case of its own: without an image, a system directory is unchanged by rule 9 and by rule 11 alike |

### 3.2 Reverse translation for getcwd

When `getcwd` returns, `reverse_translate` applies the following checks in order (`runtime/hue_path.c:218-233`); the table below corresponds row by row to the table in `docs/how-it-works.zh-CN.md:102-107`:

| Order | Condition | Result | Basis (`runtime/hue_path.c`) | Cases |
|---|---|---|---|---|
| 1 | Starts with `$JOB_HOME`, followed by the end or `/` | `/root` followed by the part after `$JOB_HOME` | 220-222 | G-01, G-09 |
| 2 | Starts with `$JOB_TMP`, followed by the end or `/` | `/tmp` followed by the part after `$JOB_TMP` | 223-225 | G-02 |
| 3 | `HUE_IMAGE_ROOT` is set, and the path starts with `$IMAGE`, followed by the end or `/` | The part after `$IMAGE`; when nothing is left (the result of `getcwd` after `cd /`), `/` | 228-231 (the empty remainder is handled on line 230) | G-03, G-04, G-05 |
| 4 | Any other case | Unchanged | 232 | G-06 (other characters after the prefix), G-07, G-08, G-10 |

Each of the first three rules requires its prefix to be non-empty (`runtime/hue_path.c:219-220`, `223`, `228`). Between rules 2 and 3 there used to be a rule "starts with `$IMAGE/storage/Users/currentUser`: remove that prefix"; batch 1 deleted it (the comment at `runtime/hue_path.c:226-227`): no forward rule ever translates a path to a location under that directory, so such paths are now handled by rule 3, which gives `/storage/Users/currentUser/…` after removing `$IMAGE`; without an image they are unchanged by rule 4 (G-03, G-08, G-10). After the reverse translation two more checks have to pass before anything is written back to the buffer: nothing is written when the system call failed, and nothing is written when the new path, including its terminating null character, is longer than the returned length — the physical path is kept then (`runtime/hue_init.c:220`, `225`).

## 4. Coverage of system calls

`handle_syscall_entry` handles only the system calls whose numbers are defined in the table below (`runtime/hue_init.c:80-93`, `234-261`). "Rewritten" means the procedure of section 2.5. "Number defined, not handled" means the number is defined in the source file but the `switch` has no case for it. "Not handled" means neither a number definition nor a case. Numbers that are not defined in the source file are taken from the Linux UAPI header `asm-generic/unistd.h` on the review machine (AArch64 uses these numbers; the numbers defined in the source file agree with it).

| System call | Number | Status | Argument rewritten | Basis |
|---|---|---|---|---|
| `openat` | 56 | Rewritten | 2nd, the path | `runtime/hue_init.c:240`, `89` |
| `execve` | 221 | Rewritten | 1st, the program path | `runtime/hue_init.c:241`, `92` |
| `newfstatat` | 79 | Rewritten | 2nd, the path | `runtime/hue_init.c:242`, `91` |
| `statx` | 291 | Rewritten | 2nd, the path | `runtime/hue_init.c:250`, `79` |
| `unlinkat` | 35 | Rewritten | 2nd, the path | `runtime/hue_init.c:243`, `83` |
| `mkdirat` | 34 | Rewritten | 2nd, the path | `runtime/hue_init.c:244`, `82` |
| `symlinkat` | 36 | Handled as if the 2nd argument were the path, but that argument is a directory descriptor from which no path can be read, so no argument is rewritten; the 1st (the link target) and the 3rd (the link path) are not rewritten either | None | `runtime/hue_init.c:245`, `84`, `101-116` |
| `linkat` | 37 | Number defined, not handled | None | `runtime/hue_init.c:85`; the `switch` is at 239-252 |
| `renameat` | 38 | Only the 2nd argument, the old path, is rewritten; the 4th (the new path) is not | 2nd | `runtime/hue_init.c:246`, `86` |
| `renameat2` | 276 | Not handled | None | No number in `runtime/hue_init.c:80-93`, no case at 239-252 |
| `faccessat` | 48 | Rewritten | 2nd, the path | `runtime/hue_init.c:247`, `88` |
| `faccessat2` | 439 | Not handled | None | Same as above |
| `readlinkat` | 78 | Rewritten | 2nd, the path | `runtime/hue_init.c:248`, `90` |
| `chdir` | 49 | Rewritten | 1st, the path | `runtime/hue_init.c:249`, `81` |
| `getcwd` | 17 | No argument rewritten; the buffer is translated back on return | None | `runtime/hue_init.c:236`, `215-231`, `80` |
| `truncate` | 45 | Number defined, not handled | None | `runtime/hue_init.c:87`; the `switch` is at 239-252 |
| `fchmodat` | 53 | Not handled | None | No number in `runtime/hue_init.c:80-93`, no case at 239-252 |
| `fchmodat2` | 452 | Not handled | None | Same as above |
| `fchownat` | 54 | Not handled | None | Same as above |
| `utimensat` | 88 | Not handled | None | Same as above |
| `mknodat` | 33 | Not handled | None | Same as above |
| `execveat` | 281 | Not handled | None | Same as above |
| `openat2` | 437 | Not handled | None | Same as above |

Other system calls that take a path (for example `statfs` and `name_to_handle_at`) are not handled either. Every rewrite applies only to paths that start with `/`: a relative path given with a directory descriptor is not rewritten (`runtime/hue_init.c:151`). Which system call each C library function actually issues (for example, whether `rename` issues `renameat` or `renameat2`) was not verified (section 10, item 4).

## 5. The interface contract with PolarisTerm

### 5.1 Where hue-init lives and how it is extracted

- PolarisTerm puts the signed `hue-init` in the application directory as `out/hue-init` (`polaristerm/deps/hue.json:9-16`).
- When the application starts, the main process copies it to `.hue-bin/hue-init` in the user's home directory and makes it executable; it does not copy again when the target file has the same size and content (`polaristerm/src/main/hue.ts:1418-1458`).
- The main process starts it only from `.hue-bin/hue-init` (`polaristerm/src/main/hue.ts:751`, `835`, `1186`).
- When `.hue-bin/hue-init` does not exist, terminal sessions in the environment report an error, and jobs run without `hue-init`, directly with the system shell (`polaristerm/src/main/hue.ts:836`, `752-753`, `781-784`). For the part where jobs run directly with the system shell it has been decided to report an error instead (requirements document, section 8.7); the change is on the PolarisTerm side, and whether it has been carried out is to be taken from the records of the PolarisTerm line.

### 5.2 Command line and exit codes

<!-- Command line and exit codes: polaristerm/src/main/hue.ts (hueRunGo, hueShellEnv, the RUN step of a build). -->
| Use | Command started | Basis |
|---|---|---|
| Job | When the page gives an array of arguments: `hue-init <program> <args...>`; otherwise `hue-init <the image's shell, /bin/sh by default> -c <command>` | `polaristerm/src/main/hue.ts:774-780` |
| Terminal session in the environment | `hue-init <the image's shell> -c "cat /root/.hue/welcome …; exec <the image's shell> -i"` | `polaristerm/src/main/hue.ts:907` |
| `RUN` step of a build | `hue-init <the value of the SHELL instruction, /bin/sh by default> -c <instruction>` | `polaristerm/src/main/hue.ts:1186` |

The exit code of a job is the exit code of `hue-init`: 0 is recorded as done, anything else as failed (`polaristerm/src/main/hue.ts:811-816`). When the `RUN` step of a build exits with a code other than 0, the build fails (`polaristerm/src/main/hue.ts:1194`).

### 5.3 Environment variables

<!-- Environment variables: polaristerm/src/main/hue.ts (buildEnv, hueRunGo, hueShellEnv, the RUN step of a build, hueTmpBacking); they are read by runtime/hue_path.c, lines 25-61. -->
| Variable | Job | Terminal session in the environment | `RUN` step of a build | Basis (`polaristerm/src/main/hue.ts`) |
|---|---|---|---|---|
| `HUE_IMAGE_ROOT` | `hue/roots/<image ID>` under the application data directory | Same | The root directory of the image being built | 55, 60, 762, 860, 1180 |
| `HUE_JOB_HOME` | `home/` under the job directory | `hue/shells/<image tag>` under the application data directory | `root/` under the image root | 740-742, 763, 842, 861, 1181 |
| `HUE_JOB_TMP` | The location chosen for the temporary directory (see below) | Same | `tmp/` under the image root | 748, 764, 844, 862, 1182 |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | `/storage/Users/currentUser` | Not set; `hue-init` uses its default | 765, 863, 1176-1183 |
| `HUE_TRACE_DEBUG` | Set to `1` only when the application's own environment has `AITERM_E2E_DIRECT=1` | Not set | Not set | 768 |

The location of the temporary directory: when the system's `/tmp` is writable it is `/tmp/hue/<job ID>/tmp` (a terminal session uses `shell-<image tag>` in place of the job ID), otherwise it is `tmp/` under the job directory (`polaristerm/src/main/hue.ts:612-636`). Job directories are under `hue/tmp/` in the application data directory (`polaristerm/src/main/hue.ts:740`).

When a job runs through `hue-init`, PolarisTerm deletes `LD_PRELOAD`, `HUE_SHIM_ON`, `HUE_DENY`, `HUE_HOME_PRIV` and `HUE_TMP_PHYS` from the environment (`polaristerm/src/main/hue.ts:756-761`). `HUE_OV_VIEW`, `HUE_OV_LOWER` and `HUE_OV_UPPER`, which `buildEnv` sets, are not deleted; `hue-init` does not read them (`polaristerm/src/main/hue.ts:693-700`, `runtime/hue_path.c:25-61`). A job's `HOME` is the physical path of `home/` under the job directory, and its `TMPDIR` is `/tmp` (`polaristerm/src/main/hue.ts:677`, `689`). The `HOME` of a terminal session is `/storage/Users/currentUser` (`polaristerm/src/main/hue.ts:853`).

### 5.4 How the files are taken by deps/hue.json

`polaristerm/deps/hue.json` records the version of ohpcd-hue (0.1.0), the download address (`null`), and for each of the two files its size, SHA-256 and destination (`polaristerm/deps/hue.json:4-25`). `tools/stage-hue.ps1` takes the files from four places in order (`polaristerm/tools/stage-hue.ps1:122-159`):

| Order | Source | Requirement on the files |
|---|---|---|
| 1 | The directory named by the environment variable `OHPCD_HUE_DIR` | Both files are present |
| 2 | `ohpcd-hue/dist` next to this repository, which must hold the signed `hue-init.signed` | Both files are present; a different version only produces a note |
| 3 | The cache directory | The SHA-256 of each file matches the record |
| 4 | The recorded download address | The SHA-256 of each downloaded file matches the record |

The first two are local builds: the files are used as they are, and a SHA-256 that differs from the record only produces a note (`polaristerm/tools/stage-hue.ps1:173-175`). When the directory has a `SHA256SUMS`, the hashes recorded in it must match the files (`polaristerm/tools/stage-hue.ps1:62-74`). The SHA-256 of an artifact depends on the DevEco Studio used to compile it, so it can differ even with identical sources (`docs/build.zh-CN.md:114`).

### 5.5 What has to stay compatible

PolarisTerm depends on the following; changing any of it means changing PolarisTerm at the same time and building a new package. These five items are the content of version 1 of the `hue-init` interface, which is the interface version printed by `--version`; how changes are classified is described in section 4.3 of the [continuous integration flow](ci-flow.md):

1. The command line `hue-init <command> [args...]`, and the exit code convention: the exit code of the first child, or 128 plus the signal number when it is killed by a signal (`runtime/hue_init.c:11`, `13`). When the first argument is `--version`, `hue-init` is used in one other way: it prints one line, `hue-init runtime=<version of the runtime> interface=<version of the interface>`, on standard output (for runtime version 0.1.0: `hue-init runtime=0.1.0 interface=1`) and exits with code 0. It reads no environment variables and does not start the traced program. The version of the runtime is the content of the `VERSION` file at the repository root, which `scripts/build.sh` compiles into the program (section 2.8); the version of the interface is the version number of the five items in this section, now 1. The two versions are the text after `runtime=` and after `interface=` up to the next space, so they can be taken from the line by simple text matching. The line is only an aid for troubleshooting; the runtime is still verified by its SHA-256.
2. The names and meanings of the environment variables `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP`, `HUE_HOME_REAL` and `HUE_TRACE_DEBUG` (section 5.3).
3. The translation rules PolarisTerm relies on explicitly: `/bin`, `/usr/bin` and `/usr/local/` are translated into the image, and a job's `PATH` contains only these (`polaristerm/src/main/hue.ts:769-773`); `/root` is translated to `$JOB_HOME`, and PolarisTerm writes the welcome and help files of terminal sessions into `$JOB_HOME/.hue/` (`polaristerm/src/main/hue.ts:867-903`); `$HOME_REAL/usr/local` prefers the upper directory (`polaristerm/src/main/hue.ts:693-700`); the other paths under `$HOME_REAL` are left unchanged, and the `HOME` and `PWD` of a terminal session are the real home directory (`polaristerm/src/main/hue.ts:853-854`).
4. The shape of the artifact: an AArch64 executable whose program interpreter is `/lib/ld-musl-aarch64.so.1` and which depends only on `libc.so` (`scripts/build.sh:139-156`); carrying a code signature (`docs/image-spec.zh-CN.md:9`).
5. File names and record formats: `hue-init`, `libhueshim.so`, and the format of `dist/SHA256SUMS` (`scripts/build.sh:268-295`, `polaristerm/deps/hue.json:9-25`).

## 6. Where the documents and the code disagree

The table below compares the image specification, the description of how the runtime works, the documents of PolarisTerm and the code. "Specification" means `docs/image-spec.zh-CN.md`, "How it works" means `docs/how-it-works.zh-CN.md`, and "Terminal" means the documents or code of PolarisTerm. The specification was finalised on 2026-10-15 (`docs/image-spec.zh-CN.md:3`), while the header of `hue-init` calls itself v2 of 2026-10-16 (`runtime/hue_init.c:1`): the code changed after the specification was finalised, which is where most of the rows below come from.

| No. | Matter | Specification | How it works | Terminal | What the code does |
|---|---|---|---|---|---|
| 1 | Translation of HOME | `~/` is translated to `$JOB/home/` (line 86) | `/root` is translated to `$JOB_HOME` (line 90); the other paths under `$HOME_REAL` are unchanged (line 89) | The `HOME` of a terminal session is the real home directory (`polaristerm/src/main/hue.ts:853`); a job's `HOME` is the physical path of `home/` under the job directory (same file, line 677) | Agrees with "How it works" (`runtime/hue_path.c:154-158`, `162-163`) |
| 2 | Where `/tmp` goes | Best of `/tmp`, `el2/base/cache`, `$HOME/tmp` (line 87) | `$JOB_TMP` (line 91) | `/tmp/hue/<ID>/tmp` when the system's `/tmp` is writable, otherwise `tmp/` under the job directory (`polaristerm/src/main/hue.ts:612-636`) | Agrees with "How it works" (`runtime/hue_path.c:167-168`) |
| 3 | `/etc` | Pass through, may be overridden (line 90); the image has `etc/` (line 43) | Listed as unchanged in rule 9 (line 94); the image directory conventions also have `etc/` (line 202) | Not involved | `/etc` is in the pass-through list (`runtime/hue_path.c:196`) and there is no override mechanism; the image's `etc/` is never reached through `/etc/…` paths |
| 4 | The application sandbox directory | Blocked, returns `EACCES` (lines 92 and 141) | Not described | `HUE_DENY` is set in shim mode (`polaristerm/src/main/hue.ts:691`) and deleted when running through `hue-init` (same file, line 759) | `/data` is in the pass-through list (`runtime/hue_path.c:194`); the source file contains no code that denies access |
| 5 | `~/.hue/` | Read-only enclave, ptrace rejects writes (lines 88 and 148) | Translated to a location under the image root (lines 88 and 208) | Terminal sessions write files into `$JOB_HOME/.hue/` (`polaristerm/src/main/hue.ts:867-903`); inside the environment that is `/root/.hue/`, translated by rule 5 | `$HOME_REAL/.hue/…` is translated to `$IMAGE/…` and reported as "rewritten"; writes are not rejected (`runtime/hue_path.c:151-152`) |
| 6 | Every other path | Pass through, native behaviour (line 93) | Translated to a location under the image root (line 95) | The help text says "every other path: inside the image (root semantics)" (`polaristerm/src/main/hue.ts:884`) | Agrees with "How it works" (`runtime/hue_path.c:208-209`) |
| 7 | The two layers (`~/usr/local`) | Writing an existing file copies it to upper first; deleting a lower file writes a whiteout marker; directory listings are merged (lines 95-103) | Upper directory first, then the image (lines 87 and 209) | Not involved | Only the path is chosen: upper when it has the path, otherwise the image when it has it, otherwise upper; there is no copy-up, no whiteout marker and no merged listing (`runtime/hue_path.c:136-148`). These exist only in the shim (`runtime/hue_shim.c:111-148`, `214-228`), which takes no part in running jobs |
| 8 | Build flow and management commands | HUE panel, Huefile, `hue run`, `hue verify`, image registration (lines 115-131, 51 and 149-150); calls itself "the single binding source" (line 3) | Not described | Building is done by the main process interpreting a subset of Dockerfile instructions (`polaristerm/src/main/hue.ts:9-10`, `1167-1209`, `polaristerm/docs/known-limitations.zh-CN.md:55`); the management functions are functions in the main process and IPC channels (`polaristerm/src/preload/index.ts:128-147`) | This repository has none of these commands or the panel; the words occur only in the specification |
| 9 | Where images are stored | A device storage path `…/files/hue/roots/<id>/`, and `.hue/<tag>/` under the user's home directory (lines 53-62) | Not described | `hue/` under the application data directory (`polaristerm/docs/security.zh-CN.md:108`, `polaristerm/src/main/index.ts:1577`); the old location has been migrated (`polaristerm/src/main/hue.ts:1477-1479`) | This repository stores no images. The atlas of the company-wide architecture records this as unresolved |
| 10 | The shim | `LD_PRELOAD` is not available; `hue-init` provides environmental consistency (line 13) | The shim is one of the two parts (lines 9-14 and 121-190) | The documentation says the shim takes no part (`polaristerm/docs/known-limitations.zh-CN.md:54`) but it is still shipped (`polaristerm/deps/hue.json:17-25`); `buildEnv` sets `LD_PRELOAD` when the shim file exists (`polaristerm/src/main/hue.ts:680-683`) and it is deleted before running through `hue-init` (same file, lines 756-757) | The shim is compiled and checked (`scripts/build.sh:185`, `276`); nothing on the path of running a job loads it |
| 11 | One place in the terminal's documents | Not involved | Not involved | The architecture document of the terminal says that when running through `hue-init` all of the shim's variables are deleted (`polaristerm/docs/architecture.zh-CN.md:226`) | Only five are deleted (`polaristerm/src/main/hue.ts:756-761`); `HUE_OV_VIEW`, `HUE_OV_LOWER` and `HUE_OV_UPPER` stay in the environment |
| 12 | One place in a source comment | Not involved | Not involved | The `HOME` of a terminal session is the real home directory (`polaristerm/src/main/hue.ts:853`) | The comment at `runtime/hue_path.c:155` says "hueShellEnv sets HOME=/root", which does not match the terminal's code |
| 13 | Telling an entry from a return | Not involved | `PTRACE_GET_SYSCALL_INFO` decides first, and the toggle table is used only when it does not report an entry (line 64) | Not involved | The argument and the return value test of the call do not match the manual; by reading the code, the toggle table does the work (section 2.3; `runtime/hue_init.c:325-347`). Not verified on a device |

## 7. Known limits and risks

### 7.1 Verdicts on the six doubts raised by the project manager

| Doubt | Verdict | Basis |
|---|---|---|
| A. Sections 4 and 8 of the image specification disagree with `translate_path` | Confirmed | Section 6, items 1-7 |
| B. Section 6 of the specification mentions a panel, Huefile, `hue run`, `hue verify` and image registration, none of which are in this repository | Confirmed | Section 6, item 8; in this repository these words occur only in `docs/image-spec.zh-CN.md` and `docs/image-spec.md` |
| C. The shim is compiled, checked and shipped, but not loaded when jobs run | Confirmed | Section 2.7; section 6, item 10 |
| D. Three defects in the shim | Confirmed | `runtime/hue_shim.c:325` passes a null pointer as the buffer of `stat` (`gcc -fsyntax-only` on the review machine reports a `-Wnonnull` warning); the `openat` at lines 197-200 does not pass `mode` to the real `openat` for a relative path; the `access` at line 323 ignores its `mode` argument. The shim takes no part in running jobs, so these three do not affect jobs today |
| E. The translation only compares string prefixes | Confirmed | Apart from a `..` that directly follows the root, `..` is not normalised; absolute symbolic links, relative paths and directory descriptors, `renameat` only rewrites the old path, `symlinkat` rewrites no argument, `linkat` and `truncate` are not handled, and a failed write to the scratch area lets the call through: section 7.2, items 1-5, and section 4 |
| The second half of E: whether children created by `vfork` or `posix_spawn` are traced automatically | Cannot be confirmed | `PTRACE_O_TRACEVFORK` is not among the trace options (`runtime/hue_init.c:289-295`); not verified on a device |
| F. The terminal's documentation states that the HUE environment runs with the application's own privileges | Confirmed | `polaristerm/docs/security.zh-CN.md:108`; `hue-init` contains no code that changes identity or privileges (the whole of `runtime/hue_init.c` and `runtime/hue_path.c`) |

### 7.2 Limits and risks

1. **Paths are only partly normalised.** Before the rules are matched, the component `.`, consecutive slashes and a `..` that directly follows the root are removed (`runtime/hue_path.c:87-117`, `124-128`); all other occurrences of `..` stay as they are, and the rules only compare string prefixes (`runtime/hue_path.c:120-215`). A path that contains `..` in the middle is matched against what is left; for example `/root/../etc/passwd` is translated to `$JOB_HOME/../etc/passwd`, and the kernel resolves it against physical directories.
2. **Symbolic links.** The tracer rewrites arguments only at the entry of a system call and does not see the kernel resolving a symbolic link (`runtime/hue_init.c:234-261`). The target of an absolute symbolic link inside an image is resolved as a physical path. How this shows up on a device was not verified.
3. **Relative paths and directory descriptors.** A path that does not start with `/` is never rewritten (`runtime/hue_init.c:151`). A relative path is resolved against the current working directory of the process, and that directory is a physical directory chosen by PolarisTerm (`polaristerm/src/main/hue.ts:787`, `907`, `1186`).
4. **System calls that are not handled.** For every item in section 4 marked "Number defined, not handled" or "Not handled", the path is handed to the kernel as it is. The new path of `renameat` and the link path and target of `symlinkat` are not rewritten either.
5. **A failed write to the scratch area lets the call through.** The scratch area lies 64 KiB below the stack pointer (`runtime/hue_init.c:121`); when that address cannot be written, the system call runs with the original path (`runtime/hue_init.c:156-157`). When that can happen was not verified.
6. **`vfork`.** `PTRACE_O_TRACEVFORK` is not set (`runtime/hue_init.c:289-295`). Whether a child started with `vfork` or `posix_spawn` is traced depends on the `clone` arguments the C library issues; this was not verified.
7. **Size of the tables.** The toggle table and the buffer table of `getcwd` each hold 64 process IDs (`runtime/hue_init.c:173`, `201`); with `PTRACE_O_TRACECLONE` set, every thread takes an entry of its own (`runtime/hue_init.c:293`). Beyond 64 entries, every stop of a new process ID is treated as an entry (`runtime/hue_init.c:181`) and `getcwd` is no longer translated back (`runtime/hue_init.c:202-212`).
8. **The lower layer of the image is modified directly.** For a path under `$HOME_REAL/usr/local` that the upper directory does not have but the image does, the rewrite yields the path in the image (`runtime/hue_path.c:144-146`), so reads, writes and deletions act on the image files that all jobs share. Copy-up and whiteout markers exist only in the shim (`runtime/hue_shim.c:111-148`), which takes no part in running jobs. In `polaristerm/src/main/hue.ts` the only `chmod` calls add execute permission for tools (lines 129 and 1380); there is no code that removes write permission. Other steps were not verified (section 10, item 8).
9. **Telling an entry from a return.** Section 2.3: the call to `PTRACE_GET_SYSCALL_INFO` does not match the manual, the toggle table is inferred to do the work, and every system call stop writes past the end of an object on the tracer's own stack. The effect was not verified.
10. **No translation when `hue-init` is missing.** When `.hue-bin/hue-init` does not exist, jobs run directly with the system shell and no path is translated at all (`polaristerm/src/main/hue.ts:752-753`, `781-784`). It has been decided to change this to an error (requirements document, section 8.7); the change is on the PolarisTerm side, and whether it has been carried out is to be taken from the records of the PolarisTerm line.
11. **Long paths.** When the path argument has no terminating null character within `PATH_MAX` bytes, or when the translated path does not fit in the buffer, the path is not rewritten, the system call runs with the original path, and one line is printed on standard error (`runtime/hue_init.c:95-96`, `144-149`; `runtime/hue_path.c:63-81`). At the time of the review the path was truncated and then translated; batch 1 changed that.
12. **AArch64 only.** Section 1.
13. **Continuous integration does not compile, and the host-side checks cover only the path translation part.** Since the fifth wave, `.github/workflows/ci.yml:20-32` runs ten commands (commit `93c1182`, merge commit `f8836a8`; explanatory comments sit between the commands on lines 17-19, 22 and 29-30): `bash -n scripts/build.sh` and `bash scripts/build.sh --help`, which check the syntax and the usage output of the build script; three exit code checks, where `-h` must end with 0, `--no-such-option` with 2 and `--check` with 4 (the hosted runner has no DevEco Studio, so the build script cannot find its tools), and the step fails when the exit code is different; `python scripts/scan_before_commit.py --all`, which scans all committed files; `python scripts/scan_before_commit_test.py`, the tests of the scanner itself; `bash scripts/test_host.sh`, which compiles and runs `tests/test_hue_path.c` with gcc (reading the configuration, forward translation, reverse translation; 61 cases with 192 inputs) and then checks the syntax of `runtime/hue_init.c` with a stub header; `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`, a syntax check of the shim whose warnings are only reported, not enforced; and `python scripts/check_doc_pairs.py`, which checks that the section headings of the Chinese and English documents correspond (12 pairs under `docs/` and at the top level, 0 of them mismatched today). It still does not compile. The behaviour of the tracing part — ptrace tracing, the rewriting of system call arguments, the handling of the return of `getcwd` — still has no automatic check at all: `runtime/hue_init.c` gets a syntax check only; it is neither compiled nor run. The ten commands were run one by one on this machine (an x86-64 Linux machine, with `python3` in place of `python`) and every exit code was 0 (checked once on 2026-12-29 and once on 2026-12-30); the result on the hosted runner has not been seen yet (section 10, item 14).
14. **`hue-init` does not start the traced program when the value of an environment variable is too long.** When the value of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` or `HUE_HOME_REAL` is longer than 4095 bytes, or the value of `HUE_JOB_HOME` is longer than 4084 bytes, `hue-init` prints one line on standard error that names the variable and exits with code 1; the traced program is not started (sections 2.4 and 2.6; `runtime/hue_path.c:35-53`, `runtime/hue_init.c:268`). This is what fix 3.15 of the fix plan (PB-24) does; it replaces the former behaviour of truncating the value and going on. The values PolarisTerm passes are made of the application data directory plus a few short directory names, far from these lengths; the actual path of the application data directory on the device was not verified (section 10, item 10).

### 7.3 When a program sees or changes files outside the image

Taken together, a program running in the HUE environment accesses files on the device, not files in the image or in the job's private directories, in the following cases:

- The path lies under one of the system directories in the pass-through list (section 3.1, rule 9);
- The path lies under `$HOME_REAL` but not under `usr/local` or `.hue` (section 3.1, rule 4);
- The path contains `..` (other than one directly after the root), or passes through a symbolic link (section 7.2, items 1 and 2);
- The path is relative (section 7.2, item 3);
- The system call is outside the scope of the rewriting, or it takes more than one path and only one of them is rewritten (section 4);
- The scratch area cannot be written (section 7.2, item 5);
- The child process is not traced (section 7.2, item 6);
- The program was not started through `hue-init` (section 7.2, item 10).

There is one case in the other direction as well: a job can change the shared image files (section 7.2, item 8).

These are boundaries of the approach `hue-init` takes today, not an oversight in one place. Until "whether HUE is a security boundary" has been decided (section 9.1), the documents should describe these boundaries as they are.

## 8. Candidate architectures

The instruction of 2026-12-29 from the owner is that ohpcd-hue is a user-space "container" engine for HUE, put together like the runner, delivered in binary form, and integrated by other applications. In that direction, three options follow. None of them changes the compatible parts listed in section 5.5.

| Option | In one sentence | Scope of the change | Risks | Effect on PolarisTerm | What has to be decided first |
|---|---|---|---|---|---|
| A. Keep the status quo | The runtime and the specification stay in this repository; the engine logic stays in PolarisTerm | No program change; the documents are corrected (section 6) | The limits in section 7 remain; the engine logic and the runtime live in two repositories, and the interface is held together only by `deps/hue.json` and the documents; another application that wants HUE has to implement the engine part itself | None | Sections 9.2 and 9.3 |
| B. Extract the engine logic into a library and move it into this repository in two steps | Split `hue.ts` into a core that does not depend on the user interface and a thin adapter, and move the core into this repository | PolarisTerm: split `hue.ts` (1,578 lines) while keeping the external channels unchanged. This repository: add a TypeScript package with its build and tests, and add type checking and unit tests to continuous integration; `hue-init` is unchanged | Behaviour can change during the split, so a baseline has to be recorded first (existing unit tests and checks on a device); the release rhythm of the two repositories is bound together by "version plus SHA-256"; on HarmonyOS an application cannot start a Node.js program as a child process (`polaristerm/docs/known-limitations.zh-CN.md:63`), so the core can enter the application only as a library, not as a stand-alone command-line program the application calls | Large: the main-process module is refactored; the user interface and the channels are unchanged | Sections 9.4 and 9.5 |
| C. Make the engine a stand-alone command-line program | Implement a `hue` with subcommands in C (pull, import, build, run and so on), with `hue-init` becoming one of its subcommands | This repository: implement image pulling (which needs HTTP and TLS), archive extraction, building and job management in C on musl; PolarisTerm: call the command line and parse its output | The largest amount of work; the network and TLS libraries available on the target platform were not verified; every feature of the existing engine has to be rewritten; the file to sign and distribute grows | Large: replaces the implementation approach of the main-process module | Section 9.4; whether there is a need to use HUE outside an Electron application |

**Recommended route.** First do the document corrections of option A and fix the defects of section 7 (as the next version of the runtime), then move the engine logic in two steps as in option B: the first step splits it inside PolarisTerm and adds tests without changing behaviour; the second step moves the core into this repository and refers to it by version. Option C is evaluated when a need arises "to use HUE outside an Electron application".

Option B agrees with the decision records of the company-wide architecture repository: the engine logic enters as the second step, once the layering has been done, at a time to be arranged.

Sections 8.1 to 8.9 below were written on 2026-12-30 as input to a decision for section 8.1 of the requirements document (pending decision D1): whether the engine logic moves into this repository and in what form. They only compare; they do not choose for the owner or the chief architect, and what has to be decided is listed in 8.9. They are based on PolarisTerm commit `ca81710` and ohpcd-runner commit `e08e537`; only code and documents were read, nothing was built and nothing was run on a device. The interface contract concerned is in section 4 of the [continuous integration flow](ci-flow.md).

### 8.1 What the engine logic consists of today

The basis is PolarisTerm commit `ca81710`. The line numbers in this section and in 8.2 refer to that commit, and the repository name is left out of paths.

At this commit `src/main/hue.ts` is 1,598 lines (the 1,578 lines written in the table at the start of section 8 and in section 3.2 of the requirements document are from an earlier commit). Two further modules are used only by `hue.ts` and by unit tests: `src/main/hue-pull-check.ts` (80 lines; fetches the manifest and the config blob by digest and checks registry addresses) and `src/main/hue-task-launch.ts` (28 lines; decides whether a task runs through `hue-init`). Unit tests exist only for these two modules (`tests/unit/hue-pull-check.test.mjs`, `tests/unit/hue-task-launch.test.mjs`); the engine functions in `hue.ts` have no unit tests.

The table lists the engine logic in `src/main/hue.ts` by function. "Lines" is the length of the line ranges, including blank lines and comments.

| Function | Lines | Lines (approx.) | Interfaces, libraries and commands used |
|---|---|---|---|
| Metadata management | types 33-55; paths and reading/writing 57-70; image table 104-107; directory size 108-119; job table 630-632; build cache 1145, 1243; registry list 164-169, 278-284 | 70 | `fs`, `path`, `crypto` (107: the image id is a random string); three JSON files `meta/images.json`, `meta/jobs.json`, `meta/build-cache.json` |
| Pull from an image registry | `ociGet`, `ociToken`, `fetchToFile` 333-382; `huePull` 472-559 | 138 | the global `fetch`; `crypto` (366); `fs` streams (367-379); `fetchVerified` (511, 523; `src/main/hue-pull-check.ts:22`); unpacking from the row "Import from a local archive" |
| Pull from the general artifact repository | `huePullGeneric` 387-451 | 65 | the global `fetch`; `os.release` (409); `fetchToFile` (424); `crypto` (428); local archive import (435) |
| Download from a URL | `huePullUrl` 456-469 | 14 | `fetchToFile` (462); local archive import (465) |
| Import from a local archive | `applyLayer` 121-152; `hueImport` 560-623 | 96 | the system's `tar` (125, 128, 569); `fs` (609: a whole layer is read into memory); `crypto` (610); `shell` (78-92, runs commands through the system shell, 71-76) |
| Build an image | `parseHuefile`, `splitStep`, `hueBuild` 1112-1336; `hueBasePython` 1362-1414 | 278 | `hue-init` (1206); the system's `cp`, `find`, `xargs`, `md5sum`, `ln`, `chmod` (1159, 1184, 1223, 1393-1400); `crypto` (1162); `fs` symlink operations (1245-1330); the image table |
| Run a one-shot task | `buildEnv` 689-736; `HueRunOpts` 738-748; `hueRun`, `hueRunGo` 750-850; job table and temporary directories 627-687; `hueKillJob` 1102-1110 | 230 | `child_process.spawn` (807, started in a new process group); `hue-init` (762); `process.kill` (844, ends the process group); `fs` (771, 822); `setTimeout` (843-846); output handed to the page through `send` (817-830) |
| Open a terminal session | `hueShellEnv` 852-928; session registry 931-979; process tree and resource statistics 981-1100 | 246 | `hue-init` (855, 927); `fs` (886-926, writes the help files); `/proc` (990-1031); `process.kill` (1060); the page event `send` (93-96). It is started in `src/main/index.ts:218-249`, by node-pty (244) |
| Remove an image | `hue:rm-image` 1567-1575 | 9 | the image table; `rm -rf` through `shell` (1573) |
| Reclaim layers that are no longer used | `hueGc` 1338-1360 | 23 | the image table (1342-1344); `dirSize`; `rm -rf` through `shell` (1353); progress lines through `prog` |
| Export an archive | `hueExport` 299-331 | 33 | the system's `tar` (313, 323) |
| File transfer service between a computer and the device | 171-275 | 105 | `http.createServer` (215), listening on all network interfaces (252); `os.networkInterfaces` (178); `fs` streams |
| Settings and test for registry addresses | 277-298 | 22 | `fs`; the global `fetch` (291); `registryBase` (286-288; `src/main/hue-pull-check.ts:66`) |
| Choose a file | `huePickTar`, `huePickFile` 1417-1436 | 20 | Electron's `dialog.showOpenDialog` (1426) |
| Extract `hue-init` | 1438-1478 (`extractSignedBinaries` 1442-1478) | 41 | `__dirname` (1444); `fs` (1470-1471); md5 from `crypto` (1465) |
| Initialisation and IPC channels | `hueInit` 1480-1598 | 119 | Electron's `ipcMain.handle` (1518-1597, 27 channels); `require('node-pty')` (1492); `execSync` (1504-1505, migrates the old location); `orphanSweep` (1512) |

In total: about 650 lines are directly concerned with the four operations of section 4.2 of the continuous integration flow (pull, download, import, unpack, run, remove, reclaim, metadata); about 600 lines serve only PolarisTerm's own interface (build, terminal sessions, export, transfer service, registry address settings, choosing files); about 160 lines are host duties (extracting `hue-init`, initialisation and IPC channels); the rest is the file header, imports and helper functions.

Electron's interfaces appear in only four places: `webContents.send`, which sends events to the page (93-96); the IPC channels of `ipcMain.handle` (1518-1597); the file chooser dialog `dialog.showOpenDialog` (1426); and `__dirname`, used to find files in the application package (702, 1444). In addition `src/main/index.ts` uses `app.getPath('userData')` to decide where things are stored (1577) and node-pty to start terminal sessions (244). The functions that pull, import, unpack, reclaim and remove do not call Electron's interfaces; they report progress only through `prog` and `send` (98-100, 93-96).

The Node standard library and global functions used: `fs`, `path`, `crypto` (`randomBytes` 107, 957; `createHash` 366, 428, 610, 1162, 1465), `child_process` (`spawn` 83, 807, 1206; `execSync` 1505), `http` (215), `os` (178, 409), the global `fetch`, `process.kill` (632, 844, 1060, 1104-1105), `process.platform` (72-73, 763), `process.env` (788, 870, 1197).

Unpacking, copying, deletion and changing permissions are not implemented in Node. The `shell` function hands them to the system shell (`/system/bin/sh -c` on HarmonyOS, 71-92), which runs `tar`, `rm`, `cp`, `chmod`, `mkdir`, `ln`, `find`, `xargs`, `md5sum`, `head` and `ls`. Today's engine therefore depends on how these system commands behave on the device; that matters for option B (section 8.4).

### 8.2 How it maps onto the interface contract

The table shows how the four operations of section 4.2 of the continuous integration flow map onto the functions above, and how today's behaviour differs from the contract. The line numbers are those of 8.1 and refer to `polaristerm src/main/hue.ts`.

| Operation of the contract | What does this work today | How today's behaviour differs from the contract |
|---|---|---|
| Deploy | the four sources: 333-382, 387-451, 456-469, 472-559, 560-623; unpacking 121-152; the image table 104-107 | There is no environment description: images are registered by name and tag in `meta/images.json`, and the id is a random string (105, 107, 545). Digest checks differ by source. The manifest fetched by tag from a registry has no digest to compare with; the manifest chosen from a manifest list, the config blob and the layer blobs are checked against their digests (508, 511, 523, 541). An entry of the general artifact repository is compared after the download only when it has a `sha256` (427-433). An archive downloaded from a URL is not checked (461-462). The digest of the image directory's contents is not computed, there are no deployment records, write permission on the image directory is not removed, and the metadata does not record the version of `hue-init` (33-44) |
| Query | `hue:images` (1520-1526, with `hasSh`), `hue:env-check` (1529-1533), `hue:info` (1519) | It reads the metadata and checks whether a few paths exist; it does not check the SHA-256 of `hue-init`, does not compute the digest of the directory contents again, and its output is not the deployment record of the contract |
| Run | `hueRun`, `hueRunGo` (750-850), `buildEnv` (689-736), the choice of the temporary directory (637-662) | The engine creates the job directory under `hue/tmp/<job id>` in the application data directory (769-771); in the contract the caller supplies it. Output goes to the page and to `hue.log` in the job directory (817-830); in the contract it is passed through to the caller and nothing is logged. The time limit is at most 30 minutes (843-846); the run operation of the contract sets no time limit. There is no result file and none of the contract's exit codes. When `hue-init` is missing the task does not run and the reason is given (762-768), which is close in meaning to exit code 6 of the contract |
| Clean | `hueGc` (1338-1360), `hue:rm-image` (1567-1575), deletion of the job directory when the task ends (839-840), `hueKillJob` and `hue:rm-job` (1102-1110, 1578), the sweep for orphaned jobs at start-up (665-687) | Reclaiming deletes only directories and blobs that no image refers to; temporary files are not removed by age. The result is only progress lines; there is no structured output of what was removed and what was not. There is no "in use" lock; today the main process is the only writer |

Item 8 of section 8 of the continuous integration flow says that the digest handed to the download function is an empty string for the artifact repository and URL sources, so the download step fails. In the code of commit `ca81710` the download function compares only when a digest is given (361, 378), and neither of the two sources gives one (424, 462); the download therefore does not fail, it simply does not check anything at that step. An entry of the artifact repository that also has a `sha256` is compared after the download (427-433). This comes from reading the code and was not verified by running it.

Functions that PolarisTerm's own interface uses and the contract does not have:

| Function | Lines | Relation to the four operations |
|---|---|---|
| Build an image; make an image from the installed Python runtime | 1112-1336; 1362-1414 | `FROM` reads the directory of an existing image (1178-1185); `RUN` uses `hue-init` to run a command inside the directory being built (1206). It shares unpacking with deploy, but the result is a new, writable directory |
| Terminal session; session registry, process tree and resource statistics | 852-1100 | It needs the image directory, the shell and the environment variables, all of which are in the deployment record. It is started by node-pty (`src/main/index.ts:244`), not through the run operation of the engine |
| Export, file transfer service, registry address settings, choosing a file | 171-331, 1417-1436 | Not related to the four operations |
| Job list, job log, end a job | 1102-1110, 1534, 1577-1579 | Ancillary functions of one-shot tasks; the run operation of the contract keeps no jobs |

There are three ways to arrange these functions; which one is chosen has to be settled together with the form (item 6 of 8.9):

1. They stay in the main process of PolarisTerm. Under options A and C the engine is in the main process anyway, so these functions stay as they are. Under option B the main process keeps implementing them in TypeScript and hands only the four operations to the engine program; the cost is that unpacking and the image directory are written in two places (build in the main process, deploy in the engine program), and an image that was built has to be handed to the engine program for registration before continuous integration can use it.
2. They are handed to the engine program as well. The engine program gains subcommands for building, exporting and so on; the cost is roughly half again the work of option B (building and exporting, about 310 lines, are rewritten in the native language).
3. Building stays in the main process, and the steps that touch the image directory go through the engine: the base image comes from the engine's deployment record, and the built image enters the engine's store through "import from a local archive". The cost is one more use of the import operation, to register a built image, and one more item in the contract.

Under all three ways the terminal session stays in PolarisTerm: it takes the image directory, the shell and the environment variables from the output of the query operation, and the engine needs no additional function for it.

### 8.3 Candidate layerings

Options A, B and C below keep the numbering of section 5.2.4 of the continuous integration flow. They are not the same set as options A, B and C in the table at the start of section 8: option B of that table (a library) corresponds to C below, option C of that table (a stand-alone command-line program) corresponds to B below, and option A of that table (keep the status quo) is the case where neither A nor C below is done. The table at the start of section 8 was written on 2026-12-29, before there was a requirement that "the Runner uses the engine"; the comparison below is made with that requirement.

All three options have to follow principle 4 of section 2.3 of the continuous integration flow (the contract does not depend on the form of the engine). So the engine is first divided into layers, and then each option says where it puts them. The compatible parts listed in section 5.5 stay unchanged under all three options.

| Layer | What it does | Corresponding code today (`polaristerm src/main/hue.ts`) |
|---|---|---|
| Source layer | One way of fetching for each of the four sources; it outputs an archive or blobs whose digests have been checked | 333-382, 387-559, 560-623 |
| Content layer | The store: `blobs/` holds archives by content, `roots/` holds unpacked directories by image digest; unpacking (including whiteouts); computing the digest of the directory contents; removing write permission | `applyLayer` (121-152), `ensureDirs` (61-63) |
| Record layer | The deployment records (`deployments/<environment id>`) and how they relate to PolarisTerm's existing image table | the image table (104-107) |
| Operation layer | Deploy, query, run, clean: inputs, outputs, exit codes, idempotence, locks | the part of `hueRunGo` before the start (762-807), `hueGc`, `hue:rm-image` |
| Calling layer | The entry point for the Runner; the entry point for PolarisTerm's interface | the channels of `ipcMain.handle` (1518-1593) |
| Host duties | Taking `hue-init` and the engine program, checking SHA-256, telling the Runner where they are; the interface | `extractSignedBinaries` (1438-1478), `hueInit` (1480-1598); `src/main/runner-host.ts` |

| Layer | A: stays in the main process, with a local interface added | B: a stand-alone program | C: a library; the Runner calls through a local interface |
|---|---|---|---|
| Source layer, content layer, record layer, operation layer | PolarisTerm's main process (TypeScript) | the engine program in this repository (a native language) | the package in this repository (TypeScript), running in PolarisTerm's main process |
| Entry point for the Runner | a local interface of the main process | the command line: one process per operation | a local interface of the main process |
| Entry point for the interface | function calls inside the main process | the main process as a caller of the command line | function calls inside the main process |
| Host duties | PolarisTerm | PolarisTerm (one more program in the package) | PolarisTerm |
| Can the Runner use the engine without PolarisTerm? | no | yes | no |
| How many writers can the store have at once? | one (the main process) | two or more (each engine process is one), so locks are needed | one |

**A. The engine stays in the main process, which gains a local interface for the Runner**

- What is done: the engine in the main process is changed according to the differences in 8.2 so that it implements the four operations; the main process gains an entry point for the Runner. There are three candidates for the transport of that entry point; none has been verified on a device for this purpose:
  1. An HTTP interface on the loopback address. Precedent: the remote access service can listen on the loopback network interface only (`polaristerm docs/security.zh-CN.md:88`), and the main process runs the transfer service with `http.createServer` (`src/main/hue.ts:215-252`). Any local process can connect, so the caller has to be verified: the main process generates a one-time token, hands it to the Runner when starting it, and the Runner sends it with every request.
  2. One end of a socket pair is handed to the Runner as a file descriptor when it is started. Precedent: the identity channel gives descriptor 3 to the Runner in exactly this way (`polaristerm src/main/runner-host.ts:1105-1113`; `docs/architecture.zh-CN.md:126`, `:129`; ohpcd-runner `docs/architecture.zh-CN.md:167`). Only that child process holds the socket, so no further verification is needed; the Runner needs one more argument and one more kind of channel, and the descriptor number cannot be 3 again.
  3. A socket file in the store. Whether a socket file can be created in the application data directory on HarmonyOS, and whether the Runner can connect to it, was not verified.
- Preconditions: the chief architect accepts the contract of section 4 of the continuous integration flow; the Runner side settles where it hooks in (section 5.2.2 of the continuous integration flow); the PolarisTerm side agrees to add an entry point to the main process and chooses the transport.
- Risks: the entry point is unavailable while the main process is not running (the Runner is started by the main process, so in practice the two exist together); the main process holds the Runner's registration identity (`polaristerm docs/architecture.zh-CN.md:121`), and every added entry point widens what the main process exposes; the engine logic stays in PolarisTerm's repository, outside the test coverage of this repository; the Runner cannot use the engine without PolarisTerm.
- Effect on the existing security measures: one more local entry point, whose verification has to be designed; the existing `ipcMain.handle` channels are unchanged.

**B. The engine becomes a stand-alone program that both PolarisTerm and the Runner call**

- What is done: this repository implements a program with subcommands (deploy, query, run, clean) that is built and signed like `hue-init` and taken by "version + SHA-256" (REQ-10 and REQ-14 of the requirements document). PolarisTerm and the Runner both start it as a child process and read its standard output. Starting a native program from the main process is existing practice on this platform: the main process starts `hue-init` (`polaristerm src/main/hue.ts:807`) and the embedded Runner (`src/main/runner-host.ts:703`, `:1105-1113`). "An application cannot start a Node.js program as a child process" (`docs/known-limitations.zh-CN.md:63`) restricts Node programs, not native executables. There are two precedents for where the program sits in the package: the embedded Runner sits under `libs/arm64-v8a/` and is declared in the module manifest (`tools/embed-runner.js:16-18`, `:235-238`); `hue-init` sits in the resource directory and is copied to the user's home directory when the application starts, before it is run (`src/main/hue.ts:1438-1478`).
- Preconditions: section 8.1 of the requirements document settles on "move it in and make it a stand-alone engine program"; the implementation language is settled (8.4); building, signing and releasing are arranged (sections 8.3, 8.11 and 8.12 of the requirements document); the Runner side settles where it hooks in; the PolarisTerm side agrees to replace the implementation in its main process with a caller and settles how its interface functions are arranged (8.2).
- Risks: the largest amount of work; several behaviours of the native implementation are unverified on this platform (8.4); the old and the new implementation coexist while PolarisTerm replaces the one in its main process; two callers write to the store at once, so locks have to be implemented; the release process and the take-on record gain one more artifact, and the package grows.
- Effect on the existing security measures: the engine runs with the permissions of the user who started it, as today; the program carries a code signature, so callers can check its SHA-256; when the Runner starts it directly, the main process is not involved.

**C. The core of the engine becomes a library that PolarisTerm references; the Runner still calls through a local interface**

- What is done: the source layer up to the operation layer become a TypeScript package in this repository; PolarisTerm's main process references the package, and `hue.ts` keeps only the interface adapter and the entry point for the Runner; the Runner calls it the same way as under A.
- Preconditions: section 8.1 of the requirements document settles on "move it in and make it a library", or, although that is not settled, the chief architect agrees to extract the core this way first; the PolarisTerm side settles how it references the package (today the two repositories pass only binary files by "version + SHA-256", `polaristerm deps/hue.json:8-26`; there is no precedent for passing a source package or referencing it through a package manager); the continuous integration of this repository has to gain a Node build and tests.
- Risks: the same entry point and verification questions as A; the Runner cannot use the engine without PolarisTerm; behaviour may change during the split, and `hue.ts` has no unit tests today, so a baseline has to be recorded first; the version of the package has to correspond to the version of PolarisTerm.
- Effect on the existing security measures: the same as A.

### 8.4 Implementation language for option B

Only option B needs an implementation language. `hue-init` is unchanged under all three options (apart from the `--version` suggested in section 4.3 of the continuous integration flow), so an engine written in Go means that the repository holds `hue-init` in C and the engine in Go.

| Matter | C | Go |
|---|---|---|
| Existing precedent | `hue-init` is cross-compiled with the OpenHarmony SDK that comes with DevEco Studio, with musl as the C library (`scripts/build.sh:64-106`, `:200`, `:275`); the artifact is 27,072 bytes and depends only on `libc.so` (section 2.8; `polaristerm deps/hue.json:14`) | ohpcd-runner uses only Go's standard library (ohpcd-runner `scripts/build.sh:2`; `docs/architecture.zh-CN.md:11`) and is built with `GOOS=linux GOARCH=arm64 -tags ohos` and `CGO_ENABLED=0` (`scripts/build.sh:22`, `:54`; `docs/architecture.zh-CN.md:222`); the program in the package is 9,502,880 bytes (`polaristerm deps/runner.json:12`) |
| Signing | the `--sign` option of the build script, using DevEco Studio's `binary-sign-tool`; no permission file is passed (`docs/build.md:66`) | `scripts/sign-ohos.sh` uses the same tool and also writes a permission section that declares the network permission (ohpcd-runner `scripts/sign-ohos.sh:2`, `:18`; `scripts/ohos-perm.json:1-5`) |
| Behaviour checked on this platform | PolarisTerm uses `hue-init` on devices, and its code comments record results measured on a device (`polaristerm src/main/hue.ts:28-29`, `:739-741`); the records of this repository contain no result of running the tracing part on the target platform (`docs/ci-gap.md`, section 2, G-10) | The Runner has been checked on a HarmonyOS computer for registration, taking jobs, checking out a source archive through the GitHub API, compiling and running a C++ program, and reporting step status and logs (ohpcd-runner `docs/architecture.zh-CN.md:252`). Checking out a source archive is exactly a download over HTTPS on the device followed by unpacking with `archive/tar` and `compress/gzip` and writing directories (`internal/executor/ciactions_archive.go:8-9`, `:77`) |
| What the engine needs and the language provides | only the C library. HTTP, TLS, JSON, SHA-256 and reading tar archives all have to be written or taken from third-party code; this repository has none of it today | the standard library has all of it: `net/http`, `crypto/tls`, `crypto/sha256`, `encoding/json`, `archive/tar`, `compress/gzip`, `os/exec`. The non-test code of the Runner already uses the HTTP, TLS and SHA-256 parts (`pkg/protocol/client.go:10-11`, `:19`; `internal/task/fetch.go:9`, `:14`) |
| Build and continuous integration | the same as `hue-init`: it needs the DevEco Studio SDK, so the continuous integration of this repository cannot compile it (`.github/workflows/ci.yml:17-19`); on the host only syntax checks and unit tests are possible | cross-compiling does not need DevEco Studio; only signing does. Whether Go 1.27 (ohpcd-runner `go.mod:3`) is available on the hosted runner was not checked |
| Size of the artifact | the same order as `hue-init`, unless a TLS library is brought in | the same order as the Runner (about 10 MB) |

What has not been verified, by language (item 14 of section 8 of the continuous integration flow is the first Go item):

Shared by both languages:

1. Unpacking image layers. Today the system's `tar` does it (`polaristerm src/main/hue.ts:128`). Image layers have to keep permission bits, symbolic links and hard links, and whiteouts have to be handled. The Runner's unpacking normalises permissions to 0644 or 0755 and rejects hard links and device files (ohpcd-runner `internal/executor/ciactions_archive.go:38`), so it cannot be copied as it is. Whether unpacking written for the engine produces the same result as `tar` on this platform has not been verified.
2. Removing write permission. The image directory is under the application data directory; whether the file system there responds as expected to removing write permission has not been verified. This does not depend on the language; all three options need it.
3. Device files. Device files in an image would be created with the application's permissions; how the current unpacking through `tar` treats them was not checked.

For C:

4. An HTTP library and a TLS library available on the target platform (section 10, item 9). One way to need less: the engine program does not use the network, the callers download and check digests, and the engine handles local archives only. The cost is that the registry, artifact repository and URL sources of the contract then have to be implemented by PolarisTerm and by the Runner separately, or the contract keeps only the local archive source.
5. Where the JSON and SHA-256 implementations come from; building and signing on musl gain one more artifact.

For Go:

6. Unpacking image layers with `archive/tar` while keeping permission bits and links (item 14 of section 8 of the continuous integration flow).
7. From where a program with a permission section can be started. The Runner is started from `libs/` in the package, `hue-init` from the user's home directory; neither has a precedent in the other's situation.
8. Root certificates. The Runner has a self-check that reports where the root certificates come from (ohpcd-runner `docs/deployment.zh-CN.md:276-283`); whether the engine reads the same root certificates when it contacts an image registry was not checked.
9. Process groups, ending a process group, waiting for `hue-init` to exit and taking its exit code. The Runner's practice can be used as a reference (ohpcd-runner `internal/isolation/workspace.go:281-285`); it has not been verified in the engine.
10. Every operation starts a Go program; how long that takes on a device has not been measured.

### 8.5 Effort for each option

Sizes: **small**, one repository, at most about 300 lines changed, no new module; **medium**, one repository, one or two new modules, or about 300 to 1,500 lines changed; **large**, a new program or a rewrite of the existing implementation (more than about 1,500 lines), or a change to the build, signing or release process, or a change to the core path of more than two repositories. The estimates rest on the line counts of the existing code, the number of new modules and the size of similar modules; they are not measurements.

**Option A**

| Step | Repository | What is done | Size | Basis |
|---|---|---|---|---|
| A-1 | PolarisTerm | split `hue.ts`: separate the interface events from the engine functions without changing behaviour | medium | calls to `prog` and `send` are scattered through about 650 lines of engine functions (`polaristerm src/main/hue.ts:93-100`); there are no unit tests to use as a baseline, so they have to be written first |
| A-2 | PolarisTerm | change the engine to the contract: validating the environment description, mandatory digests, the digest of the directory contents, removing write permission, deployment records, exit codes and JSON output, the lock of the run operation | large | about five new modules, estimated at 800 to 1,200 lines; of what the contract requires, only the digest checks when pulling and the unpacking exist today |
| A-3 | PolarisTerm | the local interface for the Runner: transport, verification of the caller, routing of the four operations | medium to large | one or two new modules, estimated at 300 to 600 lines; the identity channel can serve as a reference (`polaristerm src/main/runner-channel.ts`, 126 lines) |
| A-4 | PolarisTerm | when starting the Runner, hand it the way to call the engine and the location and SHA-256 of `hue-init` | small | a change to the start-up arguments (`polaristerm src/main/runner-host.ts:341-342`, `:1105-1113`) |
| A-5 | Runner | the caller of the local interface: deploy, query | medium | one new package, estimated at 300 to 500 lines; on the Runner side the identity channel is `internal/identchan/` (7 files, about 1,300 lines including tests) |
| A-6 | this repository | test vectors for the digest of the directory contents and conformance cases for the four operations (items 2 and 3 of 8.7) | medium | new test data and scripts |
| A-7 | this repository | `hue-init --version` | small | one change in `runtime/hue_init.c`, with the documents updated |

**Option B**

| Step | Repository | What is done | Size | Basis |
|---|---|---|---|---|
| B-1 | this repository | the engine program: source layer, content layer, record layer, operation layer, command line | large | estimated at 2,000 to 3,000 lines in Go and more than 4,000 lines in C (8.4); the corresponding TypeScript implementation today is about 650 lines, but unpacking, downloading, JSON and digests all rely on system commands and the standard library |
| B-2 | this repository | one more artifact in the build, signing and release process; compiling and testing the engine in continuous integration | medium | `scripts/build.sh`, `docs/release.md` and `.github/workflows/ci.yml` all change |
| B-3 | PolarisTerm | one more program embedded in the package; one more entry in the take-on record and the take-on script | medium | `deps/hue.json`, `tools/stage-hue.ps1`; the embedding follows the practice for the embedded Runner or for `hue-init` |
| B-4 | PolarisTerm | the main process calls the engine program for the four operations; the interface is unchanged | large | the corresponding about 650 lines of `hue.ts` become a caller; building, exporting and the other functions are arranged as in 8.2 |
| B-5 | Runner | check the SHA-256 of the engine program, start it for each operation, parse the output | medium | one new package, estimated at 200 to 400 lines; each operation is one process, so no standing connection is needed |
| B-6 | this repository | conformance cases | medium | the same as A-6 |

**Option C**

| Step | Repository | What is done | Size | Basis |
|---|---|---|---|---|
| C-1 | this repository | the TypeScript package: source layer up to operation layer, and the changes to the contract | large | the same work as A-1 and A-2, done in this repository; this repository gains a Node build and tests |
| C-2 | this repository | how the package is packed and taken on | medium | no precedent (the preconditions of C in 8.3) |
| C-3 | PolarisTerm | reference the package; `hue.ts` keeps only the interface adapter | large | the same split as A-1, plus the change to how the package is referenced |
| C-4 | PolarisTerm | the local interface for the Runner | medium to large | the same as A-3 |
| C-5 | Runner | the caller of the local interface | medium | the same as A-5 |

**Summary**

| Option | This repository | PolarisTerm | Runner | Steps that have to be finished before the continuous integration flow can run |
|---|---|---|---|---|
| A | medium | large | medium | A-1 to A-5 |
| B | large | medium to large | medium | B-1, B-2, B-3, B-5; B-4 can wait until the flow runs |
| C | large | large | medium | C-1 to C-5 |

For all three options the work on the Runner side counts only the part that calls the engine. Where the Runner hooks into the execution path is not settled yet (section 5.2.2 of the continuous integration flow), and that work is not in the table.

Under option B, B-4 can wait only on this condition: before the flow runs, PolarisTerm merely puts the engine program into the package and hands it to the Runner (B-3), while its own interface keeps using the old implementation in the main process. How the two implementations stay out of each other's way while they coexist (separate stores, or the new engine leaves directories alone that are not its own) has to be settled in the design of B.

### 8.6 Migration steps and their order

**What has to be done first whichever option is chosen in the end.** Finalising the contract; the algorithm and test vectors for the digest of the directory contents; conformance cases for the four operations; the format of the deployment record; the division of the store into directories; `hue-init --version`. These are items 1 to 5 of 8.7.

**Doing A first to get the flow running and doing B later is feasible.** Both implement the same contract. The Runner's place in the execution path does not depend on the form: deploy before the first step of the job, start each step directly through `hue-init`, and let the Runner delete the task directory when the job ends. PolarisTerm's interface is unchanged. What is replaced when moving from A to B is A-2 (the TypeScript implementation of what the contract adds), A-3 (the local interface) and A-5 (the Runner's caller of the interface). What is kept is the contract, the test cases, the record format, where the Runner hooks in, and the way PolarisTerm hands the engine and `hue-init` to the Runner (what it hands over changes from "the address of the entry point and a token" to "the path and SHA-256 of the program", a similar shape).

**Where earlier work would be wasted, and how to avoid it while doing A:**

| What would be wasted | How to avoid it while doing A |
|---|---|
| If the deployment records and the store are designed in the main process's own manner (for example merged into `meta/images.json` and registered by tag), the engine program of B cannot use them, and the state already on devices has to be migrated | From the start A writes `deployments/<environment id>` and names image directories by image digest, as the contract lays out |
| If the digest of the directory contents uses behaviour specific to JavaScript (the sort order, the format of the permission bits), the implementation in B computes different values, and after the upgrade existing deployments fail the check | the algorithm is fixed in this repository by test vectors, and both implementations have to pass the same vectors |
| If the run operation of A is implemented in the main process and used by the Runner, the output forwarding, the process group and the result file all have to be rewritten when moving to B | the Runner starts `hue-init` directly, as section 3.5 of the continuous integration flow suggests, and the run operation is not put on the mandatory path of A |
| If PolarisTerm's interface under A keeps bypassing the four operations and changing the store directly, then under B the interface also has to go through the engine program, or the same store has two writers | under A the interface also performs import, removal and reclaiming through the four operations, only without going through the local interface |
| Building looks up the image table by tag and gets a directory with a random id (`polaristerm src/main/hue.ts:1178-1185`); the engine program of B has no such table | use the third way of 8.2, where building takes its base image from a deployment record; or keep the image table under B as the index of the interface |

**Doing C first and B afterwards does not pay.** The TypeScript core of C has to be replaced wholesale by the native language under B; only the tests written during the split and the contract documents survive. If B is a possible final choice, C is not a path towards B.

Comparison of the three routes (which one to take is item 3 of 8.9):

| Route | Order | When the continuous integration flow can run | Risk of waste |
|---|---|---|---|
| 1: A first, then B as decided | now: the items of 8.7; then A; if section 8.1 of the requirements document settles on B, then B | once A is finished | with the constraints of the table above, only A-2, A-3 and A-5 are replaced when B is done |
| 2: B directly | now: the items of 8.7 and the verification of 8.4; then B | once the deploy and query operations of B work and the Runner's caller is finished | the engine implementation is not wasted; but the flow starts latest, because it waits for the decision on the form and for the verification of the language |
| 3: C first | suitable only when the decision in section 8.1 of the requirements document leans towards a library | once C is finished | if B is done afterwards, the core of C-1 is replaced wholesale |

### 8.7 What can start now

None of the following waits for the decision in section 8.1 of the requirements document. Items N-1 to N-5 of section 3.1 of the [current state, gap list and development plan](ci-gap.md) are not repeated here.

| No. | What is done | Where | Preconditions | Size |
|---|---|---|---|---|
| 1 | finalise the contract: the fields of the environment description, the inputs, outputs and exit codes of the four operations, the division of the store (sections 4.1 and 4.2 of the continuous integration flow) | `docs/ci-flow.*.md` | a review within this product line | small |
| 2 | the algorithm for the digest of the directory contents: state that entries are sorted by byte order, the format of the permission bits and how symbolic links are written, and give a set of test vectors (a set of files and the expected digest) | test data in this repository; the reference implementation can be a Python script, in the same environment as the scan script | reviewed by the party that implements the algorithm (section 4.4 of the continuous integration flow) | medium |
| 3 | conformance cases for the four operations: for each operation the inputs, the expected exit code and the fields the output must contain, written as data files; any implementation can run them through a small driver (one driver for the interface of option A and one for the command line of option B) | `tests/` | item 1 | medium |
| 4 | `hue-init --version`: print the version of the runtime and the version of the interface, exit with 0 (section 4.3 of the continuous integration flow) | `runtime/hue_init.c`; section 2.4; A-05 of the requirements document | it goes through the change process of the runtime (REQ-16: update the documents, tell PolarisTerm in advance); first check that it does not conflict with the changes of the fix plan | small |
| 5 | the format of the deployment record (`hue.deployment/1`) and a table matching its fields to those of PolarisTerm's existing image table | a document in this repository | none | small |
| 6 | verification of items 1 to 3 and items 6 and 7 of 8.4: unpack an image layer with own code, remove write permission, find from where a program with a permission section can be started | experiments on a device; no program in the repository is changed | a HarmonyOS computer and signing material (sections 8.11 and 8.12 of the requirements document); or they join the arrangement of device testing in this product line | medium |

Items 2 and 3 are the main part of what keeps its value when A is done first and B later: they fix in this repository, independently of the implementation language, what an implementation has to compute and has to answer.

### 8.8 Risks and unverified matters

Risks:

1. **There is no behavioural baseline.** The engine functions of `hue.ts` have no unit tests (8.1); when they are split, changed or rewritten, changes in behaviour can only be found by checks on a device.
2. **Several writers on one store.** Under option B several jobs of the Runner and PolarisTerm may use the store at the same time, so locks have to be implemented. Under options A and C the main process is the only writer, but while a `hue-init` process started directly by the Runner is reading the image directory, the clean operation may delete an image or an archive that is in use (section 4.2.4 of the continuous integration flow already points this out).
3. **Today's behaviour differs from the contract in many places** (8.2). Once digests are mandatory, the present pulling by tag, pulling from the artifact repository without a digest and downloading from a URL are all unusable on the path of the contract; the interface either keeps its old paths for them or changes them to require digests.
4. **Coexistence and upgrades.** When A is done first and B later, deployment records already on devices have to remain usable by the engine program of B; under option B the old and the new implementation have to stay out of each other's way while they coexist (8.5).
5. **The versions of three repositories have to fit together.** The Runner's caller, the way PolarisTerm hands over the engine and the version of the engine have to correspond; taking artifacts by "version + SHA-256" detects a mismatch, but upgrading any one of the three alone stops the flow until the other two catch up.
6. **Limits of the platform are unverified** (8.4). "Removing write permission" does not depend on the language or the form; if it does not hold, the goal of reproducibility lacks one of its checks.

Unverified matters:

1. Only code and documents were read; nothing was built and nothing was run on a device. Line numbers refer to PolarisTerm `ca81710` and ohpcd-runner `e08e537`; while they were being checked the commit of PolarisTerm moved from `055a73d` to `ca81710`, and this document follows the latter.
2. The effort figures are estimates from line counts and module counts, not measurements.
3. Whether the three transports of option A are feasible for this purpose. An HTTP service on the loopback address and a socket pair each have a precedent, but for other purposes; a socket file has none.
4. The items listed in 8.4.
5. Under option C, how PolarisTerm references a TypeScript package; whether Node and Go 1.27 are available on the hosted runner.
6. When the engine program needs the network, how the permission section has to be written at signing time so that it does not exceed the permissions the host application package has applied for (ohpcd-runner `scripts/sign-ohos.sh:18`); which permissions the module manifest of PolarisTerm has applied for was not checked.
7. Whether devices can reach image registries and the general artifact repository (already listed in section 8 of the continuous integration flow).

### 8.9 What has to be decided

This document only provides a comparison for section 8.1 of the requirements document (section 9.4 is its counterpart in this document) and does not change that item. The matters related to it that need a decision:

| No. | What has to be decided | Who decides | The input in this document |
|---|---|---|---|
| 1 | whether the engine logic moves into this repository and in what form (section 8.1 of the requirements document, pending decision D1) | the owner; the chief architect advises on the layering | the comparison in 8.3, the effort in 8.5 |
| 2 | if B is chosen: the implementation language; whether the engine program does only the four operations or also building and exporting; where the program sits in the package | led by the chief architect, settled before this product line implements | 8.4; the three ways of 8.2; the two precedents under B in 8.3 |
| 3 | whether to do A first to get the flow running and B later, or to do B directly; whether C is done at all | the owner (cost and direction), the project manager (scheduling) | the three routes and what keeps its value, in 8.6 |
| 4 | under option A or C, the transport of the local interface and the verification of the caller | settled together by the PolarisTerm line and the Runner line; this product line provides the contract | the three candidates under A in 8.3 |
| 5 | under option C, how the package is handed to PolarisTerm to reference | the PolarisTerm line | the preconditions of C in 8.3 |
| 6 | how the interface functions of PolarisTerm, such as building and exporting, are arranged | settled together with item 1; implemented by the PolarisTerm line | the three ways of 8.2 |
| 7 | whether items 2 to 6 of 8.7 are done, by whom and when | the project manager | 8.7 |

## 9. Matters for the owner or the chief architect to decide

### 9.1 Whether HUE is to be a security boundary

- **Background.** HUE is not a security boundary today: programs run with the application's own privileges (`polaristerm/docs/security.zh-CN.md:108`), and several system directories and the real home directory are accessed under their original paths (section 7.3). The image specification nevertheless uses isolation terms such as "blocked" and "rejects writes" (`docs/image-spec.zh-CN.md:92`, `148`), so readers will assume there is isolation.
- **Options.** (1) State clearly that it is not a security boundary: the documents describe the boundaries as they are, and the isolation terms in the specification are changed into descriptions of the current state. (2) Make it a security boundary: path normalisation, handling of symbolic links, all system calls that take a path and a deny list have to be added, together with a threat model and tests; rewriting paths with ptrace has an inherent ceiling, and whether the requirement can be met has to be assessed first.
- **Recommendation.** (1). The place of HUE is a compatibility layer that lets software from images run on the device; jobs that need isolation should use another mechanism.
- **Effect of leaving it undecided.** The documents cannot say which line to take; every new feature reopens the argument about how much isolation is meant; users who rely on the specification may expose files to jobs that should not be exposed.

### 9.2 Which side is authoritative when the specification and the code disagree

- **Background.** The image specification was finalised on 2026-10-15 (`docs/image-spec.zh-CN.md:3`), while the header of `hue-init` calls itself v2 of 2026-10-16 (`runtime/hue_init.c:1`). Most of the disagreements listed in section 6 are cases where the specification describes an approach that was later not implemented or was changed.
- **Options.** (1) The code is authoritative and the image specification is rewritten: the translation rules are maintained only in the description of how the runtime works and in this document, and the specification keeps only the directory layout, the format and the platform constraints of images. (2) The specification is authoritative and the code is changed to implement what it describes. (3) Both are kept, each with a note.
- **Recommendation.** (1). The parts of the specification that were not implemented (whiteout markers of the overlay, overriding `/etc`, blocking) move to a "planned" section or are removed.
- **Effect of leaving it undecided.** People who make images prepare `etc/` as the specification says and it is never used; new developers have to read the code to learn the real behaviour; the disagreements in section 6 keep growing as the two sides change separately.

### 9.3 Whether the shim is kept or removed

- **Background.** `libhueshim.so` is compiled, checked and shipped, but not loaded when jobs run (section 2.7), and it carries known defects (section 7.1, D).
- **Options.** (1) Remove it from the artifacts: the build script no longer compiles it, `deps/hue.json` of PolarisTerm records only `hue-init`, and the documents are changed accordingly. (2) Keep the source but do not compile it by default, as an optional artifact. (3) Keep the status quo.
- **Recommendation.** (1). It has been confirmed that `LD_PRELOAD` is not available on this platform (`docs/image-spec.zh-CN.md:13`), and there is no path that uses the shim.
- **Effect of leaving it undecided.** Every package carries a file that is not used; the build and the check have one item more; the space the shim takes in the documents makes readers believe there are two mechanisms.

### 9.4 How the engine logic enters this repository

- **Background.** The engine logic is in `hue.ts` of PolarisTerm (1,578 lines), connected to this repository only by "version plus SHA-256" (the decision records of the company-wide architecture repository). The owner's direction is binary form, like the runner, integrated by other applications.
- **Options.** A, B and C of section 8.
- **Recommendation.** B, in two steps; the interface of `hue-init` keeps the compatible parts of section 5.5 unchanged.
- **Effect of leaving it undecided.** This repository continues to hold only the three C source files and the one header file of the runtime; `hue.ts` keeps growing inside PolarisTerm, and the cost of splitting it grows with it.

### 9.5 How fixes of runtime defects are released

- **Background.** Fixing the defects of section 7.2 changes which files programs see, which is a change of behaviour. Every change requires signing again and updating the SHA-256 recorded in `deps/hue.json` (`polaristerm/deps/hue.json:9-25`); checks on a device can only be done on a computer that has the development tools, the signing material and a device (the decision records of the company-wide architecture repository).
- **Options.** (1) Collect the fixes into the next minor version (0.2.0), with one signing, one check on a device and one update of `deps/hue.json`. (2) Fix and release each one separately.
- **Recommendation.** (1). Fix the telling of an entry from a return first (section 7.2, item 9), then complete the system calls that take a path (section 4).
- **Effect of leaving it undecided.** The defects stay in the version that has been distributed; the gap between the image specification and the code cannot close.

### 9.6 Which record of where images are stored is authoritative

- **Background.** The image specification gives two places (`docs/image-spec.zh-CN.md:53-62`); PolarisTerm actually stores them under `hue/` in the application data directory (`polaristerm/docs/security.zh-CN.md:108`); the atlas of the company-wide architecture records this as unresolved.
- **Options.** (1) The implementation of PolarisTerm is authoritative and the specification is changed. (2) PolarisTerm is changed to match the specification.
- **Recommendation.** (1). The `.hue/<tag>/` under the user's home directory in the specification is the location before the migration (`polaristerm/src/main/hue.ts:1477-1479`).
- **Effect of leaving it undecided.** This item stays open in the atlas.

## 10. What was not verified

1. Nothing was built and nothing was run on a device: every statement in this document about the behaviour of `hue-init` comes from reading the code.
2. The actual effect on a device of the call to `PTRACE_GET_SYSCALL_INFO` (section 2.3), and whether the C library on the target platform returns the kernel's value unchanged.
3. Whether children created by `vfork` or `posix_spawn` are traced, and how the C library of the target platform implements them.
4. Which system call each C library function actually issues (section 4).
5. How absolute symbolic links and paths containing `..` actually behave on a device.
6. When the scratch area cannot be written.
7. How executables in an image find the libraries they depend on, on the device (how the `LD_LIBRARY_PATH` set by PolarisTerm relates to the image layout).
8. Whether images are distributed read-only: the specification requires write permission to be removed after deployment (`docs/image-spec.zh-CN.md:61`, `147`); the main-process code of PolarisTerm has no such step, and other steps were not verified.
9. Which HTTP and TLS libraries are available on the target platform (the premise of option C in section 8).
10. The actual path of the application data directory on the device, and whether the device storage path in the specification is the same.
11. What actually happens when the toggle table holds more than 64 entries.
12. Whether other ohpcd repositories refer to HUE: the statement in section 1 comes from the search made for this document. In the tracked files of the seven related repositories (ohpcd-runner, ohpcd-platform, ohpcd-artifacts, ohpcd, ohpcd-ai, ohpcd-ci and ohpcd-kernel) it searched for the keyword `hue` (case-insensitive, whole word) and for `hue_meta`, `hue-init`, `ohpcd-hue`, `HUE 镜像` and `HUE 容器`, then read every hit: lines that merely contain these letters, such as colour hues and checksums, are not counted as references. Only ohpcd-platform and ohpcd-artifacts refer to HUE, as described in section 1; the other five do not. The search did not cover untracked files, and did not cover application repositories other than PolarisTerm.
13. The line numbers in this document and the truth tables of section 3 correspond to commit `8ee8462`, that is, the code after the path translation part was split and batch 1 of the fix plan was carried out; the line numbers of `runtime/hue_path.c` have been matched again against commit `d5b05ed` (after fix 3.15 of the fix plan was carried out), and between these two commits only the content of line 268 of `runtime/hue_init.c` changed, so its line numbers are not affected. The remaining fixes of the fix plan (from 3.7 on) change `runtime/hue_init.c` and `runtime/hue_path.c` again when they are carried out, and the line numbers will have to be matched again then.
14. The result of continuous integration on the hosted runner: the ten commands of section 7.2, item 13 have only been run one by one on this machine; the local `main` has not been pushed, so the result on the hosted runner has not been seen yet.
15. How `hue-init` behaves on a device when the value of an environment variable does not fit (sections 2.4 and 2.6, section 7.2, item 14): on this machine only the return value of `load_config`, the values it reads and the lines it prints were checked (unit tests E-28 to E-30), together with the syntax check of `runtime/hue_init.c` (including the check of the return value on line 268); `hue-init` was neither compiled nor run on a device, so exit code 1 and the line on standard error were not verified on a device.
