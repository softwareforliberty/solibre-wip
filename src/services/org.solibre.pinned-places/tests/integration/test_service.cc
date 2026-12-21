// Covers: pinned-folders R1, R2, R3, R4, R5, R6, R7, R8, R9, R10, R11, R12,
// R13, R14, R15, R16, R17, R21, R49, Q3, Q4
//
// The service and the library together: `Service::Run` in a forked child
// without the sandbox, against a stored list the test controls through a pipe
// in place of the config library (which the smoke test proves), a temporary
// socket, and clients in this process and in children set to other uids.
#include <fcntl.h>
#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.
#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX.
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <optional>
// jscpd:ignore-start (the same includes and helpers, and the same opening of
// two clients, as the other tests)
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pinned_places_service.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"
// jscpd:ignore-end
#include "kit/event_loop.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "pinned_places.h"
#include "service/core/hub.h"
#include "service/core/keeper.h"
#include "service/core/ports.h"
#include "service/sys/service.h"
#include "service/sys/socket.h"
#include "service/sys/stored_list.h"

// The ids, times and counts below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;
namespace pp = solibre::pinned_places;
namespace svc = solibre::pinned_places::service;
namespace kit = solibre::kit;
using pp::List;
using pp::Pins;
using solibre::pinned_places::scripted::Readable;
using solibre::testing::Expect;
using solibre::testing::ScratchTree;

using Clock = std::chrono::steady_clock;

constexpr uid_t kAppUid = 102;
constexpr uid_t kOtherUid = 4999;
constexpr const char *kLead = "test: ";
constexpr std::size_t kMostMessageBytes = 32768;

// jscpd:ignore-start (the same includes and helpers, and the same opening of
// two clients, as the other tests)
std::string Scratch() { return fs::temp_directory_path().string(); }

std::int64_t MillisSince(Clock::time_point start) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() -
                                                               start)
      .count();
}
// jscpd:ignore-end

