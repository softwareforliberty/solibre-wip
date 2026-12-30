// Covers: spreadsheet R33, R49
//
// The toolkit's copy of a grid's cells: what the app set, the cells changed
// since the last group went (each call marking its cell, an equal text
// included), the group that waits for the worker's answer, and every
// allocation failing in turn leaving the copy as it was.
#include "core/grid_copy.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <optional>
#include <string>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/text_rope.h"
#include "solibre/memory/memory.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The cells, sizes and bytes below are test data.
// jscpd:ignore-start (each test names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)
namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Cell;
using solibre::toolkit::CellKind;
using solibre::toolkit::Error;
// jscpd:ignore-end
using solibre::toolkit::detail::CellGroup;
using solibre::toolkit::detail::GridCopy;

// A memory that gives out the heap's until its failing call, and counts the
// calls and the memory not given back.
class FailingMemory final : public solibre::memory::MemoryPort {
 public:
  explicit FailingMemory(std::size_t fail_at) : fail_at_(fail_at) {}

  /// Fails the `later`th call from now (0 is the next), and no other.
  void Arm(std::size_t later) { fail_at_ = calls_ + later; }
  void Disarm() { fail_at_ = static_cast<std::size_t>(-1); }

  std::optional<void *> Allocate(std::size_t bytes) override {
    if (calls_++ == fail_at_) {
      return std::nullopt;
    }
    held_ += bytes;
    return ::operator new(bytes);
  }
  void Free(void *memory, std::size_t bytes) override {
    held_ -= bytes;
    ::operator delete(memory, bytes);
  }

  [[nodiscard]] std::size_t Calls() const { return calls_; }
  [[nodiscard]] std::size_t Held() const { return held_; }

 private:
  std::size_t fail_at_;
  std::size_t calls_ = 0;
  std::size_t held_ = 0;
};

std::string TextOf(const scene::TextRope &rope) {
  std::string text;
  rope.ForEachChunk(0, rope.Size(),
                    [&text](std::string_view chunk) { text.append(chunk); });
  return text;
}

// The cell as held, as "text/kind", or "none".
std::string Held(const GridCopy &copy, Cell cell) {
  const auto *held = copy.At(cell);
  if (held == nullptr) {
    return "none";
  }
  return TextOf(held->text) + "/" +
         std::to_string(static_cast<int>(held->kind));
}

// The cells of a group as "row,column,text;" in group order.
std::string Described(const CellGroup &group) {
  std::string described;
  for (const auto &cell : group.Cells()) {
    described += std::to_string(cell.cell.row) + "," +
                 std::to_string(cell.cell.column) + "," + TextOf(cell.text) +
                 ";";
  }
  return described;
}

std::string Taken(GridCopy &copy) {
  auto group = copy.TakeGroup();
  Expect(group.has_value());
  if (!group || !*group) {
    return "none";
  }
  return Described(**group);
}

void TestACellSetIsHeldWithItsKindAndIsChanged() {
  GridCopy copy;
  Expect(!copy.HasUnsent());
  Expect(Held(copy, Cell{.row = 0, .column = 0}) == "none");

  Expect(copy.Set(Cell{.row = 2, .column = 3}, "hello", CellKind::kEnd)
             .has_value());

  Expect(Held(copy, Cell{.row = 2, .column = 3}) == "hello/1");
  Expect(Held(copy, Cell{.row = 3, .column = 2}) == "none");
  Expect(copy.HasUnsent());
}

void TestEverySetMarksItsCellChangedAnEqualOneIncluded() {
  GridCopy copy;
  Expect(copy.Set(Cell{.row = 1, .column = 1}, "same", CellKind::kStart)
             .has_value());
  Expect(Taken(copy) == "1,1,same;");
  Expect(copy.Answered(false));
  Expect(!copy.HasUnsent());

  Expect(copy.Set(Cell{.row = 1, .column = 1}, "same", CellKind::kStart)
             .has_value());

  Expect(copy.HasUnsent());
  Expect(Taken(copy) == "1,1,same;");
}

void TestAnEmptyTextClearsTheCellAndIsStillSent() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 4, .column = 4}, "x", CellKind::kStart).has_value());
  Expect(Taken(copy) == "4,4,x;");
  Expect(copy.Answered(false));

  Expect(
      copy.Set(Cell{.row = 4, .column = 4}, "", CellKind::kStart).has_value());

  Expect(Held(copy, Cell{.row = 4, .column = 4}) == "none");
  Expect(Taken(copy) == "4,4,;");
}

