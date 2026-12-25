// Covers: desktop R28
// Covers: text-editor R15
// Covers: toolkit-parts R32, R51, R14
//
// The messages kept for an app that cannot take them: one each of `quit`,
// `reopen` and `settings`, up to 32 `picked`, in the order they came.
#include "scene/kept_messages.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/limits.h"

// The numbers are the spec's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::IsOpenablePath;
using scene::KeptCaret;
using scene::KeptMessage;
using scene::KeptMessages;
using scene::MessageKind;
using solibre::testing::Expect;

/// The place-th kept message, or a plain one past the end, so a test whose
/// code is wrong fails on its assertion instead of aborting.
const KeptMessage &Nth(const std::vector<KeptMessage> &taken,
                       std::size_t place) {
  static const KeptMessage kNone{MessageKind::kAbout, 4242};
  return place < taken.size() ? taken.at(place) : kNone;
}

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

// Covers: toolkit-parts R32: a busy or hung app keeps one `about`.
void TestOneAboutIsKept() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kAbout));
  Expect(!kept.Keep(MessageKind::kAbout));
  Expect(kept.Keep(MessageKind::kQuit));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 2);
  Expect(taken.at(0).kind == MessageKind::kAbout);
  Expect(taken.at(1).kind == MessageKind::kQuit);
}

// Covers: toolkit-parts R51, R14: the undo-asked of a window, and whether it
// is a redo, wait with the picked, 32 together.
void TestUndoAskedsAreKeptWithTheirWindowAndRedoCountedWithThePicked() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kUndoAsked, 5, false));
  Expect(kept.Keep(MessageKind::kUndoAsked, 5, true));
  Expect(kept.Keep(MessageKind::kPicked, 9));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 3);
  Expect(taken.at(0).kind == MessageKind::kUndoAsked && taken.at(0).item == 5 &&
         !taken.at(0).redo);
  Expect(taken.at(1).kind == MessageKind::kUndoAsked && taken.at(1).redo);
  Expect(taken.at(2) == KeptMessage{MessageKind::kPicked, 9});
  Expect(!(taken.at(0) == taken.at(1)));
}

void TestPickedAndUndoAskedShareTheLimitOf32() {
  KeptMessages kept;
  for (std::uint32_t item = 1; item <= 20; ++item) {
    Expect(kept.Keep(MessageKind::kPicked, item));
  }
  for (std::uint32_t window = 1; window <= 12; ++window) {
    Expect(kept.Keep(MessageKind::kUndoAsked, window, false));
  }
  Expect(!kept.Keep(MessageKind::kPicked, 21));
  Expect(!kept.Keep(MessageKind::kUndoAsked, 13, true));
  Expect(kept.Take().size() == 32);
  KeptMessages again;
  for (std::uint32_t window = 1; window <= 32; ++window) {
    Expect(again.Keep(MessageKind::kUndoAsked, window, true));
  }
  Expect(!again.Keep(MessageKind::kPicked, 1));
}

void TestEightOpensAreKeptInOrderWithTheirPathsAndANinthIsDropped() {
  KeptMessages kept;
  for (int index = 1; index <= 8; ++index) {
    Expect(kept.KeepOpen("/users/user/" + std::to_string(index)));
  }
  Expect(!kept.KeepOpen("/users/user/9"));
  // The others are not limited by the opens, nor the opens by the others.
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.Keep(MessageKind::kPicked, 3));
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 10);
  for (std::size_t index = 0; index < 8; ++index) {
    Expect(taken.at(index).kind == MessageKind::kOpen);
    Expect(taken.at(index).path == "/users/user/" + std::to_string(index + 1));
  }
  Expect(taken.at(8).kind == MessageKind::kQuit);
  Expect(taken.at(9) == KeptMessage{MessageKind::kPicked, 3});
  Expect(kept.KeepOpen("/again"));
}

