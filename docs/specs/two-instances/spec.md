# Spec: two-instances

## Summary

The last audit (`11ca0ae3`, 3 December, 2,276 s) created 365 containers,
made and removed a run volume, built a per-checkout image 6 times, and
rebuilt a 37 to 86 GB work volume for its throwaway worktree, which is most
of the disk's wear. This task replaces every short-lived container, run
volume, tree volume and per-checkout image with long-lived instances: one
shared instance, and one instance per checkout, each one container and one
volume, which every step reaches by `docker exec`. A checkout's build tree
is an overlay over a seed tree in the store, so a new checkout writes almost
nothing; isolation moves from per-container flags to a sandbox around each
step; vibes' audit and check-all worktrees, and gate copies, run in their
checkout's instance. Developers, the commit gate, the audit and vibes'
worktrees use the result. Docker was wiped on 2026-12-04, so nothing is
migrated.

## Scope

**In scope:**

- The Makefile's `DOCKER` and `DOCKER_IT` and every target using them;
  `scripts/check`, `scripts/audit`, `scripts/test-one`, `scripts/tidy-one`,
  `scripts/tree-volume.sh`, `scripts/fill-vendor.sh`,
  `scripts/disk-floor.sh`, `scripts/check-cleanup`,
  `scripts/prune-checkouts.sh`, `scripts/cleanup.sh`,
  `scripts/container-name.sh`, `scripts/build-image.sh`,
  `scripts/smoke-display.sh`, `scripts/vendor-folders.sh`, and their bats
  tests.
- Every place a Docker name is formed or matched, for R42: the Makefile's
  `VOLPFX`, `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`,
  `scripts/breaches/`, the Dockerfile's image title label, and their tests.
- Deleting `scripts/migrate-store`, its tests and the old-layout handling.
- The Dockerfile's packages for the sandbox (`bwrap`, `setpriv`), and the
  checkout instances' seccomp profile (R17).
- `README.md`, `docs/README.md`, `GLOSSARY.md`, new decision records
  superseding 0005 and extending 0006, and change log rows in the
  gate-speed, parallel-checkouts and test-scaffolding specs (R43).

**Out of scope:**

- Other projects' Docker resources (spindly, backend, trakkie, libreos, the
  b5 to b7 caches).
- CVE scanning: `scripts/scan-dev-image` must keep working, and may keep
  its own containers.
- Removing the shared instance: no command does it (by hand, as the store
  is today).
- What any test checks, and what the store, its keys and its cap do
  (shared-store), except where this spec says.
- Vibe 6's work on `vibe/desktop`.

## Definitions

- **Checkout name:** `main` for the main checkout; for a linked worktree, its
  suffix (`scripts/checkout-suffix.sh`) without the leading `-`, such as
  `better-infra-1a2b3c`. It is not the checkout's id
  (`scripts/checkout-id.sh`, different for each path), which keeps naming
  the gate's test folder `build/obj/tests/gate-<id>` after the folder the
  run is in, a child worktree's own included.
- **Instance, shared instance, checkout instance, seed tree, step, sandbox,
  gate copy, child worktree, parent checkout, work volume:** see the
  glossary.
- **Today's container:** the container a step runs in at `11ca0ae3`, with
  its mounts, capabilities, user, `no-new-privileges`, `--pids-limit`,
  `--cpus`, tmpfs and network.
- **Read-only step:** a step whose today's container mounts `/os`
  read-only: those `dev_offline --read-only` starts, and `as_helper_user`,
  `device_folder_tests` and `udev_tests_as_display`'s.
- **Mutation step:** a step whose today's container is
  `dev_offline --limited`'s. It is a read-only step that mounts
  `/os/build/obj` and `/store` writable (`--obj-volume`).
- **Locked-down step:** a step of `as_helper_user`, `device_folder_tests`
  or `udev_tests_as_display`, whose today's container mounts `/os`,
  `/os/build/obj` and `/store` all read-only.
- **Docker's default set:** the capabilities a container holds under
  `docker run` with no `--cap-add`, `--cap-drop` or `--privileged`.
