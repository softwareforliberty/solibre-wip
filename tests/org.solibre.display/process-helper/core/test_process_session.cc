// Covers: seat-helper-split R9, R10, R11, R12, R13; desktop R10
//
// The process helper's session against a fake port: the `hello` exchange,
// `claim` first and once, its `ok` and `gone`s, the dispatch of each request,
// `ended` from reaps and from claimed processes that ended, the gate that
// opens only once the reply is sent, and the sweep, which runs only once the
// claim has arrived or after `Stopping()`.
#include "core/process_session.h"

#include <fcntl.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../fake_process_ops.h"
#include "core/messages.h"
#include "helper-common/core/step.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

// The values below are the spec's own: pids, signals and versions.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace processes = solibre::display::protocol::processes;
using solibre::display::FakeProcessOps;
using solibre::display::ProcessesRemainMessage;
using solibre::display::ProcessMessage;
using solibre::display::ProcessSession;
using solibre::display::Step;
using solibre::kit::UniqueFd;

using ProcessStep = Step<ProcessMessage>;

// A session over a fake port, which it borrows.
struct Fixture {
  FakeProcessOps ops;
  ProcessSession session{ops};
};

processes::Claim EmptyClaim() { return {}; }

processes::Claim ClaimOf(std::int32_t worker) {
  processes::Claim claim;
  claim.workers.push_back(processes::Process{worker});
  return claim;
}

// The core's `hello`, and then its claim, which the session wants first.
void Greet(Fixture &fixture) {
  static_cast<void>(fixture.session.Receive(processes::Hello{3, 3}));
}

ProcessStep Claim(Fixture &fixture, processes::Claim claim = EmptyClaim()) {
  Greet(fixture);
  return fixture.session.Receive(std::move(claim));
}

UniqueFd OpenDescriptor() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
}

processes::StartWorker WorkerRequest() {
  processes::StartWorker request;
  request.app = OpenDescriptor();
  request.channel = OpenDescriptor();
  return request;
}

processes::StartBundle BundleRequest() {
  processes::StartBundle request;
  request.root = processes::BundleRoot::kEdition;
  request.folder = "one.app";
  request.entry = "run";
  request.app = OpenDescriptor();
  return request;
}

// The one message a step sends, as the type asked for, or nothing.
template <typename Message>
const Message *Only(const ProcessStep &step) {
  if (step.send.size() != 1) {
    return nullptr;
  }
  return std::get_if<Message>(&step.send.front());
}

void ExpectOk(const ProcessStep &step) {
  const auto *reply = Only<processes::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == processes::ReplyStatus::kOk);
  }
  CHECK(!step.end);
}

void ExpectEnds(const ProcessStep &step) {
  CHECK(step.end);
  CHECK(step.send.empty());
}

void TestBeginSendsTheHelpersHelloFirst() {
  const ProcessStep step = ProcessSession::Begin();
  const auto *hello = Only<processes::Hello>(step);
  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->min_version == processes::kMinVersion);
    CHECK(hello->max_version == processes::kMaxVersion);
  }
}

void TestACommonVersionIsAgreedAndNoCommonVersionEndsTheConnection() {
  Fixture agreed;
  const ProcessStep step = agreed.session.Receive(processes::Hello{1, 7});
  CHECK(step.send.empty());
  CHECK(!step.end);
  Fixture disagreed;
  ExpectEnds(disagreed.session.Receive(processes::Hello{4, 5}));
}

void TestAFirstMessageThatIsNotHelloEndsTheConnection() {
  Fixture fixture;
  ExpectEnds(fixture.session.Receive(EmptyClaim()));
}

void TestASecondHelloEndsTheConnection() {
  Fixture fixture;
  Greet(fixture);
  ExpectEnds(fixture.session.Receive(processes::Hello{3, 3}));
}

void TestTheFirstRequestMustBeAClaim() {
  Fixture fixture;
  Greet(fixture);
  ExpectEnds(fixture.session.Receive(processes::StartTestClient{"One"}));
  CHECK(fixture.ops.Starts().empty());
  Fixture signals;
  Greet(signals);
  ExpectEnds(signals.session.Receive(processes::Signal{5, SIGTERM}));
}

void TestASecondClaimEndsTheConnection() {
  Fixture fixture;
  ExpectOk(Claim(fixture));
  ExpectEnds(fixture.session.Receive(EmptyClaim()));
}

void TestAnEmptyClaimSweepsThenRepliesOk() {
  Fixture fixture;
  ExpectOk(Claim(fixture));
  CHECK(fixture.ops.Sweeps() == 1);
}

