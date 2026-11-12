#include "child_process.h"

#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <expected>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <solibre/identities.h>

#include "sys/deadline.h"

namespace solibre::gui_check {
namespace {

constexpr int kFirstOpenable = 3;
constexpr std::size_t kReadSize = 512;
constexpr std::chrono::milliseconds kPollStep{10};

// Drops to the display identity: no groups, then the gid, then the uid.
bool DropToDisplay() {
  return ::setgroups(0, nullptr) == 0 &&
         ::setgid(SOLIBRE_IDENTITY_DISPLAY_GID) == 0 &&
         ::setuid(SOLIBRE_IDENTITY_DISPLAY_UID) == 0 &&
         ::getuid() == SOLIBRE_IDENTITY_DISPLAY_UID;
}

// Closes the descriptors from `first` to `last`, through the system call, as
// the C library has no wrapper for every version.
bool CloseRange(unsigned first, unsigned last) {
  // syscall is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return first > last || ::syscall(SYS_close_range, first, last, 0U) == 0;
}

// Closes every descriptor above stderr but `keep`, in the two ranges around
// it.
bool CloseAllBut(int keep) {
  if (keep < kFirstOpenable) {
    return false;
  }
  const auto below = static_cast<unsigned>(keep) - 1;
  const auto above = static_cast<unsigned>(keep) + 1;
  return CloseRange(kFirstOpenable, below) && CloseRange(above, ~0U);
}

std::string Describe(const char *what) {
  return std::string(what) + ": " + std::strerror(errno);
}

}  // namespace

unsigned CurrentUid() { return ::getuid(); }

std::expected<ChildProcess, std::string> ChildProcess::Start(
    const std::function<int(int)> &body) {
  std::array<int, 2> fds{};
  if (::pipe2(fds.data(), O_CLOEXEC) != 0) {
    return std::unexpected(Describe("pipe"));
  }
  const pid_t pid = ::fork();
  if (pid < 0) {
    ::close(fds[0]);
    ::close(fds[1]);
    return std::unexpected(Describe("fork"));
  }
  if (pid == 0) {
    if (!CloseAllBut(fds[1]) || !DropToDisplay()) {
      ::_exit(2);
    }
    ::_exit(body(fds[1]));
  }
  ::close(fds[1]);
  return ChildProcess(pid, fds[0]);
}

ChildProcess::ChildProcess(ChildProcess &&other) noexcept
    : pid_(std::exchange(other.pid_, -1)),
      read_fd_(std::exchange(other.read_fd_, -1)),
      pending_(std::move(other.pending_)) {}

ChildProcess::~ChildProcess() {
  if (read_fd_ >= 0) {
    ::close(read_fd_);
  }
  Reap();
}

void ChildProcess::Reap() {
  if (pid_ <= 0) {
    return;
  }
  ::kill(pid_, SIGKILL);
  int status = 0;
  while (::waitpid(pid_, &status, 0) < 0 && errno == EINTR) {
  }
  pid_ = -1;
}

std::expected<std::string, ReadFailure> ChildProcess::ReadLine(
    Deadline deadline) {
  while (true) {
    if (const std::size_t newline = pending_.find('\n');
        newline != std::string::npos) {
      std::string line = pending_.substr(0, newline);
      pending_.erase(0, newline + 1);
      return line;
    }
    pollfd waiting{.fd = read_fd_, .events = POLLIN, .revents = 0};
    const int ready = ::poll(&waiting, 1, deadline.RemainingMs());
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    if (ready <= 0) {
      return std::unexpected(ReadFailure::kTimedOut);
    }
    std::array<char, kReadSize> buffer{};
    const auto got = ::read(read_fd_, buffer.data(), buffer.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got <= 0) {
      return std::unexpected(ReadFailure::kClosed);
    }
    pending_.append(buffer.data(), static_cast<std::size_t>(got));
  }
}

std::expected<std::vector<std::string>, std::string> ChildProcess::ReadLines(
    Deadline deadline) {
  std::vector<std::string> lines;
  while (true) {
    auto line = ReadLine(deadline);
    if (line) {
      lines.push_back(std::move(*line));
    } else if (line.error() == ReadFailure::kClosed) {
      return lines;
    } else {
      return std::unexpected("timed out");
    }
  }
}

std::expected<int, std::string> ChildProcess::Wait(Deadline deadline) {
  if (pid_ <= 0) {
    return std::unexpected("no child to wait for");
  }
  while (true) {
    int status = 0;
    const pid_t done = ::waitpid(pid_, &status, WNOHANG);
    if (done == pid_) {
      pid_ = -1;
      return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    }
    if (done < 0 && errno != EINTR) {
      pid_ = -1;
      return std::unexpected(Describe("waitpid"));
    }
    if (deadline.RemainingMs() == 0) {
      Reap();
      return std::unexpected("timed out waiting for the child");
    }
    std::this_thread::sleep_for(kPollStep);
  }
}

}  // namespace solibre::gui_check