- **Creation event:** a Docker event of type `container` or `volume` with
  action `create` or `destroy`.
- **Every exit path:** as shared-store defines it.

## Requirements

### Instances

- **R1:** The shared instance is the container
  `softwareforliberty-solibre-os-shared` and the volume
  `softwareforliberty-solibre-os-store`. Its container has Docker's default network and
  mounts the store read-write. It is the only container of the project with
  a network, but for `scripts/scan-dev-image`'s scanners (Out of scope).
  It runs the dev image of `master` head's Dockerfile and `docker/` (R6's
  `<h>` of those inputs); a run that needs the shared instance and finds it
  running another image replaces it (R4). With no `master`, it runs the
  image of the checkout that creates it, and a later run that finds a
  `master` replaces it only when `master`'s `<h>` differs from the image's.
- **R2:** A checkout's instance is the container
  `softwareforliberty-solibre-os-<checkout name>` and the volume of the
  same name, its work volume. Its container runs with `--network none`, and
  mounts the checkout's folder, its work volume and the store, and nothing
  of another checkout. A step's `/os` is the checkout's folder, a child
  worktree's (R14) or a gate copy's (R12); a gate copy's files reach the
  instance without replacing its container.
- **R3:** A script or make target that needs an instance whose container is
  missing creates it, and the shared instance first when that's missing;
  one whose container is stopped, such as after Docker Desktop restarts, is
  started again with its volume as it was. Two runs that need a missing
  instance at once both go on, with one container.
- **R4:** A container is replaced only when the image it runs is not the
  image its checkout's Dockerfile builds now (R6), or for the shared
  instance `master`'s (R1, R6), and a replacement keeps
  its volume. Nothing else creates, replaces or removes an instance's
  container or volume but R30 to R32.
- **R5:** No script, make target or step creates any container or volume
  other than the instances', but `scripts/scan-dev-image` (Out of scope).
  Everything that runs in a container today runs as a step, by
  `docker exec` into an instance: the gate's checks and bats files
  (`gate_container`, `dev`, `dev_obj`, `bats_in_parallel`), every audit
  check, `scripts/test-one`, `scripts/tidy-one`, every make recipe step
  (`make shell` by `docker exec -it`), `fill-vendor`, `disk-floor`,
  `check-cleanup`, `prune-checkouts`, `trim-store` and smoke-display's
  comparisons, with no exception.
- **R6:** The dev image is built on the host by `scripts/build-image.sh`,
  from the checkout's Dockerfile and `docker/`, and tagged
  `softwareforliberty-solibre-os-dev:<h>`, where `<h>` is the first 12 hex
  digits of the SHA-256 of those inputs. Checkouts whose inputs match share
  one image; a checkout that changes them builds its own. When a run needs
  the shared instance and no image of `master`'s `<h>` exists,
  `scripts/build-image.sh` builds it first, the same way, from `master`
  head's Dockerfile and `docker/` (`git archive`), never the checkout's
  files. A dev image no
  instance's container runs any more is removed when the next image is
  built, as shared-store R7 says, and the amd64 image of the same `<h>`
  with it (R38); Docker's build cache is never pruned.
- **R7:** Every vendor fetch runs in the shared instance. A checkout step
  that needs a vendor folder the store lacks has it filled there first,
  once a run, as shared-store R47 says; with every folder in the store
  nothing is fetched or written.

### Seeding a checkout

- **R8:** A checkout's build tree, seen by its steps at `/os/build/obj`, is
  an overlay: a seed tree in the store is its read-only lower layer, and
  the work volume's `obj/` folder its upper layer. Creating an instance
  copies no file of the seed tree. Where the design finds an overlay
  unworkable for some outputs it may copy those, naming them, with their
  measured size.