std::string Slurp(const std::string &path) {
  const std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

List Lines(const std::string &path) {
  List lines;
  std::istringstream in(Slurp(path));
  for (std::string line; std::getline(in, line);) {
    lines.push_back(line);
  }
  return lines;
}

void Spit(const std::string &path, const List &lines) {
  std::ofstream out(path, std::ios::trunc);
  for (const std::string &line : lines) {
    out << line << '\n';
  }
}

bool Exists(const std::string &path) {
  struct stat info {};
  return ::lstat(path.c_str(), &info) == 0;
}

// Waits up to `wait_ms` for `done` to hold.
bool Eventually(int wait_ms, const std::function<bool()> &done) {
  const auto deadline = Clock::now() + std::chrono::milliseconds(wait_ms);
  while (!done()) {
    if (Clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

// ── The stored list the test controls ───────────────────────────────────────

// The stored list over a file and a pipe of commands: `S` is the config
// service's first sync, `D` the loss of it, `U` its return, which sends what
// was kept meanwhile, and `E` an edit of the file from elsewhere. Each command
// applied is answered with a byte on the acknowledgement pipe, which the test
// waits for instead of a sleep.
class FileList final : public svc::StoredList {
 public:
  FileList(std::string file, int commands, int acknowledgements)
      : file_(std::move(file)),
        commands_(commands),
        acknowledgements_(acknowledgements) {}

  void Store(const List &list) override {
    values_ = list;
    if (up_) {
      Spit(file_, values_);
    } else {
      pending_ = true;
    }
  }
  [[nodiscard]] const List &Values() const override { return values_; }
  void OnChange(std::function<void(const List &)> fn) override {
    listeners_.push_back(std::move(fn));
  }
  [[nodiscard]] int EventFd() const override { return commands_; }
  [[nodiscard]] bool Synced() const override { return synced_ && up_; }

  void Dispatch() override {
    std::array<char, 16> bytes{};
    ssize_t count = 0;
    while ((count = ::read(commands_, bytes.data(), bytes.size())) > 0) {
      for (const char command :
           std::string_view(bytes.data(), static_cast<std::size_t>(count))) {
        Apply(command);
        const char done = '.';
        static_cast<void>(::write(acknowledgements_, &done, 1));
      }
    }
  }

  void AwaitSynced(Clock::time_point deadline) override {
    Dispatch();
    while (!Synced() && Clock::now() < deadline) {
      static_cast<void>(Readable(commands_, 20));
      Dispatch();
    }
  }

 private:
  void Apply(char command) {
    switch (command) {
      case 'S':
        synced_ = true;
        values_ = Lines(file_);
        break;
      case 'D':
        up_ = false;
        break;
      case 'U':
        up_ = true;
        if (pending_) {
          Spit(file_, values_);
          pending_ = false;
        }
        break;
      case 'E':
        values_ = Lines(file_);
        for (const auto &listener : listeners_) {
          listener(values_);
        }
        break;
      default:
        break;
    }
  }

  std::string file_;
  int commands_;
  int acknowledgements_;
  List values_;
  std::vector<std::function<void(const List &)>> listeners_;
  bool synced_ = false;
  bool up_ = true;
  bool pending_ = false;
};

// The service's log, into a file the test reads.
class FileLog final : public svc::Log {
 public:
  explicit FileLog(std::string path) : path_(std::move(path)) {}
  void Line(std::string_view text) override {
    std::ofstream(path_, std::ios::app) << text << '\n';
  }

 private:
  std::string path_;
};

// ── The service in a child ──────────────────────────────────────────────────

class Running {
 public:
  explicit Running(const ScratchTree &tree)
      : socket_(tree.Root() + "/socket"),
        stored_(tree.Root() + "/stored"),
        log_(tree.Root() + "/log") {}
  Running(const Running &) = delete;
  Running &operator=(const Running &) = delete;
  Running(Running &&) = delete;
  Running &operator=(Running &&) = delete;
  ~Running() {
    if (child_ > 0) {
      ::kill(child_, SIGKILL);
      ::waitpid(child_, nullptr, 0);
    }
  }

  [[nodiscard]] const std::string &Socket() const { return socket_; }
  [[nodiscard]] const std::string &Stored() const { return stored_; }
  [[nodiscard]] std::string LogText() const { return Slurp(log_); }

  // Forks the service; the config is synced at once when `synced`.
  void Start(bool synced) {
    std::array<int, 2> ends{};
    CHECK(::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) == 0);
    kit::UniqueFd read_end;
    read_end.Reset(ends[0]);
    commands_.Reset(ends[1]);
    std::array<int, 2> acks{};
    CHECK(::pipe2(acks.data(), O_CLOEXEC) == 0);
    acknowledged_.Reset(acks[0]);
    kit::UniqueFd ack_write;
    ack_write.Reset(acks[1]);
    child_ = ::fork();
    CHECK(child_ >= 0);
    if (child_ == 0) {
      ::signal(SIGHUP, SIG_IGN);
      ::_exit(Serve(read_end.Get(), ack_write.Get()));
    }
    if (synced) {
      Command('S');
    }
  }

  // Starts the service, synced, and waits until it listens.
  void StartServing() {
    Start(true);
    Expect(Eventually(3000, [this] { return Listening(); }));
  }

  // Sends a command and waits until the service has applied it.
  void Command(char command) {
    CHECK(::write(commands_.Get(), &command, 1) == 1);
    Expect(Readable(acknowledged_.Get(), 3000));
    char done = 0;
    static_cast<void>(::read(acknowledged_.Get(), &done, 1));
  }

  void Signal(int number) const { ::kill(child_, number); }

  // Ends the service with `SIGTERM` and gives its status, or -1 when it
  // doesn't end within `wait_ms`.
  int Terminate(int wait_ms = 5000) {
    Signal(SIGTERM);
    return Reaped(wait_ms);
  }

  // The status of the service, which ends of itself.
  int Reaped(int wait_ms) {
    int status = 0;
    const auto deadline = Clock::now() + std::chrono::milliseconds(wait_ms);
    while (::waitpid(child_, &status, WNOHANG) == 0) {
      if (Clock::now() >= deadline) {
        return -1;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    child_ = -1;
    // The wait macros come from headers behind <sys/wait.h>.
    // NOLINTNEXTLINE(misc-include-cleaner)
    return WIFEXITED(status) ? WEXITSTATUS(status) : -2;
  }

  // Whether the socket answers a connect.
  [[nodiscard]] bool Listening() const {
    return kit::Connect(socket_).has_value();
  }

 private:
  int Serve(int commands, int acknowledgements) {
    FileList list(stored_, commands, acknowledgements);
    FileLog log(log_);
    svc::Keeper keeper(list, log);
    svc::Hub hub(keeper, log, kAppUid);
    auto loop = kit::EventLoop::Create();
    if (!loop.has_value()) {
      return 70;
    }
    svc::Service service(**loop, hub, keeper, list, log, socket_,
                         []() -> std::expected<void, int> { return {}; });
    return service.Run();
  }

  std::string socket_;
  std::string stored_;
  std::string log_;
  pid_t child_ = -1;
  kit::UniqueFd commands_;
  kit::UniqueFd acknowledged_;
};

// ── A client by hand ────────────────────────────────────────────────────────

// A connection spoken to in the protocol's packets.
class Raw {
 public:
  explicit Raw(const std::string &socket) {
    auto connected = kit::Connect(socket);
    if (connected.has_value()) {
      fd_ = std::move(*connected);
    }
  }

  [[nodiscard]] bool Connected() const { return fd_.Valid(); }

  // Stops reading, as a client that has stopped listening does: what the
  // service sends from now on fails, and what it is sent still arrives.
  void StopReading() { ::shutdown(fd_.Get(), SHUT_RD); }

  bool Send(const pp::Packet &packet) {
    return kit::Send(fd_.Get(), packet, std::nullopt).has_value();
  }

  // The next message, or none when the peer closed or sent nothing in time.
  std::optional<pp::ServiceEvent> Next(int wait_ms) {
    if (!Readable(fd_.Get(), wait_ms)) {
      return std::nullopt;
    }
    auto incoming = kit::Receive(fd_.Get(), kMostMessageBytes);
    if (!incoming.has_value() || incoming->closed) {
      return std::nullopt;
    }
    auto event = pp::DecodeService(incoming->bytes, incoming->had_control);
    return event.has_value() ? std::optional<pp::ServiceEvent>(*event)
                             : std::nullopt;
  }

  // Whether the peer closes within `wait_ms`, whatever it sends before.
  bool Closed(int wait_ms) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(wait_ms);
    while (Clock::now() < deadline) {
      if (!Readable(fd_.Get(), 50)) {
        continue;
      }
      const auto incoming = kit::Receive(fd_.Get(), kMostMessageBytes);
      if (!incoming.has_value() || incoming->closed) {
        return true;
      }
    }
    return false;
  }

  // The list of the `welcome` the service answers a `hello` with.
  std::optional<List> Hello() {
    if (!Send(pp::EncodeHello())) {
      return std::nullopt;
    }
    const auto event = Next(3000);
    const auto *welcome =
        event.has_value() ? std::get_if<pp::Welcome>(&*event) : nullptr;
    return welcome != nullptr ? std::optional<List>(welcome->list)
                              : std::nullopt;
  }

  // The answer to a request.
  std::optional<pp::Answer> Ask(const pp::Request &request) {
    if (!Send(pp::EncodeRequest(request))) {
      return std::nullopt;
    }
    const auto event = Next(3000);
    const auto *answer =
        event.has_value() ? std::get_if<pp::Answer>(&*event) : nullptr;
    return answer != nullptr ? std::optional<pp::Answer>(*answer)
                             : std::nullopt;
  }

 private:
  kit::UniqueFd fd_;
};

// The list of a `changed` the service sends, or none.
std::optional<List> NextChanged(Raw &client, int wait_ms) {
  const auto event = client.Next(wait_ms);
  const auto *changed =
      event.has_value() ? std::get_if<pp::Changed>(&*event) : nullptr;
  return changed != nullptr ? std::optional<List>(changed->list) : std::nullopt;
}

// Runs `body` in a child set to `uid`, and gives whether it said true.
bool RunAs(uid_t uid, const std::function<bool()> &body) {
  const pid_t child = ::fork();
  CHECK(child >= 0);
  if (child == 0) {
    if (::setuid(uid) != 0) {
      ::_exit(2);
    }
    ::_exit(body() ? 0 : 1);
  }
  int status = 0;
  ::waitpid(child, &status, 0);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTNEXTLINE(misc-include-cleaner)
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// Whether a client connecting as `uid` is welcomed.
bool WelcomedAs(const std::string &socket, uid_t uid) {
  return RunAs(uid, [&socket] {
    Raw client(socket);
    return client.Connected() && client.Hello().has_value();
  });
}

pp::PinRequest PinOf(std::string path) { return {std::move(path)}; }
pp::UnpinRequest UnpinOf(std::string path) { return {std::move(path)}; }

// ── The start (R11, R12) ────────────────────────────────────────────────────

void TestNothingListensUntilTheConfigIsSynced() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.Start(false);

  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  Expect(!Exists(service.Socket()));
  Expect(!service.Listening());

  service.Command('S');
  Expect(Eventually(3000, [&] { return service.Listening(); }));
  Raw client(service.Socket());
  const auto welcomed = client.Hello();
  Expect(welcomed.has_value() && welcomed->empty());
}

void TestAStaleSocketIsReplacedAndAFolderIsRefused() {
  {
    const ScratchTree tree(Scratch());
    Running service(tree);
    Spit(service.Socket(), {"a stale file"});
    service.Start(true);
    Expect(Eventually(3000, [&] { return service.Listening(); }));
  }
  const ScratchTree tree(Scratch());
  Running service(tree);
  fs::create_directory(service.Socket());
  service.Start(true);

  Expect(service.Reaped(3000) == 1);
  Expect(service.LogText() == "pinned-places-service: cannot create " +
                                  service.Socket() + ": Is a directory\n");
}

// ── The list (R1 to R4, R7 to R10) ──────────────────────────────────────────

void TestRequestsAreAnsweredAndRefusedEndToEnd() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw client(service.Socket());
  Expect(client.Hello().has_value());

  // A path that is no folder is pinned and kept (R49).
  const auto pinned = client.Ask(PinOf("/no/such/folder"));
  Expect(pinned.has_value() && !pinned->refused.has_value() &&
         pinned->list == List{"/no/such/folder"});
  const auto again = client.Ask(PinOf("/no/such/folder"));
  Expect(again.has_value() && !again->refused.has_value() &&
         again->list == List{"/no/such/folder"});
  const auto bad = client.Ask(PinOf("relative"));
  Expect(bad.has_value() && bad->refused == pp::Refusal::kInvalidPath);
  for (int pin = 0; pin < 15; ++pin) {
    Expect(client.Ask(PinOf("/p" + std::to_string(pin))).has_value());
  }
  const auto full = client.Ask(PinOf("/one/too/many"));
  Expect(full.has_value() && full->refused == pp::Refusal::kFull &&
         full->list.size() == pp::kMostPins);
  const auto unpinned = client.Ask(UnpinOf("/no/such/folder"));
  Expect(unpinned.has_value() && !unpinned->refused.has_value() &&
         unpinned->list.size() == 15);
  Expect(
      Eventually(3000, [&] { return Lines(service.Stored()).size() == 15; }));
}

// Covers: pinned-folders R3, R4: `follow` and `drop` reach the list and the
// stored file.
void TestFollowAndDropEndToEnd() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw client(service.Socket());
  Expect(client.Hello().has_value());
  for (const char *path : {"/h/a", "/h/a/b", "/h/c"}) {
    Expect(client.Ask(PinOf(path)).has_value());
  }

  const auto followed =
      client.Ask(pp::Request{pp::FollowRequest{.from = "/h/a", .to = "/h/z"}});
  Expect(followed.has_value() && !followed->refused.has_value() &&
         followed->list == List({"/h/z", "/h/z/b", "/h/c"}));
  Expect(Eventually(3000, [&] {
    return Lines(service.Stored()) == List({"/h/z", "/h/z/b", "/h/c"});
  }));

  const auto dropped = client.Ask(pp::Request{pp::DropRequest{.path = "/h/z"}});
  Expect(dropped.has_value() && !dropped->refused.has_value() &&
         dropped->list == List{"/h/c"});
  Expect(Eventually(3000,
                    [&] { return Lines(service.Stored()) == List{"/h/c"}; }));
}

void TestAPinIsKeptAcrossARestart() {
  const ScratchTree tree(Scratch());
  Running first(tree);
  first.StartServing();
  {
    Raw client(first.Socket());
    const auto welcomed = client.Hello();
    Expect(welcomed.has_value() && welcomed->empty());
    Expect(client.Ask(PinOf("/kept")).has_value());
  }
  Expect(first.Terminate() == 0);
  Expect(Lines(first.Stored()) == List{"/kept"});

  Running second(tree);
  second.StartServing();
  Raw client(second.Socket());
  Expect(client.Hello() == List{"/kept"});
}

void TestAHandEditReachesAClientAndIsCleaned() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw client(service.Socket());
  Expect(client.Hello().has_value());

  Spit(service.Stored(), {"/x", "relative", "/x", "/y"});
  service.Command('E');

  Expect(NextChanged(client, 3000) == List{"/x", "/y"});
  Expect(Eventually(3000, [&] {
    return service.LogText() ==
           "pinned-places-service: dropped 2 stored pins that break the "
           "rules\n";
  }));
  Expect(Eventually(3000, [&] { return Lines(service.Stored()).size() == 2; }));
}

void TestAConfigServiceRestartLeavesItServing() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw client(service.Socket());
  Expect(client.Hello().has_value());

  service.Command('D');
  const auto answer = client.Ask(PinOf("/while/down"));
  Expect(answer.has_value() && answer->list == List{"/while/down"});
  Expect(!Exists(service.Stored()));

  service.Command('U');
  Expect(Eventually(3000, [&] { return Lines(service.Stored()).size() == 1; }));
  Expect(Lines(service.Stored()) == List{"/while/down"});
}