void TestAnEmptyClaimSaysWhenProcessesRemain() {
  Fixture fixture;
  fixture.ops.LeaveSomeRemaining();
  const ProcessStep step = Claim(fixture);
  ExpectOk(step);
  CHECK(step.lines == std::vector<std::string>{ProcessesRemainMessage()});
}

// Whether the step's message `at` is an `ended` of how `gone` for `pid`.
bool IsEndedGone(const ProcessStep &step, std::size_t at, std::int32_t pid) {
  if (at >= step.send.size()) {
    return false;
  }
  const auto *ended = std::get_if<processes::Ended>(&step.send.at(at));
  return ended != nullptr && ended->pid == pid &&
         ended->how == processes::EndedHow::kGone && ended->value == 0;
}

void TestAClaimRepliesOkThenEndedGoneForEachDeadPid() {
  Fixture fixture;
  fixture.ops.KeepAlive(41);
  processes::Claim claim;
  claim.workers = {processes::Process{40}, processes::Process{41}};
  claim.apps = {processes::Process{42}};
  const ProcessStep step = Claim(fixture, std::move(claim));
  CHECK(step.send.size() == 3);
  CHECK(std::holds_alternative<processes::Reply>(step.send.front()));
  CHECK(IsEndedGone(step, 1, 40));
  CHECK(IsEndedGone(step, 2, 42));
  CHECK(fixture.ops.Sweeps() == 0);
}

void TestAPidListedTwiceEndsTheConnection() {
  Fixture fixture;
  processes::Claim claim = ClaimOf(40);
  claim.workers.push_back(processes::Process{40});
  ExpectEnds(Claim(fixture, std::move(claim)));
  // The claim arrived, though it was invalid: the end sweeps all the same.
  static_cast<void>(fixture.session.Finish());
  CHECK(fixture.ops.Sweeps() == 1);
}

void TestAStartWorkerGivesItsPidAndLeavesTheGateShut() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  const ProcessStep step = fixture.session.Receive(WorkerRequest());
  const auto *reply = Only<processes::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == processes::ReplyStatus::kOk);
    CHECK(reply->value == 100);
  }
  CHECK(fixture.ops.Released().empty());
  // jscpd:ignore-end
  CHECK(fixture.ops.Abandoned().empty());
}

void TestTheGateOpensOnlyOnceTheReplyIsSent() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(processes::StartTestClient{"One"}));
  fixture.session.Delivered(true);
  CHECK(fixture.ops.Released() == std::vector<std::int32_t>{100});
  CHECK(fixture.ops.Abandoned().empty());
  // Nothing waits any longer: a second call does nothing.
  fixture.session.Delivered(true);
  CHECK(fixture.ops.Released().size() == 1);
}

void TestAReplyThatWasNotSentClosesTheGateUnwritten() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(WorkerRequest()));
  fixture.session.Delivered(false);
  CHECK(fixture.ops.Abandoned() == std::vector<std::int32_t>{100});
  CHECK(fixture.ops.Released().empty());
}

void TestAStartBundleGivesItsPidAndOpensTheGateOnlyOnceTheReplyIsSent() {
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  const ProcessStep step = fixture.session.Receive(BundleRequest());
  const auto *reply = Only<processes::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == processes::ReplyStatus::kOk);
    // jscpd:ignore-end
    CHECK(reply->value == 100);
  }
  CHECK(fixture.ops.Released().empty());
  fixture.session.Delivered(true);
  CHECK(fixture.ops.Released() == std::vector<std::int32_t>{100});
}

void TestAStartBundleThatCannotBeOpenedRepliesItsErrnoAndLeavesNoGate() {
  Fixture fixture;
  fixture.ops.FailOpensWith(ELOOP);
  static_cast<void>(Claim(fixture));
  const ProcessStep step = fixture.session.Receive(BundleRequest());
  const auto *reply = Only<processes::Reply>(step);
  CHECK(reply != nullptr);
  if (reply != nullptr) {
    CHECK(reply->status == processes::ReplyStatus::kError);
    CHECK(reply->value == static_cast<std::uint32_t>(ELOOP));
  }
  fixture.session.Delivered(true);
  CHECK(fixture.ops.Released().empty());
  CHECK(!step.end);
}

void TestARequestThatStartsNothingLeavesNoGateToOpen() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(processes::Signal{9, SIGTERM}));
  fixture.session.Delivered(true);
  CHECK(fixture.ops.Released().empty());
}

void TestASignalIsAnsweredByTheProcesses() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(processes::StartTestClient{"One"}));
  const ProcessStep step =
      fixture.session.Receive(processes::Signal{100, SIGKILL});
  ExpectOk(step);
  CHECK(fixture.ops.Signals().size() == 1);
}