- **R9:** When a checkout instance is created and the store has no seed
  tree of `master`'s head commit, the shared instance builds one from that
  commit, with the image it runs (R1), before the new instance's first step
  runs; a run needing the same seed tree meanwhile waits as R16 says. When
  there is no `master`, or its seed tree's build fails, the instance starts
  on an empty lower layer, printing `no seed tree of master: <reason>;
  starting empty` once, and its first build takes what it can from the
  store; R10 then doesn't apply, and no seed tree is published. A seed tree
  is `seed/<commit>/` in the store, `<commit>` the full hash, published by
  `tools/store` by stage and rename, once, and never changed after; it is
  not an entry, so the cap, trimming and shared-store R39's sizes don't
  count it. A checkout keeps the seed tree it was created on until its
  instance is removed. Publishing a seed tree removes each other seed tree
  no instance uses, and prune removes one too (R31).
- **R10:** A new checkout instance downloads nothing and builds nothing the
  store has. Acceptance: on the seed tree's commit, its first `make build`
  compiles no object and builds no target build, and its first
  `scripts/check --all` compiles no test object.
- **R11:** A step sees each vendor folder of its checkout's pins read-only
  at `/os/<package dir>/src`, and `tidy-cache/` writable at `/tidy-cache`,
  where shared-store R10 and R48 mount them. A change of the checkout's
  pins replaces no container.

### Gate copies and child worktrees

- **R12:** A gate copy (`VIBES_GATE_CHECKOUT` set, rules-bite's too) runs
  every step in its checkout's instance. Its steps see the copy's files at
  `/os`, never the checkout's, and see the checkout's build tree through an
  overlay whose upper layer is the work volume's `gate/` folder, emptied
  when a gate copy's run starts. Acceptance: shared-store R30's.
- **R13:** A child worktree is one whose folder is
  `<P>/.vibes/<name>/audit` or `<P>/.vibes/<name>/check-all`, where `<P>`
  is a checkout of the same repository (the same `git rev-parse
  --git-common-dir`) and not itself a child worktree. Its instance is its
  parent checkout's, `<P>`'s. Any other worktree, such as
  `.vibes/workers/<k>` or `.vibes/<task>/base`, is a checkout with an
  instance of its own.
- **R14:** A child worktree's steps see its own files at `/os` and its
  parent's build tree through an overlay whose upper layer is the work
  volume's `audit/` or `check-all/` folder, after its name, emptied when
  its run starts. Its runs never change the parent's `obj/`. The parent's
  build tree may change while a child's or a gate copy's overlay is
  mounted over it; as ADR 0005's consequence says, what the child or copy
  then sees of a changing file is undefined, but nothing crashes.
- **R15:** A child worktree's run creates no container, volume or image
  when its parent's instance runs and its Dockerfile builds the image that
  instance runs. Otherwise it creates or replaces only its parent's (R3,
  R4).
- **R16:** When a run needs a fixed folder another run is using, or needs
  its instance's container replaced while another command's steps (any
  step, `make shell` included) run in it,
  or needs a seed tree being built (R9), it prints `waiting for <what>: in
  use by <script> (pid <n>)` once, where `<what>` is the folder, container
  or seed tree and `<script>` and `<n>` are the other run's, and goes on
  once that run lets it go. A holder whose process is no longer running,
  such as after `kill -9`, a closed terminal or a Docker Desktop restart,
  has let it go, and the folder is emptied as R26 says. Acceptance: a run
  started after a holder was killed with `kill -9` goes on without waiting.

### The sandbox

- **R17:** Each checkout instance's container holds the union of the
  capabilities its steps need, `CAP_SYS_ADMIN` and `CAP_NET_ADMIN`
  included, and runs under a seccomp profile that is Docker's default
  profile at 29.9.3 with `pivot_root` added to its `CAP_SYS_ADMIN` group,
  kept in the project, never `seccomp=unconfined` (source:
  research/bwrap-in-docker.md). The sandbox is `bwrap` 0.9.0, which has no
  overlay option, so the setup mounts a step's overlays before starting it
  (same source). No step holds `CAP_SYS_ADMIN`. Every process in the
  container runs in a step's sandbox but its idle first process and each
  step's sandbox setup, which mounts the step's overlays and starts its
  sandbox, and runs only the image's sandbox wrapper, no project code: the
  VM's cgroup2 mount has no `nsdelegate`, so a process holding
  `CAP_SYS_ADMIN` there could lift the container's own limits (source:
  research/per-step-pids.md). The
  shared instance's steps run as root with Docker's default set, as
  today's networked containers do, unsandboxed; R18 to R25 are about
  checkout instances' steps.
