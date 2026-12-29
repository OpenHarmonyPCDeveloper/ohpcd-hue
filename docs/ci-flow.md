# The complete flow for using HUE in continuous integration: target state and interface contract

[English](ci-flow.md) | [简体中文](ci-flow.zh-CN.md)

<!--
Versions checked (2026-12-30): ohpcd-hue 211aab6; ohpcd-runner e08e537; polaristerm ca81710 (including the change a716166 made to the download function);
ohpcd-artifacts 8fda841; ohpcd-ci 593fa51; ohpcd-kernel 3c0779f; the platform portal 91678fc1;
the records of the company's overall architecture repository of 2026-12-29. A "Basis" is written as "repository path:line",
where the line numbers are those of that version at the time of checking. A basis that comes from the company's overall
architecture repository is written only as "the decision records of the company's overall architecture repository" or a
phrase of that kind, without its file names and line numbers. The line numbers of documents refer to the Chinese editions.
The answers of the other product lines (2026-12-30, under task OPE-901 of this line) were all obtained by reading code;
nothing was run on a device. Where this document cites them it names the source and the commit.
This document is a design only and changes no program: nothing was built and nothing was run on a device.
-->

This document is a design from this product line. It describes what the complete flow should look like when HUE provides the "base common environment" in continuous integration (written CI below) and the Runner executes the jobs, and it defines the interface contract that the HUE side offers to the Runner and to PolarisTerm. **This is a design document: apart from the places marked "existing", none of the flows, operations, files and fields described here has been implemented**, and no program was changed for it. The current state (what exists, what is missing and what to develop first) is defined by the [current-state inventory and gap list](ci-gap.md); until that document is complete, the current-state facts are to be read from the bases cited here, and where the two disagree that document prevails. Every current-state fact carries its basis in the form "repository path:line"; what has not been verified is listed in section 8. The interface contract of section 4 (the environment description, the four operations and the layout of the store) was finalized on 2026-12-30 as contract version 1: after that, any change bumps the version number, by the rule at the start of section 4. Finalized does not mean implemented: none of the operations and fields of the contract has been implemented yet.

## 1. Scope and conventions

### 1.1 What this document covers

| Written here | Not written here |
|---|---|
| The complete flow of the target state: from trigger to cleanup, who is responsible for each step, through which interface, and how the data moves (section 3) | The current-state inventory, the gap list and the development schedule: see the [current-state inventory and gap list](ci-gap.md) |
| The interface contract that the HUE side offers to the Runner and to PolarisTerm: the environment description, the four operations and the versioning of the `hue-init` interface (section 4) | The internals of the runtime `hue-init`: see the [current architecture](architecture.md) and [how it works](how-it-works.md) |
| The seams between this line and the other product lines, with candidates and comparisons for each (section 5) | How the other product lines implement their side |
| Failures, retries and timeouts (section 6), security and credentials (section 7), what has not been verified (section 8) and the new items that need a decision (section 9) | Items already listed in section 8 of the [product description and requirements](requirements.md); only their numbers are given here |

### 1.2 Readers

- This line: the architect maintains this document; development implements the contract in section 4; testing designs cases from sections 3 and 6.
- Maintainers of ohpcd-runner: sections 3.2, 3.5 and 3.7, and the questions for the Runner in section 5.
- Maintainers of PolarisTerm: sections 3.3 and 3.4, and the questions for PolarisTerm in section 5.
- The continuous integration line and the artifacts line: sections 3.2 and 3.4, and their questions in section 5.
- The project manager and the boss: section 9.

### 1.3 Relation to the other documents

| Document | Relation to this document |
|---|---|
| [Product description and requirements](requirements.md) | This document cites its requirement numbers (REQ-16, REQ-25 and others), the boundaries of its section 5 and the items awaiting a decision in its section 8; this document changes no requirement |
| [Current architecture](architecture.md) | The current interface of `hue-init` (section 5), the parts that must stay compatible (section 5.5) and the candidate architectures (section 8). Sections 4.3 and 4.4 of this document build on it |
| [Fix plan](fix-plan.md) | The known defects of the runtime; those that matter to the CI flow are named in section 8 of this document |
| [How it works](how-it-works.md), [image specification](image-spec.md) | The path translation rules, the directory conventions for images and the platform constraints. This document cites them and does not rewrite them |
| [Current-state inventory and gap list](ci-gap.md) | The current-state facts are defined by it; it refers to the target state and the interface contract in this document |

### 1.4 Terms

| Term | Meaning in this document |
|---|---|
| Workstation | A machine that has registered with the control plane or with GitHub and can claim jobs. In this document it is a HarmonyOS computer with PolarisTerm installed |
| Job | One job of one run of a workflow, made up of steps; in the platform source it corresponds to one task of the control plane |
| Step | One `run` step of a job: a script handed to a shell |
| Runner | ohpcd-runner: the program that claims jobs on the workstation, executes the steps and reports the results. On a HarmonyOS computer it is a child process that PolarisTerm embeds and starts |
| Host application | The application that starts and manages the Runner. In this document it is PolarisTerm |
| Base common environment (environment for short) | A set of tools and libraries prepared in advance with fixed content, in which the steps of a job run. HUE provides it with an image |
| Environment description | A file that states which image the environment uses (a digest is mandatory) and how steps run in it. The fields are in section 4.1 |
| Image digest | The SHA-256 of the image content, written as `sha256:` followed by 64 hexadecimal characters |
| Deploy | The process of fetching the image named by the environment description to the workstation, checking it, unpacking it, removing write permission and leaving a record (the deploy operation of section 4.2) |
| Job directory | A directory private to one job, holding the home directory, the temporary directory and the working directory of the steps; it is deleted when the job ends |
| HUE engine | The logic responsible for deploying, running and cleaning. It is currently in the main process of PolarisTerm, in `src/main/hue.ts` (ohpcd-hue `docs/requirements.zh-CN.md:108`) |
| `hue-init` | The runtime in this repository: it traces a program and rewrites the paths it uses (ohpcd-hue `runtime/hue_init.c:3-13`) |
| Source | Where a job comes from. The Runner has two task sources: the control plane (written the platform source below) and GitHub (experimental); both share the executors and the isolation backends (ohpcd-runner `docs/architecture.zh-CN.md:13`, `docs/adr/007-github-task-source.md:15`) |

## 2. Goals and constraints

### 2.1 Goals

The boss's instruction of 2026-12-30 asks for HUE to provide a reproducible base common environment, the Runner to execute, and the two to be combined with GitHub Actions into one complete flow (the original words are in section 1 of the [current-state inventory and gap list](ci-gap.md)). Three goals follow from it, each with the way to check it. The goals in the table below are called "Goal 1, 2, 3", so that they are not confused with the gap numbers (G-01 to G-13) of the [current-state inventory and gap list](ci-gap.md):

| Goal | Meaning | How to check it (target state) |
|---|---|---|
| Goal 1 The environment is reproducible | The same environment description deploys directories with the same content on any qualifying workstation; running a job does not change it; the next deployment gives the same result | The deployment checks the image digest and computes the digest of the directory content (section 3.4); the record of every deployment is kept with the job (section 3.6); the image directory has its write permission removed |
| Goal 2 The Runner executes | Claiming jobs, fetching the source, executing steps, collecting results and cleaning are all existing responsibilities of the Runner; HUE only provides the environment and touches neither credentials, nor source, nor results | Steps are started by the Runner, and output is collected and masked by the Runner (sections 3.5 and 3.6); no credential enters HUE (section 7) |
| Goal 3 Combined with GitHub Actions | Workflows keep writing `runs-on` and steps as usual and only need to state which environment to use | The environment requirement is expressed with labels or capabilities (sections 3.2 and 3.3); the environment description lives in the repository and is reviewed with the code (section 3.1) |

### 2.2 Constraints

| No. | Constraint | Basis | Effect on the flow |
|---|---|---|---|
| C-1 | HUE is not a security boundary and provides no resource quotas: the environment runs with the permissions of the process that runs it; inside the environment the process table of the device is visible, and there are no CPU or memory quotas | ohpcd-hue `docs/requirements.zh-CN.md:344`; polaristerm `src/main/hue.ts:911-913` | The HUE environment cannot replace the Runner's isolation; jobs on a HarmonyOS workstation are still in degraded isolation (section 5.2.8) |
| C-2 | Paths are rewritten with ptrace: `hue-init` traces a program and its children and rewrites path arguments when a system call is entered; only absolute paths and the listed system calls are rewritten | ohpcd-hue `runtime/hue_init.c:3-13`; `docs/requirements.zh-CN.md:346-347` | Steps must be started through `hue-init` (section 3.5); `hue-init` needs ptrace, which conflicts with seal (section 5.2.1) |
| C-3 | Executables in the image must be signed: the system only runs binaries signed with a user certificate; the image must carry all the tools itself and cannot rely on the system's `/system/bin` | ohpcd-hue `docs/image-spec.zh-CN.md:9-10`; polaristerm `src/main/hue.ts:789-791`, `:739-741` | The `PATH` of a step must not contain `/system/bin` (section 3.5); programs downloaded by a job at run time cannot be run (ohpcd-runner `docs/known-limitations.zh-CN.md:53`) |
| C-4 | A HarmonyOS workstation is always in degraded isolation: HarmonyOS computers are always degraded and may not overstate; self-registered workstations are always degraded | The decision records of the company's overall architecture repository; ohpcd-runner `internal/config/defaults_ohos.go:12-16`; `docs/configuration.zh-CN.md:14` | In the platform source, only jobs of repositories whose minimum isolation level has been lowered to degraded can be dispatched to it (section 3.2) |
| C-5 | The Runner uses only native code | The decision records of the company's overall architecture repository (2026-12-03) | The Runner cannot embed an engine written in TypeScript; the engine is either a separate native program or is called through a local interface (section 5.2.4) |
| C-6 | Job steps are wrapped with seal by default: every job step started by the workspace backend first installs a seccomp filter, and four system calls including `ptrace` return `EPERM` | ohpcd-runner `internal/isolation/workspace.go:295`; `internal/seal/seal.go:53`; `cmd/ohpcd-runner/github_run.go:280-281`; `docs/architecture.zh-CN.md:165` | `hue-init` cannot run inside an ordinary job step; steps in the HUE environment need separate handling (section 5.2.1) |
| C-7 | The traced outer program must be a user-signed binary; executing a system binary under ptrace fails | polaristerm `src/main/hue.ts:739-741` | The program that `hue-init` starts (usually the shell in the image) must come from the image |
| C-8 | The two repositories reference artifacts by "version + SHA-256" | The decision records of the company's overall architecture repository (2026-12-20); ohpcd-hue `docs/requirements.zh-CN.md:359` | How the engine and the runtime reach the workstation follows the same practice (section 7.3) |
| C-9 | Short-lived credentials are issued per task and stop working as soon as the task leaves the workstation; the task credential lives only in the memory of the Runner and is not given to job steps | The decision records of the company's overall architecture repository (2026-12-09); ohpcd-runner `protocol/PROTOCOL.md:1210`, `:1236` | No long-lived credential is needed in, or may enter, the HUE environment (section 7.2) |
| C-10 | The embedded Runner can only run in a debuggable package | polaristerm `docs/build.zh-CN.md:113`, `:126` | Which package a computer that acts as a real-device runner must install is a question for PolarisTerm (section 5.2.7) |

### 2.3 Design principles derived from the constraints

1. HUE does one thing only: it provides an environment with fixed content. Claiming, fetching the source, credentials, logs, results and the cleanup rules all stay with the Runner (C-1, C-9, Goal 2).
2. The identity of an environment is a digest, not a name or a label. The environment description must carry the image digest; the deployment checks against the digest; the version and digest of the runtime are recorded in the deployment record as well (Goal 1).
3. The image directory is read-only, stored by content and shared across jobs; a job's own files all live in the job directory, which is deleted when the job ends (Goal 1).
4. The contract is independent of the form of the engine: operations are first defined as "a command line or a local interface, with JSON going in and out". Whether the engine is a separate program or stays in the main process of PolarisTerm does not affect sections 4.1 to 4.3 (C-5; section 4.4).
5. Where another product line has to change something, this document states the question and the candidates and does not choose for them (section 5).

## 3. The complete flow of the target state

The table below is the overview; each sub-section that follows gives the details under the same eight items. The "State" column separates what exists from what has to be built.

| Step | Responsible | Interface | State |
|---|---|---|---|
| 3.1 Trigger | GitHub (GitHub source); the code hosting platform, the ingress layer and the control plane (platform source) | GitHub events; webhooks | Existing; HUE takes no part |
| 3.2 The task reaches the workstation | The Runner; in the platform source also the control plane | Labels (GitHub source); claiming (platform source) | Existing; an expression for "this workstation can provide a HUE environment" has to be added |
| 3.3 Onboarding | PolarisTerm; the Runner | The arguments with which the host starts the Runner; `github register` or a registration ticket | Existing; telling the Runner where the HUE engine and `hue-init` are has to be added |
| 3.4 Deploying the environment | The HUE engine, called by the Runner | The deploy operation (section 4.2) | To be built |
| 3.5 Executing steps | The Runner; `hue-init` | The run operation, or the Runner starting `hue-init` directly | To be built |
| 3.6 Returning results | The Runner | The GitHub interfaces; the task-level interfaces of the control plane | Existing; the deployment record has to be added to the evidence |
| 3.7 Cleaning up | The Runner; the HUE engine | The clean operation; the existing cleanup rules of the Runner | The Runner's part exists; the clean operation has to be built |

### 3.1 Trigger

