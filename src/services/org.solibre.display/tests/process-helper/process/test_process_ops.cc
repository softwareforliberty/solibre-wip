// Covers: seat-helper-split R10, R11, R12, R14, R30; scene-workers R9, R10,
// R11, R12, R13
//
// The helper's real children. The test program is its own child: the table
// starts it as `display-worker`, `test-client` or `demo`, and in that role it
// writes what it finds about itself to descriptor 3, for the parent to check:
// identity, groups, capabilities, session, umask, folder, environment,
// arguments and descriptors. A failure before the program runs, a
// `pidfd_open` that fails, a child that ends with no one watching and the
// descriptor check run here too, and so do signals through pidfds and the
// sweep that ends every process of the two identities. The gate runs it as
// root; the audit runs it as a user holding only CAP_SETUID and CAP_SETGID.
#include "sys/process_ops.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <fcntl.h>
#include <linux/capability.h>
#include <solibre/identities.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
// jscpd:ignore-end

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/processes.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

// The wait options and the system call numbers come from headers behind
// <sys/wait.h> and <sys/syscall.h>.
// NOLINTBEGIN(misc-include-cleaner)
namespace {

namespace seat = solibre::display::protocol::processes;
using solibre::display::EndEveryProcessOf;
using solibre::display::EndEveryProcessWith;
using solibre::display::Ids;
using solibre::display::OpenPidfd;
using solibre::display::PidfdOpener;
using solibre::display::ProcessTable;
using solibre::display::Program;
using solibre::display::Programs;
using solibre::display::ReapedProcess;
using solibre::display::SweepChild;
using solibre::kit::UniqueFd;

constexpr Ids kWorkerIds{.uid = SOLIBRE_IDENTITY_DISPLAY_WORKER_UID,
                         .gid = SOLIBRE_IDENTITY_DISPLAY_WORKER_GID};
constexpr Ids kAppIds{.uid = SOLIBRE_IDENTITY_APP_UID,
                      .gid = SOLIBRE_IDENTITY_APP_GID};
constexpr Ids kDesktopIds{.uid = SOLIBRE_IDENTITY_DESKTOP_UID,
                          .gid = SOLIBRE_IDENTITY_DESKTOP_GID};
constexpr uid_t kSweeperUid = SOLIBRE_IDENTITY_DISPLAY_SWEEPER_UID;

// The kernel's processes, which the table reads for the sweep.
constexpr std::string_view kProcesses = "/proc";

// The argument that makes a started program wait for a signal.
constexpr std::string_view kWait = "wait";

constexpr unsigned kGiveUpSeconds = 20;
constexpr int kExecFailed = 127;
// How long the processes the sweep test makes are given to take their ids.
constexpr int kSettleTimes = 10;
constexpr int kReapTries = 2000;
constexpr auto kReapWait = std::chrono::milliseconds(5);
constexpr int kChildExitCode = 3;
constexpr int kReportFd = 3;
constexpr int kOtherFd = 4;
constexpr mode_t kChildUmask = 022;
constexpr std::size_t kReadSize = 512;

// ---- The program as its own child ----

// Adds a `name=value` line for the parent.
void Say(std::string &out, std::string_view name, std::string_view value) {
  out.append(name).append(1, '=').append(value).append(1, '\n');
}

// The value of `name:` in /proc/self/status, with its blanks trimmed.
std::string StatusField(const std::string &name) {
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with(name + ":")) {
      const std::size_t start = line.find_first_not_of(" \t", name.size() + 1);
      return start == std::string::npos ? "" : line.substr(start);
    }
  }
  return "";
}

std::string_view KindOf(int fd) {
  struct stat info {};
  if (::fstat(fd, &info) != 0) {
    return "none";
  }
  if (S_ISFIFO(info.st_mode)) {
    return "fifo";
  }
  return S_ISSOCK(info.st_mode) ? "socket" : "other";
}

// The open descriptors, as a comma list, leaving out the one that reads the
// folder.
std::string OpenDescriptors() {
  std::vector<int> found;
  for (const auto &entry :
       std::filesystem::directory_iterator("/proc/self/fd")) {
    std::error_code error;
    const auto target = std::filesystem::read_symlink(entry.path(), error);
    const std::string name = entry.path().filename().string();
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const char *const end = name.data() + name.size();
    int fd = 0;
    const auto parsed = std::from_chars(name.data(), end, fd);
    if (!error && !target.string().starts_with("/proc/") &&
        parsed.ec == std::errc() && parsed.ptr == end) {
      found.push_back(fd);
    }
  }
  std::ranges::sort(found);
  std::string text;
  for (const int fd : found) {
    text += (text.empty() ? "" : ",") + std::to_string(fd);
  }
  return text;
}

// The bytes of the environment, which an empty one has none of.
std::size_t EnvironmentSize() {
  std::ifstream environment("/proc/self/environ", std::ios::binary);
  return static_cast<std::size_t>(
      std::distance(std::istreambuf_iterator<char>(environment),
                    std::istreambuf_iterator<char>()));
}

// A program that has nothing to do but wait for the signal that ends it.
[[noreturn]] void WaitForASignal() {
  while (true) {
    ::pause();
  }
}

// What a started program says about itself; it never returns.
int ReportAsChild(std::span<char *> args) {
  if (args.size() > 1 && std::string_view(args[1]) == kWait) {
    WaitForASignal();
  }
  std::string out;
  std::array<uid_t, 3> uids{};
  std::array<gid_t, 3> gids{};
  ::getresuid(uids.data(), &uids.at(1), &uids.at(2));
  ::getresgid(gids.data(), &gids.at(1), &gids.at(2));
  Say(out, "uid",
      std::to_string(uids[0]) + " " + std::to_string(uids[1]) + " " +
          std::to_string(uids[2]));
  Say(out, "gid",
      std::to_string(gids[0]) + " " + std::to_string(gids[1]) + " " +
          std::to_string(gids[2]));
  Say(out, "groups", std::to_string(::getgroups(0, nullptr)));
  for (const char *name :
       {"CapInh", "CapPrm", "CapEff", "CapAmb", "NoNewPrivs"}) {
    Say(out, name, StatusField(name));
  }
  Say(out, "session_leader", ::getsid(0) == ::getpid() ? "yes" : "no");
  const mode_t mask = ::umask(0);
  Say(out, "umask", std::to_string(mask));
  Say(out, "cwd", std::filesystem::current_path().string());
  Say(out, "env_bytes", std::to_string(EnvironmentSize()));
  Say(out, "argc", std::to_string(args.size()));
  for (std::size_t i = 0; i < args.size(); ++i) {
    Say(out, "arg" + std::to_string(i), args[i]);
  }
  Say(out, "fds", OpenDescriptors());
  Say(out, "fd3", KindOf(kReportFd));
  Say(out, "fd4", KindOf(kOtherFd));
  CHECK(::write(kReportFd, out.data(), out.size()) ==
        static_cast<ssize_t>(out.size()));
  // No exit handlers: the sanitizers and the coverage counters belong to the
  // parent's run.
  ::_exit(kChildExitCode);
}

bool IsStartedAsAProgram(std::string_view name) {
  return name == "display-worker" || name == "test-client" || name == "app" ||
         name == "desktop";
}

// ---- The parent ----

UniqueFd SelfProgram() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/proc/self/exe", O_PATH | O_CLOEXEC));
}

UniqueFd ProgramAt(const char *path) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open(path, O_PATH | O_CLOEXEC));
}

