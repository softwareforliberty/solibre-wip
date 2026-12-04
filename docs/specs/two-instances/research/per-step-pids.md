# How can each `docker exec` step in one long-lived container get its own 4,096-process limit?

Checked: 2026-12-04, against Docker Desktop Engine 29.9.3 (containerd
v2.4.2, runc 1.5.3), Linux VM kernel 7.0.14-linuxkit, cgroup v2, cgroupfs
driver; kernel v7.0 source and docs; runc v1.5.3 source. Experiments ran
on this machine with `ubuntu:24.04`.

## Answer

Use a pids cgroup per step, delegated inside the container. No new
`docker run` flag is needed beyond `--cap-add SYS_ADMIN`, because Docker
29.9.3 already gives each container a private cgroup namespace on cgroup
v2. The sandbox setup (holding `CAP_SYS_ADMIN`) does the following:

1. Once per container: remount `/sys/fs/cgroup` read-write, move PID 1
   into a child cgroup (such as `/init`), and write
   `+pids +cpu +cpuset` to the root's `cgroup.subtree_control`.
2. For each step: create `/sys/fs/cgroup/<step>`, write `4096` to its
   `pids.max`, and move itself into it.
3. Then start the step in its own cgroup, mount and PID namespaces, with
   `/sys/fs/cgroup` bind-mounted read-only and `CAP_SYS_ADMIN` dropped.

The limit is in the kernel, it holds for root, it counts threads, and it
is per step. `RLIMIT_NPROC` doesn't work for these steps; bwrap and
systemd-run give no such limit by themselves.

## Findings

- **cgroup namespace:** Docker 29.9.3 here lists `name=cgroupns` in its
  security options. A plain `docker run` already shows `0::/` in
  `/proc/self/cgroup`, so `--cgroupns private` is the default and
  harmless to state. [1]
- **Read-only cgroupfs:** Docker mounts `/sys/fs/cgroup` read-only. With
  only `--cap-add SYS_ADMIN` (no `--privileged`),
  `mount -o remount,rw /sys/fs/cgroup` succeeds under the default seccomp
  profile, and so does a fresh `mount -t cgroup2`. [1]
- **Controllers:** inside the container, `cgroup.controllers` lists
  `cpuset cpu io memory hugetlb pids rdma`. [1]
- **No internal process rule:** a cgroup can hand domain controllers to
  its children only when it holds no processes itself. So PID 1 and the
  setup shell must first move into a child cgroup (`/init`). After that,
  writing `+pids +cpu +cpuset` to the root's `cgroup.subtree_control`
  succeeded. [1][3]
- **Where `docker exec` lands:** once the container's cgroup has
  controllers enabled, a new `docker exec` process can't join it.
  runc 1.5.3's `addIntoCgroupV2` then falls back to the cgroup of the
  container's init process. Observed: a later `docker exec` showed
  `0::/init`. Each step's setup therefore starts in `/init` and moves
  itself into its own child. [1][4]
- **What a pids cgroup counts:** it caps "the number of tasks", and its
  PIDs are TIDs, so threads count. The kernel docs name the fork bomb as
  the reason the controller exists. `pids.max` is a hard limit on
  non-root cgroups. [3]
- **Experiment, with a small limit:** step "bomb" had `pids.max=50` and a
  bounded loop that tried 200 background `sleep`s.
  - Its fork attempts failed at the limit: `pids.peak` was 50, and
    `pids.events` read `max 3`.
  - Meanwhile step "other", in its own cgroup with limit 50, started all
    20 of its processes (`failed=0`).
  - Both steps ran as uid 0 with Docker's default capabilities
    (`CapEff 00000000a80425fb`, the default set without `CAP_SYS_ADMIN`). [1]
- **The step can't undo its limit:** inside a step (new cgroup namespace,
  `/sys/fs/cgroup` bind-mounted read-only, no `CAP_SYS_ADMIN`), each of
  these failed:
  - raising `pids.max`;
  - writing `cgroup.procs` to leave its cgroup;
  - `mount -o remount,rw /sys/fs/cgroup`.

  Cgroup file writes are checked only by file permissions, so a root step
  that sees a writable cgroupfs could lift its own limit. Keeping the
  mount read-only and dropping `CAP_SYS_ADMIN` (so it can't remount or
  unmount) is what makes the limit hold. [1]
