# Fix plan for the defects and limits of the HUE runtime

[English](fix-plan.md) | [简体中文](fix-plan.zh-CN.md)

This document is a fix plan for the defects and limits listed in section 7.2 of the [current-state architecture](architecture.md), for the problem with the `PTRACE_GET_SYSCALL_INFO` call described in its section 2.3, and for the current behaviours F-01 to F-13 listed in section 9 of the [test plan](testing.md). It is meant for development to carry out once the build machine has been chosen. It is a plan only: nothing was built, and nothing was run on a device.

**Version and line numbers.** Every "line number" in this document is a line number in one of the following commits: a line number of `runtime/hue_init.c` (the tracing part) is written `H:line`, and line numbers of `runtime/hue_shim.c` are written `S:line`; the line numbers of these two files refer to commit `8ee8462` of this repository (up to `d5b05ed` only the content of line 268 of `runtime/hue_init.c` changed, so its line numbers did not move); a line number of `runtime/hue_path.c` (the path translation part, where `load_config`, `translate_path` and `reverse_translate` are) is written `P:line`, and these line numbers refer to commit `d5b05ed`, that is, the code after fix 3.15 was carried out: `load_config` occupies lines 25 to 61, and every function after it moved down by 22 lines. The first version of this document was based on `f211261`, when the three path translation functions were still in `runtime/hue_init.c`; after the split (batch 0) and batch 1 were carried out, the line numbers were matched again against `8ee8462`, and the bases that concern these three functions were rewritten as `P:line`; after 3.15 was carried out, the `P:line` references were matched again against `d5b05ed`. `.github/workflows/ci.yml` was changed after `8ee8462` (the fifth wave); its line numbers in this document refer to `3bc8be7`. The list of problems in section 2 describes each problem as it was found; the "problem" paragraph of 3.15 and Appendix A.5 likewise describe the situation before 3.15 was carried out, and the line numbers marked "before the fix" there are line numbers of `runtime/hue_path.c` before the fix, not `P:line`. The items that have been carried out are marked "carried out" both in the table and in the corresponding sections of section 3.

**Nothing was verified on a device.** This computer has no build machine and no device, and a `hue-init` for the target platform cannot be compiled here (the x86_64 headers have no `struct user_pt_regs`); with `tests/stub/asm/ptrace.h` in its place it can be linked into an x86_64 program, but its trace loop rewrites no path on x86_64; see section 9. To rely less on inference, four small programs were run on this computer (x86_64, Linux kernel 7.0, glibc) to reproduce the behaviour **on the kernel side** of: the return value and write range of `PTRACE_GET_SYSCALL_INFO`; whether children of `vfork` and `posix_spawn` are traced automatically; which mapping the address 64 KiB below the stack pointer falls into; and what `read_string` returns when a read fails part of the way through. The ptrace interface and the kernel's decisions do not depend on the processor architecture, but the version and configuration of the device kernel were not verified. The sources of the four programs are in Appendix A.

## 1. Conventions

### 1.1 The five pending decisions

The five matters in the table below wait for the owner or the chief architect. The fixes in this document fall into two parts: section 3 does **not depend** on them, section 4 **waits** for them.

| ID | The matter | Where it is raised |
|---|---|---|
| D-1 | Which computer does the build and the signing | Test plan 7.1; requirements 8.3 |
| D-2 | Whether downloading a cross toolchain is allowed | Test plan 7.2 |
| D-3 | Whether HUE is to be a security boundary | Architecture 9.1 |
| D-4 | Which side is authoritative when the specification and the code disagree | Architecture 9.2 |
| D-5 | How the fixes are released (together in one minor version, or one by one) | Architecture 9.5; requirements 8.3 |

Two further matters are not among the five but affect individual items: whether `libhueshim.so` is kept or removed (architecture 9.3, requirements 8.2), and how continuous integration is arranged (test plan, section 6).

### 1.2 Classification and severity

- **Classification** has three values. A **defect** is code that does not do what the documents or the design intent say. A **limit** is a boundary of the current approach that the documents state, or should state. **As designed** means the behaviour is what was intended.
- **Severity** has three values. **High**: can make a job produce wrong results or corrupt data, or lets a program bypass path translation entirely. **Medium**: in particular situations the result differs from the documents or from what users expect. **Low**: occurs only in edge cases, or affects only logging and tests.
- In the column "Reproducible on this machine", "fixture" means the procedure of section 3.1 of the test plan: `translate_path` or `reverse_translate` is taken out, compiled with gcc and run; "probe" refers to Appendix A.

## 2. List of problems

Merging the 13 items of section 7.2 of the architecture, the problem of its section 2.3, and F-01 to F-12 of section 9 of the test plan gives 22 items; adding PB-23, reported by development after batch 1 was carried out, and PB-24, reported by development after the fifth wave (its number in section 9 of the test plan is F-13; it has been changed), gives 24. Where several sources point at the same thing, they are merged into one row.