void TestATextOverTheLimitIsKeptAsFarAsTheCallerChecks() {
  // The 256 byte limit is the grid's check (`kTooLong`); the copy holds what
  // it is given.
  GridCopy copy;
  const std::string text(256, 'x');
  Expect(copy.Set(Cell{.row = 0, .column = 0}, text, CellKind::kStart)
             .has_value());
  Expect(Held(copy, Cell{.row = 0, .column = 0}) == text + "/0");
}

void TestATextThatIsNotUtf8IsInvalidAndChangesNothing() {
  GridCopy copy;
  Expect(copy.Set(Cell{.row = 0, .column = 0}, "ok", CellKind::kStart)
             .has_value());
  Expect(Taken(copy) == "0,0,ok;");
  Expect(copy.Answered(false));

  const auto bad =
      copy.Set(Cell{.row = 0, .column = 0}, "a\xff", CellKind::kStart);
  const auto overlong =
      copy.Set(Cell{.row = 0, .column = 1}, "\xc0\x80", CellKind::kEnd);

  Expect(!bad.has_value() && bad.error() == Error::kTextInvalid);
  Expect(!overlong.has_value() && overlong.error() == Error::kTextInvalid);
  Expect(Held(copy, Cell{.row = 0, .column = 0}) == "ok/0");
  Expect(Held(copy, Cell{.row = 0, .column = 1}) == "none");
  Expect(!copy.HasUnsent());
}

void TestANumberCellMustBeAFiniteNumberInNumberSyntax() {
  GridCopy copy;
  for (const std::string_view good :
       {"1", "-1", "+1", "1.", ".5", "-.5", "1.5", "1e5", "1E5", "1e+5", "1e-5",
        "-1.5e10", "00012", "3.14159"}) {
    Expect(copy.Set(Cell{.row = 0, .column = 0}, good, CellKind::kNumber)
               .has_value());
  }
  for (const std::string_view bad : {"",
                                     ".",
                                     "-",
                                     "+",
                                     "e5",
                                     "1e",
                                     "1e+",
                                     "1.2.3",
                                     " 1",
                                     "1 ",
                                     "1,5",
                                     "--1",
                                     "0x10",
                                     "1e5.5",
                                     "NaN",
                                     "inf",
                                     "-inf",
                                     "1_0",
                                     "1e999999999999",
                                     "١٢"}) {
    const auto result =
        copy.Set(Cell{.row = 9, .column = 9}, bad, CellKind::kNumber);
    Expect(!result.has_value() && result.error() == Error::kTextInvalid);
  }
  // The same texts are fine as plain text.
  Expect(copy.Set(Cell{.row = 9, .column = 9}, "1.2.3", CellKind::kStart)
             .has_value());
  Expect(
      copy.Set(Cell{.row = 9, .column = 9}, "NaN", CellKind::kEnd).has_value());
}

void TestAnEmptyNumberCellIsInvalidToo() {
  GridCopy copy;
  const auto result =
      copy.Set(Cell{.row = 0, .column = 0}, "", CellKind::kNumber);
  Expect(!result.has_value() && result.error() == Error::kTextInvalid);
}

void TestAGroupHoldsTheChangedCellsInRowThenColumnOrder() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 5, .column = 0}, "c", CellKind::kStart).has_value());
  Expect(
      copy.Set(Cell{.row = 1, .column = 2}, "b", CellKind::kStart).has_value());
  Expect(
      copy.Set(Cell{.row = 1, .column = 0}, "a", CellKind::kStart).has_value());

  Expect(Taken(copy) == "1,0,a;1,2,b;5,0,c;");
}

void TestNothingChangedGivesNoGroup() {
  GridCopy copy;
  const auto none = copy.TakeGroup();
  Expect(none.has_value() && !none->has_value());
}

void TestAGroupWaitsForItsAnswerBeforeTheNextGoes() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 0, .column = 0}, "a", CellKind::kStart).has_value());
  Expect(Taken(copy) == "0,0,a;");
  Expect(!copy.HasUnsent());
  Expect(
      copy.Set(Cell{.row = 0, .column = 1}, "b", CellKind::kStart).has_value());
  // Changed, but a group is outstanding: none is taken, and none is unsent.
  Expect(!copy.HasUnsent());
  Expect(Taken(copy) == "none");

  Expect(copy.Answered(false));

  Expect(copy.HasUnsent());
  Expect(Taken(copy) == "0,1,b;");
}