// The programs, each the test's own file, except those the case replaces; an
// app has none of its own.
Programs SelfPrograms(UniqueFd worker = SelfProgram(),
                      UniqueFd client = SelfProgram(),
                      UniqueFd desktop = SelfProgram()) {
  return {{{.image = std::move(worker),
            .ids = kWorkerIds,
            .name = solibre::display::kWorkerCommand},
           {.image = std::move(client),
            .ids = kAppIds,
            .name = solibre::display::kTestClientCommand},
           {.image = UniqueFd(),
            .ids = kAppIds,
            .name = solibre::display::kAppCommand},
           {.image = std::move(desktop),
            .ids = kDesktopIds,
            .name = solibre::display::kDesktopCommand}}};
}

using Report = std::map<std::string, std::string>;

struct Pipe {
  UniqueFd read_end;
  UniqueFd write_end;
};

Pipe MakePipe() {
  std::array<int, 2> ends{-1, -1};
  CHECK(::pipe2(ends.data(), O_CLOEXEC) == 0);
  return Pipe{.read_end = UniqueFd(ends[0]), .write_end = UniqueFd(ends[1])};
}

// Everything the descriptor gives until its end.
std::string ReadAll(int fd) {
  std::string text;
  std::array<char, kReadSize> buffer{};
  ssize_t got = 0;
  while ((got = ::read(fd, buffer.data(), buffer.size())) > 0) {
    text.append(buffer.data(), static_cast<std::size_t>(got));
  }
  return text;
}

Report Parse(const std::string &text) {
  Report report;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t end = std::min(text.find('\n', at), text.size());
    const std::string line = text.substr(at, end - at);
    const std::size_t equals = line.find('=');
    if (equals != std::string::npos) {
      report[line.substr(0, equals)] = line.substr(equals + 1);
    }
    at = end + 1;
  }
  return report;
}

// Reaps until the table reports `pid`, or gives up.
std::optional<ReapedProcess> AwaitEnd(ProcessTable &table, std::int32_t pid) {
  for (int tries = 0; tries < kReapTries; ++tries) {
    for (const ReapedProcess &ended : table.Reap()) {
      if (ended.pid == pid) {
        return ended;
      }
    }
    std::this_thread::sleep_for(kReapWait);
  }
  return std::nullopt;
}

// The start gave `errno_value` and no pid.
void ExpectStartFailed(const std::expected<std::int32_t, int> &started,
                       int errno_value) {
  CHECK(!started.has_value());
  if (!started) {
    CHECK(started.error() == errno_value);
  }
}

struct Run {
  std::int32_t pid = 0;
  Report report;
  std::optional<ReapedProcess> ended;
};

// Starts `program` with the report pipe as descriptor 3 and a pipe's read end
// as 4, reads what it says and waits for its end.
std::optional<Run> RunProgram(ProcessTable &table, Program program,
                              std::string_view argument,
                              const UniqueFd &image = UniqueFd()) {
  Pipe report = MakePipe();
  const Pipe other = MakePipe();
  const std::array<int, 2> fds{report.write_end.Get(), other.read_end.Get()};
  const auto started = table.Start(program, image, fds, argument);
  CHECK(started.has_value());
  if (!started) {
    return std::nullopt;
  }
  table.Release(*started);
  report.write_end.Reset();
  Run run;
  run.pid = *started;
  run.report = Parse(ReadAll(report.read_end.Get()));
  run.ended = AwaitEnd(table, *started);
  return run;
}

void ExpectNoChildLeft() {
  siginfo_t info{};
  CHECK(::waitid(P_ALL, 0, &info, WEXITED | WNOHANG) == -1);
  CHECK(errno == ECHILD);
}

// The value a child reported, or nothing when it said none.
std::string Field(const Report &report, const std::string &name) {
  const auto found = report.find(name);
  return found == report.end() ? "" : found->second;
}

std::string Ids3(Ids ids) {
  return std::to_string(ids.uid) + " " + std::to_string(ids.uid) + " " +
         std::to_string(ids.uid);
}

std::string Gids3(Ids ids) {
  return std::to_string(ids.gid) + " " + std::to_string(ids.gid) + " " +
         std::to_string(ids.gid);
}

constexpr std::string_view kNoCapabilities = "0000000000000000";

void ExpectField(const Report &report, const std::string &name,
                 std::string_view wanted) {
  CHECK(Field(report, name) == wanted);
}

// R9, R10: its identity alone, with no group and no capability.
void ExpectTheIdentity(const Report &report, Ids ids) {
  ExpectField(report, "uid", Ids3(ids));
  ExpectField(report, "gid", Gids3(ids));
  ExpectField(report, "groups", "0");
  for (const char *name : {"CapInh", "CapPrm", "CapEff", "CapAmb"}) {
    ExpectField(report, name, kNoCapabilities);
  }
  ExpectField(report, "NoNewPrivs", "1");
}

// R9, R10: a session of its own, the umask, the folder, no environment, and
// descriptors 0 to 4 with the two it was given as 3 and 4.
void ExpectTheSurroundings(const Report &report) {
  ExpectField(report, "session_leader", "yes");
  ExpectField(report, "umask", std::to_string(kChildUmask));
  ExpectField(report, "cwd", "/");
  ExpectField(report, "env_bytes", "0");
  ExpectField(report, "fds", "0,1,2,3,4");
  ExpectField(report, "fd3", "fifo");
  ExpectField(report, "fd4", "fifo");
}

// R12: the table reaped it and says how it ended.
void ExpectTheEnd(const Run &run) {
  CHECK(run.ended.has_value());
  if (run.ended) {
    CHECK(run.ended->pid == run.pid);
    CHECK(run.ended->how == seat::EndedHow::kExited);
    CHECK(run.ended->value == kChildExitCode);
  }
}

void ExpectTheProcessIsAsRequired(const Run &run, Ids ids) {
  ExpectTheIdentity(run.report, ids);
  ExpectTheSurroundings(run.report);
  ExpectTheEnd(run);
}

void TestAWorkerRunsAsItsIdentityWithNothingElse() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto run = RunProgram(table, Program::kWorker, "");
  CHECK(run.has_value());
  if (!run) {
    return;
  }
  ExpectTheProcessIsAsRequired(*run, kWorkerIds);
  ExpectField(run->report, "argc", "1");
  ExpectField(run->report, "arg0", "display-worker");
}

void TestATestClientRunsAsAppWithItsTitle() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto run = RunProgram(table, Program::kTestClient, "A title");
  CHECK(run.has_value());
  if (!run) {
    return;
  }
  ExpectTheProcessIsAsRequired(*run, kAppIds);
  ExpectField(run->report, "argc", "2");
  ExpectField(run->report, "arg0", "test-client");
  ExpectField(run->report, "arg1", "A title");
}

// Covers: desktop R10
void TestAnAppRunsTheImageItIsGivenAsAppWithItsNameAndNoArgument() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto run = RunProgram(table, Program::kApp, "", SelfProgram());
  CHECK(run.has_value());
  if (!run) {
    return;
  }
  ExpectTheProcessIsAsRequired(*run, kAppIds);
  ExpectField(run->report, "argc", "1");
  ExpectField(run->report, "arg0", "app");
}

// Covers: desktop R11
void TestTheDesktopRunsAsItsOwnIdentityWithItsNameAndNoArgument() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto run = RunProgram(table, Program::kDesktop, "");
  CHECK(run.has_value());
  if (!run) {
    return;
  }
  ExpectTheProcessIsAsRequired(*run, kDesktopIds);
  ExpectField(run->report, "argc", "1");
  ExpectField(run->report, "arg0", "desktop");
}

