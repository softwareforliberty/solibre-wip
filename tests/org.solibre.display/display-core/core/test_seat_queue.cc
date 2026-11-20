// Covers: scene-workers R18, R20
//
// The purposes of the requests to the seat helper, matched to its replies in
// the order they were sent.
#include "core/process_queue.h"
#include "core/seat_queue.h"

#include <optional>
#include <variant>

#include "../../../support/check.h"
#include "../../expect.h"

// The ids are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::SeatQueue;
using solibre::display::SignalsWorker;
using solibre::display::StartsTestClient;
using solibre::display::StartsWorker;
using solibre::display::testing::Expect;

void TestRepliesAreMatchedToRequestsInTheOrderTheyWereSent() {
  SeatQueue queue;
  queue.Sent(StartsWorker{4});
  queue.Sent(StartsTestClient{2});
  queue.Sent(SignalsWorker{9});
  Expect(queue.Waiting() == 3);
  const auto first = queue.Answered();
  Expect(first.has_value() && std::holds_alternative<StartsWorker>(*first));
  if (const auto *worker =
          first ? std::get_if<StartsWorker>(&*first) : nullptr) {
    Expect(worker->worker == 4);
  }
  const auto second = queue.Answered();
  Expect(second.has_value() &&
         std::holds_alternative<StartsTestClient>(*second));
  const auto third = queue.Answered();
  Expect(third.has_value() && std::holds_alternative<SignalsWorker>(*third));
  Expect(queue.Waiting() == 0);
}

void TestARequestWithNoPurposeKeepsItsPlaceAndAnswersWithNone() {
  SeatQueue queue;
  queue.Sent(std::nullopt);
  queue.Sent(StartsWorker{1});
  Expect(queue.Waiting() == 2);
  Expect(!queue.Answered().has_value());
  Expect(queue.Waiting() == 1);
  Expect(queue.Answered().has_value());
}

void TestAnAnswerWithNothingWaitingIsEmptyAndWaitingTellsItApart() {
  SeatQueue queue;
  Expect(!queue.Answered().has_value());
  Expect(queue.Waiting() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestRepliesAreMatchedToRequestsInTheOrderTheyWereSent();
  TestARequestWithNoPurposeKeepsItsPlaceAndAnswersWithNone();
  TestAnAnswerWithNothingWaitingIsEmptyAndWaitingTellsItApart();
  return check_status();
}
