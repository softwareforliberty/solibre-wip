#include "sys/process_ops.h"

#include <fcntl.h>
#include <grp.h>
#include <linux/openat2.h>
#include <poll.h>
#include <solibre/identities.h>
#include <solibre/paths.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "core/processes.h"
#include "helper-common/sys/path_join.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "sys/programs.h"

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
// The sweep (R13): a round every 50 milliseconds, for 5 seconds by the clock,
// whatever its rounds cost.
constexpr int kSweepMillis = 50;
// How long the sweep's child may take (R13), in milliseconds.
constexpr int kChildMillis = 1000;
// The sweeper's uid: the real and saved uid of the sweep's children.
constexpr uid_t kSweeperUid = SOLIBRE_IDENTITY_DISPLAY_SWEEPER_UID;
// The status of a helper that cannot get its own identity back.
constexpr int kCannotRestoreIdentity = 1;
// A process's status file is read once, up to this size.
constexpr std::size_t kStatusRead = 1024;
// The lengths of the names of the two status lines read.
constexpr std::size_t kUidName = 6;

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
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int image = ::fcntl(program, F_DUPFD_CLOEXEC, kClearOfPassedFds);
  std::array<int, kMostDescriptors> moved{-1, -1};
  bool ok = image >= 0;
  for (std::size_t i = 0; ok && i < fds.size(); ++i) {
    moved.at(i) = ::fcntl(fds[i], F_DUPFD_CLOEXEC, kClearOfPassedFds);
    ok = moved.at(i) >= 0;
  }
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  for (std::size_t i = 0; ok && i < fds.size(); ++i) {
    ok = ::dup2(moved.at(i), kFirstPassedFd + static_cast<int>(i)) >= 0;
  }
  return ok ? image : -1;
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
            ::pthread_sigmask(SIG_SETMASK, &none, nullptr) == 0 &&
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

// Writes the gate's byte, without a signal for a child that has gone. Gives
// the errno of a write that fails.
std::expected<void, int> OpenGate(int gate_write) {
  const char go = 'g';
  return ::send(gate_write, &go, 1, MSG_NOSIGNAL) == 1
             ? std::expected<void, int>()
             : std::unexpected(errno);
}

// The value of a socket option, or -1.
int SocketOption(int fd, int option) {
  int value = -1;
  socklen_t size = sizeof value;
  return ::getsockopt(fd, SOL_SOCKET, option, &value, &size) == 0 ? value : -1;
}

// The real uid of the process whose status file is `path`, or nothing when it
// is gone or unreadable. Whether it has ended is not the file's to say: a
// leader that exited while its threads run shows `State: Z`. The kernel writes
// its lines as `Name:<tab>value`; the uid comes well before the first
// thousand bytes.
std::optional<uid_t> ReadStatus(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const kit::UniqueFd file(::open(path.c_str(), O_RDONLY | O_CLOEXEC));
  std::array<char, kStatusRead> buffer{};
  const ssize_t got =
      file.Valid() ? ::read(file.Get(), buffer.data(), buffer.size()) : -1;
  if (got <= 0) {
    return std::nullopt;
  }
  const std::string_view text(buffer.data(), static_cast<std::size_t>(got));
  const std::size_t uids = text.find("\nUid:\t");
  if (uids == std::string_view::npos) {
    return std::nullopt;
  }
  uid_t uid = 0;
  const std::string_view number = text.substr(uids + kUidName);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *const end = number.data() + number.size();
  const auto parsed = std::from_chars(number.data(), end, uid);
  if (parsed.ec != std::errc()) {
    return std::nullopt;
  }
  return uid;
}

// The pid a process folder's name gives; the names are digits alone.
pid_t PidOf(const std::string &name) {
  pid_t pid = -1;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *const end = name.data() + name.size();
  static_cast<void>(std::from_chars(name.data(), end, pid));
  return pid;
}

