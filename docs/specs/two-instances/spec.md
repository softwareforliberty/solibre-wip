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
  `scripts/smoke-display.sh`, `scripts/vendor-folders.sh`,
  `scripts/gate-folder.sh`, `scripts/checkout-id.sh`,
  `scripts/apt-pin-versions`, `scripts/scan-dev-image`, and their bats
  tests.
- Every place a Docker name is formed or matched, for R42: the Makefile's
  `VOLPFX`, `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`,
  `scripts/breaches/`, the Dockerfile's image title label, and their tests.
- Deleting `scripts/migrate-store`, its tests and the old-layout handling.
- The Dockerfile's packages for the sandbox (`bwrap`, `setpriv`), and the
  checkout instances' seccomp profile (R17).
- `README.md`, `docs/README.md`, `GLOSSARY.md`, new decision records
  superseding 0005 and extending 0006, and change log rows in the
  gate-speed, gate-speed-2, filesystem-hierarchy, parallel-checkouts,
  test-scaffolding and dev-image-scan specs (R43).

**Out of scope:**

- Other projects' Docker resources (spindly, backend, trakkie, libreos, the
  b5 to b7 caches).
- What `scripts/scan-dev-image` checks, and that no CVE check runs in the
  gate or the audit, only on request (dev-image-scan R1, R3), but where
  R46 says.
- Removing the shared instance: no command does it (by hand, as the store
  is today).
- What any test checks, and what the store, its keys and its cap do
  (shared-store), except where this spec says.
- Vibe 6's work on `vibe/desktop`.
- A time limit on a step: none, as today, so a hung step blocks its run
  as a hung container does now. Today's containers have none, and a
  limit long enough for the slowest check (the audit's mutation tests)
  would catch little else.

## Definitions

- **Checkout name:** for the main checkout, `main-<hash6>`, `<hash6>`
  hashing its folder's resolved path as `scripts/checkout-suffix.sh` does a
  linked worktree's, such as `main-1a2b3c`, so each clone's main checkout
  has its own; for a linked worktree, its suffix
  (`scripts/checkout-suffix.sh`) without the leading `-`, such as
  `better-infra-1a2b3c`.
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
- **Shared scratch folder:** a folder of a step of the shared instance in
  the shared container's own file system, never in the store, removed on
  every exit path of the script that made it.

## Requirements

### Instances

- **R1:** The shared instance is the container
  `softwareforliberty-solibre-os-shared` and the volume
  `softwareforliberty-solibre-os-store`. Its container has Docker's default network and
  mounts the store read-write. It is the only container of the project with
  a network.
  It runs the dev image of `master` head's Dockerfile and `docker/` (R6's
  `<h>` of those inputs); a run that needs the shared instance and finds it
  running another image replaces it (R4). With no `master`, it runs the
  image of the checkout that creates it, and a later run that finds a
  `master` replaces it only when `master`'s `<h>` differs from the image's.
  When `master`'s image fails to build and a shared container exists, the
  run keeps that container on the image it runs, printing `shared
  instance: master's image does not build; keeping <tag>` once, and goes
  on; with no shared container it fails. No setting points `master` at
  another commit. The one exception: when `master` head's `docker/instance/`
  lacks `capabilities` or `seccomp.json`, the inputs of the sandbox labels
  `org.solibre.capabilities` and `org.solibre.seccomp` (R6), which happens
  only while `master` predates this task, `master`'s image is not built
  and the shared instance runs the image of the run's tree instead (R4's:
  a child worktree's or gate copy's own), printing `shared
  instance: master's image predates instances; using <tag>` once, and the
  seed tree starts empty (R9).
- **R2:** A checkout's instance is the container
  `softwareforliberty-solibre-os-<checkout name>` and the volume of the
  same name, its work volume. Its container runs with `--network none`, and
  mounts the checkout's folder, its work volume and the store, and nothing
  of another checkout. A step's `/os` is the checkout's folder, a child
  worktree's (R14) or a gate copy's (R12); a gate copy's files reach the
  instance without replacing its container. Its container and work volume
  each name, in a label set when they are created, the checkout's folder
  they belong to, as its resolved path (the path the checkout name
  hashes). A script or make target that finds its checkout name's
  container or work volume labelled with another folder, such as a
  checkout's whose path hashes the same, neither uses, replaces nor removes it: it prints
  `instance: <name> belongs to <folder>; make prune-checkouts removes it
  once that folder is gone` and exits 1, having run no step and changed
  nothing of the checkout's own (`make clean` keeps its `build/`).
- **R3:** A script or make target that needs an instance whose container is
  missing creates it, and the shared instance first when that's missing;
  one whose container is stopped, such as after Docker Desktop restarts, is
  started again with its volume as it was. Two runs that need a missing
  instance at once both go on, with one container.
- **R4:** A container is replaced only when the image it runs is not the
  image the Dockerfile of the run's tree builds now (R6): the checkout's,
  or a child worktree's or gate copy's own (R15), or for the shared
  instance the image R1 names (R6), and a replacement keeps
  its volume. Nothing else creates, replaces or removes an instance's
  container or volume but R30 to R32.
- **R5:** No script, make target or step creates any container or volume
  other than the instances'. Everything that runs in a container today
  runs as a step, by `docker exec` into an instance: the gate's checks and
  bats files (`gate_container`, `dev`, `dev_obj`, `bats_in_parallel`),
  every audit check, `scripts/test-one`, `scripts/tidy-one`, every make
  recipe step (`make shell` by `docker exec -it`), `fill-vendor`,
  `disk-floor`, `check-cleanup`, `prune-checkouts`, `trim-store`,
  smoke-display's comparisons, `scripts/apt-pin-versions` (R45) and
  `scripts/scan-dev-image` (R46), with no exception.
  Now: mutation-scope R36.
