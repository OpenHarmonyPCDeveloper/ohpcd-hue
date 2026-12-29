# Contributing

[English](CONTRIBUTING.md) | [简体中文](CONTRIBUTING.zh-CN.md)

Thanks for helping build ohpcd-hue.

## Before you start

- Read `README.md`, [docs/how-it-works.md](docs/how-it-works.md) and
  [docs/image-spec.md](docs/image-spec.md).
- A change to a translation rule changes what a program sees inside a HUE
  environment. For such a change, or for a larger change, open an issue that
  describes the problem and the approach before writing code.

## Development

The build needs DevEco Studio with its OpenHarmony SDK, Bash and `sha256sum`.
On Windows, run the commands in Git Bash. [docs/build.md](docs/build.md)
describes the requirements.

```bash
bash scripts/test_host.sh
scripts/build.sh
scripts/build.sh --check
scripts/build.sh --sign
python scripts/scan_before_commit.py
python scripts/scan_before_commit_test.py
python scripts/check_doc_pairs.py
```

- `scripts/test_host.sh` does four things: it compiles `runtime/hue_path.c`
  and `tests/test_hue_path.c` with gcc and runs the unit tests of the path
  translation; it compiles `runtime/hue_pidtab.c` and `tests/test_hue_pidtab.c`
  with gcc and runs the unit tests of the pid table; it compiles
  `runtime/hue_init.c` into a host-side `hue-init` (with `-DHUE_HOST_TEST`) and
  runs `hue-init --version`, case V-01; and it checks the syntax of
  `runtime/hue_init.c` with the stub header `tests/stub/asm/ptrace.h` in place of
  the aarch64 one. It needs only gcc and no DevEco Studio; run it before every
  commit that changes `runtime/`. It does not replace the build.
- `scripts/build.sh` compiles the three source files in `runtime/`, checks the result
  and writes `dist/SHA256SUMS`. `--check` only checks the files that are in
  `dist/`. `--sign` also signs `hue-init`; the certificate variables it reads
  are listed in [docs/build.md](docs/build.md).
- The signing tool accepts the passwords of a key store and a key only as
  command-line arguments. Sign on your own development machine, not on a
  machine that other people use at the same time.
- `scripts/scan_before_commit.py` scans the files that are about to be
  committed and exits with status 1 when it finds credentials, an assigned
  token or password, an internal address, a personal path, or a file name that
  must not be committed. It prints `path:line [category]` and nothing else; the
  categories are listed at the top of the script. CI runs it with `--all` over
  every tracked file.
- `scripts/scan_before_commit_test.py` holds the tests of the scan script. Run
  it after a change to `scripts/scan_before_commit.py`. CI runs it.
- A line that contains the marker `scan-allow` is not reported for the
  assignment, internal address and personal path categories. Use the marker for
  an example in a comment or for a pattern in a tool. It does not skip the
  credential, password-in-document and file name categories.

<!-- Exit codes: scripts/build.sh, comment block at the top of the file. -->
The exit codes of `scripts/build.sh` are:

| Exit code | Meaning |
|---|---|
| 0 | Success |
| 1 | A build, check or signing step failed |
| 2 | Usage error |
| 4 | A tool of DevEco Studio was not found |
| 5 | The variables for signing with a certificate are incomplete, or name a file that does not exist |

CI runs on a hosted machine that has no DevEco Studio, so it does not compile.
It checks the syntax, the usage output and the exit codes of `scripts/build.sh`,
runs the scan and its tests, runs `scripts/test_host.sh`, checks the syntax of
the shim with `-Wall -Wextra` (warnings are reported and do not fail the check)
and runs the document pair check. Compiled files are produced on a machine that
has DevEco Studio.

## Documentation

Documentation lives under `docs/`:

- [docs/build.md](docs/build.md): requirements, build, check and sign.
- [docs/how-it-works.md](docs/how-it-works.md): translation rules, system calls,
  interposed functions, directory conventions of an image.
- [docs/image-spec.md](docs/image-spec.md): platform constraints, image format,
  build flow.
- [docs/architecture.md](docs/architecture.md): what the runtime consists of, how
  it runs, its agreements with PolarisTerm, and its known limits.
- [docs/testing.md](docs/testing.md): the test plan: the checks that exist, the
  test cases, suggestions for continuous integration.
- [docs/requirements.md](docs/requirements.md): the product description and the
  requirements of HUE.
- [docs/release.md](docs/release.md): the release process, the artifacts, version
  numbers and the changelog.
- [docs/fix-plan.md](docs/fix-plan.md): the fix plan for the defects and limits of
  the runtime.

Documentation follows these rules:

- Each document under `docs/` exists in English, under the plain name, and in
  Chinese, under a name that ends in `.zh-CN.md`. The two versions have the
  same sections in the same order. A change to one is made to the other in the
  same pull request. `scripts/check_doc_pairs.py` checks this for the documents
  under `docs/` and for the four pairs at the top level (`README`,
  `CONTRIBUTING`, `CODE_OF_CONDUCT`, `SECURITY`); run it before a pull request
  that changes a document.
- A change in behaviour is a change in documentation. Update the document that
  describes the behaviour in the same pull request.
- State only what the code does. Cite the source file in an HTML comment next
  to a table that enumerates flags, variables or exit codes.
- Documents contain neither personal paths nor internal addresses. The scan
  reports both.

## Pull requests

1. Keep one logical change per pull request.
2. Describe in the pull request how you checked the result: the output of
   `scripts/build.sh --check`, and what you ran inside a HUE environment.
3. Do not commit credentials, private addresses or personal data. Do not
   commit files from `dist/`; `.gitignore` excludes them.
4. Follow the existing code style and keep comments in the same language and
   density as the surrounding code.

## Developer Certificate of Origin

This project uses the DCO instead of a CLA. Every commit must carry a
`Signed-off-by:` line:

```
git commit -s -m "your message"
```

By signing off you certify that you have the right to submit the patch under
the project's license (the full text is at https://developercertificate.org/).

## Code of conduct

Participation in this project is governed by the [Code of Conduct](CODE_OF_CONDUCT.md).
