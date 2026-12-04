# Does bubblewrap work inside a long-lived `--network none` Docker Desktop container with `CAP_SYS_ADMIN` under Docker's default seccomp and AppArmor profiles, and with which flags?

Checked: 2026-12-04. Tested against bubblewrap 0.9.0-1ubuntu0.3 (the Ubuntu
24.04 arm64 package) inside the dev image `myfoss-os-dev-better-infra-ef764d`
(Ubuntu 24.04.5), on Docker Desktop with server 29.9.3 on Apple silicon. Also
read moby `docker-v29.9.3`, which vendors moby/profiles/seccomp v0.2.4.

## Answer

No, not with Docker's default seccomp profile. Every bwrap run fails with
`bwrap: pivot_root: Operation not permitted`. The default profile does not
allow `pivot_root` at all, and `CAP_SYS_ADMIN` does not change that.

It works with **both** of these:

- `--cap-add SYS_ADMIN`, which the profile needs before it allows `mount`,
  `unshare`, `setns`, `clone` with namespace flags and the like.
- A custom seccomp profile, `--security-opt seccomp=<file>`: Docker's default
  profile with `pivot_root` added to its CAP_SYS_ADMIN-only group.
  `seccomp=unconfined` would also work, but it lifts every other limit too.

`apparmor=unconfined` is not needed. This VM's kernel has no AppArmor, so that
flag does nothing here. `systempaths=unconfined` is not needed either, as long
as bwrap makes no user namespace (no `--unshare-user`, `--uid` or
`--unshare-all`).

With those flags, all five parts were tested and work:

- **(a)** `--unshare-pid --proc /proc` mounts a fresh /proc even with Docker's
  masked paths in place.
- **(b)** `--ro-bind` works on the host bind and on the volume.
- **(c)** `--cap-drop ALL` works. To run as another real uid, bwrap starts
  `setpriv` as the step's first program.
- **(d)** `--perms 1777 --size N --tmpfs /tmp` gives a private /tmp.
- **(e)** `--ro-bind <amd64 rootfs> /` runs x86-64 glibc programs through
  binfmt_misc.

Two needs follow from the tests:

- **`--die-with-parent` (or `--as-pid-1`) is required for R18.** Without it,
  a process left behind keeps the PID namespace alive after the first process
  ends.
- **`--ro-bind /proc/sys /proc/sys` is needed** to stop a uid-0 step with no
  capabilities from writing sysctls.

## Findings

- **Seccomp blocks bwrap by default.** In a container started with
  `--network none --cap-add SYS_ADMIN` and the default seccomp profile, every
  bwrap call failed with `bwrap: pivot_root: Operation not permitted`. That
  included the variant with `--unshare-user`. A plain `unshare -m` followed by
  `pivot_root` failed the same way. [1]
- **The profile never allows `pivot_root`.** The default profile at
  docker-v29.9.3 has `defaultAction: SCMP_ACT_ERRNO`, and `pivot_root`
  appears nowhere in it. Its CAP_SYS_ADMIN-only group allows bpf, clone,
  clone3, fanotify_init, fsconfig, fsmount, fsopen, fspick, lookup_dcookie,
  lsm_*, mount, mount_setattr, move_mount, open_tree, perf_event_open,
  quotactl, quotactl_fd, setdomainname, sethostname, setns, syslog, umount,
  umount2 and unshare. [2]
- **The fix is a copy of that profile with `pivot_root` added to its
  CAP_SYS_ADMIN group,** passed as `--security-opt seccomp=<file>`. The
  container's Seccomp stays at 2, which means filtered. With it, every bwrap
  test below passed. The docker CLI reads the profile from a file path; an
  inline JSON string is rejected with "file name too long". [1]
- **There is no AppArmor here.** `/sys/module/apparmor` does not exist in the
  VM. `docker info` lists the security options `seccomp` (builtin) and
  `cgroupns` only, and `/proc/self/attr/current` returns EINVAL. [1]
- **(a) A fresh /proc works without a user namespace.** Docker masks or makes
  read-only /proc/{bus,fs,irq,sys,sysrq-trigger,interrupts,kcore,keys,scsi,timer_list}.
  Even so, `--unshare-pid --proc /proc` as container root mounts a fresh
  proc. The sandbox sees only its own PIDs (1 2 3 4 5). bwrap then makes
  /proc/sysrq-trigger, /proc/irq and /proc/bus read-only itself. Binding the
  existing /proc is not needed. [1]