- **R6:** The dev image is built on the host by `scripts/build-image.sh`,
  from the checkout's Dockerfile and `docker/`, and tagged
  `softwareforliberty-solibre-os-dev:<h>`, where `<h>` is the first 12 hex
  digits of the SHA-256 of those inputs. Checkouts whose inputs match share
  one image; a checkout that changes them builds its own. When a run needs
  the shared instance and no image of `master`'s `<h>` exists, outside
  R1's exception, `scripts/build-image.sh` builds it first, the same way, from `master`
  head's Dockerfile and `docker/` (`git archive`), never the checkout's
  files. A dev image no
  instance's container runs any more is removed when the next image is
  built, as shared-store R7 says, and on each `make prune-checkouts` without
  `DRY_RUN` (R31), and the amd64 image of the same `<h>` with it, and an amd64 image whose `<h>` no container's dev image has (R38);
  Docker's build cache is never pruned.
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
  commit, with the image it runs (R1) and by that commit's own recipe, its
  Makefile's `_seed` target, before the new instance's first step
  runs; a run needing the same seed tree meanwhile waits as R16 says.
  The build is offline: one step in a sandbox (R17) with no network,
  which sees the commit's files at `/os`, the vendor folders of its pins
  read-only and the store as a `make build` step of a checkout does
  (R20); a build that needs the network fails, as in a checkout. Vendor
  fetches for it run before it, as R7 says. When
  there is no `master`, its head has no `_seed` target, R1's exception
  applies, or its seed tree's build fails, the instance starts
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
  `scripts/check --all`, and the first `scripts/check` of a gate copy of
  that commit, build nothing: no object, test object, library or generated
  header.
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
  `<P>/.vibes/<name>/audit`, `<P>/.vibes/<name>/check-all` or
  `<P>/.vibes/<name>/base` (a tree of the base commit, to compare a failure
  against), where `<P>`
  is a checkout of the same repository (the same `git rev-parse
  --git-common-dir`) and not itself a child worktree. Its instance is its
  parent checkout's, `<P>`'s. Any other worktree, such as
  `.vibes/workers/<k>`, is a checkout with an instance of its own.
- **R14:** A child worktree's steps see its own files at `/os` and its
  parent's build tree through an overlay whose upper layer is the work
  volume's `audit/`, `check-all/` or `base/` folder, after its name, emptied when
  its run starts. Its runs never change the parent's `obj/`. The parent's
  build tree may change while a child's or a gate copy's overlay is
  mounted over it; as ADR 0005's consequence says, what the child or copy
  then sees of a changing file is undefined, but nothing crashes. The
  README says so: do not run gates or steps in the parent checkout while
  an audit or a check-all child runs, as its view goes stale when the
  parent's `obj/` changes underneath it.
- **R15:** A child worktree's run creates no container, volume or image
  when its parent's instance runs and its Dockerfile builds the image that
  instance runs, and the shared instance runs the image R1 names for it.
  Otherwise it creates or replaces only its parent's instance and the
  shared instance's container (creating the shared instance's volume too
  when it is missing, R3), and builds only its own tree's image and
  `master`'s (R1, R3, R4, R6).
- **R16:** When a run needs a fixed folder another run is using, or needs
  its instance's container replaced while another command's steps (any
  step, `make shell` included) run in it,
  or needs a seed tree being built (R9), or an image another run is
  building or a container another run is creating, it prints `waiting for
  <what>: in use by <script> (pid <n>)` once, where `<what>` is the
  folder's path, the container's name, `seed tree <commit>`, `the seed
  trees` (while one is pruned) or `the dev images`, and `<script>` and `<n>` are the other run's, and goes on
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
  container runs in a step's sandbox but its idle first process, each
  step's sandbox setup, which mounts the step's overlays and starts its
  sandbox, and the sandbox tests (R25); these run only the image's sandbox
  wrapper and its tests, no code of a checkout: the
  VM's cgroup2 mount has no `nsdelegate`, so a process holding
  `CAP_SYS_ADMIN` there could lift the container's own limits (source:
  research/per-step-pids.md). The
  shared instance's container holds the same capabilities and runs under
  the same seccomp profile as a checkout instance's, and keeps its
  network (R1). Its seed build (R9) is a sandboxed step, which R18 to R20
  and R24 cover as a checkout instance's step, holding Docker's default
  set as root. Its other steps (vendor fetches, scans, R45's apt and store
  maintenance) keep the network and run as root, unsandboxed, as today's
  networked containers do, but holding only Docker's default set: no
  process of the shared container holds `CAP_SYS_ADMIN` but its idle
  first process, the sandbox setup and its sandbox tests (R25), which run
  only the image's code, as in a checkout instance. R21 to R23 and R25's other tests
  are about checkout instances' steps.
- **R18:** Each step runs in a PID namespace of its own: it sees only its
  own processes, a signal it sends reaches none outside it, and when its
  first process ends every process it started ends, one left behind by
  `setsid` or `nohup` included (bwrap's `--die-with-parent`; source:
  research/bwrap-in-docker.md). Acceptance: a step running `kill -9 -1`
  ends only its own processes, and a step running beside it and the
  container go on; a `setsid sleep` a step leaves is gone when it ends.
- **R19:** Each step has a `/tmp` of its own, empty, in memory, seen by no
  other step, and gone when it ends, in which a root step can make and open
  device nodes as in today's container's; a bats file given
  `--tmpfs /tmp:exec,size=2g` today gets one of 2 GB that allows exec.
  Now: mutation-scope R36.
