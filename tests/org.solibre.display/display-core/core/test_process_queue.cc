// Covers: seat-helper-split R19
//
// The requests the core holds for the process helper: held until the claim's
// reply, then sent in order, answered in the order they were sent, closed with
// their descriptors when answered, and sent again in their first order after
// each connection that ended before its answers, however many.
#include "core/process_queue.h"

#include <fcntl.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/windows.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

// The ids are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::HeldRequest;
using solibre::display::ProcessPurpose;
using solibre::display::ProcessQueue;
using solibre::display::SignalsWorker;
using solibre::display::StartAppRequest;
using solibre::display::StartsApp;
using solibre::display::StartsWorker;
using solibre::display::StartWorkerRequest;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;

UniqueFd Open() {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return UniqueFd(::open("/dev/null", O_RDONLY | O_CLOEXEC));
}

bool IsOpen(int fd) {
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD) != -1;
}

// The worker a purpose names, or 0 for another kind.
solibre::display::WorkerId WorkerOf(const ProcessPurpose &purpose) {
  const auto *worker = std::get_if<StartsWorker>(&purpose);
  return worker != nullptr ? worker->worker : 0;
}

// The worker the oldest answered request was for, or 0.
solibre::display::WorkerId AnsweredWorker(ProcessQueue &queue) {
  const auto purpose = queue.Answered();
  return purpose ? WorkerOf(*purpose) : 0;
}

// Adds a start of the worker `id`, held.
void AddStart(ProcessQueue &queue, solibre::display::WorkerId id) {
  Expect(!queue.Add(StartsWorker{id}, StartWorkerRequest{Open(), Open()}));
}

// The workers of the requests `Claimed` gave, in order.
std::vector<solibre::display::WorkerId> Workers(
    const std::vector<const HeldRequest *> &sent) {
  std::vector<solibre::display::WorkerId> ids;
  ids.reserve(sent.size());
  for (const HeldRequest *request : sent) {
    ids.push_back(WorkerOf(request->purpose));
  }
  return ids;
}

void TestARequestIsHeldUntilTheClaimIsAnswered() {
  ProcessQueue queue;
  AddStart(queue, 1);
  AddStart(queue, 2);
  Expect(queue.Waiting() == 0);
  queue.Connected();
  AddStart(queue, 3);
  Expect(queue.Waiting() == 0);
  Expect(Workers(queue.Claimed()) == (std::vector<std::uint32_t>{1, 2, 3}));
  Expect(queue.Waiting() == 3);
}

void TestARequestAfterTheClaimIsSentAtOnce() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  Expect(queue.Add(StartsApp{4}, StartAppRequest{"One"}));
  Expect(queue.Waiting() == 1);
  const auto *app = std::get_if<StartAppRequest>(&queue.Newest().request);
  Expect(app != nullptr && app->title == "One");
}

// Covers: toolkit-demo R6
void TestAnAppRequestKeepsItsProgramAndItsTitle() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  Expect(queue.Add(
      StartsApp{0},
      StartAppRequest{
          "", solibre::display::protocol::processes::AppProgram::kDemo}));
  const auto *app = std::get_if<StartAppRequest>(&queue.Newest().request);
  Expect(app != nullptr && app->title.empty());
  Expect(app != nullptr &&
         app->program ==
             solibre::display::protocol::processes::AppProgram::kDemo);
}

void TestRepliesAreMatchedToRequestsInTheOrderTheyWereSent() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  Expect(queue.Add(StartsWorker{4}, StartWorkerRequest{Open(), Open()}));
  Expect(queue.Add(StartsApp{2}, StartAppRequest{"One"}));
  Expect(queue.Add(SignalsWorker{9},
                   solibre::display::protocol::processes::Signal{5, 15}));
  const auto first = queue.Answered();
  Expect(first.has_value() && WorkerOf(*first) == 4);
  const auto second = queue.Answered();
  Expect(second.has_value() && std::holds_alternative<StartsApp>(*second));
  const auto third = queue.Answered();
  Expect(third.has_value() && std::holds_alternative<SignalsWorker>(*third));
  Expect(queue.Waiting() == 0);
  Expect(!queue.Answered().has_value());
}

void TestAnAnswerClosesTheRequestsDescriptors() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  UniqueFd app = Open();
  UniqueFd channel = Open();
  const int app_fd = app.Get();
  const int channel_fd = channel.Get();
  Expect(queue.Add(StartsWorker{1},
                   StartWorkerRequest{std::move(app), std::move(channel)}));
  // Sent and not answered: still the queue's, in case it must be sent again.
  Expect(IsOpen(app_fd) && IsOpen(channel_fd));
  static_cast<void>(queue.Answered());
  Expect(!IsOpen(app_fd) && !IsOpen(channel_fd));
}

void TestALostConnectionPutsTheSentRequestsBackInFrontInOrder() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  Expect(queue.Add(StartsWorker{1}, StartWorkerRequest{Open(), Open()}));
  Expect(queue.Add(StartsWorker{2}, StartWorkerRequest{Open(), Open()}));
  queue.Lost();
  Expect(queue.Waiting() == 0);
  AddStart(queue, 3);
  queue.Connected();
  Expect(Workers(queue.Claimed()) == (std::vector<std::uint32_t>{1, 2, 3}));
}

// R19's order across two losses: what was answered stays answered, the rest
// is sent again in its first order, ahead of what was asked while no
// connection was up.
void TestTheOrderHoldsAcrossTwoLosses() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  for (const std::uint32_t id : {1U, 2U, 3U}) {
    Expect(queue.Add(StartsWorker{id}, StartWorkerRequest{Open(), Open()}));
  }
  Expect(AnsweredWorker(queue) == 1);
  queue.Lost();
  AddStart(queue, 4);
  queue.Connected();
  Expect(Workers(queue.Claimed()) == (std::vector<std::uint32_t>{2, 3, 4}));
  Expect(AnsweredWorker(queue) == 2);
  queue.Lost();
  AddStart(queue, 5);
  queue.Connected();
  Expect(Workers(queue.Claimed()) == (std::vector<std::uint32_t>{3, 4, 5}));
  Expect(queue.Waiting() == 3);
}

void TestALostConnectionHoldsRequestsAgainUntilTheNextClaim() {
  ProcessQueue queue;
  queue.Connected();
  static_cast<void>(queue.Claimed());
  queue.Lost();
  Expect(!queue.Add(StartsWorker{1}, StartWorkerRequest{Open(), Open()}));
  Expect(queue.Waiting() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARequestIsHeldUntilTheClaimIsAnswered();
  TestARequestAfterTheClaimIsSentAtOnce();
  TestAnAppRequestKeepsItsProgramAndItsTitle();
  TestRepliesAreMatchedToRequestsInTheOrderTheyWereSent();
  TestAnAnswerClosesTheRequestsDescriptors();
  TestALostConnectionPutsTheSentRequestsBackInFrontInOrder();
  TestTheOrderHoldsAcrossTwoLosses();
  TestALostConnectionHoldsRequestsAgainUntilTheNextClaim();
  return check_status();
}