// Covers: desktop R10
void TestAnAppHoldsItsOneDescriptorAsFd3AndNothingAsFd4() {
  ProcessTable table(SelfPrograms(), kProcesses);
  Pipe report = MakePipe();
  const std::array<int, 1> fds{report.write_end.Get()};
  const auto started = table.Start(Program::kApp, SelfProgram(), fds, "");
  CHECK(started.has_value());
  if (!started) {
    return;
  }
  table.Release(*started);
  report.write_end.Reset();
  const Report said = Parse(ReadAll(report.read_end.Get()));
  ExpectField(said, "fds", "0,1,2,3");
  ExpectField(said, "fd3", "fifo");
  ExpectField(said, "fd4", "none");
  CHECK(AwaitEnd(table, *started).has_value());
}

// Covers: desktop R10
void TestAnAppWithNoImageGivesEnoentAndLeavesNoProcess() {
  ProcessTable table(SelfPrograms(), kProcesses);
  ExpectStartFailed(table.Start(Program::kApp, UniqueFd(), {}, ""), ENOENT);
  CHECK(table.Reap().empty());
  // The test client starts as before.
  const auto run = RunProgram(table, Program::kTestClient, "A title");
  CHECK(run.has_value());
}

// Covers: desktop R10
void TestAnEntryOfAnUnknownRootOrFolderIsNotThere() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto entry =
      table.OpenEntry(seat::BundleRoot::kMachine, "none.app", "run");
  CHECK(!entry.has_value());
  CHECK(entry.error() == ENOENT);
}

// The two descriptors the parent holds as 4 and 3 arrive as 3 and 4.
void TestDescriptorsThatSitOnTheTargetsAreMovedWithoutLosingEither() {
  Pipe report = MakePipe();
  const Pipe other = MakePipe();
  // Only when 3 and 4 are free to take, which they are in a plain test run.
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::fcntl(kReportFd, F_GETFD) != -1 || ::fcntl(kOtherFd, F_GETFD) != -1) {
    return;
  }
  UniqueFd on_four(::dup3(report.write_end.Get(), kOtherFd, O_CLOEXEC));
  UniqueFd on_three(::dup3(other.read_end.Get(), kReportFd, O_CLOEXEC));
  report.write_end.Reset();
  ProcessTable table(SelfPrograms(), kProcesses);
  const std::array<int, 2> fds{on_four.Get(), on_three.Get()};
  const auto started = table.Start(Program::kWorker, UniqueFd(), fds, "");
  CHECK(started.has_value());
  on_four.Reset();
  on_three.Reset();
  if (!started) {
    return;
  }
  table.Release(*started);
  const Report said = Parse(ReadAll(report.read_end.Get()));
  CHECK(said.contains("fd3"));
  CHECK(said.contains("fd4"));
  CHECK(AwaitEnd(table, *started).has_value());
}

// A failure in the new process before it runs the program is an `ended`
// exited 127 after the `ok` (R9, R10).
void TestAProgramThatCannotRunEndsWith127() {
  // A folder cannot be executed.
  ProcessTable table(
      SelfPrograms(ProgramAt("/"), ProgramAt("/"), ProgramAt("/")), kProcesses);
  const auto run = RunProgram(table, Program::kWorker, "");
  CHECK(run.has_value());
  if (!run) {
    return;
  }
  CHECK(run->report.empty());
  CHECK(run->ended.has_value());
  if (run->ended) {
    CHECK(run->ended->how == seat::EndedHow::kExited);
    CHECK(run->ended->value == kExecFailed);
  }
}

int FailingPidfdOpen(pid_t /*pid*/) {
  errno = EMFILE;
  return -1;
}

// A start whose `pidfd_open` fails: the child the fork made reads
// end-of-file on the gate and ends with 127 before it runs anything, the
// reaper never reports it, and no child waits for ever.
void TestAFailedPidfdOpenEndsTheChildAndReportsNothing() {
  ProcessTable table(SelfPrograms(), kProcesses, FailingPidfdOpen);
  // A hang here is the bug: the alarm of `main` turns it into a failed run.
  ExpectStartFailed(table.Start(Program::kWorker, UniqueFd(), {}, ""), EMFILE);
  siginfo_t info{};
  CHECK(::waitid(P_ALL, 0, &info, WEXITED | WNOWAIT) == 0);
  CHECK(info.si_code == CLD_EXITED);
  CHECK(info.si_status == kExecFailed);
  CHECK(table.Reap().empty());
  ExpectNoChildLeft();
}

// Opens the pidfd as the system does, after the child has been killed and has
// gone, so the child's end of the gate is closed when `Release` writes.
int OpenAfterTheChildIsGone(pid_t pid) {
  ::kill(pid, SIGKILL);
  siginfo_t info{};
  ::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT);
  return OpenPidfd(pid);
}

bool SigpipeIsPending() {
  sigset_t pending;
  sigemptyset(&pending);
  sigpending(&pending);
  return sigismember(&pending, SIGPIPE) == 1;
}

bool SigpipeIsBlocked() {
  sigset_t current;
  sigemptyset(&current);
  pthread_sigmask(SIG_BLOCK, nullptr, &current);
  return sigismember(&current, SIGPIPE) == 1;
}

// The byte written to a gate whose child has gone raises SIGPIPE, which the
// release must not let end the helper, nor leave pending, nor leave blocked.
void TestAChildThatIsGoneBeforeTheGateOpensLeavesNoSignal() {
  ProcessTable table(SelfPrograms(), kProcesses, OpenAfterTheChildIsGone);
  CHECK(!SigpipeIsBlocked());
  const auto started = table.Start(Program::kWorker, UniqueFd(), {}, "");
  CHECK(started.has_value());
  table.Release(started.value_or(0));
  CHECK(!SigpipeIsPending());
  CHECK(!SigpipeIsBlocked());
  // It was the table's, and it ended by the signal that took it.
  CHECK(AwaitEnd(table, started.value_or(0)).has_value());
  ExpectNoChildLeft();
}

// A child the table did not start is reaped and not reported (R12).
void TestAChildTheTableDidNotStartIsReapedAndNotReported() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const pid_t other = ::fork();
  if (other == 0) {
    ::_exit(0);
  }
  CHECK(other > 0);
  siginfo_t info{};
  CHECK(::waitid(P_PID, static_cast<id_t>(other), &info, WEXITED | WNOWAIT) ==
        0);
  CHECK(table.Reap().empty());
  ExpectNoChildLeft();
}

// A pair of connected sockets of `type`, which a test closes by letting go.
struct SocketPair {
  UniqueFd first;
  UniqueFd second;
};

SocketPair MakeSocketPair(int type) {
  std::array<int, 2> ends{-1, -1};
  CHECK(::socketpair(AF_UNIX, type | SOCK_CLOEXEC, 0, ends.data()) == 0);
  return SocketPair{.first = UniqueFd(ends[0]), .second = UniqueFd(ends[1])};
}

void TestAConnectedSeqpacketSocketIsAccepted() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const SocketPair pair = MakeSocketPair(SOCK_SEQPACKET);
  CHECK(table.IsConnectedSeqpacket(pair.first.Get()));
  CHECK(table.IsConnectedSeqpacket(pair.second.Get()));
}

