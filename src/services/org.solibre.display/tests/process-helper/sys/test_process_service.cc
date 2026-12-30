// Covers: seat-helper-split R9, R10, R11, R13, R27
//
// The process helper's service over a real table and socket pairs: the packets
// it sends decode with the processes interface's decoders, a packet the
// decoder rejects ends the connection, a claimed process that ends is `gone`
// on its pidfd, a child that ends with the helper's own `SIGCHLD`
// descriptor readable is reaped, and the sweep runs at the end of a connection
// whose claim arrived and with no connection at all.
#include "sys/service.h"

#include <sys/wait.h>
#include <unistd.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../service_packets.h"
#include "core/messages.h"
#include "helper-common/sys/serve.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "sys/process_ops.h"

// The values below are the spec's own: signals and versions.
// The wait options come from headers behind <sys/wait.h>.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::testing::GarbageReceived;
using solibre::testing::Expect;
namespace processes = solibre::display::protocol::processes;
using solibre::display::Ids;
using solibre::display::Incoming;
using solibre::display::ProcessesRemainMessage;
using solibre::display::ProcessService;
using solibre::display::ProcessTable;
using solibre::display::Reaction;
using solibre::display::WatchChildren;
using solibre::kit::UniqueFd;

// The packet the core would send for a message.
template <typename Message>
Incoming FromCore(const Message &message) {
  return solibre::display::testing::IncomingFrom(processes::Encode(message));
}

// What the core reads of a reaction's packet number `at`, sent over a socket
// pair.
std::expected<processes::FromHelper, solibre::display::DecodeError> ReadAt(
    const Reaction &reaction, std::size_t at) {
  Expect(reaction.send.size() > at);
  if (reaction.send.size() <= at) {
    return std::unexpected(solibre::display::DecodeError{"nothing"});
  }
  return solibre::display::testing::ReadAs(reaction.send[at],
                                           processes::DecodeFromHelper);
}

// A scratch folder that stands for `/virtual/processes`, with one entry for
// each pid it is given, whose status gives this process's uid.
class ProcessesFolder {
 public:
  ProcessesFolder()
      : path_(std::filesystem::temp_directory_path() /
              ("process-service-" + std::to_string(::getpid()))) {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
  }
  ~ProcessesFolder() { std::filesystem::remove_all(path_); }
  ProcessesFolder(const ProcessesFolder &) = delete;
  ProcessesFolder &operator=(const ProcessesFolder &) = delete;
  ProcessesFolder(ProcessesFolder &&) = delete;
  ProcessesFolder &operator=(ProcessesFolder &&) = delete;

  void Add(pid_t pid) const {
    const std::filesystem::path folder = path_ / std::to_string(pid);
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "status")
        << "Name:\tx\nUid:\t" << ::getuid() << "\t" << ::getuid() << "\t"
        << ::getuid() << "\t" << ::getuid() << "\n";
  }
  [[nodiscard]] std::string Path() const { return path_.string(); }

 private:
  std::filesystem::path path_;
};

// Ends nobody, so that a sweep of the fake folder signals nothing itself.
bool EndNoOne(uid_t /*uid*/) { return true; }

// A table over the test's own identity and a folder, whose programs are never
// started.
ProcessTable MakeTable(const std::string &folder) {
  const Ids own{.uid = ::getuid(), .gid = ::getgid()};
  return {{{{.image = UniqueFd(), .ids = own, .name = "display-worker"},
            {.image = UniqueFd(), .ids = own, .name = "test-client"},
            {.image = UniqueFd(), .ids = own, .name = "app"},
            {.image = UniqueFd(), .ids = own, .name = "desktop"}}},
          folder,
          solibre::display::OpenPidfd,
          EndNoOne};
}

// A child that waits for a signal; the caller reaps it.
pid_t ForkWaiting() {
  const pid_t child = ::fork();
  if (child == 0) {
    while (true) {
      ::pause();
    }
  }
  Expect(child > 0);
  return child;
}

// A child that has ended and is not yet reaped.
pid_t ForkEnded() {
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(0);
  }
  Expect(child > 0);
  siginfo_t info{};
  Expect(::waitid(P_PID, static_cast<id_t>(child), &info, WEXITED | WNOWAIT) ==
         0);
  return child;
}

// Greets the service as the core does, and claims `pids`.
Reaction Connect(ProcessService &service,
                 const std::vector<std::int32_t> &pids = {}) {
  static_cast<void>(service.Hello());
  const Reaction greeted = service.Receive(
      FromCore(processes::Hello{.min_version = 3, .max_version = 3}));
  Expect(greeted.send.empty());
  Expect(!greeted.end);
  processes::Claim claim;
  for (const std::int32_t pid : pids) {
    claim.workers.push_back(processes::Process{pid});
  }
  return service.Receive(FromCore(claim));
}

void TestHelloIsTheHelpersHelloOverTheSocket() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  auto children = WatchChildren();
  Expect(children.has_value());
  ProcessService service(table, *std::move(children));
  const Reaction reaction = service.Hello();
  Expect(!reaction.end);
  const auto read = ReadAt(reaction, 0);
  Expect(read.has_value());
  if (read) {
    const auto *hello = std::get_if<processes::Hello>(&*read);
    Expect(hello != nullptr);
    if (hello != nullptr) {
      Expect(hello->min_version == processes::kMinVersion);
      Expect(hello->max_version == processes::kMaxVersion);
    }
  }
}