// ── The end (R21, Q4) ───────────────────────────────────────────────────────

void TestSigtermWaitsForTheConfigThenRemovesTheSocket() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  {
    Raw client(service.Socket());
    Expect(client.Hello().has_value());
    service.Command('D');
    Expect(client.Ask(PinOf("/last")).has_value());
  }

  service.Signal(SIGTERM);
  // The config service is back within the second the service waits.
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  Expect(!Exists(service.Stored()));
  service.Command('U');

  Expect(service.Reaped(3000) == 0);
  Expect(Lines(service.Stored()) == List{"/last"});
  Expect(!Exists(service.Socket()));
}

void TestSigtermThenSighupEndsWithinTwoSeconds() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  // The config service never comes back, so the wait runs its second.
  service.Command('D');

  const Clock::time_point start = Clock::now();
  service.Signal(SIGTERM);
  service.Signal(SIGHUP);

  Expect(service.Reaped(2000) == 0);
  Expect(MillisSince(start) < 2000);
  Expect(!Exists(service.Socket()));
}

// ── The connections (R5, R6, R13 to R17, Q3) ────────────────────────────────

void TestOnlyUidsZeroAndTheAppAreServed() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();

  Expect(WelcomedAs(service.Socket(), 0));
  Expect(WelcomedAs(service.Socket(), kAppUid));
  Expect(!WelcomedAs(service.Socket(), kOtherUid));
  Expect(Eventually(3000, [&] {
    return service.LogText() == "pinned-places-service: uid 4999: refused\n";
  }));
}

