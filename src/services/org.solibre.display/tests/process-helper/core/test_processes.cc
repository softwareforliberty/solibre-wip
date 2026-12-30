// Covers: seat-helper-split R9, R10, R11, R12, R13; scene-workers R9, R10, R11,
// R12; desktop R10, R11, R12
//
// The process helper's rules against a fake port: the descriptor check and the
// limit of 16, which claims count in, the pids and signals, a start's errno,
// both descriptors closed on every error, `ended` for this connection's pids
// alone, R10's claim (both lists empty, a pid listed twice, `gone` for a dead
// pid), the pid whose gate waits after a start, and the sweep.
#include "core/processes.h"

#include <fcntl.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../fake_process_ops.h"
#include "core/messages.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

// The values below are the spec's own: errnos, signals and the limit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace seat = solibre::display::protocol::processes;
using solibre::display::FakeProcessOps;
using solibre::display::OpenCall;
using solibre::display::Processes;
using solibre::display::ProcessesRemainMessage;
using solibre::display::Program;
using solibre::display::StartCall;
using solibre::display::Sweep;
using solibre::kit::UniqueFd;

UniqueFd OpenDescriptor() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
}

bool IsOpen(int fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD) != -1;
}

// A start-worker request, and the numbers of its two descriptors.
struct WorkerRequest {
  seat::StartWorker message;
  int app = -1;
  int channel = -1;
};

WorkerRequest MakeWorkerRequest() {
  WorkerRequest request;
  request.message.app = OpenDescriptor();
  request.message.channel = OpenDescriptor();
  request.app = request.message.app.Get();
  request.channel = request.message.channel.Get();
  return request;
}

seat::Reply StartWorker(Processes &processes, WorkerRequest &request) {
  return processes.Handle(std::move(request.message)).reply;
}

void ExpectReply(const seat::Reply &reply, seat::ReplyStatus status,
                 std::uint32_t value) {
  CHECK(reply.status == status);
  CHECK(reply.value == value);
}

void ExpectError(const seat::Reply &reply, int error) {
  ExpectReply(reply, seat::ReplyStatus::kError,
              static_cast<std::uint32_t>(error));
}

// A start-desktop request, and the number of its descriptor.
struct DesktopRequest {
  seat::StartDesktop message;
  int app = -1;
};

DesktopRequest MakeDesktopRequest() {
  DesktopRequest request;
  request.message.app = OpenDescriptor();
  request.app = request.message.app.Get();
  return request;
}

seat::Reply StartDesktop(Processes &processes, DesktopRequest &request) {
  return processes.Handle(std::move(request.message)).reply;
}

seat::Reply StartApp(Processes &processes, std::string title = "One") {
  return processes.Handle(seat::StartTestClient{std::move(title)}).reply;
}

// A start-bundle request of the folder and entry, and its descriptor's number.
struct BundleRequest {
  seat::StartBundle message;
  int app = -1;
};

BundleRequest MakeBundleRequest(std::string folder = "one.app",
                                std::string entry = "one") {
  BundleRequest request;
  request.message.root = seat::BundleRoot::kMachine;
  request.message.folder = std::move(folder);
  request.message.entry = std::move(entry);
  request.message.app = OpenDescriptor();
  request.app = request.message.app.Get();
  return request;
}

seat::Reply StartBundle(Processes &processes, BundleRequest &request) {
  return processes.Handle(std::move(request.message)).reply;
}

void TestAWorkerStartsWithItsTwoDescriptorsInOrder() {
  FakeProcessOps ops;
  Processes processes(ops);
  WorkerRequest request = MakeWorkerRequest();
  ExpectReply(StartWorker(processes, request), seat::ReplyStatus::kOk, 100);
  CHECK(ops.Starts().size() == 1);
  if (ops.Starts().size() == 1) {
    CHECK(ops.Starts()[0].program == Program::kWorker);
    CHECK(ops.Starts()[0].fds ==
          (std::vector<int>{request.app, request.channel}));
    CHECK(ops.Starts()[0].argument.empty());
  }
}

void TestBothDescriptorsAreClosedAfterAStart() {
  FakeProcessOps ops;
  Processes processes(ops);
  WorkerRequest request = MakeWorkerRequest();
  StartWorker(processes, request);
  CHECK(!IsOpen(request.app));
  CHECK(!IsOpen(request.channel));
}

