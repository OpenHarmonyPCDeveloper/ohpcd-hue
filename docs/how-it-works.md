# How the HUE runtime works

[English](how-it-works.md) | [简体中文](how-it-works.zh-CN.md)

This document describes what the source files in `runtime/` do: how the path-translation tracer `hue-init` translates the path arguments of system calls, which functions the shim `libhueshim.so` interposes, and the directory conventions an image follows. It follows `runtime/hue_init.c`, `runtime/hue_path.c`, `runtime/hue_shim.c` and the [image specification](image-spec.md). Paths are relative to the repository root.

## 1. Parts

| Part | Source file | Output | What it does |
|---|---|---|---|
| Path-translation tracer | `runtime/hue_init.c` (the tracing part), `runtime/hue_path.c` and `runtime/hue_path.h` (the path translation part) | `hue-init`, an executable | Starts a program as `hue-init <command> [args...]`, traces it and its child processes with ptrace, and rewrites path arguments when a system call is entered (section 2) |
| Shim | `runtime/hue_shim.c` | `libhueshim.so`, a shared library | Interposes 26 libc functions that deal with files, directories and running programs; rewrites the path first, then calls the real function (section 3) |

The shim is used in the `LD_PRELOAD` way. The [image specification](image-spec.md) records under "Platform constraints" that the musl dynamic linker on this platform ignores `LD_PRELOAD`, and that consistency of the environment is provided by `hue-init`.

The directory conventions of an image are in section 4. How the two outputs are built is in [Build](build.md).

## 2. The path-translation tracer (`hue-init`)

### 2.1 Starting the traced program

The command line is `hue-init <command> [args...]`. Without a command it prints its usage (`Usage: <program name> <command> [args...]`) to standard error and exits with code 1.

When the first argument is `--version`, it does not run a command. It prints one line, `hue-init runtime=<version of the runtime> interface=<version of the interface>` (for example `hue-init runtime=0.1.0 interface=1`), on standard output and exits with code 0: it reads no environment variables and does not start the traced program. The version of the runtime is the content of the `VERSION` file at the repository root, which the build script compiles into the program (section 2 of [Build](build.md)); the version of the interface is the version number of the `hue-init` interface, now 1, and what the interface contains is listed in section 5.5 of the [current architecture](architecture.md).

1. It reads the environment variables (section 2.5). When one of the values does not fit, it prints one line on standard error that names the variable and exits with code 1 without starting the traced program. Then it calls `fork`.
2. The child calls `PTRACE_TRACEME` so that the parent traces it. If that fails it prints `hue-init: TRACEME` followed by the reason and exits with code 126.
3. The child sends itself `SIGSTOP` to stop, then runs the command with `execvp`. If that fails it prints `hue-init: execvp` followed by the reason and exits with code 127.
4. The parent waits for the child's first stop, sets the trace options and resumes the child with `PTRACE_SYSCALL`.
5. In a loop the parent waits for any traced process to stop with `waitpid(-1, …, __WALL)`, handles the stop and resumes the process with `PTRACE_SYSCALL`. The loop ends when no traced process is left.

Trace options:

| Option | Effect |
|---|---|
| `PTRACE_O_TRACESYSGOOD` | A system call stop is reported with the signal number `SIGTRAP` plus `0x80`, which tells it apart from other stops |
| `PTRACE_O_TRACEEXEC`, `PTRACE_O_TRACEEXIT` | One stop before a new program is executed and one before a process exits |
| `PTRACE_O_TRACEFORK`, `PTRACE_O_TRACECLONE` | Processes created by `fork` and `clone` are traced automatically |
| `PTRACE_O_EXITKILL` | The traced processes are killed when `hue-init` exits |

The exit code of `hue-init` is the exit code of the first child; when the child is killed by a signal it is 128 plus the signal number.

### 2.2 System calls whose path argument is translated

System calls that are not in this table are not handled. The path arguments are the arguments passed in `x0` to `x5`.

| System call (aarch64 number) | Argument that is rewritten | Notes |
|---|---|---|
| `openat` (56) | 2nd, the path | |
| `execve` (221) | 1st, the program path | |
| `newfstatat` (79) | 2nd, the path | |
| `unlinkat` (35) | 2nd, the path | |
| `mkdirat` (34) | 2nd, the path | |
| `symlinkat` (36) | 2nd, which is not a path | The 2nd argument is a directory descriptor, so no path can be read from it and no argument is rewritten; the path of the link itself is the 3rd argument and is not rewritten |
| `renameat` (38) | 2nd, the old path | The 3rd argument (the new path) is not rewritten |
| `faccessat` (48) | 2nd, the path | |
| `readlinkat` (78) | 2nd, the path | |
| `chdir` (49) | 1st, the path | |
| `statx` (291) | 2nd, the path | |
| `getcwd` (17) | no argument | When the call returns, the path in the buffer is translated back (section 2.4) |

