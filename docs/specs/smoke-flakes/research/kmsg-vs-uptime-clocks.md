# Which clocks stamp /dev/kmsg records and /proc/uptime, and can they disagree?

Checked: 2026-12-31, against Linux 7.3.3 (the store's source
`/store/vendor/org.kernel.linux@7.3.3-e3a41521cfa3` in the files-app dev
container, the tree `vendor/kernel/org.kernel.linux/get.sh` pins) and the
merged kernel config the build wrote
(`/store/builds/e7/e7ad35e9.../config`).

## Answer

A /dev/kmsg record's `<usec>` field is `local_clock()` (the scheduler clock)
when the record is stored, truncated to whole microseconds. /proc/uptime's first
field is CLOCK_BOOTTIME (`ktime_get_boottime_ts64`), truncated, not rounded,
to hundredths. These are different clocks. `local_clock()` is tied to
CLOCK_MONOTONIC only loosely: once at late boot while it stays "stable", or by a
clamp to the last tick's monotonic time per CPU once it is marked unstable. So a
record written after an uptime read can carry an earlier time, and the kernel
promises no bound on the gap. The smoke's 6426 then 6424 means the kmsg clock
was more than 10 ms behind CLOCK_BOOTTIME at that moment.

From userspace, no `clock_gettime` clock reads `local_clock()`. The only way to
read that clock is to write a marker line to /dev/kmsg and read its record's
`<usec>` back. That record is stamped by the same `vprintk_emit` path, so it
uses the same clock as the core's line. The config does not change the answer
(see the findings).

## Findings

- /proc/uptime: `uptime_proc_show` calls `ktime_get_boottime_ts64(&uptime)`
  (plus the time-namespace offset) and prints `tv_sec.(tv_nsec / 10000000)` with
  `%lu.%02lu`. That is integer division, so the hundredths are truncated. [1]
- CLOCK_BOOTTIME is the monotonic clock plus `offs_boot`, the time spent
  suspended (`ktime_get_mono_fast_ns() + offs_boot`), so it equals
  CLOCK_MONOTONIC in a guest that never suspends. [2]
- The record's timestamp is `ts_nsec = local_clock();`, taken at the start of
  `vprintk_store` and stored as `r.info->ts_nsec`. [3]
- The /dev/kmsg header is `"%u,%llu,%llu,%c%s;"` with `ts_usec =
  ts_nsec / 1000` (`do_div`), so the microseconds are truncated. The header does
  not depend on `printk_time` or CONFIG_PRINTK_TIME, which only switch the
  `[  64.24]` prefix on console and syslog text (`print_time` in
  `info_print_prefix`). [3]
- A write to /dev/kmsg (`devkmsg_write` → `devkmsg_emit` → `vprintk_emit`)
  goes through the same store path, so a userspace marker line gets a
  `local_clock()` stamp, taken on the writing CPU. Such writes are rate-limited
  per open file unless `printk.devkmsg=on`, and a dropped write still returns
  success. [3]
- Services' stdout and stderr go to /dev/kmsg. init's `spawn_row` starts each
  service with `.device = <virtual devices>/kmsg`. So display-core's "worker …
  ended" line is a /dev/kmsg write, stamped when display-core writes it. [6]
- /virtual/processes is a procfs mount (`{ "proc", "proc",
  SOLIBRE_PATH_VIRTUAL_PROCESSES, "proc" }`), so /virtual/processes/uptime is
  /proc/uptime. [6]
- `local_clock()` in sched/clock.c, built because
  CONFIG_HAVE_UNSTABLE_SCHED_CLOCK=y [5], works in one of two modes. While
  `__sched_clock_stable` is set it returns `sched_clock() +
  __sched_clock_offset`. Otherwise it returns a per-CPU value: the last tick's
  CLOCK_MONOTONIC time (`tick_gtod`) plus the `sched_clock()` delta, clamped to
  `[max(tick_gtod, previous), tick_gtod + TICK_NSEC]`. [4]
- In stable mode the offset is set once, at the late_initcall switch, so that
  `ktime_get_ns() + __gtod_offset == sched_clock() + __sched_clock_offset` holds
  at that instant (the comment says "We want" this). After that the two run
  freely, and any rate difference between sched_clock (TSC through cyc2ns) and
  the timekeeping clocksource builds up as drift with no bound. [4]
- In unstable mode the value can lag the current monotonic time by however long
  ago that CPU last updated `tick_gtod`, less at most one tick (TICK_NSEC = 1 ms
  at HZ=1000). [4][5]