- **R20:** Each step sees the same paths read-only and writable as in
  today's container, with the run volume's `/report` replaced by the work
  volume's folder for it (R26). Outside those mounts it sees the image's
  files as a fresh container does: writable, as the image has them when
  the step starts, private to the step, and gone when it ends, so
  `/var/tmp`, `/root` and `/etc` are never shared between steps or kept
  after one. A step that sees `/store` writable still sees its `seed/` and
  `amd64/` read-only, as only `tools/store` in the shared instance writes
  them (R9, R38). A step sees `/proc/sys` read-only, so a root step with no
  capabilities can't change the container's sysctls (source:
  research/bwrap-in-docker.md). Acceptance: a read-only step's write to `/os` fails with
  `EROFS`, and so does a locked-down step's to `/os/build/obj` or
  `/store`; a mutation step's write to `/os/build/obj` succeeds, and to
  `/store/seed` fails with `EROFS`; a file a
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
  `CAP_SYS_ADMIN`; `/tmp` and `/var/tmp` aren't shared; a root step makes
  and opens a device node in `/tmp`; a mutation step can't write
  `/store/seed`; `kill -9 -1` stays
  in its step; a leftover process ends with its step; a step can't write
  `/proc/sys` or raise its `pids.max`; no checkout instance's step reaches
  the network; the shared instance's seed build step reaches no network
  and can't write `/store/seed`; and its unsandboxed steps hold no
  `CAP_SYS_ADMIN`. These sandbox tests live under `docker/`, so they are
  part of the image, and run inside a checkout instance's container, or
  the shared instance's for its three, each set started by one `docker
  exec`, which starts their steps, two at once where a test needs it. Two host tests, in `tests/host/`, run on the host under
  bats-core: no creation event while the sandbox tests run, and the
  project's containers and volumes the same after them as before. A host
  test runs only `docker` commands, bats and shell builtins, and writes
  only under bats' own temporary folder (`BATS_TEST_TMPDIR`), which bats
  creates and removes. A full run (`scripts/check --all`) runs the host
  tests as its check `sandbox`, and the host tests start the sandbox
  tests; the check has a result line like the run's other checks, so check-all and the audit, which runs the full run, run
  them too; the per-commit run (`scripts/check`) doesn't, and the gate's
  bats files and the audit's shell coverage leave out `tests/host/` and
  the sandbox tests' folder (R43). When `bats` isn't on the host's `PATH`,
  the `sandbox` check fails, printing `bats-core not found: brew install
  bats-core`, and the run's other checks run as usual.
  Now: mutation-scope R26, R36.
  Now: lint-test-caches R17.

### Fixed folders

- **R26:** A work volume holds only the folders `obj/`, `scratch/`,
  `mutants/`, `coverage/`, `reports/`, `gate/`, `audit/`, `check-all/`,
  `base/` and `cppcheck/`, and the sandbox's own files. A run here is a `scripts/check` or
  `scripts/audit` run. Each kind of run uses its own folders:
  a run in the checkout itself `obj/` and `scratch/checkout/`; a gate copy
  `gate/`, `scratch/gate/` and `cppcheck/`, which its steps see as
  `/os/build/cppcheck`, cppcheck's cache (gate-speed R2); a check-all worktree `check-all/` and
  `scratch/check-all/`; a base worktree `base/` and `scratch/base/`; an
  audit worktree `audit/` and `scratch/audit/`;
  and an audit, wherever it runs, also `mutants/`, `coverage/` and
  `reports/`. A run empties each folder it uses but `obj/` and `cppcheck/`
  when it starts, and holds it (R16) until it ends; `obj/` is the
  checkout's build tree, never emptied or held, and gone only with the
  volume (R30), and `cppcheck/`, held with `gate/`, is kept until the
  volume goes. So a gate run never waits for
  an audit or check-all run, nor they for it. Every other command (make
  targets, `make shell`, `scripts/test-one`, `scripts/tidy-one`) holds no
  fixed folder: it uses `obj/` as today, and a scratch folder of its own
  under `scratch/own/`, made when it starts and removed when it ends or,
  if its process is gone, by the next command that finds it; nothing waits
  for it. No run makes a volume. Acceptance: `scripts/check` in a checkout
  where `make shell` is open runs without printing R16's line.
  Now: mutation-scope R18.
  Now: lint-test-caches R19.
- **R27:** The C mutation tests mutate one program at a time, each
  overwriting the last in `mutants/`, with `mull-runner --workers` set to
  the step's processors (R23). `MULL_JOBS` is no longer read. Each
  program's result lines and pass record are byte for byte as today.
  Now: mutation-speed R3 (up to two programs at once).
- **R28:** The Python mutation tests keep mutmut's copies in the work
  volume's `mutants/`, never in the checkout's folder, and see the checkout
  read-only, so a mutant of a tool that deletes files can't delete the
  checkout's own; with the same score
  line as today.
  Now: mutation-scope R24.
  Now: lint-test-caches R19.
- **R29:** Shell coverage writes kcov's parts in `coverage/`, and the
  merged report to `build/coverage/shell` and its summary line as today.
  Its shards run as steps, at most 6 at once, and no shard writes a copy of
  the checkout or of a build tree to Docker's disk; when the design can't
  show that for a shard, that shard runs alone.
  Now: mutation-scope R26.
  Now: lint-test-caches R16, R19.

### Removal and cleanup

- **R30:** `make clean` removes `build/` and the checkout's container and
  volume; `make distclean` does the same. In a child worktree, both remove
  its `build/`, empty its folder in the parent's work volume, and remove
  nothing on Docker.
- **R31:** `make prune-checkouts` removes the container and volume of each
  checkout instance whose labelled folder (R2) is no live checkout's, of
  any clone: the folder is gone, or is no longer the top of a git
  worktree whose checkout name is the instance's; one with no such label
  goes when its checkout name is no live worktree's of this repository.
  It also removes each seed tree no instance uses, and vendor folders as
  shared-store R36 says but that a vendor folder in use is one a running
  step sees or one in the pins of a live checkout of any clone, and the
  clang-tidy cache keeps the lists of main, this repository's live
  worktrees and each live checkout of any clone, printing
  `container <name>`, `volume <name>` and `seed <commit>` for each. When
  it can't tell which vendor folders running steps see, it removes none,
  prints `prune-checkouts: cannot list the running steps' vendor folders,
  so no vendor folder is removed` on stderr, does the rest, and exits 1 at
  the end, in place of R36's message about the containers' mounts. It never removes the shared instance, a live
  checkout's instance, or a name it doesn't know, which it reports as
  shared-store R37 says. `DRY_RUN` works as before.
- **R32:** `scripts/check-cleanup` in a gate copy or child worktree empties
  the run's view (`gate/`, `audit/` or `check-all/`), once no run or
  command holds it, and removes nothing on Docker; the files a gate copy
  streamed into its scratch folder stay until the next run of that kind
  empties them (R26). A child worktree leaves no clang-tidy list of its
  own to drop, since `scripts/check` there names the cache's owner as the
  parent checkout, as a gate copy does (shared-tidy-cache R4). In a linked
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
  Now: smoke-speed R4.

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
    instance and its build tree; R3's "every other bats file" and R13's
    bats files without `tests/host/` and the sandbox tests' folder, which
    R25's `sandbox` check runs in the full run only; R11's container of its
    own for each `make_noop_build` shard by R5 and R19, each shard a step
    with its own `/tmp`.
  - gate-speed-2 R2's container for each static bats job by R5 and R19,
    each job a step as a commit run's are.
  - filesystem-hierarchy R12's container without added capabilities, as
    the checkout instance's container holds `CAP_SYS_ADMIN` and
    `CAP_NET_ADMIN` (R17): read "the container" as each make step, which
    holds Docker's default set (R21), and the build still creates no loop
    device and mounts nothing, the overlays being the sandbox setup's.
  - parallel-checkouts R5's suffix-free names in the main checkout and
    R6's names with S by R2 and R42; R15 and R16 by R30; R17's orphaned
    volumes and images by R31; its out-of-scope line keeping
    `scripts/checkout-id.sh` and its test folders unchanged by R44 (its
    Assumption's `<hash6>` still hashes the path as `checkout-suffix.sh`
    does).
  - test-scaffolding R20's read-only `--network none` containers with
    their caps by R17 to R22; R30's `myfoss-os-build-obj$S` volume by R8,
    and its `gate-<id>` folder and checkout id by R44; the
    "Gate's bats files" definition, and so R14's shell coverage, without
    `tests/host/` and the sandbox tests' folder (R25).
  - gate-speed R13's three shards of `smoke_test.bats` by R49's six;
    test-scaffolding R17's Mull run over every C test program, when
    R47's `MUTATION_PROGRAMS` is set; the 60-second runs of the fuzz
    harnesses that config-service Q2, scene-workers and seat-helper-split
    ask for, when R48's `FUZZ_TIME` is set (unset, they hold).
  - dev-image-scan R5's container of the base image by R45, and with it
    R5's `<current>` (now the newer of the arm64 and amd64 archives'), its
    `-` (now when neither archive has the package) and its failing only
    when the container or apt does (now also on a release mismatch); R2's scans in
    the audit's networked containers by R46, Trivy scanning the dev image's
    saved archive instead of its running file system and pip-audit the
    pinned requirements instead of the installed environment.
  Now: mutation-scope R36.

### The amd64 checks

- **R38:** The audit keeps both amd64 checks, with result lines as today.
  `scripts/build-image.sh` builds the amd64 image,
  `softwareforliberty-solibre-os-dev-amd64:<h>` with R6's `<h>`, on the
  host right after the dev image, as today, and `amd64 image` checks that
  build. The shared instance then has `tools/store` publish that image's
  root filesystem into the store at `amd64/<h>/` by stage and rename, once
  per `<h>`, shared by every checkout with the same `<h>`, creating no
  container (R5); like a seed tree it is not an entry (R9). The amd64
  image is removed with the dev image of the same `<h>` (R6), or when no
  dev image of that `<h>` a container uses is left, and `amd64/<h>/` with
  it, and by nothing else. `amd64 tools` runs as a step in the
  checkout instance, inside `amd64/<h>/` seen read-only, whose x86-64
  programs run through the Docker Desktop VM's binfmt_misc handler, Rosetta
  or QEMU, whichever the VM picks, with no `--platform linux/amd64`
  container (source: research/amd64-binfmt.md, research/bwrap-in-docker.md).
  No networked container is given the Docker socket.
  Now: mutation-scope R36.

### The gate's test folder

- **R44:** Every checkout's gate test folder is `build/obj/tests/gate`,
  the main checkout's included, so `scripts/gate-folder.sh` prints it for
  every suffix; a gate copy and a child worktree have it in their own view
  (R12, R14). `scripts/checkout-id.sh`, which named the main checkout's
  `gate-<id>`, is removed with its tests. The README's commit gate says
  every checkout builds its gate tests there.

### Pins and scans

- **R45:** `scripts/apt-pin-versions` prints what dev-image-scan R5 says,
  in the same form, with `<current>` the newest version (by `dpkg
  --compare-versions`) the Ubuntu archive offers for arm64
  (`ports.ubuntu.com/ubuntu-ports`) or amd64 (`archive.ubuntu.com/ubuntu`
  and `security.ubuntu.com/ubuntu`), in the suites `<codename>`,
  `<codename>-updates` and `<codename>-security`, all four components, and
  `-` when neither architecture's archive has the package. It asks as a
  step of the shared instance, with apt state, cache, source lists and
  configuration of its own in that step's shared scratch folder, so nothing the dev image installed, pinned or configured changes
  the answer. `<codename>` is the shared instance's (`/etc/os-release`);
  when that release's `VERSION_ID` is not the one the Dockerfile's `FROM
  ubuntu:` line names, it prints `apt-pin-versions: the base is
  ubuntu:<v>, the shared instance runs Ubuntu <w>` and exits 1. Otherwise
  the run fails only when the step or apt does.
- **R46:** `scripts/scan-dev-image` keeps its four checks, their result
  lines and its exit status (dev-image-scan R2); each needing the network
  runs as a step of the shared instance. `image vulnerabilities`: the host
  saves the checkout's dev image (R6, built first when missing) with
  `docker image save` and streams it into a shared scratch folder, where
  Trivy scans the archive (`trivy image --input`) with `trivy.yaml` and
  `.trivyignore`.
  `python vulnerabilities`: pip-audit `--strict` checks the checkout's
  `docker/requirements.txt`, the hashed pins the dev image's Python
  environment is installed from, without installing them. `shipped
  vulnerabilities`: the parts list is written to `build/sbom.cdx.json` by a
  step of the checkout instance, as today, and Grype reads it in the shared
  instance. `kernel series` reads kernel.org there. Trivy, Grype and
  pip-audit are those of the image the shared instance runs, `master`'s
  (R1), pinned as today, so a checkout's scanner bump takes effect once it
  is on `master`; no scanner runs in a container of its own.
- **R47:** When `MUTATION_PROGRAMS` is set in the audit's environment, to
  test program names separated by spaces (such as `core/test_path`), the
  audit's C mutation tests mutate only those programs, in the order the
  listing gives them, and the other programs are neither built nor
  mutated; the equivalent-mutant list is still checked against every
  program's source, and the trim still runs. A value that names no listed
  program fails the check with R27's message that no C test program has a
  source to mutate. Unset or empty, every program is mutated as R27 says.
  Now: mutation-scope R8, R13.
- **R48:** When `FUZZ_TIME` is set and not empty in the audit's environment,
  to whole seconds, the audit's fuzz check runs each harness for that long,
  as the Makefile's `FUZZ_TIME` does, which a step's environment doesn't
  carry from the host. Unset or empty, each runs 60 seconds as today.
- **R49:** The gate runs `tests/scripts/smoke_test.bats` as six shards at
  once, each a step of the checkout's instance as gate-speed R11's shards
  are, and the audit's shell coverage splits it into the same six, so the
  six-job pool is not idle behind one long file.
  Now: mutation-scope R26, R36.

### Documents

- **R39:** The README's "Several checkouts at once", and every developer
  doc that describes the Docker layout, give the instances' names, the work
  volume's folders, child worktrees and gate copies, and how clean and
  prune remove an instance, and drop the run, tree and short-lived
  container names and migrate-store's paragraph. The README's host
  prerequisites list bats-core (R25).
  Now: mutation-scope R36.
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
- **R43:** Before a child worktree's audit or gate run makes anything,
  each of its tracked files takes the time of the same path in its parent
  checkout when the parent's index holds the same blob and the parent's
  file has not changed since it was staged (`take_parent_times`,
  `scripts/lib/checkout-times.sh`). Make then keys again only what is
  newer than its key in the parent's build tree, which the child sees
  under its own files (R14). Acceptance: in a child made with `git worktree
  add`, every tracked file but those the parent changed or staged takes
  the parent's time.

## Interfaces

**Names on Docker:**

| Name | What |
| --- | --- |
| `softwareforliberty-solibre-os-shared` | the shared instance's container |
| `softwareforliberty-solibre-os-store` | the shared instance's volume, the store, with its seed trees at `seed/<commit>/` and root filesystems at `amd64/<h>/` |
| `softwareforliberty-solibre-os-<checkout name>` | a checkout instance's container and its work volume, such as `softwareforliberty-solibre-os-main-1a2b3c` |
| `softwareforliberty-solibre-os-dev:<h>` | the dev image (R6) |
| `softwareforliberty-solibre-os-dev-amd64:<h>` | the amd64 image (R38) |

**Work volume folders:** `obj/` (the build tree's upper layer), `scratch/`
(steps' disk scratch, a folder per kind of run, and `own/` for other
commands), `mutants/`, `coverage/`,
`reports/`, `gate/`, `audit/`, `check-all/`, `cppcheck/` (R26).

**Settings:** `MULL_JOBS` is gone. Every other setting and command keeps
its form, and none is added; `scripts/migrate-store` is gone. The
Makefile gains `_seed` (R9), an internal target the seed build runs, not
for developers. `scripts/instance` (fourteen verbs) and
`scripts/apt-archive-versions.sh` are new commands of the scripts, not for
developers; the environment variables `INSTANCE_BUILD_IMAGE`,
`INSTANCE_CLI`, `SMOKE_INSTANCE_LIB` and `APT_OS_RELEASE` are seams for
the tests, and are no settings.

**Messages:** R31's lines; R16's line; R2's `belongs to` line; R9's `no
seed tree of master` line;
R1's `shared instance: master's image does not build` and `shared
instance: master's image predates instances` lines;
R45's release line; every other script keeps its output
where a test matches it.