void TestAConnectionThatSaysNothingIsEndedAfterFiveSeconds() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw silent(service.Socket());

  const Clock::time_point start = Clock::now();
  Expect(silent.Closed(7000));

  Expect(MillisSince(start) >= 4900);
  Expect(service.LogText() ==
         "pinned-places-service: uid 0: ended the connection: no hello "
         "within 5 seconds\n");
}

void TestAConnectionThatStopsReadingIsEndedAndTheOthersAreServed() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw abusive(service.Socket());
  Expect(abusive.Hello().has_value());

  // It asks and never reads: past 64 answers or what its socket takes, the
  // service ends it.
  const pp::Packet pin = pp::EncodeRequest(PinOf("/a"));
  const pp::Packet unpin = pp::EncodeRequest(UnpinOf("/a"));
  // A full socket is waited out; the end of the connection stops the asking.
  const Clock::time_point start = Clock::now();
  for (int round = 0; round < 30000 && MillisSince(start) < 4000; ++round) {
    while (!abusive.Send(round % 2 == 0 ? pin : unpin) &&
           MillisSince(start) < 4000) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  Expect(abusive.Closed(5000));
  Expect(Eventually(3000, [&] {
    return service.LogText().find(
               "ended the connection: more than 64 "
               "answers or 64 KiB held") != std::string::npos;
  }));

  Raw other(service.Socket());
  Expect(other.Hello().has_value());
}