void TestADescriptorThatIsNotASeqpacketSocketGivesEinval() {
  for (const bool first : {true, false}) {
    FakeProcessOps ops;
    Processes processes(ops);
    WorkerRequest request = MakeWorkerRequest();
    ops.RejectAsASocket(first ? request.app : request.channel);
    ExpectError(StartWorker(processes, request), EINVAL);
    CHECK(ops.Starts().empty());
    CHECK(!IsOpen(request.app));
    CHECK(!IsOpen(request.channel));
  }
}

void TestAEighteenthWorkerGivesEagainAndAnEndedOneMakesRoom() {
  FakeProcessOps ops;
  Processes processes(ops);
  for (std::uint32_t worker = 0; worker < 17; ++worker) {
    WorkerRequest request = MakeWorkerRequest();
    ExpectReply(StartWorker(processes, request), seat::ReplyStatus::kOk,
                100 + worker);
  }
  WorkerRequest refused = MakeWorkerRequest();
  ExpectError(StartWorker(processes, refused), EAGAIN);
  CHECK(ops.Starts().size() == 17);
  CHECK(!IsOpen(refused.app));
  CHECK(!IsOpen(refused.channel));
  CHECK(processes.Ended(100, seat::EndedHow::kExited, 0).has_value());
  WorkerRequest later = MakeWorkerRequest();
  ExpectReply(StartWorker(processes, later), seat::ReplyStatus::kOk, 117);
}

void TestAFailedWorkerStartGivesItsErrnoAndClosesBoth() {
  FakeProcessOps ops;
  ops.FailStartsWith(ENOMEM);
  Processes processes(ops);
  WorkerRequest request = MakeWorkerRequest();
  ExpectError(StartWorker(processes, request), ENOMEM);
  CHECK(!IsOpen(request.app));
  CHECK(!IsOpen(request.channel));
  CHECK(!processes.Ended(100, seat::EndedHow::kExited, 0).has_value());
}

// Covers: desktop R11
void TestTheDesktopStartsWithItsOneDescriptorAndNoArgumentOrImage() {
  FakeProcessOps ops;
  Processes processes(ops);
  DesktopRequest request = MakeDesktopRequest();
  ExpectReply(StartDesktop(processes, request), seat::ReplyStatus::kOk, 100);
  CHECK(ops.Starts() == (std::vector<StartCall>{
                            {Program::kDesktop, false, {request.app}, ""}}));
  CHECK(!IsOpen(request.app));
}

// Covers: desktop R11
void TestASecondDesktopGivesEbusyWhileOneRunsAndOneMayStartOnceItEnded() {
  FakeProcessOps ops;
  Processes processes(ops);
  DesktopRequest first = MakeDesktopRequest();
  CHECK(StartDesktop(processes, first).status == seat::ReplyStatus::kOk);
  DesktopRequest second = MakeDesktopRequest();
  ExpectError(StartDesktop(processes, second), EBUSY);
  CHECK(!IsOpen(second.app));
  CHECK(ops.Starts().size() == 1);
  CHECK(processes.Ended(100, seat::EndedHow::kExited, 0).has_value());
  DesktopRequest third = MakeDesktopRequest();
  ExpectReply(StartDesktop(processes, third), seat::ReplyStatus::kOk, 101);
}

// Covers: desktop R11
void TestADesktopDescriptorThatIsNoSeqpacketSocketGivesEinval() {
  FakeProcessOps ops;
  Processes processes(ops);
  DesktopRequest request = MakeDesktopRequest();
  ops.RejectAsASocket(request.app);
  ExpectError(StartDesktop(processes, request), EINVAL);
  CHECK(ops.Starts().empty());
  // Nothing is held: a desktop may start.
  ops.RejectAsASocket(-2);
  DesktopRequest next = MakeDesktopRequest();
  CHECK(StartDesktop(processes, next).status == seat::ReplyStatus::kOk);
}

// Covers: desktop R11
void TestTheDesktopIsApartFromTheWorkersAndTheAppsAndItsPidCanBeSignalled() {
  FakeProcessOps ops;
  Processes processes(ops);
  for (int worker = 0; worker < 16; ++worker) {
    WorkerRequest request = MakeWorkerRequest();
    CHECK(StartWorker(processes, request).status == seat::ReplyStatus::kOk);
  }
  for (int app = 0; app < 16; ++app) {
    CHECK(StartApp(processes).status == seat::ReplyStatus::kOk);
  }
  DesktopRequest desktop = MakeDesktopRequest();
  ExpectReply(StartDesktop(processes, desktop), seat::ReplyStatus::kOk, 132);
  // The desktop's worker is the 17th.
  WorkerRequest seventeenth = MakeWorkerRequest();
  CHECK(StartWorker(processes, seventeenth).status == seat::ReplyStatus::kOk);
  WorkerRequest eighteenth = MakeWorkerRequest();
  ExpectError(StartWorker(processes, eighteenth), EAGAIN);
  ExpectReply(processes.Handle(seat::Signal{.pid = 132, .signal = SIGTERM}),
              seat::ReplyStatus::kOk, 0);
}