void TestAnEmptyClaimIsAnsweredOkAfterTheSweep() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  const Reaction reaction = Connect(service);
  Expect(!reaction.end);
  Expect(reaction.lines.empty());
  const auto read = ReadAt(reaction, 0);
  Expect(read.has_value());
  const auto *reply = read ? std::get_if<processes::Reply>(&*read) : nullptr;
  Expect(reply != nullptr);
  if (reply != nullptr) {
    Expect(reply->status == processes::ReplyStatus::kOk);
  }
}

void TestAPacketTheDecoderRejectsEndsTheConnection() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  static_cast<void>(Connect(service));
  const Reaction reaction = service.Receive(GarbageReceived());
  Expect(reaction.end);
  Expect(reaction.send.empty());
}

void TestAPacketBeforeAnyConnectionEndsIt() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  Expect(service
             .Receive(
                 FromCore(processes::Hello{.min_version = 3, .max_version = 3}))
             .end);
}

void TestAClaimedProcessThatEndsIsGoneOnItsPidfd() {
  const ProcessesFolder folder;
  const pid_t stray = ForkWaiting();
  folder.Add(stray);
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  const Reaction claimed = Connect(service, {stray});
  Expect(claimed.send.size() == 1);
  const std::vector<int> watched = service.Watched();
  // The `SIGCHLD` descriptor and the claimed process's pidfd.
  Expect(watched.size() == 2);
  ::kill(stray, SIGKILL);
  siginfo_t info{};
  Expect(::waitid(P_PID, static_cast<id_t>(stray), &info, WEXITED | WNOWAIT) ==
         0);
  int sent = 0;
  for (const int fd : watched) {
    const Reaction reaction = service.OnWatched(fd);
    if (reaction.send.empty()) {
      continue;
    }
    ++sent;
    const auto read = ReadAt(reaction, 0);
    const auto *ended = read ? std::get_if<processes::Ended>(&*read) : nullptr;
    Expect(ended != nullptr);
    if (ended != nullptr) {
      Expect(ended->pid == stray);
      Expect(ended->how == processes::EndedHow::kGone);
      Expect(ended->value == 0);
    }
  }
  // The one `ended gone`, whichever descriptor sent it.
  Expect(sent == 1);
  // Told once: the pidfd is dropped.
  Expect(service.Watched().size() == 1);
}

// The descriptor that `SIGCHLD` reaches a service on, which is also given in
// `signals`.
auto WatchSignals(int &signals) {
  auto children = WatchChildren();
  Expect(children.has_value());
  signals = children->Get();
  return *std::move(children);
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// A service over a table in a scratch folder, and the descriptor that
// `SIGCHLD` reaches it on.
struct SignalledService {
  SignalledService()
      : table(MakeTable(folder.Path())),
        service(table, WatchSignals(signals)) {}

  ProcessesFolder folder;
  ProcessTable table;
  int signals = -1;
  ProcessService service;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

void TestAChildThatEndsIsReapedAndNothingIsSaidOfAnotherProcess() {
  SignalledService scene;
  ProcessService &service = scene.service;
  static_cast<void>(Connect(service));
  const pid_t other = ForkEnded();
  const Reaction reaction = service.OnWatched(scene.signals);
  Expect(reaction.send.empty());
  Expect(!reaction.end);
  // It was reaped by the table.
  Expect(::waitpid(other, nullptr, WNOHANG) == -1);
}

void TestAChildThatEndsWithNoConnectionIsReapedToo() {
  SignalledService scene;
  ProcessService &service = scene.service;
  const pid_t other = ForkEnded();
  Expect(service.OnWatched(scene.signals).send.empty());
  Expect(::waitpid(other, nullptr, WNOHANG) == -1);
}

void TestStoppingSendsStopping() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  static_cast<void>(Connect(service));
  const auto read = ReadAt(service.Stopping(), 0);
  Expect(read.has_value());
  if (read) {
    Expect(std::get_if<processes::Stopping>(&*read) != nullptr);
  }
}

// A table whose folder is not there cannot be swept clean, which the line
// says.
void TestEndedSweepsOnceTheClaimArrived() {
  ProcessTable table = MakeTable("/nonexistent/processes");
  ProcessService service(table, *WatchChildren());
  static_cast<void>(Connect(service));
  Expect(service.Ended() == std::vector<std::string>{ProcessesRemainMessage()});
}

void TestEndedBeforeTheClaimSweepsNothing() {
  ProcessTable table = MakeTable("/nonexistent/processes");
  ProcessService service(table, *WatchChildren());
  static_cast<void>(service.Hello());
  static_cast<void>(service.Receive(
      FromCore(processes::Hello{.min_version = 3, .max_version = 3})));
  Expect(service.Ended().empty());
}

void TestEndedWithNoConnectionSweepsAtOnce() {
  ProcessTable table = MakeTable("/nonexistent/processes");
  ProcessService service(table, *WatchChildren());
  Expect(service.Ended() == std::vector<std::string>{ProcessesRemainMessage()});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestHelloIsTheHelpersHelloOverTheSocket();
  TestAnEmptyClaimIsAnsweredOkAfterTheSweep();
  TestAPacketTheDecoderRejectsEndsTheConnection();
  TestAPacketBeforeAnyConnectionEndsIt();
  TestAClaimedProcessThatEndsIsGoneOnItsPidfd();
  TestAChildThatEndsIsReapedAndNothingIsSaidOfAnotherProcess();
  TestAChildThatEndsWithNoConnectionIsReapedToo();
  TestStoppingSendsStopping();
  TestEndedSweepsOnceTheClaimArrived();
  TestEndedBeforeTheClaimSweepsNothing();
  TestEndedWithNoConnectionSweepsAtOnce();
  return check_status();
}