| Item | Content |
|---|---|
| Responsible | The trigger does not pass through the workstation. The GitHub source is triggered by GitHub itself; the platform source is a webhook that the code hosting platform pushes to the ingress layer (the decision records of the company's overall architecture repository, 2026-12-02) |
| Interface | GitHub source: the workflow's `on`, for a commit, a merge request or a schedule. Platform source: the webhook interface of the ingress layer |
| Input | A commit, a merge request or a point in time on a schedule |
| Output | One run waiting to be executed, and the jobs it contains |
| Credentials | This step has nothing to do with the workstation; HUE takes no part |
| Failure and retry | When a trigger does not reach a workstation there is nothing the workstation can do; detection and retry are the responsibility of GitHub or of the platform (section 6) |
| Cleanup | None |
| Reproducibility | The trigger contains nothing about the environment. The environment requirement is written in two places in the repository: the workflow selects the workstation with `runs-on` (section 3.2); the environment description file states the image and its digest, and is committed and reviewed with the code (section 4.1). Whenever the same commit is run again, the same environment description is used |

Where in the repository the environment description lives and how the workflow refers to it is not fixed in this document: it depends on where HUE is attached and on how the choice is declared (section 5.2.2), and both wait for the decision in section 8.15 of the requirements document and for the answer of the Runner line. The constraints known today are at the end of section 5.2.2. Wherever it lives, there is only one rule: the description file is in the repository, carries a digest and is reviewed with the code.

### 3.2 The task reaches the workstation

The jobs of the two sources reach the workstation by different routes, but after that they follow one execution path: both sources share the executors and the isolation backends (ohpcd-runner `docs/architecture.zh-CN.md:77`).

**GitHub source** (experimental: ohpcd-runner `docs/architecture.zh-CN.md:248`)

| Item | Content |
|---|---|
| Responsible | The Runner talks to GitHub directly and does not go through the control plane (ohpcd-runner `docs/architecture.zh-CN.md:250`) |
| Interface | Registration: `github register`, with the repository, the name, the labels and the registration token (ohpcd-runner `docs/architecture.zh-CN.md:256`; polaristerm `src/main/runner-github.ts:167-177`). Claiming: the Runner long-polls GitHub's message service (`docs/architecture.zh-CN.md:257`) |
| Input | A job request. GitHub has already expanded the workflow on the server side; the job message states the content of every step (`docs/architecture.zh-CN.md:259`) |
| Output | The Runner acknowledges receipt, records the job as running and rewrites the job message into the input of the `ci.actions` executor |
| How a HarmonyOS workstation is selected | By labels only. The labels the Runner registers are `self-hosted`, the system label, the architecture label and the user's labels (`internal/ghsource/register.go:123-139`). The system label of the HarmonyOS build is `HarmonyOS`, which GitHub treats as a custom label, not as `linux` (`:141-148`). So a workflow has to carry both `self-hosted` and this system label to select a HarmonyOS workstation; `runs-on: linux` does not select it. The user labels that PolarisTerm adds at registration default to `ohpcd` only (polaristerm `src/main/runner-github.ts:48`, `:117-119`). The workflow examples in this document uniformly write `runs-on: [self-hosted, harmonyos]`, as the continuous integration line answered (ohpcd-ci `593fa51`): on the GitHub source `self-hosted` is required to select a self-hosted runner, which is a rule of GitHub that the line did not verify on GitHub. Whether the lower-case `harmonyos` selects the workstation registered as `HarmonyOS` depends on whether GitHub matches labels without regard to case; this line has not verified that either (section 8) |
| How the isolation level is determined | GitHub does not distinguish isolation levels; dispatching goes by labels only. The level is self-assessed by the Runner at start-up: the HarmonyOS build declares `degraded` by default (`internal/config/defaults_ohos.go:12-16`). In the GitHub source this level is only the Runner's own declaration; no control plane checks against it |
| Credentials | The registration token is used once, at registration; afterwards the Runner uses a key it generated itself to talk to GitHub. The long-lived private key of the registration is kept in the state directory and in the memory of the Runner (`docs/architecture.zh-CN.md:160`; `cmd/ohpcd-runner/github_run.go:200`). The job token is issued by GitHub for each job, and only a step whose workflow uses it receives it (`docs/architecture.zh-CN.md:161`). Neither the HUE engine nor `hue-init` touches any of these |
| Failure and retry | Acknowledging and renewing the lease of a job request is handled by the Runner's existing logic. HUE takes part from the deployment on; failures are in section 6 |
| Cleanup | Claiming a job produces nothing to clean up |
| Reproducibility | The content of every step is fixed in the job message; the environment is fixed by the environment description in the repository (section 3.1). Labels only decide on which workstation a job runs, not what the environment contains |

**Platform source**

| Item | Content |
|---|---|
| Responsible | The code hosting platform, the ingress layer (webhooks), the control plane (which compiles the workflow into jobs, each job being one task) and the claiming by the workstation (the decision records of the company's overall architecture repository, 2026-12-02; ohpcd-runner `protocol/PROTOCOL.md:268`) |
| Interface | The control plane is the Actions server's half; the Runner claims by long polling (ohpcd-runner `docs/architecture.zh-CN.md:84`; `pkg/protocol/client.go:353-361`) |
| Input | The claim request carries the capabilities of the workstation, its isolation level and its free slots (`protocol/PROTOCOL.md:104`) |
| Output | One `ci.actions` task and the task credential |
| How a HarmonyOS workstation is selected | The control plane does the matching; the Runner does no local filtering (`docs/architecture.zh-CN.md:111`). The matching rule is: the task types registered by the workstation include `ci.actions`, the capabilities required by the task are a subset of the workstation's capabilities, the isolation level suffices, the backoff has expired, the deadline has not passed, the group of the workstation can use the task's repository, and priority (`protocol/PROTOCOL.md:124`). The capability requirement is converted from `runs-on`, and the protocol only describes the conversion of `ubuntu-*`, `macos-*` and `windows-*` (`:315`). The conversion of the other labels lives in the control plane (the answer of the continuous integration line, ohpcd-ci `internal/control/runs/workflow.go:1144-1163`): `self-hosted` produces no capability; every other label becomes a capability requirement after being changed to lower case, and the system labels of hosted runners are converted separately. The HarmonyOS build declares the capability `harmonyos` by default (ohpcd-runner `internal/config/defaults_ohos.go:11-16`), so `runs-on: [self-hosted, harmonyos]` selects it on the platform source, the same form as on the GitHub source |
| How the isolation level is determined | The isolation requirement of a task is the minimum isolation level set for the repository, `strong` by default (`protocol/PROTOCOL.md:268`). A HarmonyOS workstation declares `degraded`, and a `degraded` workstation only claims `degraded` tasks (`:124`), so by default it claims nothing. To let it claim, the repository owner or a platform administrator has to lower the repository's minimum isolation level (`docs/known-limitations.zh-CN.md:10-13`). There is another rule: a task whose isolation requirement is below `strong` and that belongs to a repository is dispatched only to a workstation whose registrant is the repository owner, or to a public machine operated by the platform (`protocol/PROTOCOL.md:124`; the decision records of the company's overall architecture repository). Runs that need manual approval (merge requests from forks, people without write access) always require `strong` and cannot reach a degraded workstation (`docs/known-limitations.zh-CN.md:12`) |
| Credentials | The claim response carries the task credential, which lives only in the memory of the Runner (`protocol/PROTOCOL.md:1172`, `:1236`). HUE does not touch it |
| Failure and retry | When no workstation matches, the task waits until its deadline and the control plane handles it. HUE takes part from the deployment on; failures are in section 6 |
| Cleanup | Claiming produces nothing to clean up |
| Reproducibility | The same as the GitHub source |

### 3.3 polaristerm as a real-device runner

| Item | Content |
|---|---|
| Responsible | PolarisTerm embeds the Runner and starts, stops and registers it (polaristerm `src/main/runner-host.ts:493`, `:980`, `:1033`, `:1420`; `deps/runner.json:4`, `:9`; `tools/embed-runner.js:3`) |
| Interface | Existing: PolarisTerm starts the Runner with command-line arguments (`buildArgs`, `src/main/runner-host.ts:980`); the GitHub source uses `github register` (`src/main/runner-github.ts:167-177`). One addition in the target state: the host tells the Runner how to call the HUE engine (the command line or the local interface of section 4.2) and the path and SHA-256 of `hue-init`. No such argument or environment variable exists today: when the main process of PolarisTerm starts the Runner it builds the environment from scratch, with only `PATH`, `HOME` and `LANG`, and passes on no variable of the `OHPCD_RUNNER_*` kind (the answer of the PolarisTerm line, ca81710 `src/main/runner-host.ts:340-343`). How it tells it depends on the host integration specification, which has not been written yet (a work direction in the company's overall architecture repository) |
| Input | The user's settings in PolarisTerm: whether to run the Runner on this computer, which repository to register with and which extra labels to add |
| Output | A running Runner process; its working directory is `ohpcd-jobs/` in the user's home directory (polaristerm `src/main/runner-policy.ts:157`; `src/main/runner-workdir.ts:26-32`) |
| Credentials | PolarisTerm writes the registration token into a file and hands it to `--token-file` of `github register` (polaristerm `src/main/runner-github.ts:173`); afterwards the Runner keeps its own key. HUE takes no part |
| Failure and retry | Start-up failures and registration failures are reported by the Runner workbench of PolarisTerm (how many times it retries was not checked for this document). When the package is not debuggable, the system does not allow the embedded Runner to run (polaristerm `docs/build.zh-CN.md:113`, `:126`); this has to be avoided when installing packages, see section 5.2.7 |
| Cleanup | When the Runner stops it claims no new jobs; a job that is running is handled by the Runner's existing rules |
| Reproducibility | Which environment a workstation provides is decided by the labels (GitHub source) or capabilities (platform source) it registers and by what has been deployed on it. In the target state, only a workstation where the HUE engine is available registers a label or capability meaning "can provide a HUE environment"; its name is decided on the Runner side (section 5.1). The content of the environment is still decided by the environment description alone |

The lifecycle (target state) is the same as today, with one added constraint: while the Runner runs, the HUE engine and `hue-init` must be available at all times. The Runner is a child process started by PolarisTerm and stops when PolarisTerm quits, so in practice this constraint always holds; what has to be avoided is a Runner that runs while the engine is disabled or being updated.

Two additions in the target state:

1. When the HUE engine is available, PolarisTerm has the Runner register one more label (GitHub source) or capability (platform source), and workflows use it to select a workstation that can provide a HUE environment. The `HarmonyOS` label alone is not enough: it says that the workstation is a HarmonyOS computer, not that the HUE engine is available on it.
2. PolarisTerm hands the Runner the way to call the engine and the location of `hue-init`. Today PolarisTerm extracts `hue-init` at application start-up into `.hue-bin/` in the user's home directory (ohpcd-hue `docs/architecture.zh-CN.md:214-215`); before the Runner starts it, it checks that its SHA-256 matches the one PolarisTerm handed it (A of section 5.2.1). This check cannot rely on the extraction step of PolarisTerm: that step only compares the size and the MD5 of the file in the package with the already extracted file (the answer of the PolarisTerm line, ca81710 `src/main/hue.ts:1461-1466`) and does not check against the registered SHA-256. Until PolarisTerm hands the SHA-256 to the Runner, all the Runner can do is check that `hue-init` matches `runtime.sha256` in the deployment record (section 4.2): that detects a `hue-init` changed after the deployment, not a wrong file picked up at the first deployment.

### 3.4 HUE deploys the base common environment

| Item | Content |
|---|---|
| Responsible | The HUE engine. The Runner calls the deploy operation once per job, before the first step of the job |
| Interface | The deploy operation (section 4.2): the input is the environment description, the output is a deployment record |
| Input | The environment description in the repository: the source, reference and digest of the image, and optionally the platform, shell, environment variables and runtime version (section 4.1) |
| Output | The deployment record: the environment id, the image digest, the digest of the image directory content, the path of the image directory, the version and SHA-256 of the runtime, the shell and the environment variables. The Runner hands it to the steps that follow (section 3.5) and attaches it to the result of the job (section 3.6) |
| Credentials | When the image comes from a public source, the deployment needs no credential at all, and the environment description does not allow one. How a credential would be passed when an image source needs authentication is in section 7.2; this line recommends that the base common environment use only sources that need no authentication |
| Failure and retry | Each failure has its own exit code (section 4.2). Only "cannot fetch the image" and "not enough space" can be retried; the number of attempts and what to clean up before a retry are in section 6. The other failures are not retried; the job fails and states the reason |
| Cleanup | Deploying creates no job directory. Temporary download files are deleted by the engine when the deployment succeeds or fails; a directory that was half unpacked is deleted on failure |
| Reproducibility | See the end of this sub-section |

**What the environment description contains.** The source and the digest of the image are mandatory; everything else is optional. The full table of fields is in section 4.1. An image reference must carry a digest: this is where "reproducible" starts in the whole flow. A tag or a name can be pointed at different content later; a digest cannot.

**Where the image comes from and how it is checked.** The engine currently knows four sources: pulling from an image registry, pulling from the general artifact repository, downloading from a URL and importing from a local archive (polaristerm `src/main/hue.ts:480-558`, `:387-451`, `:456-469`, `:562-623`). The checking rule of the target state is the same for all four:

1. The fetched content is first written to a temporary file, its SHA-256 is computed and compared with the digest in the environment description; on a mismatch the temporary file is deleted and the deployment fails with "digest mismatch".
2. When pulling from an image registry, each blob is additionally checked against the digest in the manifest, and the manifest chosen from a manifest list and the config blob are checked against their digests as well (the existing practice, polaristerm `src/main/hue.ts:536-543`, `:378`, `:510-514`, `:521-526`).
3. After unpacking, the digest of the image directory content is computed and written into the deployment record; when a record already exists it is compared with the record, and on a difference the deployment fails with "verification failed".
4. Whether the executables in the image are signed is not checked by the engine: the system checks it when it runs them, and unsigned ones cannot run (ohpcd-runner `docs/known-limitations.zh-CN.md:53`). So trust comes from the digest: when the digest matches, the image is taken to be the same as when it was made and signed.

**Where the two digests come from.** The image digest is given by whoever publishes the image: every version entry in the general artifact repository must carry `sha256`, for the `runtime`, `tool` and `image` categories alike (the answer of the artifacts line, ohpcd-artifacts `8fda841`, `internal/schemas/manifest.schema.json:88-93`), and it is the digest of the archive file; the digest of a manifest in an image registry is given by the registry. The current image metadata of PolarisTerm has no digest of the root file system; `layers` records only the digests of the layer archives, recorded when pulling and importing and empty for builds (ca81710 `src/main/hue.ts:33-44`, `:554`, `:619`). So an image that has already been imported or built in PolarisTerm has no digest to write into an environment description and has to be fetched again through one of the four sources. Nobody publishes the digest of the directory content in advance: the engine computes it after unpacking, by the algorithm of section 4.2.1, records it at the first deployment, and every later deployment of the same description on any workstation has to compute the same value; that is the check for "same content".

Which source the base common environment uses is not decided by this line on behalf of the artifacts line (section 5.2.5). The artifacts line makes no images and keeps no signing certificates, and the general artifact repository currently has no entries of category `image` (the answer of the artifacts line, section 5.2.5). Who makes the image and how it is signed is the matter of section 8.18 of the requirements document. Whichever it is, the digest written in the environment description is what is checked against.

**What the deploy step does.** In order:

1. Check the environment description: all fields present, values valid, unknown fields rejected (section 4.1). The environment id is computed from the content of the description file, so the same description yields the same id on any workstation.
2. When a deployment record with this id already exists, and both the image directory and `hue-init` match the record, the image is not fetched again; the record is returned directly and marked "reused". This is the idempotency of deployment: the same environment is deployed once on a workstation, and later jobs reuse it.
3. Fetch the image and check it (steps 1 and 2 above). A verified archive is stored by content in the store; identical content is stored once.
4. Unpack into the image directory. Image directories are distinguished by image digest, not by name or tag; when different environment descriptions refer to the same image they share one directory.
5. Compute the digest of the directory content (step 3 above).
6. Remove the write permission of the image directory. The image specification requires removing write permission after deployment (ohpcd-hue `docs/image-spec.zh-CN.md:147`); PolarisTerm's current import has no such step (`docs/requirements.zh-CN.md:142`). Without it, writes to certain paths in the image change the image shared by all jobs directly (`docs/requirements.zh-CN.md:391`), and "reproducible" does not hold.
7. Write the deployment record and output its content to the caller.

Each job's own directory is not created in this step: it is the Runner's task directory, which the Runner prepares when the job starts (section 3.5).

**What "reproducible" means here.** Three things:

- Same content: the same environment description deploys image directories with the same content on any qualifying workstation. The check is to compare the digest of the image directory content (the query operation of section 4.2 can recompute it).
- Unchanged by running: the steps of a job do not change the image directory while they run. The check is that write permission is removed after deployment (writes fail with `EACCES`) and that everything a job writes lands in the job directory; when needed the query operation recomputes the digest.
- Same next time: the next deployment with the same environment description yields a record identical to the previous one. The check is that the deployment record is kept with the job, so that anyone can deploy and run again with the digests in the record.

What it does not guarantee: the parts of the workstation outside HUE (the system version, the version of `hue-init`, other files on the device) are not part of the environment description. The version and digest of the runtime are recorded in the deployment record, and the environment description can require a specific version (the `runtime` field of section 4.1); the system version is decided by the workstation, and this line has no way to constrain it.

### 3.5 The runner executes the steps

| Item | Content |
|---|---|
| Responsible | The Runner executes the step; `hue-init` traces the processes of the step; the HUE engine only provides the information about the environment before the step starts |
| Interface | Two ways, the Runner picks one. Way one: call the run operation (section 4.2) and the engine starts `hue-init`. Way two: the Runner starts `hue-init` directly from the deployment record, with the command line `hue-init <shell> <arguments…>` (ohpcd-hue `runtime/hue_init.c:13`). This line recommends way two, for the reasons given after the table |
| Input | The deployment record; the step script written by the Runner (ohpcd-runner `internal/executor/ciactions.go:84`) |
| Output | The standard output, standard error and exit code of the step, all collected by the Runner |
| Credentials | The credentials a step needs are put into the environment variables of that step by the Runner directly (ohpcd-runner `docs/architecture.zh-CN.md:88`); they do not pass through the HUE engine and are not written into the deployment record or the environment description |
| Failure and retry | The exit code is that of `hue-init`: the exit code of the traced program; 128 plus the signal number when it is killed by a signal; 126 when tracing cannot start; 127 when the command cannot be run (ohpcd-hue `runtime/hue_init.c:367-377`, `:402-411`). A failed step is not retried automatically (section 6) |
| Cleanup | `hue-init` sets `PTRACE_O_EXITKILL`: when it exits, the traced processes end with it (ohpcd-hue `runtime/hue_init.c:383-390`). When the Runner times out or cancels, it ends the whole process group, and `hue-init` is in it |
| Reproducibility | The files a step sees all come from the image directory and the job directory; `PATH` contains only the tools in the image plus `/bin` and `/usr/bin`. The environment variables are set according to the table below, the same way every time |

**How a step runs in the HUE environment.** The Runner writes each `run` step to a script file and hands it to a shell (ohpcd-runner `docs/job-runtime.zh-CN.md:72`). In the HUE environment this command line becomes `hue-init /bin/sh -e <script>`: `hue-init` starts, and when `execvp` runs `/bin/sh` the path is translated into the image (ohpcd-hue `docs/how-it-works.zh-CN.md:95`), so what actually runs is the signed shell in the image. When the shell reads the script file, the script is in the Runner's task directory, its path starts with the real home directory on the device and is not translated (`docs/how-it-works.zh-CN.md:91`), so it can be read.

When the image has `bash`, the default `bash -e {0}` works as well; when it does not, the step has to say `shell: sh` (ohpcd-runner `docs/deployment.zh-CN.md:241`).

The environment variables of the step are set according to the table below. The first four on the left are read by `hue-init` (ohpcd-hue `docs/how-it-works.zh-CN.md:117-121`); the others are for the step.

| Variable | Value | Note |
|---|---|---|
| `HUE_IMAGE_ROOT` | The image directory from the deployment record | |
| `HUE_JOB_HOME` | `.home` under the job directory | The Runner already puts the home directory of the job there (ohpcd-runner `docs/job-runtime.zh-CN.md:15`) |
| `HUE_JOB_TMP` | `tmp` under the job directory | The same directory as the temporary directory the Runner gives the job |
| `HUE_HOME_REAL` | The real home directory on the device | The same as what PolarisTerm does today (polaristerm `src/main/hue.ts:785`). Paths that start with it are not translated except for `usr/local` and `.hue` (ohpcd-hue `docs/how-it-works.zh-CN.md:89-91`); the job can see the home directory, which is one consequence of C-1 |
| `HOME` | `.home` under the job directory | |
| `TMPDIR` | `tmp` under the job directory | |
| `PATH` | The `PATH` declared by the image followed by `/bin:/usr/bin`; without `/system/bin` | The same as what PolarisTerm does today (polaristerm `src/main/hue.ts:789-793`). The default `PATH` of the HarmonyOS build of the Runner contains `/system/bin` (ohpcd-runner `internal/config/defaults_ohos.go:16`); for a step in the HUE environment it is replaced with the value in this row |
| Environment variables from the image configuration and from `env` of the description | The variables declared in the image configuration, then the variables in `env` of the environment description; for the same name the description wins | Neither may override the variables in the other rows of this table (section 4.1). The complete merged result is recorded in `env` of the deployment record |
| `HUE_TRACE_DEBUG` | Not set | When it is on, every rewritten path prints a line on standard error, which floods the log (polaristerm `src/main/hue.ts:786-788`) |

The party that starts the step creates four sub-directories in the job directory: `.home`, `tmp`, the working directory and `.home/.hue-upper` (the upper directory of `hue-init`, ohpcd-hue `docs/how-it-works.zh-CN.md:84`). In way two the Runner creates them; in way one the engine does.

Two limitations have to be written into the instructions for workflows:

- A hard-coded absolute path in a step that does not start with the real home directory and is not in the whitelist of system directories is translated into the image directory (ohpcd-hue `docs/how-it-works.zh-CN.md:97`); when it does not exist in the image the file is not found. Use the variables the Runner provides for the working directory and the locations of output files; do not hard-code paths.
- Programs a step downloads at run time cannot be run: they are not signed (C-3). Every tool that is needed has to be in the image.

**How the conflict between seal and ptrace is resolved.** `hue-init` works through ptrace, while the system call filter that the workspace backend installs for every job step makes `ptrace` return `EPERM` (C-6). In the target state, steps in the HUE environment are not wrapped with seal. This is where this document relaxes an existing protection of the Runner, so three points are stated:

1. This affects only steps in the HUE environment; jobs on the same workstation that do not go through HUE keep having their steps wrapped with seal.
2. The Runner's own memory has a separate protection: `run` and `github run` make themselves non-dumpable when they start on Linux, so other processes of the same user (including job processes) cannot read their memory through `ptrace` or `/proc/<pid>/mem` (ohpcd-runner `docs/architecture.zh-CN.md:166`; `cmd/ohpcd-runner/github_run.go:200-221`; `cmd/ohpcd-runner/main.go:467-474`). The basis of this protection is the code and the documentation; it has not been verified on a HarmonyOS device (section 8). When the embedded Runner is available, the main process of PolarisTerm makes itself non-dumpable as well (the answer of the PolarisTerm line, ca81710 `src/main/runner-host.ts:585`, calling `src/main/runner-keystore.ts:192`); whether that takes effect on a HarmonyOS device has not been verified either (section 8).
3. There are several ways to restore, for job processes, the protection that the four system calls blocked by seal provide; their scope of change and risks are in section 5.2.1, and which one to choose awaits a decision (section 9).

**Why way two is recommended.** When the Runner starts `hue-init` directly, the output of the step goes straight to the Runner's collection and masking (ohpcd-runner `internal/isolation/types.go:536-538`) and does not pass through the engine; timeouts and cancellation are handled by the Runner's existing mechanisms; credentials go from the Runner directly into the environment variables of the step, and the engine is not on the data path of credentials. In way one all of these pass through the engine, which then has to implement output forwarding, ending the process group and recording the result. Under both ways the environment the step sees must be the same, set according to the table above.

### 3.6 Returning results

| Item | Content |
|---|---|
| Responsible | The Runner |
| Interface | GitHub source: the state on GitHub is updated when each step starts and ends, logs are uploaded in 2 MiB blocks, and the conclusion and the outputs of the job are reported when the job ends (ohpcd-runner `docs/architecture.zh-CN.md:261`). Platform source: the task-level interfaces of the control plane (progress, logs, results) |
| Input | The exit code and output of each step; the conclusion of the job; the result files in the job directory |
| Output | The job status and logs on GitHub or in the control plane, and the uploaded files |
| Credentials | Reporting uses the credentials the Runner keeps itself or the task credential; they do not pass through HUE |
| Failure and retry | A failed report is handled by the Runner's existing rules (the number of retries was not checked for this document) |
| Cleanup | After the upload the job directory is cleaned up as in section 3.7 |
| Reproducibility | When the job starts, the Runner writes the deployment record into the log and the evidence of the job: the environment id, the image digest, the digest of the image directory content, and the version and SHA-256 of the runtime (new in the target state). In the platform source the isolation evidence of the Runner enters the audit chain with the last progress report (`internal/isolation/types.go:596`), and the deployment record goes into that evidence; the GitHub source has no equivalent place, so it goes into the first part of the job log. With this, whoever sees a result knows which environment the job used and can run again with the same description |

Three kinds of result:

- Exit code: the exit code of a step is the exit code of `hue-init` (section 3.5), and the Runner decides from it whether the step succeeded or failed.
- Logs: the standard output and standard error of a step are collected by the Runner and masked before they enter the Runner's log (ohpcd-runner `docs/architecture.zh-CN.md:130`). The GitHub source has no live logs; a block is uploaded when it is full or when the step ends (`docs/known-limitations.zh-CN.md:65`). HUE is not on the path of the logs (way two).
- Test result files and build artifacts: the job writes them into the job directory, and the Runner's existing artifact upload handles them. Whether the GitHub source can upload artifacts was not found by this line (section 8).

### 3.7 Cleaning up the environment

| Item | Content |
|---|---|
| Responsible | The Runner cleans up the job directory; the HUE engine is only responsible for cleaning the image cache, and does not do so when a job ends |
| Interface | The existing cleanup rules of the Runner; the clean operation (section 4.2) is called by the host only when the image cache is to be cleaned |
| Input | The job directory; the scope of deployments or cache to clean |
| Output | The result of the deletion: what was removed and what is still there |
| Credentials | No credential passes through HUE, so there is nothing to clean up. The task credential is cleared when the task ends and stops working as soon as the task leaves the workstation (ohpcd-runner `protocol/PROTOCOL.md:1210`, `:1236`) |
| Failure and retry | See "Aligning with the Runner's cleanup rule" below |
| Cleanup | The job directory is deleted when the task ends, whatever the outcome; the image directory is kept for later jobs to reuse |
| Reproducibility | Cleaning does not affect reproducibility: the image directory is read-only and shared across jobs; the job directory is new every time |

**The job directory.** In the target state all HUE directories of a job are inside the Runner's task directory (the environment variable table of section 3.5). The Runner's existing cleanup rule then applies as it is, and no separate rule is needed for HUE.

**Aligning with the Runner's cleanup rule.** The Runner's existing rule is: after a task ends, first end the leftover processes, then delete the task directory; when it cannot be deleted, first restore the directory's permissions and delete again, with a few quick retries (about 7 seconds in total); when it still cannot be deleted, report the result as usual, the workstation enters "cleanup incomplete", claims no new tasks and cleans again after an interval (30 seconds by default); a directory that still cannot be deleted after 3 more rounds is renamed and moved aside, and the workstation resumes claiming (ohpcd-runner `protocol/PROTOCOL.md:1296-1302`; `internal/isolation/workspace.go:375-377`). Attaching HUE does not change this rule. Two points need confirmation from the Runner side (section 5.1):

- When leftover processes are ended, the processes traced by `hue-init` have already ended when `hue-init` exited (section 3.5); child processes that were not traced (those produced by `vfork` and `posix_spawn`, fix plan section 3.8) are handled by the existing two-layer cleanup, and whether these two layers find them has not been verified.
- The GitHub source currently deletes only once and only logs a warning when that fails (ohpcd-runner `docs/job-runtime.zh-CN.md:16`). Steps in the HUE environment also leave files in the task directory; whether the GitHub source should adopt the same "stop claiming when it cannot be cleaned" rule is decided on the Runner side.

**The image cache.** The image directory is not cleaned up when a job ends. When space is needed, the host calls the clean operation, which deletes the images and archives no longer referenced by any deployment record; PolarisTerm already has a function that reclaims layers that are no longer used (polaristerm `src/main/hue.ts:1340-1360`), and the clean operation of the target state is merged with it into one entry point. Before an image directory is deleted its write permission is restored first; otherwise it cannot be deleted.

## 4. The interface contract on the HUE side

This section is for the Runner and PolarisTerm to implement against. Four things first:

- The contract is defined in terms of operations: each operation has a name, inputs, outputs, exit codes and the result of repeated execution. There are two calling forms: a command line, or requests and responses on a local interface. Under both forms the JSON objects going in and out are the same. Which one is official depends on the form of the engine (section 4.4).
- This document writes `hue` for the command-line form of the engine. Neither this name nor the sub-commands written below exist today: `hue-init` has no sub-commands (ohpcd-hue `docs/architecture.zh-CN.md:25`), and the engine logic is only in the main process of PolarisTerm, offered through `ipcMain.handle` to its own user interface only (polaristerm `src/main/hue.ts:1518-1597`).
- The storage location is a parameter of the engine (`--store` below); the contract does not fix its concrete path on the device. PolarisTerm passes its own HUE data directory (today `hue/` under the application data directory, polaristerm `src/main/index.ts:1577`); another caller may pass another directory.
- The version and the finalization of the contract: section 4.1 (the environment description), section 4.2 (the four operations, the exit codes and the layout of the store) and the comparison table of section 4.2.1 together are contract version 1, finalized on 2026-12-30. After the finalization, any change to a rule in these places—adding, removing or renaming a field, changing a value rule, adding an exit code or changing what one means, changing the layout of the store—first bumps the version number of the contract and is written into the change log together with what changed and how existing callers have to adapt; a correction that only rewords something and does not change its meaning does not bump the version. The `schema` values in the environment description and in the deployment record (`hue.env/1`, `hue.deployment/1`) are the versions of the data formats, and today they are both 1, like the contract version: when a change makes old data unacceptable (for example a field is removed or renamed), the number in `schema` is increased by one and the old value is rejected; when only an optional field is added, the number stays, old data is accepted as before, and a reader of deployment records does not fail because a record contains a field it does not know. Three places are outside this finalization: the details of the algorithm for the digest of the image directory content in section 4.2.1 (the ordering, the permission bits, how symbolic links are written, and the test vectors; to be done under item 2 of section 8.7 of the current architecture), the versioning of the `hue-init` interface in section 4.3 (still a draft), and the parts listed in section 4.4 that wait for section 8.1 of the requirements document.

### 4.1 The environment description

The environment description is a JSON object in UTF-8. The table of fields comes first; an example follows.

| Field | Mandatory | Value rule | Meaning |
|---|---|---|---|
| `schema` | Yes | Always `hue.env/1` | The format version of the environment description. Unknown values are rejected |
| `name` | No | 1 to 64 characters | A name for people; it takes no part in the environment id and is not a key for looking up a deployment |
| `image` | Yes | An object | Which image to use |
| `image.source` | Yes | One of `registry`, `artifact`, `url`, `file` | Where the image comes from: an image registry, the general artifact repository, a URL or a local archive |
| `image.reference` | Yes | A string whose form depends on the source | `registry`: an image reference without a digest, which may carry a registry prefix and a tag; `artifact`: `name@version`, the package name and version number in the artifact manifest; `url`: an `https` address that carries no account or password; `file`: the absolute path of an archive on the workstation. A form that does not match the source, or a `registry` reference that contains a digest, is rejected with exit code 1 |
| `image.digest` | Yes | `sha256:` followed by 64 lowercase hexadecimal characters | The digest of the image content, the basis checked at deployment. For `artifact`, `url` and `file` write the digest of the archive file; for `artifact` the digest must also equal the `sha256` of the entry in the artifact manifest—when the entry has no `sha256` or a different one, nothing is downloaded and the deployment ends with exit code 3. For `registry` write the digest of the manifest the reference resolves to: when the reference points at a manifest list, write the digest of the manifest list, and the platform manifest chosen from it is checked against the digest written in the list (the existing practice, section 3.4) |
| `image.format` | No | One of `docker-archive`, `oci-layout`, `rootfs`; by default the engine decides | The format of the archive, the same as the current import (ohpcd-hue `docs/requirements.zh-CN.md:111`). It is meaningful only for the `artifact`, `url` and `file` sources; for `registry` it is rejected with exit code 1 |
| `platform` | No | An object with two strings, `os` and `arch`, both required | The platform the image is for. When present, the deployment ends with exit code 1 if the workstation's platform does not match (counted as the environment description not fitting this workstation). On a HarmonyOS computer it is `harmonyos` and `arm64`. When a `registry` reference points at a manifest list, the platform selects the manifest |
| `shell` | No | An absolute path; by default `/bin/sh` | The shell started when a step is run. It must be a file in the image directory, otherwise the deployment ends with exit code 1. The engine does not read `hue_meta` of the artifact manifest entry: which shell the environment uses and which environment variables it carries are decided only by the environment description and the image's own configuration (the comparison table in section 4.2.1) |
| `env` | No | An array of strings, each of the form `NAME=value`; `NAME` contains no `=`, and each name appears once | Environment variables added when a step is run; they override variables of the same name in the image configuration. No credential may be placed here; anyone who can read the environment description can see these values. The variables of the table in section 3.5 (`HUE_*`, `HOME`, `TMPDIR`, `PATH`) may not be set: the deployment record decides them, and setting one is rejected with exit code 1 |
| `runtime` | No | An object with both `version` and `sha256`: `version` is a string and `sha256` is `sha256:` followed by 64 lowercase hexadecimal characters | The required version of `hue-init`. When present, the deployment ends with exit code 6 if the `hue-init` on the workstation does not match either one (section 6) |

Rules:

1. Unknown fields are always rejected, never ignored. A misspelled field that is ignored would silently skip a check.
2. `image.digest` is mandatory. An image reference without a digest, or one with a tag only, is rejected.
3. No credential may appear in the environment description: there is no field for one, and the values of `env` are written into the deployment record as they are.
4. The environment id is the SHA-256 of all the bytes of the description file (written as `sha256:` followed by 64 hexadecimal characters). The same description yields the same id on any workstation; changing any byte, including whitespace, changes the id.
5. The whole file is one JSON object, UTF-8 encoded, without a byte order mark. A key that appears twice in one object, content after the object, a file that cannot be read, or a file that is not valid JSON is rejected with exit code 1, and `error.message` states the reason.
6. When something is wrong with the environment description, the deploy operation always ends with exit code 1 and names the field in `error.message`; the query operation does the same when it is given `--desc`. When the description itself is valid but does not fit this workstation or the image (the platform does not match, the image does not contain the shell written), the exit code is also 1; when it does not fit the artifact manifest (the entry has no digest, or a different one), the exit code is 3; when the `hue-init` on the workstation does not fit it, the exit code is 6.

```json
{
  "schema": "hue.env/1",
  "name": "ohos-build-base",
  "image": {
    "source": "artifact",
    "reference": "ohos-build-base@1.2.0",
    "digest": "sha256:<64 hexadecimal characters>"
  },
  "platform": { "os": "harmonyos", "arch": "arm64" },
  "shell": "/bin/sh",
  "env": ["LANG=C.UTF-8"],
  "runtime": { "version": "0.1.0", "sha256": "sha256:<64 hexadecimal characters>" }
}
```

How the environment description reaches the Runner—written in the workflow file, in the repository settings, or carried as one more item in the task payload—is not fixed and waits for the decision in section 8.15 of the requirements document and for the answer of the Runner line; the constraints known today are in the seam analysis (the end of section 5.2.2).

### 4.2 Operations

Four operations: deploy, query, run and clean. The command-line form is given in each sub-section; the form on a local interface is the same arguments written as a JSON object and is not repeated here.

**Common conventions.**

- The store of the engine (`--store`) has four directories: `blobs/` holds verified archives, distinguished by content; `roots/` holds unpacked image directories, distinguished by image digest, with write permission removed; `deployments/` holds the deployment records, one file per environment, named after the environment id; `transfer/` holds temporary files during download. Three of the names, `blobs/`, `roots/` and `transfer/`, follow the current layout of PolarisTerm (ohpcd-hue `docs/requirements.zh-CN.md:109`); `deployments/` is new. When the directory of the store does not exist, the deploy operation creates it, the query operation treats it as having no such deployment, and the clean operation treats it as having nothing to delete.
- Deploy and clean are write operations: they take a mutual-exclusion lock at the root of the store (the lock file `lock`) when they start and release it when they end; only one write operation runs at a time and a later one waits for the earlier one to finish. The lock is a file lock provided by the system and is released automatically when the process holding it exits; it is not judged by whether the lock file exists. Query and run do not take this lock; the in-use mark that the run operation leaves for a deployment is a separate thing (section 4.2.4).
- The deploy, query and run operations all take `--hue-init <path>` to name where `hue-init` is on the workstation. The engine computes the SHA-256 of that file every time and compares it with the deployment record (and with `runtime` of the environment description); the deploy operation additionally obtains the version with `hue-init --version` (section 4.3). That way of querying is implemented (ohpcd-hue `runtime/hue_init.c:357-361`) and is the other usage within interface version 1. The path is obtained by the caller from the host (section 3.3).
- When the file of a deployment record cannot be read or its content is not valid, it is treated as if there were no such deployment: the deploy operation deploys again and rewrites the record, the query operation ends with exit code 4, and the clean operation treats it as absent.
- Every operation writes exactly one JSON object to standard output, on success and on failure alike. Diagnostics go to standard error, not to standard output. The run operation is the exception: when the engine fails before starting `hue-init`, it writes one JSON object with `error` to standard output; after start-up, standard output and standard error are the program's output and the engine writes nothing more.
- On failure the output always has an `error` field whose value is an object with `code` (the exit code from the table below) and `message` (one line stating the reason clearly). When the run operation fails before start-up, the process exits with 125, while `error.code` in the result file names the kind of failure according to the table below (for example 4, 6 or 7).
- The exit codes are the same for the four operations; only the run operation additionally passes through the exit code of `hue-init`:

| Exit code | Meaning | Can it be retried |
|---|---|---|
| 0 | Success | Not needed |
| 1 | Usage error; the environment description is not valid; or the environment description does not fit this workstation or the image (the platform does not match, the image does not contain the shell written) | No: change the input |
| 2 | Cannot fetch the image: no network, the server did not give the content, not found | Yes |
| 3 | Digest mismatch: the fetched content differs from the digest in the environment description; or the artifact manifest entry differs from the digest in the environment description, or has no digest | No: check the source and change the environment description if needed |
| 4 | No such deployment (the record is absent or cannot be read), or no such job directory (except for the clean operation) | No: deploy first |
| 5 | Unpacking failed, or the archive format is wrong | No |
| 6 | Runtime mismatch: `hue-init` is missing, or its SHA-256 or platform does not match the environment description | No: update the runtime on the workstation |
| 7 | Not enough space in the store, or it cannot be written to | Yes, after cleaning up |
| 8 | Verification after deployment failed: the digest of the image directory content differs from the record | One retry is possible after deleting this deployment |
| 9 | Something is still not deleted after cleaning | Yes |
| 10 | The deployment to be cleaned is in use by the run operation | Yes, after the job ends |
| 11 | Internal error of the engine | Yes |
| 125 | Specific to the run operation: the engine failed before starting `hue-init` | Depends on the cause |
| Other | Specific to the run operation: the exit code of `hue-init` | Depends on the nature of the step |

#### 4.2.1 Deploy

| Item | Content |
|---|---|
| Calling form | `hue deploy --store <directory> --hue-init <path of hue-init> --desc <path of the environment description>` |
| Input | The environment description file (section 4.1); the path of `hue-init` on the workstation |
| What it does | The seven steps of "What the deploy step does" in section 3.4, preceded by one more thing: compute the SHA-256 of the file named by `--hue-init` and obtain its version with `hue-init --version`; when the environment description has `runtime`, compare with it first and end with 6 without fetching the image when they differ. Both values go into the record |
| Output | The deployment record (a JSON object), with the fields below |
| Exit codes | The table above; success is 0 |
| Repeated execution | Idempotent. Deploying the same environment description again: when the record exists and the image directory and `hue-init` match the record, the image is not fetched again and the output has `reused` set to `true`; otherwise it is deployed again and `reused` is `false`—when the archive is still in `blobs/` it is not downloaded again, only unpacked again. The record content of the two outputs is the same |
| Where it writes | `blobs/`, `roots/`, `deployments/`; it does not write the job directory |

The fields of the deployment record:

| Field | Meaning |
|---|---|
| `schema` | Always `hue.deployment/1` |
| `env_id` | The environment id: the SHA-256 of all the bytes of the environment description |
| `image.source`, `image.reference` | The source and the reference of the image, the same as in the environment description |
| `image.digest` | The verified image digest, the same as in the environment description |
| `image.root_digest` | The digest of the image directory content (algorithm below) |
| `image.root` | The path of the image directory |
| `runtime.version`, `runtime.sha256` | The version and SHA-256 of `hue-init` on the workstation |
| `shell`, `env`, `path` | The shell, the environment variables and `PATH` used when a step is run (section 3.5). `env` is the complete result of the environment variables of the image configuration with those of `env` in the environment description laid over them, the description winning for the same name; `path` is the `PATH` declared by the image followed by `/bin:/usr/bin` |
| `deployed_at` | The time of deployment, written only at the first deployment; unchanged when an existing deployment is reused |
| `reused` | Whether this call reused an existing deployment (`true`) or deployed anew (`false`). It is only in the output and is not written into the record file under `deployments/` |

Apart from `deployed_at` and `image.root`, the values of the fields in the record depend only on the environment description, the image and the `hue-init` on the workstation. When the `hue-init` on the workstations is the same (or the environment description pins it with `runtime`), the records that two workstations obtain by deploying the same description differ only in these two items; the check for "same content" compares `image.digest` and `image.root_digest` (section 3.4).

The digest of the image directory content is computed as follows: list every entry of the image directory in lexicographic order of path (not including the directory itself); write each entry as one line `<type> <path> <permission bits> <size> <content>`, with lines separated by newlines; compute the SHA-256 over all the bytes. The type is `f` (regular file), `l` (symbolic link) or `o` (other); the path is relative to the image directory, separated with `/`; the permission bits are nine characters in the form `rwxrwxrwx`; the content is the SHA-256 of the file content for a regular file, the link target for a symbolic link, and empty for other types. This algorithm does not depend on file owners or timestamps, so the same image yields the same value on any workstation.

**Comparison with the fields of the current image table of PolarisTerm.** PolarisTerm records the metadata of each image as one entry (`HueImageMeta`, ca81710 `src/main/hue.ts:33-44`), keyed by `tag` in `meta/images.json`. When the engine is implemented and the existing records of PolarisTerm are turned into deployment records, they correspond as in the table below; where the right-hand column says "none", the contract does not keep that field.

| Field of the PolarisTerm image table | What it means in PolarisTerm (ca81710) | Corresponding field in `hue.deployment/1` | Note |
|---|---|---|---|
| `id` | A random string generated at import or pull (`:107`), also the name of the image directory `roots/<id>` | None. Image directories are named by image digest (`image.root`), and environments are told apart by `env_id` | A random string differs between two workstations and cannot be used to check content, so it is not carried over |
| `tag` | `name:tag`, the key of the image table | `image.source`, `image.reference` (copied from the environment description) | The image table is keyed by name; the contract is not keyed by name, and the environment id is the digest of the environment description |
| `created` | The time of import or pull (`:554`, `:619`) | `deployed_at` | The same meaning: the time of deployment on this workstation; differs between workstations |
| `size` | The number of bytes in the image directory (`:108-119`) | None | The contract records no size |
| `layers` | The digests of the layer archives; recorded when pulling and importing (`:554`, `:619`), empty for builds | None. Replaced by `image.digest` (the digest of the image as fetched) and `image.root_digest` (the digest of the directory content after unpacking) | The layer digests cover the layer archives, not the unpacked directory; a built image has neither layer digests nor an image digest (section 3.4) |
| `env` | The environment variables of the image configuration (`KEY=VAL`, `:554`, `:619`); for the artifact repository source `hue_meta.env` is laid over them (`:438-447`) | `env` | In the contract it is the environment variables of the image configuration with `env` of the environment description laid over them; the engine does not read `hue_meta` (section 4.1) |
| `workdir` | The working directory in the image configuration | None | The working directory of a job is always `workdir` under the job directory, and `--cwd` may name a sub-directory of the job directory (section 4.2.3); the working directory declared by the image has no effect |
| `shell` | The default interpreter, `/bin/sh` when absent; for the artifact repository source it comes from `hue_meta.shell` (`:438-447`) | `shell` | In the contract it comes from the environment description, `/bin/sh` when absent; the engine does not read `hue_meta` |
| `source` | `pull`, `import` or `build` | `image.source`: `registry`, `artifact`, `url`, `file` | Correspondence: `pull` splits into `registry`, `artifact` and `url` by the form of the reference; `import` corresponds to `file`; a built image has no corresponding source in the contract and has to be exported as an archive and then fetched as `file` or `url` |
| `history` | The record of build instructions | None | The contract does not include building |
| (none) | — | `env_id`, `image.digest`, `image.root_digest`, `runtime.version`, `runtime.sha256`, `path`, `reused` | Fields added by the contract: the identity of the environment and of the runtime, the result of the checks, and the `PATH` to use when a step is run |

#### 4.2.2 Query

| Item | Content |
|---|---|
| Calling form | `hue query --store <directory> --hue-init <path of hue-init> --env <environment id>`, or `--desc <path of the environment description>` (the engine computes the id first); `--verify` may be added |
| Input | The environment id, or the environment description file; the path of `hue-init` on the workstation |
| What it does | Without `--verify`: read the deployment record and check that the image directory is still there and that the SHA-256 of `hue-init` is the same as in the record. With `--verify`: additionally recompute the digest of the image directory content and compare it with the record |
| Output | The deployment record plus one field `intact`: `true` when the check passes, otherwise `false` with `error` stating which item did not match |
| Exit codes | 0: found and the check passed. 1: usage error, or the environment description given with `--desc` is not valid. 4: no such deployment (the record is absent or cannot be read, or the directory of the store does not exist). 8: the image directory is not there, or `--verify` was given and the digest differs. 6: `hue-init` does not match the record |
| Repeated execution | Read-only; it changes nothing |
| Where it writes | Nowhere |

Before a job starts, the Runner calls query without `--verify` to obtain the values that section 3.5 needs. A query with `--verify` has to read the whole image directory; it is used for periodic checks while the workstation is idle (scheduled by the host, section 6).

#### 4.2.3 Run

| Item | Content |
|---|---|
| Calling form | `hue run --store <directory> --hue-init <path of hue-init> --env <environment id> --job-dir <job directory> [--cwd <path relative to the job directory>] [--result <path of the result file>] -- <program> [arguments…]`. Everything after `--` is handed to `hue-init` unchanged |
| Input | The environment id; the path of `hue-init` on the workstation; the job directory; the program to run and its arguments |
| What it does | First it runs a query without `--verify` (section 4.2.2: the record exists, the image directory is still there, `hue-init` matches the record); when that does not pass, nothing is started and `error.code` is the exit code the query operation would give (4, 6 or 8). When `--cwd` is not a relative path inside the job directory, nothing is started either and `error.code` is 1. When it passes: create `.home`, `.home/.hue-upper`, `tmp` and `workdir` in the job directory (existing ones are not recreated); set the environment variables according to the table in section 3.5; start `hue-init <program> [arguments…]` in a new process group with the working directory as the current directory; connect standard input, standard output and standard error to the caller unchanged; wait for it to end |
| Output | Standard output and standard error are the program's output; the engine neither changes nor separately saves them. The file named by `--result` receives one JSON object: `status` (`ok` means the engine has started `hue-init`; `engine_error` means it has not), `exit_code`, `signal` (when killed by a signal), `started_at`, `finished_at`, `env_id`, `image.digest`, `runtime.sha256`; when nothing was started there is also `error` |
| Exit codes | After start-up it is the exit code of `hue-init` (section 3.5). A failure before start-up is 125, in which case `status` is `engine_error` and `error` states the cause. When the program's own exit code happens to be 125 as well, the `status` in the result file is what counts |
| Repeated execution | Not idempotent: each call runs the program once. The job directory keeps its existing content |
| Where it writes | The job directory; the file named by `--result`. The engine writes no log file |

Timeouts are the caller's responsibility: the caller ends the process group, and the traced processes end when `hue-init` exits (section 3.5). The run operation sets no timeout of its own, unlike PolarisTerm's current one-shot task (which caps the timeout at 30 minutes, polaristerm `src/main/hue.ts:843-846`), because the time limit of a CI job is in the hands of the Runner.

#### 4.2.4 Clean

| Item | Content |
|---|---|
| Calling form | Three scopes, one per call: `hue clean --store <directory> --job-dir <job directory>`; `hue clean --store <directory> --env <environment id>`; `hue clean --store <directory> --cache [--older-than <days>]` |
| Input | The job directory; or the environment id; or the cache scope and the number of days |
| What it does | `--job-dir`: delete `.home`, `tmp` and `workdir` in the job directory. `--env`: delete the deployment record of this environment, then delete the image directories and archives no longer referenced by any record; before deleting an image directory, restore its write permission first. `--cache`: delete the image directories and archives no longer referenced, judging "no longer referenced" by the records that can be read; when `--older-than <days>` is given, also delete the temporary files in `transfer/` that have been there longer than that many days, and when it is not given, leave `transfer/` alone |
| Output | One JSON object: `removed` (the deleted paths) and `failed` (the paths not deleted, with the reason) |
| Exit codes | 0: everything deleted. 1: usage error, for example a number of days in `--older-than` that is not a non-negative integer. 4: the deployment named by `--env` does not exist. 9: something is not deleted. 10: the deployment named by `--env` is in use by the run operation |
| Repeated execution | Idempotent. Something to delete that no longer exists also counts as success |
| Where it writes | Deletes only; creates nothing |

When the job directory is inside the Runner's task directory the `--job-dir` scope is not needed, since the Runner deleting the task directory is enough; it is for callers whose job directory is not inside a task directory (section 5.2.6).

While the run operation is running it keeps a lock file for the deployment, so the engine knows whether a job it started has ended. When the Runner starts `hue-init` directly (way two of section 3.5), the engine does not know whether a job is still using a deployment; for that reason the cleanup of the image cache is called by the host while no job is running (section 3.7).

### 4.3 Versioning of the `hue-init` interface

Requirement REQ-16 states that the command line, environment variables and exit codes of `hue-init` are the interface that host applications depend on, that the documentation is updated when they change and that PolarisTerm is told in advance; step 5 of the roadmap asks for a statement of which changes need to be announced in advance (ohpcd-hue `docs/requirements.zh-CN.md:281`, `:412`). Once the Runner uses `hue-init`, it becomes a user of this interface too. This sub-section is the draft of that convention.

**What interface version 1 contains.** Exactly what the current documentation states (ohpcd-hue `docs/architecture.zh-CN.md:258-266`, `docs/how-it-works.zh-CN.md:117-121`):

1. The command line `hue-init <command> [arguments…]`. When the first argument is `--version` there is another usage, which also belongs to interface version 1 (section 5.5 of the current architecture and section 2.1 of how it works): one line `hue-init runtime=<version of the runtime> interface=<version of the interface>` is printed on standard output, the exit code is 0, the environment variables are not read and the traced program is not started.
2. The names and meanings of the environment variables: `HUE_IMAGE_ROOT`, `HUE_JOB_HOME`, `HUE_JOB_TMP`, `HUE_HOME_REAL`, `HUE_TRACE_DEBUG`.
3. The exit code convention: the exit code of the traced program; 128 plus the signal number when killed by a signal; 126 when tracing cannot start; 127 when the command cannot be run; 1 when a configuration value does not fit.
4. The translation rules that users explicitly depend on: `/bin`, `/usr/bin` and `/usr/local/` are translated into the image; `/root` is translated to the job's home directory; `/tmp` is translated to the job's temporary directory.

**Three classes of change.**

| Class | What it includes | What has to be done |
|---|---|---|
| Compatible change | A new optional environment variable whose default equals the previous behavior; a defect fix that does not change the files a program sees | State it in the change log; no advance notice needed |
| Behavioral change | The result of a translation rule changes; a new system call is rewritten; the meaning of an exit code changes; the default of an environment variable changes; a platform is no longer supported | State it in the change log and tell the maintainers of the host application and of the Runner in advance (through the project manager, who asks the chief coordinator to pass it on); update the documentation in the same merge request |
| Incompatible change | An environment variable is removed or renamed; the form of the command line changes; the exit code convention changes | Not allowed within interface version 1. A separate interface version 2 has to be created, coexisting with version 1 until every user has migrated |

**How the version is represented.**

- The version number and SHA-256 of the runtime are already recorded and checked by the host as "version + SHA-256" (C-8), so no change to the runtime reaches users silently: users get the new version only when they upgrade the reference record. This is the existing safeguard, and the interface versioning builds on it.
- The interface version is an integer, currently 1, stated in the how-it-works document and in the current architecture document. Every change-log entry that touches the `hue-init` interface states which of the three classes above it belongs to.
- The way to query the version is implemented: when the first argument is `--version`, `hue-init` prints one line on standard output, `hue-init runtime=<version of the runtime> interface=<version of the interface>` (for example `hue-init runtime=0.1.0 interface=1`), and exits with 0, without reading the environment variables and without starting the traced program (ohpcd-hue `runtime/hue_init.c:357-361`). The version of the runtime is the content of the `VERSION` file at the root of the repository, which `scripts/build.sh` compiles into the program at build time; the two versions are the text after `runtime=` and after `interface=` up to the next space, and can be extracted directly by text matching. It is a compatible change on interface version 1: a command line whose first argument is not `--version` behaves as before (the Unreleased section of the change log). The deploy operation relies on it to obtain `runtime.version` in the deployment record (section 4.2.1), so it is not only a convenience for troubleshooting; users still verify the runtime by its SHA-256.

### 4.4 Relation of the contract to "moving the engine logic into this repository and in what form"

Section 8.1 of the requirements document lists three options: do not move it; move it and make it a separate engine program; move it and make it a code library referenced by PolarisTerm. The form has not been decided (ohpcd-hue `docs/requirements.zh-CN.md:432-441`). What it decides is who implements the engine and how it reaches the workstation; part of the contract in this document is independent of it and can be fixed now, and part has to wait for it.

| Part of the contract | Relation to the form | Can it be fixed now |
|---|---|---|
| The fields and rules of the environment description (section 4.1) | Independent of the form: it describes "which environment is wanted", not how the engine is implemented | Yes; finalized (contract version 1) |
| The inputs, outputs, exit codes, idempotency and write locations of the four operations (section 4.2) | Independent of the form: what is defined is the meaning of the operations. Whether the engine is a command-line program or a module in the main process of PolarisTerm offered through a local interface, the meaning of the operations is the same | Yes; finalized (contract version 1) |
| The versioning of the `hue-init` interface (section 4.3) | Independent of the form: `hue-init` is already in this repository | Yes; still a draft, not part of the finalization |
| The directory layout of the store (`blobs/`, `roots/`, `deployments/`, `transfer/`) | Independent of the form: it follows from the meaning of the operations; the concrete path on the device is a parameter passed by the caller | Yes; finalized (contract version 1) |
| The calling form: command line, or requests and responses on a local interface | Depends on the form: a separate engine program uses a command line; when the engine stays in the main process of PolarisTerm, the Runner can only call it through a local interface (on HarmonyOS an application cannot start a Node.js program as a child process, polaristerm `docs/known-limitations.zh-CN.md:63`; and the Runner uses only native code, so it cannot embed an engine written in TypeScript, C-5) | Waits for section 8.1 |
| The transport of the local interface and how the caller is authenticated | Needed only when the engine stays in the main process of PolarisTerm | Waits for section 8.1 |
| How the engine is built, signed and distributed | Depends on the form: a separate program is built, signed and referenced like `hue-init` (REQ-10, REQ-14); inside PolarisTerm it is distributed with the package | Waits for section 8.1 |
| The algorithm for the digest of the image directory content (section 4.2.1) | Independent of the form, but to be reviewed by the party that implements the algorithm | Yes; the details of the algorithm (the ordering, the permission bits, how symbolic links are written) and the test vectors still have to be done and reviewed (item 2 of section 8.7 of the current architecture), and are not part of the finalization of contract version 1 |

The decision in section 8.1 therefore does not prevent this line from proceeding with the design and the test cases for sections 4.1 to 4.3 now; what it affects is how the Runner calls the engine (section 5.2.4). The relation of the three options to the CI flow is in section 5.2.4.

## 5. Seams with the other product lines

### 5.1 Overview of the seams

Questions to the other product lines and changes they have to make are passed on by the project manager through the chief coordinator; this line does not leave messages under the tasks of other product lines.

| Item | Other party | Current basis | Question to answer or change to make | Steps affected |
|---|---|---|---|---|
| The conflict between seal and ptrace (section 5.2.1) | ohpcd-runner | Job steps are wrapped with seal, and the comment on `RunSpec.NoSeal` says that job steps must not set it (ohpcd-runner `internal/isolation/types.go:539-541`) | Whether steps in the HUE environment may go without seal, and if so under what condition (only for a `hue-init` whose SHA-256 has been checked, or some other condition) | 3.5 |
| Where HUE is attached (section 5.2.2) | ohpcd-runner | The extension points are the isolation backend, built-in executors, external executors and the way the source is fetched (ohpcd-runner `docs/architecture.zh-CN.md:276-283`); only `run` has the external executor argument (`cmd/ohpcd-runner/main.go:274`; `github_run.go:66-94`) | Whether HUE is attached at the isolation backend, at hooks before and after a job, or somewhere else (section 8.15 of the requirements document); whether the GitHub source is to be attached the same way | 3.2, 3.4, 3.5, 3.7 |
| How a job declares which HUE image it uses (the end of section 5.2.2) | ohpcd-runner, the continuous integration line | The control plane only checks the form of the three keys `container`, `services` and `environment` of a job in the workflow and passes them on unchanged; it does not use them to select a workstation (the answer of the continuous integration line, ohpcd-ci `internal/control/runs/workflow.go:8-10`, `:289-290`); the task payload has no field such as an environment description (`internal/control/runs/service.go:1982-1987`); the portal has no entry for binding a HUE image to a repository (the answer of the platform portal, section 5.2.2) | Where the environment description lives and under which key it reaches the Runner: waits for the decision in section 8.15 of the requirements document (D15) and for the answer of the Runner line. The Runner line has not answered yet | 3.1, 3.2, 3.4 |
| Expressing the selection of a HarmonyOS workstation (sections 3.2 and 3.3) | ohpcd-runner, polaristerm, the continuous integration line | Labels are only `self-hosted`, the system, architecture and user labels (ohpcd-runner `internal/ghsource/register.go:123-139`); the matching rule of the platform source is in `protocol/PROTOCOL.md:124`; `runs-on` may be written `[self-hosted, harmonyos]` on both sources (the answer of the continuous integration line, section 3.2) | How a workstation that can provide a HUE environment expresses it: whether to add a label or capability, and its name. Whether GitHub matches labels without regard to case has not been verified (section 8) | 3.2, 3.3 |
| Telling the Runner where the engine and `hue-init` are (section 3.3) | polaristerm, ohpcd-runner | The host integration specification has not been written yet (a work direction in the company's overall architecture repository). When PolarisTerm starts the Runner it builds the environment from scratch, with only `PATH`, `HOME` and `LANG`, and today there is no argument or environment variable that carries these two things (the answer of the PolarisTerm line, ca81710 `src/main/runner-host.ts:340-343`); when it extracts `hue-init` it only compares the size and the MD5 and does not check the registered SHA-256 (`src/main/hue.ts:1461-1466`) | Which argument or environment variable carries it; how the SHA-256 of `hue-init` is handed to the Runner for checking. The contract requires the caller to name the path with `--hue-init`, and the engine and the Runner do the checking (section 4.2) | 3.3, 3.5 |
| The process boundary of the HUE engine (section 5.2.4) | polaristerm | The engine is only in the main process and offered through `ipcMain.handle` to its own user interface only (polaristerm `src/main/hue.ts:1518-1597`); on HarmonyOS an application cannot start a Node.js program as a child process (`docs/known-limitations.zh-CN.md:63`) | Whether the engine can gain a local interface for the Runner to use; or agreement to make the engine a separate program | 3.4, 3.5, 3.7 |
| Where the image of the base environment comes from (section 5.2.5) | The artifacts line, polaristerm | The categories of the artifact manifest include `image`, described as "HUE image" (ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`); every version entry must carry `sha256`, `size`, `url` and `install`, for all three categories alike (`:88-93`); `hue_meta` is not in the schema file, but entries may carry it (`internal/readers/portal.go:147-148`). When PolarisTerm pulls from the general artifact repository, it checks after the download when the manifest entry has `sha256` and does not check when it has none; when downloading from a URL there is no digest to check (ca81710 `src/main/hue.ts:427-433`, `:461-462`). Reading of the manifest by the artifacts line on 2026-12-30: 73 packages, 0 of category `image`; fetching the manifest and the artifact files needs no authentication (the answer of the artifacts line, section 8) | Whether HarmonyOS workstations and the runtime environment of continuous integration can reach the artifact repository has not been verified; who makes the image and how it is signed is the matter of section 8.18 of the requirements document (the artifacts line makes no images and keeps no signing certificates) | 3.4 |
| Making and signing the base image (section 7.3) | The artifacts line, polaristerm | Every executable in the image has to be signed with a user certificate (ohpcd-hue `docs/image-spec.zh-CN.md:9-10`); the artifacts line makes no images and keeps no signing certificates (the answer of the artifacts line) | Who makes the image of the base common environment and with which certificate it is signed: section 8.18 of the requirements document (D18); whether an image signed with a given certificate can run on another device | 3.4, 3.5 |
| Responsibility for cleanup (section 5.2.6) | ohpcd-runner, polaristerm | The rule "stop claiming when it cannot be cleaned" applies only to tasks of the control plane; the GitHub source deletes only once (ohpcd-runner `docs/job-runtime.zh-CN.md:16`); PolarisTerm has a reclaim function (polaristerm `src/main/hue.ts:1340-1360`) | Whether the GitHub source adopts the same rule; who triggers the periodic cleanup of the image cache | 3.7 |
| The Runner in a release package (section 5.2.7) | polaristerm | The embedded Runner can only run in a debuggable package (polaristerm `docs/build.zh-CN.md:113`, `:126`) | How a computer acting as a real-device runner obtains a package that can run; whether a package built in release mode will be able to run the embedded Runner in the future | 3.3 |
| Whether a `hue-init` started by the Runner process can trace (section 8) | polaristerm | Today `hue-init` is started by the main process of PolarisTerm (polaristerm `src/main/hue.ts:807`); the Runner is a child process of the main process | Verify on a device: whether a `hue-init` started by the Runner can ptrace the program it starts | 3.5 |
| The effect of degraded isolation on merge request checks (section 5.2.8) | ohpcd-runner, the continuous integration line | Runs that need manual approval always require `strong` (ohpcd-runner `docs/known-limitations.zh-CN.md:12`); whether merge requests from external repositories may run on public machines has not been decided (the decision records of the company's overall architecture repository) | Whether the GitHub source has a way to keep merge requests from external contributors from running on a HUE workstation | 3.1, 3.2 |

### 5.2 Item-by-item analysis

Each item gives more than two candidates and compares their scope of change, risks and effect on the existing security measures. A "recommendation" is the opinion of this line; the decision is for the boss or the chief architect (section 9).

#### 5.2.1 HUE-wrapped steps need ptrace, while job steps are wrapped with seal

Background: seal sets `PR_SET_NO_NEW_PRIVS` in every job step and installs a seccomp filter that makes `ptrace`, `process_vm_readv`, `process_vm_writev` and `pidfd_getfd` return `EPERM`; the filter is inherited across `exec` (ohpcd-runner `docs/architecture.zh-CN.md:163-165`). `hue-init` calls `PTRACE_TRACEME` when it starts and exits with 126 if that fails (ohpcd-hue `runtime/hue_init.c:367-371`). So `hue-init` cannot work inside a step wrapped with seal.

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A No seal only for steps in the HUE environment, and only when the SHA-256 of `hue-init` matches the registered one | The attachment point in the Runner (section 5.2.2) installs no filter for steps run through `hue-init`; other steps are unchanged; before starting `hue-init`, the Runner checks its SHA-256 (handed over by PolarisTerm, section 3.3) and refuses to run when it does not match | Runner: change one place in the step start-up logic and the rule for using `RunSpec.NoSeal`; add one check | A program in these steps can `ptrace` other processes of the same user. The Runner itself is not affected: it makes itself non-dumpable (ohpcd-runner `docs/architecture.zh-CN.md:166`). What is affected are other traceable processes of the same user, for example the main process of PolarisTerm, which keeps the registration identity. The basis of the check has to reach the Runner reliably from the host; it only guarantees that this one `hue-init` can `ptrace`, and does not restrict what the programs it traces do | The blocking of the four system calls is removed only for this class of steps; the other protections are unchanged; in addition, only the registered `hue-init` is guaranteed to run in a step without seal |
| B On top of A, `hue-init` installs the same filter on the traced program | The child of `hue-init` sets `PR_SET_NO_NEW_PRIVS` and installs a filter for the same four calls as seal before `PTRACE_TRACEME`; `hue-init` itself is not filtered and can still trace | This repository: change `runtime/hue_init.c`, then build, sign and release a new version; Runner as in A | A new mechanism that has not been tried on a device: whether an application process on HarmonyOS can install a seccomp filter has not been verified; when it cannot, there has to be a clear way to fail. A step in the image that needs a debugger cannot run | The traced program cannot `ptrace` any process, the same as job steps today; `hue-init` is the only process that can `ptrace` |
| C Turn seal off for the whole workstation | Set `OHPCD_RUNNER_NO_SEAL=1` (ohpcd-runner `docs/architecture.zh-CN.md:165`) | No program change | Every step of every job on this workstation loses the blocking; any job can `ptrace` other processes of the same user | Removes the protection for the whole workstation |

The letters of the candidates are the same as in section 8.14 (D14) of the requirements document. That section also has the item "leave it to the chief architect together with the Runner product line"; it is not a candidate approach and gets no letter here.

Supplement (the answer of the PolarisTerm line, ca81710): when the embedded Runner is available, the main process of PolarisTerm makes itself non-dumpable (`src/main/runner-host.ts:585`, calling `src/main/runner-keystore.ts:192`). Beyond A, this is another layer of protection for "the main process that keeps the registration identity"; whether it takes effect on a HarmonyOS device has not been verified (section 8).

Recommendation: the target is A, and B is added once it has been verified on a device, to restore the blocking for the traced program. C is suitable only for the verification stage and is not the target state. The Runner making itself non-dumpable is the premise of A, and it has to be verified on a HarmonyOS device (section 8).

#### 5.2.2 Where HUE is attached

Background: the Runner currently has no preparation and cleanup hooks before and after a job; the `ci.actions` executor hands each step to the isolation backend to run. The extension points are the isolation backend, built-in executors, external executors and the way the source is fetched (ohpcd-runner `docs/architecture.zh-CN.md:276-283`).

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A A new isolation backend | Implement a HUE isolation backend: deploy when preparing the task directory, wrap with `hue-init` when running, delete when cleaning; declare the level honestly as `degraded`; carry the deployment record in the evidence | Runner: add a backend; also decide how jobs on the same workstation that do not use HUE run (choose the backend per task, or make the whole workstation HUE-only) | The backend is chosen when the Runner starts (ohpcd-runner `docs/architecture.zh-CN.md:278`), so choosing per task means changing the selection; the HUE backend installs no seal when running steps (section 5.2.1) | Both task sources share the backend (ohpcd-runner `docs/architecture.zh-CN.md:77`), so the GitHub source needs no separate attachment |
| B Hooks before and after the job | The `ci.actions` executor calls deploy before the first step of the job and clean after the last step; the steps of the job run through `hue-init` | Runner: add a hook mechanism and a way to tell the executor that this job uses the HUE environment (a key in the workflow, or a field of the task) | A new mechanism; how the hooks are configured in the workflow has to be settled with the continuous integration line | Only jobs that use the HUE environment are affected; other jobs are unchanged |
| C External executor | Attach an external executor with `--executor type=command-line` that deploys and runs | No change to the Runner; an external executor program has to be written | Only `run` has this argument and `github run` does not (ohpcd-runner `cmd/ohpcd-runner/main.go:274`; `github_run.go:66-94`); it executes a whole task, not one step of a `ci.actions` job (`docs/architecture.zh-CN.md:280`), so the workflow cannot write steps as usual | An external executor already runs through `c.Backend.Run` without seal (`internal/executor/external.go:133`) and receives the full worker token (`internal/executor/executor.go:253-256`); it does not correspond to the steps of GitHub Actions |
| D Orchestrated by the workflow itself, with seal turned off for the whole workstation | Do not change the execution path of the Runner: the first step of the workflow calls the deploy command, the steps run through a wrapper program with a custom `shell` form, and the last step calls the clean command | The workflow and the wrapper program; the Runner's execution path is unchanged, but these steps are still wrapped with seal, so D has to be adopted together with C of section 5.2.1 (seal turned off for the whole workstation) | The reference to the environment description and the handling of failures all have to be written in the workflow; a job directory is left behind when the cleanup step is skipped; the effect of turning seal off is in section 5.2.1 | The whole workstation loses the protection of seal |

The letters of the candidates are the same as in section 8.15 (D15) of the requirements document. That section also has the item "leave it to the chief architect together with the Runner product line"; it is not a candidate approach and gets no letter here.

Recommendation: the target state uses A (a new isolation backend). It lands on an existing extension point of the Runner, covers both sources together, and reuses the backend's existing cleanup rule; B (hooks before and after the job) is the alternative. D can serve as the earliest way to verify: it needs no change to the Runner and can verify on a device the items listed in section 8 (whether `hue-init` can be started by the Runner, whether translation is correct), but it is not the target state.

**How a job declares which HUE image it uses: the constraints known today (waiting for D15 and for the answer of the Runner line).** The final form of this item has not been decided; this section does not finalize it and only records the answers of the other product lines and the constraints that follow from them. Each answer was obtained by reading code; nothing was run on a device.

1. The control plane only checks the form of the three keys `container`, `services` and `environment` of a job in the workflow and passes them on unchanged; it does not interpret them and does not use them to select a workstation (the answer of the continuous integration line, ohpcd-ci `593fa51`, `internal/control/runs/workflow.go:8-10`, `:252-254`, `:289-290`). `container` may be an image name alone or an object; in the object `image` is mandatory and unknown keys are rejected (`workflow_container.go:17-27`, `:78-86`); after normalization it is written into the key of the same name in the task payload (ohpcd-runner `protocol/PROTOCOL.md:326`). The Runner currently fails at the "Set up job" step when it receives `container` (G-04 of the [current-state inventory and gap list](ci-gap.md)), so `container:` cannot be borrowed to make a job run in a HUE environment.
2. The task payload has no field such as an "environment description"; beyond the job specification the control plane adds only the source, the position, the secret aliases and the variables to the payload (ohpcd-ci `internal/control/runs/service.go:1982-1987`). For the environment description to reach the Runner, either one more item is added to the task payload, or the Runner obtains it from somewhere else.
3. Where the declaration is written is subject to two constraints (continuous integration line): when it is written in the workflow file, the key must be one that GitHub Actions recognizes, which is that line's understanding and has not been verified; when it is written in the repository settings, only the platform source can have the control plane carry the settings into the payload, since the GitHub source does not pass through the control plane.
4. The platform portal has a data interface for the image catalog, `GET /api/runtimes/catalog?category=image`, which returns the artifacts of category `image` from the artifact manifest, with `hue_meta`; the front end only displays them. The portal has no entry for "binding a HUE image to a repository" (the answer of the platform portal, ohpcd-platform `91678fc1`, `server/internal/routes/resources/runtimes.go:45-60`).
5. The continuous integration line leans towards carrying the environment description separately in the task payload rather than reusing `container:`. Where the key is written is to be settled together with the Runner line and waits for the decision in section 8.15 (D15) of the requirements document; the Runner line has not answered yet.

Wherever it is finally written, the requirement on the contract does not change: what reaches the Runner must be the environment description of section 4.1, carrying a digest, and the Runner hands it to the deploy operation unchanged.

#### 5.2.3 Whether the GitHub source is to be supported the same way

Background: the boss's skeleton of the flow names GitHub Actions and PolarisTerm as the real-device runner. The GitHub source is currently marked experimental, and the GitHub interfaces it uses have no public documentation (ohpcd-runner `docs/architecture.zh-CN.md:248-250`); it has no check of the isolation level by a control plane, and its cleanup rule is simpler than that of the platform source.

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A Support both sources | Attach at the backend or at the hooks, so that both sources follow one path | The same as section 5.2.2 | The GitHub source has no check of the isolation level: the workflow of any repository that writes the matching labels can select this workstation; cleanup deletes only once | The existing dispatch rules of the platform source are unchanged; jobs of the GitHub source on this workstation are in degraded isolation, which does not change |
| B Support the GitHub source first | Make it work on the GitHub source first, and do the platform source later | The same as above, in two steps | Workstations of the platform source cannot use the HUE environment for now; the behavior of the two sources may differ | The same as above |
| C Support the platform source first | Make it work on the platform source first | The same as above, in two steps | Inconsistent with the flow the boss named; the minimum isolation level of the repository has to be lowered first | The existing checks of the platform source (minimum isolation level, the repository owner's workstations, manual approval) apply as they are |

Recommendation: design for A, because with the attachment at the backend both sources follow one path anyway. The order of verification is arranged by the project manager; if the GitHub source is verified first, do it only on one's own private repositories, for the reason in section 5.2.8.

#### 5.2.4 The process boundary of the HUE engine

Background: the Runner is a child process of the main process of PolarisTerm; the HUE engine currently lives only in the main process, offered through `ipcMain.handle` to its own user interface, with no command line or local interface for other processes (polaristerm `src/main/hue.ts:1518-1597`). On HarmonyOS an application cannot start a Node.js program as a child process (polaristerm `docs/known-limitations.zh-CN.md:63`), and the Runner uses only native code (C-5). Each of the three options in section 8.1 of the requirements document (do not move it; make it a separate engine program; make it a code library) has a corresponding approach here.

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A The Runner calls the engine in the main process through a local interface | PolarisTerm adds a local interface in the main process (a Unix domain socket or an interface on the loopback address) that implements the four operations of section 4.2; the Runner is the caller | PolarisTerm: add the local interface and the authentication of callers; Runner: add a caller | The interface is unavailable when the main process is not running (in practice the Runner is also started by the main process); the interface has to authenticate its callers, otherwise any process of the same user can make the engine deploy and run programs; the engine logic stays in the application repository, out of reach of this repository's tests | A new local entry point, whose authentication has to be designed; the existing `ipcMain.handle` is unchanged |
| B The engine is a separate program that the Runner runs directly | Implement it in C as option C of section 8 of the current architecture, or in Go (the Runner already uses Go's standard library on HarmonyOS to download source archives through GitHub's interfaces, ohpcd-runner `docs/architecture.zh-CN.md:252`, `:260`); it has to be built, signed and referenced like `hue-init` | This repository or a new repository: implement the engine; PolarisTerm: call it instead; one more artifact in the release process | The largest amount of work; whether Go's standard library can carry image pulling and unpacking on this platform has not been verified; PolarisTerm has to replace the implementation in its main process | The engine is a separate process running with the permissions of the user who started it, the same as today; signing and digest checks follow the practice of `hue-init` |
| C The engine is a code library and the Runner still calls it through a local interface | The core of the engine is made a library referenced by PolarisTerm; the Runner calls it as in A | The same as A, plus refactoring `hue.ts` | The same as A; the Runner cannot use the engine without PolarisTerm | The same as A |

Relation to section 8.1: A and C can be done under any option of section 8.1; B needs section 8.1 to choose "move it in and make it a separate engine program". B is the only way for the Runner to use the engine outside PolarisTerm.

Recommendation: this line leans towards B, because the boss's positioning of this line is a binary form that other applications integrate with (the background of section 8.1 of the requirements document). But B costs the most and needs a layering plan and an effort estimate first; until then, A lets the CI flow work end to end. Both implement the same contract (section 4), so doing A first does not get in the way of B later.

#### 5.2.5 Where the image of the base environment comes from

Background: the engine knows four sources (section 3.4). In the manifest of the general artifact repository, the category `image` is described as "HUE image" (ohpcd-artifacts `internal/schemas/manifest.schema.json:58-65`).

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A An `image` artifact in the general artifact repository | `image.source` of the environment description is `artifact`, the reference is the `name@version` in the artifact manifest, and the digest matches the `sha256` of the manifest entry | Artifacts line: the manifest format already requires every version entry to carry `sha256` (ohpcd-artifacts `internal/schemas/manifest.schema.json:88-93`), so nothing changes; engine: implement the pull according to the contract | The artifact repository currently has no entries of category `image` (the reading by the artifacts line on 2026-12-30: 73 packages, 0 of category `image`). The artifacts line makes no images and keeps no signing certificates; who makes the image and how it is signed is the matter of section 8.18 (D18) of the requirements document. Whether a HarmonyOS workstation can reach the artifact repository has not been verified. PolarisTerm's current pull is: when the manifest entry has `sha256` it checks after the download, when it has none it does not check (ca81710 `src/main/hue.ts:427-433`); the contract requires the entry to carry `sha256` and to agree with the environment description (section 4.1) | Once the digest is mandatory, the check does not depend on the source |
| B An image registry | `image.source` of the environment description is `registry`, the digest is that of the image manifest, and the engine checks each blob against its digest (the existing practice) | No change to the engine; an image registry reachable from the workstation is needed | Whether the device can reach an image registry has not been verified; a private registry needs authentication | Blobs are checked by digest, the existing practice |
| C Preinstalled with the application | The image of the base environment is distributed with the package of PolarisTerm | PolarisTerm: the package grows and the image is updated with each version of the application | Package size; image updates follow the release rhythm of the application; a workstation only has the few preinstalled environments | The image is signed and distributed with the package; its digest is covered by the digest of the package |
| D Downloaded by the Runner, imported by the engine from a local archive | The Runner fetches the archive with its existing download method (the address must be `https` and may carry a `sha256`, ohpcd-runner `docs/job-runtime.zh-CN.md:25`), and `image.source` of the environment description is `file` | Runner: fetch one more file before the deployment; engine: local import only | The downloaded file has to be handed to the engine, one more hand-over; the archive may be large | The check is done by the Runner, the same as its practice for other files |

Recommendation: the target state uses A or D, both of which satisfy "digest mandatory". A waits for two things: section 8.18 of the requirements document settling who makes the image and how it is signed, and the artifact repository having entries of category `image`; until then C can be the way used for the earliest verification, as it does not depend on the network. Whichever it is, someone has to make and sign the image of the base common environment, which is a matter for section 7.3 and section 9.

#### 5.2.6 Who is responsible for cleanup

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A The Runner is responsible for all of it | The Runner deletes the job directory and periodically deletes the image cache | Runner: add reclamation of the image cache | The Runner does not know the engine's store and may delete an image that is in use | The existing cleanup rules of the Runner are followed |
| B The engine is responsible for all of it | The clean operation of the engine deletes both the job directory and the image cache; the Runner only calls it | Engine: implement; Runner: call instead | When the job directory is not inside the Runner's task directory, the Runner's existing "end leftover processes, stop claiming when it cannot be cleaned" cannot be used | The existing cleanup rules have to be implemented again |
| C Split responsibility | The job directory is inside the Runner's task directory and is deleted by the Runner under its existing rule; the image cache is deleted by the clean operation of the engine, called periodically by the host | Minimal: the job directory needs no new rule; the clean operation only handles images | The engine does not know whether a job started directly by the Runner is using a deployment (section 4.2.4), so the host cleans images while no job is running | The existing cleanup rules of the Runner apply as they are |

Recommendation: C. It is the approach written in section 3.7.

#### 5.2.7 Whether the embedded Runner can run in a release package

Background: the system does not allow the embedded Runner to run in a package that is not debuggable, and a package built in release mode is not debuggable; to build a package for a computer that claims CI jobs, use the `-NoDevChannel` option of the build script (polaristerm `docs/build.zh-CN.md:113`, `:126`).

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A Computers acting as real-device runners use debuggable packages | Keep the current practice: build debuggable packages for these computers | No program change | How debuggable packages are distributed, how many there are and how long a package remains valid were not checked by this line | These computers run debuggable packages, to which the system applies different restrictions than to release packages |
| B Let packages built in release mode run the embedded Runner too | Apply to the system for the corresponding permission or signing method | Depends on what the system offers | Whether the system offers such a way has not been verified | The permissions of the embedded Runner in a release package have to be assessed again |
| C The Runner is not in the package and is installed separately | The Runner is installed as a separate signed program, and PolarisTerm only starts it | Build and distribute a signed Runner; PolarisTerm changes to use it | The Runner in the release package is currently unsigned and cannot run on a device (polaristerm `docs/build.zh-CN.md:103`); separate installation needs a channel for distribution and signing | The signing and distribution of the Runner have to be designed separately |

Recommendation: this line does not choose for PolarisTerm. The flow of the target state holds under all three approaches, as long as the Runner can run on the workstation.

#### 5.2.8 HUE only provides a consistent environment, not isolation

Background: the HUE environment runs with the permissions of the process that runs it (C-1); a HarmonyOS workstation is always in degraded isolation (C-4). In the platform source, runs that need manual approval always require `strong`, so merge requests from external contributors are not dispatched to HUE workstations (ohpcd-runner `docs/known-limitations.zh-CN.md:12`). The GitHub source has no such check.

What this means for merge request checks:

- The conclusion of a check is "whether this code builds and whether its tests pass in this environment", not "whether this code is safe". The result of a merge request check can only be read this way.
- The code in a step runs with the permissions of the user on the workstation and can see the process table and the home directory of the device (the environment variable table of section 3.5). So only trusted code may run on a HUE workstation: the code of members of this repository, or code that has been reviewed.
- Reproducibility of the environment covers only the image directory and the runtime; a job can still change other files that this user can change on the workstation. Keeping the workstation clean over time needs a separate approach (the company's overall architecture repository lists the restoration of the environment of public machines as an open item).

| Candidate | Approach | Scope of change | Risk | Effect on the existing security measures |
|---|---|---|---|---|
| A Use it only in one's own private repositories | In the GitHub source, register HUE workstations with private repositories only; the platform source keeps its existing rules | No program change; write it into the instructions for use | If a public repository is registered by mistake, merge requests of external contributors run on the workstation | The existing checks of the platform source are unchanged; the GitHub source relies on users following the rule |
| B Use dedicated computers as HUE workstations | A computer that claims CI jobs holds nothing personal, and its environment can be rebuilt at any time | An arrangement in how it is used; consistent with the direction for public machines in the company's overall architecture repository | Until there is a way to restore the environment, rebuilding is done by hand | What a job can reach is limited to one dedicated computer |
| C Treat checks on HUE workstations as advisory only | The required checks of a repository do not include jobs on HUE workstations | Repository settings | The check result does not affect merging, and a problem is easily overlooked | No existing protection is changed |

Recommendation: adopt A and B together. C is decided by the owner of each repository; this line does not recommend it.

## 6. Failures, retries and timeouts

The numbers marked "recommended" in the table are proposed by this line for the HUE-related failures; the existing rules of the Runner are written as they are, and what was not checked is noted.

| Failure point | How it is detected | Who retries | How many times | What to clean up before a retry | How it is reported when it cannot be retried |
|---|---|---|---|---|---|
| The trigger produced no job, or the webhook was not accepted | The run does not appear on GitHub or on the platform | The user pushes again or runs again | Up to the user | None | The records of the code hosting platform or of the ingress layer |
| No workstation can claim the job (wrong labels, insufficient isolation level, workstation offline) | The job stays queued until the time limit of GitHub or of the control plane | No automatic retry; run again after fixing it | 0 | None | The job ends as timed out or cancelled; the reason is in the queuing record |
| The Runner fails to start, including a package that is not debuggable | Reported by the Runner workbench of PolarisTerm | The user fixes it and starts again | No automatic retry | None | The error message on the workbench |
| The environment description is not valid, or does not fit this workstation or the image (exit code 1) | The output of the deploy operation | Not retried | 0 | None | The job fails; the log states which field is wrong or which item does not fit |
| The image cannot be fetched (exit code 2) | The output of the deploy operation | The Runner | Recommended: 3 times, with increasing intervals | The engine deletes the temporary download file | The job fails; the log states the source and the error |
| Digest mismatch (exit code 3) | The output of the deploy operation | Not retried | 0 | The engine deletes the temporary download file | The job fails; the log states the expected digest and the actual digest, or states that the artifact manifest entry has no digest. It may mean the source was tampered with, and someone has to check |
| Unpacking failed or the format is wrong (exit code 5) | The output of the deploy operation | Not retried | 0 | The engine deletes the half unpacked directory | The job fails; the log states the reason |
| Not enough space in the store (exit code 7) | The output of the deploy operation | The Runner | Recommended: 1 time | First call the clean operation to delete images no longer in use, then retry | The job fails; the user is asked to free up space |
| Runtime mismatch (exit code 6) | The output of the deploy operation | Not retried | 0 | None | The job fails; the user is asked to update the runtime on the workstation |
| Verification after deployment failed (exit code 8) | The output of deploy, or of query with `--verify` | The Runner | 1 time | Delete the record and the image directory of this deployment, then deploy again | The job fails; the log states both digests. The image directory has been changed, and someone has to check |
| `hue-init` cannot start tracing (exit code 126) | The exit code and standard error of the step | Not retried | 0 | None | The job fails. Most likely seal still wraps this step, or the system does not allow this process to trace; it is a configuration problem |
| A step ends with a non-zero exit code | The exit code of the step | According to the workflow's settings; the GitHub source has no step-level retry, and `max_attempts` of an Actions job in the platform source is 1 (ohpcd-runner `protocol/PROTOCOL.md:268`) | 0 | None | The step is recorded as failed and the steps after it do not run |
| The job times out (21600 seconds by default, ohpcd-runner `docs/job-runtime.zh-CN.md:145`) | The timer of the Runner | No automatic retry | 0 | The Runner ends the process group; the traced processes end with `hue-init` | The job ends as timed out |
| Reporting the logs or the results fails | The reporting logic of the Runner | The Runner, under its existing rules | Existing rules, not checked for this document | None | Reported the way the Runner reports today |
| The job directory cannot be deleted | The result of the cleanup | The Runner, under its existing rules: restore permissions and retry quickly (about 7 seconds in total), then stop claiming, clean again every 30 seconds, and after 3 more rounds move it aside (ohpcd-runner `protocol/PROTOCOL.md:1296-1302`) | Existing rules | None | The conclusion of the task is unchanged; the wrap-up progress states `cleaned: false` (the GitHub source currently deletes only once, section 3.7) |
| The image cache cannot be deleted | The output of the clean operation (exit code 9) | The host, at the next periodic cleanup | Unlimited, retried at each cleanup | Restore the write permission of the image directory first | The cleanup output lists the paths not deleted |

## 7. Security and credentials

### 7.1 Which data passes through HUE and which does not

| Data | Passes through the HUE engine | Passes through `hue-init` | Note |
|---|---|---|---|
| The environment description | Yes | No | It contains no credential (section 4.1) |
| The content of the image | Yes | No | The engine fetches, checks and unpacks the image; afterwards the image directory is read-only |
| The path and SHA-256 of `hue-init` | Yes (recorded in the deployment record) | — | Checked by the Runner before it starts `hue-init` (section 3.3) |
| The step script and the files it reads and writes | No (way two); in way one it is started through the engine, but the engine does not read the script | Yes: the paths issued by the program in the script are rewritten | The files are in the job directory |
| The standard output and standard error of a step | No in way two; passed through unchanged in way one | No | Masking is done by the Runner (section 3.6) |
| The registration token and the Runner's keys | No | No | Only at registration and in the memory of the Runner |
| The task credential and the plaintext of repository secrets | No | No | The plaintext enters only the environment variables of the step (ohpcd-runner `docs/architecture.zh-CN.md:88`) |
| The job token (GitHub source) | No | No | Only in the step whose workflow uses it (`docs/architecture.zh-CN.md:161`) |
| The source code | No | Yes: the checked-out files are in the job directory, and their paths are examined when a step reads them | Fetching the source is done by the Runner |
| Uploading result files, logs and the deployment record | No | No | Done by the Runner |

### 7.2 Why no long-lived credential is needed in the HUE environment

- The credentials a step needs are all short-lived: in the platform source the plaintext is exchanged per label and enters only the environment variables of that step, and it stops working as soon as the task ends (C-9); the job token of the GitHub source is issued by GitHub for each job. They go from the Runner directly into the environment variables of the step, and the HUE engine is not on the path of the credentials.
- Deploying the environment needs no credential: the image of the base common environment comes from a source that needs no authentication. The environment description has no field for a credential; if some source needs authentication in the future, the credential is to be obtained by the caller per task, passed to the engine through an environment variable for that one deploy call only, and neither saved nor logged by the engine. This line recommends that the base common environment not use sources that need authentication.
- The job directory is deleted when the job ends and the image directory is read-only, so no credential is left behind in HUE's directories.

### 7.3 Checking and signing of images and of the runtime

| Object | How it is checked | Basis |
|---|---|---|
| The image | The environment description must carry a digest; the deployment checks the fetched content, computes and records the digest of the image directory content, and removes write permission from the image directory; the query operation can recompute it | Sections 3.4, 4.1 and 4.2 |
| The executables in the image | Signed with a user certificate by whoever makes the image; the engine does not check the signature, the system checks it when it runs them, and unsigned ones cannot run | ohpcd-hue `docs/image-spec.zh-CN.md:9-10`; ohpcd-runner `docs/known-limitations.zh-CN.md:53` |
| `hue-init` | Signed at build time (REQ-10); referenced by the host as "version + SHA-256" (C-8); the environment description may require a specific version (the `runtime` field of section 4.1). Two parties check the SHA-256: the engine computes it in the deploy, query and run operations every time and compares it with the deployment record and the environment description (section 4.2); the Runner checks that it matches the deployment record before starting it directly in a step without seal (A of section 5.2.1). When PolarisTerm extracts `hue-init` it only compares the size and the MD5 of the file in the package with the already extracted file (ca81710 `src/main/hue.ts:1461-1466`), not against the registered SHA-256; that is not a check, and the contract does not rely on it | ohpcd-hue `docs/requirements.zh-CN.md:242-244` |
| The engine (if it is made a separate program) | The same as `hue-init`: built, signed and referenced by "version + SHA-256" | Section 4.4 |

One unresolved matter: the executables in the image are signed with a "user certificate". If such a certificate is bound to one device or one developer, an image signed by one person cannot run on another device, and "the same content is deployed on any qualifying workstation" cannot be achieved. This has not been verified and is listed in section 8 and section 9.

## 8. What has not been verified

1. Nothing was built and nothing was run on a device for this document: the flow, the operations and the fields described have not been implemented, and nothing marked "target state" in sections 3 to 7 has been verified.
2. Whether a `hue-init` started by the Runner process can trace the program it starts. Today `hue-init` is started by the main process of PolarisTerm (polaristerm `src/main/hue.ts:807`); whether the system's restrictions on debugging and tracing are the same when it is started from a child process of the main process has not been verified. This is the most critical premise of the whole flow.
3. Whether the Runner making itself non-dumpable (`PR_SET_DUMPABLE` set to 0) takes effect on a HarmonyOS device. The code is written for Linux (ohpcd-runner `internal/seal/hide_linux.go:34-35`; `cmd/ohpcd-runner/github_run.go:200-221`); A of section 5.2.1 rests on it.
4. Whether the Runner's seal is actually installed on a HarmonyOS workstation. The documentation says that when it cannot be installed, the step is not filtered and is started again the original way (ohpcd-runner `docs/architecture.zh-CN.md:165`); if it cannot be installed on HarmonyOS in the first place, the conflict shows up differently from what this document describes.
5. Whether the main process of PolarisTerm, which keeps the registration identity, can be traced by a process of the same user. In a step without seal, a program might `ptrace` it. When the embedded Runner is available, the main process of PolarisTerm makes itself non-dumpable (the answer of the PolarisTerm line, ca81710 `src/main/runner-host.ts:585`, calling `src/main/runner-keystore.ts:192`); whether that takes effect on a HarmonyOS device has not been verified.
6. Whether an application process on HarmonyOS can install a seccomp filter on itself (the premise of B in section 5.2.1).
7. Whether an executable signed with a user certificate can run on another device (section 7.3).
8. Which situations have no digest to check when PolarisTerm downloads an image. By reading the code (ca81710): the download function compares only when a digest is given (polaristerm `src/main/hue.ts:362-382`), and layer files are still checked against their digests (`:541`); on the general artifact repository route, when the manifest entry has `sha256` the caller checks after the download (`:427-433`), and when the entry has none it does not check; when downloading directly from a URL there is no digest to check (`:461-462`). The schema file of the artifact repository requires every version entry to carry `sha256` (the answer of the artifacts line), so what actually happens on that route is "the entry carries a digest, and it is checked after the download". The contract requires that "an image must carry a digest"; one reason is that a source without a digest cannot be checked at all (section 4.1). None of this has been verified by running it.
9. Whether the general artifact repository currently has entries of category `image`: between 01:38 and 01:40 on 2026-12-30 the artifacts line read it from its machine without credentials; the manifest has 73 packages, 0 of category `image`, and fetching the manifest and the artifact files needs no authentication (the answer of the artifacts line). Whether HarmonyOS workstations and the runtime environment of continuous integration can reach it has not been verified; what the actual content of an `image` entry will be once there are any has not been checked either.
10. How the control plane converts `runs-on` with a custom label into a capability requirement: the continuous integration line has answered—`self-hosted` produces no capability, and every other label becomes a capability requirement after being changed to lower case (ohpcd-ci `internal/control/runs/workflow.go:1144-1163`; section 3.2). Two points remain unverified: whether the lower-case `harmonyos` selects the workstation registered as `HarmonyOS` on the GitHub source, which depends on whether GitHub matches labels without regard to case; and the value of the architecture label registered by the HarmonyOS build was not checked.
11. Whether the GitHub source can upload artifacts (test result files, build artifacts).
12. `hue-init` does not trace child processes produced by `vfork` and `posix_spawn` automatically (fix plan section 3.8). Whether common build tools and scripts leave untraced processes because of this has not been assessed.
13. After write permission is removed from the image directory, writes by common tools into the image directory (for example installing a package into the image's own directory) fail with `EACCES`. Which common steps are affected has not been assessed.
14. Whether Go's standard library can carry image pulling and unpacking on this platform (B of section 5.2.4). The Runner uses it to download archives today; unpacking and writing directories have not been verified.
15. How debuggable packages are distributed to the computers that act as real-device runners (section 5.2.7).
16. The line numbers in this document correspond to the commits listed at the top; when these repositories change later, the line numbers have to be checked again.
17. The answers of the other product lines (the continuous integration line, the PolarisTerm line, the artifacts line and the platform portal, 2026-12-30) were all obtained by reading code; nothing was run on a device. This line checked the line numbers cited in them against the commits and ran nothing; the result of the artifacts line's reading of the manifest (item 9) was reported by that line and was not read again by this line.

## 9. New items that need a decision by the boss or the chief architect

Only items beyond section 8 of the requirements document are listed; those already listed there are given by number only. Each item states the background, the options, the recommendation and the effect of leaving it undecided. "Where" names the place in this document.

### 9.1 How to restore the protection of job processes when steps in the HUE environment go without seal

- **Background.** `hue-init` needs ptrace, the system call filter of job steps makes `ptrace` return `EPERM`, and the two cannot hold at the same time (section 5.2.1). The Runner makes itself non-dumpable, so job processes cannot read the Runner's memory; but other processes of the same user may be traced.
- **Options.** (1) No seal only for steps in the HUE environment, and only when the SHA-256 of `hue-init` matches the registered one (A of section 5.2.1). (2) On top of (1), have `hue-init` install the same filter on the traced program (B), after verifying it on a device first. (3) Turn seal off for the whole workstation (C). (4) Leave it to the chief architect together with the Runner product line (option 4 of section 8.14 of the requirements document; it is not a candidate approach).
- **Recommendation.** Implement (1) first, and at the same time verify items 2 to 6 of section 8 on a device; do (2) once the verification passes. (3) is not the target state.
- **Effect of leaving it undecided.** Steps in the HUE environment cannot run, and the whole flow cannot start.
- **Where.** Section 3.5 and section 5.2.1. It is related to section 8.5 of the requirements document (whether HUE is a security boundary) but is not the same matter.

### 9.2 Where HUE is attached to the Runner

- **Background.** The candidates are a new isolation backend, hooks before and after a job, an external executor and orchestration by the workflow itself (section 5.2.2). The place decides whether the GitHub source is covered automatically and which cleanup rule applies. How a job declares which HUE image it uses is to be settled together with this item (the end of section 5.2.2); this is section 8.15 (D15) of the requirements document.
- **Options.** (1) A new isolation backend (A of section 5.2.2). (2) Hooks before and after a job (B). (3) An external executor (C). (4) Orchestrated by the workflow itself, with seal turned off for the whole workstation (D). (5) Leave it to the chief architect together with the Runner product line (option 5 of section 8.15 of the requirements document; it is not a candidate approach).
- **Recommendation.** (1), with ohpcd-runner assessing the effort and how jobs on the same workstation that do not use HUE run; (4) only for the earliest verification.
- **Effect of leaving it undecided.** Development cannot start on the Runner side; the contract in section 4 of this document is not affected and can be done first.
- **Where.** Section 5.2.2. Whether the Runner becomes a product line of its own is an open item already in the company's overall architecture repository.

### 9.3 Which task source uses the HUE environment first

- **Background.** The boss's flow names GitHub Actions; the GitHub source is experimental, has no check of the isolation level by a control plane and has a simple cleanup rule (section 5.2.3).
- **Options.** (1) Support both sources, with the order of verification arranged by the project manager. (2) The GitHub source first. (3) The platform source first.
- **Recommendation.** (1); if the GitHub source is verified first, do it only on one's own private repositories.
- **Effect of leaving it undecided.** Little: with the attachment at the backend both sources follow one path.
- **Where.** Section 5.2.3.

### 9.4 Whether, so that the Runner can use the engine, the engine is required to be callable by processes other than PolarisTerm

- **Background.** The engine is currently only in the main process of PolarisTerm; the Runner cannot embed an engine written in TypeScript (section 5.2.4). Section 8.1 of the requirements document decides the form of the engine; this item is a supplementary requirement that the CI flow adds to it.
- **Options.** (1) Require it: the engine is either made a separate program or offers a local interface. (2) Do not require it: the CI flow waits until section 8.1 has been decided.
- **Recommendation.** (1), and take "the Runner has to use the engine" as an input when deciding section 8.1. A local interface can get the flow working first, and a separate program fits the positioning of this product line.
- **Effect of leaving it undecided.** The Runner has no way to call the engine, and sections 3.4 and 3.7 cannot be done.
- **Where.** Section 4.4 and section 5.2.4; sections 8.1 and 8.4 of the requirements document.

### 9.5 Who makes the image of the base common environment, with which certificate it is signed, and where it is kept

- **Background.** Every executable in the image has to be signed with a user certificate (C-3); on which devices an image signed with a given certificate can run has not been verified (section 7.3). There are four candidates for where the image comes from (section 5.2.5). The artifacts line makes no images and keeps no signing certificates, and the general artifact repository currently has no entries of category `image` (the answer of the artifacts line, section 5.2.5). This item is section 8.18 (D18) of the requirements document.
- **Options.** (1) This line makes one base environment, signs it with a certificate designated by the artifacts line and keeps it in the `image` category of the general artifact repository. (2) Each repository makes its own. (3) Preinstall one with PolarisTerm first and do (1) later.
- **Recommendation.** First find out item 7 of section 8; until then use (3) to verify the flow.
- **Effect of leaving it undecided.** There is no usable base environment, and the flow can only be verified with temporarily made images.
- **Where.** Section 3.4, section 5.2.5 and section 7.3. Sections 8.3 (the release channel), 8.11 and 8.12 (where to build and sign) of the requirements document are related.

### 9.6 How merge request checks on HUE workstations are positioned

- **Background.** HUE provides no isolation, jobs on HUE workstations are in degraded isolation, and the code in a step runs with the permissions of the user on the workstation (section 5.2.8).
- **Options.** (1) Use it only on the code of members of this repository, and only with dedicated computers as HUE workstations. (2) No restriction; each repository decides. (3) Checks on HUE workstations are advisory only and are not made required.
- **Recommendation.** (1).
- **Effect of leaving it undecided.** Users may run untrusted code on a HUE workstation.
- **Where.** Section 5.2.8. Section 8.5 of the requirements document (whether HUE is a security boundary) and the open item in the company's overall architecture repository about whether merge requests from external repositories may run on public machines are related matters.