// Covers: desktop R10, R12
void TestATestClientStartsWithItsTitleAsItsArgumentAndNoImage() {
  FakeProcessOps ops;
  Processes processes(ops);
  ExpectReply(StartApp(processes, "Solibre"), seat::ReplyStatus::kOk, 100);
  CHECK(ops.Starts() ==
        (std::vector<StartCall>{{Program::kTestClient, false, {}, "Solibre"}}));
  CHECK(ops.Opens().empty());
}

// Covers: desktop R10
void TestABundleStartsItsOpenedEntryWithItsDescriptorAndNoArgument() {
  FakeProcessOps ops;
  Processes processes(ops);
  BundleRequest request = MakeBundleRequest("one.app", "run");
  ExpectReply(StartBundle(processes, request), seat::ReplyStatus::kOk, 100);
  CHECK(ops.Opens() == (std::vector<OpenCall>{
                           {seat::BundleRoot::kMachine, "one.app", "run"}}));
  CHECK(ops.Starts() ==
        (std::vector<StartCall>{{Program::kApp, true, {request.app}, ""}}));
  CHECK(!IsOpen(request.app));
}

// Covers: desktop R10
void TestABundleNameThatIsNotOneSegmentGivesEinvalBeforeAnythingIsOpened() {
  const std::vector<std::pair<std::string, std::string>> names{
      {"one", "run"},     {"one.app/", "run"}, {"..", "run"},
      {"a/b.app", "run"}, {"one.app", "."},    {"one.app", ".."},
      {"one.app", "a/b"}, {"one.app", "/x"}};
  for (const auto &[folder, entry] : names) {
    FakeProcessOps ops;
    Processes processes(ops);
    BundleRequest request = MakeBundleRequest(folder, entry);
    ExpectError(StartBundle(processes, request), EINVAL);
    CHECK(ops.Opens().empty());
    CHECK(ops.Starts().empty());
    CHECK(!IsOpen(request.app));
  }
}

// Covers: desktop R10
void TestABundleDescriptorThatIsNoSeqpacketSocketGivesEinval() {
  FakeProcessOps ops;
  Processes processes(ops);
  BundleRequest request = MakeBundleRequest();
  ops.RejectAsASocket(request.app);
  ExpectError(StartBundle(processes, request), EINVAL);
  CHECK(ops.Starts().empty());
  CHECK(!IsOpen(request.app));
}

// Covers: desktop R10
void TestAnEntryThatCannotBeOpenedGivesItsErrnoAndStartsNothing() {
  for (const int error : {ELOOP, ENOENT, EACCES}) {
    FakeProcessOps ops;
    ops.FailOpensWith(error);
    Processes processes(ops);
    BundleRequest request = MakeBundleRequest();
    ExpectError(StartBundle(processes, request), error);
    CHECK(ops.Starts().empty());
    CHECK(!IsOpen(request.app));
    // Nothing is held: sixteen more starts fit.
    ops.FailOpensWith(0);
    for (int app = 0; app < 16; ++app) {
      BundleRequest next = MakeBundleRequest();
      CHECK(StartBundle(processes, next).status == seat::ReplyStatus::kOk);
    }
  }
}

// Covers: desktop R10
void TestASeventeenthBundleGivesEagainAndClosesItsDescriptor() {
  FakeProcessOps ops;
  Processes processes(ops);
  for (int app = 0; app < 16; ++app) {
    BundleRequest request = MakeBundleRequest();
    CHECK(StartBundle(processes, request).status == seat::ReplyStatus::kOk);
  }
  BundleRequest refused = MakeBundleRequest();
  ExpectError(StartBundle(processes, refused), EAGAIN);
  CHECK(!IsOpen(refused.app));
  CHECK(ops.Starts().size() == 16);
}

// Covers: desktop R10
void TestABundleStartLeavesItsPidWaitingAtItsGate() {
  FakeProcessOps ops;
  Processes processes(ops);
  BundleRequest request = MakeBundleRequest();
  const solibre::display::Started started =
      processes.Handle(std::move(request.message));
  CHECK(started.waiting == std::optional<std::int32_t>(100));
}

