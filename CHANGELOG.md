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

### Fixed

- After `cd /`, `getcwd` returns `/` instead of an empty string: the reverse translation
  outputs `/` when nothing is left after the image root is removed from the physical
  path (PB-15).