The numbers of `linkat` (37) and `truncate` (45) are defined in the source; no rewriting is attached to them.

### 2.3 How an argument is rewritten

- At every system call stop the tracer first uses `PTRACE_GET_SYSCALL_INFO` to find out whether the call was entered or returned. When it does not report an entry, a table that flips on every such stop, kept per process (up to 64 entries), decides whether the stop is handled as an entry.
- On an entry it reads the string the path argument points to. Only absolute paths that start with `/` are translated; relative paths are left alone. When no terminating null character is found within `PATH_MAX` (4096) bytes, the path is not rewritten and one line is printed on standard error (section 2.4).
- The translated path does not overwrite the original string. It is written to a scratch area on the stack of the traced process (stack pointer minus 64 KiB, rounded down to a multiple of 8), and the argument register is set to the address of the scratch area. When the scratch area cannot be written, the original path is kept.
- On a return the only handling is for `getcwd`: the physical path the kernel wrote into the buffer is translated back to the form the program uses (section 2.4). The path is written back only when the new path, including the terminating null character, is not longer than the length returned by the system call; the return value is then set to the length of the new path plus 1. Otherwise the physical path is kept.

Signals that come with a stop:

| Signal at the stop | Handling |
|---|---|
| `SIGTRAP` plus `0x80` (a system call stop) | Handled as in section 2.2 |
| `SIGTRAP` (events such as executing a new program, exit, `fork` and `clone`, and breakpoints) | Discarded, not forwarded |
| `SIGSTOP`, `SIGTSTP`, `SIGTTIN`, `SIGTTOU` | Discarded, not forwarded |
| Any other signal | Forwarded to the traced process |

### 2.4 Translation rules

Before the rules are matched, `translate_path` normalises the path once; it then applies the following checks in order and stops at the first one that matches. The normalisation does only three things that cannot change which file a path refers to: it removes the component `.` (`/./root` becomes `/root`); it merges consecutive slashes into one (`//bin/sh` becomes `/bin/sh`); and it removes a `..` that directly follows the root (`/../root` becomes `/root`). All other occurrences of `..` stay as they are and are resolved by the kernel against physical directories; a trailing slash is kept.

In the table `$IMAGE`, `$JOB_HOME`, `$JOB_TMP` and `$HOME_REAL` are the values of `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP` and `HUE_HOME_REAL`; the upper directory is `$JOB_HOME/.hue-upper`. "Starts with `$HOME_REAL`" means the normalised path equals `$HOME_REAL` or starts with `$HOME_REAL` followed by `/`; a path where other characters follow the prefix (for example `$HOME_REALX/a`) does not count. "The rest starts with `/usr/local`" is meant in the same way. "`HUE_IMAGE_ROOT` is set" means its value is not empty: when it is not set, or set to an empty string, there is no image.

| Order | Condition | Result |
|---|---|---|
| 1 | The path does not start with `/` | Unchanged |
| 2 | The path starts with `$HOME_REAL`, and the rest starts with `/usr/local` | The same path in the upper directory, when it exists; otherwise, when `HUE_IMAGE_ROOT` is set, the same path under `$IMAGE`, when that exists; otherwise the path in the upper directory (a new file goes to the upper directory) |
| 3 | The path starts with `$HOME_REAL`, the rest starts with `/.hue`, and `HUE_IMAGE_ROOT` is set | `$IMAGE` followed by the part after `/.hue` |
| 4 | The path starts with `$HOME_REAL`, any other case (including a rest that starts with `/.hue` when `HUE_IMAGE_ROOT` is empty) | Unchanged |
| 5 | The path is `/root`, or starts with `/root/` | `$JOB_HOME` followed by the part after `/root` |
| 6 | The path is `/tmp`, or starts with `/tmp/` | `$JOB_TMP` followed by the part after `/tmp` |
| 7 | `HUE_IMAGE_ROOT` is set and the path starts with `$IMAGE` | Unchanged |
| 8 | `HUE_IMAGE_ROOT` is set and the path is `/bin` or `/usr/bin`, starts with `/bin/` or `/usr/bin/`, or starts with `/usr/local/` | `$IMAGE` followed by the path |
| 9 | The path is one of the following, or starts with one of them followed by `/`: `/proc`, `/sys`, `/dev`, `/system`, `/storage`, `/data`, `/lib`, `/lib64`, `/usr/lib`, `/usr/lib64`, `/vendor`, `/chip_prod`, `/dlpi`, `/sys_prod`, `/etc` | Unchanged |
| 10 | `HUE_IMAGE_ROOT` is set, any other case | `$IMAGE` followed by the path (`/` itself is translated to `$IMAGE`) |
| 11 | Any other case | Unchanged |