void TestItSaysWhetherAnOpenIsKept() {
  KeptMessages kept;
  Expect(!kept.HasOpen());
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(!kept.HasOpen());
  Expect(kept.KeepOpen("/a"));
  Expect(kept.HasOpen());
  static_cast<void>(kept.Take());
  Expect(!kept.HasOpen());
}

void TestDroppingTheOpensKeepsTheOtherMessages() {
  KeptMessages kept;
  Expect(kept.KeepOpen("/a"));
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.KeepOpen("/b"));
  kept.DropOpens();
  Expect(!kept.HasOpen());
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 1 && taken.at(0).kind == MessageKind::kQuit);
  // Room for 8 again.
  for (int index = 0; index < 8; ++index) {
    Expect(kept.KeepOpen("/c"));
  }
}

// Covers: text-editor R14
void TestAnOpenablePathIsAbsoluteAndOneToFourThousandNinetyFiveBytes() {
  Expect(IsOpenablePath("/"));
  Expect(IsOpenablePath("/users/user/a.txt"));
  Expect(IsOpenablePath("/" + std::string(4094, 'a')));
  Expect(!IsOpenablePath("/" + std::string(4095, 'a')));
  Expect(!IsOpenablePath(""));
  Expect(!IsOpenablePath("a.txt"));
  Expect(!IsOpenablePath("./a"));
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

// Covers: text-editor R9: a queue that holds more than these messages sends
// them one at a time, the oldest first.
void TestTheOldestMessageIsGivenAndDroppedOneAtATime() {
  KeptMessages kept;
  Expect(kept.Front() == nullptr);
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.KeepOpen("/a"));
  Expect(kept.Keep(MessageKind::kPicked, 7));
  Expect(kept.Front() != nullptr && kept.Front()->kind == MessageKind::kQuit);
  kept.Pop();
  Expect(kept.Front() != nullptr && kept.Front()->path == "/a");
  kept.Pop();
  Expect(kept.Front() != nullptr && kept.Front()->item == 7U);
  // What went is no longer held against the limits.
  Expect(kept.Keep(MessageKind::kQuit));
  kept.Pop();
  kept.Pop();
  Expect(kept.Empty());
  kept.Pop();
  Expect(kept.Empty());
}

// Covers: toolkit-polish R44: a report replacing the area's kept one goes
// after what is kept, and says which place it freed.
void TestACaretReplacesTheOneKeptForItsAreaAndGoesLast() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.KeepAreaCaret(1, {5, 1, 1, 0, 1}).empty());
  Expect(kept.Keep(MessageKind::kPicked, 7));
  Expect(kept.KeepAreaCaret(1, {6, 1, 1, 0, 1}).empty());
  const std::vector<std::size_t> freed = kept.KeepAreaCaret(1, {5, 2, 3, 4, 9});
  Expect(freed == std::vector<std::size_t>{1});
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 4);
  Expect(Nth(taken, 0).kind == MessageKind::kQuit);
  Expect(Nth(taken, 1).kind == MessageKind::kPicked);
  Expect(Nth(taken, 2).caret.node == 6U);
  Expect(Nth(taken, 3).kind == MessageKind::kAreaCaret);
  Expect(Nth(taken, 3).window == 1U);
  Expect((Nth(taken, 3).caret == KeptCaret{5, 2, 3, 4, 9}));
}

// Covers: toolkit-polish R44
void TestTheSameNodeOfAnotherWindowIsAnotherArea() {
  KeptMessages kept;
  Expect(kept.KeepAreaCaret(1, {5, 1, 1, 0, 1}).empty());
  Expect(kept.KeepAreaCaret(2, {5, 1, 1, 0, 1}).empty());
  Expect(kept.Take().size() == 2);
}