std::expected<void, int> SignalAs(int pidfd, uid_t uid, int signal) {
  // Only the effective uid changes, so no process of that identity can signal
  // the helper, whose real and saved uids stay as they were.
  const uid_t before = ::geteuid();
  constexpr auto kUnchanged = static_cast<uid_t>(-1);
  if (::setresuid(kUnchanged, uid, kUnchanged) != 0) {
    return std::unexpected(errno);
  }
  // syscall is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg,google-runtime-int)
  const long result =
      ::syscall(SYS_pidfd_send_signal, pidfd, signal, nullptr, 0);
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg,google-runtime-int)
  const int error = errno;
  if (::setresuid(kUnchanged, before, kUnchanged) != 0) {
    ::_exit(kCannotRestoreIdentity);  // Nothing safe is left to do.
  }
  return result == 0 ? std::expected<void, int>() : std::unexpected(error);
}

// The names of the processes under `folder` (the numeric ones), or nothing
// when it cannot be listed.
std::optional<std::vector<std::string>> ProcessNames(
    const std::string &folder) {
  std::error_code error;
  std::vector<std::string> names;
  const std::filesystem::directory_iterator end;
  for (std::filesystem::directory_iterator each(folder, error);
       !error && each != end; each.increment(error)) {
    std::string name = each->path().filename().string();
    if (name.find_first_not_of("0123456789") == std::string::npos) {
      names.push_back(std::move(name));
    }
  }
  if (error) {
    return std::nullopt;
  }
  return names;
}

// The child of `EndEveryProcessWith`: never signals as root, so a failed
// `setresuid` signals nothing and ends with status 1. It never writes its
// coverage counters.
// GCOVR_EXCL_START
void SignalEverything() { ::kill(-1, SIGKILL); }

[[noreturn]] void RunSweepChild(uid_t uid, SweepChild child_does) {
  if (::setresuid(kSweeperUid, uid, kSweeperUid) != 0) {
    ::_exit(1);
  }
  child_does();
  ::_exit(0);
}
// GCOVR_EXCL_STOP

// The child's next change (exit, stop or end by a signal), waiting up to
// kChildMillis for it; nothing when there is none by then or no such child.
std::optional<siginfo_t> ChildChange(pid_t child) {
  for (int waited = 0; waited < kChildMillis; ++waited) {
    siginfo_t info{};
    const int result = ::waitid(P_PID, static_cast<id_t>(child), &info,
                                WEXITED | WSTOPPED | WNOHANG);
    if (result != 0 && errno != EINTR) {
      return std::nullopt;
    }
    if (result == 0 && info.si_pid != 0) {
      return info;
    }
    ::poll(nullptr, 0, 1);
  }
  return std::nullopt;
}

}  // namespace

ProcessTable::ProcessTable(Programs programs, std::string_view processes_folder,
                           PidfdOpener open_pidfd, EveryoneEnder end_everyone,
                           std::chrono::milliseconds sweep_time)
    : programs_(std::move(programs)),
      processes_folder_(processes_folder),
      open_pidfd_(open_pidfd),
      end_everyone_(end_everyone),
      sweep_time_(sweep_time) {}

int OpenPidfd(pid_t pid) {
  // syscall is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
}

bool EndEveryProcessWith(uid_t uid, SweepChild child_does) {
  const pid_t child = ::fork();
  if (child == 0) {
    RunSweepChild(uid, child_does);
  }
  if (child < 0) {
    return false;
  }
  // The child is not reaped yet, so its pid cannot be another process's.
  const kit::UniqueFd pidfd(OpenPidfd(child));
  const std::optional<siginfo_t> change = ChildChange(child);
  if (change && change->si_code == CLD_EXITED) {
    return change->si_status == 0;
  }
  if (!change || change->si_code == CLD_STOPPED) {
    // The helper has no CAP_KILL: it signals as the child's real uid.
    std::ignore = SignalAs(pidfd.Get(), kSweeperUid, SIGKILL);
    std::ignore = ChildChange(child);
  }
  return false;
}

bool EndEveryProcessOf(uid_t uid) {
  return EndEveryProcessWith(uid, SignalEverything);
}