void TestAnAnswerWithNoGroupOutstandingIsRefused() {
  GridCopy copy;
  Expect(!copy.Answered(false));
  Expect(!copy.Answered(true));
  Expect(
      copy.Set(Cell{.row = 0, .column = 0}, "a", CellKind::kStart).has_value());
  Expect(!copy.Answered(false));
}

void TestARefusedGroupMarksItsCellsChangedAsTheAppLastSetThem() {
  GridCopy copy;
  Expect(copy.Set(Cell{.row = 0, .column = 0}, "old", CellKind::kStart)
             .has_value());
  Expect(
      copy.Set(Cell{.row = 0, .column = 1}, "b", CellKind::kEnd).has_value());
  Expect(Taken(copy) == "0,0,old;0,1,b;");
  // The app changes a cell while the group waits.
  Expect(copy.Set(Cell{.row = 0, .column = 0}, "new", CellKind::kStart)
             .has_value());

  Expect(copy.Answered(true));

  Expect(copy.HasUnsent());
  Expect(Taken(copy) == "0,0,new;0,1,b;");
}

void TestARefusedGroupOfACellClearedSinceSendsTheClear() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 3, .column = 3}, "x", CellKind::kStart).has_value());
  Expect(Taken(copy) == "3,3,x;");
  Expect(
      copy.Set(Cell{.row = 3, .column = 3}, "", CellKind::kStart).has_value());
  Expect(copy.Answered(true));
  Expect(Taken(copy) == "3,3,;");
}

void TestASetEndsAt256Cells() {
  GridCopy copy;
  for (std::uint32_t column = 0; column < 600; ++column) {
    Expect(copy.Set(Cell{.row = 0, .column = column}, "x", CellKind::kStart)
               .has_value());
  }
  auto group = copy.TakeGroup();
  Expect(group.has_value() && group->has_value());
  const CellGroup &taken = **group;
  Expect(taken.Cells().size() == 600);
  Expect(taken.SetCount() == 3);
  Expect(taken.SetCells(0).size() == 256);
  Expect(taken.SetCells(1).size() == 256);
  Expect(taken.SetCells(2).size() == 88);
  Expect(taken.SetCells(2).front().cell.column == 512);
}

void TestASetEndsAt8192BytesOfText() {
  GridCopy copy;
  const std::string text(256, 'y');
  for (std::uint32_t column = 0; column < 70; ++column) {
    Expect(copy.Set(Cell{.row = 0, .column = column}, text, CellKind::kStart)
               .has_value());
  }
  auto group = copy.TakeGroup();
  Expect(group.has_value() && group->has_value());
  const CellGroup &taken = **group;
  // 32 cells of 256 bytes are 8,192 bytes; the 33rd starts a new set.
  Expect(taken.SetCount() == 3);
  Expect(taken.SetCells(0).size() == 32);
  Expect(taken.SetCells(1).size() == 32);
  Expect(taken.SetCells(2).size() == 6);
}

void TestAnEmptyTextCellCountsNoBytesButOneCell() {
  GridCopy copy;
  for (std::uint32_t column = 0; column < 257; ++column) {
    Expect(copy.Set(Cell{.row = 0, .column = column}, "x", CellKind::kStart)
               .has_value());
    Expect(copy.Set(Cell{.row = 0, .column = column}, "", CellKind::kStart)
               .has_value());
  }
  auto group = copy.TakeGroup();
  Expect(group.has_value() && group->has_value());
  Expect((*group)->SetCount() == 2);
}

void TestAShrinkDropsTheCellsPastTheSizeAndTheirChange() {
  GridCopy copy;
  Expect(copy.Set(Cell{.row = 0, .column = 0}, "keep", CellKind::kStart)
             .has_value());
  Expect(copy.Set(Cell{.row = 5, .column = 0}, "row", CellKind::kStart)
             .has_value());
  Expect(copy.Set(Cell{.row = 0, .column = 5}, "column", CellKind::kStart)
             .has_value());
  Expect(copy.Set(Cell{.row = 4, .column = 4}, "edge", CellKind::kStart)
             .has_value());

  copy.Resize(5, 5);

  Expect(Held(copy, Cell{.row = 5, .column = 0}) == "none");
  Expect(Held(copy, Cell{.row = 0, .column = 5}) == "none");
  Expect(Held(copy, Cell{.row = 0, .column = 0}) == "keep/0");
  Expect(Held(copy, Cell{.row = 4, .column = 4}) == "edge/0");
  Expect(Taken(copy) == "0,0,keep;4,4,edge;");
}