| ID | Problem | Source | Classification | Severity | Effect | Basis | Reproducible on this machine |
|---|---|---|---|---|---|---|---|
| PB-01 | Both the argument and the success test of `PTRACE_GET_SYSCALL_INFO` disagree with the manual | Architecture 2.3, 7.2 item 9 | Defect | High | The success test never holds, so the code never treats the kernel's answer as an entry, and entry and return are in fact told apart by the toggle table. At every system call stop the kernel writes into a 16-byte object on the tracer's own stack and the 64 bytes after it; which variables are overwritten depends on the compiler's stack layout | `H:325-329`; probe A.1 | Kernel side: yes (probe A.1); `hue-init` itself: no |
| PB-02 | Children created by `vfork` or `posix_spawn` are not traced | Architecture 7.2 item 6 | Defect | High | Path calls made by such children and their descendants are never rewritten and reach files on the device directly; a program that starts children with `vfork` or `posix_spawn` bypasses translation entirely inside those children | `H:289-295`; probe A.2 | Kernel side: yes (probe A.2); `hue-init` itself: no |
| PB-03 | System calls with two paths rewrite only one path, or none (`renameat`, `renameat2`, `symlinkat`, `linkat`) | Architecture 7.2 item 4; testing F-07 | Defect | Medium | The new path of `mv /tmp/a /tmp/b` is the device's `/tmp/b`; the link of `ln -s` goes to the device's `/tmp/link` (whether it can be created depends on whether the device's `/tmp` is writable); `ln` (a hard link) is not rewritten | `H:245-246`, `239-252` | Effect of the system calls: no |
| PB-04 | System calls with one path are not handled (`truncate`, `faccessat2`, `fchmodat`, `fchmodat2`, `fchownat`, `utimensat`, `mknodat`, `execveat`, `openat2`, `statfs`, and others) | Architecture 7.2 item 4 and section 4; testing F-08 | Defect | Medium | `chmod`, `touch`, `truncate` and `mknod` act on paths of the same name on the device; `fexecve` and the like are not translated | `H:239-252`, `80-93` | No |
| PB-05 | The toggle table and the buffer table of `getcwd` hold 64 entries each | Architecture 7.2 item 7 | Defect | Medium | With more than 64 threads and processes alive at once, `getcwd` is no longer translated back from the 65th one on, and the program sees physical paths | `H:172-173`, `201-212` | No |
| PB-06 | When the scratch area cannot be written, the call goes ahead with the original path; in a thread with a small stack the scratch area can also land on another mapping | Architecture 7.2 item 5 | Limit (letting the call through is documented behaviour); landing on another mapping is a defect | Medium | First case: the program reaches the file of the same name on the device. Second case: another thread or other data of the traced process is overwritten | `H:120-137`, `156-157`; probe A.3 | "Landing on another mapping": yes (probe A.3); `hue-init` itself: no |
| PB-07 | `.` and `..` in paths are not normalised (first step carried out: 3.13) | Architecture 7.2 item 1; testing F-04 | Limit | Medium | A path containing `..` still contains `..` after translation, and the kernel resolves it against physical directories; a `..` that crosses a translation boundary lands in the wrong directory, or in a directory on the device | `P:120-215` | Yes (fixture: E-15, E-16) |
| PB-08 | Symbolic links are resolved by the kernel against physical paths | Architecture 7.2 item 2 | Limit | Medium | A symbolic link in the image that points at an absolute path (for example `/usr/bin/x` pointing at `/etc/alternatives/x`) resolves to a path on the device, and the program does not find the file | `H:234-261` | No |
| PB-09 | Relative paths and paths given with a directory descriptor are not rewritten | Architecture 7.2 item 3 | Limit (as designed) | Low | When the current directory is a physical directory, relative paths resolve against it. PolarisTerm gives a job a physical directory as its working directory (architecture 7.2, item 3); this is the intended behaviour | `H:151` | Yes (fixture: N-01) |
| PB-10 | The lower layer of the image is modified directly by jobs | Architecture 7.2 item 8 | Defect | Medium | For a file under `~/usr/local` that the upper directory does not have but the image does, writes and deletions act on the image that all jobs share | `P:144-146` | Yes (fixture: the path choice of T-04) |
| PB-11 | When `hue-init` is missing, a job runs without translation (how to change it is decided: 7.3) | Architecture 7.2 item 10 | Defect (on the PolarisTerm side) | Medium | The job appears to finish normally but in fact uses the device's shell and files. A terminal session reports an error in the same situation; the two are inconsistent | `polaristerm/src/main/hue.ts:752-753`, `781-784`, `836` | No: it is on the PolarisTerm side |
| PB-12 | Paths that are too long are truncated without a report (carried out: 3.5) | Architecture 7.2 item 11; testing F-06 | Defect | Low | A path longer than 4095 bytes is truncated before it is translated, and the output can point at another path with a similar name | `H:101-116`, `144`; `P:78-81` | Yes (fixture: E-18) |
| PB-13 | Only AArch64 is supported | Architecture 7.2 item 12 | Limit (as designed) | Low | Does not run on other architectures; the supported range has to be documented | `H:45`, `55`, `80-93` | Not applicable |
| PB-14 | Continuous integration does not compile, and the host-side tests cover only the path translation part (the host-side checks in continuous integration are carried out: 3.12) | Architecture 7.2 item 13 | Defect (process) | Medium | When found (before the fifth wave): changes to the program have no automatic check at all. Today only the tracing part is left: changes to `runtime/hue_init.c` get a syntax check only; it is neither compiled nor run | `.github/workflows/ci.yml:20-32` (before the fifth wave there were only the three commands on lines 20-22) | The pure functions: yes, the unit tests run on this machine and in continuous integration (`scripts/test_host.sh`) |
| PB-15 | After `cd /`, `getcwd` returns an empty string (carried out: 3.1) | Testing F-01 | Defect | Medium | `pwd` prints an empty line; a program that builds a path from the result of `getcwd` gets a wrong path | `P:208-209`, `228-231` | Yes (fixture: G-05) |
| PB-16 | The third rule of the reverse translation for `getcwd` has no matching forward rule; the two are not inverse (carried out: 3.2) | Testing F-02 | Defect | Low | Without `HUE_IMAGE_ROOT`, physical paths under the real home directory lose their prefix; with it, `$IMAGE/storage/Users/currentUser/…` turns into `/…` | `P:226-231` | Yes (fixture: G-03, G-08, G-10) |
| PB-17 | Rules 2, 3 and 7 only compare prefixes and do not look at what follows (carried out: 3.3) | Testing F-03 | Defect | Low | A path whose first characters equal `$HOME_REAL` followed by other characters is treated as lying under `$HOME_REAL`; the same for `$IMAGE` | `P:134`, `136`, `151`, `174` | Yes (fixture: E-19, E-20, E-21, E-26) |
| PB-18 | Without `HUE_IMAGE_ROOT`, `$HOME_REAL/.hue/…` is translated to a physical path at the top level of the file system (carried out: 3.4) | Testing F-05 | Defect | Low | Happens only when `hue-init` is run by hand, not through PolarisTerm | `P:151-152` | Yes (fixture: E-12) |
| PB-19 | `SIGSTOP`, `SIGTSTP`, `SIGTTIN` and `SIGTTOU` are dropped | Testing F-09 | Limit | Low | Ctrl-Z has no effect in a terminal session; a program cannot be stopped with these signals | `H:354-356` | No |
| PB-20 | `HUE_TRACE_DEBUG` set to an empty string or to `0` also turns logging on (carried out: 3.6) | Testing F-10 | Defect | Low | Contrary to expectation. PolarisTerm only ever sets it to `1`, so it is not affected today | `P:57-59` | Yes (fixture: D-03) |
| PB-21 | The branch "the new path does not fit in the buffer" cannot be reached with the default values | Testing F-11 | As designed (testability) | Low | The branch has never been executed | `H:225` | No |
| PB-22 | The `faccessat` of the shim passes a null pointer to `stat` | Testing F-12 | Defect (the shim takes no part in running jobs) | Low | Jobs are not affected: PolarisTerm does not load the shim when it runs jobs | `S:325` | Yes: gcc on this machine warns |
| PB-23 | When a read fails part of the way through, `read_string` returns the number of bytes read so far, and the rest of the buffer has no terminating null character | Reported by development after batch 1 was carried out | Defect | Low | When the string of a path argument runs into memory of the traced process that cannot be read, the tracer translates and rewrites a path made of the bytes read so far followed by the uninitialised content of the buffer; the system call may then act on a file whose name contains random bytes instead of failing with `EFAULT`, and if the uninitialised content contains `..`, the translated path can leave the job's directories (in theory) | `H:101-116` (`break` on line 106, a null character written only to the last byte of the buffer on line 113, the number of bytes read returned on line 115); the callers at `H:144-149` and `222` | Yes (probe A.4) |
| PB-24 | When the configuration is read, values that do not fit are truncated silently (carried out: 3.15): a value of one of the four environment variables longer than 4095 bytes is read as its first 4095 bytes, and with `HUE_JOB_HOME` longer than 4084 bytes the end of the upper directory is cut off; nothing is reported, and the program goes on running with wrong paths | Reported by development after the fifth wave | Defect | Low | `hue-init` translates paths against other directories: paths under `/root`, `/tmp`, the image root and the upper directory can land outside the job's directories and the image, or are not rewritten at all because the translated path does not fit in the buffer and run with the original path on the device. Occurs only when a value is longer than 4084 bytes; the values given by PolarisTerm are put together from the application data directory and a few short directory names and are far shorter (the actual path of the application data directory on the device was not verified) | `P:25-61` (`load_config`); the reproduction before the fix is in Appendix A.5 | Before the fix yes (probe A.5); after the fix covered by the unit tests E-28 to E-30 |

## 3. Fixes that do not depend on the pending decisions

None of the fixes in this section needs a conclusion on D-1 to D-5 as far as the design goes. Sections 3.1 to 3.6 and 3.13 touch only pure functions in `hue_path.c`, can be verified with gcc on this machine, and have been carried out as batch 1; each of these sections names its commit. Section 3.14 changes a few lines of `runtime/hue_init.c` that do not depend on the tracing logic, but verifying it on a device needs a system call whose path runs into unreadable memory, the same kind of case as 3.10 and 3.11, so it is scheduled into batch 3. The check of 3.15 is in `hue_path.c` and is verified on this machine with gcc and unit tests; it also changed the one line of `runtime/hue_init.c` that calls `load_config`. It has been carried out (commit `6220062`, merge commit `d5b05ed`); its compile check with the target toolchain and its verification on a device follow batch 2. Sections 3.7 to 3.11 touch the tracing part: they can be written and reviewed now, while compiling them for the target platform and running them on a device wait for the build machine (D-1) or a cross toolchain (D-2); by the method of section 9 they can also be run on this machine (x86_64) with real child processes, which is an extra check that does not replace the other two. Section 3.12 is about the checks in continuous integration: its host-side part has been merged, the rest waits for D-1 and D-2.

### 3.1 PB-15: `getcwd` returns an empty string after `cd /`

- **Status.** Carried out: commit `65f765f`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `reverse_translate` in `hue_path.c` (`P:228-231`; the empty remainder is handled on line 230).
- **What to change.** When nothing is left after removing the `$IMAGE` prefix, output `/`.
- **Behaviour change.** After `cd /`, `pwd` changes from an empty line to `/`, and the return value of `getcwd` from 1 to 2. Other paths are unchanged.
- **Verification.** Unit test: the expected result of G-05 changes from an empty string to `/`. On a device: the expected result of G-15 changes to printing `/`.
- **Risk.** Very low: only the case where the physical directory is exactly `$IMAGE` is affected.
- **Rollback.** Revert this change.

### 3.2 PB-16: the third rule of the reverse translation has no matching forward rule

- **Status.** Carried out: commit `767817e`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `reverse_translate` in `hue_path.c` (`P:218-233`; the deleted rule used to stand between the rule that starts with `$JOB_TMP` and the rule that starts with `$IMAGE`, where the comment at `P:226-227` is now).
- **What to change.** Delete the rule "starts with `$IMAGE/storage/Users/currentUser`: remove the prefix". No forward rule ever translates a path to a location under that directory; the rule is left over from an earlier layout (the comment at `P:141-142` mentions this middle layer). After the deletion such paths are handled by the rule of the reverse table that starts with `$IMAGE`, which gives `/storage/Users/currentUser/…`; without `HUE_IMAGE_ROOT` that rule does not apply and the path is unchanged, which agrees with forward rule 4, "other paths under `$HOME_REAL` are unchanged".
- **Behaviour change.** `$IMAGE/storage/Users/currentUser/proj` changes from `/proj` to `/storage/Users/currentUser/proj`; without `HUE_IMAGE_ROOT`, `/storage/Users/currentUser/proj` changes from `/proj` to unchanged.
- **Verification.** Unit tests: the expected results of G-03, G-08 and G-10 change as above. On a device: G-11 to G-14, G-19 and G-20 are not affected and serve as regression tests.
- **Risk.** Very low. A difference is visible only when a program enters a directory through a physical path of the form `$IMAGE/storage/…`.
- **Rollback.** Revert this change.

### 3.3 PB-17: only prefixes are compared, boundaries are not checked

- **Status.** Carried out: commit `f52fc9a`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `translate_path` in `hue_path.c`: `P:134` (`$HOME_REAL`), `136` (`/usr/local`), `151` (`/.hue`), `174` (`$IMAGE`).
- **What to change.** At all four places require the character after the prefix to be the end of the string or `/`, in the same way as the test in rule 9 (`P:201`) and the tests in `reverse_translate` (`P:220`).
- **Behaviour change.** `$HOME_REALX/a` changes from unchanged to `$IMAGE` followed by the path (it now takes rule 10); the same for `$IMAGEx/y`; `$HOME_REAL/usr/localx` changes from a path in the upper directory to unchanged (it now takes rule 4); the same for `$HOME_REAL/.huex`. Paths that start with `$HOME_REAL`, `$IMAGE`, `$HOME_REAL/usr/local` or `$HOME_REAL/.hue` followed by `/` are unchanged.
- **Verification.** Unit tests: the expected results of E-19, E-20 and E-21 change as above. The second input of E-26 (`x` directly after `$HOME_REAL`) is the same case as E-20; its expected result changes from return value 0 and an unchanged path to return value 1 and `$IMAGE` followed by the path. E-01 to E-04, T-07 and T-11 serve as regression tests.
- **Risk.** Very low.
- **Rollback.** Revert this change.

### 3.4 PB-18: without an image, `.hue` is translated to the top level of the file system

- **Status.** Carried out: commit `8e4f969`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `translate_path` in `hue_path.c` (`P:134-153`).
- **What to change.** When `HUE_IMAGE_ROOT` is empty, rule 2 does not check whether the lower layer (the image) has the path, and its result is still the path in the upper directory (that path when the upper directory has it, and that path as well otherwise); rule 3 does not apply and falls through to rule 4 (unchanged). Rules 7, 8 and 10 are already handled this way (`P:171`, `208`).
- **Behaviour change.** There is a change only without `HUE_IMAGE_ROOT`: `$HOME_REAL/.hue/img1/x` changes from `/img1/x` to unchanged; `$HOME_REAL/usr/local/x`, when the upper directory does not have it, still goes to the upper directory, but the physical `/usr/local/x` is no longer checked for existence. PolarisTerm always sets `HUE_IMAGE_ROOT` when it runs a job (architecture 5.3), so it is not affected.
- **Verification.** Unit tests: the expected result of E-12 changes to return value 0 and an unchanged path; the expected result of E-13 changes to return value 1 and the path in the upper directory, and the fixture no longer needs to look at `/usr/local`.
- **Risk.** Very low.
- **Rollback.** Revert this change.

### 3.5 PB-12: paths that are too long are truncated

- **Status.** Carried out: commit `f8fa45c`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `translate_path` in `hue_path.c` (output buffer of `PATH_MAX`); `read_string` in `runtime/hue_init.c` (`H:101-116`).
- **What to change.** Three things. (1) `translate_path` uses the return value of `snprintf` to tell whether the output was truncated; when it was, it returns 0 and outputs the original path. (2) `rewrite_path_arg` (`H:140-169`) already leaves the argument alone when the translation equals the original, so it needs no change. (3) When `read_string` does not find the terminating null character within `PATH_MAX`, it returns a special value (`HUE_STRING_TOO_LONG`, `H:95-96`), and `rewrite_path_arg` then does not rewrite (`H:144-149`). In both cases one line is printed on standard error saying that the path was too long and was not rewritten.
- **Behaviour change.** A path longer than 4095 bytes changes from "truncated, then translated" to "not rewritten", and the kernel sees the original path. The old behaviour could open a file with a similar name; the new behaviour usually gives `ENOENT`.
- **Verification.** Unit test: the expected result of E-18 changes to return value 0 and an unchanged path. On a device: a new case in which a helper program issues `openat` with paths of 4096 and 5000 bytes; no rewrite is expected, and one line is expected on standard error.
- **Risk.** Low. Paths longer than 4095 bytes are rare.
- **Rollback.** Revert this change.

### 3.6 PB-20: the value of `HUE_TRACE_DEBUG`

- **Status.** Carried out: commit `228c4f9`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `load_config` in `hue_path.c` (`P:57-59`).
- **What to change.** Logging is off when the variable is not set, set to an empty string or set to `0`; it is on for other values.
- **Behaviour change.** `HUE_TRACE_DEBUG=` and `HUE_TRACE_DEBUG=0` change from turning logging on to turning it off. PolarisTerm sets the variable to `1` and is not affected.
- **Verification.** Unit test: the expected result of D-03 changes to off.
- **Risk.** Very low.
- **Rollback.** Revert this change.

### 3.7 PB-01: the arguments and the success test of `PTRACE_GET_SYSCALL_INFO`

- **Where.** The trace loop of `runtime/hue_init.c` (`H:323-348`) and the definition of the structure (`H:67-77`).
- **What to change.**
  1. Pass the address of the structure as `data` and its size as `addr`: `ptrace(PTRACE_GET_SYSCALL_INFO, pid, (void *)sizeof(info), &info)`. The current code passes the address of `iov` as `data` (`H:327-328`); `iov` is 16 bytes, and the kernel writes as many bytes as `addr` says.
  2. Test success with a return value greater than 0. The manual says that on success the return value is the number of bytes the kernel can write, which is never 0; the current test is "equals 0" (`H:328-329`), so it never holds.
  3. Handle three cases according to `op`: `PTRACE_SYSCALL_INFO_ENTRY` (entry) calls `handle_syscall_entry`; `PTRACE_SYSCALL_INFO_EXIT` (return) takes the remembered `getcwd` buffer and calls `handle_getcwd_exit`; other values are ignored.
  4. Use the toggle table (`H:173-182`) only when the return value is less than 0 (the kernel does not support the request; versions before 5.3 return `EIO`). The code of the toggle table stays as the fallback for that case.
  5. The structure defined at `H:67-77` has the same layout as the first 80 bytes of `struct ptrace_syscall_info` in the kernel headers and can stay; if the SDK headers have the kernel's definition, prefer that one.
- **Behaviour change.** Nothing visible to the traced program: entry stops still rewrite paths, and return stops still handle only `getcwd`. The changes are in the tracer itself: (1) it no longer writes past the end of an object on its own stack at every system call stop; (2) when the kernel supports the call, the toggle table no longer takes part, so once it is full (more than 64 entries before 3.9) a return stop is no longer handled again as if it were an entry; (3) with `HUE_TRACE_DEBUG` on, the return value of the call is printed at the first system call stop, so one line tells whether the device kernel supports the call.
- **Verification.** On this machine, probe A.1 has already checked two things: called the current way, the return value is 80 (entry) or 33 (return) and never 0, and the 64 bytes after `iov` are overwritten; called the way the manual describes, `op` is 1 (entry) or 2 (return). `hue-init` itself can be verified only on a device: S-01, Y-01 and G-11 serve as regression tests; new cases check the printed return value with logging on, and that entry and return are still told apart correctly with more than 64 threads (verified together with 3.9). On this machine (x86_64, after the preparation step of section 9.3): H-10 checks the return value in the log, and H-01 to H-03, H-08 and H-11 serve as regression tests for the handling of entry and return. In the prototype, with 3.7 and 3.8 changed together, H-01 to H-03 and H-08 were correct; the log line of H-10 and H-11 were not done in the prototype.
- **Risk.** Low. The change is confined to a dozen lines of the trace loop. The only new assumption is that the device kernel is 5.3 or newer; if it is not, the toggle table is used and the behaviour is the same as today (apart from no longer writing past the object).
- **Rollback.** Revert this change.

### 3.8 PB-02: children created by `vfork` and `posix_spawn`

- **Where.** The `PTRACE_SETOPTIONS` call of `runtime/hue_init.c` (`H:289-295`).
- **What to change.** Add `PTRACE_O_TRACEVFORK` to the trace options. Nothing else changes: the event stop of `vfork` is an ordinary `SIGTRAP` stop and is already dropped (`H:349-353`); the new child appears with a `SIGSTOP` stop, which is already dropped too (`H:354-356`).
- **Basis.** The manual says that a new child of `vfork` is traced automatically only when `PTRACE_O_TRACEVFORK` is set. Probe A.2 checked this on this computer: without the option the tracer sees nothing of the children created by `vfork()` and `posix_spawn()` (no events and no system call stops); with it the children are traced, the child of `posix_spawn` has 65 system call stops, and the program ends normally.
- **Behaviour change.** Children created by `fork` and `clone` are unchanged. Children created by `vfork` and `posix_spawn` change from "not traced" to "traced": their path calls are rewritten, and they have a few more stops when they start. Inside such children, a program that uses `posix_spawn` finds files in the image for the first time.
- **Verification.** On a device: the expected result of C-07 changes from "not verified" to "the child is traced and the path of `newfstatat` is rewritten"; a new case in which a helper program runs the image's `ls /bin` through `posix_spawn` and lists the contents of the image. C-01 to C-05 serve as regression tests for `fork` and `clone`. On this machine (x86_64, section 9.3): H-08 and H-09. The prototype checked both sides: without the option the children of `vfork` and `posix_spawn` are not traced; with it they are traced and the path of `newfstatat` is rewritten.
- **Risk.** Low. One more kind of traced process, taking the same path as a child of `fork`. How the C library of the target platform implements `vfork` and `posix_spawn` was not verified; as long as the implementation uses `clone` with `CLONE_VFORK`, the option takes effect, and C-07 confirms it on the device.
- **Rollback.** Revert this change.

### 3.9 PB-05: the limit of 64 entries in the two tables

- **Where.** The toggle table (`H:172-182`) and the buffer table of `getcwd` (`H:201-212`) in `runtime/hue_init.c`.
- **What to change.** Merge the two tables into one table indexed by process ID; each entry records the process ID, the buffer address of `getcwd` and the toggle state. When the table is full it doubles in size, so there is no fixed limit any more. When a process exits (the two branches at `H:307-316`) its entry is removed; today only the toggle table is cleaned (`H:309`, `314`), the table of `getcwd` is not. The table does not depend on ptrace; putting it in a compilation unit of its own (for example `runtime/hue_pidtab.c` with a header) and adding it to the `scripts/build.sh` command that compiles `hue-init` makes unit tests possible on this machine.
- **Behaviour change.** No change with 64 threads or processes or fewer. Beyond that: `getcwd` is translated back again; as long as 3.7 is not merged, a return stop is no longer handled again as if it were an entry. The memory of the tracer grows with the number of traced processes.
- **Verification.** Unit tests (on this machine): insert, look up and remove 1 to 1000 process IDs; lookups give the same results before and after the table grows; after removal the same process ID can be inserted again. On a device: the expected result of C-06 changes to "`getcwd` of every process is translated back". On this machine (x86_64, section 9.3): H-11.
- **Risk.** Low. The table is used only inside the tracer.
- **Rollback.** Revert this change.

### 3.10 PB-03, PB-04: completing the system calls that take a path

- **Where.** `handle_syscall_entry` (`H:234-261`), `rewrite_path_arg` (`H:140-169`) and `write_scratch` (`H:120-137`) in `runtime/hue_init.c`; the definitions of the system call numbers (`H:80-93`).
- **What to change.**
  1. Replace the `switch`, in which one system call corresponds to one path argument, with a table that lists, for each system call, the indexes of the arguments to rewrite. The first group in the table below goes into this change; the second group is listed for development to include or leave out, depending on the workload.
  2. Give `rewrite_path_arg` and `write_scratch` a "slot" argument: when one system call has two paths rewritten, the two paths are written to different places in the scratch area. Today `write_scratch` always starts writing at the same address (`H:121`), so two rewrites overwrite each other and the kernel sees two identical paths. The size of a slot is `PATH_MAX` rounded up to a multiple of 8 bytes.
  3. The rule that only paths starting with `/` are rewritten stays as it is (`H:151`). It also takes care of cases such as `execveat` and `linkat` where an empty string means "operate on the descriptor itself".

| Group | System call (AArch64 number) | Arguments rewritten |
|---|---|---|
| 1 | `renameat` (38), `renameat2` (276) | 2nd (old path) and 4th (new path) |
| 1 | `symlinkat` (36) | 1st (the link target, only when it is absolute) and 3rd (the path of the link itself) |
| 1 | `linkat` (37) | 2nd and 4th |
| 1 | `truncate` (45) | 1st |
| 1 | `faccessat2` (439), `fchmodat` (53), `fchmodat2` (452), `fchownat` (54), `utimensat` (88), `mknodat` (33), `execveat` (281), `openat2` (437) | 2nd |
| 2 | `statfs` (43) | 1st |
| 2 | `setxattr` (5), `lsetxattr` (6), `getxattr` (8), `lgetxattr` (9), `removexattr` (14), `lremovexattr` (15) | 1st |
| 2 | `inotify_add_watch` (27), `name_to_handle_at` (264) | 2nd |
| 2 | `fanotify_mark` (263) | 3rd |

  The numbers are taken from the Linux kernel header `asm-generic/unistd.h` on the review machine; AArch64 uses these numbers. System calls that need privileges (`mount`, `umount2`, `pivot_root`, `chroot` and others) and `open_tree`, `move_mount`, `fsopen`, `fsmount`, `fspick`, `mount_setattr`, `statmount` and `listmount` are left out: the first group fails anyway in a process without privileges, and the second is rarely used by ordinary programs. They go into the list of "system calls not handled" in the document on how the runtime works.
- **Behaviour change.** Every row of the table below is a visible change: the middle column is the result today, the right column is the result after the change. `$IMAGE`, `$JOB_HOME` and `$JOB_TMP` have the meaning given in section 3.1 of the architecture.

| What the program does | Today | After the change |
|---|---|---|
| `mv /tmp/a /tmp/b` | The old path is `$JOB_TMP/a`, the new path is the device's `/tmp/b`; where the file ends up depends on whether the device's `/tmp` is writable | Both paths are rewritten, and the file becomes `$JOB_TMP/b` |
| `ln -s /bin/sh /tmp/link` | No argument is rewritten; the link's location is the device's `/tmp/link` (whether it can be created was not verified), and it points at `/bin/sh` | The link is created at `$JOB_TMP/link` and points at `$IMAGE/bin/sh` |
| `ln /tmp/a /tmp/b` | No argument is rewritten | Both paths are rewritten |
| `chmod 600 /tmp/f`, `touch /tmp/f`, `truncate -s 0 /tmp/f` | Act on the device's `/tmp/f` | Act on `$JOB_TMP/f` |
| `readlink /tmp/link` | The link does not exist (it was created elsewhere) | Returns the physical path stored in the link, for example `$IMAGE/bin/sh`, not the `/bin/sh` the program wrote |

  The last row is a new inconsistency: the return value of `readlink` is a physical path. Turning it back into the program's own spelling would mean rewriting the buffer at the return stop, the way `getcwd` is handled; this document lists that as an optional later improvement, not for this round.
- **Verification.** On a device: the expected results of Y-03 (`renameat`), Y-04 (`symlinkat`), Y-06 (`fchmodat` and others) and Y-07 (`truncate`) change as in the table above; Y-05 and Y-08 serve as regression tests for the system calls already handled. New cases, one per system call, in which a helper program issues the call and the files seen from outside are checked: `linkat`, `renameat2`, `faccessat2`, `fchmodat2`, `fchownat`, `utimensat`, `mknodat`, `execveat`, `openat2`; plus one case where one call has two paths rewritten, checking that the two arguments point at different strings (verified together with the scratch area of 3.11). On this machine (x86_64, section 9.3): H-12, which checks the positions of the arguments and the two paths of one call; the numbers are those of x86_64, and the numbers for aarch64 can still be checked only on a device.
- **Risk.** Medium. The change is larger than the preceding ones, and the position of the arguments of every system call has to be checked against the manual. AArch64 has no old versions without the `at` suffix (such as `unlink`, `mkdir`, `chmod`, `stat`); this was checked against the kernel headers, and `truncate` (45) and `statfs` (43) are the exceptions that keep their old names. Which system call a C library function such as `rename` or `chmod` actually issues was not verified on the target platform, so both versions of one operation (`renameat` and `renameat2`, `fchmodat` and `fchmodat2`) are listed.
- **Rollback.** The table is organised by system call number: if a problem turns up, one system call can be removed from the table without affecting the others.

### 3.11 PB-06: where the scratch area lies and what happens when it cannot be written

- **Current state.** The scratch area lies 64 KiB below the stack pointer of the traced thread (`H:121`). Probe A.3 showed on this computer that for a thread with a 32 KiB stack the thread's own stack mapping is 36 KiB; the address 64 KiB below the stack pointer is not in that mapping but in another readable and writable anonymous mapping next to it, and writing there **succeeds**. In other words, "cannot be written" is only one of two outcomes; the other is that other memory is written and nothing is reported.
- **Where.** `write_scratch` (`H:120-137`) and `rewrite_path_arg` (`H:156-157`) in `runtime/hue_init.c`.
- **What to change (first stage).**
  1. Before writing the scratch area, make sure the whole range to be written lies in the thread's own stack: find the segment that contains the stack pointer in `/proc/<pid>/maps` and remember its lower bound (read once per thread and cached). Whether `/proc` can be read on the device was not verified.
  2. Choose the location according to the room available: when there is 64 KiB or more below the stack pointer, use the current place; otherwise back off by less, down to "the length of the new path plus 256 bytes"; when even that does not fit, do not rewrite.
  3. When not rewriting, print one line on standard error unconditionally (once per process, with the count reported at the end) in addition to the existing debug log, saying that the system call was executed with the original path.
  4. When `/proc` cannot be read, keep the current behaviour and print the line once.
- **Behaviour change.** The main thread and threads with large stacks are unchanged. Threads with small stacks change from "may corrupt other memory" to "not rewritten, and reported". When the area cannot be written: changes from "a log line only in debug mode" to "always reported". The files the program reaches in the last two cases are the same as today (the original path).
- **What to change (second stage; needs the chief architect's confirmation, see 7.1).** Stop using the thread's stack. At the first stop of every process the tracer makes the process call `mmap` itself once to allocate a dedicated scratch area: save the registers, set the system call number and the arguments to those of `mmap`, let the process continue, read the address at the return stop, and restore the registers. The scratch area then no longer depends on the size of the thread's stack and cannot land on another mapping.
- **Verification.** On a device: the expected results of W-01 and W-02 change as in item 3 (debug mode is no longer needed); W-03 serves as a regression test. A new case in which a helper program creates a thread with a 32 KiB stack and calls `newfstatat` with `/bin/sh` in it; no rewrite is expected, one line is expected on standard error, and the program's other data is expected to be intact. On this machine (x86_64, section 9.3): H-13. With the current code this call is rewritten on this machine: the write into the scratch area lands on a neighbouring mapping and does not fail (section 9.3).
- **Risk.** First stage: low; it reads `/proc` once more, once per thread. Second stage: medium, see 7.1.
- **Rollback.** First stage: revert the change. Second stage: after reverting it, the first stage's behaviour applies again.

### 3.12 PB-14: compile checks and unit tests

- **Status.** Partly carried out: the host-side checks have been merged (commit `93c1182`, merge commit `f8836a8`); what remains waits for D-1 and D-2 (see "Still waiting" below).
- **Already in place.** Splitting out `hue_path.c` (batch 0) brought `tests/test_hue_path.c` and `scripts/test_host.sh`; the unit tests of 3.1 to 3.6 and 3.13 have been added there and merged with batch 1; the unit tests of 3.15 (E-28 to E-30) were merged with 3.15, 61 cases with 192 inputs in total. The fifth wave added the host-side checks to continuous integration: `.github/workflows/ci.yml:20-32` now runs ten commands and does not compile — the syntax check and the usage output of the build script (`bash -n scripts/build.sh`, `bash scripts/build.sh --help`); three exit code checks (`-h` must give 0, `--no-such-option` 2, and `--check` 4 on a machine without DevEco Studio); the scan of all committed files (`python scripts/scan_before_commit.py --all`); the tests of the scanner itself (`python scripts/scan_before_commit_test.py`); the host-side unit tests and the syntax check of `runtime/hue_init.c` (`bash scripts/test_host.sh`; the latter uses a stub header); the syntax check of the shim (`gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c`, warnings only reported); and the document pairing check (`python scripts/check_doc_pairs.py`). The ten commands were run one by one on this machine (with `python3` in place of `python`) and every exit code was 0; the result on the hosted runner waits for the push (section 8).
- **Unit tests added by this plan.** The process table of 3.9; the "choice of location" of 3.11 can be split into a pure function (inputs: the lower bound of the stack, the stack pointer and the path length; output: an address or "does not fit") and tested on its own; the table of 3.10 that says which arguments a system call number has can be tested through a pure function as well; the decision described in PB-21, whether the new path fits in the buffer (`H:225`), is likewise split into a pure function and tested with several lengths.
- **What can be added on this machine (section 9).** By method 1 of section 9, `runtime/hue_init.c` gets one more compilation on this machine (the x86_64 branch) and a group of run cases (H-01 to H-14, section 9.3); they can go into `scripts/test_host.sh` or into a script of their own, and be added to continuous integration as an eleventh command. This needs neither D-1 nor D-2 and does not replace the two things under "Still waiting" below. Not carried out yet.
- **Still waiting.** Two things, both for D-1 and D-2: (1) the compile check of `runtime/hue_init.c` waits for a cross toolchain (D-2) or the build machine (D-1); compiling in continuous integration (with the SDK or a cross toolchain on the hosted runner, or a self-hosted runner that has the SDK) likewise waits for these two decisions (test plan, section 6.2). (2) Running checks after compilation need a device, do not go into continuous integration, and are done on a machine that has a device (test plan, section 6.2). The `git diff --check` suggested in section 6.1, item 6, of the test plan was not added: the working tree checked out by continuous integration carries no commit range, and `git diff --check` without a range checks nothing.

### 3.13 PB-07, first step: normalisation that does not change meaning

- **Status.** Carried out: commit `c1801d3`, merged with batch 1 (merge commit `2905e80`).
- **Where.** `normalize` in `hue_path.c` (`P:87-117`), called by `translate_path` before the rules are matched (`P:124-128`).
- **What to change.** Do only three things that cannot change which file a path refers to: remove the component `.` (`/./root` becomes `/root`); merge consecutive slashes into one (`//bin/sh` becomes `/bin/sh`); remove a `..` that directly follows the root (`/../root` becomes `/root`). All other occurrences of `..` stay as they are and are left to 4.1.
- **Behaviour change.** `/./root/.x` changes from `$IMAGE/./root/.x` to `$JOB_HOME/.x`; the output for `//bin/sh` no longer contains consecutive slashes. Paths with other `..` components (the other inputs of E-15 and E-16) are unchanged.
- **Verification.** Unit tests: in E-16 the expected result for `/./root/.x` changes to `$JOB_HOME/.x`; the two expected results of E-17 change to `$IMAGE/bin/sh`. The other cases serve as regression tests.
- **Risk.** Very low. On Linux these three rewrites do not change the file a path refers to.
- **Rollback.** Revert this change.

### 3.14 PB-23: `read_string` returns the number of bytes read so far when a read fails part of the way through

- **Status.** Not carried out; scheduled into batch 3 (section 5).
- **Where.** `read_string` (`H:101-116`) and `rewrite_path_arg` (`H:144-149`) in `runtime/hue_init.c`.
- **The problem.** `read_string` reads 8 bytes at a time with `PTRACE_PEEKDATA` and returns the length when it finds the terminating null character in one of them. When `PTRACE_PEEKDATA` fails part of the way through (the `break` at `H:106`), it returns the number of bytes read so far (`H:115`) but writes a null character only to the last byte of the buffer (`H:113`); the bytes read so far contain no null character (otherwise it would have returned already), so what lies between the end of the bytes read and the last byte of the buffer depends on what the buffer held before. The buffer of `rewrite_path_arg` is a local variable on the stack and is not initialised (`H:143`); the function only handles negative return values (`H:145-149`) and goes on translating and rewriting when it gets a positive one (`H:153`). When a read fails part of the way through: the string the path argument points to crosses the end of a mapping of the traced process and the memory after it cannot be read. In that case the system call would fail with `EFAULT` anyway.
- **What to change.** `read_string` tells "the first word cannot be read" apart from "the read failed part of the way through": when the first word cannot be read it still returns 0 (no path was read, the caller does not rewrite; the 2nd argument of `symlinkat` is a directory descriptor and is such a case, and no log line should be printed for it); when the read fails part of the way through it returns a new value `HUE_READ_FAILED` (for example -2) instead of the number of bytes read so far. `rewrite_path_arg` does not rewrite for any negative return value and logs the two reasons separately: the existing line for a path that is too long, and "the path could not be read, not rewritten" for a path that could not be read. `handle_getcwd_exit` (`H:222`) already treats a return value of 0 or less as nothing to do, so it needs no change.
- **Behaviour change.** There is a change only when a read fails part of the way through: the path argument changes from "translated and rewritten with the bytes read so far followed by the uninitialised content of the buffer" to "not rewritten; the system call runs with the original path and the kernel most likely rejects it with `EFAULT`", and one line is printed on standard error. Normal paths and the handling of paths that are too long (3.5) are unchanged.
- **Verification.** On this machine, probe A.4 has reproduced the current behaviour (return value 8; the bytes from the 8th on were never written); after the change the same probe is used to check that the return value is negative. The syntax check of `scripts/test_host.sh` keeps passing. On a device: a helper program puts a path without a terminating null character at the end of a page, leaves the next page unmapped, and issues `openat` with it; no rewrite is expected, one line is expected on standard error, and `openat` is expected to return `EFAULT`. On this machine (x86_64, after the preparation step of section 9.3): H-14 checks it with a real child process, no longer only through probe A.4; the prototype reproduced the current behaviour: `openat` returns `ENOENT`, not `EFAULT`.
- **Risk.** Very low. The change is confined to the failure branch of `read_string` and the log line of `rewrite_path_arg`; normal paths do not go through these branches.
- **Rollback.** Revert this change.

### 3.15 PB-24: values that do not fit are truncated silently when the configuration is read

- **Status.** Carried out: commit `6220062`, merge commit `d5b05ed`. What was carried out matches "What to change" below: the length is checked with `strlen` and the values are read with `memcpy` (`P:38-55`). Its compile check with the target toolchain and its verification on a device follow batch 2 (section 5).
- **Where.** `load_config` in `hue_path.c` (`P:25-61`); its declaration in `runtime/hue_path.h`; the one line of `runtime/hue_init.c` that calls it (`H:268`).
- **The problem.** This paragraph describes the code before the fix (before commit `6220062`; the line numbers marked "before the fix" below are line numbers of `runtime/hue_path.c` at that time). `load_config` reads the values of `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL` into buffers of `PATH_MAX` (4096) bytes with `snprintf` (lines 27, 29, 31 and 33 before the fix; the buffers are at `P:18-21`, and the loop that reads the four values today is at `P:35-45`). When a value is longer than 4095 bytes only its first 4095 bytes are written; the return value of `snprintf` is not checked and nothing is printed, and the program goes on running with a wrong path. Line 35 before the fix then builds the upper directory `g_ov_upper` (`$JOB_HOME/.hue-upper`) from `HUE_JOB_HOME` into a buffer of the same size: when `HUE_JOB_HOME` is longer than 4084 bytes the path does not fit, and part or all of the trailing `/.hue-upper` is cut off (the check today is at `P:48-53`). The consequences of the two cases are as follows (the reproduction on this machine before the fix is in Appendix A.5):

| Case | What `hue-init` held before the fix | Consequence |
|---|---|---|
| `HUE_JOB_HOME` is 4085 to 4095 bytes long | `g_job_home` is correct; `g_ov_upper` is the first 4095 bytes of `$JOB_HOME/.hue-upper`: with 4090 bytes it is `$JOB_HOME/.hue`, with 4095 bytes it is `$JOB_HOME` itself | Rule 2 translates `$HOME_REAL/usr/local/…` to a wrong directory (`P:139-148`) |
| `HUE_JOB_HOME` is 4096 bytes long or more | `g_job_home` is the first 4095 bytes of the value, a different path; `g_ov_upper` is truncated as well | `/root` is translated to that path; for `/root/…` the translated path does not fit in the buffer, so it is not rewritten and runs as `/root/…` on the device (`P:162-163`, with the log line of 3.5); the working directory that PolarisTerm gives the job lies under the real job directory, no longer starts with `g_job_home`, and `getcwd` no longer translates it back to `/root/…` (`P:220-222`) |
| `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` or `HUE_HOME_REAL` is 4096 bytes long or more | What is read is the first 4095 bytes of the value, a different path: possibly a directory some levels above the original one, possibly a path cut in the middle of a directory name | Translation and reverse translation both match against the truncated prefix. With `HUE_IMAGE_ROOT` as the example: `/bin`, `/usr/bin`, `/usr/local/` and the "remaining paths" of rule 10 are translated to below the truncated path (`P:178-186`, `208-209`), not into the image |

  Before the fix, when compiled with `-Wall -Wextra`, line 35 gave a `-Wformat-truncation` warning, which `scripts/test_host.sh` printed on every run; the `snprintf` calls on lines 27, 29, 31 and 33 gave no warning because their argument is a `char *` whose length is not known at compile time. After the fix this warning no longer appears ("Verification" below).

- **What to change.** When a value does not fit, do not go on running; make `hue-init` exit with an explicit error:
  1. `load_config` checks the length of every value (with one `strlen`, or by checking the return value of `snprintf` as `join_fits` does, `P:64-67`). When the value does not fit in `PATH_MAX` bytes together with its terminating null character, print one line on standard error that names the variable, for example `[hue] HUE_JOB_HOME is too long, not started`.
  2. `HUE_JOB_HOME` must additionally still fit together with `/.hue-upper`, that is, it must be at most 4084 bytes long; otherwise a line is printed as well.
  3. The declaration of `load_config` changes from `void load_config(void)` to returning `int`: 0 when everything fits, otherwise a non-zero value. `main` checks the return value at `H:268` and returns 1 when it is non-zero. `fork` has not happened yet, so the traced program is not started. The exit code is 1, the same as for "no command given" and "`fork` failed": in all of them `hue-init` itself could not start. PolarisTerm records a non-zero exit code as a failed job (`polaristerm/src/main/hue.ts:811-816`), and the log line appears in the output of the job.
  4. Line 35 before the fix checks the return value of `snprintf` (or uses `memcpy` with the known length, which is what the fix uses), and the `-Wformat-truncation` warning disappears.

  "Print one line and treat the variable as not set" was not adopted: the values used when a variable is not set are `/tmp/hue-job-home`, `/tmp/hue-job-tmp`, `/storage/Users/currentUser` and "no image". Running on with them makes the job's `HOME` a location on the device that is shared, `/bin` and `/usr/…` are no longer translated into the image, and the program uses the files of the device; that is worse than not starting, and it leaves only one log line in the output of the job. A value that does not fit can only come up when `hue-init` is run by hand or configured wrongly; what is needed then is one clear error, not a job that appears to finish normally.

- **Behaviour change.** When the values fit (`HUE_JOB_HOME` at most 4084 bytes, the other three at most 4095 bytes) nothing changes. When one does not fit, the behaviour changes from "truncated, then run on" to "one line on standard error, `[hue] <variable name> is too long, not started` (one line for each variable that does not fit, whether or not `HUE_TRACE_DEBUG` is on), exit code 1, the traced program is not started". The values given by PolarisTerm are put together from the application data directory and a few short directory names and are not that long (the actual path of the application data directory on the device was not verified; current-state architecture, section 10, item 10). Empty values are not part of this item: an empty `HUE_IMAGE_ROOT` means that there is no image (current-state architecture, section 2.6); how the other three variables behave when set to an empty string is a separate matter that is not handled here.
- **Verification.** On this machine (checked after the fix; every exit code was 0): (1) `gcc -O2 -Wall -Wextra -c runtime/hue_path.c` no longer prints the `-Wformat-truncation` warning; (2) `scripts/test_host.sh` passes (61 cases with 192 inputs) and no longer prints this warning either; (3) its syntax check of `runtime/hue_init.c` keeps passing. Unit tests, added to the configuration-reading group of `tests/test_hue_path.c` (after E-27), each with only one variable set: E-28, with a 4095-byte value for `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` each, `load_config` returns 0, the value read equals the value set, and no line naming the variable appears on standard error; E-29, with a 4096-byte value for each of the four variables, it returns a non-zero value and one line naming the variable appears on standard error; E-30, with `HUE_JOB_HOME` of 4084 bytes it returns 0, the value read equals the value set, `g_ov_upper` is the value followed by `/.hue-upper`, and no line naming it appears on standard error; with 4085 or 4095 bytes it returns a non-zero value and one line naming `HUE_JOB_HOME` appears on standard error. The limit of `HUE_JOB_HOME` is 4084 bytes and it returns a non-zero value with 4095 bytes, so it is not part of E-28. E-27 and D-03 serve as regression tests. On a device (with batch 2, not done yet): with `HUE_JOB_HOME` set to a 4096-byte value, run `hue-init /bin/sh -c 'echo hi'`; exit code 1 is expected, the line is expected on standard error, and `echo` is expected not to run; check `HUE_IMAGE_ROOT` the same way; then run once more with ordinary values to confirm that nothing else is affected. This part happens before `fork` and does not depend on the processor architecture: on 2026-12-30 it was checked on this machine with the x86_64 build linked with the stub header, with the same result (H-07 in section 9.3); the run on a device is still to be done.
- **Risk.** Very low. The check only acts on values that were truncated silently before the fix; the boundaries (4084 and 4085, 4095 and 4096) are checked by the unit tests. `runtime/hue_init.c` changes in one decision that uses only the C library, so no separate AArch64 compile check is needed for it: the `gcc -fsyntax-only` syntax check on this machine already checks names and types; it is compiled once with the target toolchain along with batch 2, and the exit code and the log line are checked once on a device.
- **Rollback.** Revert this change.

## 4. Fixes that wait for a decision

### 4.1 Waiting for D-3 (whether HUE is a security boundary)

| ID | What has to be done | Notes |
|---|---|---|
| PB-07 | Complete handling of `..` in paths | 3.13 does first the part that does not change meaning. The remaining `..` components have to be resolved directory by directory, and each component has to be confirmed with `lstat` not to be a symbolic link before it can be collapsed; in an image where `bin` is a symbolic link, collapsing `/bin/../lib` literally turns the image's `usr/lib` into the device's `/lib`, which is worse than today. Resolving component by component takes about as much work as the next row |
| PB-08 | Resolving symbolic links | The tracer does not see the kernel resolving symbolic links. As a security boundary, the tracer has to resolve every path component by component itself and hand the resolved physical path to the kernel. Without being a security boundary, the symptoms can only be eased; see 7.2 |
| PB-09 | Relative paths and directory descriptors | The tracer has to read the current directory of the thread first and then join the relative path to it before translating. Without being a security boundary this is not done; it goes into the known limits |
| PB-06, PB-12 | Making the system call fail when the scratch area does not fit or the path is too long | As a security boundary, "go ahead with the original path" is no longer acceptable: the system call number is set to -1 so that the kernel skips the call, and at the return stop the return value is changed to `ENOENT` or `EACCES` |

Once these four are done, the files a program sees change in two ways: a path containing `..` or passing through a symbolic link lands in the image or the job's directories instead of on the device, and a system call that cannot be translated returns a failure instead of being executed with the original path.

### 4.2 Waiting for D-4 (which side is authoritative)

- **PB-10: the lower layer of the image is modified directly.** There are two steps. The first step does not depend on D-4 and only needs PolarisTerm's cooperation: when an image is deployed, remove write permission from the image directory as section 8 of the image specification already requires; writes to files in the lower layer then fail with `EACCES` instead of silently changing the shared image (see 7.5, item 2). The second step depends on D-4: if the overlay of section 4.1 of the specification is to be implemented, the tracer has to copy a lower-layer file to the upper directory when `openat` opens it for writing, and then rewrite to the path in the upper directory; deleting a lower-layer file writes a whiteout marker; in effect the overlay logic of the shim (`runtime/hue_shim.c`, lines 111-148 and 214-228) moves into the tracer. If the code is made authoritative, the overlay in the specification is marked as planned and only the first step is done.
- **Documents.** How the translation table of section 4 of the image specification and section 4.1 of it are to be changed waits for D-4.

### 4.3 Waiting for the decision on `libhueshim.so`

- **PB-22: `faccessat` of the shim.** If the shim is kept, change `stat(p, 0)` to pass a real buffer and use the `mode` argument; if the shim is removed, nothing needs to change. The change can be compile-checked on this machine with gcc.

### 4.4 Waiting for D-1 and D-2 (build machine and toolchain)

- For the fixes in section 3 that touch the tracing part (3.7 to 3.11 and 3.14), and for what remains of 3.12 ("compiling in continuous integration"), writing and reviewing need no decision; compile checks and verification on a device do. 3.15 has been carried out, but the line it changed in `runtime/hue_init.c` has not been compiled with the target toolchain yet, and exit code 1 and the line on standard error have not been checked on a device; these two wait as well. By the method of section 9 these changes can be run once on this machine (x86_64) first; that does not replace anything in this paragraph.

### 4.5 Waiting for D-5 (how to release)

- The fixes in section 3 all change the files a program sees or the behaviour of the tracer. They are released together as the next version of the runtime (0.2.0 is suggested), with one signing and one update of `deps/hue.json`.

## 5. Order of implementation and suggested batches

| Batch | Content | Prerequisite | Verification conditions | Version it can go into |
|---|---|---|---|---|
| 0 | Split out `hue_path.c` and add host-side unit tests. **Carried out**, merge commit `dc545eb` | None | gcc on this machine | Next version |
| 1 | 3.1 to 3.6 and 3.13: seven fixes to pure functions, one commit per fix, with the unit tests changed at the same time. **Carried out**: commits `65f765f` (3.1), `767817e` (3.2), `f52fc9a` (3.3), `8e4f969` (3.4), `f8fa45c` (3.5), `228c4f9` (3.6) and `c1801d3` (3.13), merge commit `2905e80`; all 58 cases with 167 inputs pass | Batch 0 merged | gcc on this machine; all unit tests pass | Next version |
| Process | The host-side checks of 3.12 in continuous integration: `.github/workflows/ci.yml` runs ten commands (the unit tests, the tests of the scanner, the syntax checks of the shim and of `runtime/hue_init.c`, the exit codes of `build.sh`, the document pairing check) and does not compile. **Carried out**: commit `93c1182`, merge commit `f8836a8`. The eleventh command suggested in section 9.3 (compiling and running the x86_64 build of `hue-init`) has not been added | Batch 0 merged (`scripts/test_host.sh` has to exist); gcc and Python on the hosted runner | Run one by one on this machine, every exit code 0; continuous integration passes on the hosted runner (waits for the push) | Not applicable: the program is not changed |
| Preparation | Method 1 of section 9: the few places of `runtime/hue_init.c` that depend on the architecture are selected by architecture, with the aarch64 code kept as it is; the host-side tests gain the compilation and the run of the x86_64 build (H-01 to H-07). **Not carried out** | None: nothing is downloaded and no decision is needed | The preprocessed output of the aarch64 branch is byte for byte the same before and after the change; the x86_64 build gives no new warning; H-01 to H-07 pass on this machine | Not released on its own: the aarch64 code is unchanged |
| 2 | 3.7, 3.8, 3.9: `PTRACE_GET_SYSCALL_INFO`, `TRACEVFORK`, the process table; at the same time update the comment at the top of `runtime/hue_init.c` so that it agrees with the code (section 6); 3.15: make `hue-init` exit with an error when a configuration value does not fit. **Carried out on its own**: commit `6220062`, merge commit `d5b05ed`, unit tests E-28 to E-30 pass; its compile check with the target toolchain and its exit code case on a device stay in this batch | Batch 0 merged; the preparation step (section 9); writing needs no decision | On this machine with x86_64: H-08 to H-11 and the unit tests of 3.9 (section 9.3); a compile check for AArch64 (cross toolchain or build machine); on a device S-01, C-06, C-07, G-11 and the new cases (including the exit code case of 3.15); a signed `hue-init` | Next version |
| 3 | 3.10, the first stage of 3.11 and 3.14: completing the system calls; the location check and the report for the scratch area; not rewriting when a read fails part of the way through in `read_string` | Batch 2 passed on a device | On this machine with x86_64: H-12 to H-14 (section 9.3); on a device Y-03, Y-04, Y-06, Y-07, W-01 to W-03 and the new cases (including the case of 3.14); the helper programs have to be signed with the user certificate | Next version, or the patch version right after it |
| 4 | Second stage of 3.11: allocating the scratch area with `mmap` | Confirmation by the chief architect (7.1); batch 3 passed on a device | Device; signing | The version after next |
| 5 | 4.1: `..`, symbolic links, relative paths, failing instead of going ahead | D-3 decided as "is a security boundary" | Device; many new cases; a feasibility assessment first | To be scheduled separately |
| 6 | Second step of 4.2: moving the overlay into the tracer | D-4 | Device; joint testing with PolarisTerm | To be scheduled separately |
| 7 | 4.3: the shim | The decision on keeping or removing the shim | gcc on this machine | Depends on the decision |

Verification on a device, for every batch, needs: a HarmonyOS computer; a `hue-init` compiled and signed on the build machine; a test image laid out according to the image specification; and helper programs that issue given system calls (signed with the user certificate). These conditions are the same as those of sections 7.1 and 7.3 of the test plan.

## 6. Effect on the documents

As the contributing guide requires, the documents are updated in the same merge request that changes the behaviour. The table below lists what has to change once each fix lands. Some of the changes to the image specification wait for D-4; the table says so.

| Fix | `docs/how-it-works` | `docs/image-spec` | Others |
|---|---|---|---|
| 3.1, 3.2 (`getcwd`) | Updated (after batch 1): the reverse translation table of 2.4 no longer has the row "starts with `$IMAGE/storage/Users/currentUser`"; it states that an empty remainder after removing `$IMAGE` gives `/` | No change | G-03, G-05, G-08, G-10 and G-15 in section 3.6 of the test plan (the expected results in the test plan are still the ones from before the change) |
| 3.3, 3.4 (prefix boundaries, no image) | Updated (after batch 1): before the rules table of 2.4 it is stated that the end of the path or `/` has to follow a prefix; rule 3 states that `HUE_IMAGE_ROOT` has to be set; rule 4 states that `$HOME_REAL/.hue/…` falls through to it without an image; `HUE_IMAGE_ROOT` in 2.5 states that rule 2 does not look in the image and rule 3 does not apply when it is empty | No change | E-12, E-13, E-19 to E-21 and E-26 in the test plan (the expected results in the test plan are still the ones from before the change) |
| 3.13 (first step of normalisation) | Updated (after batch 1): before the rules table of 2.4 it is stated that `.` components, consecutive slashes and a `..` directly after the root are removed before the rules are matched, that other `..` components stay as they are, and that a trailing slash is kept | No change | E-16 and E-17 in the test plan (the expected results in the test plan are still the ones from before the change) |
| 3.5 (paths too long) | Updated (after batch 1): 2.3 states that a path argument with no terminating null character within `PATH_MAX` bytes is not rewritten and that one line is printed; 2.4 states that a translated path that does not fit in the buffer is neither truncated nor rewritten and that one line is printed | No change | E-18 in the test plan (the expected results in the test plan are still the ones from before the change) |
| 3.6 (logging switch) | Updated (after batch 1): `HUE_TRACE_DEBUG` in 2.5 states that not set, an empty string or `0` mean off and that other values mean on | No change | D-03 in the test plan (the expected results in the test plan are still the ones from before the change) |
| Batch 2 (3.7 to 3.9) | No change | No change | The comment at the top of `runtime/hue_init.c` (`H:1-41`) does not agree with the code and is updated together with batch 2: the description of `HUE_TRACE_DEBUG` (line 19, which still says logs are printed "when set"); the rules table (lines 21-34, which lack the prefix boundaries, the normalisation, the two rules for the case without an image and paths that are too long); the description of the reverse translation (line 38, which still lists `$IMAGE/storage/Users/currentUser/…`). Sections 2.6 and 3 and item 11 of section 7.2 of the architecture were updated after batch 1 |
| 3.7 (entry and return) | First point of 2.3: becomes "`PTRACE_GET_SYSCALL_INFO` decides first; the toggle table is used only when the kernel does not support it" | No change | Architecture 2.3, item 13 of section 6, item 9 of 7.2; S-01 and C-06 in the test plan |
| 3.8 (`vfork`) | Table of trace options in 2.1: add `PTRACE_O_TRACEVFORK` | No change | Architecture 2.1, item E of 7.1, item 6 of 7.2; C-07 in the test plan |
| 3.9 (table limit) | 2.3: remove "at most 64 entries" | No change | Architecture 7.2 item 7; C-06 in the test plan |
| 3.10 (system calls) | Table in 2.2: add the newly handled system calls with the arguments each one has rewritten; `renameat` gets two paths; `symlinkat` gets two arguments; delete "`linkat` and `truncate` have no rewrite"; add a paragraph listing the system calls that are deliberately not handled; state that `readlink` returns a physical path | Translation table of section 4: not involved; when it is rewritten under D-4, either write limits such as "`renameat` rewrites only the old path" into the specification or leave them out | Architecture section 4 and 7.2 item 4; Y-03, Y-04, Y-06 and Y-07 in the test plan |
| 3.11 (scratch area) | Third point of 2.3: state how the location of the scratch area is chosen and that the call is not rewritten but reported when it does not fit; once the second stage is merged, change it to allocation with `mmap` | No change | Architecture 2.5 and 7.2 item 5; W-01 and W-02 in the test plan |
| 3.14 (`read_string`, read fails part of the way through) | Second point of 2.3: state that a path argument that cannot be read is not rewritten and that one line is printed | No change | Architecture 2.5 and 7.2 (one new item); a new case on a device in the test plan |
| 3.15 (reading the configuration) | Updated (after 3.15 was carried out): after the environment variable table of 2.5, state that when a value does not fit `hue-init` prints one line and ends with exit code 1 without starting the traced program; `HUE_JOB_HOME` at most 4084 bytes, the other three at most 4095 bytes | No change | Architecture updated: 2.4 (exit code table, one more row), 2.6 and 7.2 (item 14). Test plan: new unit test inputs E-28 to E-30 and one new case on a device (the test plan is updated by testing) |
| Preparation step (section 9) | No change: the behaviour on aarch64 is unchanged | No change | Test plan: a new group of cases that run on this machine, H-01 to H-14, and the eleventh command for section 6.1 are suggested (section 9.3; the test plan is updated by testing); the comment at the top of `scripts/test_host.sh` (if the cases go into it) |
| 4.1 (security boundary) | 2.3: add the description of path normalisation and symbolic links; before the rules table of 2.4, say at which step normalisation happens | Platform constraints in section 1 and section 4: rewritten according to D-3 and D-4 | The statement of boundaries in the README (requirement REQ-24) |
| 4.2 (overlay) | 2.3: state what happens when a file in the lower layer is written | Overlay in 4.1 and tamper protection in section 8: rewritten under D-4 or marked as planned | Architecture item 7 of section 6 and item 8 of 7.2 |
| 4.3 (shim) | The description of `faccessat` in 3.5 | No change | Section 4 of the test plan |
| PB-11 (`hue-init` missing) | No change | No change | The documents of PolarisTerm; architecture 5.1 (the decision exists, see 7.3; the description of the current state is rewritten once the change on the PolarisTerm side lands) |
| PB-09, PB-13, PB-19 (limits kept) | No change; the limits are already stated | No change | The README states the supported range and the boundaries (requirements REQ-04, REQ-24) |

## 7. New matters for the owner or the chief architect to decide

### 7.1 Whether `hue-init` may make a traced process call `mmap` (second stage of PB-06)

- **Background.** 3.11 explains the problem with the scratch area. The first stage guarantees that no other memory is corrupted, but threads with small stacks fall back to "not rewritten, executed with the original path". The only way to remove the problem completely is to give the scratch area memory of its own; `hue-init` has no way to allocate memory in the traced process directly and can only save the registers, turn the call into `mmap`, and restore them afterwards. This is a common technique for debuggers and uses the same ptrace features as today, but it is a new mechanism for this repository and has not been tried on a device.
- **Options.** (1) Agree; carry it out as batch 4 and verify it on a device first. (2) Do not agree; stop at the first stage and write "not rewritten in threads with small stacks" into the known limits.
- **Recommendation.** (1), after batch 3: first count on a device how often the first stage reports the situation, then decide whether it is worth doing.
- **Effect of leaving it undecided.** Path calls in threads with small stacks keep running with the original path, and nothing says how common the situation is.

### 7.2 How to handle absolute symbolic links in images (PB-08)

- **Background.** The tracer rewrites arguments at the entry of the system call; the kernel does not pass it again when it resolves a symbolic link. Images of common Linux distributions contain many symbolic links that point at absolute paths (for example commands under `/usr/bin` pointing at files under `/etc/alternatives`); in HUE these links resolve to paths on the device. This is a boundary of the current approach, not an oversight in one place (architecture 7.3).
- **Options.** (1) The image specification requires symbolic links to be relative, and PolarisTerm rewrites absolute links into relative ones when it imports an image; `hue-init` does not change. This needs PolarisTerm's cooperation, and the details of how links are kept at import time have to be confirmed first. (2) As part of being a security boundary, the tracer resolves paths component by component (4.1). (3) Accept the current state and write it into the known limits.
- **Recommendation.** First write it into the documents truthfully as in (3); once D-3 is decided as "not a security boundary", evaluate (1). Rewriting links at import time only affects the links in the image; links created while a job runs are handled by 3.10.
- **Effect of leaving it undecided.** Some commands in images of this kind cannot be used in HUE, and users do not know why.

### 7.3 What should happen to a job when `hue-init` is missing (PB-11)

- **Background.** When `.hue-bin/hue-init` does not exist, PolarisTerm reports an error for a terminal session but runs a job directly with the system's shell, without any path translation (architecture 5.1). The exit code of the job looks normal, but the job ran on the device's file system.
- **Options.** (1) The job reports an error too, consistent with terminal sessions: the job ends with a clear error, and the log states the reason. (2) Keep the fallback, but mark "this job did not go through translation" in the job record and the log. (3) Keep the current behaviour.
- **Decision.** Decided: (1), the job reports an error too when `hue-init` is missing and does not fall back to the system shell. The basis is the boss's answer of 2026-12-30 01:03 to question 340 of the PolarisTerm line (the boss chose "B"); what this product line received is the gist relayed by the chief coordinator — "change the documents, and have jobs always run through `hue-init`" — which corresponds to (1). The original text of the answer has not arrived yet; once it has, the project manager will arrange a check against it. This item is the same matter as item 10 of the decision list of the PolarisTerm line; the change is on the PolarisTerm side, and when it is carried out follows that line's decision on "when program changes may start".

### 7.4 Whether `SIGSTOP` and `SIGTSTP` should be able to stop a program (PB-19)

- **Background.** The tracer drops these four signals (`H:354-356`) because a newly traced process appears with a `SIGSTOP` stop, and tracing that started with `PTRACE_TRACEME` cannot tell "the `SIGSTOP` of a new process" from "a `SIGSTOP` the program received". Supporting job control means starting the tracing with `PTRACE_SEIZE` instead and observing group stops with `PTRACE_LISTEN`; the change is in the core of the trace loop.
- **Options.** (1) Do not support it; write it into the known limits. (2) Support it, as a separate change after batch 3.
- **Recommendation.** For the project manager to decide according to what terminal sessions actually need; until then, treat it as (1).
- **Effect of leaving it undecided.** Ctrl-Z has no effect in a terminal session; nothing else is affected.

### 7.5 Matters for the coordinator to pass on to PolarisTerm

1. **Handling a missing `hue-init`** (decided, see 7.3; it is the same matter as item 10 of the decision list of the PolarisTerm line): the job reports an error too and does not fall back to the system shell, consistent with terminal sessions.
2. **Removing write permission from the image directory when an image is deployed** (first step of PB-10): section 8 of the image specification already requires this; add it to the steps by which PolarisTerm imports or deploys an image. Until the overlay is implemented, writes by jobs to files in the lower layer then fail instead of changing the shared image.
3. **Absolute symbolic links** (after the decision in 7.2): if it is decided to rewrite links at import time, PolarisTerm implements it.
4. **Updating the record of what is taken**: once the next version of the runtime is signed, PolarisTerm updates the version and the SHA-256 in `deps/hue.json` and keeps the artifacts of the previous version so that a rollback is possible (D-5).

## 8. What was not verified

- The whole behaviour of `hue-init` on the device: what this document says about it comes from reading the code and from the probes on this machine, and the probes reproduce only the kernel side.
- The version of the device kernel and whether it supports `PTRACE_GET_SYSCALL_INFO`; how the C library of the target platform implements `vfork`, `posix_spawn`, `rename` and `chmod`.
- Whether `/proc/<pid>/maps` can be read on the device.
- Whether injecting an `mmap` call into a traced process works on the device (7.1).
- How the C library of the target platform implements system calls other than `readlink` that return a path; whether the return value of `readlink` should be translated back.
- Which system calls the tools in an image actually issue (the same as section 8 of the test plan).
- Whether the `RUN` step of a build in PolarisTerm has the same fallback when `hue-init` is missing (section 5.2 of the architecture only describes running through `hue-init`).
- How symbolic links are kept when an image is imported, and whether rewriting absolute links is feasible (7.2).
- The result of continuous integration on the hosted runner: the ten commands added in the fifth wave (3.12) have only been run one by one on this machine; it can be seen after the push.
- For PB-24 (3.15), after it was carried out: the exit code of `hue-init` on a device and the line on standard error, and its compilation with the target toolchain. On this machine only the return value of `load_config`, the values it reads and the lines it prints were checked (unit tests E-28 to E-30), together with the syntax check of `runtime/hue_init.c`; a `hue-init` for aarch64 was neither compiled nor run. On the x86_64 build linked with the stub header, exit code 1 and the line were checked (H-07 in section 9.3); the run on a device has not been done.
- The prototype of section 9 was run only on this machine (x86_64, glibc). The preprocessed output of the aarch64 branch is the same as before the change, but it has still not been compiled with the target toolchain. Whether several things seen on this machine are the same on the target platform was not verified: `sh` creates children with `vfork`; the child of `posix_spawn` has a very small stack before `execve`, so the scratch area cannot be written; in a thread with a 32 KiB stack the write into the scratch area lands on a neighbouring mapping. Whether the host-side script of section 9.3 can run on the hosted runner was not verified either.

## 9. Running and verifying the trace loop on this machine (x86_64)

**Conclusion: worth doing, as a preparation step before batch 2, by method 1 of 9.2.** The method is to gather the few places of `runtime/hue_init.c` that depend on the processor architecture into one small block selected by architecture: the aarch64 code stays as it is, and an x86_64 version is added that is selected only by the host-side tests. The three items of batch 2 and the architecture-independent logic of batch 3 can then be run on this machine with real child processes before the build machine and the device are available. It does not replace compilation with the target toolchain and verification on a device (9.3 lists what can still be verified only there). There is nothing for the owner or the chief architect to decide.

This section is based on a prototype made on 2026-12-30 on commit `c7d3553` of this repository: `runtime/hue_init.c` was copied outside the repository, changed by method 1 of 9.2, compiled with the gcc of this machine (x86_64, Linux kernel 7.0, glibc) and run. The prototype was not put into the repository; this section is a plan only. Line numbers are those of `runtime/hue_init.c` at `c7d3553` and equal the `H:line` references of the main text (after `8ee8462` only the content of line 268 of this file changed).

### 9.1 Which parts of `runtime/hue_init.c` depend on the processor architecture

There is one criterion: does this place touch "the layout of the registers" or "the numbers of the system calls"? If it does, it depends on the architecture; everything else does not.

| Part | Lines | Depends on the architecture? |
|---|---|---|
| Including `<asm/ptrace.h>`, for `struct user_pt_regs` | `H:55` | Yes |
| Including `<sys/user.h>` | `H:45` | No: the aarch64 code uses nothing from it; on x86_64 it provides `struct user_regs_struct` |
| The fallback definition of `NT_PRSTATUS` | `H:57-59` | No |
| The number of `PTRACE_GET_SYSCALL_INFO`, `struct hue_syscall_info`, the two constants for entry and return | `H:61-77` | No: the layout of the structure does not depend on the architecture. The value of its `arch` field does, and the code does not read it |
| The table of system call numbers (the 14 `SC_*` macros) | `H:79-93` | Yes: the table holds the numbers of aarch64 |
| `read_string` | `H:101-116` | No: `PTRACE_PEEKDATA` reads `sizeof(long)` bytes at a time, which is 8 on both architectures |
| `write_scratch`, the scratch area 64 KiB below the stack pointer | `H:120-137` | No: which mapping the place falls into depends on the kernel and the stack of the thread (probe A.3), not on the architecture |
| `rewrite_path_arg`: reading the path, translating, writing the scratch area, the log | `H:140-159` | No |
| `rewrite_path_arg`: changing the argument register, `PTRACE_SETREGSET` | `H:161-168` | Yes: the indexes 0 to 5 of `regs[]` are x0 to x5 |
| The toggle table | `H:171-185` | No |
| `write_back` | `H:187-198` | No |
| The buffer table of `getcwd` | `H:200-212` | No |
| `handle_getcwd_exit`: reading the buffer, translating back, writing back, the log | `H:221-226`, `230` | No |
| `handle_getcwd_exit`: reading and writing the return value, `PTRACE_GETREGSET`, `PTRACE_SETREGSET` | `H:216-220`, `227-229` | Yes: the return value is in x0, that is, `regs[0]` |
| `handle_syscall_entry`: dispatching on the system call number, which argument is the path | `H:236-253` | The number does (it uses the table at `H:79-93`); the index does not: `openat`, `newfstatat`, `renameat` and the like have the same argument positions on both architectures |
| `handle_syscall_entry`: fetching the registers with `PTRACE_GETREGSET` | `H:255-258` | Yes: the type of the structure |
| The start of `main`: reading the configuration, `fork`, `PTRACE_TRACEME`, `SIGSTOP`, `execvp` | `H:263-283` | No |
| The trace options, the initial stop | `H:285-297` | No: the meaning of the `PTRACE_O_*` bits does not depend on the architecture |
| The trace loop: `waitpid`, exit codes, event numbers, dispatching and forwarding of signals | `H:299-323`, `349-361` | No |
| The trace loop: the call of `PTRACE_GET_SYSCALL_INFO` and dispatching on `op` | `H:324-335` | No: at entry the kernel gives the system call number, the arguments and the stack pointer in a format that does not depend on the architecture (usable only once 3.7 has been corrected) |
| The trace loop: reading the registers directly in the toggle-table fallback (the number `regs[8]`, the arguments, `sp`) | `H:337-346` | Yes |

The registers of the two architectures correspond as follows; the x86_64 version of method 1 is written according to this table:

| Use | aarch64 (`struct user_pt_regs`, 272 bytes) | x86_64 (`struct user_regs_struct`, 216 bytes) |
|---|---|---|
| The 6 arguments of a system call | `regs[0]` to `regs[5]` (x0 to x5) | `rdi`, `rsi`, `rdx`, `r10`, `r8`, `r9`, not contiguous in the structure |
| The system call number | `regs[8]` (x8) | `orig_rax` |
| The return value | `regs[0]` (x0) | `rax` |
| The stack pointer | `sp` | `rsp` |
| The requests used to read and write the registers | `PTRACE_GETREGSET`, `PTRACE_SETREGSET`, `NT_PRSTATUS` | The same |

So only three things depend on the architecture: the structure of the registers and the indexes of its fields (`H:161-168`, `216-220`, `227-229`, `255-258`, `337-346`); the numbers of the system calls (`H:79-93`, and their use at `H:236-253`); and the header included for the sake of the structure (`H:55`). The remaining nine tenths or so of the code — reading and writing strings, the scratch area, the two tables, translating `getcwd` back, the trace options, signals and exit codes, the call of `PTRACE_GET_SYSCALL_INFO` — do not depend on the architecture, and that is exactly the part worth running on this machine.

### 9.2 Candidate methods

**Method 1 (recommended): one small block selected by architecture in the same file, with the aarch64 lines kept as they are.**

- **Where and what to change.** After `H:59`, add a block of about 25 lines: it defines the name of the register structure type and three macros (reading the return value, reading the system call number, reading the stack pointer), and for x86_64 a small function that returns the address of the register for a given argument index. The table of numbers at `H:79-93` is put under conditional compilation: the 14 lines for aarch64 stay untouched, and the x86_64 version uses the `SYS_*` macros of `<sys/syscall.h>`. 8 lines of the body change: 4 lines of `struct user_pt_regs` become the type name, and `regs.regs[0]` (3 lines) plus the line holding `regs.regs[8]` and `regs.sp` become macros; the line of `rewrite_path_arg` that changes the argument register keeps the aarch64 form verbatim in the other branch of the conditional. The prototype changed this way has 55 lines added and 8 lines changed.
- **How the version is selected.** The condition of the block is "`HUE_HOST_TEST` is defined and the machine is x86_64"; only when both hold is the x86_64 version chosen, otherwise it is aarch64 in every case. `scripts/build.sh` does not define `HUE_HOST_TEST`, so the official build always takes the aarch64 branch; only the host-side tests add `-DHUE_HOST_TEST` when compiling. Without this definition, the syntax check made on this machine is exactly what it is today (`H:55` is still replaced by `tests/stub/asm/ptrace.h`).
- **Does the aarch64 code path change?** No; there are three layers of assurance: (1) the change is confined to these 8 lines and the two conditional blocks, and every line of the aarch64 branch is either untouched or replaced by a macro that, on aarch64, expands to exactly the tokens written before, for example `HUE_REG_RET(regs)` expands to `regs.regs[0]`; (2) before the commit of the preparation step is merged, the file before and after the change is preprocessed once each (`gcc -E -P -I tests/stub`, without `HUE_HOST_TEST`), and the two outputs must be the same byte for byte — in the prototype both were 115845 bytes and `cmp` found no difference. This is a one-time check and need not go into continuous integration: later commits change either code shared by the two branches or code inside one branch, which this step does not concern; (3) once the target toolchain is available, both versions, before and after the change, can be compiled for aarch64 and the disassembly of `hue-init` compared, as a check after the fact (optional).
- **Risks.** (1) The x86_64 version is code for tests only but lives in `runtime/`: a mistake in it does not affect the official build, but it makes the results of the tests on this machine unreliable, so its cases have to be checked against the expectations of 9.3 one by one. (2) The table of numbers becomes two tables: for every system call 3.10 adds, both have to be extended; only the x86_64 one can be checked on this machine, and the numbers for aarch64 can still only be checked against the kernel headers and on a device. (3) Passing on this machine does not mean passing on the device; what can still be verified only there is listed in 9.3. (4) When the x86_64 build is compiled with `-Wall -Wextra`, `event` at `H:320` gives a "variable set but not used" warning; it is an old one and unrelated to this change.
- **Rollback.** Revert the one commit of the preparation step. The changes of the later batches do not depend on its structure (3.7 and 3.8 change lines that do not depend on the architecture, and the table of 3.9 is in a compilation unit of its own); after the revert the trace loop merely cannot be run on this machine any more.

**Method 2: split the architecture-dependent part into a few small functions, with the x86_64 implementation only under `tests/`.**

- **Where and what to change.** A new header declares four functions (fetching the system call number and the arguments, changing one argument, reading the return value, writing the return value); the aarch64 implementation moves out of `runtime/hue_init.c` into a new file under `runtime/`, and `scripts/build.sh` adds it when compiling; the x86_64 implementation goes under `tests/` and is linked only by the host-side tests. The roughly 20 lines that read or write the registers directly in `rewrite_path_arg`, `handle_getcwd_exit`, `handle_syscall_entry` and the fallback become function calls; an estimated 60 to 80 lines change, plus two new files and one change to `scripts/build.sh`.
- **Does the aarch64 code path change?** Yes, but only in structure: the same statements move from their old functions into new ones, and the two steps — `handle_syscall_entry` fetching the registers and `rewrite_path_arg` writing them back — become two function calls. The meaning is the same, but it cannot be proven on this machine: the preprocessed output is no longer comparable (the statements have moved), and compiling for aarch64 still waits for the target toolchain. `scripts/build.sh` has never been run on the build machine; adding a source file to it now would stack two unverified changes.
- **How to assure it.** Only by review, and by compiling and comparing the disassembly once the target toolchain is available.
- **Risks.** More than method 1: the aarch64 code has moved but cannot be compiled on this machine; the build script changes.
- **Rollback.** Revert the commit.
- **Assessment.** A cleaner separation, with no conditional compilation in the loop; but it touches the aarch64 code at the very moment when being conservative matters most. Not recommended now; it can be considered again once the target toolchain is available and the compile check for aarch64 can be made.

**Method 3: do not run the trace loop; only split the architecture-independent logic into pure functions for unit tests.**

- **Where and what to change.** These are the items already listed in 3.12: the process table of 3.9 (a compilation unit of its own), the "choice of location" of the first stage of 3.11, the table of 3.10 that says which arguments a system call has, and the "fits in the buffer" decision of PB-21. The code in `runtime/hue_init.c` that reads and writes the registers directly stays as it is.
- **Does the aarch64 code path change?** The code of the trace loop does not; the functions split out are moved out of the loop and have the same "moving" problem as in method 2, but on a much smaller scale, and these functions are to be written afresh anyway.
- **Risks.** Very low.
- **Rollback.** Revert the commit.
- **Assessment.** This should be done, but it does not verify the trace loop itself: the correction of `PTRACE_GET_SYSCALL_INFO`, the new stops brought by `TRACEVFORK`, writing back the return value of `getcwd`, writing the scratch area, signals and exit codes are only executed when real child processes are run. These are exactly the places batch 2 changes.

**Using an x86_64 substitute only in the tests, without changing the structure of `runtime/`: cannot make rewriting work.** The reason is the layout of the registers: on aarch64 `regs[0]` is the first argument at the entry of a system call and the return value on return; on x86_64 the two are `rdi` and `rax`, 4 words apart in the structure; aarch64 reads the system call number from `regs[8]`, while on x86_64 the number is in `orig_rax` and the place of `regs[8]` is `r9`. What the code hard-codes are indexes, and a substitute header with a fixed layout cannot make the same index land on the right register in both places. Without changing `runtime/`, what can be done on this machine is only: link and run the x86_64 `hue-init` with the existing stub header and check start-up, exit codes and "no path is rewritten" (done after the eighth wave), and take single functions out and run them as probe A.4 does.

### 9.3 What can be verified on this machine once this is done, and how

**What can be verified on this machine.** Every row of the table below was run in the prototype with real child processes (the third column gives the result). The x86_64 program was compiled like this: `gcc -O2 -Wall -Wextra -DHUE_HOST_TEST -I runtime runtime/hue_init.c runtime/hue_path.c`; the traced programs were put into a temporary directory that served as the image (copies of this machine's `sh`, `ls`, `cat`, `pwd` and `echo`, and the helper program built from `tests/helper/hue-test-helper.c`), with `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL` pointing at subdirectories of the temporary directory. The helper issues its system calls through the `SYS_*` macros of `<sys/syscall.h>`, so on x86_64 it issues the x86_64 numbers and needs no change.

| Fix | How to verify on this machine | Result in the prototype |
|---|---|---|
| 3.7 (`PTRACE_GET_SYSCALL_INFO`) | With `HUE_TRACE_DEBUG=1`, check the line with the return value; entry stops rewrite paths, return stops handle only `getcwd`; the fallback path for a kernel without support still works | In the prototype 3.7 and 3.8 were changed together; after the change, rewriting and translating `getcwd` back were both correct, and so were 100 children created with `fork`. The effect of 3.7 alone (the toggle table no longer takes part in the decision) was not measured separately on this machine, and the prototype did not add the log line with the return value |
| 3.8 (`TRACEVFORK`) | `vfork-fstat` and `spawn` of the helper; check whether the system calls of the child have a `sc-path` line and whether the inode `newfstatat` reports is that of the file in the image | Without the option (that is, the current code) the child is not traced at all: `vfork-fstat /bin/sh` reports the inode of the file this machine's `/bin/sh` points at, and no log line comes from the child. With the option the log has the child's line, and the inode is that of the file in the image |
| 3.9 (process table) | `fork-getcwd 100` and `threads 100 0 /bin/sh` of the helper, run in `$JOB_HOME/proj`; check the result of `getcwd` in every process | With the current code the `getcwd` of all 100 children is translated back to `/root/proj`: they are created one after another, so the table never holds more than 64 entries. Verifying 3.9 needs more than 64 processes stopped at the same time between the entry and the return of `getcwd`; whether the helper brings this about was not verified |
| 3.10 (table of system calls) | `syscall renameat`, `symlinkat`, `linkat`, `truncate`, `fchmodat` and others of the helper; check the files seen from outside, and that in one call the two paths point at different strings | The prototype ran only the system calls handled today (`openat`, `newfstatat`, `chdir`, `getcwd`, `execve`), all of which were rewritten as expected on x86_64. The new system calls can be run only once 3.10 has been coded; what is verified then is "which argument is rewritten", and the numbers are those of x86_64 |
| 3.11, first stage (place of the scratch area) | `thread 32768 /bin/ls` of the helper: `newfstatat` in a thread with a 32 KiB stack. After the change no rewrite and one line on standard error are expected | With the current code this call is rewritten (it reports the inode in the image): the address 64 KiB below the stack pointer lies in a neighbouring mapping, the write succeeds, in agreement with probe A.3. Another case (seen with `TRACEVFORK` added): in the first system calls of a child created by `posix_spawn` the scratch area cannot be written, the log has `[hue] scratch poke failed`, and the call goes ahead with the original path |
| 3.14 (`read_string`, read fails part of the way through) | `openat-eof` of the helper: a path without a terminating null character at the end of a page, the next page unmapped. After the change no rewrite, one log line and `EFAULT` from `openat` are expected | PB-23 was reproduced: untraced, `openat` returns `EFAULT`; traced, the tracer puts the 8 bytes read together with the uninitialised content of the buffer, translates and rewrites that as a path (the log has `sc-path /tmp/aaa/… → $JOB_TMP/aaa/…`), and `openat` returns `ENOENT` |
| 3.15 (reading the configuration) | `HUE_IMAGE_ROOT` set to a value of 4096 bytes, run `hue-init /bin/echo hi` | One line `[hue] HUE_IMAGE_ROOT is too long, not started`, exit code 1, `echo` did not run (the same as the check made after the eighth wave with the stub header) |
| 3.5, the half in the tracing part | `openat-long 4096` of the helper | Standard error has `[hue] path too long, not rewritten`; `openat` returns `ENAMETOOLONG` |
| Exit codes and signals (X-04 to X-08, S-03, S-05 of the test plan) | `sh -c 'exit 7'` (7); `sh -c 'kill -TERM $$'` (143); `sigtrap` of the helper (prints one line, exit code 0); after `trap … USR1`, send `USR1` to the shell itself (prints `caught`, `done`) | All as expected. These use only code that does not depend on the architecture and can be added to the cases on this machine now |
| Translating `getcwd` back (the kind of G-09, G-11 to G-15) | `cd /tmp && pwd` should print `/tmp`; `cd / && pwd` should print `/`; `cd /root/proj && pwd` should print `/root/proj` | Running `hue-init /bin/sh -c 'cd /tmp && /bin/pwd'` directly prints the physical path: this machine's `sh` (dash) creates children with `vfork`, and `pwd` is not traced (PB-02). With `TRACEVFORK` added, all three print the expected result, and after `cd /` the result is `/` (PB-15) |

**Two things seen in the prototype that were not recorded before.** (1) This machine's `sh` creates children with `vfork`. When the command consists of a single command (for example `sh -c 'ls /bin'`), dash replaces itself with `execve` and creates no child; in every other case each command runs in a child created with `vfork`. So on x86_64 most commands started by `sh -c '…'` are the untraced children that PB-02 describes; every case on this machine that needs the child to be traced has to wait for 3.8 to be merged, or to use the helper program instead (it uses `fork`). Whether the C library and the shell of the target platform also use `vfork` was not verified. (2) With `PTRACE_O_TRACEVFORK` added, the child of `posix_spawn` is traced, but its `execve` is still not rewritten, and the program of this machine is what runs: glibc's `posix_spawn` has the child share the address space of the parent before `execve` and run on a very small stack (strace shows only 8 KiB mapped before `clone`); the 64 KiB below the stack pointer are not mapped, the scratch area cannot be written, and the call goes ahead with the original path. That is to say, the statement in the "behaviour change" of 3.8 that "a program that uses `posix_spawn` finds files in the image for the first time inside such children" holds on this machine only after 3.11; whether the same holds on the device depends on the implementation of the C library of the target platform and was not verified.

**What can still be verified only with the target toolchain and on a device.** Running on this machine is of no help for these:

- The register offsets of aarch64: the field order of `struct user_pt_regs` comes from the `asm/ptrace.h` of the target toolchain; what this machine used is the stub copied from the kernel headers (`tests/stub/asm/ptrace.h`). Whether the kernel of the device accepts the 272 bytes written back by `PTRACE_SETREGSET` is not answered here; what was checked on this machine was 216 bytes on x86_64.
- The system call numbers of aarch64 (`H:79-93` and those 3.10 adds): what ran on this machine were the numbers of x86_64.
- The headers of the SDK: the headers of musl differ from those of glibc. For example `PTRACE_GET_SYSCALL_INFO` is defined in the `<sys/ptrace.h>` of glibc, the comment at `H:61` says that of musl does not have it, and the `#ifndef` at `H:61-64` is there for the latter; whether the `<sys/user.h>` included at `H:45` exists in the target toolchain is not answered by compiling here; and what each system call is called in musl, and whether it exists there, can be known only there.
- The behaviour of musl: `execvp`, `waitpid`, `vfork`, `posix_spawn` and `getcwd` are implemented differently in musl and in glibc, so the system calls the program actually issues differ too.
- The version and configuration of the device kernel: whether `PTRACE_GET_SYSCALL_INFO` is supported (versions before 5.3 return `EIO`, and the toggle table is used); whether `PTRACE_TRACEME` succeeds in an application process; whether the signed program can be traced at all; whether `/proc/<pid>/maps` can be read; whether automatically traced children inherit `PTRACE_O_EXITKILL`.
- The layout of thread stacks on aarch64: the scratch area lies 64 KiB below the stack pointer; which mapping it falls into in a thread with a small stack depends on how the kernel and the C library allocate the stack (probe A.3 and this section saw x86_64).
- The behaviour after signing: how the exit code and the log line appear in the job record of PolarisTerm, and what the physical `/bin/sh` and `/tmp` of the device are like.
- The compilation with the target toolchain itself: warnings and errors under clang with `--target=aarch64-linux-ohos` (compiling here with `-Wall -Wextra` gave only the old warning at `H:320`).

**A group of cases that the test plan could add (a suggestion only; `docs/testing` is updated by testing).** The numbers `H-` are suggested; they run on this machine, provided method 1 has been carried out and a host-side script builds the x86_64 `hue-init`, the helper program and a temporary image (either inside `scripts/test_host.sh` or in a script of its own). The expected results are those of the code after the fixes have been carried out.

| ID | Steps | Expected result | Fix | When it can pass |
|---|---|---|---|---|
| H-01 | `hue-init /bin/echo hi` | Prints `hi`, exit code 0; without `HUE_TRACE_DEBUG`, standard error has no line starting with `[hue]` | — | Preparation step |
| H-02 | `hue-init /bin/ls /bin`, with only a few files placed in the image's `bin/` | Lists the files in the image's `bin/`; with `HUE_TRACE_DEBUG=1` there is a line `sc-path /bin/ls → $IMAGE/bin/ls` | — | Preparation step |
| H-03 | `hue-init /bin/cat /tmp/<file>`, with the file placed in `$JOB_TMP` | Prints the content of that file in `$JOB_TMP` | — | Preparation step |
| H-04 | `hue-init /bin/sh -c 'exit 7'`, `'exit 255'`, `'kill -TERM $$'`, `'kill -KILL $$'`, `'sleep 30 & exit 5'` | Exit codes 7, 255, 143, 137 and 5 in turn; the last one returns without waiting for `sleep` | — | Preparation step |
| H-05 | `sigtrap` of the helper; `sh -c 'trap "echo caught" USR1; kill -USR1 $$; echo done'` | The former prints one line and exits with code 0; the latter prints `caught` and `done` | — | Preparation step |
| H-06 | `openat-long 4096` of the helper | No rewrite, one line `path too long` in the log, `openat` returns `ENAMETOOLONG` | 3.5 | Preparation step |
| H-07 | `HUE_IMAGE_ROOT` set to a value of 4096 bytes, run `hue-init /bin/echo hi` | One line `[hue] HUE_IMAGE_ROOT is too long, not started`, exit code 1 | 3.15 | Preparation step |
| H-08 | `hue-init /bin/sh -c 'cd /tmp && /bin/pwd'`; `'cd / && /bin/pwd'`; `'cd /root/proj && /bin/pwd'` | Prints `/tmp`, `/` and `/root/proj` in turn | 3.8; 3.1, 3.2 | Batch 2 |
| H-09 | `vfork-fstat /bin/sh` of the helper; `spawn /bin/echo hello` | The former: the log has the child's `sc-path /bin/sh → $IMAGE/bin/sh`, and `newfstatat` reports the inode of the file in the image. The latter: the child is traced and the log has its lines; its `execve` is rewritten only after 3.11 (see the second thing above) | 3.8 | Batch 2 |
| H-10 | With `HUE_TRACE_DEBUG=1`, run H-02 and look at the log line with the return value of `PTRACE_GET_SYSCALL_INFO` | A number greater than 0 (80 or 33 on this machine) | 3.7 | Batch 2 |
| H-11 | `fork-getcwd 100` of the helper, run in `$JOB_HOME/proj`; then `threads 100 0 /bin/sh` | The `getcwd` of every process is `/root/proj`; the `newfstatat` of every thread reports the inode in the image | 3.9, 3.7 | Batch 2 |
| H-12 | `syscall renameat`, `symlinkat`, `linkat`, `truncate` and `fchmodat` of the helper, each with paths under `/tmp/` | The files land in `$JOB_TMP`; when one call rewrites two paths, the two arguments point at different strings | 3.10 | Batch 3 |
| H-13 | `thread 32768 /bin/ls` of the helper | No rewrite, one line of report on standard error, no other data of the program corrupted | 3.11, first stage | Batch 3 |
| H-14 | `openat-eof` of the helper | No rewrite, one log line, `openat` returns `EFAULT` | 3.14 | Batch 3 |

The cases of the preparation step (H-01 to H-07) use only code that does not depend on the architecture, and the current behaviour is the expected result. The cases of batches 2 and 3 should fail until the corresponding fixes have been merged: H-08 currently prints the physical path on this machine, H-09 currently has the child untraced, and H-14 currently returns `ENOENT`. Their changing from "fail" to "pass" is the verification of these two batches on this machine. H-08 depends on the fact that this machine's `sh` uses `vfork`; on a machine whose `sh` uses `fork` it would pass before 3.8 as well, so it cannot serve as the only verification of 3.8.

**Effect on continuous integration.** The ten commands that `.github/workflows/ci.yml` runs today (lines 20 to 32) neither compile nor run `runtime/hue_init.c`. Once method 1 has been carried out an eleventh command can be added: run the host-side script above. It needs only gcc and a few programs that come with the runner (`sh`, `ls`, `cat`, `pwd`, `echo`, copied into the temporary image), needs no SDK, downloads nothing and does not wait for D-1 or D-2; what it traces are child processes it created itself with `fork`, so no extra privilege is needed. With it, continuous integration has both a compile check and a run check for `runtime/hue_init.c` (which ends the "a syntax check only, neither compiled nor run" of PB-14), but what runs is still the x86_64 branch, and the compile check for aarch64 still waits for D-1 and D-2. Whether `PTRACE_TRACEME` works on the hosted runner, and which `sh` it has, were not verified; the result can be seen only after the push. If it fails there, first change it to report only and not to block. Adding this command to `ci.yml` and updating section 6.1 of the test plan accordingly is arranged by testing.

### 9.4 Conclusion, steps and matters to decide

- **Conclusion.** Do it. Reasons: (1) the three items of batch 2 and the architecture-independent logic of batch 3 go from "a syntax check only" to "run with real child processes" on this machine; the prototype has already reproduced the current behaviour of PB-02, PB-06 and PB-23 on this computer and checked the effect after 3.7 and 3.8 are changed; (2) there is no effect on the aarch64 code path, and that can be proven on this machine (the preprocessed output is the same byte for byte); (3) the change is small (one file, 55 lines added and 8 lines changed), downloads nothing and waits for no decision; (4) continuous integration thereby gets a compile check and a run check for the trace loop. The cost of not doing it: until the device is available, batch 2 can only be reviewed by reading the code, and when the device will be available is not settled.
- **Steps.**
  1. **Preparation step (before batch 2, one commit).** Change `runtime/hue_init.c` by method 1; add the compilation and the run of the x86_64 build to the host-side tests (H-01 to H-07), keeping the existing syntax check for aarch64. Verification: the preprocessed output is the same byte for byte; the x86_64 build gives no new warning; H-01 to H-07 pass; H-08, H-09 and H-14 fail as expected at this point, and the results go into the commit message.
  2. **Batch 2.** Carry out 3.7, 3.8 and 3.9; on this machine run H-08 to H-11 and the unit tests of 3.9; the compile check with the target toolchain and S-01, C-06, C-07 and G-11 on a device stay as they are (section 5).
  3. **Batch 3.** Carry out 3.10, the first stage of 3.11 and 3.14; on this machine run H-12 to H-14; the cases on a device stay as they are.
  4. **Once the target toolchain is available (optional).** Compile both versions, before and after the preparation step, for aarch64 and compare the disassembly of `hue-init`.
- **The risks for the aarch64 code path, summed up.** The risk of the preparation step itself is removed by the comparison of the preprocessed output; the risks afterwards are the same as without the preparation step — on this machine the aarch64 branch still has only a syntax check. One more: the cases on this machine depend on the behaviour of the C library and the shell of this machine (for example, dash uses `vfork`, and the child of glibc's `posix_spawn` shares the address space of its parent); this behaviour may differ on the target platform, so the cases on this machine cannot replace the cases on the device and can only come before them.
- **Matters for the owner or the chief architect to decide.** None. Nothing here concerns downloads, the build machine, signing or releasing, and the behaviour of `runtime/hue_init.c` on aarch64 does not change. Two matters of scheduling are for the project manager: when the preparation step is assigned to development (before batch 2 is suggested), and when the eleventh command for continuous integration and the updates of sections 6.1 and 3 of the test plan are assigned to testing.

## Appendix A: the programs used to reproduce on this machine

The first four programs were compiled with `gcc -O2` and run on this computer (x86_64, kernel 7.0, glibc); all four exited with code 0. They only observe the behaviour of the kernel; they are not part of the repository and are not compiled for AArch64. The program of A.5 reproduces the problem with reading the configuration (PB-24); it is compiled together with `runtime/hue_path.c` from the repository. It is a record from before 3.15 was carried out; see the note at the start of A.5.

### A.1 Return value and write range of `PTRACE_GET_SYSCALL_INFO`

A child process is traced. At every system call stop of the child the request is issued once the way lines 325 to 329 of `runtime/hue_init.c` do it (`data` is the address of `iov`, and 64 bytes of marker follow `iov`), then once the way the manual describes.

```c
#define _GNU_SOURCE
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/uio.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <linux/ptrace.h>

int main(void) {
  pid_t c = fork();
  if (c == 0) { ptrace(PTRACE_TRACEME, 0, 0, 0); raise(SIGSTOP); write(1, "", 0); _exit(0); }
  int st; waitpid(c, &st, 0);
  ptrace(PTRACE_SETOPTIONS, c, 0, (void*)(PTRACE_O_TRACESYSGOOD | PTRACE_O_EXITKILL));
  ptrace(PTRACE_SYSCALL, c, 0, 0);
  for (;;) {
    pid_t g = waitpid(c, &st, __WALL);
    if (g == -1 || WIFEXITED(st) || WIFSIGNALED(st)) break;
    if (WIFSTOPPED(st) && WSTOPSIG(st) == (SIGTRAP | 0x80)) {
      struct ptrace_syscall_info info;            /* the first 80 bytes have the layout of the structure in hue_init.c */
      struct { struct iovec iov; unsigned char tail[64]; } buf;
      memset(&info, 0, sizeof info);
      memset(&buf, 0xAA, sizeof buf);
      buf.iov.iov_base = &info; buf.iov.iov_len = sizeof(info) - 8;
      long rc = ptrace(PTRACE_GET_SYSCALL_INFO, c, (void*)(sizeof(info) - 8), &buf.iov);
      int changed = 0;
      for (size_t i = 0; i < sizeof buf.tail; i++) if (buf.tail[i] != 0xAA) changed++;
      struct ptrace_syscall_info si; memset(&si, 0, sizeof si);
      long rc2 = ptrace(PTRACE_GET_SYSCALL_INFO, c, (void*)sizeof si, &si);
      printf("hue_init style: rc=%ld, bytes changed after iov=%d; manual style: rc=%ld op=%u\n",
             rc, changed, rc2, si.op);
      ptrace(PTRACE_SYSCALL, c, 0, 0);
    } else {
      ptrace(PTRACE_SYSCALL, c, 0, 0);
    }
  }
  return 0;
}
```

Result: at every entry stop the `hue_init style` return value is 80 and all 64 bytes after `iov` are changed; at every return stop the return value is 33 and 17 bytes are changed; the return value is never 0. The `manual style` return value is the same; `op` is 1 at entry stops and 2 at return stops.

### A.2 Whether children of `vfork` and `posix_spawn` are traced automatically

A traced child creates one child with `vfork()` and one with `posix_spawn()`. The tracer uses the same trace options as `hue-init`, once without `PTRACE_O_TRACEVFORK` and once with it, and counts the children and events it sees.

```c
#define _GNU_SOURCE
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <spawn.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>
#include <linux/ptrace.h>
extern char **environ;

static void run(int use_posix_spawn, int with_vfork_opt) {
  pid_t c = fork();
  if (c == 0) {
    ptrace(PTRACE_TRACEME, 0, 0, 0); raise(SIGSTOP);
    pid_t k;
    if (use_posix_spawn) { char *av[] = {"/bin/true", 0}; posix_spawn(&k, "/bin/true", 0, 0, av, environ); }
    else { k = vfork(); if (k == 0) _exit(0); }
    waitpid(k, &(int){0}, 0);
    _exit(0);
  }
  int st; waitpid(c, &st, 0);
  long opts = PTRACE_O_TRACESYSGOOD | PTRACE_O_TRACEEXEC | PTRACE_O_TRACEFORK |
              PTRACE_O_TRACECLONE | PTRACE_O_TRACEEXIT | PTRACE_O_EXITKILL;
  if (with_vfork_opt) opts |= PTRACE_O_TRACEVFORK;
  ptrace(PTRACE_SETOPTIONS, c, 0, (void*)opts);
  ptrace(PTRACE_SYSCALL, c, 0, 0);
  int events = 0, children = 0, stops = 0;
  for (;;) {
    pid_t g = waitpid(-1, &st, __WALL);
    if (g == -1) break;
    if (WIFEXITED(st) || WIFSIGNALED(st)) continue;
    if (((unsigned)st >> 16) == PTRACE_EVENT_VFORK) events++;
    if (g != c) { children = 1; if (WSTOPSIG(st) == (SIGTRAP | 0x80)) stops++; }
    int sig = WSTOPSIG(st);
    if (sig == (SIGTRAP | 0x80) || sig == SIGTRAP || sig == SIGSTOP) sig = 0;
    ptrace(PTRACE_SYSCALL, g, 0, (void*)(long)sig);
  }
  printf("%s TRACEVFORK=%d: vfork events=%d, child seen by the tracer=%s, syscall stops of the child=%d\n",
         use_posix_spawn ? "posix_spawn" : "vfork     ", with_vfork_opt, events, children ? "yes" : "no", stops);
}

int main(void) { run(0, 0); run(0, 1); run(1, 0); run(1, 1); return 0; }
```

Result: without `PTRACE_O_TRACEVFORK` the tracer sees nothing of the child in either case (0 `vfork` events, 0 system call stops of the child); with it, both cases give 1 `vfork` event, the child of `vfork()` has 1 system call stop and the child of `posix_spawn` has 65.

### A.3 Where the address 64 KiB below the stack pointer lies

A thread with a 32 KiB stack reads `/proc/self/maps`, finds the mapping that contains the stack pointer, and then looks at which mapping the address 64 KiB below the stack pointer falls into.

```c
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int find(FILE *f, unsigned long a, unsigned long *lo, unsigned long *hi) {
  rewind(f); char l[512];
  while (fgets(l, sizeof l, f)) {
    unsigned long s, e;
    if (sscanf(l, "%lx-%lx", &s, &e) == 2 && a >= s && a < e) { *lo = s; *hi = e; return 1; }
  }
  return 0;
}

static void *fn(void *x) {
  char p[4096]; memset(p, 1, sizeof p);
  unsigned long sp = (unsigned long)p, a64 = (sp - 65536UL) & ~7UL, lo, hi;
  FILE *f = fopen("/proc/self/maps", "r");
  find(f, sp, &lo, &hi);  printf("stack pointer is in %lx-%lx (%lu KiB)\n", lo, hi, (hi - lo) / 1024);
  printf("sp-64K is in a mapping: %d\n", find(f, a64, &lo, &hi));
  fclose(f); return p[0] ? x : x;
}

int main(void) {
  pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 32 * 1024);
  pthread_t t; pthread_create(&t, &a, fn, 0); pthread_join(t, 0); return 0;
}
```

Result: the mapping that contains the stack pointer is 36 KiB; the address 64 KiB below the stack pointer is not in that mapping but is in another mapping (a write to that address by the tracer would succeed).

### A.4 What `read_string` returns when a read fails part of the way through

`read_string` (lines 96 and 101 to 116) is taken out of `runtime/hue_init.c` unchanged and reads a string that ends exactly at the end of a page and has no terminating null character; the next page is not mapped, so `PTRACE_PEEKDATA` fails when it reads the second word (8 bytes, crossing the page boundary). Before the call the buffer is filled with `0xBB`, so that it can be seen which bytes were written.

```c
#define _GNU_SOURCE
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <signal.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>

#define HUE_STRING_TOO_LONG (-1)

static int read_string(pid_t pid, unsigned long addr, char *buf, size_t maxlen) {
  size_t done = 0;
  while (done < maxlen - 1) {
    errno = 0;
    long word = ptrace(PTRACE_PEEKDATA, pid, addr + done, 0);
    if (errno) break;
    memcpy(buf + done, &word, sizeof(word));
    for (size_t i = 0; i < sizeof(word); i++) {
      if (buf[done + i] == '\0') return (int)(done + i);
    }
    done += sizeof(word);
  }
  buf[maxlen - 1] = '\0';
  return done < maxlen - 1 ? (int)done : HUE_STRING_TOO_LONG;
}

int main(void) {
  long ps = sysconf(_SC_PAGESIZE);
  char *p = mmap(0, 2 * ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  munmap(p + ps, ps);                              /* the second page is not mapped */
  memcpy(p + ps - 13, "/tmp/abcdefgp", 13);        /* 13 characters, no terminating null character */
  pid_t c = fork();
  if (c == 0) { ptrace(PTRACE_TRACEME, 0, 0, 0); raise(SIGSTOP); _exit(0); }
  int st; waitpid(c, &st, 0);
  char buf[PATH_MAX];
  memset(buf, 0xBB, sizeof buf);
  int n = read_string(c, (unsigned long)(p + ps - 13), buf, sizeof buf);
  int untouched = 1;
  for (size_t i = 8; i < PATH_MAX - 1; i++) if ((unsigned char)buf[i] != 0xBB) { untouched = 0; break; }
  printf("read_string returned %d; bytes 8.. never written: %s; buf[%d] is NUL: %s\n",
         n, untouched ? "yes" : "no", n, buf[n] == '\0' ? "yes" : "no");
  kill(c, SIGKILL); waitpid(c, &st, 0);
  return 0;
}
```

Result: `read_string` returns 8 (the number of bytes read so far, not a negative value); bytes 8 to 4094 of the buffer were never written (in the real caller they are uninitialised content on the stack); `buf[8]` is not a null character. In other words, the caller gets a positive value and uses these 8 bytes together with the uninitialised content after them as a path.

### A.5 What `load_config` does with values that do not fit (a record from before 3.15 was carried out)

**This is a record from before 3.15 (commit `6220062`) was carried out, not the current behaviour.** The program below, the warning at compile time and the result of running it all come from `runtime/hue_path.c` before the fix (the parent of commit `6220062`, `9a174c2`, and earlier); they show the truncation that the "problem" paragraph of 3.15 describes. In the current `runtime/hue_path.c` (from commit `d5b05ed`), `load_config` prints one line and returns 1 when a value does not fit, and no longer truncates. Compiling and running this program together with the current `runtime/hue_path.c` (checked once on 2026-12-30) compiles without a warning and gives results that differ from those below: in steps 1 and 2 `load_config` writes 8 lines of `[hue] <variable name> is too long, not started` to standard error (354 bytes; below it is 0 bytes); in the standard output, lines such as `4096 bytes -> 4095 bytes` are the same as below but mean something else — `load_config` returns 1, the global variables must not be used, and they hold values read earlier, or values copied in this time that were not accepted, not truncated values; in the three lines for `HUE_JOB_HOME` of 4085, 4095 and 4096 bytes the upper directory still ends with `/.hue-upper` (they say yes; below they say no), because `g_ov_upper` still holds the value built when `HUE_JOB_HOME` was 4084 bytes; in step 3 each of the two `load_config` calls prints one line, `[hue] HUE_JOB_HOME is too long, not started`, and the two lines of standard output of this step are the same as below. To reproduce the output below, use `runtime/hue_path.c` from before the fix.

Compile the program below together with `runtime/hue_path.c` from before the fix (`gcc -O2 -Wall -Wextra -I runtime probe.c runtime/hue_path.c`). While compiling, line 35 of `runtime/hue_path.c` gives a `-Wformat-truncation` warning: `'/.hue-upper' directive output may be truncated writing 11 bytes into a region of size between 1 and 4096`. The program has three steps: each of the four variables reads a 4095-byte and a 4096-byte value, and the length read is shown; `HUE_JOB_HOME` takes a few lengths around 4084 bytes, and the output shows whether the upper directory still ends with `/.hue-upper`; finally it shows where a truncated `HUE_JOB_HOME` makes `/root/x` be translated to. In the first two steps standard error is connected to a temporary file whose size is reported at the end.

```c
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include "hue_path.h"

static char *make_value(size_t n) {            /* a value of n bytes: /j/ followed by n-3 letters a */
  char *v = malloc(n + 1);
  memcpy(v, "/j/", 3);
  memset(v + 3, 'a', n - 3);
  v[n] = '\0';
  return v;
}

static int ends_with(const char *s, const char *suffix) {
  size_t n = strlen(s), m = strlen(suffix);
  return n >= m && strcmp(s + n - m, suffix) == 0;
}

int main(void) {
  const char *vars[4] = {"HUE_IMAGE_ROOT", "HUE_JOB_HOME", "HUE_JOB_TMP", "HUE_HOME_REAL"};
  char *slots[4] = {g_image_root, g_job_home, g_job_tmp, g_home_real};
  for (int i = 0; i < 4; i++) unsetenv(vars[i]);

  /* In steps 1 and 2 standard error goes to a temporary file; its size is reported at the end:
   * did load_config print anything? */
  fflush(stderr);
  int saved = dup(2);
  FILE *cap = tmpfile();
  dup2(fileno(cap), 2);

  /* 1. Each of the four variables reads a 4095-byte and a 4096-byte value */
  for (int i = 0; i < 4; i++) {
    for (size_t n = 4095; n <= 4096; n++) {
      char *v = make_value(n);
      setenv(vars[i], v, 1);
      load_config();
      printf("%-14s %4zu bytes -> %zu bytes\n", vars[i], n, strlen(slots[i]));
      free(v);
    }
    unsetenv(vars[i]);
  }

  /* 2. HUE_JOB_HOME around the boundary where the upper directory still fits (4084 bytes) */
  const size_t lens[] = {4084, 4085, 4095, 4096};
  for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
    char *v = make_value(lens[i]);
    setenv("HUE_JOB_HOME", v, 1);
    load_config();
    printf("HUE_JOB_HOME   %4zu bytes -> g_job_home %zu bytes, g_ov_upper %zu bytes, ends with \"/.hue-upper\": %s\n",
           lens[i], strlen(g_job_home), strlen(g_ov_upper),
           ends_with(g_ov_upper, "/.hue-upper") ? "yes" : "no");
    free(v);
  }

  fflush(stderr);
  dup2(saved, 2);
  close(saved);
  fseek(cap, 0, SEEK_END);
  printf("standard error written by load_config in steps 1 and 2: %ld bytes\n", ftell(cap));
  fclose(cap);

  /* 3. Where /root/x is translated to when HUE_JOB_HOME is truncated (4096 bytes) and when it is not (4090 bytes) */
  setenv("HUE_IMAGE_ROOT", "/img", 1);
  char out[PATH_MAX];
  const size_t two[] = {4096, 4090};
  for (size_t i = 0; i < 2; i++) {
    char *v = make_value(two[i]);
    setenv("HUE_JOB_HOME", v, 1);
    load_config();
    int r = translate_path("/root/x", out, sizeof out);
    printf("HUE_JOB_HOME   %4zu bytes -> translate_path(\"/root/x\") returns %d, output %zu bytes, starts with g_job_home: %s\n",
           two[i], r, strlen(out), strncmp(out, g_job_home, strlen(g_job_home)) == 0 ? "yes" : "no");
    free(v);
  }
  return 0;
}
```

Result before the fix (exit code 0; the only thing on standard error is the PB-12 log line `[hue] path too long, not rewritten`, printed for the 4096-byte case of step 3):

```
HUE_IMAGE_ROOT 4095 bytes -> 4095 bytes
HUE_IMAGE_ROOT 4096 bytes -> 4095 bytes
HUE_JOB_HOME   4095 bytes -> 4095 bytes
HUE_JOB_HOME   4096 bytes -> 4095 bytes
HUE_JOB_TMP    4095 bytes -> 4095 bytes
HUE_JOB_TMP    4096 bytes -> 4095 bytes
HUE_HOME_REAL  4095 bytes -> 4095 bytes
HUE_HOME_REAL  4096 bytes -> 4095 bytes
HUE_JOB_HOME   4084 bytes -> g_job_home 4084 bytes, g_ov_upper 4095 bytes, ends with "/.hue-upper": yes
HUE_JOB_HOME   4085 bytes -> g_job_home 4085 bytes, g_ov_upper 4095 bytes, ends with "/.hue-upper": no
HUE_JOB_HOME   4095 bytes -> g_job_home 4095 bytes, g_ov_upper 4095 bytes, ends with "/.hue-upper": no
HUE_JOB_HOME   4096 bytes -> g_job_home 4095 bytes, g_ov_upper 4095 bytes, ends with "/.hue-upper": no
standard error written by load_config in steps 1 and 2: 0 bytes
HUE_JOB_HOME   4096 bytes -> translate_path("/root/x") returns 0, output 7 bytes, starts with g_job_home: no
HUE_JOB_HOME   4090 bytes -> translate_path("/root/x") returns 1, output 4092 bytes, starts with g_job_home: yes
```

In other words (before the fix): a 4096-byte value is read as its first 4095 bytes, and `load_config` prints nothing; with `HUE_JOB_HOME` of 4085 bytes or more the upper directory no longer ends with `/.hue-upper` (it was also checked separately: with 4090 bytes it is `$JOB_HOME/.hue`, with 4095 bytes it equals `g_job_home`); when `HUE_JOB_HOME` is truncated, the translation of `/root/x` does not fit in the buffer, is not rewritten, and the output is still `/root/x` (7 bytes).