void TestNothingElseIsAcceptedAsAWorkersSocket() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const UniqueFd unconnected(
      ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  CHECK(!table.IsConnectedSeqpacket(unconnected.Get()));
  const SocketPair stream = MakeSocketPair(SOCK_STREAM);
  CHECK(!table.IsConnectedSeqpacket(stream.first.Get()));
  const SocketPair datagram = MakeSocketPair(SOCK_DGRAM);
  CHECK(!table.IsConnectedSeqpacket(datagram.first.Get()));
  const UniqueFd inet(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
  CHECK(!table.IsConnectedSeqpacket(inet.Get()));
  const Pipe pipe = MakePipe();
  CHECK(!table.IsConnectedSeqpacket(pipe.read_end.Get()));
  CHECK(!table.IsConnectedSeqpacket(-1));
}

// The audit's launcher makes CAP_SETUID and CAP_SETGID inheritable and ambient,
// so that they reach this program through an exec. A program the helper starts
// would keep them; the helper's inheritable and ambient sets are empty (R15),
// so this program empties them (which also empties the ambient set) and keeps
// what it has permitted and effective.
void GiveUpInheritableCapabilities() {
  __user_cap_header_struct header{};
  header.version = _LINUX_CAPABILITY_VERSION_3;
  std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> data{};
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  CHECK(::syscall(SYS_capget, &header, data.data()) == 0);
  for (auto &part : data) {
    part.inheritable = 0;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  CHECK(::syscall(SYS_capset, &header, data.data()) == 0);
}

// ---- Signals and the sweep (R11, R13) ----

constexpr int kNoSuchSignal = 1000;
constexpr uid_t kOtherUid = 4242;

std::int32_t StartWaiting(ProcessTable &table, Program program) {
  const auto started = table.Start(program, UniqueFd(), {}, kWait);
  CHECK(started.has_value());
  table.Release(started.value_or(0));
  return started.value_or(0);
}

void ExpectKilledBy(const std::optional<ReapedProcess> &ended, int signal) {
  CHECK(ended.has_value());
  if (ended) {
    CHECK(ended->how == seat::EndedHow::kKilled);
    CHECK(ended->value == signal);
  }
}

// A table that has started a worker and an app, each waiting.
struct Started {
  mutable ProcessTable table{SelfPrograms(), kProcesses};
  std::int32_t worker = StartWaiting(table, Program::kWorker);
  std::int32_t app = StartWaiting(table, Program::kTestClient);
};

void TestASignalEndsAWorkerAndAnAppAsTheirIdentities() {
  const Started started;
  ProcessTable &table = started.table;
  const std::int32_t worker = started.worker;
  const std::int32_t app = started.app;
  const uid_t before = ::geteuid();
  CHECK(table.Signal(worker, SIGTERM).has_value());
  // The helper's own identity is as it was after each.
  CHECK(::geteuid() == before);
  ExpectKilledBy(AwaitEnd(table, worker), SIGTERM);
  CHECK(table.Signal(app, SIGKILL).has_value());
  CHECK(::geteuid() == before);
  ExpectKilledBy(AwaitEnd(table, app), SIGKILL);
}

void TestASignalThatFailsGivesItsErrnoAndLeavesTheIdentityAlone() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const std::int32_t worker = StartWaiting(table, Program::kWorker);
  const uid_t before = ::geteuid();
  const auto failed = table.Signal(worker, kNoSuchSignal);
  CHECK(!failed.has_value());
  if (!failed) {
    CHECK(failed.error() == EINVAL);
  }
  CHECK(::geteuid() == before);
  CHECK(table.Signal(worker, SIGKILL).has_value());
  ExpectKilledBy(AwaitEnd(table, worker), SIGKILL);
}

void TestAPidTheTableDoesNotHoldGivesESRCH() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const auto unknown = table.Signal(::getpid(), SIGTERM);
  CHECK(!unknown.has_value());
  if (!unknown) {
    CHECK(unknown.error() == ESRCH);
  }
  const std::int32_t worker = StartWaiting(table, Program::kWorker);
  CHECK(table.Signal(worker, SIGKILL).has_value());
  CHECK(AwaitEnd(table, worker).has_value());
  // Once reaped it is no longer the table's.
  CHECK(!table.Signal(worker, SIGKILL).has_value());
}

// The real and saved uids a status file gives.
struct RealAndSavedUids {
  uid_t real = 0;
  uid_t saved = 0;
};

// What the status file at `path` says now of its process's uids; nothing when
// it has none.
std::optional<RealAndSavedUids> UidsIn(const std::filesystem::path &path) {
  std::ifstream status(path);
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with("Uid:")) {
      std::istringstream ids(line.substr(4));
      uid_t effective = 0;
      RealAndSavedUids uids;
      ids >> uids.real >> effective >> uids.saved;
      return uids;
    }
  }
  return std::nullopt;
}

// Whether the real uid of `pid` is `uid`, as its status says now.
bool HasRealUid(pid_t pid, uid_t uid) {
  const auto uids = UidsIn("/proc/" + std::to_string(pid) + "/status");
  return uids && uids->real == uid;
}

// Waits until `pid` has taken `uid`: a process still root when the sweep runs
// is not one it reaches, with nothing wrong in the code.
void AwaitUid(pid_t pid, uid_t uid) {
  for (int tries = 0; tries < kReapTries && !HasRealUid(pid, uid); ++tries) {
    std::this_thread::sleep_for(kReapWait);
  }
  CHECK(HasRealUid(pid, uid));
}

// A process with the ids of `uid` that the table did not start, which waits.
// It has taken them when this returns.
pid_t ForkAs(uid_t uid) {
  const pid_t child = ::fork();
  if (child == 0) {
    if (::setresuid(uid, uid, uid) == 0) {
      WaitForASignal();
    }
    ::_exit(kExecFailed);
  }
  CHECK(child > 0);
  AwaitUid(child, uid);
  return child;
}

// A process with the ids of `uid` whose first thread has ended while another
// still runs: `State: Z` in its status, though it is alive.
pid_t ForkLeaderGone(uid_t uid) {
  const pid_t child = ::fork();
  if (child == 0) {
    if (::setresuid(uid, uid, uid) == 0) {
      std::thread(WaitForASignal).detach();
      // syscall is variadic in its C declaration.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
      ::syscall(SYS_exit, 0);
    }
    ::_exit(kExecFailed);
  }
  CHECK(child > 0);
  return child;
}

// Kills `pid` as `uid`, which the test may do with CAP_SETUID alone.
void KillAs(uid_t uid, pid_t pid) {
  const uid_t before = ::geteuid();
  constexpr auto kUnchanged = static_cast<uid_t>(-1);
  CHECK(::setresuid(kUnchanged, uid, kUnchanged) == 0);
  CHECK(::kill(pid, SIGKILL) == 0);
  CHECK(::setresuid(kUnchanged, before, kUnchanged) == 0);
}

// Whether `pid` is still there: a process that has not been reaped counts.
bool Exists(pid_t pid) { return ::kill(pid, 0) == 0 || errno == EPERM; }

// Covers: desktop R11
void TestTheSweepEndsEveryProcessOfTheThreeIdentitiesAndNothingElse() {
  const Started started;
  ProcessTable &table = started.table;
  const std::int32_t worker = started.worker;
  const std::int32_t app = started.app;
  const pid_t stray_worker = ForkAs(kWorkerIds.uid);
  const pid_t stray_app = ForkAs(kAppIds.uid);
  const pid_t stray_desktop = ForkAs(kDesktopIds.uid);
  const pid_t other = ForkAs(kOtherUid);
  CHECK(!table.EndDisplayProcesses());
  for (const pid_t gone :
       {worker, app, stray_worker, stray_app, stray_desktop}) {
    CHECK(!Exists(gone));
  }
  // The sweep reaps what it ended, so nothing is left to wait for.
  CHECK(Exists(other));
  KillAs(kOtherUid, other);
  CHECK(::waitpid(other, nullptr, 0) == other);
}