void TestARequestSentJustBeforeACloseIsApplied() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  {
    Raw leaving(service.Socket());
    Expect(leaving.Hello().has_value());
    Expect(leaving.Send(pp::EncodeRequest(PinOf("/sent/then/gone"))));
  }

  // What it sent is applied, and the service goes on.
  Expect(Eventually(3000, [&] {
    return Lines(service.Stored()) == List{"/sent/then/gone"};
  }));
  Raw other(service.Socket());
  Expect(other.Hello() == List{"/sent/then/gone"});
}

void TestAConnectionThatStoppedReadingIsStillHeard() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Raw deaf(service.Socket());
  Expect(deaf.Hello().has_value());
  deaf.StopReading();

  // The answer to the first goes nowhere; the second is still applied.
  Expect(deaf.Send(pp::EncodeRequest(PinOf("/first"))));
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  Expect(deaf.Send(pp::EncodeRequest(PinOf("/second"))));

  Expect(Eventually(3000, [&] {
    return Lines(service.Stored()) == List{"/first", "/second"};
  }));
  Expect(service.LogText().empty());
}

void TestTheServiceListensAtItsOwnSocket() {
  Expect(svc::OwnSocketPath() ==
         "/virtual/runtime/machine/org.solibre.pinned-places/socket");
}