## Quality requirements

- **Q1:** With the shared instance up, one checkout's instance created and
  no other instance, `scripts/check --all` and then `scripts/audit`, run
  from that checkout through vibes' check-all and audit worktrees (R13),
  leave exactly 2 containers and 2 volumes of the project, and `docker
  events` over both runs shows no creation event.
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
- The Dockerfile's bumped `libssl-dev` and `fdisk` pins are on `master`
  since `8da068cb`, so `master`'s image builds; for a `master` whose image
  doesn't build, R1's fallback is the rule.
- `master` has neither `_seed` nor `docker/instance/` until this task is
  on it, so in this repository the shared instance runs under R1's
  exception and checkouts start empty; the gate, the audit, Q1, Q3, Q4
  and R25 run here as usual. R9's seed build, R10 and Q2 are verified, as
  the task's last measurement, in two linked worktrees of a scratch clone
  of this repository whose `master` is the task's head: the first worktree's instance builds and
  publishes the seed tree, Q2 is measured on the second's, created after,
  and R10 on either. The user's `master` is never moved for it. Both
  worktrees' instances are removed by `make clean` after, their seed tree
  by the next prune (R31), and the scratch clone is deleted; the user's
  next run in this repository puts the shared instance back on the image
  R1 names (R4).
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
- Once this task is on `master`, the shared container needs nothing of a
  checkout's own image (R1): it fetches with `get.sh`'s tools, and R45
  and R46 run `master`'s apt and scanners, with R45's release check
  catching a base the checkout changed. Before then it runs the run's
  tree's image under R1's exception.
