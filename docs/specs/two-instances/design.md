# Design: two-instances

Spec: `docs/specs/two-instances/spec.md`. Terms are the glossary's.

## Kind of software

Scripts and build tooling (`architecture/README.md`, "anything else"): host
Bash and POSIX sh scripts, a POSIX sh program in the image, a Python
package (`tools/store`) and the Makefile. The project's own pattern holds:
each concern in one script, named "the one place that…", with its rules
enforced as `scripts/check-lines.sh` rules and proved by
`scripts/breaches/*.patch`.

## Approach

The host side has one component, **Instance**, that every script and make
recipe goes through: it creates, starts, replaces and removes the two kinds
of instance, holds the fixed folders, and turns each step into one
`docker exec` of the image's **Step sandbox**. Isolation moves from
per-container flags to that sandbox (record 0007). A checkout's build tree
is an overlay of a seed tree over the work volume's `obj/`, and a gate copy
or child worktree sees one overlay of its own fixed folder over those same
two layers, all mounted inside the container by the sandbox's setup
(record 0008, which supersedes 0005). Seed trees and amd64 root filesystems are store things
`tools/store` alone writes (record 0009, extending 0006). Everything that
needs a network or writes the store as a whole runs in the shared
instance, which mounts no checkout: the host streams it the tracked files
a command needs. The shared container is created like a checkout's, with
the same capabilities and seccomp profile, but keeps its network: its
seed build is a sandboxed step with no network, and its other steps drop
to Docker's default set before any command runs (record 0007).

A **step kind** names one of today's containers: its mounts, capabilities,
user and limits, in one table on the host (Kinds, below). The sandbox
enforces what no kind may change: a PID, network and mount namespace of
its own, a private `/tmp` and root, read-only `/proc/sys` and
`/sys/fs/cgroup`, and never `CAP_SYS_ADMIN`.

Alternatives considered:

- **A gate copy reached by mounting the host's `TMPDIR`:** vibes makes
  copies under `${TMPDIR:-/tmp}`, which differs between sessions, and the
  mount would show every checkout's copies. Instead the copy's tracked
  files are streamed into the work volume once per gate run.
- **Locks inside the container, held by a process per run:** the holder
  would be a process outside any sandbox, against R17, and its pid isn't
  the host pid R16 prints. Folder and container holds are host files.
- **Privileges in the image's profiles:** the host chooses the kind either
  way, so a second table only duplicates it; the image enforces only the
  invariants.
- **Seed builds in a checkout instance:** offline already, but R9 gives
  them to the shared instance, so a seed tree is built with `master`'s
  image whichever checkout asks; there the build is a sandboxed step with
  no network instead (R9, R17).
- **A seed build straight into the store:** `/os` and each compile's folder
  must be real folders, not links, or every object key changes (source:
  research/seed-symlinks.md). A link from `/os/build/obj` to a stage would
  leave the stage's path in what CMake and Kbuild resolve and keep in the
  tree, gone after the rename. The setup could bind a stage at
  `/os/build/obj`, but the stage would lie under the `seed/` every other
  step sees read-only (R20), writable to a step for its whole build. So
  the seed builds in the shared container's own `/os` and is copied once
  into a stage, writing it twice per seed tree.
- **Unpacking `docker image save` for `amd64/<h>/`:** its blobs come
  before its manifests, so the whole save is held before a layer can be
  applied; layers may be zstd, which Python's `tarfile` can't read;
  whiteouts need two passes; and `tarfile`'s safe filters drop setuid
  bits, owners and xattrs (source: research/image-save-format.md).
  Instead BuildKit exports the image's root filesystem already flattened
  (`docker build --output type=tar`), from the build cache the amd64
  image was just built in, creating no container.

## Components

### Docker names

- **Job:** the one place that forms or matches a Docker name of the
  project (R42), and that maps a folder to its instance (R13).
- **Depends on:** `scripts/checkout-suffix.sh` (its suffix, and a new
  `--hash` option that prints `<hash6>` for any folder, main or linked,
  so the hashing rule keeps one owner), git.
- **Interface:** `instance_context <folder>` prints Context's four fields
  (Boundary types): the checkout root, the checkout name, the tree kind
  (`checkout`, `gate`, `audit`, `check-all`) and the tree path: `gate`
  when `VIBES_GATE_CHECKOUT` is set, with that folder as root and the copy
  as tree path; `audit` or `check-all` for a child worktree, with its
  parent as root and its path under the root as tree path; `checkout`
  otherwise, with the root as tree path. The checkout name is the root's
  `checkout-suffix.sh` suffix without its `-`, or, where that prints
  nothing (the main checkout), `main-` and what `checkout-suffix.sh --hash`
  prints for the root (R2). The root is always the resolved path
  (`pwd -P`), the same the hash and the `org.solibre.root` label use. `instance_container <checkout name>`,
  `instance_volume <checkout name>`, `SHARED_CONTAINER`, `STORE_VOLUME`,
  `dev_image <h>`, `amd64_image <h>`, and the patterns of every known name
  for prune. It runs no `docker` command.
- **Entry points:** `scripts/instance-name.sh` (sourced, POSIX sh). It
  replaces `scripts/container-name.sh`.

### Image builder

- **Job:** compute `<h>` of a folder's `Dockerfile` and `docker/`, and
  build the dev image and, asked, the amd64 image of it (R6, R38). The
  inputs are the tracked files only (`git ls-files`), with their
  working-tree content, copied into a scratch folder that is the build's
  context, so an untracked file neither changes `<h>` nor reaches the
  image. With `--master` the scratch folder is filled from `git archive
  master` of those inputs instead, never the checkout's files (R1). Each
  image carries the labels `org.solibre.capabilities` and
  `org.solibre.seccomp`, the content of `docker/instance/capabilities` and
  of `docker/instance/seccomp.json` (compacted) from the same inputs, so
  what a container is created with comes from its image (record 0007).