- The file's own warning says time can go backwards between CPUs ("when
  comparing cpu_clock(i) to cpu_clock(j) for i != j, time can go backwards").
  The smoke's two events can happen on different CPUs (`-smp 2`). [4][7]
- On x86, `native_sched_clock()` reads the TSC through `__cycles_2_ns`, or
  jiffies when there is no TSC. `mark_tsc_unstable` and the clocksource watchdog
  (`tsc_cs_mark_unstable`) call `clear_sched_clock_stable()`, which switches
  local_clock to unstable mode. kvmclock replaces sched_clock only when
  `kvm_para_available()`. [8]
- The config the build uses is x86_64_defconfig + kvm_guest.config +
  config/kernel.config [7]. It has CONFIG_PRINTK_TIME=y,
  CONFIG_HAVE_UNSTABLE_SCHED_CLOCK=y, CONFIG_HZ=1000, CONFIG_NO_HZ_IDLE=y,
  CONFIG_PARAVIRT=y, CONFIG_PARAVIRT_CLOCK=y, CONFIG_KVM_GUEST=y and
  CONFIG_X86_TSC=y. None of these makes the kmsg stamp use CLOCK_BOOTTIME or
  CLOCK_MONOTONIC. [5]
- QEMU runs `-machine q35 -cpu max -smp 2` with no `-accel`/`-enable-kvm`
  option, and the dev container has no /dev/kvm, so the guest runs under TCG.
  [7]
- Arithmetic for the failure: uptime 64.26 means CLOCK_BOOTTIME was at least
  64.260 s at the read. A later record at 6424 hundredths means local_clock was
  below 64.250 s at the write. So local_clock was more than 10 ms behind, and
  the gap at the read itself was at least that. [1][3]

## Sources

1. fs/proc/uptime.c, `uptime_proc_show`, Linux 7.3.3, store source
   `/store/vendor/org.kernel.linux@7.3.3-e3a41521cfa3`, read 2026-12-31.
2. kernel/time/timekeeping.c (the `offs_boot` handling, ~lines 271, 614), same
   tree, read 2026-12-31.
3. kernel/printk/printk.c: `info_print_ext_header` (~641-661),
   `devkmsg_write`/`devkmsg_emit` (~727-800), `vprintk_store` stamp
   (~2285-2371), same tree, read 2026-12-31.
4. kernel/sched/clock.c: header comment, `__sched_clock_offset`,
   `__set_sched_clock_stable`, `sched_clock_init_late`, `sched_clock_local`,
   `local_clock_noinstr`, `local_clock` (~20-330), same tree, read 2026-12-31.
5. Merged kernel .config,
   `/store/builds/e7/e7ad35e914fc3cf60347bfd2a1d7e32a3b44069ec0197460abfc5ae8ee82f8dd/config`,
   read 2026-12-31.
6. Project code: src/commands/org.solibre.init/steps/services.c
   (`spawn_row`, ~190-215) and steps/early-boot-steps.c (line 49), read
   2026-12-31.
7. Project build and boot: Makefile ~2196-2204 (defconfig + kvm_guest.config +
   config/kernel.config merge), scripts/during-make/run-boot-qemu.sh ~208-231
   (QEMU arguments), and no /dev/kvm in the container, read 2026-12-31.
8. arch/x86/kernel/tsc.c (`native_sched_clock` ~237-257,
   `tsc_cs_mark_unstable` ~1126, `mark_tsc_unstable` ~1194) and
   arch/x86/kernel/kvmclock.c (~116-344), same tree, read 2026-12-31.

## Not settled

- Which local_clock mode this guest runs in under TCG is a runtime question:
  stable (TSC, free-running offset) or unstable (TSC marked unstable by the
  watchdog, so the per-CPU tick clamp). So is how large the gap grows over a
  smoke run. No boot log was found in the checkout or the container to show the
  "sched_clock: Marking stable" / "Marking TSC unstable" / "clocksource:
  Switched to" lines. A boot's kmsg would settle the mode, not a bound: the
  kernel promises none in either mode.
- Whether a marker line written to /dev/kmsg right before the kill (on
  possibly a different CPU from display-core's later write) always compares
  in order with the core's line is not promised either, given the
  cross-CPU warning in [4]. It removes the BOOTTIME-vs-local_clock drift, but
  not the per-CPU skew in unstable mode.