When the translated path, including its terminating null character, does not fit in the buffer of `PATH_MAX` bytes, it is neither truncated nor rewritten: `translate_path` reports "not rewritten", outputs the original path and prints one line on standard error (whether or not `HUE_TRACE_DEBUG` is on). When a path is not rewritten, the kernel is given the original path, not the normalised one.

The reverse translation for `getcwd` (`reverse_translate`) applies these checks in order:

| Condition | Result |
|---|---|
| Starts with `$JOB_HOME`, followed by the end or `/` | `/root` followed by the part after `$JOB_HOME` |
| Starts with `$JOB_TMP`, followed by the end or `/` | `/tmp` followed by the part after `$JOB_TMP` |
| `HUE_IMAGE_ROOT` is set, and the path starts with `$IMAGE`, followed by the end or `/` | The part after `$IMAGE`; when nothing is left (after `cd /`), `/` |
| Any other case | Unchanged |

### 2.5 Environment variables

The tracer reads these variables once, when it starts. The traced program is a child of the tracer and inherits the same environment.

| Variable | When not set | Use |
|---|---|---|
| `HUE_IMAGE_ROOT` | Empty, which means there is no image | The root directory of the image. When it is empty, rule 2 does not look for the same path under `$IMAGE`, and rules 3, 7, 8 and 10 do not apply |
| `HUE_JOB_HOME` | `/tmp/hue-job-home` | The private HOME of the job; `/root` is translated to it. Its subdirectory `.hue-upper` is the upper directory |
| `HUE_JOB_TMP` | `/tmp/hue-job-tmp` | The physical directory for `/tmp` |
| `HUE_HOME_REAL` | `/storage/Users/currentUser` | The real HOME on the device |
| `HUE_TRACE_DEBUG` | Off | An empty string or `0` also turns it off; other values turn it on. When it is on, the tracer prints a line starting with `[hue]` to standard error for every path it rewrites, for every reverse translation of `getcwd`, and when writing the scratch area or setting the registers fails |

The values of the first four variables have upper limits: the values of `HUE_IMAGE_ROOT`, `HUE_JOB_TMP` and `HUE_HOME_REAL` may be at most 4095 bytes long, and the value of `HUE_JOB_HOME` at most 4084 bytes (`/.hue-upper` has to fit after it). When a value does not fit, the tracer prints one line on standard error, `[hue] <variable name> is too long, not started` (one line for each variable that does not fit, whether or not `HUE_TRACE_DEBUG` is on), and exits with code 1 without starting the traced program.

## 3. The shim (`libhueshim.so`)

### 3.1 Loading and switch

- The shim is a shared library that is loaded into a process in the `LD_PRELOAD` way. A constructor reads the configuration once (`pthread_once`) when the library is loaded.
- The shim rewrites paths only when `HUE_SHIM_ON` is set and both `HUE_HOME_REAL` and `HUE_HOME_PRIV` are set. Otherwise every interposed function calls the real function with the original arguments.
- The real functions are obtained with `dlsym(RTLD_NEXT, name)`.

### 3.2 Environment variables

| Variable | Use |
|---|---|
| `HUE_SHIM_ON` | The shim acts only when this is set (section 3.1) |
| `HUE_HOME_REAL`, `HUE_HOME_PRIV` | The real HOME on the device, and the private HOME of the job. Paths under `HUE_HOME_REAL` are moved under `HUE_HOME_PRIV`. The shim acts only when both are set |
| `HUE_TMP_PHYS` | The physical directory for `/tmp`. When it is not set, `/tmp` is not rewritten |
| `HUE_OV_VIEW`, `HUE_OV_LOWER`, `HUE_OV_UPPER` | In the overlay: the directory the program sees, the read-only lower layer that holds the image, and the writable upper layer. The overlay works only when all three are set (section 3.4) |
| `HUE_DENY` | Path prefixes separated by colons, up to 16 entries. Functions called with a path under one of them fail with `errno` set to `EACCES` |

### 3.3 Path mapping

Every function that takes a path first maps the path (`hue_map`) with these checks in order:

| Order | Condition | Result |
|---|---|---|
| 1 | The shim does not act, or the path does not start with `/` | Unchanged |
| 2 | The path is under an entry of `HUE_DENY` | The real function is not called; the function fails with `errno` set to `EACCES` |
| 3 | The path is `/tmp` or starts with `/tmp/`, and `HUE_TMP_PHYS` is set | `HUE_TMP_PHYS` followed by the part after `/tmp` |
| 4 | The path is under `HUE_HOME_REAL` | `HUE_HOME_PRIV` followed by the remaining part |
| 5 | Any other case | Unchanged |

