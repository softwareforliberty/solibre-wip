# How can a mutation step record every file a test program opens and every folder it lists?

Checked: 2026-12-10, against the dev image in this checkout's running
instance (Ubuntu 24.04, glibc 2.39-0ubuntu8.12, Mull 0.37.0 with LLVM
18.1.3, Docker Desktop kernel 7.0.14-linuxkit, aarch64), the instance's
`docker/instance/seccomp.json` and capabilities, the step sandbox at this
worktree's HEAD, compiler-rt at llvmorg-18.1.3 and glibc at glibc-2.39.

## Answer

Use `ptrace`. A mutation step can trace its own child. The seccomp profile
allows `ptrace` and `process_vm_readv`, and the kernel has no Yama and no
AppArmor to stop it. A probe run with the mutation kind's capabilities,
no_new_privs and bwrap namespaces worked: `PTRACE_TRACEME`, syscall stops
and reading path arguments all succeeded, and it recorded every `openat`
path, including one that failed with ENOENT.

The recorder has to be written: strace isn't in the image, and nothing else
that would do this is installed. It should run the built program once,
unmutated, apart from Mull's own runs, with `ASAN_OPTIONS=detect_leaks=0`.
It must follow forks, clones and execs, and record the path of every
open-like, stat-like, exec and `getdents64` syscall. It must fail safe: if
it can't read a path or resolve a directory fd or cwd, or if the run fails,
the inputs are unknown, and R13 mutates the program.

An `LD_PRELOAD` interposer is not exact, because glibc's own functions call
`open` and `opendir` through internal symbols. fanotify, inotify, audit,
eBPF and polling `/proc` all either need capabilities the step doesn't
hold or miss accesses.

## Findings

### What the step sandbox allows

- The instance runs a seccomp profile whose default action is
  `SCMP_ACT_ERRNO`. It allows `ptrace` and `process_vm_readv`
  unconditionally from kernel 4.8 on, and separately when the container
  holds `CAP_SYS_PTRACE`. [1]
- In the same profile, `fanotify_init`, `bpf`, `perf_event_open` and
  `unshare` need `CAP_SYS_ADMIN`. `io_uring_*` isn't listed, so it is
  refused. `open_by_handle_at` needs `CAP_DAC_READ_SEARCH`. [1]
- The container holds `CAP_SYS_ADMIN` and `CAP_NET_ADMIN` on top of
  Docker's default set. It doesn't hold `CAP_SYS_PTRACE`: its live CapEff is
  `a82435fb`, and bit 19 is clear. [2][7]
- A mutation step runs as root with the bounding set
  `chown,setuid,setgid,dac_override,fowner,net_admin,mknod,setpcap,kill`
  and `--no-new-privs`. It has its own pids cgroup (4096), 4 CPUs, and
  bwrap's pid, net, ipc and uts namespaces. [3][4]
- The kernel in the instance is 7.0.14-linuxkit. It has no
  `/proc/sys/kernel/yama`, so no Yama ptrace scope applies. Reading
  `/proc/self/attr/current` returns EINVAL, so there is no AppArmor
  confinement either. [7]
- The probe:
  - **Setup:** It ran in the instance, inside
    `bwrap --unshare-pid --unshare-net --unshare-ipc --unshare-uts` and
    `setpriv` with the mutation kind's bounding set and `--no-new-privs`.
    Its CapEff was `080011eb`, with NoNewPrivs 1 and Seccomp 2.
  - **What worked:** A child called `PTRACE_TRACEME` and exec'd `cat`, and
    the parent set `PTRACE_O_TRACESYSGOOD|PTRACE_O_EXITKILL`. At syscall
    stops it read the registers with `PTRACE_GETREGSET` and the path with
    `process_vm_readv`.
  - **What it recorded:** every `openat` path, the loader's and libc's
    included, `/etc/hostname`, and the missing `/nonexistent`. [7]

### How the mutation programs are built and run

- The audit builds each program with `clang-18`, or `clang++-18`, and Mull's
  plugin (`-fpass-plugin=/usr/lib/mull-ir-frontend-18 -g`). It then runs
  `mull-runner --workers N ... <program> <work folder>` in a mutation
  step. [5]
