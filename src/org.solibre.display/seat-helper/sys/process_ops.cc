#include "sys/process_ops.h"

#include <fcntl.h>
#include <grp.h>
#include <solibre/paths.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/processes.h"
#include "protocol/seat.h"
#include "shared/unique_fd.h"

// The PR_ constants and the system call numbers come from the kernel's
// headers behind <sys/prctl.h> and <sys/syscall.h>.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

// The descriptors a started program is given are 3 and 4, and no more.
constexpr std::size_t kMostDescriptors = 2;
constexpr int kFirstPassedFd = 3;
// Where the child moves them first, clear of 3 and 4.
constexpr int kClearOfPassedFds = 10;
constexpr mode_t kStartedUmask = 022;
// The status of a child that fails before it runs its program.
constexpr int kExecFailed = 127;

// The child waits for the parent's byte, so it never runs before its pidfd
// exists. End-of-file (the parent gave up) or an error: nothing to run.
bool AwaitParent(int gate_read) {
  char byte = 0;
  ssize_t got = ::read(gate_read, &byte, 1);
  while (got < 0 && errno == EINTR) {
    got = ::read(gate_read, &byte, 1);
  }
  return got == 1;
}

// Puts `fds` on 3, 4, ...: first clear of those numbers, so that a
// descriptor that already sits on one is not lost, then onto them. The
// program's descriptor, which may sit on one too, moves first and is given
// back; -1 when a call fails.
int PlaceDescriptors(int program, std::span<const int> fds) {
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int image = ::fcntl(program, F_DUPFD_CLOEXEC, kClearOfPassedFds);
  std::array<int, kMostDescriptors> moved{-1, -1};
  for (std::size_t i = 0; image >= 0 && i < fds.size(); ++i) {
    // fcntl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    moved.at(i) = ::fcntl(fds[i], F_DUPFD_CLOEXEC, kClearOfPassedFds);
    if (moved.at(i) < 0) {
      return -1;
    }
  }
  for (std::size_t i = 0; image >= 0 && i < fds.size(); ++i) {
    if (::dup2(moved.at(i), kFirstPassedFd + static_cast<int>(i)) < 0) {
      return -1;
    }
  }
  return image;
}

// The calls that give the child its identity, in R15's order.
bool BecomeIdentity(Ids ids) {
  return ::setgroups(0, nullptr) == 0 &&
         ::setresgid(ids.gid, ids.gid, ids.gid) == 0 &&
         ::setresuid(ids.uid, ids.uid, ids.uid) == 0 &&
         // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
         ::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0;
}

// What the child does between `fork` and `execveat`: async-signal-safe calls
// only, and it never returns. Its calls are the design's, in its order.
// GCOVR_EXCL_START
[[noreturn]] void RunChild(int program, Ids ids, std::span<const int> fds,
                           std::array<int, 2> gate, char *const *argv,
                           char *const *envp) {
  sigset_t none;
  sigemptyset(&none);
  // Closing the write end first lets the parent's closing give end-of-file.
  ::close(gate.at(1));
  int image = -1;
  bool ok = AwaitParent(gate.at(0)) && ::setsid() >= 0 &&
            ::sigprocmask(SIG_SETMASK, &none, nullptr) == 0 &&
            (image = PlaceDescriptors(program, fds)) >= 0;
  ::umask(kStartedUmask);
  ok = ok && ::chdir(SOLIBRE_PATH_ROOT) == 0 && BecomeIdentity(ids);
  if (ok) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    ::syscall(SYS_execveat, image, "", argv, envp, AT_EMPTY_PATH);
  }
  ::_exit(kExecFailed);
}
// GCOVR_EXCL_STOP

// Writes the gate's byte with SIGPIPE blocked, so that a child that has gone
// does not end the helper with it, and clears the one it raised: it is for
// the thread that wrote. Gives the errno of a write that fails.
std::expected<void, int> OpenGate(int gate_write) {
  sigset_t pipe_only;
  sigemptyset(&pipe_only);
  sigaddset(&pipe_only, SIGPIPE);
  sigset_t before;
  if (const int error = pthread_sigmask(SIG_BLOCK, &pipe_only, &before)) {
    return std::unexpected(error);
  }
  const char go = 'g';
  const bool written = ::write(gate_write, &go, 1) == 1;
  const int error = errno;
  if (!written && error == EPIPE) {
    const timespec no_wait{};
    sigtimedwait(&pipe_only, nullptr, &no_wait);
  }
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
  if (!written) {
    return std::unexpected(error);
  }
  return {};
}

}  // namespace