"Under an entry" means the path equals the entry, or starts with the entry followed by `/`.

When the parent directories of a mapped path do not exist, the functions that create something create the missing parent directories first (with mode 0755): `open` with `O_CREAT`, `mkdir`, `symlink` and `link`, and `rename` for the new path.

### 3.4 Overlay

When a path is under `HUE_OV_VIEW`, the functions work with two layers instead:

| Layer | Location |
|---|---|
| Upper layer, writable | `HUE_OV_UPPER` followed by the part after `HUE_OV_VIEW` |
| Lower layer, the image, read-only | `HUE_OV_LOWER` followed by the part after `HUE_OV_VIEW` |
| Deletion marker | In the upper layer, `.wh.<name>` in the directory of the deleted file |

| Operation | Behaviour |
|---|---|
| Reading: `open` and `fopen` without a write flag, `stat`, `lstat`, `readlink`, `execve`, `opendir` | Fails with `errno` set to `ENOENT` when there is a deletion marker; uses the path in the upper layer when it exists; otherwise uses the path in the lower layer when that exists |
| Writing: `open` and `fopen` with a write flag, `mkdir`, `symlink`, `link`, `chmod`, `chown`, `lchown`, `truncate` | When the path exists only in the lower layer, the content is copied to the upper layer first (a directory is created, a regular file is copied, a symbolic link is created again), then the upper layer is used |
| `unlink`, `rmdir` | When the path exists only in the lower layer, a deletion marker is written to the upper layer; when it exists in the upper layer, the file or directory there is removed |
| `rename` | Fails with `errno` set to `EXDEV` when exactly one of the two paths is under `HUE_OV_VIEW`; fails with `EXDEV` as well when the old path exists only in the lower layer; otherwise renames inside the upper layer |
| `opendir`, `readdir`, `rewinddir`, `closedir` | Merges the entries of the lower and the upper layer into one list, leaving out entries whose name starts with `.` and entries that have a deletion marker. The three functions that follow work on this list; at most 64 such directories are proxied at the same time. An entry in the list has only its name; the other fields are 0 |

The write flags of `open` are `O_WRONLY`, `O_RDWR`, `O_CREAT`, `O_TRUNC` and `O_APPEND`; `fopen` writes when its mode string contains `w`, `a` or `+`.

### 3.5 Interposed functions

| Group | Functions |
|---|---|
| Opening and creating files | `open`, `openat`, `creat`, `fopen` |
| Directories | `mkdir`, `mkdirat`, `rmdir`, `opendir`, `readdir`, `rewinddir`, `closedir` |
| Removing, renaming, linking | `unlink`, `unlinkat`, `rename`, `symlink`, `link` |
| Attributes and links | `chmod`, `chown`, `lchown`, `truncate`, `stat`, `lstat`, `access`, `faccessat`, `readlink` |
| Running programs | `execve` |

That is 26 functions in total.

- `creat` calls `open`. `access` uses `stat` to find out whether the path exists; it does not look at its `mode` argument.
- When `openat`, `mkdirat`, `unlinkat` and `faccessat` receive an absolute path, they hand it to the function without the directory descriptor: `open`, `mkdir`, `unlink` (`rmdir` when `AT_REMOVEDIR` is set) and `stat`. When they receive a relative path, they hand them to the real function together with the directory descriptor.
- `rename` maps both the old and the new path. `symlink` and `link` map only the new path; the first argument of `symlink` and the first argument of `link` are not mapped.
- When the shim does not act, or when the path is relative, a function calls the real function with the original arguments.

## 4. Image directory conventions

The tracer translates the paths a program uses to locations under the root directory of an image. The layout of the image root:

| Directory | Content |
|---|---|
| `bin/` | Basic tools; `sh` must be among them |
| `usr/bin/` | Extended tools |
| `usr/lib/`, `lib/` | The tool chain's own libraries. The system libc and dynamic linker are not put into the image |
| `usr/local/` | The tool chain: `bin/`, `lib/`, `etc/`, `pyenv/` |
| `etc/` | Configuration files the build needs |
| `storage/Users/currentUser/` | Template of the HOME directory tree |

How the tracer uses these directories (section 2.4):

- `/bin/…`, `/usr/bin/…`, `/usr/local/…`, and every path outside the system directories listed in rule 9 of section 2.4, are translated to a location under the image root.
- When `HUE_IMAGE_ROOT` is set, `$HOME_REAL/.hue/…` is translated to a location under the image root.
- `$HOME_REAL/usr/local/…` is served by the two layers: the upper directory of the job first, then the image.

The complete directory structure, where images are stored on the device, the signing flow and the image build flow are in the [image specification](image-spec.md).
