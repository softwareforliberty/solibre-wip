# 7. Steps share one container per checkout, sandboxed per step

One audit started 365 containers, each isolating one step with its own
flags. Now each checkout has one long-lived, offline container, and every
step reaches it by `docker exec` through the image's step sandbox: `bwrap`
for its own processes, `/tmp`, network and read-only paths, `setpriv` for
its user and capabilities, and a pids cgroup of its own for its limits. The
container holds `CAP_SYS_ADMIN` and `CAP_NET_ADMIN`, and runs under Docker's
default seccomp profile with `pivot_root` added, which `bwrap` needs. Only the
sandbox's setup and its tests, code of the image, ever hold `CAP_SYS_ADMIN`;
no step does. The threat is runaway mutants and test bugs, such as a fork bomb or a
sweep that kills every process, not hostile code: the sandbox contains
accidents, and isn't hardened against a step that sets out to escape.

The shared container, which keeps the network for fetches and scans, is
created with the same capabilities and profile, so that the one build it
runs, a seed tree's, is a step of this sandbox with no network: no build
of the project runs with a network, and nothing a build quietly fetched
reaches every checkout's lower layer. Its other steps aren't sandboxed,
but start through the sandbox's `drop`, which leaves them only Docker's
default set, so there too only the setup holds `CAP_SYS_ADMIN`.

## Considered options

- **A container per step** (before): every isolation flag for free, but a
  create and a destroy per step, 365 an audit, and their volumes.
- **`seccomp=unconfined`:** works too, but lifts every other filter of the
  default profile along with the one `bwrap` needs.
- **User namespaces, with `systempaths=unconfined`:** `bwrap` could change
  the user itself, but the container would see `/proc` unmasked.
- **`RLIMIT_NPROC` for the process limit:** the kernel exempts root and
  holders of `CAP_SYS_ADMIN`, and counts across the whole VM.
- **`--privileged`:** every device and capability, for no step's need.
- **The seed build unsandboxed in the shared container,** with Docker's
  default set: simpler, but it builds with the network and the whole
  store writable.
- **The seed build in the requesting checkout's container:** offline
  already, but built with that checkout's image, not `master`'s, so a
  seed tree would depend on who asked.

## Consequences

- The VM's cgroup2 mount has no `nsdelegate`, so a process holding
  `CAP_SYS_ADMIN` in the container could lift the container's own limits.
  The setup therefore refuses to give a step `CAP_SYS_ADMIN`, runs no file
  of the checkout, and shows each step `/sys/fs/cgroup` and `/proc/sys`
  read-only.
- What a container is created with that may change, the seccomp profile and
  the capabilities, lives in files of `docker/instance/` that the image
  copies, so a change to them is a change of image and replaces the
  container.
- Every step of a checkout depends on one container: when Docker Desktop
  restarts, the next step starts it again, and the sandbox's mounts and
  cgroups are made again as they're needed.