ProcessTable::ProcessTable(UniqueFd worker_program,
                           UniqueFd test_client_program, Ids worker, Ids app,
                           PidfdOpener open_pidfd)
    : worker_program_(std::move(worker_program)),
      test_client_program_(std::move(test_client_program)),
      worker_(worker),
      app_(app),
      open_pidfd_(open_pidfd) {}

int OpenPidfd(pid_t pid) {
  // syscall is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
}

bool ProcessTable::IsConnectedSeqpacket(int fd) {
  int type = 0;
  socklen_t size = sizeof type;
  if (::getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &size) != 0 ||
      type != SOCK_SEQPACKET) {
    return false;
  }
  int domain = 0;
  size = sizeof domain;
  if (::getsockopt(fd, SOL_SOCKET, SO_DOMAIN, &domain, &size) != 0 ||
      domain != AF_UNIX) {
    return false;
  }
  // A socket that has a peer is connected; one that listens, or has not
  // connected, has none.
  sockaddr_storage peer{};
  socklen_t peer_size = sizeof peer;
  // getpeername takes the generic address type.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return ::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &peer_size) ==
         0;
}

std::expected<std::int32_t, int> ProcessTable::Start(
    Program program, std::span<const int> fds, std::string_view argument) {
  if (fds.size() > kMostDescriptors) {
    return std::unexpected(EINVAL);
  }
  const bool is_worker = program == Program::kWorker;
  const Ids ids = is_worker ? worker_ : app_;
  const int image =
      is_worker ? worker_program_.Get() : test_client_program_.Get();
  // Everything the child needs is made before the fork, which leaves it
  // nothing to allocate.
  std::string name = is_worker ? "display-worker" : "test-client";
  std::string text(argument);
  const std::array<char *, 3> argv{
      name.data(), text.empty() ? nullptr : text.data(), nullptr};
  const std::array<char *, 1> envp{nullptr};
  std::array<int, 2> ends{-1, -1};
  if (::pipe2(ends.data(), O_CLOEXEC) != 0) {
    return std::unexpected(errno);
  }
  UniqueFd gate_read(ends.at(0));
  const UniqueFd gate_write(ends.at(1));
  const pid_t pid = ::fork();
  if (pid < 0) {
    return std::unexpected(errno);
  }
  if (pid == 0) {
    RunChild(image, ids, fds, ends, argv.data(), envp.data());
  }
  gate_read.Reset();
  UniqueFd pidfd(open_pidfd_(pid));
  if (!pidfd.Valid()) {
    // The write end closes unwritten: the child reads end-of-file and ends
    // before it runs anything. It is not in `children_`, so `Reap` collects
    // it and says nothing.
    return std::unexpected(errno);
  }
  if (const auto opened = OpenGate(gate_write.Get()); !opened) {
    return std::unexpected(opened.error());
  }
  children_.emplace(pid, Child{std::move(pidfd), ids.uid});
  return pid;
}

std::vector<ReapedProcess> ProcessTable::Reap() {
  std::vector<ReapedProcess> reaped;
  while (true) {
    siginfo_t info{};
    if (::waitid(P_ALL, 0, &info, WEXITED | WNOHANG) != 0 || info.si_pid == 0) {
      return reaped;
    }
    if (children_.erase(info.si_pid) == 0) {
      continue;  // Not one the helper reported to the core: say nothing.
    }
    reaped.push_back({info.si_pid,
                      info.si_code == CLD_EXITED
                          ? protocol::seat::EndedHow::kExited
                          : protocol::seat::EndedHow::kKilled,
                      info.si_status});
  }
}

std::expected<void, int> ProcessTable::Signal(std::int32_t /*pid*/,
                                              int /*signal*/) {
  return std::unexpected(ESRCH);
}

bool ProcessTable::EndDisplayProcesses() { return false; }

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