// The ender that ends nobody, for the tests of the sweep over a folder: they
// judge what the listing and the pidfds do alone.
bool EndNoOne(uid_t /*uid*/) { return true; }

// What the sweep reads of a process is its status file: its uid.
// A fake folder holds one entry, for the real process `pid`, with this text;
// whether the sweep ended that process.
bool SweepEndsAProcessWhoseStatusSays(pid_t pid, const std::string &text) {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() /
                                       ("sweep-" + std::to_string(::getpid()));
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder / std::to_string(pid));
  std::ofstream(folder / std::to_string(pid) / "status") << text;
  ProcessTable table(SelfPrograms(), folder.string(), OpenPidfd, EndNoOne);
  static_cast<void>(table.EndDisplayProcesses());
  std::filesystem::remove_all(folder);
  return !Exists(pid);
}

// A status file as the kernel writes it, with the state and uid lines given.
std::string StatusOf(const std::string &state, const std::string &uid_line) {
  return "Name:\tx\nState:\t" + state + "\nTgid:\t1\n" + uid_line + "\n";
}

// Whether the status of `pid` has a `Z` on its `State:` line.
bool SaysZombie(pid_t pid) {
  std::ifstream status("/proc/" + std::to_string(pid) + "/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with("State:")) {
      return line.contains('Z');
    }
  }
  return false;
}

void ExpectZombieStatus(pid_t pid) {
  for (int tries = 0; tries < kReapTries && !SaysZombie(pid); ++tries) {
    std::this_thread::sleep_for(kReapWait);
  }
  CHECK(SaysZombie(pid));
}

void TestTheSweepEndsAProcessWhoseFirstThreadHasEnded() {
  ProcessTable table(SelfPrograms(), kProcesses, OpenPidfd, EndNoOne);
  const pid_t leaderless_worker = ForkLeaderGone(kWorkerIds.uid);
  const pid_t leaderless_app = ForkLeaderGone(kAppIds.uid);
  // The status says zombie before the sweep runs, so it is that case.
  ExpectZombieStatus(leaderless_worker);
  ExpectZombieStatus(leaderless_app);
  CHECK(Exists(leaderless_worker));
  CHECK(Exists(leaderless_app));
  CHECK(!table.EndDisplayProcesses());
  CHECK(!Exists(leaderless_worker));
  CHECK(!Exists(leaderless_app));
}

void TestTheSweepEndsOnlyWhatItsStatusShowsToBeALiveProcessOfAnIdentity() {
  const std::string uid = std::to_string(kWorkerIds.uid);
  const std::string wrong = std::to_string(kOtherUid);
  const std::vector<std::pair<std::string, bool>> cases = {
      {StatusOf("S (sleeping)", "Uid:\t" + uid + "\t" + uid), true},
      // A status that says zombie is not what decides: the process's pidfd
      // does, and this one has not ended.
      {StatusOf("Z (zombie)", "Uid:\t" + uid + "\t" + uid), true},
      {StatusOf("S (sleeping)", "Uid:\t" + wrong + "\t" + wrong), false},
      {StatusOf("S (sleeping)", "Uid:\tnobody"), false},
      {StatusOf("S (sleeping)", "Gid:\t" + uid), false},
      // The state line is not read at all.
      {"Name:\tx\nUid:\t" + uid + "\n", true},
      // Cut short just after `Uid:` and its tab: no uid to read.
      {"Name:\tx\nUid:\t", false},
      {"", false},
  };
  for (const auto &[text, ended] : cases) {
    const pid_t child = ForkAs(kWorkerIds.uid);
    CHECK(SweepEndsAProcessWhoseStatusSays(child, text) == ended);
    if (!ended) {
      KillAs(kWorkerIds.uid, child);
      CHECK(::waitpid(child, nullptr, 0) == child);
    }
  }
}

void TestTheSweepSkipsAProcessThatHasEndedAndIsNotYetReaped() {
  ProcessTable table(SelfPrograms(), kProcesses, OpenPidfd, EndNoOne);
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(0);
  }
  CHECK(child > 0);
  siginfo_t info{};
  CHECK(::waitid(P_PID, static_cast<id_t>(child), &info, WEXITED | WNOWAIT) ==
        0);
  CHECK(!table.EndDisplayProcesses());
  ExpectNoChildLeft();
}

void TestTheSweepReportsThatSomeRemainWhenItCannotRead() {
  ProcessTable table(SelfPrograms(), "/no/such/folder", OpenPidfd, EndNoOne);
  CHECK(table.EndDisplayProcesses());
}

// ---- A process that forks faster than the sweep lists (R13) ----

constexpr int kLoopSeconds = 3;
constexpr rlim_t kLoopProcesses = 4000;
constexpr int kLoopStartRounds = 3;
constexpr int kGoneTries = 50;
constexpr auto kGoneWait = std::chrono::milliseconds(10);
constexpr uid_t kBystanderUid = 4243;

// A process of `uid` that forks and ends its parent in a loop: its pid
// changes every few hundred microseconds, and it holds no more than two
// processes, so a listing of pids is out of date by the time anything is
// signalled. It ends by itself after kLoopSeconds, and with at most
// kLoopProcesses processes of its user.
[[noreturn]] void ForkLoop(uid_t uid) {
  const rlimit cap{.rlim_cur = kLoopProcesses, .rlim_max = kLoopProcesses};
  if (::setresuid(uid, uid, uid) != 0 || ::setrlimit(RLIMIT_NPROC, &cap) != 0) {
    ::_exit(kExecFailed);
  }
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::seconds(kLoopSeconds);
  while (std::chrono::steady_clock::now() < end) {
    if (::fork() != 0) {
      ::_exit(0);
    }
  }
  ::_exit(0);
}

// Reaps every child: the orphans of the loops come to this process, which
// asks to be their reaper in `main`.
void ReapAll() {
  while (::waitpid(-1, nullptr, WNOHANG) > 0) {
  }
}

// Starts the loop and lets it run, its dead reaped as they come, so that its
// user's process limit is not reached before the test looks.
void StartForkLoop(uid_t uid) {
  const pid_t first = ::fork();
  if (first == 0) {
    ForkLoop(uid);
  }
  CHECK(first > 0);
  CHECK(::waitpid(first, nullptr, 0) == first);
  for (int round = 0; round < kLoopStartRounds; ++round) {
    ReapAll();
    std::this_thread::sleep_for(kGoneWait);
  }
}

// Whether any process, a zombie included until it is reaped, has `uid` as its
// real or saved uid: the processes `uid` may signal. (`kill(-1, 0)` succeeds
// for any process there is, signalled or not.)
bool AnyProcessOf(uid_t uid) {
  return std::ranges::any_of(
      std::filesystem::directory_iterator(kProcesses),
      [uid](const auto &entry) {
        const auto uids = UidsIn(entry.path() / "status");
        return uids && (uids->real == uid || uids->saved == uid);
      });
}

bool NoneWithinAWhile(uid_t uid) {
  for (int tries = 0; tries < kGoneTries; ++tries) {
    ReapAll();
    if (!AnyProcessOf(uid)) {
      return true;
    }
    std::this_thread::sleep_for(kGoneWait);
  }
  return false;
}

// The test's own end of a loop, which a failed test leaves running: not the
// code under test.
void EndAllOf(uid_t uid) {
  const pid_t child = ::fork();
  if (child == 0) {
    if (::setresuid(uid, uid, uid) == 0) {
      ::kill(-1, SIGKILL);
    }
    ::_exit(0);
  }
  CHECK(child > 0);
  CHECK(::waitpid(child, nullptr, 0) == child);
  CHECK(NoneWithinAWhile(uid));
}

