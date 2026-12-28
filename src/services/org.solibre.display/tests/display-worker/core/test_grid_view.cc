// Covers: spreadsheet R13, R14, R15, R17, R21, R24
//
// A grid's cell area, the cells it shows and the text each draws, revealing a
// cell, scrolling both ways, both scroll bars, and the edit field's box moved
// by the scroll and clipped to the cell area, over fake times and a fake
// measure of 8 units a character.
#include "core/grid_view.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/grid_cells.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/grid_editor.h"
#include "scene/grid_geometry.h"
#include "scene/text_rope.h"

// The numbers are the cases' sizes, cells and times in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::GridCells;
using solibre::display::GridDrawn;
using solibre::display::GridEditor;
using solibre::display::GridGroup;
using solibre::display::GridKey;
using solibre::display::GridShown;
using solibre::display::GridView;
using solibre::display::scene::CellBox;
using solibre::display::scene::CellPos;
using solibre::display::scene::DefaultRopeAllocator;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

constexpr app::CellKind kStart = app::CellKind::kStart;
constexpr app::CellKind kNumber = app::CellKind::kNumber;
constexpr std::int64_t kSecond = 1'000'000;

double EightEach(std::string_view text) {
  return 8.0 * static_cast<double>(text.size());
}

// A sheet of `rows` by `columns` in a box of 800 by 520 units: with both bars
// the cell area is 740 by 484.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Sheet {
  explicit Sheet(std::uint32_t rows = 1000, std::uint32_t columns = 26,
                 double width = 800, double height = 520)
      : cells(DefaultRopeAllocator()),
        editor(rows, columns),
        view(rows, columns) {
    view.SetBox(width, height, 0);
  }

  void Set(std::uint32_t row, std::uint32_t column, std::string_view text,
           app::CellKind kind = kStart) {
    GridGroup group(DefaultRopeAllocator());
    Expect(group.Add({row, column, kind, text}));
    Expect(cells.Apply(group));
  }

  GridShown Shown(std::int64_t now = 0, double scale = 1) {
    return view.Shown(cells, editor, EightEach, scale, now);
  }

  GridShown ShownDrawn(std::int64_t now = 0, double scale = 1) {
    return view.Shown(cells, drawn, EightEach, scale, now);
  }

  GridCells cells;
  GridEditor editor;
  GridDrawn drawn;
  GridView view;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The text drawn in a cell, or `none`.
std::string TextAt(const GridShown &shown, std::uint32_t row,
                   std::uint32_t column) {
  for (const auto &cell : shown.cells) {
    if (cell.cell == CellPos{row, column}) {
      return cell.text;
    }
  }
  return "none";
}

void TestTheCellAreaIsTheGridLessHeadersAndTheBarsThatShow() {
  const Sheet big;
  const auto area = big.view.CellArea();
  Expect(area.x == 48 && area.y == 24);
  Expect(area.width == 800 - 48 - 12 && area.height == 520 - 24 - 12);
  const Sheet small(3, 3);
  const auto room = small.view.CellArea();
  Expect(room.width == 800 - 48 && room.height == 520 - 24);
  // Only the vertical bar shows: 100 rows of 24 over a short grid.
  const Sheet tall(100, 3);
  Expect(tall.view.CellArea().width == 800 - 48 - 12);
  Expect(tall.view.CellArea().height == 520 - 24);
}

void TestOnlyTheCellsInViewAreShown() {
  Sheet sheet(1000, 26);
  for (std::uint32_t row = 0; row < 40; ++row) {
    for (std::uint32_t column = 0; column < 12; ++column) {
      sheet.Set(row, column, "x");
    }
  }
  const GridShown top = sheet.Shown();
  Expect(top.cells.size() == std::size_t{21} * 8);
  Expect(TextAt(top, 0, 0) == "x");
  Expect(TextAt(top, 20, 7) == "x");
  Expect(TextAt(top, 21, 0) == "none");
  Expect(TextAt(top, 0, 8) == "none");
  Expect(top.cells.front().box.x == 48 && top.cells.front().box.y == 24);
  sheet.view.Reveal({30, 10}, 0);
  const GridShown scrolled = sheet.Shown();
  Expect(TextAt(scrolled, 30, 10) == "x");
  Expect(TextAt(scrolled, 0, 0) == "none");
  Expect(scrolled.cells.size() <= std::size_t{22} * 9);
}