void TestAShrinkDropsACellOfAnOutstandingGroupFromItsRefusal() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 0, .column = 0}, "a", CellKind::kStart).has_value());
  Expect(
      copy.Set(Cell{.row = 9, .column = 9}, "z", CellKind::kStart).has_value());
  Expect(Taken(copy) == "0,0,a;9,9,z;");
  copy.Resize(5, 5);

  Expect(copy.Answered(true));

  Expect(Taken(copy) == "0,0,a;");
}

void TestAReplayMarksEveryCellChangedWithNothingOutstanding() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 0, .column = 0}, "a", CellKind::kStart).has_value());
  Expect(!copy.Set(Cell{.row = 1, .column = 1}, "b", CellKind::kNumber)
              .has_value());
  Expect(copy.Set(Cell{.row = 1, .column = 1}, "2", CellKind::kNumber)
             .has_value());
  Expect(Taken(copy) == "0,0,a;1,1,2;");
  Expect(copy.Answered(false));
  Expect(!copy.HasUnsent());

  copy.Replay();

  Expect(copy.HasUnsent());
  Expect(Taken(copy) == "0,0,a;1,1,2;");
}

void TestAReplayOfACopyWithNothingInItSendsNothing() {
  GridCopy copy;
  copy.Replay();

  const auto none = copy.TakeGroup();

  Expect(none.has_value() && !none->has_value());
  Expect(!copy.HasUnsent());
}

void TestAReplayDuringAnOutstandingGroupForgetsItsAnswer() {
  GridCopy copy;
  Expect(
      copy.Set(Cell{.row = 0, .column = 0}, "a", CellKind::kStart).has_value());
  Expect(Taken(copy) == "0,0,a;");

  copy.Replay();

  // The old session's answer will not come.
  Expect(copy.HasUnsent());
  Expect(Taken(copy) == "0,0,a;");
  Expect(copy.Answered(false));
}

void TestAReplayAllocatesNothing() {
  FailingMemory memory(1'000'000);
  GridCopy copy(memory);
  for (std::uint32_t column = 0; column < 50; ++column) {
    Expect(copy.Set(Cell{.row = 0, .column = column}, "t", CellKind::kStart)
               .has_value());
  }
  Expect(copy.TakeGroup().has_value());
  Expect(copy.Answered(false));
  const std::size_t calls = memory.Calls();

  copy.Replay();

  Expect(memory.Calls() == calls);
}

// jscpd:ignore-start (a test names what it sets up)
using SetResult = std::expected<void, Error>;

// After three calls of `Set`, some of which failed: each failed one gave
// `kNoMemory` and changed nothing, so the cells and what is unsent are those
// of the calls that succeeded.
void ExpectOnlyWhatSucceeded(GridCopy &copy, const SetResult &fresh,
                             const SetResult &again, const SetResult &cleared) {
  for (const SetResult *result : {&fresh, &again, &cleared}) {
    Expect(*result || result->error() == Error::kNoMemory);
  }
  Expect(fresh || Held(copy, Cell{.row = 1, .column = 3}) == "none");
  Expect(again || Held(copy, Cell{.row = 0, .column = 2}) == "set/0");
  Expect(cleared || Held(copy, Cell{.row = 0, .column = 4}) == "set/0");
  std::string expected;
  expected += again ? "0,2,again text;" : "";
  expected += cleared ? "0,4,;" : "";
  expected += fresh ? "1,3,fresh;" : "";
  Expect(Taken(copy) == (expected.empty() ? "none" : expected));
}

void TestEveryAllocationFailingInSetChangesNothing() {
  bool reached_success = false;
  for (std::size_t later = 0; !reached_success; ++later) {
    FailingMemory memory(static_cast<std::size_t>(-1));
    {
      GridCopy copy(memory);
      for (std::uint32_t column = 0; column < 6; ++column) {
        Expect(
            copy.Set(Cell{.row = 0, .column = column}, "set", CellKind::kStart)
                .has_value());
      }
      Expect(Taken(copy) == "0,0,set;0,1,set;0,2,set;0,3,set;0,4,set;0,5,set;");
      Expect(copy.Answered(false));
      memory.Arm(later);

      // A new cell in the middle, an existing one, and a cleared one.
      const auto fresh =
          copy.Set(Cell{.row = 1, .column = 3}, "fresh", CellKind::kEnd);
      const auto again =
          copy.Set(Cell{.row = 0, .column = 2}, "again text", CellKind::kEnd);
      const auto cleared =
          copy.Set(Cell{.row = 0, .column = 4}, "", CellKind::kStart);
      memory.Disarm();

      reached_success = fresh && again && cleared;
      if (!reached_success) {
        ExpectOnlyWhatSucceeded(copy, fresh, again, cleared);
      }
    }
    // Nothing leaks, failed or not.
    Expect(memory.Held() == 0);
  }
}
// jscpd:ignore-end

