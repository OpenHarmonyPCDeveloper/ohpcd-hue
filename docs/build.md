# Build

[English](build.md) | [简体中文](build.zh-CN.md)

How to compile, check and sign `hue-init` and `libhueshim.so`, and how PolarisTerm takes them.

## 1. Requirements

- DevEco Studio with its OpenHarmony SDK. The script uses these parts of it:
  - `clang`, `llvm-readelf` and `llvm-nm` under `sdk/default/openharmony/native/llvm/bin`;
  - `sdk/default/openharmony/native/sysroot`;
  - the signing tool `sdk/default/openharmony/toolchains/lib/binary-sign-tool.jar` and the Java runtime in the `jbr` directory. Only `--sign` uses them.
- The script looks in the directory named by the environment variable `DEVECO_HOME` first, then in the usual installation directories. It uses the first one that contains the OpenHarmony SDK and prints it.
- Bash and `sha256sum`. On Windows, run it in Git Bash.

## 2. Build

Run from the repository root:

```bash
scripts/build.sh
```

| Output | Source file | Arguments passed to `clang` (`<sysroot>` is the sysroot directory of the SDK) |
|---|---|---|
| `dist/hue-init` | `runtime/hue_init.c` and `runtime/hue_path.c` | `--target=aarch64-linux-ohos --sysroot=<sysroot> -O2 -DHUE_VERSION="<the content of the VERSION file>"` |
| `dist/libhueshim.so` | `runtime/hue_shim.c` | `--target=aarch64-linux-ohos --sysroot=<sysroot> -D__MUSL__ -O2 -fPIC -shared -ldl` |

- Both outputs are AArch64 ELF files that are linked dynamically against the system `libc.so`. `hue-init` is an executable whose program interpreter is `/lib/ld-musl-aarch64.so.1`; `libhueshim.so` is a shared library.
- The outputs are not stripped; the symbol table is kept.
- The freshly compiled files are placed in a temporary directory first and checked as described in section 3. Only files that pass are written to `dist/`. When any step fails, `dist/` is left as it was and the script exits with a non-zero code.
- `dist/SHA256SUMS` holds the SHA-256 of the outputs in `dist/`, one line per file: the hash, two spaces, the file name. Check it with `sha256sum -c SHA256SUMS` run inside `dist/`.
- `dist/` is not kept in the repository.
- This command does not sign. The `hue-init` that is to run on a device is produced in signed form with `--sign` (section 4). When `dist/` contains a `hue-init.signed` left over from an earlier `--sign` run, this command leaves it alone and does not list it in `SHA256SUMS`; the script prints a notice.

## 3. Check

```bash
scripts/build.sh --check
```

Nothing is compiled. `dist/hue-init` and `dist/libhueshim.so` are checked:

| Item | Expected |
|---|---|
| Architecture | ELF64, little endian, AArch64 |
| Type | `hue-init`: an executable with the program interpreter `/lib/ld-musl-aarch64.so.1`. `libhueshim.so`: a shared library without a program interpreter |
| Needed shared libraries | `libc.so` only |
| Exported dynamic symbols | `hue-init`: `_init` and `_fini` only. `libhueshim.so`: `_init`, `_fini` and the 26 shim functions defined in `runtime/hue_shim.c` |
| Symbol table | The symbol table of `hue-init` is kept and contains `main` |

When one item does not match, the script exits with code 1. When `llvm-readelf` or `llvm-nm` cannot be found in DevEco Studio, it exits with code 4. Signed and unsigned files can both be checked.

## 4. Sign

Run from the repository root:

```bash
scripts/build.sh --sign
```

`--sign` compiles and checks first, then signs `hue-init`. The signed file is written as `dist/hue-init.signed`; the unsigned `dist/hue-init` and `dist/libhueshim.so` are kept as they are. `dist/SHA256SUMS` holds these three files.

