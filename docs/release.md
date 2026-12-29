# Release process

[English](release.md) | [简体中文](release.zh-CN.md)

This document sets out how one release of ohpcd-hue is made: from the point where a change has been reviewed on the local `main` to the point where the PolarisTerm terminal can obtain the artifacts as its dependency record says. It covers the steps, the actions that need the boss's approval, the list of artifacts and how to check them, the rules for version numbers and the changelog, the interim practice until the build machine is decided, the release record and rolling back. How compiling, checking and signing themselves are done is in the [build document](build.md) and is not repeated here.

The basis is this repository at commit `a3d4773`: `scripts/build.sh`, `docs/build`, `docs/architecture` (sections 2.8, 5.4 and 9.5), `docs/requirements` (REQ-14, REQ-15 and section 8.3) and `docs/testing` (section 6), together with `deps/hue.json` and `tools/stage-hue.ps1` of the local copy of PolarisTerm (commit `7559a50`). Written on 2026-12-29. It is a plan only: nothing was built, signed, pushed or released. Practices marked as recommendations are only recommendations until the boss has decided the matters in section 9; facts that the documents and scripts of the repository already establish are given with their basis.

## 1. Current state and terms

**Current state (2026-12-29)**

- The version is 0.1.0 (the `VERSION` file); `CHANGELOG.md` has only an Unreleased section, which already holds the changes merged since 0.1.0; there is no tag and no Release.
- The local `main` is at `a3d4773`; the remote `main` is at `5b07126`. Between them are the changes that have already been merged locally.
- The computer on which this document is written is an x86_64 machine running Ubuntu. It has no DevEco Studio, no OpenHarmony SDK and no signing material: `scripts/build.sh` and `scripts/build.sh --check` both end with exit code 4 (`docs/testing.md` section 1.3). Continuous integration does not compile: it runs ten commands that do not need the OpenHarmony SDK, which check the syntax, the usage output and the exit codes of the build script, scan the committed files, run the tests of the scan script and the host-side unit tests, check the syntax of `runtime/hue_init.c` and of the shim, and check that the Chinese and English documents come in pairs (`.github/workflows/ci.yml:20-32`; section 2.4). So no new artifacts can be produced today (section 6).
- PolarisTerm takes the two artifacts by the version and the SHA-256 recorded in `deps/hue.json`. The record names version 0.1.0, and its download address is null (`polaristerm/deps/hue.json:4-5`). Which build of this repository the two recorded SHA-256 values correspond to has not been verified (`docs/requirements.md` section 6.4, P-1).
- By the rules of this product line, four things are done only by the release role after the boss has approved them: pushing, tagging, creating a Release and changing `deps/hue.json` of PolarisTerm. The first three also need consent as a requirement of the decision records of the company-wide architecture repository (as cited in `docs/requirements.md` section 8.3).

**Terms**

| Term | Meaning |
|---|---|
| Release | Making a commit on the local `main` into a version that has a version number, a tag and a release record, and making the dependency record of PolarisTerm point to it |
| Artifacts | The files that the build script writes to `dist/`: `hue-init`, `libhueshim.so`, the signed `hue-init.signed` and `SHA256SUMS` (`scripts/build.sh:9-13`) |
| Development machine | The computer on which commits, reviews and pushes of this repository are made. When this document was written it was the Ubuntu machine mentioned above |
| Build machine | The computer that has DevEco Studio and compiles, checks and signs. Which computer it is waits for the boss's decision (`docs/testing.md` section 7.1); it may be the development machine itself |
| Dependency record | The file `deps/hue.json` in the PolarisTerm repository: the version, the download address, and the size, SHA-256 and destination of each file |
| Staging script | The script `tools/stage-hue.ps1` in the PolarisTerm repository; it puts the two files into the application directory as the dependency record says |
| Release role | The "build and release" role of this product line. Which side's role makes the changes in the PolarisTerm repository waits for the boss's decision (section 9, D-6) |

## 2. Steps of one release

The starting point is "the change has been reviewed on the local `main`": every commit carries a `Signed-off-by` line, and the pre-commit scan reports 0 hits for the lines added or changed. The end point is "PolarisTerm can obtain the artifacts": the staging script is run on the build machine of PolarisTerm, it exits with code 0, both files are in the application directory, and the hashes it prints are the same as those in the release record.