bool ProcessTable::IsConnectedSeqpacket(int fd) {
  // A socket that has a peer is connected; one that listens, or has not
  // connected, has none.
  sockaddr_storage peer{};
  socklen_t size = sizeof peer;
  return SocketOption(fd, SO_TYPE) == SOCK_SEQPACKET &&
         SocketOption(fd, SO_DOMAIN) == AF_UNIX &&
         // getpeername takes the generic address type.
         // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
         ::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &size) == 0;
}

std::expected<kit::UniqueFd, int> ProcessTable::OpenEntry(
    protocol::processes::BundleRoot root, std::string_view folder,
    std::string_view entry) {
  return OpenProgram(JoinPath({root == protocol::processes::BundleRoot::kEdition
                                   ? SOLIBRE_PATH_SYSTEM_CURRENT_APPLICATIONS
                                   : SOLIBRE_PATH_APPLICATIONS,
                               folder, entry}),
                     RESOLVE_NO_SYMLINKS);
}

std::expected<std::int32_t, int> ProcessTable::Start(
    Program program, const kit::UniqueFd &given, std::span<const int> fds,
    std::string_view argument) {
  if (fds.size() > kMostDescriptors) {
    return std::unexpected(EINVAL);
  }
  const ProgramEntry &entry = programs_.at(static_cast<std::size_t>(program));
  const kit::UniqueFd &image = given.Valid() ? given : entry.image;
  if (!image.Valid()) {
    return std::unexpected(ENOENT);
  }
  const Ids ids = entry.ids;
  // Everything the child needs is made before the fork, which leaves it
  // nothing to allocate.
  std::string name(entry.name);
  std::string text(argument);
  const std::array<char *, 3> argv{
      name.data(), text.empty() ? nullptr : text.data(), nullptr};
  const std::array<char *, 1> envp{nullptr};
  std::array<int, 2> ends{-1, -1};
  if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends.data()) != 0) {
    return std::unexpected(errno);
  }
  kit::UniqueFd gate_read(ends.at(0));
  kit::UniqueFd gate_write(ends.at(1));
  const pid_t pid = ::fork();
  if (pid < 0) {
    return std::unexpected(errno);
  }
  if (pid == 0) {
    RunChild(image.Get(), ids, fds, ends, argv.data(), envp.data());
  }
  gate_read.Reset();
  return Adopt(pid, std::move(gate_write), ids.uid);
}

std::expected<std::int32_t, int> ProcessTable::Adopt(pid_t pid,
                                                     kit::UniqueFd gate_write,
                                                     uid_t uid) {
  kit::UniqueFd pidfd(open_pidfd_(pid));
  if (!pidfd.Valid()) {
    // The write end closes unwritten: the child reads end-of-file and ends
    // before it runs anything. It is not in `children_`, so `Reap` collects
    // it and says nothing.
    return std::unexpected(errno);
  }
  children_.emplace(pid, Child{.pidfd = std::move(pidfd),
                               .uid = uid,
                               .gate = std::move(gate_write)});
  return pid;
}

void ProcessTable::Release(std::int32_t pid) {
  const auto child = children_.find(pid);
  if (child != children_.end() && child->second.gate.Valid()) {
    // A write that fails leaves the gate to close with the descriptor: the
    // process ends without running its program.
    std::ignore = OpenGate(child->second.gate.Get());
    child->second.gate.Reset();
  }
}

void ProcessTable::Abandon(std::int32_t pid) {
  const auto child = children_.find(pid);
  if (child != children_.end()) {
    child->second.gate.Reset();
  }
}

bool ProcessTable::Claim(std::int32_t pid, Program program) {
  if (children_.contains(pid) || claimed_.contains(pid)) {
    return false;
  }
  const std::array<uid_t, 1> wanted{
      programs_.at(static_cast<std::size_t>(program)).ids.uid};
  auto found = Verify(pid, wanted);
  if (!found) {
    return false;
  }
  claimed_.emplace(pid, *std::move(found));
  return true;
}