- **Depends on:** Docker names.
- **Interface:** `build-image.sh [--master] [--amd64] [--quiet]` prints
  the tag it built. `build-image.sh --amd64-rootfs` writes to stdout the
  amd64 image's root filesystem as one tar, by `docker build --platform
  linux/amd64 --output type=tar,dest=-` of the same inputs, which the
  build cache answers. The garbage collection of old images moves to
  Instance.
- **Entry points:** `scripts/build-image.sh`, still the only `docker build
  --tag` (rule `image-build-tag`), and the only `docker build --output`
  (rule `rootfs-export`).

### Instance

- **Job:** the host side of both kinds of instance: ensure (create, start,
  replace) and remove containers and volumes; the image's garbage
  collection; holds on fixed folders and on containers; runs; steps; and
  the shared instance's steps.
- **Depends on:** Docker names, Image builder, `scripts/cleanup.sh`,
  `scripts/vendor-folders.sh`, the Step sandbox
  (by `docker exec` only), `tools/store` (inside the shared instance
  only).
- **Interface,** for Bash scripts:
  - `instance::open run [--audit]|command` in the calling shell: finds the
    context, ensures the instance, registers the caller as a user of its
    container, and for a run holds and empties its folders (R26), with
    `--audit` also `mutants/`, `coverage/` and `reports/`; registers
    `instance::close` with `cleanup_call`. It exports the Run handle
    (Boundary types). A command started under a run (the Run handle in its
    environment) joins that run from the handle alone: it takes no hold,
    ensures nothing and never replaces the container. `instance::open command
    --if-running` ensures nothing: it returns 3, creating, starting and
    building nothing, unless the context's container is already running,
    whatever image it runs.
  - `instance::open shared` in the calling shell: ensures only the shared
    instance (flow 2), never the context's checkout instance or a seed
    tree, and registers the caller as a user of the shared container, its
    hold in the machine's lock dir; registers `instance::close`. Each
    shared-instance function below opens `shared` first when the calling
    shell hasn't, so a run or command that fills vendor folders needs no
    second call. `open shared` after `open run|command` in one shell adds
    the `shared` hold; the other way round fails (State's hold order); and
    `instance::close` drops every hold the shell took.
  - `instance::step <kind> [--tty] [--env <k>=<v>]... [--tmp <bytes>[,exec]]
    -- <command>...`: one step, its exit status the command's.
  - `instance::shared [--commit <commit>] [--with <file>]... <path>... --
    <command>...`: streams the context's tree's tracked files under the
    paths (the gate copy's or child worktree's folder when there is one,
    never the root's in its place), or with `--commit` `git archive
    <commit>` of the paths instead (flow 8's vendor fill), and each untracked
    file given with `--with` (such as `build/sbom.cdx.json`), into a
    shared scratch folder (spec Definitions) of its own per call,
    `/var/tmp/solibre/<run id>/<n>/` in the shared container's own file
    system, never under `/store`, runs the command there under
    `step-sandbox drop --run <run id>`, so it holds only Docker's default
    set and is in the run's cgroup, and removes the call's folder when the
    call ends; `instance::close` removes the run's folder, so on every exit
    path, and reaping (State) removes a dead run's. Instance keeps the
    folder's path in a global the call sets, never in the output of a
    subshell. Every command Instance runs in the shared container, the
    folder's making, unpacking and removal and the disk floor's `df`
    included, is a Step sandbox subcommand or runs under `drop` (rule
    `shared-drop`).
  - `instance::scan_image <tag> [<path>...] -- <command>...`: as
    `instance::shared`, with `docker image save <tag>` also streamed into
    `image.tar` in that scratch folder, its path in `SOLIBRE_IMAGE_ARCHIVE`
    (R46).
  - `instance::publish_rootfs <h>`: unless `tools.store rootfs has <h>`
    in the shared instance says `amd64/<h>/` is there, streams
    `build-image.sh --amd64-rootfs` into `tools.store rootfs stage <h>`
    there by `docker exec -i`, then, only when both ends of the pipe
    succeeded, runs `rootfs commit <h>`, and otherwise `rootfs abandon
    <h>` (flow 9).
  - `instance::project_names`: prints each container and volume whose name
    matches one of Docker names' patterns, with its kind and labels; the
    only listing of Docker for prune.
  - `instance::remove_checkout <checkout name>`: removes that checkout
    instance's container and volume, refusing the shared instance's names
    and any name Docker names doesn't form; the only removal for prune and
    `check-cleanup`.
  - `instance::image_id`: the id of the context's dev image, for the
    unit tests' pass records.
  - `instance::remove`, `instance::empty_view`, and `instance::empty
    mutants|coverage|reports` for a run that holds them (flow 10). Holds
    themselves are internal: no caller takes one by name.
  - `instance::vendor_in_use [<checkout name>]`: the vendor folders the
    steps running in that checkout's container hold (the caller's own
    checkout when none is named), by `docker exec` only when that
    container is already running; it opens and creates nothing.
  - `instance::prune_seeds [--dry-run]`: removes each seed tree no work
    volume's label names, printing `seed <commit>` for each (or each that
    would go); it opens the shared instance alone, for prune.
  - `instance::collect_images`: removes each dev image no container uses,
    with its amd64 image and root file system (R6), under the `image`
    hold; it opens the shared instance alone, for prune, after it removed
    instances.
- **Interface,** for make recipes and POSIX sh scripts: the CLI
  `scripts/instance step|shared|ensure|remove|empty-view|vendor-in-use
  |floor-df|sandbox-tests|publish-rootfs|project-names|prune-seeds
  |collect-images|remove-checkout|scan-image`.
  `shared`, `publish-rootfs` and `scan-image` are one `instance::open
  shared` and the function; `prune-seeds` and `collect-images` open the
  shared instance alone, in the function; `remove`, `empty-view`,
  `floor-df`, `project-names`, `remove-checkout` and `vendor-in-use` open
  nothing, as listing and removing need no instance running, and create
  none; every other verb is one `instance::open command` and the
  function.
- **Entry points:** `scripts/lib/instance/instance.bash` and
  `scripts/instance`. Its internals are in `scripts/lib/instance/internal/`
  (`kinds.bash`, `holds.bash`, `lifecycle.bash`, `runs.bash`,
  `shared.bash`, `calls.bash`, `vendor.bash`, `seeds.bash`, `images.bash`), functions `_instance::`.

### Step sandbox

- **Job:** inside each instance's container, the only code that
  holds `CAP_SYS_ADMIN`, with its tests (Sandbox tests): set up the
  instance's mounts and cgroups when they
  are missing, mount a run's view, and run one step in a sandbox (R17 to
  R24); in the shared container, run the seed build as a `seed` step, the
  only kind it allows there, and drop each other shared step to Docker's
  default set. Image code only: it sources and runs nothing under
  `/checkout`, `/work`, `/store` or `/os`.
- **Depends on:** `bwrap` 0.9.0, `setpriv`, `mount`, `flock`, the
  container's cgroup2 file system.
- **Overlays it mounts,** each with `redirect_dir=on` and never `index`,
  `nfs_export`, `xino` or `metacopy`; every upper and work folder is on a
  volume or a tmpfs, never on the container's root (source:
  research/stacked-overlays.md). The kernel stacks at most two:
  - the checkout's overlay at `/run/solibre/obj`: lower `seed/<commit>/`,
    or an empty folder of `.step-sandbox/`, upper `obj/`; depth 1;
  - a view at `/run/solibre/<gate|audit|check-all>`: one overlay whose
    lower layers are `obj/` then the checkout's lower, the same two layers
    the checkout's overlay joins, and whose upper is its fixed folder;
    depth 1, so a lookup of a seed file crosses one overlay, not two. Its
    `obj/` is the upper of the mounted checkout overlay, which R14 allows
    (changes beneath a view are undefined, never a crash);
  - a step's private root: lower `/`, the container's root, itself an
    overlay, so depth 2, or `amd64/<h>/` for `amd64`, depth 1; upper in the
    step's scratch folder, or a tmpfs for `coverage`.
  Nothing is mounted over a view or a step's root; they reach a step only
  by `bwrap`'s binds, which don't stack. A step that sees `/store`
  writable gets `/store/seed` and `/store/amd64` bound read-only over it
  (R20).
- **Its own state** lives on a tmpfs the first setup after a container
  start mounts at `/run/solibre/`, so a restart drops it with the steps it
  described. Each step's record, root and `/tmp` folders are under
  `/run/solibre/runs/<run id>/`, and its root's upper under its run's
  scratch folder, so `end-run` removes a run's whole set even for steps it
  killed. The setup process stays out of the step's cgroup (only `bwrap`
  and the step are in it), so a step killed by `cgroup.kill` still has
  its setup remove its record and its emptied cgroup.
- **Interface:** `step-sandbox run --run <id> --tree <tree> [mount,
  privilege and limit options] -- <command>...`; `step-sandbox open-view
  gate|audit|check-all`, `empty <folder>`, `end-run <id>`, `init --seed
  <commit>|none|--shared`, `vendor-in-use`, and `drop --run <id>
  [--store-writer] -- <command>...`, which moves itself into a cgroup of
  that run's, `runs/<id>/`, so `end-run` ends it too, and, unless given
  `--store-writer`, unshares a mount namespace and binds `/store/seed` and
  `/store/amd64` read-only in it; then sets the bounding, inheritable and
  ambient sets to Docker's default set with `setpriv` and execs the
  command, with no other namespace or mount. Only Instance's `tools.store
  seed` and `tools.store rootfs` calls pass `--store-writer`, so no other
  shared command, a vendor fill's `get.sh` included, can write a seed
  tree or root filesystem (R20). `init --seed` refuses, with 125 and
  `step-sandbox: the work volume's seed cache <a> differs from its label
  <b>; make clean recreates the instance`, when `.step-sandbox/seed` holds
  another value than `--seed`. `run` takes no seed: the setup reads it
  only from `init`'s cache, and refuses a `run` before `init`; after
  `init --shared` it mounts no checkout overlay and refuses every kind but
  `seed`, and after `init --seed` it refuses `seed`. It
  validates every option against fixed sets and patterns: capabilities
  against a list of known names, case-folded, refusing `sys_admin` and
  `all`; each path option against its own root. It resolves each bind
  source with `realpath -e` and refuses one that resolves outside its root
  (`/store/vendor/`, `/store/tidy-cache`, `/store/amd64/`, `/checkout/`,
  `/work/`, and in the shared container `/os`), so a link a step left can't bind another tree into a later
  step. It exits 125 with `step-sandbox: <reason>` on a refusal or setup
  failure. These checks guard against bugs in host scripts only: any host
  process can `docker exec` into the container as root (record 0007).
- **Entry points:** `/usr/local/libexec/solibre/step-sandbox` in the
  image, from `docker/step-sandbox/step-sandbox`; with
  `docker/instance/seccomp.json` and `docker/instance/capabilities`, which
  the image copies too (record 0007).

### Store

- **Job:** as shared-store says, plus seed trees and amd64 root
  filesystems (record 0009).
- **Depends on:** what it does today.
- **Interface:** new commands `seed prepare <commit>`, `seed publish
  <commit>`, `seed abandon`, `seed prune --keep <commit>...`, `seed
  list`, `rootfs has <h>`, `rootfs stage <h>`, `rootfs commit <h>`,
  `rootfs abandon <h>`, `rootfs drop <h>`. `trim` and `size` skip `seed/`
  and `amd64/`.
  - `seed prepare` reads `git archive` of the commit on stdin, which the
    host has written whole to a file of its cleanup folder first and sends
    only when `git archive` succeeded, so a cut stream never reaches it.
    It empties `/os`, removes any stage a killed build left, and unpacks
    the archive into `/os`, the image's `WORKDIR`, a real folder of the
    shared container's own file system. It only unpacks: whether the
    commit has a `_seed` target is Instance's check (flow 8), and the
    build is a `seed` step (Kinds, flow 8).
  - Stages of seed trees and root filesystems are `seed/.stage-<commit>`
    and `amd64/.stage-<h>`, inside the folders steps see read-only (R20),
    never under the store's `stage/`, which store-writing steps see
    writable; `seed list`, `seed prune` and `rootfs has` skip dot-names.
  - `seed publish` copies `/os/build/obj` with `cp -a` into its stage,
    publishes `seed/<commit>/` by rename, and empties `/os`;
    `seed abandon` empties `/os` and removes the stage. Neither removes
    another seed tree: Instance runs `seed prune` after (flow 8).
  - Why the Store keeps the prepare and publish: the stage and the rename
    are store writes, and `store-writes` lets only `tools/store` spell
    them. The build itself runs outside it, sandboxed, because it is the
    commit's own code (`_seed`), so a seed tree is a function of its
    commit alone. It writes nothing but `/os` of the shared container and
    the store.
  - `rootfs stage` reads a root filesystem tar on stdin and unpacks it
    into its stage with GNU `tar -x --numeric-owner --same-owner
    --same-permissions --xattrs --xattrs-include='*'`, as root; `rootfs
    commit` renames that stage to `amd64/<h>/`, and `rootfs abandon`
    removes it. A stage left by a killed publish is removed by the next
    `stage` of any `<h>`.
- **Entry points:** `python -m tools.store` (rule `store-entry`).

### Users of the instances (edges)

- **Job:** each keeps its own work and reaches Docker only through
  Instance: `scripts/check`, `scripts/audit`, `scripts/test-one`,
  `scripts/tidy-one`, `scripts/smoke-display.sh` and `smoke-test.sh`, the
  Makefile's recipes, `scripts/fill-vendor.sh`, `scripts/disk-floor.sh`,
  `scripts/check-cleanup`, `scripts/prune-checkouts.sh`,
  `scripts/check-file`, `scripts/apt-pin-versions` and
  `scripts/scan-dev-image` (flow 15). Rule `docker-call` holds them to it.
  `scripts/gate-folder.sh` prints `build/obj/tests/gate` for every suffix
  (R44), and `scripts/checkout-id.sh`, its only user, goes with its tests.
  `scripts/check-file` opens with `instance::open command`, which makes
  the checkout's instance run as any command does, and runs its checks as
  `plain` steps, one `docker exec` each, as the gate container's `dev`
  did. A file is never passed unchecked: an instance that cannot be opened
  fails the run with Instance's message. `instance::open command
  --if-running` stays in Instance for a caller that must create nothing;
  none uses it now.
  `scripts/cleanup.sh` loses its container sweep and volume list, as no
  run makes either; `scripts/container-name.sh`, `scripts/tree-volume.sh`
  and `scripts/migrate-store` go, with their tests (R35).
- **Depends on:** Instance, Docker names.
- **Interface:** unchanged usage and output, but for the spec's messages.
- **Entry points:** the scripts and make targets themselves.

### Sandbox tests

- **Job:** R25's tests, in two parts, run by the `sandbox` check of
  `scripts/check --all` (so by check-all and the audit, which runs it) and
  by `scripts/test-one`, never by the per-commit `scripts/check`.
  `scripts/check`'s and
  `scripts/audit`'s `BATS_PATHSPEC` leave out `tests/host/*` and
  `docker/step-sandbox/tests/*`, so neither the gate's bats run nor shell
  coverage picks them up. The `sandbox` check runs the host tests with the
  host's `bats`; with none on `PATH` it fails, printing `bats-core not
  found: brew install bats-core`, and the run's other checks go on:
  - **In the image:** bats files from `docker/step-sandbox/tests/`, run
    by `/usr/local/libexec/solibre/sandbox-tests` with the image's bats.
    `scripts/instance sandbox-tests` starts it by one `docker exec` in the
    checkout's container, beside the setup, as R17 allows. Each test
    starts its steps with `step-sandbox run` under a run of its own, two
    at once where it needs them, and ends that run with `end-run`. R25's
    three shared tests (a `seed` step reaches no network and can't write
    `/store/seed`; a `drop` command holds no `CAP_SYS_ADMIN`) run the same
    way by a second `docker exec`, in the shared container.
  - **On the host:** `tests/host/instances.bats` under bats-core. The
    `sandbox` check, already inside its run's open instance, passes the
    container's name in `SOLIBRE_INSTANCE_CONTAINER` (from
    `instance_context`, so a child worktree's is its parent's); a test
    with it unset, or with that container not running, fails, never
    skips. The check also passes the shared container's name in
    `SOLIBRE_SHARED_CONTAINER`, the same way. It runs `docker
    exec <container> /usr/local/libexec/solibre/sandbox-tests`, and the
    same in the shared container for its three tests, and checks
    that `docker events --since --until` over it, the times from Bash's
    `printf '%(%s)T'`, shows no creation event, and that `docker ps -a`
    and `docker volume ls` list the same names of the project after as
    before. It writes only under `$BATS_TEST_TMPDIR`, which bats makes and
    removes.
- **Depends on:** the Step sandbox; Docker on the host. A changed sandbox
  test changes `<h>` (it is under `docker/`), so a new image.
- **Entry points:** `scripts/instance sandbox-tests` and
  `tests/host/instances.bats`.

## Kinds

Each step kind reproduces one of today's containers (R20 to R22). Default
is Docker's default set; KEPT is `scripts/audit`'s nine.

| Kind | Today's container | `/os` | Build tree | `/store` | Also | Caps | User, limits |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `plain` | gate container, bats files, audit `dev`, disk floor | rw | – | – | – | default | root |
| `obj` | `dev_obj`, test-one, tidy-one | rw | rw | rw | vendor ro, `/tidy-cache` rw | default + NET_ADMIN | root |
| `make` | make recipes, `make shell`, build outputs, imports, c++ edges, fuzz | rw | rw | rw | vendor ro | default | root |
| `vendor` | vendor sources pristine | rw | – | – | vendor ro | default | root |
| `tree` | build outputs' digest touch | – | rw | – | – | default | root |
| `store` | trims in a run, vendor missing | ro | – | rw | – | default | root |
| `read-only` | `dev_offline --read-only` | ro | – | – | – | KEPT | root, no_new_privs |
| `scorer` | `--read-only --obj-volume` | ro | rw | rw | vendor ro, `reports/` at `/report` | KEPT | root, no_new_privs |
| `mutation` | `--read-only --limited --obj-volume` | ro | rw | rw | as `scorer`, and `mutants/` at `/os/build/obj/tests/mull` | KEPT | root, no_new_privs, 4,096 tasks, ≤ 4 CPUs |
| `mutmut` | audit `dev` for mutmut | ro | – | – | `mutants/` at `/os/mutants` | default | root |
| `coverage` | kcov shards and merge | rw | – | – | `coverage/` at `/os/build/coverage/shell-parts` | default | root; root and `/tmp` in memory |
| `helper` | process helper tests | ro | ro | ro | – | SETUID SETGID SETPCAP | root |
| `device` | device folder tests | ro | ro | ro | – | CHOWN | root |
| `display` | udev tests as display | ro | ro | ro | – | none | `display` uid:gid, no_new_privs |
| `amd64` | amd64 tools | rw | rw | ro | root from `amd64/<h>/` | default | root |
| `compare` | smoke-display's comparisons | ro | – | – | the tree's `build/smoke/scratch` at `/scratch` | default | root |
| `receive` | (new) a gate copy's files | – | – | – | the run's `os/` scratch folder | default | root |
| `seed` | (new) the seed build, in the shared container only | the shared container's `/os`, rw | in `/os` | rw | vendor ro | default | root; root in memory |

Now: mutation-scope R24: the `mutmut` kind is unused, as the audit no longer runs mutmut; it goes with the next image change.

Every step also has the sandbox's invariants (Approach), `/dev` as a
container has it, and `-w /os`. A `/store` marked rw keeps `seed/` and
`amd64/` read-only (R20). In a gate copy every step also sees the work
volume's `cppcheck/` at `/os/build/cppcheck` (R26), so cppcheck's cache
outlives the copy's `receive`. Bats files keep `BATS_DOCKER_OPTIONS`'
`/tmp` size and exec as `--tmp`; `make_noop_build`'s shards and the static
bats jobs, each a container today, are each a step (R43). A step's
`TMPDIR=/var/tmp` lies in its private root, whose upper is in the run's
scratch folder, so it is on the work volume, never shared with another
step.

## Boundary types

- **Context** (Docker names → Instance): checkout root, checkout name,
  tree kind, tree path. Formed once per command from its folder and
  `VIBES_GATE_CHECKOUT`.
- **Run id:** `<host pid>.<start time>`, so a reused pid is a new id. It
  names the run's holds, its cgroup `/sys/fs/cgroup/runs/<id>/` and its
  `scratch/own/<id>/`.
- **Run handle:** `SOLIBRE_RUN`, one environment value that `instance::open
  run|command` exports and a command started under it reads instead of
  ensuring anything: the run id, the Context, the container, the image
  tag, the seed, the view, the tree argument, the vendor pairs, and the
  run's host folder (its cleanup folder), which holds the run's markers,
  such as that the vendor fill is done (R7), so subshells and child
  processes see them. `instance::open shared` exports none. A joined
  command's holds are keyed by its own pid and start time.
- **Hold record:** a file per holder, `<lock dir>/<name>/<run id>`,
  holding `<script> <pid> <start time>`. Lock dirs:
  `<git dir of the checkout>/solibre-instance/` for a checkout instance's
  folders and container, and
  `${XDG_STATE_HOME:-$HOME/.local/state}/softwareforliberty-solibre-os/`
  for the shared container and image builds, which are the machine's, as
  Docker's names are, so every clone's runs see the same holds. Names: `container`, `gate`, `audit`,
  `check-all`, `scratch-<kind>`, `mutants`, `coverage`, `reports`, and in
  the machine's dir `shared` (the shared container's users), `seed-build`,
  `seeds` and `image`; `obj/` is never held, and
  `cppcheck/` goes with `gate`.
- **Image labels:** an image's `org.solibre.capabilities` and
  `org.solibre.seccomp` (Image builder), which Instance reads with `docker
  image inspect` and passes to `docker create` (the profile through a file
  of its cleanup folder), for the shared container as for a checkout's;
  nothing reads `docker/instance/` from a folder on the host.
- **Step request** (Instance → Step sandbox): argv only. `--tree` is
  `checkout`, `child:<relative path>` (under `/checkout`), or
  `copy:<scratch folder>` (under `/work/scratch`); the view is the tree
  kind's; mounts, caps, user and limits come from the kind; vendor folders
  as `<package dir>=<folder>` pairs from `vendor-folders.sh`.
- **Labels:** a work volume's `org.solibre.seed=<commit>|none`, set at
  creation to the seed actually used and never changed, the one source of
  which seed a checkout is on; a checkout instance's container's and work
  volume's `org.solibre.root=<checkout root>` (R2), the root's resolved
  path, set at creation.
  Instance reads both before it takes a checkout's holds, uses, replaces
  or removes anything, and again after a create (a name conflict may give
  another creator's), and refuses one naming another folder with R2's
  line; prune reads them to judge liveness (flow 11). Instance passes the
  seed label's value to `init --seed`, which keeps
  it in the work volume's `.step-sandbox/seed`, a cache of the label that
  the setup reads.
- **Inside the container:** the checkout's folder at `/checkout`, the work
  volume at `/work`, the store at `/store`; mounts the setup makes under
  `/run/solibre/` (views, cgroup set-up marker, its lock).
- **Shared step stream:** a tar of the context's tree's tracked files
  under the paths given (`git ls-files`, without macOS metadata), or `git
  archive <commit>` of the paths for `instance::shared --commit <commit>`
  (a seed's vendor fill) and of the whole commit for a seed tree, the
  `<commit>` flow 1 settled in both;
  `build-image.sh --amd64-rootfs`'s tar for a root filesystem; `docker
  image save`'s archive for a scan (flow 15).

## Flows

1. **Ensure a checkout instance** (R2, R3, R4, R6, R9, R10, R15), taking
   its holds in State's order, in five parts, after the container's and
   volume's `org.solibre.root` labels are checked against the context's
   root (Boundary types), and both are created with that label:
   - **The `container` hold, first.** A run whose container runs the
     tree's image takes it shared at once and re-checks the container's
     id after; a changed id sends it back to the check. A run whose image
     differs takes it exclusively, holding no shared hold of it itself,
     printing R16's line while others' shared holds remain, and keeps it
     through the parts below. A missing or stopped container takes it
     shared.
   - **The shared instance,** when the volume is missing, the container
     is to be created, started or replaced, or an image is to be built (its
     collection may run `rootfs drop`): opened (flow 2) after the `container` hold, and
     dropped when the ensure ends.
   - **The seed, when the volume is missing,** settled holding neither
     `seeds` nor `image`: `master`'s head commit read once, as
     `<commit>`, flow 8's only input; with no `master`, the shared
     instance under R1's exception (flow 2), or no line starting `_seed:`
     in `git show <commit>:Makefile` on the host, it is `none`, with R9's
     line; otherwise, when `seed list` lacks it, flow 8 builds it, a
     failed build giving `none` with R9's line.
     Then the volume is created labelled with `<commit>` while holding
     `seeds` shared: when this run built the seed, flow 8 returns holding
     it, taken right after the publish, so no prune can remove the new
     tree before a volume names it; otherwise it is taken now and `seed
     list` re-checked, a `<commit>` gone by then dropping the hold and
     being built, so at most once. `seeds` is dropped once the volume is
     created. The label is read back
     after the create, so a second creator that chose another commit
     uses the first's. When this run built a seed, prune seeds (State)
     runs once its `seeds` hold is dropped.
   - **The seed, when the volume exists** and its container is to be
     created, started or replaced (so its first setup is to run): holding
     the `container` hold and `shared`, nothing later, Instance runs `seed
     list` in the shared instance; when the volume's label is a commit the
     list lacks, flow 8 builds that commit again, taking `seed-build` after
     `shared` and never `image`, before the `image` part; the `seeds`
     hold flow 8 returns with is dropped as soon as it returns, since the
     volume's label already keeps the tree from prune seeds. Under
     R1's exception (flow 2) it builds nothing, since the shared container
     runs another image than that commit's (record 0007), and the run fails
     as a failed rebuild does. A failed rebuild
     fails the run with status 1 and `instance: seed tree <commit> could
     not be rebuilt; make clean recreates the instance`.
   - **The `image` hold, last and short:** the image of the tree's `<h>`
     built when missing, the container re-checked and created, started or
     replaced from it with the same volume, and the image collection run,
     so no run removes an image another is about to create a container
     from. Created: `--init`, `sleep infinity`, `--network none`, the
     image's labelled capabilities and seccomp profile (Boundary types),
     `no-new-privileges`, the three mounts; a name conflict re-inspects,
     so two creators share one container. The first setup runs `init
     --seed` with the label's value. A replacing run then takes its shared
     `container` hold and drops the exclusive one. After a build, each dev
     image no container uses is removed, with its amd64 image, and each
     amd64 image whose `<h>` no container's dev image has, and, by
     `rootfs drop` in the shared instance, `amd64/<h>/` (R6, R38). A
     failed removal prints shared-store R6's `cleanup: could not remove
     <what>` and changes no status.
2. **Ensure the shared instance** (R1, R3, R4, R17): the same with
   `build-image.sh --master`, the machine's `shared` hold in the
   `container` hold's place (exclusive for a replacement, taken before
   `image`), no seed, the default network, the store as its only
   mount, and the image's labelled capabilities and seccomp profile; its
   first setup runs `init --shared`. When `master`'s image fails
   to build and a shared container exists, it is kept on its image with
   R1's line; with none, the run fails. A child worktree or gate copy
   ensures it the same way, so may replace it (R15). With no `master`, an existing
   shared container is never replaced. **R1's exception:** when
   `master` head lacks `docker/instance/capabilities` or
   `docker/instance/seccomp.json` (`git cat-file -e` on the host, before
   any build), the inputs of the labels `org.solibre.capabilities` and
   `org.solibre.seccomp`, `master`'s image is not built, and the image of
   the run's tree (a child's or gate copy's own) is built and used instead
   (`build-image.sh` without `--master`),
   with R1's `predates instances` line once, and R4 compares the shared
   container with that image; flow 1 then settles every new volume's seed
   as `none`.
3. **A run** (R16, R26, R34): `instance::open run` reaps holders whose
   process is gone (State), takes its holds, printing R16's line once while it waits, has the setup
   empty each folder it holds, and in a gate copy or child mount its view
   afresh. Each step
   then joins the run's cgroup. On every exit path `instance::close` ends
   the run's cgroup (`cgroup.kill`), in the shared container too when the
   run opened the shared instance (its seed step and its `drop`
   commands), and drops its holds, so no step outlives it.
4. **A step** (R5, R11, R17 to R24): `docker exec [-i] [-t]` of the
   setup, which under its lock mounts the checkout's overlay at
   `/run/solibre/obj` and sets up the cgroups once per container start;
   makes the step's cgroup (`pids.max`, `cpu.max` for `mutation`); mounts
   the step's private root, an overlay over `/` (or `amd64/<h>/`) whose
   upper is in the run's scratch folder, or in memory for `coverage`;
   mounts the step's `/tmp`, a tmpfs of the kind's size and exec flag
   that allows device nodes (`bwrap`'s own `--tmpfs` is `nodev`), passed
   with `--dev-bind` (R19); and runs `bwrap --unshare-pid --unshare-net
   --unshare-ipc --unshare-uts --die-with-parent` over it with the kind's
   binds, `--ro-bind /proc/sys` and `/sys/fs/cgroup` read-only. Without
   `--as-pid-1`, `bwrap`'s own init is the namespace's first process, so
   the command is not an init that ignores its own signals, every process
   ends when the command does (R18), and a command killed by a signal
   ends the step with 128 plus its number. `bwrap`'s
   first program is the image's `setpriv`, which sets the bounding,
   inheritable and ambient sets and the user to the kind's, then execs the
   command. The setup makes every missing bind target in a writable source
   as Docker does, starts `bwrap` from a child that first joins the step's
   cgroup, and runs it in the foreground with the caller's stdin and
   terminal and default signal dispositions, never as a background job of
   `sh` (which would give it `/dev/null` and ignored `SIGINT`); it waits
   for it and never execs it, so it can remove the step's record.
5. **A gate copy** (R2, R12): the run's first step is `receive`: the
   copy's tracked files, with the times `take_checkout_times` gave them,
   streamed by tar into `scratch/gate/os/`, which is then every step's
   `/os`; the view is `gate/` over the checkout's overlay. A command other
   than a run in a copy streams into its `scratch/own/<id>/os/`.
   **Data flow:** in a copy, the host's folder is input only. Host code
   reads only its tracked files (git, the check lists) and changes it only
   before `receive` (`take_checkout_times`'s times); after `receive` it
   neither writes the copy's folder nor reads anything a step wrote under
   `/os`, and a step makes every folder it writes. No output streams back:
   what a step reports, it prints, as today. The one host write after
   `receive` today, `scripts/check`'s `cppcheck_build_dir` making
   `build/cppcheck/<kind>`, moves into the cppcheck steps (c and c++),
   which run `mkdir -p` first. `build/gate-copy-sources` is written in the
   checkout, not the copy, and is unchanged. `scripts/audit` never runs in
   a copy: in a checkout or child worktree `/os` is the host folder, so its
   host reads and writes (the coverage merge into `build/coverage/shell`,
   the smoke scratch) are unchanged.
6. **A child worktree** (R13, R14, R15): its context names the parent's
   instance; `/os` is `/checkout/<child path>`; the view is `audit/` or
   `check-all/` over the parent's overlay. Other commands in a copy or a
   child take a shared hold on the view's folder, which a run's start
   waits for.
7. **Vendor folders** (R7, R11): a `store` step lists the missing folders;
   when any is missing, `instance::shared scripts tools vendor -- …
   tools.store vendor fill` fills them in the shared instance, once a run
   (the Run handle's marker), from the files of the tree whose pins name
   them: a gate copy's or child worktree's own `get.sh` and pins, never
   the root's.
   Steps then bind them read-only from `/store/vendor/`.
8. **Seed tree** (R9, R10, R17), built for the `<commit>` flow 1 passes,
   its only input, whichever ref has moved since (`master` is never read
   again): `<commit>`'s vendor folders are filled
   (flow 7 by `instance::shared --commit <commit>`, from `<commit>`'s pins
   and `get.sh`, with the network). Then, under the machine's `seed-build`
   hold, taken exclusively with R16's line while another holds it, with
   no `seeds` or `image` hold, and re-checking `seed list` once taken,
   `git archive <commit>` streams into `tools.store seed prepare <commit>`
   in the shared instance; `make _seed` runs as one `seed` step there,
   by `docker exec` of the setup under the requester's run id, with no
   network, `/os` bound read-write, the vendor folders of `<commit>`'s pins
   bound read-only at `/os/<package dir>/src` as in a checkout, and the
   store as a `make` step sees it; and `seed publish <commit>` follows
   when it succeeds, `seed abandon` otherwise (R9's line). After a
   publish, still holding `seed-build`, it takes `seeds` shared (later in
   State's order), then drops `seed-build` and returns to flow 1 holding
   `seeds`, so the new tree is never unheld before a volume names it.
   The spike's one exclusive `seeds` hold from settling to labelling is
   not used: it would make every volume creation on the machine wait for
   a whole seed build. This task adds
   `_seed` to the Makefile: everything `make
   build` and `scripts/check --all` build before they run a test,
   the gate's prerequisites included (the native libraries, headers and
   generated sources `c++ lint`, `_compile-fail` and `_step-imports`
   make), its tests in `build/obj/tests/gate`, every checkout's (R44), so
   a gate copy's no-change run builds nothing in its view (R10). The
   build prunes nothing: flow 1 runs prune seeds (State) once the new
   volume is labelled.
9. **amd64** (R38): `amd64 image` builds with `build-image.sh --amd64`,
   then calls `instance::publish_rootfs <h>`, under the machine's `image`
   hold, taken after `shared` (State), which stages, then commits only on a whole stream, `amd64/<h>/`
   unless it is there. `amd64 tools` is an `amd64` step.
10. **Mutation and coverage** (R23, R27 to R29): C programs one at a time,
    `mutants/` emptied before each, `mull-runner --workers` the step's
    processors; mutmut's copies in `mutants/`, emptied before it; kcov
    shards as `coverage` steps, six at once, and the merge to
    `build/coverage/shell` on the host's tree.
11. **Removal** (R30 to R33): `make clean` and `distclean` call `instance
    remove`, or in a child `empty-view`, before removing `build/`, so R2's
    refusal leaves `build/` as it is; `check-cleanup` takes the run's
    folders only if free and empties them, removes a linked worktree's
    instance (`remove-checkout`), and drops the `tidy-cache/` list of the
    folder it runs in, a linked worktree's or a child worktree's own,
    and collects, through the shared instance, which removes nothing on
    Docker (shared-tidy-cache R4); a gate copy lints as its checkout's
    owner, so it drops none. Prune lists the project's names only by
    `project-names` (with their labels), keeps each checkout instance
    whose `org.solibre.root` folder is a live checkout's of any clone (it
    exists, and `instance_context` of it gives the instance's checkout
    name) and, for one with no such label, live worktrees' names (R31);
    it keeps `master`'s pins and
    every running step's vendor folders (`vendor-in-use <checkout name>` for each
    checkout container already running, opening nothing), removes each other checkout instance by
    `remove-checkout`, runs prune seeds (State), and runs `tools.store
    vendor prune` and the tidy-cache step in the shared instance; it spells no `docker`
    command itself.
12. **Smoke runs** (R36): QEMU on the host; the scratch folder moves under
    the tree's `build/smoke/scratch`, and each comparison is a `compare`
    step.
13. **Disk floor** (R37): the host disk, then `df -Pk /` as a `plain`
    step in the checkout instance, or the shared one, when one runs.
14. **Store maintenance outside a run:** `make trim-store` and
    `prune-checkouts.sh` open only `instance::open shared` and run their
    store work in the shared instance, so they create no checkout instance
    and build no seed tree; prune's listing and removals open nothing.
15. **Pins and scans** (R45, R46): `apt-pin-versions` opens only
    `instance::open shared`; `scan-dev-image` opens `command`, then
    `shared` (State's order), as its parts list is a `plain` step. `apt-pin-versions` parses the pins and the `FROM ubuntu:`
    version on the host as today, then runs `instance::shared scripts --
    sh scripts/apt-archive-versions.sh <version> <name>...`, a new POSIX
    sh helper that checks `/etc/os-release`'s `VERSION_ID` against
    `<version>`, writes source lists for both archives and both
    architectures into its scratch folder, and runs `apt-get update` and
    `apt-cache policy` with `Dir::State`, `Dir::Cache` and
    `Dir::Etc::SourceList` in that shared scratch folder,
    `Dir::Etc::SourceParts`,
    `Dir::Etc::Preferences` and `Dir::Etc::PreferencesParts` emptied,
    `APT::Architecture=arm64` and `APT::Architectures` `arm64` and
    `amd64`; it prints `<name> <newest candidate>` per package, by `dpkg
    --compare-versions`. `scan-dev-image` takes the tag from
    `build-image.sh --quiet` and runs `image vulnerabilities` by
    `instance::scan_image <tag> trivy.yaml .trivyignore -- trivy image
    --input "$SOLIBRE_IMAGE_ARCHIVE" …`; `python vulnerabilities` by
    `instance::shared docker/requirements.txt -- pip-audit --strict
    --disable-pip --require-hashes -r docker/requirements.txt`; the parts
    list by a `plain` step, then Grype by `instance::shared --with
    build/sbom.cdx.json .grype.yaml -- grype …`; `kernel series` by
    `instance::shared tools vendor/kernel -- …`. The scanners' databases
    stay in the shared container's `/var/cache/solibre/`, kept until it is
    replaced.

## State and concurrency

- **Holds** belong to Instance, as files in the lock dirs: exclusive for a
  run's folders and for a replacement, shared for a container's users and
  for other commands' use of a view. A holder whose pid and start time
  no longer match a process has let go (R16), and is reaped: `step-sandbox
  end-run` for its run id (in the shared container too, ending its `drop`
  commands), its `scratch/own/` and shared scratch folders removed, then
  its record. Every check of the records, the writing or removal of one,
  and every reap runs while holding the lock dir's mutex: a kernel file
  lock (`flock(2)`) on `<lock dir>/<name>.lock`, taken by a short-lived
  helper process that runs the check and write and then ends, so the
  kernel drops the lock when its holder dies, nothing is left to reap,
  and two takers never both act on one dead holder. The helper is a tool
  present both on macOS and in the image, where the gate's hold tests
  run, such as Perl's `flock`. Waiting for a hold releases the mutex
  between checks. Every `instance::open` (`run`, `command` and `shared`)
  first reaps each dead holder of every name in its context's lock dir
  and the machine's, so a killed run's steps, records, cgroups and folders
  go at the next command, not only when another run contends for its
  names. A replacement's exclusive hold is taken by a run holding no
  shared hold of that container (flow 1), so two runs wanting it never
  wait on each other; a shell that already holds `shared` uses the shared
  container as it runs and never replaces it, so a later shared function
  of a run (`publish_rootfs` after `master` moved) can't wait on another
  run doing the same.
  Shared-instance holds are in the machine's lock dir, so they cover
  every clone's checkouts.
- **Hold order:** the checkout's `container`, then its run's folders and
  views, then the machine's `shared`, `seed-build`, `seeds` and `image`.
  A run (with the commands joined to it) takes a hold only while it holds
  none later in that order, so no two runs wait on each other in a
  cycle; `instance::open run|command` in a shell that already holds
  `shared` fails with Instance's status 1. Flow 1 drops its machine holds
  before the run takes its folders. `seeds` is held shared only for a
  `seed list` check and a volume create, or from a seed's publish to its
  volume's create (flow 8), and `image` only for a build,
  create or replace, and collection; neither is ever held across a seed
  build, a wait for a `container` hold, or a step.
- **Prune seeds,** `_instance::prune_seeds`, the one place that decides
  which seed trees are in use: takes `seeds` exclusively, reads every
  work volume's seed label, and runs `seed prune --keep <labels>` in the
  shared instance. Flow 1 (after a seed build) and flow 11 call it.
- **Mounts and cgroups** in a container belong to the Step sandbox, made
  under `flock` on `/run/solibre/lock`, and lost with the container's
  mount namespace on a restart, `/run/solibre/` being a tmpfs; the next
  setup makes them again. A step's cgroup is removed by its setup when it
  ends, and a run's by `end-run`.
- **Seed builds** are one at a time across checkouts and clones under
  the machine's `seed-build` hold (flow 8), which spans prepare, build and
  publish. A requester killed mid-build has let it go; its taker reaps it
  as any hold, `end-run` of the dead run id in the shared container ending
  the build, then `seed abandon`, before preparing again. Which seeds are
  in use is settled only by prune seeds, never from a list read before a
  build.
- **Seed choice:** the volume label, written once at creation after the
  seed is settled (flow 1), is its one source; `.step-sandbox/seed` is
  the setup's cache of it, written once by `init`.
- **Six steps at once** share the checkout's overlay and the run's view,
  each with its own root overlay and cgroup.
- **The checkout's tree under a view** is not kept unchanged: R26 never
  holds `obj/`, so the checkout's own commands may write it while a gate
  copy's or child's view sits on it, which overlayfs leaves undefined but
  never a crash, as R14 accepts (source: research/stacked-overlays.md).
  Freezing `obj/` for a run would make the checkout wait on the gate,
  against R26, and a snapshot would copy the tree every gate run, against
  Q3. What keeps the undefined to one run: each run empties its view's
  upper and mounts the view afresh, so a `redirect_dir` redirect never
  outlives the mount it was made under; and the checkout's own overlay
  keeps its redirects over a seed tree that never changes, which overlayfs
  allows.

## Errors

- **Step sandbox:** 125 and `step-sandbox: <reason>` on stderr for a
  refused option or a failed mount; otherwise the step's own status, 128
  plus the signal's number for a command a signal ended, 137 for a step
  killed by `end-run`.
- **Instance:** Docker's message, prefixed with the script's name, and
  status 1; R16's and R9's lines on stderr; R2's `belongs to` line and
  status 1, with nothing used, created or removed; 125 from the setup
  passed on.
- **Store:** its own message and status, as today.
- **Users:** each script turns these into its usage, failure lines and
  exit statuses as today (shared-store R6); prune prints R31's lines.

## Dependencies

- `bubblewrap` 0.9.0-1ubuntu0.3 and `util-linux` (for `setpriv`), pinned
  in the Dockerfile; `.dockerignore` lets in `docker/step-sandbox/` and
  `docker/instance/`.
- Docker's default seccomp profile at 29.9.3, copied with `pivot_root`
  added (source: research/bwrap-in-docker.md). JSON has no guide, so the
  checks list it under `No guide:`.
- bats-core 1.14.0 on the host, for the host tests only (R25); the
  README's host prerequisites gain it (R39). The sandbox tests use the
  image's bats 1.10.0.
- For the holds' mutex (State), a `flock(2)` tool on both sides: macOS's
  `/usr/bin/perl` (`Fcntl`) or `/usr/bin/lockf` on the host, Perl or
  util-linux `flock` in the image; no new host prerequisite.
- GNU `tar` in the image, for `rootfs publish`; BuildKit's `tar` exporter
  in Docker 29.9.3 on the host.

## Testing

- **Docker names, Image builder, Instance and the users** are tested as
  today: bats files run in the gate, with the fake `docker` that logs each
  call, and real processes and folders for holds (a `kill -9`'d holder,
  a live holder that blocks, a taker killed while holding the mutex that
  blocks no one, two takers reaping one dead holder, R16's line once, a
  nested run joining, a dead run reaped by the next open of another
  name). Two runs whose replacement and later shared function
  (`publish_rootfs`) cross, and a run holding its container shared while
  another replaces it, both end. A container or volume labelled with
  another root gets R2's line and no `docker` call that changes it, and
  `make clean` then keeps `build/`. A main checkout's checkout name is
  `main-` and what `checkout-suffix.sh --hash` prints, the hash that
  script gives the same path made a linked worktree; a checkout reached
  through a symlink gets the same name and label. `apt-pin-versions` and
  `scan-dev-image` keep their tests with the fake `docker` standing in
  for the shared instance's steps; `apt-archive-versions.sh` is tested
  with a stand-in `apt-get`, `apt-cache` and `/etc/os-release`, for the
  options it passes, the newest of two candidates, `-`, and R45's release
  line.
- **Step sandbox:** its option checks and the `bwrap` and `setpriv` lines
  it would run, by `--dry-run`, in a `plain` step; what it really does, by
  the sandbox tests (R25), which need a running checkout instance.
- **Store:** pytest for `seed` and `rootfs`, the latter on a small tar
  holding a setuid file owned by root, a setgid file of group 42, a hard
  link and an xattr, which must all survive, and on a short or empty
  stream, after which `abandon` leaves no `amd64/<h>/`; and `seed
  abandon`, which leaves no stage and no `seed/<commit>/`. Instance's
  `_seed` check is a bats test: a `master` whose Makefile lacks it gets
  R9's line and the label `none`, and no `seed prepare` runs; a `master`
  without `docker/instance/` gets R1's `predates instances` line,
  the tree's image for the shared container, no image of `master`'s `<h>`
  built, and the label `none`; an existing volume labelled with a commit
  `seed list` lacks, under R1's exception, fails with flow 1's named line
  and no seed build; a replaced container's first setup gets the same
  seed check as a stopped one's; and a
  seed build archives and fills from the `<commit>` flow 1 read, with
  `master` moved after the read.
- **Proven once, by the spike, and reported:** one C++ unit that includes
  libunibreak or SheenBidi has the same `.key` in the seed build as in a
  checkout's build on that commit (source: research/seed-symlinks.md, Not
  settled); and `amd64/<h>/` keeps `usr/bin/su`'s setuid bit and owner 0,
  `usr/bin/chage`'s setgid bit and group 42, and the hard link of
  `usr/bin/perl` and `usr/bin/perl5.38.2`, as the amd64 image has them.
- **Q1 to Q4** are measured, not tested: `docker events` and `docker ps -a
  ; docker volume ls` around `scripts/check --all` and `scripts/audit`,
  the bytes a second checkout's creation and first build write, three warm
  gate runs in a copy, and the audit's wall time. Q3 is reported per
  check as well as in total: `step::print_slowest` of the baseline at
  `11ca0ae3` and of the rebuild side by side, with the background `shell
  tests` job timed apart, and `c static analysis`, `c++ static analysis`
  and `c++ lint` named, so a check over its share shows where the time
  goes.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Instance (flows 2, 15, kept image on a failed build, R1's exception), Image builder (`--master`), Docker names |
| R2 | Instance (flows 1, 5, `org.solibre.root` labels and their check), Step sandbox |
| R3 | Instance (flows 1, 2) |
| R4 | Instance (flows 1, 2), holds |
| R5 | Instance, users, rules `docker-create`, `docker-exec`, `docker-call` |
| R6 | Image builder, Instance (image GC) |
| R7 | Instance (flow 7), `fill-vendor.sh`, Store |
| R8 | Step sandbox (checkout overlay), Store (seed tree) |
| R9 | Instance (flows 1, 8, `seeds` and `seed-build` holds), Step sandbox (`seed` kind, `init --shared`), Store (`seed`), Makefile (`_seed`) |
| R10 | Store (`seed prepare`, `seed publish`), Makefile (`_seed`), Step sandbox |
| R11 | Instance (vendor pairs), Step sandbox |
| R12 | Instance (flow 5), `scripts/check`, Step sandbox (views) |
| R13 | Docker names (`instance_context`) |
| R14 | Instance (flow 6), Step sandbox (views) |
| R15 | Instance (flows 1, 6) |
| R16 | Instance (holds, the kernel-locked mutex, reaping at every open, hold order, `seed-build`) |
| R17 | Step sandbox (`seed` kind, `drop`), Instance (container options, both kinds; flow 2), `docker/instance/`, Sandbox tests (in the image, both containers, both run by the `sandbox` check), rule `shared-drop` |
| R18 | Step sandbox (`--unshare-pid --die-with-parent`, `bwrap`'s init) |
| R19 | Step sandbox (its own `/tmp` mount, `--dev-bind`), Kinds (`--tmp`) |
| R20 | Kinds, Step sandbox (private root, read-only `/proc/sys`, `/store/seed` and `/store/amd64`, also under `drop`), Store (stages inside `seed/` and `amd64/`) |
| R21 | Kinds, Step sandbox (`setpriv`) |
| R22 | Kinds, Step sandbox |
| R23 | Kinds (`mutation`), Step sandbox (cgroups) |
| R24 | Step sandbox (`--unshare-net`), Instance (`--network none`) |
| R25 | Sandbox tests (in the image and on the host), Instance (`sandbox-tests`), `scripts/check --all` (`sandbox` check), rule `host-tests` |
| R26 | Instance (runs, holds, `open run --audit`), Step sandbox (`end-run`, scratch), Kinds (`cppcheck/` in a gate copy) |
| R27 | `scripts/audit`, Kinds (`mutation`, `scorer`) |
| R28 | `scripts/audit`, Kinds (`mutmut`) |
| R29 | `scripts/audit`, Kinds (`coverage`) |
| R30 | Makefile, Instance (`remove`, `empty-view`) |
| R31 | `prune-checkouts.sh`, Docker names (`instance_context`), Instance (`project-names` with labels, `remove-checkout`), Store |
| R32 | `check-cleanup`, Instance (`remove-checkout`) |
| R33 | Docker names, rules `docker-name`, `docker-call`, Instance |
| R34 | Instance (`close`, ending the run in the shared container too), Step sandbox (`end-run`, `drop --run`) |
| R35 | removals, rule `old-names` |
| R36 | `smoke-display.sh`, `smoke-test.sh`, Kinds (`compare`) |
| R37 | Instance, `disk-floor.sh`, `fill-vendor.sh`, Store |
| R38 | Image builder (`--amd64`, `--amd64-rootfs`), Instance (`publish_rootfs`), Store (`rootfs`), Kinds (`amd64`) |
| R39 | README (with bats-core in its host prerequisites), developer docs |
| R40 | Records 0007, 0008, 0009 |
| R41 | `docs/README.md`, `GLOSSARY.md` |
| R42 | Docker names, Dockerfile label, rule `old-names` |
| R43 | Change log rows in gate-speed, gate-speed-2, filesystem-hierarchy, parallel-checkouts, test-scaffolding, dev-image-scan; Kinds (shards and static jobs as steps) |
| R44 | `scripts/gate-folder.sh`, removal of `scripts/checkout-id.sh`, README |
| R45 | `scripts/apt-pin-versions`, `scripts/apt-archive-versions.sh`, Instance (`open shared`, `shared`, shared scratch folder), flow 15 |
| R46 | `scripts/scan-dev-image`, Instance (`open shared`, `scan_image`, `shared --with`, shared scratch folder), Image builder (`--quiet`), Kinds (`plain`), flow 15 |
| Q1 | Instance, Step sandbox, measured |
| Q2 | Step sandbox (overlay), Store (seed), measured |
| Q3 | Instance (flow 5), Step sandbox (single-overlay views), Makefile (`_seed`), Kinds (`cppcheck/`), measured per check |
| Q4 | `scripts/audit`, measured |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check`, with a
breach in `scripts/breaches/` that `bin/rules-bite` proves bites.

- **`docker-create`:** only `internal/lifecycle.bash` spells `docker run`,
  `docker create`, `docker start` or `docker volume create`, with no
  exception (R5). Breached today by `scripts/check`, `scripts/audit`,
  `test-one`, the Makefile, `fill-vendor.sh`, `disk-floor.sh`,
  `check-cleanup`, `prune-checkouts.sh`, `smoke-display.sh`,
  `tree-volume.sh` and `apt-pin-versions`, each fixed by this task.
- **`docker-call`:** in `scripts/`, the Makefile and `docker/`, a line
  that runs `docker` with any subcommand (`rm`, `volume rm`, `rmi`,
  `ps`, `volume ls`, `inspect` and the rest) is only in
  `scripts/lib/instance/internal/` or `scripts/build-image.sh` (its
  builds), or is a comment; `tests/host/` and the
  bats files' fake `docker` are outside its folders. So listing and
  removal (R30 to R33) go through Instance. Breached today by every
  `docker-create` breach and by `scripts/check-file`, `cleanup.sh` and
  `prune-checkouts.sh`'s `docker rm` and `docker volume ls`; its breach
  patch adds a `docker volume rm` to `prune-checkouts.sh`.
- **`docker-exec`:** only `scripts/lib/instance/internal/` spells `docker
  exec` or `step-sandbox`, but `tests/host/` and the sandbox tests in
  `docker/step-sandbox/`. Breached today by `scripts/check`'s `dev` and
  `smoke-display.sh`.
- **`shared-drop`:** in `scripts/lib/instance/internal/`, a line spelling
  `docker exec` into the shared container runs the Step sandbox
  (`${_INSTANCE_SANDBOX}` or its path) as its command, so every shared
  command is a sandbox subcommand or runs under `drop` (R17).
- **`host-tests`:** in `tests/host/`, each command a line runs is
  `docker`, one of bats' own (`run`, `load`, `skip`) or a Bash builtin, and
  each path it writes is under `$BATS_TEST_TMPDIR` (R25).
- **`rootfs-export`:** only `scripts/build-image.sh` spells `docker build`
  with `--output`.
- **`docker-name`:** only `scripts/instance-name.sh` and the Dockerfile's
  title label spell `softwareforliberty-solibre-os`; **`old-names`:** no
  file spells `myfoss-os` (R35, R42). Breached today by the Makefile's
  `VOLPFX`, `scripts/check`, `scripts/audit`, `scripts/cleanup.sh` and the
  scripts that name containers.
- **`store-writer`:** only `scripts/lib/instance/internal/` spells
  `--store-writer`, and `instance::shared` itself takes no such option: only
  Instance's own Store calls (`_instance::store --writer`) set it (R5, R20).
- **`sandbox-privilege`:** only `docker/instance/capabilities`, the Step
  sandbox and its tests spell `SYS_ADMIN`; the Step sandbox sources nothing and
  runs no program by a path under `/checkout`, `/work`, `/store` or `/os`
  (R17).
- **`store-writes`** keeps its meaning; it now also lets the Step sandbox
  spell `/store` in its binds. **`vendor-folder-name`:** no file spells
  `volume-subpath=`, and only `scripts/vendor-folders.sh` forms a vendor
  folder's name.
- **`instance-entry`:** outside `scripts/lib/instance/`, no file sources
  `internal/` or calls an `_instance::` function; callers and their tests
  use only `instance.bash` and `scripts/instance`.
- `cleanup-trap`, `image-build-tag` and `store-entry` stay as they are.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-04 | Instance, Store, Makefile | Flow 8 runs the commit's own `make _seed`, which also builds the gate's prerequisites; `seed build` prunes nothing, and the host prunes under a machine `seeds` hold that flow 1 holds shared until the volume is labelled; the archive is sent whole | architecture-reviewer 1 and 7, bug-reviewer 3, performance-reviewer 3, spike round 1 |
| 2026-12-04 | Instance (flows 1, 2), holds | Order of a replacement's exclusive hold and re-checks; image build, create and collection under the `image` hold; shared ensured whenever a checkout's container or volume is missing; a failed `master` image keeps the running shared container; the hold mutex is reapable; reaping ends the dead run | architecture-reviewer 2 and 3, spec-reviewer 7 and 8, bug-reviewer 4, 5 and 6, resource-leak-reviewer 3 |
| 2026-12-04 | Image builder, Instance | `<h>` and the build context are the tracked inputs only; capabilities and seccomp profile come from the image's labels | bug-reviewer 19, project-docs-reviewer 5, spike round 1 |
| 2026-12-04 | Instance | `open run --audit` and `instance::empty` replace public holds; the Run handle is a named boundary type carrying the vendor-fill marker; shared streams and vendor fills come from the context's tree | architecture-reviewer 5 and 6, bug-reviewer 8, spike round 1 |
| 2026-12-04 | Step sandbox (flow 4) | The step runs in the foreground; no `--as-pid-1`; the setup mounts `/tmp` itself, with device nodes; the setup stays out of the step's cgroup and keeps its state per run on a `/run/solibre` tmpfs | bug-reviewer 1 and 10, spec-reviewer 14 and 15, architecture-reviewer 8, resource-leak-reviewer 4, project-docs-reviewer 4 |
| 2026-12-04 | Step sandbox | `run` takes no seed; capability allow-list; bind sources resolved and kept under their roots; `/store/seed` and `/store/amd64` read-only to steps; checks guard host bugs only | security-reviewer 1, 3 and 4, spike round 1 |
| 2026-12-04 | Step sandbox, record 0008 | A view is one overlay with `obj/` and the seed as lower layers, depth 1, not stacked on the checkout's overlay | performance-reviewer 4, spike round 1 |
| 2026-12-04 | Kinds | A gate copy's steps see `cppcheck/` at `/os/build/cppcheck` | performance-reviewer 2, spike round 1 |
| 2026-12-04 | Store | `rootfs stage`, `commit`, `abandon` replace `rootfs publish` | bug-reviewer 11, spike round 1 |
| 2026-12-04 | Sandbox tests | The host tests take the container's name from the `sandbox` check and fail, never skip, without it | spec-reviewer 5, bug-reviewer 13, spike round 1 |
| 2026-12-04 | Testing | Q3 reported per check against the baseline | performance-reviewer 1, spike round 1 |
| 2026-12-04 | Instance (flows 1, 8, State) | `seeds` is held shared only around the `seed list` re-check and the volume create, never across a seed build; one prune seeds function, run after the volume is labelled, called by flows 1 and 11 | architecture-reviewer 1 and 3, design round 4 |
| 2026-12-04 | Instance (`open shared`, flows 1, 2, 9, 15, State, Boundary types) | A hold order (`container`, folders, `shared`, `seed-build`, `seeds`, `image`); `container` taken exclusively before `image`; `image` held only for build, create or replace and collection; the shared container's hold named `shared`; `scan-dev-image` opens `command` before `shared` | architecture-reviewer 2, design round 4 |
| 2026-12-04 | Instance (flow 1, Testing), Store (`seed prepare`) | Instance checks `master`'s Makefile for `_seed` on the host; `seed prepare` only unpacks | architecture-reviewer 4, design round 4 |
| 2026-12-04 | Instance (`shared --master`, Boundary types, flow 8) | `instance::shared --master` streams `git archive master` of the paths, for `master`'s vendor fill | architecture-reviewer 5, design round 4 |
| 2026-12-04 | Instance (`shared --commit`, flows 1, 8, Boundary types, Testing) | Flow 1's `<commit>` is flow 8's only input: `instance::shared --commit <commit>` replaces `--master`, and the tree and vendor folders come from `git archive <commit>` and its pins | architecture-reviewer 1, design round 5 |
| 2026-12-04 | Instance (flow 1) | An existing volume's seed is checked in its own part, when its container is missing or stopped, holding `container` and `shared`, rebuilt under `seed-build` before the `image` part; a failed rebuild fails the run | architecture-reviewer 2, design round 5 |
| 2026-12-04 | Instance (flows 1, 2, Testing) | R1's exception: a `master` image without the sandbox labels gives way to the run's tree's image, with R1's line, and new volumes' seed is `none` | spec-reviewer 1, spec round 8: the user's answer to Q22 |
| 2026-12-04 | Instance (flow 2, Testing) | R1's exception is read from `master` head's `docker/instance/` files by `git cat-file -e`, so `master`'s image is not built under it; a child worktree or gate copy ensures the shared instance with its own tree's image and may replace it (R15) | spec-reviewer 1 and 2, spec round 9 |
| 2026-12-04 | Instance (flow 1, Testing) | The shared-instance part and the existing volume's seed check run whenever the container is to be created, started or replaced, a replacement included | architecture-reviewer 1, design round 6 |
| 2026-12-04 | Instance (flow 1, Testing) | Under R1's exception an existing volume's missing labelled seed is not rebuilt on the run's tree's image: the run fails with the named line | architecture-reviewer 2, design round 6: record 0007 |
| 2026-12-04 | Instance (flows 2, 8, `seed-build` hold, `shared`), Step sandbox (`seed` kind, `init --shared`, `drop`), Store (`seed prepare`, `publish`, `abandon` replace `seed build` and its lock), Kinds, Sandbox tests, record 0007 | The seed build is a sandboxed `seed` step of the shared instance with no network; the shared container takes the image's capabilities and seccomp profile; its other steps run under `drop`, holding Docker's default set | The user's answer to spike open question 2 (security-reviewer 2, spike round 1) |
| 2026-12-04 | Instance (flows 1, 11, Boundary types, Errors, Testing) | Container and work volume carry `org.solibre.root`; Instance refuses one labelled with another root with R2's line; prune judges liveness by that label | spec-reviewer 5, architecture-reviewer 1, spike round 2 (two clones' main checkouts shared `-main`) |
| 2026-12-04 | Instance (flows 1, 8, State) | Flow 8 takes `seeds` shared right after the publish, under `seed-build`, and holds it until flow 1 has created the labelled volume; the spike's one exclusive `seeds` hold is rejected and `seed-build` stays | architecture-reviewer 2, spike round 2 (the spike's report of a self-deadlock read an earlier flow 1) |
| 2026-12-04 | Instance (State, Testing) | The holds' mutex is a kernel file lock taken by a short-lived helper, so nothing is reaped and two takers never act on one dead holder; every open reaps every dead holder of both lock dirs; a shell holding `shared` never replaces the shared container | bug-reviewer 1 and 3, resource-leak-reviewer 3 and 7, spike round 2 |
| 2026-12-04 | Instance (`shared`, flow 3), Step sandbox (`drop`), rule `shared-drop` | Each shared call has its own scratch folder, kept in a global; every command in the shared container is a sandbox subcommand or runs under `drop`; `drop --run` joins the run's cgroup, which close ends; `drop` without `--store-writer` sees `seed/` and `amd64/` read-only | spec-reviewer 3, security-reviewer 3 and 4, resource-leak-reviewer 1 and 2, spike round 2 |
| 2026-12-04 | Store | Seed and root filesystem stages live in `seed/.stage-*` and `amd64/.stage-*`, read-only to steps, and listings skip them | security-reviewer 1, spike round 2 |
| 2026-12-04 | Step sandbox | `init --seed` refuses a seed cache that differs from the label | spec-reviewer 6, spike round 2 |
| 2026-12-04 | Sandbox tests | The `sandbox` check also runs the shared container's sandbox tests, its name in `SOLIBRE_SHARED_CONTAINER` | spec-reviewer 7, spike round 2 |
| 2026-12-04 | Docker names (`instance_context`), Testing | A main checkout's checkout name is `main-` and `checkout-suffix.sh`'s hash of its root's path | The user's answer to spec Q23, spike round 2 |
| 2026-12-04 | Instance (flow 1) | The existing-volume part drops the `seeds` hold flow 8 returns with as soon as it returns | architecture-reviewer 1, design round 7 |
| 2026-12-04 | Docker names | `instance_context` takes a main checkout's `<hash6>` from a new `checkout-suffix.sh --hash`, so the rule has one owner | architecture-reviewer 2, design round 7 |
| 2026-12-04 | Docker names, Boundary types, flow 11 | The root and its label are the resolved path; `make clean` calls `instance remove` before removing `build/` | spec-reviewer 1 and 2, spec round 11 |
| 2026-12-04 | Instance (`shared`, `scan_image`, close), Step sandbox (`end-run`) | A shell's shared calls run in the cgroup of its own hold id, not the run's, so a joined command's calls end with it; `instance::shared` also takes `--stdin` and `--store-writer`; `end-run` removes `/var/tmp/solibre/<id>`, which is how close and reaping remove the shared scratch folders; the shared functions are in `internal/calls.bash` | Building batch 5 (the joined commands of a run are not the run's owner) |
| 2026-12-04 | Instance (flow 7, Run handle) | The vendor fill's marker is in the owner's host folder, which the Run handle carries to commands that join; the fill is in `internal/vendor.bash` | Building batch 5 |
| 2026-12-04 | Instance (flow 1, 8, 9) | A new work volume is made, with its seed settled, by the checkout's `before_make`, before the `image` hold, which no seed build spans; the seeds are in `internal/seeds.bash`, the image collection and `publish_rootfs` in `internal/images.bash`; the seed step runs under the requesting shell's id; an unlistable Store counts as no seed tree | Building batch 5 |
| 2026-12-05 | Interfaces (the callers), Instance (`open command --if-running`) | `scripts/check-file` opens with `instance::open command` and never passes a file unchecked, where it passed every file when no instance ran; `--if-running` has no caller | The brief's must-fix for batch 6 (an unattended decision: it keeps to the task's goal of checking through the checkout's instance) |
| 2026-12-05 | Interfaces (the image builder) | `scripts/build-image.sh --check` runs docker's build checks on the context it makes and builds nothing, so the gate's `dockerfile build checks` runs no docker command itself (rule `docker-call`) | Building batch 6 |
| 2026-12-05 | Interfaces (the callers) | `scripts/check-file` follows ShellCheck source directives through any number of files, as the gate lints every file, so a file that sources Instance's library is linted with its internals | Building batch 6 |
| 2026-12-05 | Interfaces (the Bash and CLI lists) | `instance::prune_seeds` and `instance::collect_images`, with the verbs `prune-seeds` and `collect-images`, are listed, and so are the verbs that open nothing or the shared instance alone | Review round 1: architecture-reviewer 2, resource-leak-reviewer 1 |
| 2026-12-05 | Instance (`shared`), rule `store-writer` | `instance::shared` and the `shared` verb take no `--store-writer`; Instance's Store calls set it internally; the rule `store-writer` is listed and keeps the spelling inside `internal/` | Review round 2: architecture-reviewer 1, spec-reviewer 4 |
| 2026-12-05 | Kinds (`mutmut`) | The checkout is read-only, so a mutant of a file-deleting tool cannot delete its files | Audit-fix 1 (spec R28) |
| 2026-12-05 | Callers (`scripts/check`, `scripts/check-cleanup`) | `scripts/check` in a check-all or audit child names the tidy cache's owner as the parent checkout, so the child's cleanup only empties its view | Review round 3: bug-reviewer 1, spec-reviewer 1 and 2 |
| 2026-12-05 | Kinds (`amd64`), Instance (flow 1) | The `amd64` kind sees the store read-only; the collection also removes an amd64 image whose `<h>` no container's dev image has, with `amd64/<h>/` | audit-fixes R3 and R8, project-docs-reviewer 1 and 2 |
| 2026-12-12 | Kinds (`mutmut`) | The `mutmut` kind is unused: the audit no longer runs mutmut, and the kind goes with the next image change | mutation-scope R25 |