### 2.1 The steps at a glance

| No. | Step | Role | Where | Input | Output | Needs the boss's approval |
|---|---|---|---|---|---|---|
| 1 | Make the release request: the version number, the commit to release, the way of signing, what was checked on a device | Build and release | Development machine | The commit on the local `main`; the Unreleased section of `CHANGELOG.md` | The release request and its approval record | Yes |
| 2 | Fix the version: change `VERSION`, give the Unreleased section its name, merge to the local `main` after review | Build and release | Development machine | The approval record; the entries of the Unreleased section | The version commit (section 5.2) | No |
| 3 | Check out the release commit on the build machine | Build and release | Build machine | The release commit (section 5.2; how the build machine gets it is in section 2.2) | A working tree in which the tracked files are unmodified | No |
| 4 | Build, check and sign (the commands in section 4.2) | Build and release | Build machine | The release commit; DevEco Studio; the signing material when signing with a certificate | The artifacts and `SHA256SUMS` in `dist/`; the build output | No |
| 5 | Check on a device | Testing; who does it waits for the boss's decision (section 9, D-7) | The test device; the package is made on the build machine of PolarisTerm | The signed `hue-init` (PolarisTerm takes it through `OHPCD_HUE_DIR` or the sibling directory); the test cases | The check record | No |
| 6 | Push `main` | Build and release | Development machine | The approval record; the local `main` | The remote `main` points to the release commit; the result of continuous integration | Yes |
| 7 | Tag | Build and release | Development machine | The approval record; the commit number of the release commit | A tag that points to the release commit, pushed to the remote repository | Yes |
| 8 | Create the Release and upload the artifacts (only when the boss decides to create it) | Build and release | Development machine | The approval record; the tag; the artifacts; the release record | The Release with its attachments and its download address | Yes |
| 9 | Hand the artifacts to the build machine of PolarisTerm (when there is no Release) | Build and release | The build machine of PolarisTerm | The approval record; the artifacts in `dist/` | The two files under `deps/hue/<version>/` in the cache directory, or the sibling directory `ohpcd-hue/dist` (section 8, step 4) | Yes |
| 10 | Change `deps/hue.json` of PolarisTerm and run the staging script | The release role (which side is undecided; section 9, D-6) | The build machine of PolarisTerm | The approval record; the version number, and the size and SHA-256 of each file; the download address (when there is a Release) | The commit that changes the dependency record; exit code 0 and the output of the staging script | Yes |
| 11 | Write the release record (section 7) | Build and release | Development machine | The output and approval records of the steps above | The release record | No |

### 2.2 How the build machine gets the release commit

- The build machine is the development machine (the approach of installing DevEco Studio on this machine): the release commit is checked out directly, and the steps run in the order of 2.1.
- The build machine is another computer: it takes the commit from the remote repository, so step 6 (pushing) moves to before step 3, and the approval for pushing has to be obtained earlier. When a problem is then found in steps 3 to 5, no tag is made: after the fix, go back to step 1 or step 2. The remote `main` then has a version number that has not been released yet; the release record states why.
- The commit is brought to the build machine in another way (for example a git bundle): this needs the boss's approval first.

### 2.3 Stopping along the way

- Any command of step 4 exits with a code other than 0: stop. The meaning of the exit codes is in section 4.2.
- The check on a device in step 5 finds a problem: do not go on to step 6. After the fix has been merged to the local `main`, go back to step 1 and make a new release request.
- The boss does not approve an action: stop at that step, and record the steps that were completed in the release record as they were. Do not decide in place of the boss, and do not work around it with another method.

### 2.4 What continuous integration checks in this flow

After the push, continuous integration runs. It runs ten commands in `.github/workflows/ci.yml:20-32`, none of which needs the OpenHarmony SDK; lines 17-19, 22 and 29-30 are explanatory comments. What each command checks is as follows.