- C test programs take `TEST_CFLAGS`, which include
  `-fsanitize=address,undefined --coverage`. C++ test programs take ASan
  and UBSan too, except the `worker-sandboxed` and
  `device-helper-sandboxed` kinds. No test program is linked `-static`;
  only init, early-boot and sandbox-check are. The programs are native
  dynamic glibc programs, not musl ones (`ldd` reports glibc 2.39). [6][7]
- Today the key covers all test data through `test-data.sum`. That is
  every non-source file under `tests`, `config` and `src`, plus the
  reference images, vendor pins and stamps. [5][6]

### `ptrace` and the sanitizers

- LeakSanitizer stops the world with its own `PTRACE_ATTACH`. If that
  fails, it reports "LeakSanitizer does not work under ptrace (strace, gdb,
  etc)" and dies. A traced ASan program therefore needs
  `ASAN_OPTIONS=detect_leaks=0` in the recording run. [8]
- For the same reason, recording inside Mull's runs, for example through
  `--test-program`, would tie leak detection to the recorder. A separate
  recording run keeps Mull's runs unchanged. `mull-runner` has a
  `--test-program <PATH>` option. [7]

### Where `ptrace` loses information

- **Non-dumpable tracees:** Memory reads from a tracee need it to be
  dumpable, unless the tracer holds `CAP_SYS_PTRACE`.
  - A test that calls `PR_SET_DUMPABLE 0` stops being dumpable, and so
    does one that changes its uid or gid. For example,
    `device-helper/sandboxed/test_sandboxed.cc` checks that the sandboxed
    helper is not dumpable.
  - After that, `process_vm_readv` and `/proc/<pid>/fd` fail for that
    process. This is kernel behaviour, which the fail-safe rule must
    handle. [9]
- **Unrecorded test:** I did not run a non-dumpable process under the
  probe.
- **Test filters:** The ptrace syscall-entry stop comes before the
  tracee's own seccomp filter, so syscalls the filter refuses are recorded
  too. That only adds inputs. The project's filters use
  ALLOW/ERRNO/KILL_PROCESS, not `SECCOMP_RET_TRACE`. [10]
- **Syscall tables differ by architecture:** aarch64 has no `open`,
  `stat`, `access` or `readlink` syscalls, only their `*at` forms. x86_64
  has both. The recorder must cover the table of each host architecture.
  The probe read syscall number 56, `openat` on aarch64, from x8. [7]

### `LD_PRELOAD`

- glibc 2.39's `opendir` calls the internal `__open_nocancel` and
  `__openat_nocancel`, and `fopen` calls the internal `__open_nocancel` or
  `__open`. Inside libc, `ftw` and `nftw` use `__opendir`, `__lstat`,
  `__stat` and `__fstatat`. None of these internal calls go through a
  preloaded `open`, so an interposer would have to wrap every public entry
  instead (`fopen`/`fopen64`/`freopen`, `opendir`, `scandir`/`scandirat`,
  `ftw`/`nftw`, `glob`, the stat family, `access`, `readlink`, `realpath`,
  `dlopen`, `exec*`). Raw `syscall()` would still get past it, and tests use
  `syscall(SYS_...)`. [11]
- The ASan runtime here is linked statically (clang's default). Its "does
  not come first in initial library list" check runs only for the dynamic
  runtime, so preloading doesn't kill the program. [8]
- A child that clears its environment, or execs with a fresh one, drops
  `LD_PRELOAD`. Test programs fork and enter sandboxes. [10]

### Alternatives that need no new tool

- **fanotify:** Without `CAP_SYS_ADMIN`, a group can only mark inodes, gets
  no pid for other processes' events, and gets no permission events. Steps
  never hold `CAP_SYS_ADMIN` (ADR 0007). [2][12]
- **inotify:** Its syscalls are allowed, but its watches are per inode and
  have to be set up in advance. It doesn't report failed lookups of missing
  files, stat-only accesses (no IN_OPEN), or which process caused an event.
  That would make it miss inputs whose absence matters. [1]
- **audit and eBPF:** audit needs `CAP_AUDIT_CONTROL`, which isn't in the
  bounding set. `bpf` needs `CAP_SYS_ADMIN` or `CAP_BPF`. [1][3]
- **Polling `/proc/<pid>/fd`:** It misses short-lived opens, failed opens
  and stats, so it can't fail safe.

## Sources

1. The instance's seccomp profile, `docker/instance/seccomp.json` (last
   changed in 2743a122), read 2026-12-10.
