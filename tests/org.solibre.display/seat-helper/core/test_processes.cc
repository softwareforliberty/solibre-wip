// Covers: scene-workers R9, R10, R11, R12
//
// The helper's process rules against a fake port: R9's descriptor check and
// its limit of 16, R10's limit, R11's pids and signals, a start's errno, both
// descriptors closed on every error, and `ended` for this connection's pids
// alone.
#include "core/processes.h"

#include <fcntl.h>

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "protocol/seat.h"
#include "shared/unique_fd.h"

// The values below are the spec's own: errnos, signals and the limit.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace seat = solibre::display::protocol::seat;
using solibre::display::Processes;
using solibre::display::Program;
using solibre::display::UniqueFd;

// One start the fake was asked for.
struct StartCall {
  Program program = Program::kWorker;
  std::vector<int> fds;
  std::string argument;
};

class FakeProcessOps : public solibre::display::ProcessOps {
 public:
  [[nodiscard]] bool IsConnectedSeqpacket(int fd) override {
    return fd != not_a_socket_;
  }

  [[nodiscard]] std::expected<std::int32_t, int> Start(
      Program program, std::span<const int> fds,
      std::string_view argument) override {
    starts_.push_back(StartCall{program,
                                std::vector<int>(fds.begin(), fds.end()),
                                std::string(argument)});
    if (start_error_ != 0) {
      return std::unexpected(start_error_);
    }
    return next_pid_++;
  }

  [[nodiscard]] std::expected<void, int> Signal(std::int32_t pid,
                                                int signal) override {
    signals_.emplace_back(pid, signal);
    if (signal_error_ != 0) {
      return std::unexpected(signal_error_);
    }
    return {};
  }

  void RejectAsASocket(int fd) { not_a_socket_ = fd; }
  void FailStartsWith(int error) { start_error_ = error; }
  void FailSignalsWith(int error) { signal_error_ = error; }
  [[nodiscard]] const std::vector<StartCall> &Starts() const { return starts_; }
  [[nodiscard]] const std::vector<std::pair<std::int32_t, int>> &Signals()
      const {
    return signals_;
  }

 private:
  int not_a_socket_ = -2;
  int start_error_ = 0;
  int signal_error_ = 0;
  std::int32_t next_pid_ = 100;
  std::vector<StartCall> starts_;
  std::vector<std::pair<std::int32_t, int>> signals_;
};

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
  return processes.Handle(std::move(request.message));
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

seat::Reply StartApp(Processes &processes, std::string title = "One") {
  return processes.Handle(seat::StartApp{std::move(title)});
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

void TestASeventeenthWorkerGivesEagainAndAnEndedOneMakesRoom() {
  FakeProcessOps ops;
  Processes processes(ops);
  for (std::uint32_t worker = 0; worker < 16; ++worker) {
    WorkerRequest request = MakeWorkerRequest();
    ExpectReply(StartWorker(processes, request), seat::ReplyStatus::kOk,
                100 + worker);
  }
  WorkerRequest refused = MakeWorkerRequest();
  ExpectError(StartWorker(processes, refused), EAGAIN);
  CHECK(ops.Starts().size() == 16);
  CHECK(!IsOpen(refused.app));
  CHECK(!IsOpen(refused.channel));
  CHECK(processes.Ended(100, seat::EndedHow::kExited, 0).has_value());
  WorkerRequest later = MakeWorkerRequest();
  ExpectReply(StartWorker(processes, later), seat::ReplyStatus::kOk, 116);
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

void TestAnAppStartsWithItsTitleAndNoDescriptors() {
  FakeProcessOps ops;
  Processes processes(ops);
  ExpectReply(StartApp(processes, "Solibre"), seat::ReplyStatus::kOk, 100);
  CHECK(ops.Starts().size() == 1);
  if (ops.Starts().size() == 1) {
    CHECK(ops.Starts()[0].program == Program::kTestClient);
    CHECK(ops.Starts()[0].fds.empty());
    CHECK(ops.Starts()[0].argument == "Solibre");
  }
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
    ExpectReply(
        processes.Handle(seat::Signal{100, static_cast<std::uint8_t>(signal)}),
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
  ExpectReply(processes.Handle(seat::Signal{100, SIGTERM}),
              seat::ReplyStatus::kOk, 0);
}

void TestAPidNotStartedHereGivesEsrchAndSendsNothing() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ExpectError(processes.Handle(seat::Signal{101, SIGTERM}), ESRCH);
  CHECK(ops.Signals().empty());
}

void TestAPidReportedEndedGivesEsrch() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  CHECK(processes.Ended(100, seat::EndedHow::kKilled, 9).has_value());
  ExpectError(processes.Handle(seat::Signal{100, SIGTERM}), ESRCH);
}

void TestAnotherSignalGivesEinvalAndSendsNothing() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ExpectError(processes.Handle(seat::Signal{100, SIGHUP}), EINVAL);
  CHECK(ops.Signals().empty());
}

void TestAFailedSignalGivesItsErrno() {
  FakeProcessOps ops;
  Processes processes(ops);
  StartApp(processes);
  ops.FailSignalsWith(EPERM);
  ExpectError(processes.Handle(seat::Signal{100, SIGKILL}), EPERM);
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWorkerStartsWithItsTwoDescriptorsInOrder();
  TestBothDescriptorsAreClosedAfterAStart();
  TestADescriptorThatIsNotASeqpacketSocketGivesEinval();
  TestASeventeenthWorkerGivesEagainAndAnEndedOneMakesRoom();
  TestAFailedWorkerStartGivesItsErrnoAndClosesBoth();
  TestAnAppStartsWithItsTitleAndNoDescriptors();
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
  return check_status();
}
