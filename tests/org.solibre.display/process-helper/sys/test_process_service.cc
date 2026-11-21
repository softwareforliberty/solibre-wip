// Covers: seat-helper-split R9, R10, R11, R13, R27
//
// The process helper's service over a real table and socket pairs: the packets
// it sends decode with the processes interface's decoders, a packet the
// decoder rejects ends the connection, a claimed process that ends is `gone`
// on its pidfd, a child that ends with the helper's own `SIGCHLD`
// descriptor readable is reaped, and the sweep runs at the end of a connection
// whose claim arrived and with no connection at all.
#include "sys/service.h"

#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../socket_io.h"
#include "core/messages.h"
#include "helper-common/sys/serve.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/process_ops.h"

// The values below are the spec's own: signals and versions.
// The wait options come from headers behind <sys/wait.h>.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::testing::Expect;
namespace processes = solibre::display::protocol::processes;
using solibre::display::Ids;
using solibre::display::Incoming;
using solibre::display::ProcessesRemainMessage;
using solibre::display::ProcessService;
using solibre::display::ProcessTable;
using solibre::display::Reaction;
using solibre::display::UniqueFd;
using solibre::display::WatchChildren;

constexpr std::size_t kLargest = 512;

// The packet the core would send for a message.
template <typename Message>
Incoming FromCore(const Message &message) {
  auto packet = processes::Encode(message);
  Expect(packet.has_value());
  Incoming incoming;
  if (packet) {
    incoming.bytes = std::move(packet->bytes);
  }
  return incoming;
}

// What the core reads of a reaction's packet number `at`, sent over a socket
// pair.
std::expected<processes::FromHelper, solibre::display::DecodeError> ReadAt(
    const Reaction &reaction, std::size_t at) {
  Expect(reaction.send.size() > at);
  std::array<int, 2> pair{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) ==
         0);
  const UniqueFd helper(pair[0]);
  const UniqueFd core(pair[1]);
  if (reaction.send.size() <= at) {
    return std::unexpected(solibre::display::DecodeError{"nothing"});
  }
  Expect(solibre::display::Send(helper.Get(), reaction.send[at]).has_value());
  auto received = solibre::display::ReceivePacket(core.Get(), kLargest);
  Expect(received.has_value());
  if (!received) {
    return std::unexpected(solibre::display::DecodeError{"nothing"});
  }
  return processes::DecodeFromHelper(*std::move(received));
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
  const Ids own{::getuid(), ::getgid()};
  return {UniqueFd(), UniqueFd(), own, own, folder, solibre::display::OpenPidfd,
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

// Greets the service as the core does, and claims `pids`.
Reaction Connect(ProcessService &service,
                 const std::vector<std::int32_t> &pids = {}) {
  static_cast<void>(service.Hello());
  const Reaction greeted = service.Receive(FromCore(processes::Hello{1, 1}));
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
  Incoming garbage;
  garbage.bytes = {static_cast<std::byte>(0xff)};
  const Reaction reaction = service.Receive(std::move(garbage));
  Expect(reaction.end);
  Expect(reaction.send.empty());
}

void TestAPacketBeforeAnyConnectionEndsIt() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  ProcessService service(table, *WatchChildren());
  Expect(service.Receive(FromCore(processes::Hello{1, 1})).end);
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

void TestAChildThatEndsIsReapedAndNothingIsSaidOfAnotherProcess() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  auto children = WatchChildren();
  Expect(children.has_value());
  const int signals = children->Get();
  ProcessService service(table, *std::move(children));
  static_cast<void>(Connect(service));
  const pid_t other = ::fork();
  if (other == 0) {
    ::_exit(0);
  }
  Expect(other > 0);
  siginfo_t info{};
  Expect(::waitid(P_PID, static_cast<id_t>(other), &info, WEXITED | WNOWAIT) ==
         0);
  const Reaction reaction = service.OnWatched(signals);
  Expect(reaction.send.empty());
  Expect(!reaction.end);
  // It was reaped by the table.
  Expect(::waitpid(other, nullptr, WNOHANG) == -1);
}

void TestAChildThatEndsWithNoConnectionIsReapedToo() {
  const ProcessesFolder folder;
  ProcessTable table = MakeTable(folder.Path());
  auto children = WatchChildren();
  Expect(children.has_value());
  const int signals = children->Get();
  ProcessService service(table, *std::move(children));
  const pid_t other = ::fork();
  if (other == 0) {
    ::_exit(0);
  }
  Expect(other > 0);
  siginfo_t info{};
  Expect(::waitid(P_PID, static_cast<id_t>(other), &info, WEXITED | WNOWAIT) ==
         0);
  Expect(service.OnWatched(signals).send.empty());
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
  static_cast<void>(service.Receive(FromCore(processes::Hello{1, 1})));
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
