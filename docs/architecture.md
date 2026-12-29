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
- Not a command-line tool: `hue-init` has a single form of use and no subcommands (`runtime/hue_init.c:13`, `264-267`).
- Not a security boundary: it does not change the identity or privileges of a process and has no namespaces, mount points or chroot; several system directories and the real home directory are handed to the kernel under their original paths (section 7.3). The documentation of PolarisTerm also states that "the HUE environment runs with the application's own privileges" (`polaristerm/docs/security.zh-CN.md:108`).
- AArch64 only: the code uses `struct user_pt_regs` and `asm/ptrace.h` (`runtime/hue_init.c:45`, `55`, `216`, `255`), and its system call numbers are the AArch64 ones (`runtime/hue_init.c:80-93`).
- Not compiled in continuous integration: `.github/workflows/ci.yml:20-32` runs ten commands that check the syntax, the usage output and the exit codes of the build script, scan the committed files, run the tests of the scanner and the host-side unit tests, check the syntax of `runtime/hue_init.c` and of the shim, and check that the Chinese and English documents are paired (section 7.2, item 13).

**Relation to the other ohpcd repositories.** There is no code relationship with ohpcd-runner: HUE does not occur in its tracked files. ohpcd-artifacts and ohpcd-platform do refer to HUE: the artifact manifest has an `image` category (described as "HUE images") and its version entries carry a `hue_meta` field; when the engine of PolarisTerm pulls an image from the artifact repository it reads the shell and the environment variables from `hue_meta` (`polaristerm/src/main/hue.ts:390`, `432-438`). These two are conventions of the artifact manifest, not calls into the code of this repository (the search is described in section 10, item 12).

## 2. Parts and how they run

### 2.1 How hue-init starts

<!-- Start-up and trace options: runtime/hue_init.c (main, lines 263-297). -->
1. Without a command it prints the usage and exits with code 1 (`runtime/hue_init.c:264-267`).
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
| `dist/hue-init` | `runtime/hue_init.c`, `runtime/hue_path.c` | `--target=aarch64-linux-ohos`, `--sysroot=<the SDK's sysroot>`, `-O2` | `scripts/build.sh:200`, `275` |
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

PolarisTerm depends on the following; changing any of it means changing PolarisTerm at the same time and building a new package:

1. The command line `hue-init <command> [args...]`, and the exit code convention: the exit code of the first child, or 128 plus the signal number when it is killed by a signal (`runtime/hue_init.c:11`, `13`).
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