void TestTheSweepEndsAProcessThatForksAndEndsItsParentInALoop() {
  for (const Ids ids : {kWorkerIds, kAppIds}) {
    ProcessTable table(SelfPrograms(), kProcesses);
    StartForkLoop(ids.uid);
    CHECK(AnyProcessOf(ids.uid));
    CHECK(!table.EndDisplayProcesses());
    CHECK(NoneWithinAWhile(ids.uid));
    EndAllOf(ids.uid);
  }
}

// Waits for `pid`, a child, to be ended by `SIGKILL`; a process still there
// after the wait is killed here, and fails the test.
void ExpectEndedByKill(pid_t pid, uid_t uid) {
  siginfo_t info{};
  for (int tries = 0; tries < kReapTries && info.si_pid == 0; ++tries) {
    CHECK(::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG) ==
          0);
    std::this_thread::sleep_for(kReapWait);
  }
  CHECK(info.si_pid == pid);
  CHECK(info.si_code == CLD_KILLED);
  CHECK(info.si_status == SIGKILL);
  if (info.si_pid != pid) {
    KillAs(uid, pid);
    CHECK(::waitpid(pid, nullptr, 0) == pid);
  }
}

void TestEndingEveryProcessOfAUserLeavesOtherUsersAlone() {
  const pid_t ours = ForkAs(kWorkerIds.uid);
  const pid_t other = ForkAs(kOtherUid);
  CHECK(EndEveryProcessOf(kWorkerIds.uid));
  ExpectEndedByKill(ours, kWorkerIds.uid);
  CHECK(Exists(other));
  KillAs(kOtherUid, other);
  CHECK(::waitpid(other, nullptr, 0) == other);
}

// Gives up every capability, which the audit's caller keeps through its
// `setresuid` as the ambient ones; whether it can no longer become another
// user, which this checks, so that the case below tests what it says.
bool HasNoCapability() {
  __user_cap_header_struct header{};
  header.version = _LINUX_CAPABILITY_VERSION_3;
  const std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> none{};
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) == 0 &&
         ::syscall(SYS_capset, &header, none.data()) == 0 &&
         ::setresuid(kWorkerIds.uid, kWorkerIds.uid, kWorkerIds.uid) != 0;
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
}

// A process that cannot become the user, having no capability, signals
// nothing: its bystander of the same user is not signalled in its place.
void TestAProcessThatCannotBecomeTheUserSignalsNothing() {
  const pid_t caller = ::fork();
  if (caller == 0) {
    if (::setresuid(kBystanderUid, kBystanderUid, kBystanderUid) != 0 ||
        !HasNoCapability()) {
      ::_exit(kExecFailed);
    }
    const pid_t bystander = ForkAs(kBystanderUid);
    // The child could not take its ids: the round is not done.
    if (EndEveryProcessOf(kWorkerIds.uid)) {
      ::_exit(1);
    }
    std::this_thread::sleep_for(kReapWait * kSettleTimes);
    // Still running: a wait that finds nothing to report.
    ::_exit(::waitpid(bystander, nullptr, WNOHANG) == 0 ? 0 : 1);
  }
  CHECK(caller > 0);
  int status = 0;
  CHECK(::waitpid(caller, &status, 0) == caller);
  CHECK(WIFEXITED(status));
  CHECK(WEXITSTATUS(status) == 0);
  EndAllOf(kBystanderUid);
}

// ---- A child the swept user stops, makes late or ends (R13) ----

constexpr int kStopperRounds = 3;
constexpr auto kLinger = std::chrono::milliseconds(100);

// How long a stopper may go on at the most.
constexpr int kStopperSeconds = 20;

// A process of `uid` that stops every process it may signal, as often as it
// can, until it is ended. It also ends by itself with its parent, and after
// kStopperSeconds: a test that fails in the mutation tester is ended by the
// tester without its cleanup, and a stopper left running would spin for ever,
// taking a core of the machine for each such mutant.
[[noreturn]] void StopEveryoneItCan(uid_t uid) {
  if (::setresuid(uid, uid, uid) != 0) {
    ::_exit(kExecFailed);
  }
  // The death signal is set after the ids, which clear it as they change.
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_SET_PDEATHSIG, SIGKILL) != 0) {
    ::_exit(kExecFailed);
  }
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::seconds(kStopperSeconds);
  while (std::chrono::steady_clock::now() < end) {
    ::kill(-1, SIGSTOP);
  }
  ::_exit(0);
}

pid_t StartStopper(uid_t uid) {
  const pid_t child = ::fork();
  if (child == 0) {
    StopEveryoneItCan(uid);
  }
  CHECK(child > 0);
  // One that is still root when the sweep runs is not reached by it.
  AwaitUid(child, uid);
  return child;
}

// The sweep's child, as it is but for a pause before it signals, so that a
// child the stopper may signal is always stopped in the meantime. (`kill(-1)`
// skips its sender, so one stopper cannot stop another.)
void LingerThenSignalEverything() {
  std::this_thread::sleep_for(kLinger);
  ::kill(-1, SIGKILL);
}

// The kill-all child is not one the swept user may signal, since its real and
// saved ids are the sweeper's: a user's process that stops all it can, with a
// fork loop, does not stop it, so it is done in time, and the sweep ends them.
void TestAProcessThatStopsWhatItCanDoesNotStopTheKillAllChild() {
  for (const Ids ids : {kWorkerIds, kAppIds}) {
    for (int round = 0; round < kStopperRounds; ++round) {
      StartForkLoop(ids.uid);
      const pid_t stopper = StartStopper(ids.uid);
      const bool done =
          EndEveryProcessWith(ids.uid, LingerThenSignalEverything);
      CHECK(done);
      if (!done) {
        // The stopper would stop the cleanup's own process.
        KillAs(ids.uid, stopper);
      }
      CHECK(NoneWithinAWhile(ids.uid));
    }
    EndAllOf(ids.uid);
  }
}

void StopInPlace() { ::raise(SIGSTOP); }
void WaitForEver() {
  while (true) {
    ::pause();
  }
}
void EndInPlace() { ::raise(SIGKILL); }