- Unattended decision (review round 1): `make prune-checkouts` also collects
  the dev images no container runs, as R6 now says. Not
  chosen: leaving them to the next build, which keeps a stale image
  until some other build happens, possibly never (the brief's four stale
  tags).
- Unattended decision (review round 1): prune keeps the clang-tidy cache
  lists and the vendor pins of every live labelled checkout of any clone
  (R31), over saying the tidy-cache prune knows only this repository's
  worktrees, which costs another clone its cache keys.
- Unattended decision (review round 2): a root file system published
  after its dev image was pruned, in the window between `image_builder
  --amd64` returning and `publish-rootfs` under the image hold, is
  accepted, over taking the image hold across the audit's build or
  re-checking the image on publish: no collection walks it,
  but the window is one build's length, the result is one root file
  system in the store, and the next publish of the same `<h>` replaces it.
- Unattended decision (review round 3): a check-all or audit child lints
  under its parent checkout's name in the shared tidy cache, over dropping
  a list of its own in the cleanup (which asks the shared instance and
  could build an image) or leaving the list for prune; shared-tidy-cache
  R4 then holds with nothing to drop.
- Unattended decision (review round 2): a child worktree's view going
  stale when the parent's `obj/` changes (R14) is documented in the README,
  not made safe, as a safe view would copy or freeze the parent's build
  tree for the length of an audit.
