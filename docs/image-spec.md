# HUE image specification (constraints + format + build flow v1.0)

> Finalised on 2026-10-15. This document is the sole source of constraints for making, packaging and deploying images.

## 1. Platform constraints (all confirmed by measurement)

| Constraint | Reason | Requirement for the image |
|---|---|---|
| **User signature** | OHOS only allows `exec` of binaries in the same SELinux domain (signed with a user certificate) | Every executable in the image must be signed with a user certificate |
| **System binaries cannot be exec'd (under ptrace)** | Cross-domain execution is restricted (seccomp/SELinux) | The image must carry a complete tool set (it cannot rely on `/system/bin/`) |
| **System libraries are readable** | `/lib/` and `/usr/lib/` are pass-through areas | The image's `lib/` holds only the tool chain's own libraries (clang's internal libraries and the like); the system libc and ld-musl do not go into the image |
| **No mount/overlay/chroot** | Unprivileged process | Isolation is implemented by the ptrace system-call interception layer |
| **LD_PRELOAD is not available** | The musl dynamic linker ignores it | Environmental consistency is provided by hue-init (a ptrace wrapper) |

## 2. Image format

### 2.1 Directory structure (a complete root filesystem layout)

```
<image-root>/
├── bin/                              ← translation target of /bin/ (signed system tools)
│   ├── sh                             ← must exist (the build scripts depend on it)
│   ├── ls, cp, mv, rm, cat           ← coreutils
│   ├── echo, mkdir, rmdir, ln        ← basic operations
│   ├── test, true, false              ← for shell scripts
│   └── ...                            ← added as needed
├── usr/
│   ├── bin/                           ← translation target of /usr/bin/
│   │   ├── env, whoami, id           ← environment tools
│   │   ├── expr, basename, dirname   ← string tools
│   │   └── ...                        ← added as needed
│   ├── lib/                           ← extension libraries (the tool chain's own .so files)
│   └── local/
│       ├── bin/                       ← tool chain executables
│       │   ├── clang, clang++        ← compilers
│       │   ├── cmake, ninja, make    ← build tools
│       │   ├── conan                  ← package manager
│       │   └── ...
│       ├── lib/                       ← libclang.so, libLLVM, etc.
│       ├── etc/                       ← tool chain configuration
│       └── pyenv/                     ← Python + conan runtime environment
├── lib/                               ← non-system libraries the tool chain needs
├── etc/                               ← configuration files the build needs
└── storage/Users/currentUser/          ← HOME tree template (a clean starting point)
```

### 2.2 Image format

- Format: OCI layout tar (compatible with `docker save`) or a plain tar.gz
- Metadata: `meta/manifest.json` holds the tag, the creation time, the tool list and the signature digest
- Verification: a sha256 manifest (checked at deployment and by the `hue verify` command)

### 2.3 Image naming and storage

```
Device storage path (the authoritative cache; clearing HOME does not affect it):
  /data/storage/el2/base/files/hue/roots/<id>/

Materialised path (the deployment area under HOME):
  /storage/Users/currentUser/.hue/<tag>/
    └── the complete directory structure (unpacked from roots + permissions chmod -R a-w)
```

## 3. Constraints on where binaries come from

| Tool class | Source | Signature | Notes |
|---|---|---|---|
| **Basic tools** (sh, ls, cp, cat…) | **Copied from the device's system binaries** | User certificate | Guarantees behaviour that is 100% identical to the system |
| **Build tools** (make, cmake…) | Compiled from the BOM sources | User certificate | The tool chain's own versions |
| **Compilers** (clang, llvm…) | Extracted from the ohos-sdk | User certificate | The compilation core |
| **Python environment** (python3, conan…) | OpenHarmony…ci_o.org package | User certificate | Bootstrap environment |
| **System libraries** (libc.so, ld-musl…) | **Not included in the image** | — | The system versions are used as they are (ABI consistency) |

### Key constraint: why the basic tools must be copies of the system versions

The consistency contract inside and outside HUE requires that a build flow verified inside HUE behaves the same after the same tool chain is deployed in a non-HUE environment. If the `/bin/sh` inside HUE and the system's `/bin/sh` are different implementations (bash versus a lightweight sh, for example), build scripts may behave differently.

**Copying the system binaries and signing them** makes sure that what runs inside HUE is exactly the same binary as the system's.

## 4. Path translation rules (ptrace layer)

| Original path prefix | Policy | Translation target | Notes |
|---|---|---|---|
| `/bin/` | **Translate** | `$IMAGE/bin/` | Basic tools (user-signed) |
| `/usr/bin/` | **Translate** | `$IMAGE/usr/bin/` | Extended tools |
| `~/` (the HOME tree) | **Translate** | `$JOB/home/` | HOME made private (including materialising the usr/local symbolic link) |
| `/tmp/` | **Translate** | Best available physical path | /tmp > el2/base/cache > $HOME/tmp |
| `~/.hue/` | **Translation exception** | Read-only enclave | Image storage area, shared read-only across jobs |
| `/lib/`, `/usr/lib/` | **Pass through** | Original path | System libc / dynamic linker (the lifeline of ABI consistency) |
| `/etc/` | **Pass through** (may be overridden) | Original path or image | System configuration, read-only |
| `/system/`, `/vendor/` | **Pass through** | Original path | System areas |
| `/data/storage/el2/base/files/` | **Blocked** | EACCES | Application sandbox protection |
| Everything else | **Pass through** | Original path | Native behaviour |

### 4.1 Overlay (the ~/usr/local/ tree)

| Operation | Behaviour |
|---|---|
| Read | upper has it → upper; otherwise lower (the image); whiteout → ENOENT |
| Write a new file | Written to upper (copy-on-write) |
| Write an existing file | copy-up (copy from lower to upper, then modify) |
| Delete a file from lower | whiteout marker (`.wh.<name>`) |
| Directory listing | lower ∪ upper − whiteout |

## 5. Signing flow

```
1. Prepare the binary (copy it from the system or compile it from source)
2. Sign it with the OHOS signing tool (user certificate)
3. Verify: ls -Z <binary> to confirm the SELinux context is correct
4. Verify: run it directly on the device to confirm it works
5. Package it into the image
```

## 6. Image build flow (built with HUE itself — bootstrap verification)

```
Step 1: choose "Build image" in the HUE panel
Step 2: choose the source
   ├── Collect from the device (copy the system tools + sign them)
   ├── Import from a tar (a signed tool package prepared by the user)
   └── Build from a Huefile (declarative)
Step 3: the HUE engine runs the build job (inside the HUE isolated environment)
   ├── Collect / import the tool binaries
   ├── Verify the signatures
   ├── Assemble the directory structure
   ├── Generate the sha256 manifest
   └── Package as an OCI tar
Step 4: register the image in the HUE repository
Step 5: test run (hue run <image> 'echo hello')
```

## 7. Sharing between instances

| Resource | How it is shared |
|---|---|
| Image (lower layer) | One copy shared by all jobs (read-only, zero-copy) |
| HOME | Private to each job |
| /tmp | Private to each job (physically isolated) |
| Overlay upper | Private to each job |
| Application sandbox | Blocked (not accessible) |

## 8. Tamper protection

| Layer | Mechanism |
|---|---|
| After deployment | chmod -R a-w (keeps pip/conan self-upgrades from polluting the image) |
| HUE run time | ~/.hue/ read-only enclave (ptrace rejects writes) |
| Integrity | sha256 check when the image is activated + hue verify |
| Redeployment | The image can be fetched again from the registry or from roots (reproducible) |
