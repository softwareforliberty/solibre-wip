// Scripted results for the next calls of `poll`, `ppoll` and `recvmsg`, so a
// test can make a call fail with `EINTR` or `EAGAIN`, which a real socket
// pair does not do on demand, and count the calls the code under test makes.
//
// Include it from exactly one source of a test program: it defines the three
// functions in the program itself, which the dynamic linker then prefers to
// the C library's. A call that is not scripted goes on to the library's own.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_SYSCALL_FAULTS_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_SYSCALL_FAULTS_H_

#include <dlfcn.h>
#include <poll.h>
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/socket.h>
#include <sys/types.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <mutex>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

namespace solibre::display::testing {

/// The calls that can be scripted.
enum class Call { kPoll, kPpoll, kRecvmsg };

/// What a scripted call gives back: its result, and the errno for -1.
struct FaultStep {
  int result;
  int error;
};

/// The script for the calls of each kind on one descriptor, from one thread
/// or any.
class SyscallFaults {
 public:
  /// Matches the calls on any descriptor.
  static constexpr int kAnyFd = -1;

  /// The next calls of `call` on `fd` (made by `thread`, when it is given)
  /// give these results in turn, and the calls after them go to the library.
  /// The count of calls starts again from zero.
  static void Script(Call call, int fd, std::vector<FaultStep> steps,
                     std::optional<std::thread::id> thread = std::nullopt) {
    const std::scoped_lock lock(Mutex());
    SlotOf(call) = Slot{.fd = fd,
                        .thread = thread,
                        .steps = std::move(steps),
                        .next = 0,
                        .calls = 0,
                        .armed = true};
  }

  /// How many calls of `call` the script has matched since it was set.
  static int Calls(Call call) {
    const std::scoped_lock lock(Mutex());
    return SlotOf(call).calls;
  }

  /// What the script gives for this call: nothing when the call is not one it
  /// matches, or when its steps are used up.
  static std::optional<FaultStep> Take(Call call, int fd) {
    const std::scoped_lock lock(Mutex());
    Slot &slot = SlotOf(call);
    const bool matched =
        slot.armed && (slot.fd == kAnyFd || slot.fd == fd) &&
        (!slot.thread || *slot.thread == std::this_thread::get_id());
    if (!matched) {
      return std::nullopt;
    }
    ++slot.calls;
    if (slot.next >= slot.steps.size()) {
      return std::nullopt;
    }
    return slot.steps.at(slot.next++);
  }

 private:
  struct Slot {
    int fd = kAnyFd;
    std::optional<std::thread::id> thread;
    std::vector<FaultStep> steps;
    std::size_t next = 0;
    int calls = 0;
    bool armed = false;
  };

  static std::mutex &Mutex() {
    static std::mutex mutex;
    return mutex;
  }

  static Slot &SlotOf(Call call) {
    static std::array<Slot, 3> slots;
    return slots.at(static_cast<std::size_t>(call));
  }
};

/// The descriptor a poll's first entry watches, or -2 for a poll of none.
inline int FirstFd(std::span<const pollfd> entries) {
  return entries.empty() ? -2 : entries.front().fd;
}

/// The library's own function of this name, found after this program's.
template <typename Function>
Function *NextDefinition(const char *name) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<Function *>(::dlsym(RTLD_NEXT, name));
}

}  // namespace solibre::display::testing

// The parameters are named as the C library's declarations name them.
// NOLINTBEGIN(misc-definitions-in-headers,misc-include-cleaner,bugprone-reserved-identifier,readability-identifier-naming)
extern "C" {

int poll(pollfd *__fds, nfds_t __nfds, int __timeout) {
  using solibre::display::testing::Call;
  using solibre::display::testing::SyscallFaults;
  if (const auto step = SyscallFaults::Take(
          Call::kPoll, solibre::display::testing::FirstFd(
                           std::span<const pollfd>(__fds, __nfds)))) {
    errno = step->error;
    return step->result;
  }
  static const auto kNextPoll =
      solibre::display::testing::NextDefinition<int(pollfd *, nfds_t, int)>(
          "poll");
  return kNextPoll(__fds, __nfds, __timeout);
}

int ppoll(pollfd *__fds, nfds_t __nfds, const timespec *__timeout,
          const sigset_t *__ss) {
  using solibre::display::testing::Call;
  using solibre::display::testing::SyscallFaults;
  if (const auto step = SyscallFaults::Take(
          Call::kPpoll, solibre::display::testing::FirstFd(
                            std::span<const pollfd>(__fds, __nfds)))) {
    errno = step->error;
    return step->result;
  }
  static const auto kNextPpoll = solibre::display::testing::NextDefinition<int(
      pollfd *, nfds_t, const timespec *, const sigset_t *)>("ppoll");
  return kNextPpoll(__fds, __nfds, __timeout, __ss);
}

ssize_t recvmsg(int __fd, msghdr *__message, int __flags) {
  using solibre::display::testing::Call;
  using solibre::display::testing::SyscallFaults;
  if (const auto step = SyscallFaults::Take(Call::kRecvmsg, __fd)) {
    errno = step->error;
    return step->result;
  }
  static const auto kNextRecvmsg =
      solibre::display::testing::NextDefinition<ssize_t(int, msghdr *, int)>(
          "recvmsg");
  return kNextRecvmsg(__fd, __message, __flags);
}

}  // extern "C"
// NOLINTEND(misc-definitions-in-headers,misc-include-cleaner,bugprone-reserved-identifier,readability-identifier-naming)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_SYSCALL_FAULTS_H_