void TestASeventeenthAppGivesEagainApartFromTheWorkers() {
  FakeProcessOps ops;
  Processes processes(ops);
  for (int worker = 0; worker < 16; ++worker) {
    WorkerRequest request = MakeWorkerRequest();
    StartWorker(processes, request);
  }
  for (int app = 0; app < 16; ++app) {
    CHECK(StartApp(processes).status == seat::ReplyStatus::kOk);
  }
  ExpectError(StartApp(processes), EAGAIN);
  CHECK(ops.Starts().size() == 32);
}

void TestAFailedAppStartGivesItsErrno() {
  FakeProcessOps ops;
  ops.FailStartsWith(EAGAIN + 1);
  Processes processes(ops);
  ExpectError(StartApp(processes), EAGAIN + 1);
}

void TestASignalToAStartedPidIsSentAsGiven() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  for (const int signal : {SIGTERM, SIGKILL}) {
    ExpectReply(processes.Handle(seat::Signal{
                    .pid = 100, .signal = static_cast<std::uint8_t>(signal)}),
                seat::ReplyStatus::kOk, 0);
  }
  CHECK(ops.Signals().size() == 2);
  if (ops.Signals().size() == 2) {
    CHECK(ops.Signals()[0] == std::make_pair(std::int32_t{100}, SIGTERM));
    CHECK(ops.Signals()[1] == std::make_pair(std::int32_t{100}, SIGKILL));
  }
}

void TestAWorkersPidCanBeSignalledToo() {
  FakeProcessOps ops;
  Processes processes(ops);
  WorkerRequest request = MakeWorkerRequest();
  StartWorker(processes, request);
  ExpectReply(processes.Handle(seat::Signal{.pid = 100, .signal = SIGTERM}),
              seat::ReplyStatus::kOk, 0);
}

void TestAPidNotStartedHereGivesEsrchAndSendsNothing() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ExpectError(processes.Handle(seat::Signal{.pid = 101, .signal = SIGTERM}),
              ESRCH);
  CHECK(ops.Signals().empty());
}

void TestAPidReportedEndedGivesEsrch() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  CHECK(processes.Ended(100, seat::EndedHow::kKilled, 9).has_value());
  ExpectError(processes.Handle(seat::Signal{.pid = 100, .signal = SIGTERM}),
              ESRCH);
}

void TestAnotherSignalGivesEinvalAndSendsNothing() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ExpectError(processes.Handle(seat::Signal{.pid = 100, .signal = SIGHUP}),
              EINVAL);
  CHECK(ops.Signals().empty());
}

void TestAFailedSignalGivesItsErrno() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ops.FailSignalsWith(EPERM);
  ExpectError(processes.Handle(seat::Signal{.pid = 100, .signal = SIGKILL}),
              EPERM);
}

void TestEndedIsGivenOnceForEachPidTheConnectionStarted() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  const std::optional<seat::Ended> ended =
      processes.Ended(100, seat::EndedHow::kKilled, 9);
  CHECK(ended.has_value());
  if (ended) {
    CHECK(ended->pid == 100);
    CHECK(ended->how == seat::EndedHow::kKilled);
    CHECK(ended->value == 9);
  }
  CHECK(!processes.Ended(100, seat::EndedHow::kKilled, 9).has_value());
}

void TestEndedIsNothingForAPidThisConnectionDidNotStart() {
  FakeProcessOps ops;
  Processes processes(ops);
  CHECK(!processes.Ended(7, seat::EndedHow::kExited, 0).has_value());
}

// A claim of these worker pids, these app pids and these desktop pids.
seat::Claim MakeClaim(const std::vector<std::int32_t> &workers,
                      const std::vector<std::int32_t> &apps = {},
                      const std::vector<std::int32_t> &desktop = {}) {
  seat::Claim claim;
  for (const std::int32_t pid : workers) {
    claim.workers.push_back(seat::Process{pid});
  }
  for (const std::int32_t pid : apps) {
    claim.apps.push_back(seat::Process{pid});
  }
  for (const std::int32_t pid : desktop) {
    claim.desktop.push_back(seat::Process{pid});
  }
  return claim;
}

void TestAClaimOfBothEmptyListsSweepsAndClaimsNothing() {
  FakeProcessOps ops;
  Processes processes(ops);
  const solibre::display::Claimed claimed = processes.Handle(MakeClaim({}));
  CHECK(ops.Sweeps() == 1);
  CHECK(!claimed.invalid);
  CHECK(claimed.gone.empty());
  CHECK(claimed.lines.empty());
  CHECK(ops.Claims().empty());
  ExpectReply(claimed.reply, seat::ReplyStatus::kOk, 0);
}