2. ADR 0007, `docs/adr/0007-steps-share-one-container-sandboxed-per-step.md`,
   and `docker/instance/capabilities`, read 2026-12-10.
3. The step kinds, `scripts/lib/instance/internal/kinds.bash` (the
   `mutation` row), read 2026-12-10.
4. The step sandbox, `docker/step-sandbox/step-sandbox` (`bwrap_options`,
   `priv_options`), read 2026-12-10.
5. `scripts/audit` (`MULL_CC`, `MULL_CXX`, `MULL_PROGRAM`,
   `mutate_program`), read 2026-12-10.
6. `Makefile` (`TEST_CFLAGS`, `CXX_SANITIZE`, `CXX_UNSANITIZED_KINDS`,
   `test_compile`, `TEST_DATA_SUM`/`LIST_TEST_DATA`), and `Dockerfile`
   (Mull 0.37.0 debs, glibc pin), read 2026-12-10.
7. Read-only commands in the running instance
   `softwareforliberty-solibre-os-better-infra-ef764d`: `uname -r`,
   `/proc/sys/kernel/yama`, `/proc/self/attr/current`, `/proc/self/status`,
   `ldd --version`, `mull-runner --version`, `mull-runner --help`, and the
   Python ctypes ptrace probe described above, run under bwrap and setpriv
   with the mutation kind's capabilities. Run 2026-12-10.
8. compiler-rt at llvmorg-18.1.3: `compiler-rt/lib/lsan/lsan_common.cpp`
   (lines 786-791, the ptrace hint and `Die()`),
   `compiler-rt/lib/sanitizer_common/sanitizer_stoptheworld_linux_libcdep.cpp`
   (`PTRACE_ATTACH` at 145, `PR_SET_PTRACER` at 446), and
   `compiler-rt/lib/asan/asan_linux.cpp` (`AsanCheckDynamicRTPrereqs`, which
   returns unless `ASAN_DYNAMIC`). https://github.com/llvm/llvm-project,
   read 2026-12-10.
9. `tests/org.solibre.display/device-helper/sandboxed/test_sandboxed.cc`
   (lines 529-597, non-dumpable helper and `CAP_SYS_PTRACE`), read
   2026-12-10. The kernel rule, that reading a non-dumpable process's
   memory or environ needs `CAP_SYS_PTRACE`, is stated in that test's
   comment and in the kernel's ptrace access check. I did not read the
   kernel source for this note.
10. `src/org.solibre.sandbox/core/filter.c` (filter actions),
    `tests/org.solibre.display/*/sandboxed/test_sandboxed.cc` and
    `tests/org.solibre.sandbox/sys/test_sandbox.c` (raw `syscall(SYS_...)`),
    read 2026-12-10.
11. glibc 2.39 (mirror github.com/bminor/glibc, tag glibc-2.39):
    `sysdeps/unix/sysv/linux/opendir.c` (74, 86), `libio/fileops.c`
    (185, 188), `io/ftw.c` (139-141), read 2026-12-10.
12. fanotify_init(2), https://man7.org/linux/man-pages/man2/fanotify_init.2.html,
    the unprivileged-user section, read 2026-12-10.

## Not settled

- **Non-dumpable tests:** I did not run the probe against a test that
  becomes non-dumpable or changes its uid. Source 9 says reading its paths
  then fails without `CAP_SYS_PTRACE`.
  - The fail-safe rule makes such programs always mutate.
  - The alternative is to give the mutation kind's recorder
    `CAP_SYS_PTRACE` while dropping it for the traced program. That is a
    choice, and it changes a kind row.
  - I didn't check how many of the mutated programs this would affect.
- **LSan under the recorder:** I did not run an ASan-built program under
  the probe. The need for `detect_leaks=0` rests on the compiler-rt source,
  not on a run.
- **Exit status:** It isn't settled whether a recording run, separate from
  Mull's, exits the same way as Mull's own unmutated run. Mull passes the
  same program and arguments.
- **Mutants that read other files:** A mutant could read a file the
  unmutated program never reads. The spec has to decide whether that matters
  for the key.
- **Paths outside the repository and the store:** Which recorded paths
  count as inputs, for example `/tmp`, `/proc`, `/dev` or the loader's
  libraries, is a spec choice, not a fact.
- **amd64 hosts:** I didn't probe on an amd64 Docker host. The seccomp
  rules are the same there; the syscall table differs.
