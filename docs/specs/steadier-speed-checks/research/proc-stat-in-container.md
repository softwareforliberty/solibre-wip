# Does /proc/stat's `cpu` line, read inside an instance container, count the whole engine's CPU use, as /proc/loadavg does?

Checked: 2026-12-30, against Docker Desktop with Docker Engine 29.10.2 and
kernel 7.0.14-linuxkit, which are installed here (10 CPUs). The kernel and
moby sources I read are their current master, not the installed tags.

## Answer

Yes. Inside a container, /proc/stat is the kernel's own system-wide file.
Its `cpu` line adds up every CPU of the engine, busy time from other
containers' processes included, as /proc/loadavg does. That holds even when
the container is pinned with `--cpuset-cpus`, as a limited instance is: the
file still lists all of the engine's CPUs (`cpu0` to `cpu9`), while `nproc`
follows the cpuset. Nothing namespaces it (no LXCFS) in the instances'
setup.

## Findings

- The kernel's `show_stat` sums the `cpu` line over `for_each_possible_cpu`
  and prints one `cpuN` line for each `for_each_online_cpu`. It consults no
  PID, cgroup, user or cpuset namespace. The time namespace is the only
  namespace it uses, and only to shift `btime`. [1]
- Docker's default spec masks and makes read-only a set of /proc paths, and
  neither /proc/stat nor /proc/loadavg is among them. A container therefore
  sees the kernel's real files. [2]
- A throwaway container's /proc is a plain `proc` mount. Nothing is
  mounted over /proc/stat or /proc/loadavg (that is what LXCFS would do),
  and the file has 10 `cpuN` lines. [3]
- The instance's own options add `--cpuset-cpus` and `--cpu-shares` when
  `build/instance-cpus` exists, and no LXCFS or /proc bind mount. [4]
- The experiment ran while the engine was already busy (the engine's load average
  about 9). An idle observer container pinned to CPU 1 ran only `sleep 2`
  between two reads. It measured the aggregate `cpu` line at 71% busy, with
  CPUs 3, 4, 6, 7 and 8 at 100%. All of that busy time belonged to other
  containers' processes. After a throwaway busy loop pinned to CPU 0
  started, a second sample read 79%, with `cpu0` at 100%. The background
  load moved between the two samples, so the A/B delta is noisy. The
  baseline alone settles the question: an idle container sees the other
  containers' busy time. [3]

## Sources

1. Linux kernel, `fs/proc/stat.c` (`show_stat`), master,
   https://raw.githubusercontent.com/torvalds/linux/master/fs/proc/stat.c,
   read 2026-12-30.
2. moby, `daemon/pkg/oci/defaults.go` (default MaskedPaths and
   ReadonlyPaths), master,
   https://raw.githubusercontent.com/moby/moby/master/daemon/pkg/oci/defaults.go,
   read 2026-12-30.
3. A direct experiment on this machine's engine, 2026-12-30.
   `docker run --rm --network none --cpuset-cpus 1 alpine:3` read
   `head -11 /proc/stat` twice, 2 s apart, before and while
   `docker run --rm -d --network none --cpuset-cpus 0 alpine:3 sh -c 'while :; do :; done'`
   ran. The loop was stopped afterwards and confirmed removed. A further run
   checked `/proc/mounts`, the `cpuN` count and `nproc`.
4. The project's `scripts/lib/instance/internal/lifecycle.bash`
   (`_instance::checkout_create_options`, `_instance::cpu_options`), read
   2026-12-30.

## Not settled

- I read the kernel and moby code at master, not at the installed
  7.0.14-linuxkit and 29.10.2 tags. This code path has been unchanged for
  years, and the experiment on the installed versions agrees with it.
- The A/B delta was noisy because another load was running at the same
  time. The baseline reading settles the question without it.