- **The container's own limit is not a wall against the setup:** the
  VM's cgroup2 mount has no `nsdelegate` option. Without it, the
  namespace root is not a delegation boundary. A `CAP_SYS_ADMIN` process
  in the container wrote `99999` over the container's own `pids.max`
  (set by `--pids-limit 20000`), and the write held. So only the image's
  sandbox wrapper may ever hold `CAP_SYS_ADMIN`, as R17 already says.
  [1][3]
- **Sizing the container limit:** each container-level limit is an
  ancestor of the step cgroups. With `--pids-limit` set, it must be at
  least the number of concurrent mutation steps times 4,096, plus the
  other steps. Otherwise one bombing step can use up the container's
  total and block its siblings. The VM's `pid_max` is 4194304 and
  `threads-max` 79759. [1]
- **Why `RLIMIT_NPROC` fails, part 1:** in `copy_process`, the kernel
  skips the `RLIMIT_NPROC` check when the task's user is `INIT_USER`
  (uid 0) or holds `CAP_SYS_RESOURCE` or `CAP_SYS_ADMIN`. It counts per
  uid through ucounts, so without a user namespace the count spans the
  whole VM. [2]
- **Why `RLIMIT_NPROC` fails, part 2:** a mutation step must keep
  the nine of KEPT_CAPS (R21), which include `CAP_SETUID`. A non-root
  step could call `setuid(0)` and become exempt. So running mutation
  steps as a distinct non-root uid, under `setpriv` or otherwise, can't
  enforce the limit while R21 holds. It would also need a uid unique
  across every container on the VM. [1][2]
- **bwrap:** it has `--unshare-cgroup` (a new cgroup namespace) but no
  option that sets a pids or other resource limit. It can only run inside
  a cgroup that the setup has already made. [5]
- **systemd-run:** not checked by experiment. Its `-p TasksMax=` would
  need systemd running as PID 1 in the container, which the image doesn't
  do. Under the hood it writes the same `pids.max`.

## Sources

1. Experiments on this machine, read 2026-12-04:
   - `docker version` and `docker info`: Engine 29.9.3, runc 1.5.3,
     cgroup v2, security options `seccomp` and `cgroupns`.
   - Containers `myfoss-os-research-cg1` to `cg4` (`--rm`,
     `--network none`, `--cap-add SYS_ADMIN`), each removed afterwards.
2. Linux v7.0 `kernel/fork.c`, lines 2088-2093 (the `RLIMIT_NPROC` check
   in `copy_process`),
   https://raw.githubusercontent.com/torvalds/linux/v7.0/kernel/fork.c,
   read 2026-12-04.
3. Linux v7.0 `Documentation/admin-guide/cgroup-v2.rst`:
   - `nsdelegate`, line 187;
   - "No Internal Process Constraint", line 507;
   - the PID controller and `pids.max`, lines 2381-2397,

   https://raw.githubusercontent.com/torvalds/linux/v7.0/Documentation/admin-guide/cgroup-v2.rst,
   read 2026-12-04.
4. runc v1.5.3 `libcontainer/process_linux.go`,
   `setnsProcess.addIntoCgroupV2` (falls back to the init process's
   cgroup),
   https://raw.githubusercontent.com/opencontainers/runc/v1.5.3/libcontainer/process_linux.go,
   read 2026-12-04.
5. bubblewrap manual, `bwrap.xml` on main (the only cgroup options are
   `--unshare-cgroup` and `--unshare-cgroup-try`),
   https://raw.githubusercontent.com/containers/bubblewrap/main/bwrap.xml,
   read 2026-12-04.

## Not settled

- **The step side used `unshare` and `setpriv`, not bwrap.** Whether bwrap
  itself does the namespace and mount part in this container is Q10. The
  cgroup steps happen before bwrap and don't depend on it.
- **The full 4,096 limit was not run:** only a limit of 50 was tested.
  The same kernel check applies at any value.
- **Thread counting:** that threads count toward the limit rests on the
  kernel docs. It was not measured.
