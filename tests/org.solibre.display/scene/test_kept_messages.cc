// Covers: desktop R28
//
// The messages kept for an app that cannot take them: one each of `quit`,
// `reopen` and `settings`, up to 32 `picked`, in the order they came.
#include "scene/kept_messages.h"

#include <cstdint>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"

// The numbers are the spec's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::KeptMessage;
using scene::KeptMessages;
using scene::MessageKind;
using solibre::testing::Expect;

void TestNothingIsKeptAtFirst() {
  KeptMessages kept;
  Expect(kept.Take().empty());
}

void TestOneOfEachOfQuitReopenAndSettingsIsKept() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(!kept.Keep(MessageKind::kQuit));
  Expect(kept.Keep(MessageKind::kReopen));
  Expect(!kept.Keep(MessageKind::kReopen));
  Expect(kept.Keep(MessageKind::kSettings));
  Expect(!kept.Keep(MessageKind::kSettings));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 3);
}

void TestThePickedAreKeptInOrderWithTheirItems() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kPicked, 7));
  Expect(kept.Keep(MessageKind::kPicked, 3));
  Expect(kept.Keep(MessageKind::kPicked, 7));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 3);
  Expect(taken.at(0) == KeptMessage{MessageKind::kPicked, 7});
  Expect(taken.at(1) == KeptMessage{MessageKind::kPicked, 3});
  Expect(taken.at(2) == KeptMessage{MessageKind::kPicked, 7});
}

void TestTheKindsComeOutInTheOrderTheyWereKept() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kSettings));
  Expect(kept.Keep(MessageKind::kPicked, 1));
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.Keep(MessageKind::kPicked, 2));
  Expect(!kept.Keep(MessageKind::kSettings));
  Expect(kept.Keep(MessageKind::kReopen));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 5);
  Expect(taken.at(0).kind == MessageKind::kSettings);
  Expect(taken.at(1) == KeptMessage{MessageKind::kPicked, 1});
  Expect(taken.at(2).kind == MessageKind::kQuit);
  Expect(taken.at(3) == KeptMessage{MessageKind::kPicked, 2});
  Expect(taken.at(4).kind == MessageKind::kReopen);
}

void TestA33rdPickedIsDropped() {
  KeptMessages kept;
  for (std::uint32_t item = 1; item <= 32; ++item) {
    Expect(kept.Keep(MessageKind::kPicked, item));
  }
  Expect(!kept.Keep(MessageKind::kPicked, 33));
  // The others are not limited by the picked ones.
  Expect(kept.Keep(MessageKind::kQuit));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 33);
  Expect(taken.at(31) == KeptMessage{MessageKind::kPicked, 32});
  Expect(taken.at(32).kind == MessageKind::kQuit);
}

void TestItIsEmptyUntilSomethingIsKeptAndAfterTheTake() {
  KeptMessages kept;
  Expect(kept.Empty());
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(!kept.Empty());
  Expect(!kept.Keep(MessageKind::kQuit));
  Expect(!kept.Empty());
  Expect(kept.Take().size() == 1);
  Expect(kept.Empty());
}

void TestTakeEmptiesWhatIsKeptSoItCanBeKeptAgain() {
  KeptMessages kept;
  for (std::uint32_t item = 1; item <= 32; ++item) {
    Expect(kept.Keep(MessageKind::kPicked, item));
  }
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.Take().size() == 33);
  Expect(kept.Take().empty());
  Expect(kept.Keep(MessageKind::kPicked, 1));
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.Take().size() == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNothingIsKeptAtFirst();
  TestOneOfEachOfQuitReopenAndSettingsIsKept();
  TestThePickedAreKeptInOrderWithTheirItems();
  TestTheKindsComeOutInTheOrderTheyWereKept();
  TestA33rdPickedIsDropped();
  TestItIsEmptyUntilSomethingIsKeptAndAfterTheTake();
  TestTakeEmptiesWhatIsKeptSoItCanBeKeptAgain();
  return check_status();
}
