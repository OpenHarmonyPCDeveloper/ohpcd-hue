# Changelog

All notable changes to this project are documented here.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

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