void TestAClaimOfBothEmptyListsGivesTheLineWhenProcessesRemain() {
  FakeProcessOps ops;
  ops.LeaveSomeRemaining();
  Processes processes(ops);
  const solibre::display::Claimed claimed = processes.Handle(MakeClaim({}));
  CHECK(claimed.lines == std::vector<std::string>{ProcessesRemainMessage()});
  ExpectReply(claimed.reply, seat::ReplyStatus::kOk, 0);
}

// Covers: desktop R11
void TestAClaimWithOnlyADesktopPidSweepsNothing() {
  FakeProcessOps ops;
  ops.KeepAlive(40);
  Processes processes(ops);
  static_cast<void>(processes.Handle(MakeClaim({}, {}, {40})));
  CHECK(ops.Sweeps() == 0);
  CHECK(ops.Claims().size() == 1);
}

void TestAClaimWithAPidSweepsNothing() {
  FakeProcessOps ops;
  ops.KeepAlive(40);
  Processes processes(ops);
  static_cast<void>(processes.Handle(MakeClaim({40})));
  CHECK(ops.Sweeps() == 0);
}

void TestEachListedPidIsClaimedAsItsListsProgram() {
  FakeProcessOps ops;
  ops.KeepAlive(40);
  ops.KeepAlive(41);
  Processes processes(ops);
  ops.KeepAlive(42);
  const solibre::display::Claimed claimed =
      processes.Handle(MakeClaim({40}, {41}, {42}));
  CHECK(claimed.gone.empty());
  CHECK(!claimed.invalid);
  CHECK(ops.Claims().size() == 3);
  if (ops.Claims().size() == 3) {
    CHECK(ops.Claims()[0] ==
          std::make_pair(std::int32_t{40}, Program::kWorker));
    CHECK(ops.Claims()[1] == std::make_pair(std::int32_t{41}, Program::kApp));
    CHECK(ops.Claims()[2] ==
          std::make_pair(std::int32_t{42}, Program::kDesktop));
  }
}

void TestADeadPidIsGoneAndALivePidIsHeld() {
  FakeProcessOps ops;
  ops.KeepAlive(41);
  Processes processes(ops);
  const solibre::display::Claimed claimed =
      processes.Handle(MakeClaim({40, 41}));
  CHECK(claimed.gone == std::vector<std::int32_t>{40});
  // The live pid counts as started here: it can be signalled and it ends.
  ExpectReply(processes.Handle(seat::Signal{.pid = 41, .signal = SIGTERM}),
              seat::ReplyStatus::kOk, 0);
  ExpectError(processes.Handle(seat::Signal{.pid = 40, .signal = SIGTERM}),
              ESRCH);
  CHECK(processes.Ended(41, seat::EndedHow::kGone, 0).has_value());
  CHECK(!processes.Ended(40, seat::EndedHow::kGone, 0).has_value());
}

void TestAPidListedTwiceIsInvalidAndClaimedOnce() {
  for (const seat::Claim &claim :
       {MakeClaim({40, 40}), MakeClaim({}, {41, 41}), MakeClaim({42}, {42}),
        MakeClaim({}, {43}, {43})}) {
    FakeProcessOps ops;
    ops.KeepAlive(40);
    ops.KeepAlive(41);
    ops.KeepAlive(42);
    ops.KeepAlive(43);
    Processes processes(ops);
    CHECK(processes.Handle(claim).invalid);
    CHECK(ops.Claims().size() == 1);
    CHECK(ops.Sweeps() == 0);
  }
}

void TestClaimedPidsCountInTheLimitOfSeventeenWorkers() {
  FakeProcessOps ops;
  std::vector<std::int32_t> pids;
  for (std::int32_t pid = 40; pid < 57; ++pid) {
    ops.KeepAlive(pid);
    pids.push_back(pid);
  }
  Processes processes(ops);
  CHECK(processes.Handle(MakeClaim(pids)).gone.empty());
  WorkerRequest refused = MakeWorkerRequest();
  ExpectError(StartWorker(processes, refused), EAGAIN);
  // The apps' limit is apart from the workers'.
  CHECK(StartApp(processes).status == seat::ReplyStatus::kOk);
  CHECK(processes.Ended(40, seat::EndedHow::kGone, 0).has_value());
  WorkerRequest later = MakeWorkerRequest();
  CHECK(StartWorker(processes, later).status == seat::ReplyStatus::kOk);
}