// A child that stops, never ends or is ended by a signal (init's child has the
// same real uid, and can) is not done, and is killed and reaped.
void TestAChildThatStopsOrIsLateOrIsEndedIsKilledAndNotDone() {
  for (const SweepChild child_does : {StopInPlace, WaitForEver, EndInPlace}) {
    ReapAll();
    CHECK(!EndEveryProcessWith(kWorkerIds.uid, child_does));
    // The sweep reaped its child itself: no zombie is left for `ReapAll`.
    CHECK(::waitpid(-1, nullptr, WNOHANG) <= 0);
    CHECK(NoneWithinAWhile(kSweeperUid));
  }
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
int ids_pipe = -1;

// What the child's ids are, for the parent to read.
void WriteIds() {
  uid_t real = 0;
  uid_t effective = 0;
  uid_t saved = 0;
  CHECK(::getresuid(&real, &effective, &saved) == 0);
  const std::array<uid_t, 3> ids{real, effective, saved};
  CHECK(::write(ids_pipe, ids.data(), sizeof ids) ==
        static_cast<ssize_t>(sizeof ids));
}

// The child's real and saved ids are the sweeper's, which no process of the
// swept user can signal, and its effective one is the user's.
void TestTheKillAllChildIsTheSweepersByRealAndSavedIdAndTheUsersByEffectiveId() {
  std::array<int, 2> ends{-1, -1};
  CHECK(::pipe2(ends.data(), O_CLOEXEC) == 0);
  const UniqueFd reads(ends.at(0));
  UniqueFd writes(ends.at(1));
  ids_pipe = writes.Get();
  CHECK(EndEveryProcessWith(kWorkerIds.uid, WriteIds));
  // With the test's write end closed, a child that wrote nothing gives an
  // empty read and a failed check, not a wait for ever.
  writes.Reset();
  std::array<uid_t, 3> ids{};
  CHECK(::read(reads.Get(), ids.data(), sizeof ids) ==
        static_cast<ssize_t>(sizeof ids));
  CHECK(ids[0] == kSweeperUid);
  CHECK(ids[1] == kWorkerIds.uid);
  CHECK(ids[2] == kSweeperUid);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
int enders_called = 0;
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
int failing_call = 0;
bool DoneUnlessItIsTheFailingCall(uid_t /*uid*/) {
  return ++enders_called != failing_call;
}

// An empty folder of processes, for a sweep that finds none.
std::filesystem::path EmptyProcessesFolder() {
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() /
      ("sweep-empty-" + std::to_string(::getpid()));
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder);
  return folder;
}

// A round whose child was not done, the worker's (the first call), the app's
// (the second) or the desktop's (the third), counts as a process found, so the
// sweep goes on to a second round, where all are done and nothing is left.
void TestARoundWhoseChildIsNotDoneIsNotTheLast() {
  const std::filesystem::path folder = EmptyProcessesFolder();
  for (const int failing : {1, 2, 3}) {
    enders_called = 0;
    failing_call = failing;
    ProcessTable table(SelfPrograms(), folder.string(), OpenPidfd,
                       DoneUnlessItIsTheFailingCall);
    CHECK(!table.EndDisplayProcesses());
    CHECK(enders_called == 6);
  }
  std::filesystem::remove_all(folder);
}

constexpr auto kSlowEnder = std::chrono::milliseconds(200);
constexpr auto kShortSweepTime = std::chrono::milliseconds(600);
constexpr auto kMostSweepTime = std::chrono::seconds(5);

bool SlowAndNotDone(uid_t /*uid*/) {
  std::this_thread::sleep_for(kSlowEnder);
  return false;
}

// The sweep's time is the clock's, not a count of rounds (100 of these would
// take 40 seconds): it ends soon after the time is up, saying some remain.
void TestTheSweepEndsWhenItsTimeIsUpWhateverItsRoundsCost() {
  const std::filesystem::path folder = EmptyProcessesFolder();
  ProcessTable table(SelfPrograms(), folder.string(), OpenPidfd, SlowAndNotDone,
                     kShortSweepTime);
  const auto start = std::chrono::steady_clock::now();
  CHECK(table.EndDisplayProcesses());
  CHECK(std::chrono::steady_clock::now() - start < kMostSweepTime);
  std::filesystem::remove_all(folder);
}

// ---- Claims, and the gate that Abandon closes (R10, R11, R12) ----

// Waits until the table gives `pid` as gone.
bool AwaitGone(ProcessTable &table, std::int32_t pid) {
  for (int tries = 0; tries < kReapTries; ++tries) {
    const std::vector<std::int32_t> gone = table.Gone();
    if (std::ranges::find(gone, pid) != gone.end()) {
      return true;
    }
    std::this_thread::sleep_for(kReapWait);
  }
  return false;
}

// A process of the identity of `program` that the table did not start, claimed
// as it.
pid_t ClaimAStray(ProcessTable &table, Program program = Program::kWorker,
                  Ids ids = kWorkerIds) {
  const pid_t stray = ForkAs(ids.uid);
  CHECK(table.Claim(stray, program));
  return stray;
}

// Covers: desktop R11
void TestADesktopStrayIsClaimedAsTheDesktopAndNoOtherProgram() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const pid_t stray = ForkAs(kDesktopIds.uid);
  CHECK(!table.Claim(stray, Program::kWorker));
  CHECK(!table.Claim(stray, Program::kApp));
  CHECK(table.Claim(stray, Program::kDesktop));
  CHECK(table.PidFds().size() == 1);
  CHECK(table.Signal(stray, SIGKILL).has_value());
  CHECK(AwaitGone(table, stray));
  CHECK(::waitpid(stray, nullptr, 0) == stray);
}

// A process of the worker's identity that the table did not start is claimed,
// and its end is seen on its pidfd, which the loop can watch.
void TestAProcessTheTableDidNotStartIsClaimedAndItsEndIsGone() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const pid_t stray = ClaimAStray(table);
  CHECK(table.PidFds().size() == 1);
  CHECK(table.Gone().empty());
  KillAs(kWorkerIds.uid, stray);
  CHECK(AwaitGone(table, stray));
  CHECK(table.PidFds().empty());
  // It is dropped once given.
  CHECK(table.Gone().empty());
  CHECK(::waitpid(stray, nullptr, 0) == stray);
}

void TestAClaimIsRefusedForAnotherIdentityAndAPidThatIsNotThere() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const pid_t stray = ForkAs(kWorkerIds.uid);
  CHECK(!table.Claim(stray, Program::kTestClient));
  CHECK(table.PidFds().empty());
  KillAs(kWorkerIds.uid, stray);
  CHECK(::waitpid(stray, nullptr, 0) == stray);
  // The pid has been reaped: nothing is there to claim.
  CHECK(!table.Claim(stray, Program::kWorker));
}

void TestAChildTheTableStartedIsNotClaimedAndAClaimIsNotClaimedTwice() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const std::int32_t worker = StartWaiting(table, Program::kWorker);
  CHECK(!table.Claim(worker, Program::kWorker));
  const pid_t stray = ClaimAStray(table);
  CHECK(!table.Claim(stray, Program::kWorker));
  CHECK(table.PidFds().size() == 1);
  CHECK(table.Signal(worker, SIGKILL).has_value());
  CHECK(AwaitEnd(table, worker).has_value());
  KillAs(kWorkerIds.uid, stray);
  CHECK(::waitpid(stray, nullptr, 0) == stray);
}

// Opens the pidfd as the system does, after the process has been killed and
// has ended, so that the check of the pidfd after the status read finds it
// ended.
int OpenAfterTheProcessEnds(pid_t pid) {
  KillAs(kWorkerIds.uid, pid);
  siginfo_t info{};
  ::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT);
  return OpenPidfd(pid);
}

void TestAProcessThatEndedBeforeItsPidfdWasOpenedIsNotClaimed() {
  ProcessTable table(SelfPrograms(), kProcesses, OpenAfterTheProcessEnds);
  const pid_t stray = ForkAs(kWorkerIds.uid);
  CHECK(!table.Claim(stray, Program::kWorker));
  CHECK(table.PidFds().empty());
  CHECK(::waitpid(stray, nullptr, 0) == stray);
}

void TestASignalReachesAClaimedProcessAsItsIdentity() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const pid_t stray = ClaimAStray(table);
  const uid_t before = ::geteuid();
  CHECK(table.Signal(stray, SIGTERM).has_value());
  CHECK(::geteuid() == before);
  CHECK(AwaitGone(table, stray));
  CHECK(::waitpid(stray, nullptr, 0) == stray);
}

// A gate that `Abandon` closes lets the child end with 127 before it runs
// its program, which would have written to descriptor 3.
void TestAGateThatAbandonClosesRunsNoProgram() {
  ProcessTable table(SelfPrograms(), kProcesses);
  Pipe report = MakePipe();
  const Pipe other = MakePipe();
  const std::array<int, 2> fds{report.write_end.Get(), other.read_end.Get()};
  const auto started = table.Start(Program::kWorker, UniqueFd(), fds, "");
  CHECK(started.has_value());
  if (!started) {
    return;
  }
  table.Abandon(*started);
  report.write_end.Reset();
  CHECK(ReadAll(report.read_end.Get()).empty());
  const auto ended = AwaitEnd(table, *started);
  CHECK(ended.has_value());
  if (ended) {
    CHECK(ended->how == seat::EndedHow::kExited);
    CHECK(ended->value == kExecFailed);
  }
}