void TestACellWithNoTextIsNotListed() {
  Sheet sheet;
  sheet.Set(1, 1, "a");
  const GridShown shown = sheet.Shown();
  Expect(shown.cells.size() == 1);
  Expect(shown.cells.front().cell == CellPos{1, 1});
  Expect(shown.cells.front().box.x == 48 + 100);
  Expect(shown.cells.front().box.y == 24 + 24);
  Expect(!shown.cells.front().at_end);
}

void TestAnEndCellAndANumberAreDrawnAtTheEnd() {
  Sheet sheet;
  sheet.Set(0, 0, "right", app::CellKind::kEnd);
  sheet.Set(1, 0, "42", kNumber);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "right");
  Expect(shown.cells[0].at_end);
  Expect(TextAt(shown, 1, 0) == "42");
  Expect(shown.cells[1].at_end);
}

void TestANumberIsFittedToTheCellLessItsPadding() {
  Sheet sheet;
  sheet.Set(0, 0, "0.3333333333333333", kNumber);
  sheet.Set(1, 0, "1000000000000", kNumber);
  sheet.Set(2, 0, "0.30000000000000004", kNumber);
  const GridShown shown = sheet.Shown();
  // 100 units less 4 each side: 92, 11 characters.
  Expect(TextAt(shown, 0, 0) == "0.333333333");
  Expect(TextAt(shown, 1, 0) == "1E+12");
  Expect(TextAt(shown, 2, 0) == "0.3");
}

void TestATypedPendingTextIsDrawnInPlaceOfTheShownText() {
  Sheet sheet;
  sheet.Set(0, 0, "shown");
  Expect(sheet.editor.Key(GridKey::kText, "ab", 100).events.size() == 1);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "ab");
  Expect(!shown.cells[0].at_end);
}

void TestAPendingEditStartedByF2IsDrawnAfterTheShownText() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  Expect(sheet.editor.Key(GridKey::kF2, "", 100).events.size() == 1);
  Expect(TextAt(sheet.Shown(), 0, 0) == "3");
  Expect(sheet.editor.Key(GridKey::kText, "4", 100).events.size() == 1);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "34");
  Expect(!shown.cells[0].at_end);
}

void TestAnEmptyTypedPendingEditDrawsNothing() {
  Sheet sheet;
  sheet.Set(0, 0, "shown");
  Expect(sheet.editor.Key(GridKey::kText, "a", 100).events.size() == 1);
  Expect(sheet.editor.Key(GridKey::kBackSpace, "", 100).events.size() == 1);
  Expect(TextAt(sheet.Shown(), 0, 0) == "none");
}

void TestACommitTextIsDrawnUntilTheCellIsSet() {
  Sheet sheet;
  sheet.Set(0, 0, "old");
  Expect(sheet.editor.Key(GridKey::kText, "5", 100).events.size() == 1);
  Expect(sheet.editor.Key(GridKey::kEnter, "", 100).events.size() == 2);
  Expect(TextAt(sheet.Shown(), 0, 0) == "5");
  const auto set = std::to_array<CellPos>({{0, 0}});
  sheet.editor.CellsSet(set);
  sheet.Set(0, 0, "5", kNumber);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "5");
  Expect(shown.cells[0].at_end);
}

void TestACommitThatFollowsTheInputIsDrawnAfterTheShownText() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  Expect(sheet.editor.Key(GridKey::kF2, "", 100).events.size() == 1);
  Expect(sheet.editor.Key(GridKey::kText, "4", 100).events.size() == 1);
  Expect(sheet.editor.Key(GridKey::kEnter, "", 100).events.size() == 2);
  Expect(TextAt(sheet.Shown(), 0, 0) == "34");
}