- Unattended decision (review round 1): R32 says the cleanup empties the
  run's view only, over also emptying the scratch folder of a gate copy or
  child, which a later run empties anyway and which would add a second
  hold to the cleanup.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-04 | R25 | The sandbox tests run inside a checkout instance's container, started by one `docker exec`; only the creation-event and container and volume checks run on the host, under bats-core, running only `docker` commands and writing only under a temporary folder | The user's decision, design open question 4 |
| 2026-12-04 | R17 | The sandbox tests join the processes that run outside a step's sandbox | R25's change: they start steps, so they run beside the setup, as image code |
| 2026-12-04 | R39 | The README lists bats-core as a host prerequisite | R25's host tests need it |
| 2026-12-04 | R25 | The sandbox tests live under `docker/`, the host tests in `tests/host/`; the audit runs both as its check `sandbox`, the gate neither; a missing `bats` fails that check with `bats-core not found: brew install bats-core` | spec-reviewer 1 and project-docs-reviewer 1, round 4 |
| 2026-12-04 | R43 | gate-speed R3 and R13 and test-scaffolding's "Gate's bats files" (with R14) leave out `tests/host/` and the sandbox tests' folder | project-docs-reviewer 1, round 4 |
| 2026-12-04 | R25 | A host test writes only under `BATS_TEST_TMPDIR`, which bats creates and removes | spec-reviewer 2, round 4: making a folder needs a tool that isn't a builtin |
| 2026-12-04 | R25, R43 | The `sandbox` check runs in `scripts/check --all` (so in check-all and the audit), not in the per-commit `scripts/check`; a missing `bats` fails only that check | The user's answer to open question 1, round 4 |
| 2026-12-04 | R25 | Says the full run runs the host tests as its check `sandbox`, and the host tests start the sandbox tests | spec-reviewer 1, round 5: "runs both, by the host tests" read as side by side |
| 2026-12-04 | Definitions, R44, R43, Scope | Every checkout, the main one included, builds its gate tests in `build/obj/tests/gate`; `scripts/checkout-id.sh` goes; R43 replaces test-scaffolding R30's `gate-<id>` | The user's answer to design open question 2 (project-docs-reviewer 3, design round 1) |
| 2026-12-04 | R1, R5, R45, R43, Scope | `scripts/apt-pin-versions` runs in the shared instance with a private apt state over both architectures' archives, and is no exception to R1 and R5; R43 replaces dev-image-scan R5 | The user's answer to design open question 1 (project-docs-reviewer 1, design round 1): no container but the instances', ever |
| 2026-12-04 | R1, R5, R46, R43, Scope | `scripts/scan-dev-image` loses its exception: Trivy scans the dev image's saved archive in the shared instance, the other checks run there or in the checkout instance; R43 replaces dev-image-scan R2's containers | The user's decision, design round 1 |
| 2026-12-04 | R43, Scope | R43 also replaces filesystem-hierarchy R12's container without added capabilities (each make step holds Docker's default set; the build still mounts nothing), gate-speed R11's container per `make_noop_build` shard and gate-speed-2 R2's container per static bats job (each a step, R5, R19); Scope names gate-speed-2 and filesystem-hierarchy among the specs given rows | project-docs-reviewer 2 and 7, design round 1 |
| 2026-12-04 | Definitions, R45, R46 | New term Shared scratch folder (the shared container's own file system, never the store, removed on every exit path); R45's apt state and R46's saved image archive live in one | spec-reviewer 1, spec round 6 |
| 2026-12-04 | R46, Assumptions | The scanners are those of the image the shared instance runs, `master`'s; the Assumption on the shared container's image covers R45 and R46 | spec-reviewer 2, spec round 6 |
| 2026-12-04 | R43 | The dev-image-scan entry names R5's `<current>`, `-` and failure rule that R45 changes; the parallel-checkouts entry names its out-of-scope `checkout-id.sh` line, overtaken by R44 | project-docs-reviewer 1 and 2, design round 2 |
| 2026-12-04 | R1, Interfaces, Constraints | When `master`'s image fails to build, a running shared container is kept on its image with a new line, and a run with none fails; no setting redirects `master`; R1 and R9 hold only once the pin bump is on `master` | spec-reviewer 12 and architecture-reviewer 3, spike round 1 (the spike's `SOLIBRE_MASTER_REF`) |
| 2026-12-04 | R4 | The image a container must run is the Dockerfile's of the run's tree, a child worktree's or gate copy's own, matching R15 | architecture-reviewer 2, spike round 1 |
| 2026-12-04 | R9 | The seed tree is built by the commit's own `_seed` recipe; a `master` without one starts checkouts empty | architecture-reviewer 1, spike round 1: a caller's recipe made a seed tree depend on who built it |
| 2026-12-04 | R10 | The acceptance also covers a gate copy's first `scripts/check`, and libraries and generated headers | performance-reviewer 3, spike round 1 |
| 2026-12-04 | R19, R25 | A step's `/tmp` allows device nodes, with a sandbox test | spec-reviewer 14, spike round 1: bwrap's own `/tmp` is `nodev` |
| 2026-12-04 | R20, R25 | A step with a writable store sees `seed/` and `amd64/` read-only, with a sandbox test | security-reviewer 1, spike round 1 |
| 2026-12-04 | R26, Interfaces | New work volume folder `cppcheck/`, a gate copy's cppcheck cache, kept between runs | performance-reviewer 2, spike round 1 |
| 2026-12-04 | Q1 | 2 containers and 2 volumes, the check-all and audit worktrees using the checkout's instance | spec-reviewer 13, spike round 1: 3 contradicted R13 |
| 2026-12-04 | Scope | No time limit on a step, as today, now out of scope | The user's answer to spike open question 1 (spec-reviewer 17, architecture-reviewer 4, spike round 1) |
| 2026-12-04 | R9, R17, R25 | The seed tree is built offline, as a sandboxed step of the shared instance with no network; the shared container gains the checkout containers' capabilities and seccomp profile, and its other steps hold only Docker's default set; sandbox tests for both | The user's answer to spike open question 2 (security-reviewer 2, spike round 1): no build runs with the network |
| 2026-12-04 | R17 | The shared container's sandbox tests join the processes that hold `CAP_SYS_ADMIN`, running only image code | spec-reviewer 1, spec round 7: they start `seed` steps, so run the setup |
| 2026-12-04 | Constraints | R9's seed build, R10 and Q2 are verified before merge in a linked worktree of a scratch clone whose `master` is the task's head | spec-reviewer 2, spec round 7: `master` has no `_seed` until the task is on it |
| 2026-12-04 | Constraints | The pin bump is on `master` since `8da068cb`; R1's fallback covers a `master` whose image doesn't build | spec-reviewer 3, spec round 7 |
| 2026-12-04 | Interfaces | Names `_seed` as an internal make target this task adds | spec-reviewer 4, spec round 7 |
| 2026-12-04 | R1, R4, R9, Interfaces | Bootstrap exception: a `master` image without the sandbox labels gives way to the run's tree's image, with a new line, and the seed tree starts empty; R4 names R1's image | spec-reviewer 1, spec round 8 (`master` predates the sandbox): the user's answer to Q22, option A |
| 2026-12-04 | Constraints, Assumptions | The gate, audit, Q1, Q3, Q4 and R25 run in this repository under R1's exception; only R9's seed build, R10 and Q2 move to the scratch clone; the Assumption on the shared container's image holds once the task is on `master` | spec-reviewer 1, spec round 8; the user's answer to Q21 |
| 2026-12-04 | Constraints | Two linked worktrees, Q2 on the instance created after the seed tree is published | spec-reviewer 2, spec round 8 |
| 2026-12-04 | Constraints | The scratch clone is deleted after, and the next run here puts the shared instance back on R1's image | spec-reviewer 3, spec round 8 |
| 2026-12-04 | R1, R15 | Under R1's exception a child worktree's or gate copy's run gives the shared container its own tree's image; R15 lets a child's run replace the shared instance's container and build its own tree's image and `master`'s | spec-reviewer 1, spec round 9: R15 contradicted R1, R4 and R6 |
| 2026-12-04 | R1, R6, R9, Constraints | R1's exception is read from `master` head's `docker/instance/capabilities` and `seccomp.json`, the labels' inputs, so `master`'s image is not built under it; R6 and R9 refer to the exception | spec-reviewer 2, spec round 9: `master`'s image was built only to read its labels, then collected |
| 2026-12-04 | R15 | A child's run may also create the shared instance's volume when it is missing, as R3 says | spec-reviewer 1, spec round 10 |
| 2026-12-04 | R2, Interfaces, Open questions | A checkout instance's container and work volume are labelled with their checkout's folder, and an instance labelled with another folder is neither used, replaced nor removed, with a new `belongs to` line; Q23 asks whether a main checkout's name carries a hash of its path | spec-reviewer 5 and architecture-reviewer 1, spike round 2 (the spike's scratch clone took the main checkout's `-main` names) |
| 2026-12-04 | R31 | Prune judges a checkout instance by its labelled folder, so a prune in one clone never removes another clone's live checkout's instance (R33) | spec-reviewer 5 and architecture-reviewer 1, spike round 2: names alone are this repository's worktrees only |
| 2026-12-04 | R16 | `<what>` is a folder's path, a container's name, `seed tree <commit>`, `the seed trees` or `the dev images`, covering the machine's holds | spec-reviewer 10, spike round 2 |
| 2026-12-04 | Definitions, R2, Interfaces, Constraints, Open questions | A main checkout's name is `main-<hash6>`, hashing its folder's path as `checkout-suffix.sh` does a linked worktree's, so each clone's main checkout has its own instance; R2's label check stays as a guard against a hash collision; Q23 removed | The user's answer to Q23, spike round 2 |
| 2026-12-04 | R2 | The `org.solibre.root` label holds the folder's resolved path, as the checkout name hashes; a refusal changes nothing of the checkout's own, so `make clean` keeps `build/` | spec-reviewer 1 and 2, spec round 11 |
| 2026-12-05 | R47 | `MUTATION_PROGRAMS` limits the audit's C mutation tests to the programs it names | The user chose, for this infra task, to prove the mutation mechanism on a handful of programs rather than re-mutate every program after the store wipe dropped the pass records |
| 2026-12-05 | R48 | `FUZZ_TIME` in the audit's environment sets each fuzz harness's seconds | The user chose, for this infra task, to run each harness 10 s in the audit, as only the step mechanism needs proving |
| 2026-12-05 | R6, R31, R32, R43, Interfaces | R6: prune collects the images no container runs; R31: another clone's live checkouts' vendor pins and tidy-cache lists are kept; R32: the cleanup empties the run's view; R43 names gate-speed R13, test-scaffolding R17 and the 60-second fuzz requirements; Interfaces lists the new commands and seams as internal | Review round 1: spec-reviewer 2, 7, 8, 9, resource-leak-reviewer 1, project-docs-reviewer 2, 7 |
| 2026-12-05 | R49 | `smoke_test.bats` runs as six shards in the gate and the audit's coverage | The user chose it to cut `scripts/check --all` time: its 236 tests ran in one slot for about 45 to 50 minutes while the pool idled |
| 2026-12-05 | R28 | The `mutmut` kind sees the checkout read-only, so a mutant of a file-deleting tool cannot delete the checkout's files | The audit's mutation run of tools/store emptied a child worktree's tools/ and docker/ folders on the host, and every later step of that audit failed (audit-fix 1) |
| 2026-12-05 | R6, R14, Interfaces, Assumptions | R6 says images are collected on each `make prune-checkouts` without `DRY_RUN`; R14 says the README warns not to run gates or steps in the parent while an audit or check-all child runs; Interfaces says fourteen verbs; `instance::shared` takes no `--store-writer`, only Instance's own Store calls write the seeds; two unattended decisions recorded | Review round 2: spec-reviewer 2, 3, resource-leak-reviewer 1, architecture-reviewer 1, audit-fix lesson |
| 2026-12-05 | R32 | A check-all or audit child names the clang-tidy cache's owner as its parent checkout, so it has no list for the cleanup to drop (shared-tidy-cache R4 holds) | Review round 3: bug-reviewer 1, spec-reviewer 1 |
| 2026-12-05 | R6, R38 | An amd64 image whose `<h>` no container's dev image has is collected too, with `amd64/<h>/`, even when no dev image of that `<h>` is left | audit-fixes R8, project-docs-reviewer 1 |
| 2026-12-06 | R43, R48 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness. `FUZZ_TIME` still sets the seconds each explored harness runs, and a run under 60 seconds records no pass | fuzz-memory R1 to R6, R20. |
| 2026-12-06 | R26, Interfaces | The work volume's fixed folders (R26's and Interfaces') gain `logs/`, which no run empties; `scripts/instance` has fifteen verbs (`log`); the new command `scripts/step-log` | step-log R19 |
| 2026-12-12 | R26, R47 | R26 gains `Now: mutation-scope R18.` (`scripts/mutation` is a run that holds the audit's folders), R47 `Now: mutation-scope R8, R13.` (`MUTATION_PROGRAMS` replaces the audit's scope, and applies to `scripts/mutation`) | mutation-scope R23 |
| 2026-12-12 | R28 | R28 gains `Now: mutation-scope R24.` (the audit no longer runs mutmut) | mutation-scope R25 |
| 2026-12-12 | R25, R29, R49 | Each gains `Now: mutation-scope R26.` (the audit no longer runs shell coverage, so its six shards and what it leaves out are gone) | mutation-scope R27 |
| 2026-12-13 | R5, R19, R25, R43, R38, R49, R39 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R25, R26, R28, R29 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
| 2026-12-13 | R36 | Gains `Now: smoke-speed R4.` (one long-lived compare step, the image comparer) | smoke-speed smoke-speed R15. |
| 2026-12-14 | Names and citations | Renamed by source-layout. | source-layout R36. |
| 2026-12-20 | R13, R14, R26 | `.vibes/<task>/base` is a child worktree, with the view `base/`, not a checkout of its own. | W53: a builder's base tree for a smoke comparison got a new container and volume and a cold image, kernel and rootfs build (690 MB, about 12 min). |
| 2026-12-28 | R43 | A child worktree's files take the parent checkout's times where they hold the same content. | Every file of a fresh child was new, so make keyed every unit again: an audit's test pass spent 6.8 minutes finding all 399 programs had passed before (process audit). |