// Neither `Release` nor `Abandon` does anything for a pid with no gate.
void TestReleaseAndAbandonDoNothingForAPidWithNoGate() {
  ProcessTable table(SelfPrograms(), kProcesses);
  const std::int32_t worker = StartWaiting(table, Program::kWorker);
  // Released already: a second `Release` and an `Abandon` find no gate.
  table.Release(worker);
  table.Abandon(worker);
  table.Release(::getpid());
  table.Abandon(::getpid());
  CHECK(table.Signal(worker, SIGKILL).has_value());
  CHECK(AwaitEnd(table, worker).has_value());
}

// The tests, in order, which end the process that runs them with the number of
// checks that failed.
int RunTests() {
  GiveUpInheritableCapabilities();
  ::alarm(kGiveUpSeconds * 2);
  CHECK(::prctl(PR_SET_CHILD_SUBREAPER, 1) == 0);
  TestAWorkerRunsAsItsIdentityWithNothingElse();
  TestATestClientRunsAsAppWithItsTitle();
  TestAnAppRunsTheImageItIsGivenAsAppWithItsNameAndNoArgument();
  TestTheDesktopRunsAsItsOwnIdentityWithItsNameAndNoArgument();
  TestAnAppHoldsItsOneDescriptorAsFd3AndNothingAsFd4();
  TestAnAppWithNoImageGivesEnoentAndLeavesNoProcess();
  TestAnEntryOfAnUnknownRootOrFolderIsNotThere();
  TestDescriptorsThatSitOnTheTargetsAreMovedWithoutLosingEither();
  TestAProgramThatCannotRunEndsWith127();
  TestAFailedPidfdOpenEndsTheChildAndReportsNothing();
  TestAChildThatIsGoneBeforeTheGateOpensLeavesNoSignal();
  TestAChildTheTableDidNotStartIsReapedAndNotReported();
  TestAConnectedSeqpacketSocketIsAccepted();
  TestNothingElseIsAcceptedAsAWorkersSocket();
  TestASignalEndsAWorkerAndAnAppAsTheirIdentities();
  TestASignalThatFailsGivesItsErrnoAndLeavesTheIdentityAlone();
  TestAPidTheTableDoesNotHoldGivesESRCH();
  TestTheSweepEndsEveryProcessOfTheThreeIdentitiesAndNothingElse();
  TestTheSweepEndsAProcessWhoseFirstThreadHasEnded();
  TestTheSweepEndsOnlyWhatItsStatusShowsToBeALiveProcessOfAnIdentity();
  TestTheSweepSkipsAProcessThatHasEndedAndIsNotYetReaped();
  TestTheSweepReportsThatSomeRemainWhenItCannotRead();
  TestTheSweepEndsAProcessThatForksAndEndsItsParentInALoop();
  TestAProcessThatStopsWhatItCanDoesNotStopTheKillAllChild();
  TestTheKillAllChildIsTheSweepersByRealAndSavedIdAndTheUsersByEffectiveId();
  TestAChildThatStopsOrIsLateOrIsEndedIsKilledAndNotDone();
  TestARoundWhoseChildIsNotDoneIsNotTheLast();
  TestTheSweepEndsWhenItsTimeIsUpWhateverItsRoundsCost();
  TestEndingEveryProcessOfAUserLeavesOtherUsersAlone();
  TestAProcessThatCannotBecomeTheUserSignalsNothing();
  TestAProcessTheTableDidNotStartIsClaimedAndItsEndIsGone();
  TestADesktopStrayIsClaimedAsTheDesktopAndNoOtherProgram();
  TestAClaimIsRefusedForAnotherIdentityAndAPidThatIsNotThere();
  TestAChildTheTableStartedIsNotClaimedAndAClaimIsNotClaimedTwice();
  TestAProcessThatEndedBeforeItsPidfdWasOpenedIsNotClaimed();
  TestASignalReachesAClaimedProcessAsItsIdentity();
  TestAGateThatAbandonClosesRunsNoProgram();
  TestReleaseAndAbandonDoNothingForAPidWithNoGate();
  return check_status();
}

// The children of this process, by their ids.
std::vector<pid_t> ChildrenOfThisProcess() {
  std::vector<pid_t> found;
  std::error_code ignored;
  for (const auto &entry :
       std::filesystem::directory_iterator(kProcesses, ignored)) {
    const std::string name = entry.path().filename().string();
    pid_t pid = 0;
    std::istringstream number(name);
    if (!(number >> pid) || !number.eof()) {
      continue;
    }
    std::ifstream stat(entry.path() / "stat");
    std::string line;
    // The name is in brackets and may hold blanks; the state and the parent's
    // id follow the last bracket.
    const std::size_t name_end =
        std::getline(stat, line) ? line.rfind(')') : std::string::npos;
    if (name_end == std::string::npos) {
      continue;
    }
    std::istringstream fields(line.substr(name_end + 1));
    char state = 0;
    pid_t parent = 0;
    if ((fields >> state >> parent) && parent == ::getpid()) {
      found.push_back(pid);
    }
  }
  return found;
}

// Ends and reaps every descendant that was left to this process, the reaper
// of the orphans, until there is none.
void EndTheOrphans() {
  for (int round = 0; round < kReapTries; ++round) {
    const std::vector<pid_t> children = ChildrenOfThisProcess();
    if (children.empty()) {
      return;
    }
    for (const pid_t child : children) {
      ::kill(child, SIGKILL);
    }
    ::waitpid(-1, nullptr, WNOHANG);
    std::this_thread::sleep_for(kReapWait);
  }
}

// Runs the tests in a child, which passes only when it gets to the end of them
// and says so. A mutant of the sweep (`fork` taken for the child's side) makes
// the process that calls it end with 0 as the sweep's child would, while the
// tests go on in the process it forked, and the mutation tester, which waits
// for the one it started, would take that for a pass.
int Supervise() {
  const Pipe done = MakePipe();
  // The orphans of the child are this process's, to be ended at the last.
  CHECK(::prctl(PR_SET_CHILD_SUBREAPER, 1) == 0);
  const pid_t runner = ::fork();
  if (runner == 0) {
    const int failed = RunTests();
    constexpr char kDone = 'k';
    if (failed == 0 && ::write(done.write_end.Get(), &kDone, 1) != 1) {
      std::exit(1);
    }
    std::exit(failed);
  }
  CHECK(runner > 0);
  int status = 0;
  CHECK(::waitpid(runner, &status, 0) == runner);
  // What the child wrote is in the pipe, whoever else holds its end.
  char mark = 0;
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  ::fcntl(done.read_end.Get(), F_SETFL, O_NONBLOCK);
  const bool reached =
      ::read(done.read_end.Get(), &mark, 1) == 1 && mark == 'k';
  EndTheOrphans();
  const bool passed = reached && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  return (passed ? 0 : 1) | check_status();
}

}  // namespace

int main(int argc, char **argv) {
  const std::span<char *> args(argv, static_cast<std::size_t>(argc));
  if (!args.empty() && IsStartedAsAProgram(args[0])) {
    return ReportAsChild(args);
  }
  return Supervise();
}
// NOLINTEND(misc-include-cleaner)