// jscpd:ignore-start (a test names what it sets up)
void TestEveryAllocationFailingInTakeGroupKeepsTheCellsChanged() {
  bool reached_success = false;
  for (std::size_t later = 0; !reached_success; ++later) {
    FailingMemory memory(static_cast<std::size_t>(-1));
    {
      GridCopy copy(memory);
      for (std::uint32_t column = 0; column < 300; ++column) {
        Expect(
            copy.Set(Cell{.row = 0, .column = column}, "abc", CellKind::kStart)
                .has_value());
      }
      memory.Arm(later);

      const auto result = copy.TakeGroup();
      memory.Disarm();

      reached_success = result.has_value();
      if (!reached_success) {
        Expect(result.error() == Error::kNoMemory);
        // The cells are still changed, and the next group carries them all.
        Expect(copy.HasUnsent());
        const auto again = copy.TakeGroup();
        Expect(again.has_value() && again->has_value());
        Expect((*again)->Cells().size() == 300);
        Expect((*again)->SetCount() == 2);
        Expect(copy.Answered(false));
      }
    }
    Expect(memory.Held() == 0);
  }
}
// jscpd:ignore-end

void TestTakeGroupMovesTheTextsAndNeverCopiesTheirBytes() {
  FailingMemory memory(1'000'000);
  GridCopy copy(memory);
  const std::string text(200, 'q');
  Expect(copy.Set(Cell{.row = 0, .column = 0}, text, CellKind::kStart)
             .has_value());
  const std::size_t held_before = memory.Held();

  auto group = copy.TakeGroup();

  Expect(group.has_value() && group->has_value());
  // The group's text is the copy's rope, shared: the bytes are held once.
  Expect(TextOf((**group).Cells().front().text) == text);
  const auto *held = copy.At(Cell{.row = 0, .column = 0});
  Expect(held != nullptr && held->text == (**group).Cells().front().text);
  // The group's cells and set ends are the only allocations it makes.
  Expect(memory.Held() - held_before < text.size());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,bugprone-unchecked-optional-access)

int main() {
  TestACellSetIsHeldWithItsKindAndIsChanged();
  TestEverySetMarksItsCellChangedAnEqualOneIncluded();
  TestAnEmptyTextClearsTheCellAndIsStillSent();
  TestATextOverTheLimitIsKeptAsFarAsTheCallerChecks();
  TestATextThatIsNotUtf8IsInvalidAndChangesNothing();
  TestANumberCellMustBeAFiniteNumberInNumberSyntax();
  TestAnEmptyNumberCellIsInvalidToo();
  TestAGroupHoldsTheChangedCellsInRowThenColumnOrder();
  TestNothingChangedGivesNoGroup();
  TestAGroupWaitsForItsAnswerBeforeTheNextGoes();
  TestAnAnswerWithNoGroupOutstandingIsRefused();
  TestARefusedGroupMarksItsCellsChangedAsTheAppLastSetThem();
  TestARefusedGroupOfACellClearedSinceSendsTheClear();
  TestASetEndsAt256Cells();
  TestASetEndsAt8192BytesOfText();
  TestAnEmptyTextCellCountsNoBytesButOneCell();
  TestAShrinkDropsTheCellsPastTheSizeAndTheirChange();
  TestAShrinkDropsACellOfAnOutstandingGroupFromItsRefusal();
  TestAReplayMarksEveryCellChangedWithNothingOutstanding();
  TestAReplayOfACopyWithNothingInItSendsNothing();
  TestAReplayDuringAnOutstandingGroupForgetsItsAnswer();
  TestAReplayAllocatesNothing();
  TestEveryAllocationFailingInSetChangesNothing();
  TestEveryAllocationFailingInTakeGroupKeepsTheCellsChanged();
  TestTakeGroupMovesTheTextsAndNeverCopiesTheirBytes();
  return check_status();
}