- **(a) A user namespace breaks the fresh /proc.** With any user namespace
  (`--unshare-user`, `--uid`, `--unshare-all`), the fresh proc mount fails:
  `Can't mount proc on /newroot/proc: Operation not permitted`. That is the
  kernel's rule against mounts that reveal more than the masked view. Adding
  `--security-opt systempaths=unconfined` to the container fixes it
  (`--unshare-user --uid 1000 --proc /proc` and `--unshare-all` then work).
  So does binding the existing /proc, but then the step sees all 32 of the
  container's PIDs. [1]
- **(a) `kill -9 -1` stays inside.** A step running `kill -9 -1` killed only
  its own processes. A `sleep` outside it and the container went on. [1]
- **(a) Leftover processes outlive the step without `--die-with-parent`.**
  Without that flag, a process the step left behind (`setsid sleep &` or
  `nohup sleep &`) kept running after bwrap returned. bwrap 0.9.0's PID-1
  reaper `do_init` reports the first process's exit to the outer bwrap, but
  keeps waiting until `wait()` gives ECHILD. So the namespace lives until
  every process in it ends. With `--die-with-parent`, the leftover process
  was gone. [1][3]
- **Run bwrap from a wrapper, not as `docker exec`'s direct process.** Run
  that way with `--die-with-parent`, the exec reported exit 137 after the
  inner command finished. Run from a shell, it returned 0. [1]
- **`--unshare-net` needs more than the default capabilities.** Without a
  user namespace, `--unshare-net` failed with
  `loopback: Failed RTM_NEWADDR` under Docker's default capabilities. It
  worked with `--cap-add NET_ADMIN` on the container. The container is
  already `--network none`. Without `--unshare-net`, steps share its loopback
  interface with each other. [1]
- **(b) Read-only binds work.** `--ro-bind` of the host bind (`/os`, type
  fakeowner), of a subfolder of it (`/os/scripts`), and of the named volume
  (ext4 `/docker/volumes/.../_data`) all gave `ro` mounts. Writes to them
  failed with "Read-only file system". The volume was empty, and no volume
  could be created, so only the volume's root was bound, not a subfolder of
  it. A subfolder bind is the same bind mount, as the `/os/scripts` test
  shows.
- **(b) Bind targets must already exist in a read-only root.** bwrap must
  `mkdir` the target, and in a read-only new root that fails:
  `Can't mkdir /os: Read-only file system`. [1]
- **(c) `--cap-drop ALL` empties the step's capability sets.** It gave
  CapPrm, CapEff, CapInh and CapAmb of 0, and NoNewPrivs 1. `mount` was
  denied. bwrap leaves the bounding set as it was, CAP_SYS_ADMIN included.
  With no_new_privs set, the exec'd programs still had CapEff 0.
  `--cap-drop ALL --cap-add CAP_CHOWN --cap-add CAP_DAC_OVERRIDE` gave
  CapEff 3. [1]
- **(c) bwrap's own `--uid` needs a user namespace, so it hits the /proc
  problem above.** `--uid` requires `--unshare-user`. And a user namespace
  only maps the sandbox uid onto the outer uid 0, so the step's real uid is
  still 0.
- **(c) A real uid change works through `setpriv`.**
  `--cap-drop ALL --cap-add CAP_SETUID --cap-add CAP_SETGID --cap-add CAP_SETPCAP setpriv --reuid 1000 --regid 1000 --clear-groups --inh-caps=-all --bounding-set=-all <cmd>`
  gave uid 1000 with every capability set 0, including the bounding set. It
  could not read /etc/shadow or kill PID 1. Without CAP_SETPCAP, `setpriv`
  cannot clear the bounding set. [1]
- **(d) Private /tmp works.** `--perms 1777 --size 2147483648 --tmpfs /tmp`
  gave an empty tmpfs (`size=2097152k`) that allows exec. A script written
  there ran. It did not show the container's /tmp, and uid 1000 could write
  to it. Without `--perms 1777`, the tmpfs is mode 755 and owned by root, so
  uid 1000 cannot write to it. [1]