| Line | Command | What it checks |
|---|---|---|
| 20 | `bash -n scripts/build.sh` | The syntax of the build script |
| 21 | `bash scripts/build.sh --help` | The usage output of the build script |
| 23 | `bash scripts/build.sh -h` | Exit code: `-h` prints the usage and should end with 0 |
| 24 | `bash scripts/build.sh --no-such-option` | Exit code: an unknown option is a usage error and should end with 2 |
| 25 | `bash scripts/build.sh --check` | Exit code: the hosted runner has no DevEco Studio, so the script cannot find its tools and should end with 4 |
| 26 | `python scripts/scan_before_commit.py --all` | Scans all committed files; fails when it finds credentials, internal addresses, personal paths and the like |
| 27 | `python scripts/scan_before_commit_test.py` | The 13 tests of the scan script itself |
| 28 | `bash scripts/test_host.sh` | The host-side unit tests (`tests/test_hue_path.c`) and the syntax check of `runtime/hue_init.c`; it only needs gcc |
| 31 | `gcc -fsyntax-only -Wall -Wextra runtime/hue_shim.c` | The syntax of the shim; warnings are only reported and do not fail the step |
| 32 | `python scripts/check_doc_pairs.py` | That the Chinese and English documents come in pairs: every `.zh-CN.md` file has a file of the same name without the suffix, and the two have the same number of section headings and the same sequence of levels |

The three commands on lines 23-25 compare the exit code after running, and the step fails when it differs from the expected one. Continuous integration still does not compile and does not check the artifacts: the check of `--check` on line 25 only establishes that it ends with 4 on a runner without DevEco Studio; it is not the check of the artifacts in section 4.2. A pass in continuous integration does not replace the build and the checks of step 4; its result goes into the release record. Each command is described in more detail in `docs/architecture.md` section 7.2, item 13, and `docs/testing.md` section 6.1.

## 3. Actions that need the boss's approval

Each item in the table below needs the boss's approval before the corresponding step is done. The approval record names the action and its object: which branch of which remote repository is pushed to, the tag name, the version of the Release, the version number that the dependency record is changed to. The approvals stay in the task system; the release record refers to them by number and time.

| Action | Step | What the approval names |
|---|---|---|
| The release request | 1 | The version number; the commit to release; the way of signing; what was checked on a device |
| Pushing `main` | 6 | The remote repository and the branch; the commit to push to |
| Tagging | 7 | The tag name and the commit it points to |
| Creating the Release and uploading the artifacts | 8 | The version of the Release; the files uploaded and their SHA-256. Whether a Release is created at all is also the boss's decision (`docs/requirements.md` section 8.3) |
| Changing `deps/hue.json` of PolarisTerm | 10 | The version number; the size and SHA-256 of each file; the download address (when there is a Release) |
| Handing the artifacts to the build machine of PolarisTerm | 9 | The way of handing them over |

The steps that need no approval are fixing the version, building, checking, signing, the check on a device and writing the release record; they take place inside this product line, and the version commit is merged in the ordinary review of the repository. How the signing material is kept and used follows the boss's arrangement for it (`docs/testing.md` section 7.3).

## 4. Artifacts and how to check them

### 4.1 Artifacts

| File (in `dist/`) | How it is made | On the side of PolarisTerm | How to check it |
|---|---|---|---|
| `hue-init` | `scripts/build.sh` or `scripts/build.sh --sign` | Not used directly; the application package holds the signed file | `scripts/build.sh --check` exits with code 0; `dist/SHA256SUMS` has a line for it |
| `hue-init.signed` | Made only by `scripts/build.sh --sign` | The entry named `hue-init` in the dependency record; its size and SHA-256 are those of this file. Its file name is `hue-init` in the cache directory and in a Release | The output of `--sign` has a line `签名已核对：self-sign` or `签名已核对：certificate` (`scripts/build.sh:255-257`); `dist/SHA256SUMS` has a line for it |
| `libhueshim.so` | `scripts/build.sh` or `scripts/build.sh --sign`; whether it stays is undecided (section 5.3) | `libhueshim.so` | `scripts/build.sh --check` exits with code 0; `dist/SHA256SUMS` has a line for it |
| `SHA256SUMS` | Written by the build script; each line is the hash, two spaces and the file name | Not taken. When the staging script finds it in the directory it uses, it checks that the hashes in it match the files (`polaristerm/tools/stage-hue.ps1:62-74`) | Run `sha256sum -c SHA256SUMS` inside `dist/`; every file is `OK` |