std::vector<std::int32_t> ProcessTable::Gone() {
  std::vector<std::int32_t> gone;
  for (auto claim = claimed_.begin(); claim != claimed_.end();) {
    pollfd exited{
        .fd = claim->second.pidfd.Get(), .events = POLLIN, .revents = 0};
    if (::poll(&exited, 1, 0) > 0) {
      gone.push_back(claim->first);
      claim = claimed_.erase(claim);
    } else {
      ++claim;
    }
  }
  return gone;
}

std::vector<int> ProcessTable::PidFds() const {
  std::vector<int> fds(claimed_.size());
  std::ranges::transform(claimed_, fds.begin(), [](const auto &entry) {
    return entry.second.pidfd.Get();
  });
  return fds;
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
    reaped.push_back({.pid = info.si_pid,
                      .how = info.si_code == CLD_EXITED
                                 ? protocol::processes::EndedHow::kExited
                                 : protocol::processes::EndedHow::kKilled,
                      .value = info.si_status});
  }
}

std::expected<void, int> ProcessTable::Signal(std::int32_t pid, int signal) {
  const auto child = children_.find(pid);
  if (child != children_.end()) {
    return SignalAs(child->second.pidfd.Get(), child->second.uid, signal);
  }
  const auto claimed = claimed_.find(pid);
  if (claimed == claimed_.end()) {
    return std::unexpected(ESRCH);
  }
  return SignalAs(claimed->second.pidfd.Get(), claimed->second.uid, signal);
}

std::optional<ProcessTable::Child> ProcessTable::Verify(
    pid_t pid, std::span<const uid_t> wanted) const {
  const std::string path =
      JoinPath({processes_folder_, std::to_string(pid), "status"});
  const auto before = ReadStatus(path);
  if (!before || std::ranges::find(wanted, *before) == wanted.end()) {
    return std::nullopt;
  }
  // The pid can be reused before the pidfd exists. A read after it, and a
  // pidfd still alive after the read, show that the read was of its process.
  kit::UniqueFd pidfd(open_pidfd_(pid));
  if (!pidfd.Valid()) {
    return std::nullopt;
  }
  pollfd exited{.fd = pidfd.Get(), .events = POLLIN, .revents = 0};
  if (ReadStatus(path) != before || ::poll(&exited, 1, 0) != 0) {
    return std::nullopt;
  }
  return Child{.pidfd = std::move(pidfd), .uid = *before, .gate = {}};
}

bool ProcessTable::EndIfOurs(const std::string &name) const {
  const auto found = Verify(PidOf(name), Identities());
  if (!found) {
    return false;
  }
  // A signal that fails leaves the process, which the next round finds.
  std::ignore = SignalAs(found->pidfd.Get(), found->uid, SIGKILL);
  return true;
}

std::array<uid_t, 3> ProcessTable::Identities() const {
  const auto uid = [this](Program program) {
    return programs_.at(static_cast<std::size_t>(program)).ids.uid;
  };
  return {uid(Program::kWorker), uid(Program::kApp), uid(Program::kDesktop)};
}

std::optional<std::size_t> ProcessTable::KillRound() const {
  bool done = true;
  for (const uid_t uid : Identities()) {
    done = end_everyone_(uid) && done;
  }
  const auto names = ProcessNames(processes_folder_);
  if (!names) {
    return std::nullopt;
  }
  // A child that was not done counts as one found, so the sweep goes on.
  return static_cast<std::size_t>(std::ranges::count_if(
             *names,
             [this](const std::string &name) { return EndIfOurs(name); })) +
         (done ? 0 : 1);
}

bool ProcessTable::EndDisplayProcesses() {
  const auto deadline = std::chrono::steady_clock::now() + sweep_time_;
  while (std::chrono::steady_clock::now() < deadline) {
    const std::optional<std::size_t> found = KillRound();
    // The connection is over: what ended is not reported.
    static_cast<void>(Reap());
    if (!found) {
      return true;
    }
    if (*found == 0) {
      return false;
    }
    ::poll(nullptr, 0, kSweepMillis);
  }
  const std::optional<std::size_t> last = KillRound();
  static_cast<void>(Reap());
  return !last || *last != 0;
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