// Covers: toolkit-polish R44: a window's carets go when it is destroyed.
void TestDroppingAWindowsCaretsKeepsTheOthers() {
  KeptMessages kept;
  Expect(kept.Keep(MessageKind::kQuit));
  Expect(kept.KeepAreaCaret(1, {5, 1, 1, 0, 1}).empty());
  Expect(kept.KeepAreaCaret(2, {5, 1, 1, 0, 1}).empty());
  Expect(kept.KeepAreaCaret(1, {6, 1, 1, 0, 1}).empty());
  Expect(kept.DropCarets(1) == (std::vector<std::size_t>{1, 3}));
  Expect(kept.DropCarets(1).empty());
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 2);
  Expect(Nth(taken, 0).kind == MessageKind::kQuit);
  Expect(Nth(taken, 1).window == 2U);
}

// Covers: toolkit-polish R44: an area's caret goes when its node is removed.
void TestDroppingOneAreasCaretKeepsTheOthers() {
  KeptMessages kept;
  Expect(kept.KeepAreaCaret(1, {5, 1, 1, 0, 1}).empty());
  Expect(kept.KeepAreaCaret(1, {6, 1, 1, 0, 1}).empty());
  Expect(kept.DropCaret(1, 5) == std::vector<std::size_t>{0});
  Expect(kept.DropCaret(1, 5).empty());
  Expect(kept.DropCaret(2, 6).empty());
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == 1);
  Expect(Nth(taken, 0).caret.node == 6U);
}

// Covers: toolkit-polish R44: at most `kMaxKeptCarets`, the oldest dropped.
void TestMoreAreasThanTheCapKeepExactlyTheCapAndDropTheOldest() {
  KeptMessages kept;
  const std::size_t cap = scene::kMaxKeptCarets;
  for (std::size_t area = 0; area < cap; ++area) {
    Expect(
        kept.KeepAreaCaret(static_cast<std::uint32_t>(area / 4),
                           {static_cast<std::uint32_t>(area % 4), 1, 1, 0, 1})
            .empty());
  }
  Expect(kept.Keep(MessageKind::kQuit));
  // One more area: the oldest, kept first, goes from place 0.
  const std::vector<std::size_t> freed =
      kept.KeepAreaCaret(1000, {1, 1, 1, 0, 1});
  Expect(freed == std::vector<std::size_t>{0});
  const std::vector<KeptMessage> taken = kept.Take();
  Expect(taken.size() == cap + 1);
  Expect(Nth(taken, 0).window == 0U && Nth(taken, 0).caret.node == 1U);
  Expect(Nth(taken, cap - 1).kind == MessageKind::kQuit);
  Expect(Nth(taken, cap).window == 1000U);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheOldestMessageIsGivenAndDroppedOneAtATime();
  TestNothingIsKeptAtFirst();
  TestOneOfEachOfQuitReopenAndSettingsIsKept();
  TestThePickedAreKeptInOrderWithTheirItems();
  TestTheKindsComeOutInTheOrderTheyWereKept();
  TestA33rdPickedIsDropped();
  TestOneAboutIsKept();
  TestUndoAskedsAreKeptWithTheirWindowAndRedoCountedWithThePicked();
  TestPickedAndUndoAskedShareTheLimitOf32();
  TestEightOpensAreKeptInOrderWithTheirPathsAndANinthIsDropped();
  TestItSaysWhetherAnOpenIsKept();
  TestDroppingTheOpensKeepsTheOtherMessages();
  TestAnOpenablePathIsAbsoluteAndOneToFourThousandNinetyFiveBytes();
  TestItIsEmptyUntilSomethingIsKeptAndAfterTheTake();
  TestTakeEmptiesWhatIsKeptSoItCanBeKeptAgain();
  TestACaretReplacesTheOneKeptForItsAreaAndGoesLast();
  TestTheSameNodeOfAnotherWindowIsAnotherArea();
  TestDroppingAWindowsCaretsKeepsTheOthers();
  TestDroppingOneAreasCaretKeepsTheOthers();
  TestMoreAreasThanTheCapKeepExactlyTheCapAndDropTheOldest();
  return check_status();
}