`--check` only checks `dist/hue-init` and `dist/libhueshim.so`; there is no command that checks the signed file on its own (`scripts/build.sh:182-188`). The signed file is judged by the line that `--sign` reads back when it runs. The script does not test whether the signed file runs on a device (`docs/build.md:98`); that is the matter of step 5.

When the signed file is put into the cache directory, into a Release, or into the directory that `url` in the dependency record points to, its file name is `hue-init`: in the cache directory the staging script looks for the files by their recorded names, and when downloading it appends the file name to `url` (`polaristerm/tools/stage-hue.ps1:76-78`, `87-89`). `url` records the address of a directory.

### 4.2 The check commands on the build machine

Run the following in the repository root on the build machine, at the release commit. Stop when any of them exits with a code other than 0.

| Order | Command | Expected |
|---|---|---|
| 1 | `git rev-parse HEAD`; `git diff HEAD` | The commit number is that of the release commit; `git diff HEAD` prints nothing, that is, the tracked files are unmodified |
| 2 | `scripts/build.sh --sign` | Exit code 0; the output contains `核对通过`, `签名已核对：…` and `产物在 dist/`; `dist/SHA256SUMS` has three lines |
| 3 | `scripts/build.sh --check` | Exit code 0; the last line is `核对通过` |
| 4 | Run `sha256sum -c SHA256SUMS` inside `dist/` | All three files are `OK` |
| 5 | Save a copy of this `dist/SHA256SUMS`, run `scripts/build.sh --sign` once more, and compare the two `SHA256SUMS` files (recommended) | Whether they are the same or not goes into the release record; the last result is the one that counts. Whether two builds on the same computer give the same result has not been verified (`docs/testing.md` section 3.12, B-12) |

- `scripts/build.sh --sign` must be the last build command before `dist/` is handed over. Running `scripts/build.sh` without arguments afterwards leaves a `hue-init.signed` that does not correspond to the new compiled files, and `SHA256SUMS` no longer lists it (`scripts/build.sh:299-306`). When the staging script finds a `hue-init.signed` in the sibling directory or in the directory named by `OHPCD_HUE_DIR`, it uses that file and only prints a note when its hash differs from the record (`polaristerm/tools/stage-hue.ps1:51-55`, `173-175`).
- Exit codes: 1 means that compiling, checking or signing failed; 4 means that a tool was not found in DevEco Studio; 5 means that the environment variables for signing with a certificate are incomplete, or that a file they name does not exist (`docs/build.md` section 5). The environment variables that signing with a certificate needs are listed in section 4 of the same document; their values are not written into any record.

### 4.3 How artifacts correspond to tool versions

- The two artifacts are not stripped and carry the identification string of the compiler and the debug information of the object files that come with the SDK, so their SHA-256 depends on the DevEco Studio used to compile them: with the same source files, compiling again with another DevEco Studio may give another SHA-256. The signed file also depends on the signing tool (`docs/build.md:114`).
- Therefore one version number corresponds to one build. Another DevEco Studio, another way of signing or another commit means a new release, with at least the patch number raised; an existing version, tag, Release and dependency record are never overwritten.
- The DevEco Studio version, the operating system, the way of signing and the SHA-256 of every file are written into the release record for each build (section 7). The repository, the tags and the artifacts do not record the build machine or the tool versions; the release record is the only place that does.

## 5. Version numbers and the changelog

### 5.1 When to write the Unreleased section

- When a change is merged to the local `main`, a line is added to the Unreleased section of `CHANGELOG.md` in the same merge request. Changes to the behaviour of the runtime, to the interface with the host application (the command line, environment variables, exit codes), to building and signing, and to the way of distributing are all recorded; changes that only touch documents or tests need not be.
- Version numbers follow Semantic Versioning, and the changelog follows Keep a Changelog (`CHANGELOG.md:5-6`). In the 0.x stage: a change that only fixes defects and keeps the interface raises the patch number; a change in behaviour or in the interface raises the minor number. Fixes of runtime defects are recommended to be collected into the next minor version, with one signing, one check on a device and one update of the dependency record (`docs/architecture.md` section 9.5).

