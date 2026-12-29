# ohpcd-hue

[English](README.md) | [简体中文](README.zh-CN.md)

ohpcd-hue holds the runtime of HUE (Harmony Usermode Engine), the user-space
container engine of [PolarisTerm](https://github.com/OpenHarmonyPCDeveloper/polaristerm).
HUE runs the software of an OCI image on a HarmonyOS PC without mount points,
an overlay file system or a chroot: an unprivileged process traces the
software and rewrites the paths it uses, so that they fall inside the image
directory or the private directory of a job.

## Parts

| Output | Source file | What it does |
|---|---|---|
| `hue-init` | `runtime/hue_init.c`, `runtime/hue_path.c`, `runtime/hue_pidtab.c` | Starts a program as `hue-init <command> [args...]`, traces it and its child processes with ptrace, and rewrites the path arguments of system calls when a call is entered. `runtime/hue_path.c` holds the path translation part. |
| `libhueshim.so` | `runtime/hue_shim.c` | Interposes 26 C library functions that deal with files, directories and running programs, and rewrites the paths they are given. |

[How it works](docs/how-it-works.md) lists the translation rules, the system
calls and the functions. The [image specification](docs/image-spec.md)
describes the directory conventions of an image.

## Build

The build needs DevEco Studio with its OpenHarmony SDK, Bash and `sha256sum`.
[docs/build.md](docs/build.md) has the details.

```bash
scripts/build.sh           # dist/hue-init, dist/libhueshim.so, dist/SHA256SUMS
scripts/build.sh --check   # checks the two files in dist/, compiles nothing
scripts/build.sh --sign    # also signs hue-init: dist/hue-init.signed
```

## Use in PolarisTerm

PolarisTerm puts the two files into its application package. Its file
`deps/hue.json` records the version of ohpcd-hue and the size and the SHA-256
of each file. The build of PolarisTerm takes the files from a directory that
holds a local build, from a cache directory or from a download. Files from the
cache and from a download have to have the recorded SHA-256.

## Documentation

| Document | Content | Language |
|---|---|---|
| [docs/build.md](docs/build.md) | Requirements, build, check, sign | English, [简体中文](docs/build.zh-CN.md) |
| [docs/how-it-works.md](docs/how-it-works.md) | Translation rules, system calls, interposed functions, directory conventions of an image | English, [简体中文](docs/how-it-works.zh-CN.md) |
| [docs/image-spec.md](docs/image-spec.md) | Platform constraints, image format, build flow | English, [简体中文](docs/image-spec.zh-CN.md) |
| [docs/architecture.md](docs/architecture.md) | What the runtime consists of, how it runs, its agreements with PolarisTerm, its known limits, and the layering options, effort and migration paths for the engine logic | English, [简体中文](docs/architecture.zh-CN.md) |
| [docs/testing.md](docs/testing.md) | Test plan: the checks that exist, the test cases, suggestions for continuous integration | English, [简体中文](docs/testing.zh-CN.md) |
| [docs/requirements.md](docs/requirements.md) | Product description and requirements of HUE | English, [简体中文](docs/requirements.zh-CN.md) |
| [docs/ci-flow.md](docs/ci-flow.md) | The complete flow for using HUE in continuous integration: the target-state flow and the interface contract on the HUE side (a design draft, not implemented yet) | English, [简体中文](docs/ci-flow.zh-CN.md) |
| [docs/ci-gap.md](docs/ci-gap.md) | Using HUE in continuous integration: current state, gap list and suggestions for the development plan | English, [简体中文](docs/ci-gap.zh-CN.md) |
| [docs/release.md](docs/release.md) | Release process, artifacts, version numbers and changelog | English, [简体中文](docs/release.zh-CN.md) |
| [docs/fix-plan.md](docs/fix-plan.md) | Fix plan for the defects and limits of the runtime | English, [简体中文](docs/fix-plan.zh-CN.md) |

## Layout

| Path | Content |
|---|---|
| [`runtime/`](runtime/) | The four C source files and the two header files |
| [`runtime/hue_path.c`](runtime/hue_path.c) | The path translation part of `hue-init`: the translation rules and the reading of the configuration |
| [`runtime/hue_path.h`](runtime/hue_path.h) | Its header file |
| [`runtime/hue_pidtab.c`](runtime/hue_pidtab.c) | The table in which `hue-init` keeps, per traced thread, the state used to tell a syscall entry from its exit and the buffer of a pending `getcwd`; it has no fixed limit |
| [`runtime/hue_pidtab.h`](runtime/hue_pidtab.h) | Its header file |
| [`scripts/build.sh`](scripts/build.sh) | Build, check and sign |
| [`scripts/test_host.sh`](scripts/test_host.sh) | Host-side checks; needs only gcc: the unit tests of the path translation and of the pid table, a syntax check of `runtime/hue_init.c` and a check of `hue-init --version` |
| [`scripts/test_trace_host.sh`](scripts/test_trace_host.sh) | Compiles `hue-init` for x86_64 (`-DHUE_HOST_TEST` selects the x86_64 register layout and system call numbers in `runtime/hue_init.c`) and runs its trace loop on the host with the cases H-01 to H-14 of the fix plan; needs gcc on an x86_64 host. It does not replace the compile with the target toolchain or the tests on a device |
| [`tests/`](tests/) | The host-side unit tests (`tests/test_hue_path.c`, `tests/test_hue_pidtab.c`), the stub header used for the syntax check of `hue-init`, and `tests/helper/hue-test-helper.c`: the source of a helper program for tests on a device. It compiles with gcc on the host; compiling it with the SDK, signing it and running it on a device wait for the build machine and a device |
| [`docs/`](docs/) | Documentation |
| [`VERSION`](VERSION) | Version of the repository |

## Develop

The host-side tests need only gcc, not the OpenHarmony SDK. Run them and the
scan before you commit:

```bash
bash scripts/test_host.sh             # unit tests of the path translation and of the pid table, syntax check, --version check
bash scripts/test_trace_host.sh       # x86_64 hue-init runs its trace loop on the host (x86_64 only)
scripts/build.sh --check
python scripts/scan_before_commit.py
python scripts/check_doc_pairs.py     # the English and Chinese documents have the same sections
```

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Security

Report a vulnerability privately. See [SECURITY.md](SECURITY.md).

## License

MIT. See [LICENSE](LICENSE). Documentation is licensed under CC-BY-4.0.
[NOTICE](NOTICE) lists the third-party components. Trademarks are covered by
[TRADEMARKS.md](TRADEMARKS.md).
