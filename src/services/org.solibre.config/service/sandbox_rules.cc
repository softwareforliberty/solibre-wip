// R51: the service's allow-list of system calls, for `org.solibre.sandbox`. It
// is the list the spike's smoke test ran under, with `recvfrom`, which the
// rebuilt kit's `Receive` makes, added by the rebuild's.
#include <sys/syscall.h>

#include <sandbox.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <vector>

#include "service/sys/sandbox.h"

#ifndef SYS_fchmodat2
// A 6.6 kernel's call, which musl's `fchmodat` makes first.
#define SYS_fchmodat2 452
#endif

namespace solibre::config {

namespace {

// The calls the service makes, and `ioctl`, which fails with `ENOTTY`.
std::vector<sandbox_rule> Rules() {
  std::vector<sandbox_rule> rules;
  const auto allow = [&rules](int call) {
    rules.push_back({.syscall = call, .err = 0});
  };
  // Files: `read`, `write` and `close`, the open and walk by descriptor,
  // and the writes of R20.
  allow(SYS_read);
  allow(SYS_write);
  allow(SYS_writev);
  allow(SYS_close);
  allow(SYS_openat);
  allow(SYS_newfstatat);
  allow(SYS_fstat);
  allow(SYS_getdents64);
  allow(SYS_mkdirat);
  allow(SYS_unlinkat);
#ifdef SYS_renameat
  allow(SYS_renameat);
#endif
  allow(SYS_renameat2);
  allow(SYS_fchmod);
  allow(SYS_fchmodat2);
  allow(SYS_fsync);
  // `fdopendir` and `rewinddir`.
  allow(SYS_lseek);
  allow(SYS_dup);
  allow(SYS_fcntl);
  // Sockets, the timer and the signal descriptor.
#ifdef SYS_epoll_wait
  allow(SYS_epoll_wait);
#endif
  allow(SYS_epoll_pwait);
  allow(SYS_epoll_ctl);
  allow(SYS_timerfd_settime);
  allow(SYS_accept4);
  // `Receive` reads with `recvmsg`, and tells a hang-up from an empty message
  // by peeking with `recv`, which musl makes as `recvfrom`.
  allow(SYS_recvmsg);
  allow(SYS_recvfrom);
  allow(SYS_sendmsg);
  allow(SYS_getsockopt);
  // The watches on the settings folders.
  allow(SYS_inotify_add_watch);
  allow(SYS_inotify_rm_watch);
  // The process: the clock, memory and signals.
  allow(SYS_clock_gettime);
  allow(SYS_mmap);
  allow(SYS_munmap);
  allow(SYS_mremap);
  allow(SYS_brk);
  allow(SYS_madvise);
  allow(SYS_rt_sigprocmask);
  allow(SYS_exit_group);
  rules.push_back({.syscall = SYS_ioctl, .err = ENOTTY});
  return rules;
}

}  // namespace

std::expected<void, int> EnterSandbox() {
  const std::vector<sandbox_rule> rules = Rules();
  const int result = sandbox_enter(rules.data(), rules.size());
  if (result != 0) {
    return std::unexpected(-result);
  }
  return {};
}

}  // namespace solibre::config