void TestAStartLeavesItsPidWaitingAtItsGate() {
  FakeProcessOps ops;
  Processes processes(ops);
  WorkerRequest request = MakeWorkerRequest();
  const solibre::display::Started worker =
      processes.Handle(std::move(request.message));
  CHECK(worker.waiting == std::optional<std::int32_t>(100));
  const solibre::display::Started app =
      processes.Handle(seat::StartTestClient{"One"});
  CHECK(app.waiting == std::optional<std::int32_t>(101));
  // Starting opens no gate: the session does, once the reply is sent.
  CHECK(ops.Released().empty());
  CHECK(ops.Abandoned().empty());
}

void TestARefusedStartLeavesNothingWaiting() {
  FakeProcessOps ops;
  ops.FailStartsWith(ENOMEM);
  Processes processes(ops);
  CHECK(!processes.Handle(seat::StartTestClient{"One"}).waiting.has_value());
  FakeProcessOps other;
  Processes strict(other);
  WorkerRequest request = MakeWorkerRequest();
  other.RejectAsASocket(request.app);
  CHECK(!strict.Handle(std::move(request.message)).waiting.has_value());
}

void TestSweepIsOneSweepAndGivesTheLineOnlyWhenSomeRemain() {
  FakeProcessOps ops;
  CHECK(Sweep(ops).empty());
  CHECK(ops.Sweeps() == 1);
  ops.LeaveSomeRemaining();
  CHECK(Sweep(ops) == std::vector<std::string>{ProcessesRemainMessage()});
  CHECK(ops.Sweeps() == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWorkerStartsWithItsTwoDescriptorsInOrder();
  TestBothDescriptorsAreClosedAfterAStart();
  TestADescriptorThatIsNotASeqpacketSocketGivesEinval();
  TestAEighteenthWorkerGivesEagainAndAnEndedOneMakesRoom();
  TestTheDesktopStartsWithItsOneDescriptorAndNoArgumentOrImage();
  TestASecondDesktopGivesEbusyWhileOneRunsAndOneMayStartOnceItEnded();
  TestADesktopDescriptorThatIsNoSeqpacketSocketGivesEinval();
  TestTheDesktopIsApartFromTheWorkersAndTheAppsAndItsPidCanBeSignalled();
  TestAFailedWorkerStartGivesItsErrnoAndClosesBoth();
  TestATestClientStartsWithItsTitleAsItsArgumentAndNoImage();
  TestABundleStartsItsOpenedEntryWithItsDescriptorAndNoArgument();
  TestABundleNameThatIsNotOneSegmentGivesEinvalBeforeAnythingIsOpened();
  TestABundleDescriptorThatIsNoSeqpacketSocketGivesEinval();
  TestAnEntryThatCannotBeOpenedGivesItsErrnoAndStartsNothing();
  TestASeventeenthBundleGivesEagainAndClosesItsDescriptor();
  TestABundleStartLeavesItsPidWaitingAtItsGate();
  TestASeventeenthAppGivesEagainApartFromTheWorkers();
  TestAFailedAppStartGivesItsErrno();
  TestASignalToAStartedPidIsSentAsGiven();
  TestAWorkersPidCanBeSignalledToo();
  TestAPidNotStartedHereGivesEsrchAndSendsNothing();
  TestAPidReportedEndedGivesEsrch();
  TestAnotherSignalGivesEinvalAndSendsNothing();
  TestAFailedSignalGivesItsErrno();
  TestEndedIsGivenOnceForEachPidTheConnectionStarted();
  TestEndedIsNothingForAPidThisConnectionDidNotStart();
  TestAClaimOfBothEmptyListsSweepsAndClaimsNothing();
  TestAClaimOfBothEmptyListsGivesTheLineWhenProcessesRemain();
  TestAClaimWithAPidSweepsNothing();
  TestAClaimWithOnlyADesktopPidSweepsNothing();
  TestEachListedPidIsClaimedAsItsListsProgram();
  TestADeadPidIsGoneAndALivePidIsHeld();
  TestAPidListedTwiceIsInvalidAndClaimedOnce();
  TestClaimedPidsCountInTheLimitOfSeventeenWorkers();
  TestAStartLeavesItsPidWaitingAtItsGate();
  TestARefusedStartLeavesNothingWaiting();
  TestSweepIsOneSweepAndGivesTheLineOnlyWhenSomeRemain();
  return check_status();
}