### 5.2 When to fix the version

The version is fixed after the release request has been approved and before the build (step 2). The version commit does two things: it changes `VERSION` to the new version number, and it renames the Unreleased section to `## [version] - date`, leaving a new empty Unreleased section above it.

- When another fix is merged after the version commit and before the build, a line is added to the section of that version. The commit that is tagged and written into the release record is the one that was checked out for the build; this document calls it the release commit. A fix that comes after the build (the artifacts have been handed over) is released as a new version.
- Nothing is released while the Unreleased section is empty, because there is nothing to put into the version section.
- The version commit and the release commit are both on the local `main`, and `VERSION` in the commit the tag points to holds the version number of this version. When PolarisTerm takes the files from the sibling directory, it compares the `VERSION` there with the dependency record and prints a note when they differ (`polaristerm/tools/stage-hue.ps1:138-141`).

### 5.3 Until it is decided what happens to `libhueshim.so`

Whether `libhueshim.so` keeps being distributed with the application package waits for the boss's decision (`docs/requirements.md` section 8.2). Until then the release steps follow the rules below, which hold for either outcome:

- The files that are released are those that the build script produces at the release commit. This document speaks of "two artifacts" because that is what the script does today (`scripts/build.sh:275-276`); when the script changes, the files in the steps change with it, and the steps themselves stay the same.
- Every version released before the decision carries `libhueshim.so`; the release record lists it as usual, and the release request states that the matter is still undecided.
- When the decision is to stop distributing it, two kinds of change are reviewed first, and then a version without it is released: in this repository the build script no longer compiles or checks it, and the documents are changed to match (`docs/architecture.md` section 9.3, option 1 or 2); PolarisTerm changes its dependency record and its staging script to match (`docs/requirements.md` section 6.4, P-5). The staging script currently requires at least two files in the record (`polaristerm/tools/stage-hue.ps1:46`); removing only one entry makes it stop. From then on a released version has only one artifact, `hue-init`.
- When the decision is to keep distributing it, the steps stay as they are.

### 5.4 The first release

- Which build the 0.1.0 now recorded in `deps/hue.json` corresponds to is unknown (section 1). It is recommended that the first release does not reuse the version number 0.1.0 but takes a new one by the rules of section 5.1, so that "version plus SHA-256" corresponds to one build only; when the version is fixed for the first time, the entry for 0.1.0 is added to `CHANGELOG.md` (the acceptance criterion of REQ-13 in `docs/requirements.md`).
- It is recommended that the tag name is `v` followed by the version number (for example `v0.1.1`), and that the tag carries a message. This and the version number of the first release are for the boss to decide (section 9, D-5).

## 6. Interim practice until the build machine is decided

- No new artifacts can be produced today: there is no DevEco Studio, so `scripts/build.sh` and `--check` end with exit code 4, and continuous integration does not compile either. So there is no new SHA-256 to record today, and nobody has yet verified the success path of `scripts/build.sh`, `--sign` or the checks of `--check` (`docs/testing.md` section 7.1 and section 8).
- What can be done today: changing the programs and the documents, merging them to the local `main` after review and recording the change in the Unreleased section; running `bash -n scripts/build.sh`, `scripts/build.sh --help` and the pre-commit scan on this machine; making a release request.
- What cannot be done today: building, checking and signing (steps 3 to 5); tagging and creating a Release (steps 7 and 8), because there are no checked artifacts for them to correspond to; changing `deps/hue.json` of PolarisTerm to record a new version (steps 9 and 10), because there is no SHA-256 to record; rolling back (section 8), because apart from the one record now in the dependency record there is no record of another version to go back to.
- In the meantime PolarisTerm keeps using the 0.1.0 in its dependency record, taking the files from its own cache directory or from a local build directory that already exists. A computer that has neither cannot build PolarisTerm (`docs/requirements.md` section 8.3).
- Pushing the local `main` does not need the artifacts, but it too needs the boss's approval first. Whether to push before the build machine is decided is for the boss to decide (section 9, D-9).