void TestWhatTheAppDrewSelectsAndShowsTheSameAsTheEditor() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  sheet.Set(1, 1, "old");
  sheet.drawn.Select({1, 1});
  Expect(sheet.ShownDrawn().selection.x == CellBox({1, 1}).x);
  Expect(sheet.ShownDrawn().columns[1].selected);
  Expect(sheet.ShownDrawn().rows[1].selected);
  sheet.drawn.SetPending("ab", true, false);
  Expect(TextAt(sheet.ShownDrawn(), 1, 1) == "ab");
  sheet.drawn.SetPending("ab", false, true);
  Expect(TextAt(sheet.ShownDrawn(), 1, 1) == "oldab");
  Expect(TextAt(sheet.ShownDrawn(), 0, 0) == "3");
  sheet.drawn.ClearPending();
  Expect(TextAt(sheet.ShownDrawn(), 1, 1) == "old");
}

void TestADrawnCommitShowsUntilTheCellIsSet() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  sheet.drawn.SetCommit({0, 0}, "4", true);
  Expect(TextAt(sheet.ShownDrawn(), 0, 0) == "34");
  sheet.drawn.SetCommit({0, 0}, "5", false);
  Expect(TextAt(sheet.ShownDrawn(), 0, 0) == "5");
  const auto set = std::to_array<CellPos>({{0, 0}});
  sheet.drawn.CellsSet(set);
  Expect(TextAt(sheet.ShownDrawn(), 0, 0) == "3");
}

void TestAResizeHoldsWhatWasDrawnInsideTheGrid() {
  Sheet sheet;
  sheet.drawn.Select({5, 6});
  sheet.drawn.SetCommit({0, 0}, "4", false);
  sheet.drawn.Resize(3, 4);
  Expect(sheet.drawn.Selected() == CellPos{2, 3});
  Expect(!sheet.drawn.CommitText({0, 0}).has_value());
}

void TestHeadersAreLettersAndNumbersWithTheSelectedOneMarked() {
  Sheet sheet;
  const auto moved = sheet.editor.Press(
      {solibre::display::scene::GridHit::Kind::kCell, {2, 1}}, 1, "", 100);
  Expect(moved.events.size() == 1);
  const GridShown shown = sheet.Shown();
  Expect(shown.columns.size() == 8);
  Expect(shown.columns[0].text == "A" && !shown.columns[0].selected);
  Expect(shown.columns[1].text == "B" && shown.columns[1].selected);
  Expect(shown.rows.size() == 21);
  Expect(shown.rows[0].text == "1" && !shown.rows[0].selected);
  Expect(shown.rows[2].text == "3" && shown.rows[2].selected);
  Expect(shown.columns[1].box.x == 48 + 100);
  Expect(shown.rows[2].box.y == 24 + 48);
  Expect(shown.selection.x == 48 + 100 && shown.selection.y == 24 + 48);
  Expect(shown.selection.width == 100 && shown.selection.height == 24);
}

void TestHeadersScrollOnlyAlongTheirAxis() {
  Sheet sheet;
  sheet.view.Y().ScrollBy(100, 0);
  sheet.view.X().ScrollBy(250, 0);
  const GridShown shown = sheet.Shown();
  // Column C starts at 200 and is cut at 250: its box starts at 48 - 50.
  Expect(shown.columns.front().text == "C");
  Expect(shown.columns.front().box.x == 48 - 50);
  // Rows scroll down by 100: row 5 (index 4) starts at 96, so at 24 - 4.
  Expect(shown.rows.front().text == "5");
  Expect(shown.rows.front().box.y == 24 - 4);
}

