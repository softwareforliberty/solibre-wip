// R20: the service's allow-list of system calls and its two path rules, for
// `org.solibre.sandbox`. A call the smoke test finds missing is added here
// with its reason.
#include <fcntl.h>
#include <solibre/paths.h>
#include <sys/socket.h>
#include <sys/syscall.h>

#include <sandbox.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <vector>

#include "kit/unique_fd.h"
#include "service/sys/sandbox.h"

namespace solibre::pinned_places {

namespace {

constexpr std::size_t kPathBytes = 256;

// jscpd:ignore-start (a counterpart of the config service's, each bundle
// keeping its own)
// The calls the service makes, and `ioctl`, which fails with `ENOTTY`.
std::vector<sandbox_rule> Rules() {
  std::vector<sandbox_rule> rules;
  const auto allow = [&rules](int call) {
    rules.push_back({.syscall = call, .err = 0});
  };
  // Files: `read`, `write` and `close` for the descriptors, `unlinkat` for
  // the socket on `SIGTERM`.
  allow(SYS_read);
  allow(SYS_write);
  allow(SYS_writev);
  allow(SYS_close);
  // jscpd:ignore-end
  allow(SYS_unlinkat);
  // The loop: the epoll, the timer and the signal descriptor.
#ifdef SYS_epoll_wait
  allow(SYS_epoll_wait);
#endif
  allow(SYS_epoll_pwait);
  allow(SYS_epoll_ctl);
  allow(SYS_timerfd_settime);
  // The clients: accepting, and reading and sending a message. `Receive`
  // tells a hang-up from an empty message by peeking, which musl makes as
  // `recvfrom`.
  allow(SYS_accept4);
  allow(SYS_recvmsg);
  allow(SYS_recvfrom);
  allow(SYS_sendmsg);
  allow(SYS_getsockopt);
  // The config library reconnecting to the config service.
  allow(SYS_socket);
  allow(SYS_connect);
  allow(SYS_shutdown);
#ifdef SYS_poll
  allow(SYS_poll);
#endif
  allow(SYS_ppoll);
  // jscpd:ignore-start (a counterpart of the config service's, each bundle
  // keeping its own)
  allow(SYS_fcntl);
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
// jscpd:ignore-end

// `socket` makes only a unix socket, the family the config library connects
// with, so a bug in the service can't open a network one.
std::array<sandbox_arg_rule, 1> ArgRules() {
  // The sandbox library's `values` are `unsigned long`.
  // NOLINTNEXTLINE(google-runtime-int)
  static constexpr std::array<unsigned long, 1> kUnixFamily{AF_UNIX};
  return {{{.syscall = SYS_socket,
            .arg = 0,
            .count = kUnixFamily.size(),
            .values = kUnixFamily.data()}}};
}

// A folder of the bundle `bundle`'s runtime, opened for a rule: the descriptor,
// or the errno.
std::expected<kit::UniqueFd, int> RuntimeFolder(const char *bundle) {
  std::array<char, kPathBytes> path{};
  // The format is the generated header's literal; snprintf is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  std::snprintf(path.data(), path.size(),  // Flawfinder: ignore
                SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT, bundle);
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd folder(::open(path.data(), O_PATH | O_DIRECTORY | O_CLOEXEC));
  if (!folder.Valid()) {
    return std::unexpected(errno);
  }
  return folder;
}

}  // namespace

std::expected<void, int> EnterSyscallRules() {
  const std::vector<sandbox_rule> rules = Rules();
  const std::array<sandbox_arg_rule, 1> arg_rules = ArgRules();
  if (const int entered = sandbox_enter_args(
          rules.data(), rules.size(), arg_rules.data(), arg_rules.size());
      entered != 0) {
    return std::unexpected(-entered);
  }
  return {};
}

std::expected<void, int> EnterSandbox() {
  // The rule on the service's own folder removes its socket (R21); the one on
  // the config service's folder lets its config reconnect (R20, R51). A
  // Landlock rule holds the folder's inode, which init's `owners_make_folder`
  // keeps across the config service's restarts.
  const auto own = RuntimeFolder(SOLIBRE_PINNED_PLACES_BUNDLE);
  if (!own.has_value()) {
    return std::unexpected(own.error());
  }
  const auto config = RuntimeFolder(SOLIBRE_CONFIG_BUNDLE);
  if (!config.has_value()) {
    return std::unexpected(config.error());
  }
  const std::array<sandbox_path_rule, 2> paths{
      {{.fd = own->Get(), .rights = SANDBOX_PATH_REMOVE},
       {.fd = config->Get(), .rights = SANDBOX_PATH_CONNECT}}};
  if (const int restricted = sandbox_restrict_paths(paths.data(), paths.size());
      restricted != 0) {
    return std::unexpected(-restricted);
  }
  return EnterSyscallRules();
}

}  // namespace solibre::pinned_places