## 7. The release record

### 7.1 What the record holds

Every release leaves a record that states the items in the table below. The column "Source" says where the item is copied from.

| Item | Content | Source |
|---|---|---|
| Version number | The version released | The `VERSION` file of the release commit |
| Release commit | The full commit number | `git rev-parse HEAD` in item 1 of section 4.2 |
| Working tree | The tracked files were unmodified at the build | `git diff HEAD` in item 1 of section 4.2 printed nothing |
| Build machine | The designation given by the boss (for example "build machine A"); no address | The record of the decision on the build machine |
| Operating system | The system and version of the build machine | The build machine |
| DevEco Studio | The version number | The DevEco Studio installed on the build machine |
| Way of signing | Self-sign, or certificate; for a certificate, the agreed label of the certificate, not its content | The output of item 2 of section 4.2, `签名已核对：…` |
| Commands and exit codes | The exit codes of the commands in section 4.2 | The terminal output on the build machine |
| Artifacts | The name, size in bytes and SHA-256 of every file | `dist/SHA256SUMS`; the sizes are in the output of item 2 of section 4.2 (under `产物在 dist/`) |
| Two builds | The result of item 5 of section 4.2: the same, different, or not done | Item 5 of section 4.2 |
| Check on a device | What was run, on which kind of device, and the result; "not done" when it was not done | The check record of step 5 |
| Approvals | The number and time of each approval in section 3 | The task system |
| Results | The commit number of the remote `main`; the tag name; the Release and its download address (when there is one); the commit of the dependency record on the side of PolarisTerm and the output of the staging script | Steps 6 to 10 |

- Not written into the record: credentials, passwords, the content of certificates and key stores, internal addresses and personal paths. The installation directory of DevEco Studio in the build output may contain a user name; when copying, leave the path out and keep only the version number.
- Apart from the release record, the repository, the tags, the Release and the artifacts do not record the build machine or the tool versions (section 4.3).

### 7.2 Where the record is kept

- Each release is carried out in one task, and the release record is written into the report of that task; the approvals of section 3 are also kept under that task, and the report refers to them.
- When a Release is created, the same record goes into the description of the Release, and the artifacts are uploaded as its attachments.
- Whether a record of each version is also kept in the repository is for the boss to decide (section 9, D-8).

## 8. Rolling back

Rolling back means that PolarisTerm goes back to the previous version in its dependency record. It does not need a new build of this repository, on condition that the artifacts of the previous version can still be obtained.

1. Find the record of the previous version: an earlier version of `deps/hue.json` in the PolarisTerm repository, or the release record of the previous version in this repository. What has to be restored is `version`, `cache`, the `size` and `sha256` of every file, and `url` (when the previous version has a download address); `schema`, `name`, and the `name` and `to` of every entry in `files` stay as they are.
2. Obtain the boss's approval for changing the dependency record (section 3).
3. In the PolarisTerm repository, change `deps/hue.json` back to the record of the previous version and merge it in its review process.
4. Make the files of the previous version available on the build machine of PolarisTerm. The staging script looks in the following places in order and uses the first one that holds both files (`polaristerm/tools/stage-hue.ps1:122-159`):
   - the directory named by the environment variable `OHPCD_HUE_DIR`;
   - the directory `ohpcd-hue/dist` next to the PolarisTerm repository, which must hold `hue-init.signed`;
   - the level `deps/hue/<version>/` inside the cache directory (the cache directory is `OHPCD_CACHE_DIR`, or `%LOCALAPPDATA%\ohpcd\cache\polaristerm`); the SHA-256 of both files must be the same as recorded;
   - the download address in the record; the SHA-256 of the two downloaded files must be the same as recorded.

   The first two are local build directories: the script uses the files in them as they are and only prints a note when a hash differs from the record. So for a rollback the cache directory or the download address is the safest choice, because they check the hashes. When the sibling directory `ohpcd-hue/dist` still holds a `hue-init.signed` of another version, point `OHPCD_HUE_DIR` at the files of the previous version; it has the highest precedence.
