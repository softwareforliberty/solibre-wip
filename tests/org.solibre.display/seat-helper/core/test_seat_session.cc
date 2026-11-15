// Covers: scene-workers R5, R8, R12, R13, R48
//
// The helper's session against fake ports: the `hello` exchange and version
// agreement, a first message that is not `hello`, the dispatch of each
// request, `opened` through `OpenedOut`, `ended` for this connection's pids
// alone, and R13's actions on the connection's end and on `SIGTERM` whether
// or not a connection is open: end the display processes, then take every
// device back, with the lines to print.
#include "core/seat_session.h"

#include <fcntl.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../fake_ops.h"
#include "../fake_process_ops.h"
#include "protocol/seat.h"
#include "shared/unique_fd.h"

// The values below are the spec's own: errnos, signals and versions.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace seat = solibre::display::protocol::seat;
using solibre::display::FakeOps;
using solibre::display::FakeProcessOps;
using solibre::display::SeatSession;
using solibre::display::Step;
using solibre::display::UniqueFd;

constexpr std::uint32_t kReadWrite = 2;

// The reason text a fake gives, so that a test sees the errno it came from.
std::string ReasonOf(int error) { return "errno " + std::to_string(error); }

// A session over fake ports, which it borrows.
struct Fixture {
  FakeOps devices;
  FakeProcessOps processes;
  SeatSession session{devices, processes, solibre::display::kFakeDevicesFolder,
                      ReasonOf};
};

// The core's `hello`, which the session must be given first.
Step Greet(Fixture &fixture) {
  return fixture.session.Receive(seat::Hello{1, 1});
}

// A request whose step the test does not look at.
void Ask(Fixture &fixture, seat::FromCore &&request) {
  static_cast<void>(fixture.session.Receive(std::move(request)));
}

UniqueFd OpenDescriptor() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
}

// The one message a step sends, as the type asked for, or nothing.
template <typename Message>
const Message *Only(const Step &step) {
  if (step.send.size() != 1) {
    return nullptr;
  }
  return std::get_if<Message>(&step.send.front());
}

void ExpectReply(const Step &step, seat::ReplyStatus status,
                 std::uint32_t value) {
  const auto *reply = Only<seat::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == status);
    CHECK(reply->value == value);
  }
  CHECK(!step.end);
}

void ExpectError(const Step &step, int error) {
  ExpectReply(step, seat::ReplyStatus::kError,
              static_cast<std::uint32_t>(error));
}

void ExpectEnds(const Step &step) {
  CHECK(step.end);
  CHECK(step.send.empty());
}

void TestBeginSendsTheHelpersHelloFirst() {
  const Step step = SeatSession::Begin();
  const auto *hello = Only<seat::Hello>(step);
  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->min_version == seat::kMinVersion);
    CHECK(hello->max_version == seat::kMaxVersion);
  }
  CHECK(!step.end);
}

void TestACommonVersionIsAgreedAndSendsNothing() {
  Fixture fixture;
  const Step step = Greet(fixture);
  CHECK(step.send.empty());
  CHECK(!step.end);
}

void TestAWiderRangeThatIncludesTheHelpersVersionIsAgreed() {
  Fixture fixture;
  const Step step = fixture.session.Receive(seat::Hello{1, 7});
  CHECK(step.send.empty());
  CHECK(!step.end);
}

void TestNoCommonVersionEndsTheConnection() {
  for (const seat::Hello hello : {seat::Hello{2, 3}, seat::Hello{3, 2}}) {
    Fixture fixture;
    ExpectEnds(fixture.session.Receive(hello));
    // It is over: nothing that follows is served.
    ExpectEnds(fixture.session.Receive(seat::Open{kReadWrite, "/x"}));
    CHECK(fixture.devices.Opened().empty());
  }
}

void TestAFirstMessageThatIsNotHelloEndsTheConnection() {
  Fixture fixture;
  ExpectEnds(fixture.session.Receive(
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)}));
  CHECK(fixture.devices.Opened().empty());
  Fixture other;
  ExpectEnds(other.session.Receive(seat::Close{1}));
  Fixture signals;
  ExpectEnds(signals.session.Receive(seat::Signal{100, 15}));
  Fixture starts;
  ExpectEnds(starts.session.Receive(seat::StartApp{"One"}));
  CHECK(starts.processes.Starts().empty());
}

void TestASecondHelloEndsTheConnection() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  ExpectEnds(Greet(fixture));
}

void TestAnOpenGivesOpenedWithTheHandleAndTheDescriptor() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  const Step step = fixture.session.Receive(
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  const auto *opened = Only<seat::OpenedOut>(step);
  CHECK(opened != nullptr);
  if (opened != nullptr) {
    CHECK(opened->handle == 1);
    CHECK(opened->descriptor == solibre::display::kFakeDescriptorBase + 1);
  }
  CHECK(!step.end);
}

void TestARefusedOpenGivesAnErrorReply() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  ExpectError(fixture.session.Receive(seat::Open{kReadWrite, "/etc/passwd"}),
              EACCES);
}

void TestACloseGivesAnOkReplyAndTakesTheDeviceBack() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  ExpectReply(fixture.session.Receive(seat::Close{1}), seat::ReplyStatus::kOk,
              0);
  CHECK(fixture.devices.TakenBack() == std::vector<std::uint32_t>{1});
  ExpectError(fixture.session.Receive(seat::Close{1}), EBADF);
}