- **R18:** Each step runs in a PID namespace of its own: it sees only its
  own processes, a signal it sends reaches none outside it, and when its
  first process ends every process it started ends, one left behind by
  `setsid` or `nohup` included (bwrap's `--die-with-parent`; source:
  research/bwrap-in-docker.md). Acceptance: a step running `kill -9 -1`
  ends only its own processes, and a step running beside it and the
  container go on; a `setsid sleep` a step leaves is gone when it ends.
- **R19:** Each step has a `/tmp` of its own, empty, in memory, seen by no
  other step, and gone when it ends; a bats file given
  `--tmpfs /tmp:exec,size=2g` today gets one of 2 GB that allows exec.
- **R20:** Each step sees the same paths read-only and writable as in
  today's container, with the run volume's `/report` replaced by the work
  volume's folder for it (R26). Outside those mounts it sees the image's
  files as a fresh container does: writable, as the image has them when
  the step starts, private to the step, and gone when it ends, so
  `/var/tmp`, `/root` and `/etc` are never shared between steps or kept
  after one. A step sees `/proc/sys` read-only, so a root step with no
  capabilities can't change the container's sysctls (source:
  research/bwrap-in-docker.md). Acceptance: a read-only step's write to `/os` fails with
  `EROFS`, and so does a locked-down step's to `/os/build/obj` or
  `/store`; a mutation step's write to `/os/build/obj` succeeds; a file a
  step writes in `/var/tmp` is not there for a step beside it or after it.
- **R21:** Each of a step's five capability sets (bounding, permitted,
  effective, inheritable and ambient, the `CapBnd`, `CapPrm`, `CapEff`,
  `CapInh` and `CapAmb` lines of `/proc/self/status`) equals that set in
  its today's container. The bounding, permitted and effective sets are:
  the process helper's tests `CAP_SETUID`, `CAP_SETGID` and `CAP_SETPCAP`
  before their own `setpriv`; the device folder tests `CAP_CHOWN`;
  `udev_tests_as_display` none; the other read-only steps the nine of
  `KEPT_CAPS`; `dev_obj`'s steps Docker's default set and `CAP_NET_ADMIN`;
  every other step Docker's default set.
- **R22:** Each step runs as the user of its today's container: root, or
  for `udev_tests_as_display` the `display` identity's uid and gid from
  `config/identities.kdl`. Every step whose today's container has
  `no-new-privileges` runs with `no_new_privs` set; the other checkout
  instance steps may have it set too (bwrap sets it for every step; source:
  research/bwrap-in-docker.md).
- **R23:** A mutation step has at most 4,096 processes and threads at once
  and runs on at most four processors, or all the engine has when fewer. A
  mutant that forks without end fails to fork past the limit, and every
  other step, in this instance or another, can still start processes. The
  limit is a pids cgroup of the step's own, made by its sandbox setup
  inside the container's cgroup namespace; it holds for root and counts
  threads, and the step sees `/sys/fs/cgroup` read-only, so it can't raise
  its limit or leave its cgroup. `RLIMIT_NPROC` is not used, as it
  exempts root and holders of `CAP_SYS_ADMIN`. A container
  `--pids-limit`, if set, is at least the most mutation steps that run at
  once times 4,096, plus room for every other step (source:
  research/per-step-pids.md).
- **R24:** A step in a checkout instance has no network but a loopback of
  its own, shared with no other step. `CAP_NET_ADMIN` acts only on that.
  `make shell` is a step too, so it has no network, as no checkout
  instance does (R2), where today's has Docker's default network.