- Only `hue-init` is signed. `libhueshim.so` is not signed separately.
- The `hue-init` in the application package is the signed file.
- Signing uses the `binary-sign-tool` that comes with DevEco Studio. The script passes no permission file (`-moduleFile`).

The environment variables decide which kind of signature is made. The convention is the same as in `scripts/sign-ohos.sh` of ohpcd-runner:

| Signature | When it is used | Arguments passed to the signing tool |
|---|---|---|
| Self-sign | When none of the three environment variables `OHPCD_SIGN_CERTFILE`, `OHPCD_SIGN_KEYSTORE` and `OHPCD_SIGN_KEYALIAS` is given (the default) | `-selfSign 1` |
| Certificate | When all three are given | `-keyAlias … -signAlg SHA256withECDSA -appCertFile … -keystoreFile …`, plus `-keyPwd` and `-keystorePwd` when the passwords are set |

To sign with a certificate, set the environment variables first:

```bash
export OHPCD_SIGN_CERTFILE=<certificate chain file>
export OHPCD_SIGN_KEYSTORE=<key store file>
export OHPCD_SIGN_KEYALIAS=<key alias>
export OHPCD_SIGN_KEYPWD=<key password>              # leave unset when the key has no password
export OHPCD_SIGN_KEYSTOREPWD=<key store password>   # leave unset when the key store has no password
scripts/build.sh --sign
```

| Variable | Content | Required |
|---|---|---|
| `OHPCD_SIGN_CERTFILE` | The certificate chain file | When signing with a certificate |
| `OHPCD_SIGN_KEYSTORE` | The key store file | When signing with a certificate |
| `OHPCD_SIGN_KEYALIAS` | The key alias | When signing with a certificate |
| `OHPCD_SIGN_KEYPWD` | The password of the key | When the key has a password |
| `OHPCD_SIGN_KEYSTOREPWD` | The password of the key store | When the key store has a password |

- When any one of the three certificate variables is given, all three must be given, and the files named by the first two must exist. Otherwise the script stops before compiling with exit code 5 and leaves `dist/` unchanged. It does not fall back to a self-signature.
- The certificate and the passwords are read only from these environment variables.
- After signing, the script reads the signature of `hue-init.signed` back with `display-sign`. For a self-signature the result must be a self-signature (`code signature is self-sign`); for a certificate signature it must not be a self-signature. When the result does not match the way of signing, the exit code is 1.
- The signing tool accepts passwords only as command-line arguments. The script prints only the last three lines of the tool's output and replaces the passwords in them with `***`; but while the signing tool runs, other processes of the same user on the same computer can see the passwords in the process list. Sign on your own development machine.
- The script does not test whether the signed `hue-init` runs on a device.

## 5. Exit codes

| Exit code | Meaning |
|---|---|
| 0 | Success |
| 1 | Compiling, checking or signing failed |
| 2 | Usage error. `scripts/build.sh -h` prints the usage |
| 4 | A tool was not found in DevEco Studio |
| 5 | The environment variables for signing with a certificate are incomplete, or a file they name does not exist |

## 6. Version and use by PolarisTerm

- The version is in the `VERSION` file at the repository root. The build script compiles it into `hue-init`: `hue-init --version` prints one line, `hue-init runtime=<version> interface=<version of the interface>` (the version of the interface is now 1), on standard output and exits with code 0; it reads no environment variables and runs no command. It is only an aid for troubleshooting; the runtime is still verified by its SHA-256.
- PolarisTerm takes the outputs in `dist/` by version and SHA-256. The `hue-init` in the application package is the signed file; `libhueshim.so` is the unsigned one. The record file on the side of the terminal is `deps/hue.json`; it holds the version and the SHA-256 of each file, and it is read by the build script of the terminal.
- The two outputs are not stripped and carry the identification string of the compiler and the debug information of the object files that come with the SDK, so their SHA-256 depends on the DevEco Studio used to compile them: compiling again with another DevEco Studio may give another SHA-256 even when the source files are the same. The signed file also depends on the signing tool.