// jscpd:ignore-start (the same includes and helpers, and the same opening of
// two clients, as the other tests)
void TestAChangeReachesTheOtherClientsListenerQuickly() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Pins first = Pins::Open(kLead, pp::Options{.socket_path = service.Socket()});
  Pins second = Pins::Open(kLead, pp::Options{.socket_path = service.Socket()});
  first.AwaitSynced(Clock::now() + std::chrono::seconds(3));
  second.AwaitSynced(Clock::now() + std::chrono::seconds(3));
  // jscpd:ignore-end
  int heard = 0;
  second.OnChange([&heard](const List &) { ++heard; });

  Expect(first.Pin("/q3").has_value());
  const Clock::time_point start = Clock::now();
  while (heard == 0 && MillisSince(start) < 1000) {
    static_cast<void>(Readable(second.EventFd(), 5));
    second.Dispatch();
  }

  Expect(heard == 1);
  Expect(MillisSince(start) < 100);
  Expect(second.Pinned() == List{"/q3"});
}

// jscpd:ignore-start (the same includes and helpers, and the same opening of
// two clients, as the other tests)
void TestTwoClientsPinningAtOnceEndWithTheSameList() {
  const ScratchTree tree(Scratch());
  Running service(tree);
  service.StartServing();
  Pins first = Pins::Open(kLead, pp::Options{.socket_path = service.Socket()});
  Pins second = Pins::Open(kLead, pp::Options{.socket_path = service.Socket()});
  first.AwaitSynced(Clock::now() + std::chrono::seconds(3));
  second.AwaitSynced(Clock::now() + std::chrono::seconds(3));
  // jscpd:ignore-end

  Expect(first.Pin("/one").has_value());
  Expect(second.Pin("/two").has_value());
  const Clock::time_point start = Clock::now();
  while (MillisSince(start) < 3000 &&
         (first.Pinned().size() != 2 || second.Pinned().size() != 2)) {
    static_cast<void>(Readable(first.EventFd(), 5));
    first.Dispatch();
    second.Dispatch();
  }

  Expect(first.Pinned().size() == 2);
  Expect(first.Pinned() == second.Pinned());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  // A service that has gone fails the write to it, not the whole test.
  std::signal(SIGPIPE, SIG_IGN);
  TestNothingListensUntilTheConfigIsSynced();
  TestAStaleSocketIsReplacedAndAFolderIsRefused();
  TestRequestsAreAnsweredAndRefusedEndToEnd();
  TestFollowAndDropEndToEnd();
  TestAPinIsKeptAcrossARestart();
  TestAHandEditReachesAClientAndIsCleaned();
  TestAConfigServiceRestartLeavesItServing();
  TestSigtermWaitsForTheConfigThenRemovesTheSocket();
  TestSigtermThenSighupEndsWithinTwoSeconds();
  TestOnlyUidsZeroAndTheAppAreServed();
  TestAConnectionThatSaysNothingIsEndedAfterFiveSeconds();
  TestAConnectionThatStopsReadingIsEndedAndTheOthersAreServed();
  TestARequestSentJustBeforeACloseIsApplied();
  TestAConnectionThatStoppedReadingIsStillHeard();
  TestTheServiceListensAtItsOwnSocket();
  TestAChangeReachesTheOtherClientsListenerQuickly();
  TestTwoClientsPinningAtOnceEndWithTheSameList();
  return check_status();
}