- **R25:** Each guarantee of R17 to R24 has a bats test that fails when the
  guarantee breaks: a fork bomb in a mutation step is contained while
  another step forks; a read-only step can't write `/os`; the helper tests
  hold only their three capabilities; the device folder tests only
  `CAP_CHOWN`; the display tests run as `display` with none; no step holds
  `CAP_SYS_ADMIN`; `/tmp` and `/var/tmp` aren't shared; `kill -9 -1` stays
  in its step; a leftover process ends with its step; a step can't write
  `/proc/sys` or raise its `pids.max`; no checkout instance's step reaches
  the network.

### Fixed folders

- **R26:** A work volume holds only the folders `obj/`, `scratch/`,
  `mutants/`, `coverage/`, `reports/`, `gate/`, `audit/` and `check-all/`,
  and the sandbox's own files. A run here is a `scripts/check` or
  `scripts/audit` run. Each kind of run uses its own folders:
  a run in the checkout itself `obj/` and `scratch/checkout/`; a gate copy
  `gate/` and `scratch/gate/`; a check-all worktree `check-all/` and
  `scratch/check-all/`; an audit worktree `audit/` and `scratch/audit/`;
  and an audit, wherever it runs, also `mutants/`, `coverage/` and
  `reports/`. A run empties each folder it uses but `obj/` when it starts,
  and holds it (R16) until it ends; `obj/` is the checkout's build tree,
  never emptied or held, and gone only with the volume (R30). So a gate run never waits for
  an audit or check-all run, nor they for it. Every other command (make
  targets, `make shell`, `scripts/test-one`, `scripts/tidy-one`) holds no
  fixed folder: it uses `obj/` as today, and a scratch folder of its own
  under `scratch/own/`, made when it starts and removed when it ends or,
  if its process is gone, by the next command that finds it; nothing waits
  for it. No run makes a volume. Acceptance: `scripts/check` in a checkout
  where `make shell` is open runs without printing R16's line.
- **R27:** The C mutation tests mutate one program at a time, each
  overwriting the last in `mutants/`, with `mull-runner --workers` set to
  the step's processors (R23). `MULL_JOBS` is no longer read. Each
  program's result lines and pass record are byte for byte as today.
- **R28:** The Python mutation tests keep mutmut's copies in the work
  volume's `mutants/`, never in the checkout's folder, with the same score
  line as today.
- **R29:** Shell coverage writes kcov's parts in `coverage/`, and the
  merged report to `build/coverage/shell` and its summary line as today.
  Its shards run as steps, at most 6 at once, and no shard writes a copy of
  the checkout or of a build tree to Docker's disk; when the design can't
  show that for a shard, that shard runs alone.

### Removal and cleanup

- **R30:** `make clean` removes `build/` and the checkout's container and
  volume; `make distclean` does the same. In a child worktree, both remove
  its `build/`, empty its folder in the parent's work volume, and remove
  nothing on Docker.
- **R31:** `make prune-checkouts` removes the container and volume of each
  checkout instance whose checkout name is no live worktree's of this
  repository, each seed tree no instance uses, and vendor folders as
  shared-store R36 says but that a vendor folder in use is one a running
  step sees or one in the pins of a live checkout, printing
  `container <name>`, `volume <name>` and `seed <commit>` for each. When
  it can't tell which vendor folders running steps see, it removes none,
  prints `prune-checkouts: cannot list the running steps' vendor folders,
  so no vendor folder is removed` on stderr, does the rest, and exits 1 at
  the end, in place of R36's message about the containers' mounts. It never removes the shared instance, a live
  checkout's instance, or a name it doesn't know, which it reports as
  shared-store R37 says. `DRY_RUN` works as before.
- **R32:** `scripts/check-cleanup` in a gate copy or child worktree empties
  the folder its run used and removes nothing on Docker. In a linked
  worktree that is neither, it removes that checkout's container and
  volume and drops its `tidy-cache/` list, as shared-store R8 did; in the
  main checkout it removes nothing.
- **R33:** No script, make target or test touches another checkout's
  instance, the shared instance's container (but to create, start or
  replace it, R1, R3 and R4, or run steps in it), or
  any Docker resource not named `softwareforliberty-solibre-os-…`.