void TestAFailedTakeBackOnCloseIsALineAndTheReplyIsStillOk() {
  Fixture fixture;
  fixture.devices.FailTakeBack(1, EPERM);
  static_cast<void>(Greet(fixture));
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  const Step step = fixture.session.Receive(seat::Close{1});
  ExpectReply(step, seat::ReplyStatus::kOk, 0);
  CHECK(step.lines ==
        std::vector<std::string>{"seat-helper: cannot take back device1: "
                                 "errno 1"});
}

void TestAStartWorkerGivesItsPidAndBorrowsNothingAfter() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  seat::StartWorker request{OpenDescriptor(), OpenDescriptor()};
  const int app = request.app.Get();
  const int channel = request.channel.Get();
  const Step step = fixture.session.Receive(std::move(request));
  ExpectReply(step, seat::ReplyStatus::kOk, 100);
  CHECK(fixture.processes.Starts().size() == 1);
  if (fixture.processes.Starts().size() == 1) {
    CHECK(fixture.processes.Starts()[0].fds ==
          (std::vector<int>{app, channel}));
  }
}

void TestAStartAppAndASignalAreDispatchedToTheProcesses() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  ExpectReply(fixture.session.Receive(seat::StartApp{"One"}),
              seat::ReplyStatus::kOk, 100);
  ExpectReply(fixture.session.Receive(seat::Signal{100, 15}),
              seat::ReplyStatus::kOk, 0);
  CHECK(fixture.processes.Signals().size() == 1);
  ExpectError(fixture.session.Receive(seat::Signal{101, 15}), ESRCH);
}

void TestAProcessThisConnectionStartedEndsWithAnEnded() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  Ask(fixture, seat::StartApp{"One"});
  const Step step = fixture.session.Reaped(100, seat::EndedHow::kKilled, 9);
  const auto *ended = Only<seat::Ended>(step);
  CHECK(ended != nullptr);
  if (ended != nullptr) {
    CHECK(ended->pid == 100);
    CHECK(ended->how == seat::EndedHow::kKilled);
    CHECK(ended->value == 9);
  }
  CHECK(!step.end);
}

void TestAProcessThisConnectionDidNotStartSendsNothing() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  const Step step = fixture.session.Reaped(77, seat::EndedHow::kExited, 0);
  CHECK(step.send.empty());
  CHECK(!step.end);
}

void TestFinishEndsTheProcessesBeforeItTakesTheDevicesBack() {
  Fixture fixture;
  static_cast<void>(Greet(fixture));
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeEvent)});
  std::vector<int> sweeps_at_take_back;
  fixture.devices.OnTakeBack([&](std::uint32_t) {
    sweeps_at_take_back.push_back(fixture.processes.Sweeps());
  });
  const Step step = fixture.session.Finish();
  CHECK(fixture.processes.Sweeps() == 1);
  CHECK(sweeps_at_take_back == (std::vector<int>{1, 1}));
  CHECK(fixture.devices.TakenBack() == (std::vector<std::uint32_t>{1, 2}));
  CHECK(step.lines.empty());
  CHECK(step.send.empty());
}

void TestFinishWithNoDevicesStillEndsTheProcesses() {
  Fixture fixture;
  const Step step = fixture.session.Finish();
  CHECK(fixture.processes.Sweeps() == 1);
  CHECK(step.lines.empty());
}

void TestFinishNamesProcessesThatRemainAndEachTakeBackThatFailed() {
  Fixture fixture;
  fixture.processes.LeaveSomeRemaining();
  fixture.devices.FailTakeBack(2, EIO);
  static_cast<void>(Greet(fixture));
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeCard)});
  Ask(fixture,
      seat::Open{kReadWrite, std::string(solibre::display::kFakeEvent)});
  const Step step = fixture.session.Finish();
  CHECK(step.lines == (std::vector<std::string>{
                          "seat-helper: display processes remain after 5 "
                          "seconds",
                          "seat-helper: cannot take back device2: errno 5"}));
  CHECK(fixture.devices.TakenBack() == (std::vector<std::uint32_t>{1, 2}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestBeginSendsTheHelpersHelloFirst();
  TestACommonVersionIsAgreedAndSendsNothing();
  TestAWiderRangeThatIncludesTheHelpersVersionIsAgreed();
  TestNoCommonVersionEndsTheConnection();
  TestAFirstMessageThatIsNotHelloEndsTheConnection();
  TestASecondHelloEndsTheConnection();
  TestAnOpenGivesOpenedWithTheHandleAndTheDescriptor();
  TestARefusedOpenGivesAnErrorReply();
  TestACloseGivesAnOkReplyAndTakesTheDeviceBack();
  TestAFailedTakeBackOnCloseIsALineAndTheReplyIsStillOk();
  TestAStartWorkerGivesItsPidAndBorrowsNothingAfter();
  TestAStartAppAndASignalAreDispatchedToTheProcesses();
  TestAProcessThisConnectionStartedEndsWithAnEnded();
  TestAProcessThisConnectionDidNotStartSendsNothing();
  TestFinishEndsTheProcessesBeforeItTakesTheDevicesBack();
  TestFinishWithNoDevicesStillEndsTheProcesses();
  TestFinishNamesProcessesThatRemainAndEachTakeBackThatFailed();
  return check_status();
}
