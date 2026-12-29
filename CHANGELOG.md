# Changelog

All notable changes to this project are documented here.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- `hue-init --version` prints one line on standard output, `hue-init runtime=<version>
  interface=<n>`, and exits with code 0. It does not read the environment variables and
  does not start the traced program. `<version>` is the content of the `VERSION` file at
  the repository root, which `scripts/build.sh` now passes to the compiler as
  `-DHUE_VERSION="<version>"`; `<n>` is the version of the `hue-init` interface, now 1.
  This is a compatible change on interface version 1: a command line that does not
  start with `--version` behaves as before. `scripts/test_host.sh` compiles `hue-init`
  for the host and checks `--version` (case V-01).

### Changed

- Move `load_config`, `translate_path` and `reverse_translate` from `runtime/hue_init.c`
  into `runtime/hue_path.c`, declared in `runtime/hue_path.h`, and add host-side unit
  tests for them (`tests/test_hue_path.c`, run by `scripts/test_host.sh`). The behaviour
  of `hue-init` does not change.
- Before the translation rules are matched, `translate_path` removes `.` components,
  consecutive slashes and a `..` that directly follows the root, which does not change
  the file a path refers to. `/./root/.x` now goes to the job home directory like
  `/root/.x`, and the translated path of `//bin/sh` no longer contains two slashes.
  Other `..` components are kept (PB-07, first step).
- `runtime/hue_init.c` selects the register layout and the system call numbers
  by architecture. Only a build with `-DHUE_HOST_TEST` on x86_64 uses the x86_64
  one; every other build, including `scripts/build.sh`, uses the aarch64 one as
  before, so the behaviour of the runtime on aarch64 does not change. The new
  `scripts/test_trace_host.sh` compiles `hue-init` for x86_64 and runs its trace
  loop on the host with the cases H-01 to H-14 of the fix plan; it does not
  replace the compile with the target toolchain or the tests on a device.

### Fixed

- After `cd /`, `getcwd` returns `/` instead of an empty string: the reverse translation
  outputs `/` when nothing is left after the image root is removed from the physical
  path (PB-15).
- The reverse translation for `getcwd` no longer removes the prefix
  `$IMAGE/storage/Users/currentUser`; no forward rule ever translated a path to
  that directory. Such a physical path now translates to
  `/storage/Users/currentUser/…`, and without `HUE_IMAGE_ROOT` it is left unchanged,
  which agrees with the forward translation (PB-16).
- `translate_path` only treats a path as lying under `$HOME_REAL`,
  `$HOME_REAL/usr/local`, `$HOME_REAL/.hue` or `$IMAGE` when the prefix is followed by
  `/` or by the end of the path. Paths such as `$HOME_REALX` or `$IMAGEx` are no longer
  mistaken for paths under `$HOME_REAL` or `$IMAGE` (PB-17).
- Without `HUE_IMAGE_ROOT`, `$HOME_REAL/.hue/…` is no longer translated to a physical
  path at the top level of the file system but is left unchanged, and for
  `$HOME_REAL/usr/local/…` the physical `/usr/local/…` is no longer checked for the
  path; it goes to the upper directory as before (PB-18).
- A path longer than 4095 bytes is no longer truncated before translation. When the
  translated path does not fit in the buffer, `translate_path` returns the path
  unchanged; when no terminating null is found within `PATH_MAX`, `hue-init` does not
  rewrite the path argument. In both cases one line is printed on standard error
  (PB-12).
- `HUE_TRACE_DEBUG` set to an empty string or to `0` now turns logging off; only
  other values turn it on (PB-20).
- `hue-init` no longer starts with a truncated value of `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`,
  `HUE_JOB_TMP` or `HUE_HOME_REAL`. When a value does not fit in `PATH_MAX` bytes together
  with its terminating null, or when `HUE_JOB_HOME` followed by `/.hue-upper` does not
  fit, `hue-init` prints one line on standard error that names the variable and exits
  with code 1 before the program is started (PB-24).
- `hue-init` passes the address of the structure and its size to
  `PTRACE_GET_SYSCALL_INFO` and takes a return value greater than 0 as success,
  as the manual says. The kernel no longer writes past a 16-byte object on the
  stack of the tracer on every system call stop, and the per-thread toggle table
  is only used when the kernel does not support the request. With
  `HUE_TRACE_DEBUG` on, the first system call stop prints one line with the
  return value (PB-01).
- Child processes made with `vfork` or `posix_spawn` are traced like those made
  with `fork`, so the paths they use are rewritten too (PB-02).
- The state that `hue-init` keeps for each traced thread (the toggle for system
  call entry and exit, the buffer of a pending `getcwd`) is kept in one table in
  `runtime/hue_pidtab.c` that grows when it is full, instead of two tables of 64
  entries each; with more than 64 threads and processes at the same time,
  `getcwd` is translated back for all of them. An entry is removed when the
  thread exits (PB-05).