void TestARevealScrollsTheLeastItMust() {
  Sheet sheet;
  sheet.view.Reveal({10, 3}, 0);
  Expect(sheet.view.ScrollX(0) == 0 && sheet.view.ScrollY(0) == 0);
  sheet.view.Reveal({30, 0}, 0);
  Expect(sheet.view.ScrollY(0) == 31 * 24 - 484);
  sheet.view.Reveal({30, 10}, 0);
  Expect(sheet.view.ScrollX(0) == 11 * 100 - 740);
  sheet.view.Reveal({0, 0}, 0);
  Expect(sheet.view.ScrollX(0) == 0 && sheet.view.ScrollY(0) == 0);
}

void TestTheWheelScrollsBothWays() {
  Sheet sheet;
  sheet.view.OnScroll(worker::ScrollSource::kWheel, 0, 120, false, 0);
  Expect(sheet.view.ScrollY(kSecond) == 48);
  Expect(sheet.view.ScrollX(kSecond) == 0);
  sheet.view.OnScroll(worker::ScrollSource::kWheel, 240, 0, false, kSecond);
  Expect(sheet.view.ScrollX(2 * kSecond) == 96);
  Expect(sheet.view.ScrollY(2 * kSecond) == 48);
}

void TestATouchpadScrollsBothWaysAtOnce() {
  Sheet sheet;
  // Points are 1/256 of a unit.
  sheet.view.OnScroll(worker::ScrollSource::kContinuous, 256 * 30, 256 * 20,
                      false, 0);
  Expect(sheet.view.ScrollX(0) == 30);
  Expect(sheet.view.ScrollY(0) == 20);
  sheet.view.OnScroll(worker::ScrollSource::kContinuous, -256 * 100, 0, false,
                      kSecond);
  Expect(sheet.view.ScrollX(kSecond) == 0);
}

void TestTheEditFieldFollowsTheScrollAndIsClipped() {
  Sheet sheet;
  const CellPos cell{30, 10};
  sheet.view.Reveal(cell, 0);
  const auto place = sheet.view.EditFieldBox(cell, 0);
  Expect(place.visible);
  Expect(place.box.width == 100 && place.box.height == 24);
  Expect(place.shown.x >= 48 && place.shown.y >= 24);
  Expect(place.shown.x + place.shown.width <= 48 + 740);
  Expect(place.shown.y + place.shown.height <= 24 + 484);
  sheet.view.Y().ScrollBy(10, 0);
  Expect(sheet.view.EditFieldBox(cell, 0).box.y == place.box.y - 10);
}

void TestAPartlyHiddenEditFieldShowsOnlyItsVisiblePart() {
  Sheet sheet;
  sheet.view.Y().ScrollBy(60, 0);
  const auto place = sheet.view.EditFieldBox({2, 0}, 0);
  Expect(place.visible);
  Expect(place.box.y == 24 + 48 - 60);
  Expect(place.shown.y == 24 && place.shown.height == 12);
  Expect(place.shown.x == place.box.x && place.shown.width == 100);
}

void TestAWhollyHiddenEditFieldIsNotVisible() {
  Sheet sheet;
  sheet.view.Y().ScrollBy(5000, 0);
  Expect(!sheet.view.EditFieldBox({0, 0}, 0).visible);
  Expect(!sheet.view.EditFieldBox({999, 25}, 0).visible);
  Sheet across;
  across.view.X().ScrollBy(1000, 0);
  Expect(!across.view.EditFieldBox({0, 0}, 0).visible);
}

