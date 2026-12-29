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
| `hue-init` | `runtime/hue_init.c` | Starts a program as `hue-init <command> [args...]`, traces it and its child processes with ptrace, and rewrites the path arguments of system calls when a call is entered. |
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

## Layout

| Path | Content |
|---|---|
| [`runtime/`](runtime/) | The three C source files and one header file |
| [`scripts/build.sh`](scripts/build.sh) | Build, check and sign |
| [`docs/`](docs/) | Documentation |
| [`VERSION`](VERSION) | Version of the repository |

## Develop

```bash
scripts/build.sh --check
python scripts/scan_before_commit.py
```

See [CONTRIBUTING.md](CONTRIBUTING.md).

## Security

Report a vulnerability privately. See [SECURITY.md](SECURITY.md).

## License

MIT. See [LICENSE](LICENSE). Documentation is licensed under CC-BY-4.0.
[NOTICE](NOTICE) lists the third-party components. Trademarks are covered by
[TRADEMARKS.md](TRADEMARKS.md).