void TestAProcessThisConnectionStartedEndsWithAnEnded() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(processes::StartTestClient{"One"}));
  const ProcessStep step =
      fixture.session.Reaped(100, processes::EndedHow::kKilled, 9);
  const auto *ended = Only<processes::Ended>(step);
  CHECK(ended != nullptr);
  if (ended != nullptr) {
    CHECK(ended->pid == 100);
    CHECK(ended->how == processes::EndedHow::kKilled);
    CHECK(ended->value == 9);
  }
  CHECK(
      fixture.session.Reaped(7, processes::EndedHow::kExited, 0).send.empty());
}

void TestAClaimedProcessThatEndedIsEndedGoneWithValueZero() {
  Fixture fixture;
  fixture.ops.KeepAlive(40);
  static_cast<void>(Claim(fixture, ClaimOf(40)));
  fixture.ops.QueueGone(40);
  const ProcessStep step = fixture.session.GoneClaims();
  const auto *ended = Only<processes::Ended>(step);
  CHECK(ended != nullptr);
  if (ended != nullptr) {
    CHECK(ended->pid == 40);
    CHECK(ended->how == processes::EndedHow::kGone);
    CHECK(ended->value == 0);
  }
  CHECK(fixture.session.GoneClaims().send.empty());
}

void TestFinishSweepsOnceTheClaimHasArrived() {
  Fixture fixture;
  static_cast<void>(Claim(fixture, ClaimOf(40)));
  const ProcessStep step = fixture.session.Finish();
  CHECK(fixture.ops.Sweeps() == 1);
  CHECK(step.lines.empty());
  Fixture remaining;
  remaining.ops.LeaveSomeRemaining();
  static_cast<void>(Claim(remaining, ClaimOf(40)));
  CHECK(remaining.session.Finish().lines ==
        std::vector<std::string>{ProcessesRemainMessage()});
}

void TestFinishBeforeTheClaimSweepsNothing() {
  Fixture fixture;
  Greet(fixture);
  static_cast<void>(fixture.session.Finish());
  CHECK(fixture.ops.Sweeps() == 0);
  Fixture none;
  static_cast<void>(none.session.Finish());
  CHECK(none.ops.Sweeps() == 0);
}

void TestStoppingThenFinishBeforeAnyClaimSweeps() {
  Fixture fixture;
  const ProcessStep stopping = fixture.session.Stopping();
  CHECK(Only<processes::Stopping>(stopping) != nullptr);
  CHECK(fixture.ops.Sweeps() == 0);
  static_cast<void>(fixture.session.Finish());
  CHECK(fixture.ops.Sweeps() == 1);
}

void TestFinishClosesAGateThatStillWaits() {
  Fixture fixture;
  static_cast<void>(Claim(fixture));
  static_cast<void>(fixture.session.Receive(processes::StartTestClient{"One"}));
  static_cast<void>(fixture.session.Finish());
  CHECK(fixture.ops.Abandoned() == std::vector<std::int32_t>{100});
  CHECK(fixture.ops.Released().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestBeginSendsTheHelpersHelloFirst();
  TestACommonVersionIsAgreedAndNoCommonVersionEndsTheConnection();
  TestAFirstMessageThatIsNotHelloEndsTheConnection();
  TestASecondHelloEndsTheConnection();
  TestTheFirstRequestMustBeAClaim();
  TestASecondClaimEndsTheConnection();
  TestAnEmptyClaimSweepsThenRepliesOk();
  TestAnEmptyClaimSaysWhenProcessesRemain();
  TestAClaimRepliesOkThenEndedGoneForEachDeadPid();
  TestAPidListedTwiceEndsTheConnection();
  TestAStartWorkerGivesItsPidAndLeavesTheGateShut();
  TestTheGateOpensOnlyOnceTheReplyIsSent();
  TestAReplyThatWasNotSentClosesTheGateUnwritten();
  TestAStartBundleGivesItsPidAndOpensTheGateOnlyOnceTheReplyIsSent();
  TestAStartBundleThatCannotBeOpenedRepliesItsErrnoAndLeavesNoGate();
  TestARequestThatStartsNothingLeavesNoGateToOpen();
  TestASignalIsAnsweredByTheProcesses();
  TestAProcessThisConnectionStartedEndsWithAnEnded();
  TestAClaimedProcessThatEndedIsEndedGoneWithValueZero();
  TestFinishSweepsOnceTheClaimHasArrived();
  TestFinishBeforeTheClaimSweepsNothing();
  TestStoppingThenFinishBeforeAnyClaimSweeps();
  TestFinishClosesAGateThatStillWaits();
  return check_status();
}