- **R34:** A script that ends, on every exit path, leaves no process of its
  steps running in an instance, and ends with the status shared-store R6
  says. Acceptance: after an INT to `scripts/check --all` mid-run, the
  container runs only its idle first process.
- **R35:** `scripts/migrate-store`, its tests, shared-store R29's clean-up
  of the base's layout, and `scripts/tree-volume.sh`'s volumes are
  removed. Nothing makes a name of the old layout: the `-build-obj…`,
  `-gate…`, `-run-…` and `-tree-…` names, or a container named by
  `container_name`.

### Smoke runs

- **R36:** The smoke runs (`scripts/smoke-test.sh`, `smoke-display`) boot
  their guests in QEMU on the host, as today; smoke-display's screen
  comparisons, which run in a container today, run as steps in the
  checkout instance.

### Existing requirements

- **R37:** shared-store's requirements hold, but for these, which this
  spec replaces: R3 and R4's lists without `migrate-store` and
  `tree-volume.sh`; R4's throwaway things without containers and volumes;
  R1 and R47's "before a container starts" read as "before a step runs";
  R8 by R32; R9 by R26 to R29; R10, R11 and R48's mounts by R11; R29 and
  R40 by R35; R30 by R12; R32 by R12 and R13; R36's in-use test and its
  mounts message, R37 and R39's names by R31 and Interfaces; R7 by R6.
  Docker's disk, for the floor, is measured in a running instance; with
  none running, only the host disk is.
- **R43:** These requirements of earlier specs are replaced too, and each
  of those specs gets a change log row naming this task and the
  requirements it replaces:
  - gate-speed R8's new container per test and per check that needs the
    build objects volume, and its gate container, by R2 and R5; R13's
    container per bats file by R29; R15's container names by R2, R5 and
    R35; R9's "container and build objects volume" read as the checkout
    instance and its build tree.
  - parallel-checkouts R5's suffix-free names in the main checkout and
    R6's names with S by R2 and R42; R15 and R16 by R30; R17's orphaned
    volumes and images by R31.
  - test-scaffolding R20's read-only `--network none` containers with
    their caps by R17 to R22; R30's `myfoss-os-build-obj$S` volume by R8,
    with its `gate-<id>` folder kept (Definitions, Checkout name).

### The amd64 checks

- **R38:** The audit keeps both amd64 checks, with result lines as today.
  `scripts/build-image.sh` builds the amd64 image,
  `softwareforliberty-solibre-os-dev-amd64:<h>` with R6's `<h>`, on the
  host right after the dev image, as today, and `amd64 image` checks that
  build. The shared instance then has `tools/store` publish that image's
  root filesystem into the store at `amd64/<h>/` by stage and rename, once
  per `<h>`, shared by every checkout with the same `<h>`, creating no
  container (R5); like a seed tree it is not an entry (R9). The amd64
  image is removed with the dev image of the same `<h>` (R6), and
  `amd64/<h>/` with it, and by nothing else. `amd64 tools` runs as a step in the
  checkout instance, inside `amd64/<h>/` seen read-only, whose x86-64
  programs run through the Docker Desktop VM's binfmt_misc handler, Rosetta
  or QEMU, whichever the VM picks, with no `--platform linux/amd64`
  container (source: research/amd64-binfmt.md, research/bwrap-in-docker.md).
  No networked container is given the Docker socket.

### Documents

- **R39:** The README's "Several checkouts at once", and every developer
  doc that describes the Docker layout, give the instances' names, the work
  volume's folders, child worktrees and gate copies, and how clean and
  prune remove an instance, and drop the run, tree and short-lived
  container names and migrate-store's paragraph.
- **R40:** A new decision record says why steps share one container with
  `CAP_SYS_ADMIN`, sandboxed per step, and that the threat is runaway
  mutants and test bugs, not hostile code. A new record supersedes 0005,
  answering its objection to overlayfs inside a container that holds
  `CAP_SYS_ADMIN`; another extends 0006 to name seed trees and
  `amd64/<h>/` as things of the store that only `tools/store` writes and
  that are not entries. Neither 0005 nor 0006 is rewritten but for 0005's
  `Status: superseded by <number>`.