void TestEachBarShowsOnlyForContentLargerThanTheArea() {
  Sheet sheet;
  const GridShown shown = sheet.Shown();
  Expect(shown.bar_x.present && shown.bar_y.present);
  Expect(shown.bar_y.band.x == 800 - 12 && shown.bar_y.band.y == 24);
  Expect(shown.bar_y.band.width == 12 && shown.bar_y.band.height == 484);
  Expect(shown.bar_x.band.y == 520 - 12 && shown.bar_x.band.x == 48);
  Expect(shown.bar_x.band.width == 740 && shown.bar_x.band.height == 12);
  // A thumb is the share of the content shown, and moves with the offset.
  Expect(shown.bar_y.thumb.y == 24);
  Expect(shown.bar_y.thumb.height < 484 && shown.bar_y.thumb.height >= 24);
  sheet.view.Y().ScrollBy(1e9, 0);
  const GridShown end = sheet.Shown();
  Expect(end.bar_y.thumb.y + end.bar_y.thumb.height == 24 + 484);
  Sheet small(3, 3);
  const GridShown fits = small.Shown();
  Expect(!fits.bar_x.present && !fits.bar_y.present);
}

void TestANumberIsFittedOncePerDigitsAndScale() {
  Sheet sheet;
  sheet.Set(0, 0, "0.3333333333333333", kNumber);
  sheet.Set(1, 0, "0.3333333333333333", kNumber);
  std::size_t calls = 0;
  const auto counting = [&calls](std::string_view text) {
    ++calls;
    return EightEach(text);
  };
  static_cast<void>(
      sheet.view.Shown(sheet.cells, sheet.editor, counting, 1, 0));
  const std::size_t first = calls;
  Expect(first > 0);
  Expect(sheet.view.Fitted() == 1);
  static_cast<void>(
      sheet.view.Shown(sheet.cells, sheet.editor, counting, 1, 0));
  Expect(calls == first);
  // Another scale measures again.
  static_cast<void>(
      sheet.view.Shown(sheet.cells, sheet.editor, counting, 2, 0));
  Expect(calls > first);
  const std::size_t second = calls;
  sheet.view.ForgetFits();
  Expect(sheet.view.Fitted() == 0);
  static_cast<void>(
      sheet.view.Shown(sheet.cells, sheet.editor, counting, 2, 0));
  Expect(calls > second);
}

void TestTheFittedNumbersAreBounded() {
  Sheet sheet;
  for (std::uint32_t i = 0; i < 20; ++i) {
    for (std::uint32_t column = 0; column < 7; ++column) {
      sheet.Set(i, column, std::to_string(i * 10 + column) + ".5", kNumber);
    }
  }
  static_cast<void>(sheet.Shown());
  Expect(sheet.view.Fitted() <= solibre::display::kMostFittedNumbers);
  Expect(sheet.view.Fitted() > 100);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCellAreaIsTheGridLessHeadersAndTheBarsThatShow();
  TestOnlyTheCellsInViewAreShown();
  TestACellWithNoTextIsNotListed();
  TestAnEndCellAndANumberAreDrawnAtTheEnd();
  TestANumberIsFittedToTheCellLessItsPadding();
  TestATypedPendingTextIsDrawnInPlaceOfTheShownText();
  TestAPendingEditStartedByF2IsDrawnAfterTheShownText();
  TestAnEmptyTypedPendingEditDrawsNothing();
  TestACommitTextIsDrawnUntilTheCellIsSet();
  TestACommitThatFollowsTheInputIsDrawnAfterTheShownText();
  TestWhatTheAppDrewSelectsAndShowsTheSameAsTheEditor();
  TestADrawnCommitShowsUntilTheCellIsSet();
  TestAResizeHoldsWhatWasDrawnInsideTheGrid();
  TestHeadersAreLettersAndNumbersWithTheSelectedOneMarked();
  TestHeadersScrollOnlyAlongTheirAxis();
  TestARevealScrollsTheLeastItMust();
  TestTheWheelScrollsBothWays();
  TestATouchpadScrollsBothWaysAtOnce();
  TestTheEditFieldFollowsTheScrollAndIsClipped();
  TestAPartlyHiddenEditFieldShowsOnlyItsVisiblePart();
  TestAWhollyHiddenEditFieldIsNotVisible();
  TestEachBarShowsOnlyForContentLargerThanTheArea();
  TestANumberIsFittedOncePerDigitsAndScale();
  TestTheFittedNumbersAreBounded();
  return check_status();
}