- **R20 overlay: bwrap 0.9.0 has no overlay option.** Its `--help` lists
  none; `--overlay` came in a later bwrap. Doing the overlay before bwrap
  works. As root in `unshare -m`, `mount -t overlay` with `lowerdir=/` and the
  upper and work directories on a tmpfs, then `bwrap --bind <merged> /`, gave
  a writable root. The step's writes to /etc and /var/tmp went to the upper
  directory only. The container did not see them, and /os stayed read-only. [1]
- **(e) The amd64 rootfs runs under bwrap.** The rootfs came from
  `docker export` of a `--platform linux/amd64` ubuntu:24.04 container, with
  /usr/bin/bash of e_machine 0x3e. `bwrap --ro-bind <rootfs> / --dev /dev --proc /proc --unshare-pid --die-with-parent --cap-drop ALL`
  ran x86-64 programs: `uname -m` gave x86_64, bash 5.2.21 ran, `ldd` showed
  /lib/x86_64-linux-gnu, and `dpkg --print-architecture` gave amd64. It also
  worked as uid 1000 through the rootfs's own setpriv. [1]
- **(e) Rosetta served the exec this time, not QEMU.** The process's
  `/proc/<pid>/exe` was `/run/rosetta/rosetta`. The VM's three x86-64
  binfmt_misc entries were all enabled, each with flags POCF: x86_64
  (/usr/bin/qemu-x86_64), rosetta and rosetta-wrapper. The earlier note
  amd64-binfmt.md saw QEMU serve it. Which handler serves the exec is
  therefore not fixed between VM runs. Both worked. [1][4]
- **A uid-0 step can write to /proc/sys.** bwrap's fresh proc leaves it
  writable, even with every capability dropped. Writes to
  `/proc/sys/kernel/domainname` and `/proc/sys/vm/drop_caches` succeeded.
  Without `--unshare-uts`, the domainname write changed the container's
  value. Adding `--ro-bind /proc/sys /proc/sys` after `--proc /proc` made
  /proc/sys read-only (EROFS). `--remount-ro /proc/sys` did not. [1]

## Sources

1. Experiments on this machine, 2026-12-04. They used `--rm` containers
   `myfoss-os-research-bwrap{,2,3}` from `myfoss-os-dev-better-infra-ef764d`,
   all `--network none --cap-add SYS_ADMIN`. The first used the default
   seccomp profile. The second used the default profile plus `pivot_root`,
   with the worktree bound ro and the build-obj volume bound ro. The third
   added `systempaths=unconfined` and `NET_ADMIN`. Other containers:
   `myfoss-os-research-dl` (fetched the bubblewrap deb),
   `myfoss-os-research-amd64src` (exported for the rootfs) and
   `myfoss-os-research-binfmt` (privileged, read binfmt_misc). All were
   removed, and no volumes or files were left. The ubuntu:24.04 tag that the
   amd64 pull moved was set back to its previous image.
2. Docker's default seccomp profile at moby `docker-v29.9.3`,
   https://raw.githubusercontent.com/moby/moby/docker-v29.9.3/vendor/github.com/moby/profiles/seccomp/default.json
   (moby/profiles/seccomp v0.2.4 per vendor/modules.txt), read 2026-12-04.
3. bubblewrap v0.9.0 `bubblewrap.c`, `do_init`,
   https://raw.githubusercontent.com/containers/bubblewrap/v0.9.0/bubblewrap.c,
   read 2026-12-04. Also the installed `bwrap --help` (0.9.0).
4. .vibes/two-instances/research/amd64-binfmt.md (this run).

## Not settled

- **A subfolder of a volume was not bound,** since no volume could be created
  and the existing one is empty. Only the volume's root was. It is the same
  bind mechanism as the host-folder subfolder that was tested.
- **The real bats suites and `amd64 tools` were not run** under bwrap. Only
  basic programs were.
- **Why `docker exec bwrap --die-with-parent ...` exits 137** when bwrap is
  the exec's direct process was not traced.
- **Which x86-64 handler (Rosetta or QEMU) serves execs** varies, and what
  decides it was not settled.
- **Whether to use `systempaths=unconfined` plus user namespaces, or
  `setpriv`** to change uid, is a design choice. Both were shown to work.