5. Run `tools/stage-hue.ps1`: exit code 0; the `source` line names the place used; the lines `hue-init sha256=` and `libhueshim.so sha256=` show the first 16 digits of the file hashes, the same as in the restored record. A file in the application directory with a different hash is replaced (the output says `placed`); one with the same hash is left alone (the output says `in place`).
6. Make the application package of PolarisTerm again. When the application starts, it copies the `hue-init` from the package to `.hue-bin/` under the user's home directory and replaces it when the content differs (`docs/architecture.md` section 5.1); a device with the rolled-back package therefore uses the previous version again.
7. Add a rollback entry to the release record: from which version to which version, why, the approval record, and the output of the staging script.

- Rolling back does not change the history of this repository: no tag or Release is deleted and `main` is not rewritten. After the problem is fixed, it is released as a new version.
- When the artifacts of the previous version cannot be obtained (there is no download address, and the cache and the archive do not have them), a rollback is not possible and only a new version remains. So the artifacts of every release are kept: as the attachments of a Release when there is one; in an archive location designated by the boss when there is none (section 9, D-8).

## 9. Matters for the boss to decide

| No. | Matter | Why it has to be decided | Recommendation | See |
|---|---|---|---|---|
| D-1 | On which computer building and signing are done | Without it there are no artifacts; it also decides whether pushing moves to before the build (section 2.2) | Designate a Windows computer with DevEco Studio | `docs/testing.md` section 7.1 |
| D-2 | Which way of signing a release uses, and who keeps the signing material | It decides how step 4 is done and one item of the release record | First find out whether a self-signed `hue-init` runs on a device, then arrange signing with a certificate | `docs/testing.md` section 7.3 |
| D-3 | Whether to create a Release and fill in a download address in the dependency record | It decides whether step 8 is done, and how a computer without a local build directory obtains the artifacts | Create it after the build machine has been decided | `docs/requirements.md` section 8.3 |
| D-4 | Keeping or dropping `libhueshim.so` | It decides whether there are one or two artifacts | Stop distributing it | `docs/requirements.md` section 8.2; section 5.3 of this document |
| D-5 | The version number and the tag name of the first release | 0.1.0 is already written in the dependency record, and the build it corresponds to is unknown | Take a new version number; name the tag `v` followed by the version number | Section 5.4 of this document |
| D-6 | Which side's role changes the dependency record of PolarisTerm | It is in the repository of another product line | The role on the side of PolarisTerm changes it; this product line provides the version number, the sizes and the SHA-256 values through the chief coordinator | `docs/requirements.md` section 6.4; step 10 of this document |
| D-7 | Who checks on a device, and on which device | Step 5 needs a device and the signing material | Arrange it together with D-2 | `docs/testing.md` section 7.3 |
| D-8 | Where the release record is kept; where the artifacts are archived when there is no Release | A rollback needs the artifacts of earlier versions | Keep the record in the report of the release task; keep the artifacts in an archive location outside the build machine | Sections 7.2 and 8 of this document |
| D-9 | Whether to push the local `main` before the build machine is decided | The remote `main` is behind the local one | Pushing does not depend on the build machine and can be approved on its own | Section 6 of this document |

## 10. What was not verified

1. Nothing was built: the description in this document of the output of `scripts/build.sh`, `--check` and `--sign` comes from reading the script and `docs/build`; on this computer they all end with exit code 4.
2. Whether two builds on the same computer give the same SHA-256, and whether two signings give the same result (`docs/testing.md` section 3.12, B-12).
3. Whether a self-signed `hue-init` runs on a device (`docs/build.md:98`).
4. Which build of this repository the SHA-256 values now recorded in `deps/hue.json` correspond to (`docs/requirements.md` section 6.4, P-1).
5. Where the version number of DevEco Studio is shown; whether DevEco Studio has a Linux version (`docs/testing.md` section 7.1).
6. The steps of tagging, creating a Release and uploading attachments have never been carried out; the repository has no tag and no Release yet.
7. `url` in the dependency record has to be the address of a directory, and the staging script appends the file name to it; whether the attachment addresses of a Release can be used this way has not been verified.
8. The rollback steps in section 8 are derived from the code of the staging script and have not been run.
9. Whether the Chinese and the English document correspond paragraph by paragraph was checked by hand.