- **R41:** `docs/README.md` lists this spec and the new records, marks
  0005 superseded, and marks `docs/specs/fewer-audit-containers/` as
  overtaken by this task. `GLOSSARY.md` gets this task's terms (Instance,
  Shared instance, Checkout instance, Work volume, Seed tree, Step,
  Sandbox, Gate copy, Child worktree with parent checkout), gives Store and
  Work volume their new names and contents, drops Run volume, and drops
  migrate-store from Vendor folder's _Avoid_.

### Docker names

- **R42:** Every Docker container, volume and image of the project is
  named with the prefix `softwareforliberty-solibre-os`, never `myfoss-os`,
  wherever a name is formed or matched (Scope). Nothing is migrated from
  the old names.

## Interfaces

**Names on Docker:**

| Name | What |
| --- | --- |
| `softwareforliberty-solibre-os-shared` | the shared instance's container |
| `softwareforliberty-solibre-os-store` | the shared instance's volume, the store, with its seed trees at `seed/<commit>/` and root filesystems at `amd64/<h>/` |
| `softwareforliberty-solibre-os-<checkout name>` | a checkout instance's container and its work volume, such as `softwareforliberty-solibre-os-main` |
| `softwareforliberty-solibre-os-dev:<h>` | the dev image (R6) |
| `softwareforliberty-solibre-os-dev-amd64:<h>` | the amd64 image (R38) |

**Work volume folders:** `obj/` (the build tree's upper layer), `scratch/`
(steps' disk scratch, a folder per kind of run, and `own/` for other
commands), `mutants/`, `coverage/`,
`reports/`, `gate/`, `audit/`, `check-all/` (R26).

**Settings:** `MULL_JOBS` is gone. Every other setting and command keeps
its form; `scripts/migrate-store` is gone.

**Messages:** R31's lines; R16's line; R9's `no seed tree of master` line; every other script keeps its output
where a test matches it.

## Quality requirements

- **Q1:** With the shared instance up and one checkout's instance created,
  `scripts/check --all` and then `scripts/audit` leave exactly 3 containers
  and 3 volumes of the project, and `docker events` over both runs shows no
  creation event.
- **Q2:** Creating a second checkout's instance writes at most 50 MB to
  Docker's disk, and its first `make build` on the seed tree's commit at
  most 500 MB to its work volume; both are measured and reported, with
  the seed tree's size.
- **Q3:** A gate run with nothing changed, in a gate copy, takes at most
  10% longer than at `11ca0ae3` (median of three warm runs).
- **Q4:** The audit's wall time is measured and reported against 2,276 s;
  it may be slower.

## Constraints

- Vendor sources are never modified; the project adapts through build
  config and shims in `src/`.
- Docker Desktop on macOS (Apple silicon), Docker 29.9.3, volumes in its
  Linux VM; GNU Make 3.81 on the host and 4.3 in the image.
- POSIX sh and Bash as the scripts use today; `bwrap` and `setpriv` from
  Ubuntu 24.04's packages, pinned as the Dockerfile pins the rest.
- The Dockerfile's bumped `libssl-dev` and `fdisk` pins are committed
  first, on their own.
- Check `df -h /System/Volumes/Data` before heavy runs; run check-all and
  the audit one at a time.
- The gate, the audit and `make run` pass at the end; the gate at every
  commit.

## Assumptions

- vibes 0.9.9 makes its audit and slow-test worktrees at
  `.vibes/<name>/audit` and `.vibes/<name>/check-all` in the checkout it
  runs from (`skills/vibe/SKILL.md`, Phases 6 and 7), so R13 matches them
  by path.
- `bin/rules-bite` sets `VIBES_GATE_CHECKOUT` (commit-gate skill, "Checking
  a copy"), so its copies are gate copies (R12).
- `make run` and `make run-direct` keep running QEMU on the host.
- The shared container fetches with `get.sh`'s tools only, so a
  checkout's own image isn't needed there (R1).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
