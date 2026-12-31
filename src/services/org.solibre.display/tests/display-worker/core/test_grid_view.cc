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
#include "core/number_fit.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/grid_geometry.h"
#include "scene/text_rope.h"

// The numbers are the cases' sizes, cells and times in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CellEditorPlace;
using solibre::display::GridCells;
using solibre::display::GridDrawn;
using solibre::display::GridGroup;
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

// Narrower, so a text can need exactly the cell's 100 units: 23 characters.
double FourEach(std::string_view text) {
  return 4.0 * static_cast<double>(text.size());
}

// A sheet of `rows` by `columns` in a box of 800 by 520 units: with both bars
// the cell area is 740 by 484.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Sheet {
  explicit Sheet(std::uint32_t rows = 1000, std::uint32_t columns = 26,
                 double width = 800, double height = 520)
      : cells(DefaultRopeAllocator()), view(rows, columns) {
    view.SetBox(width, height, 0);
  }

  void Set(std::uint32_t row, std::uint32_t column, std::string_view text,
           app::CellKind kind = kStart) {
    GridGroup group(DefaultRopeAllocator());
    Expect(
        group.Add({.row = row, .column = column, .kind = kind, .text = text}));
    Expect(cells.Apply(group));
  }

  GridShown Shown(std::int64_t now = 0, double scale = 1) {
    return view.Shown(cells, drawn, measure, scale, now);
  }

  // The cell editor of `cell` holding `text`.
  [[nodiscard]] CellEditorPlace Editor(CellPos cell, std::string_view text = "",
                                       std::int64_t now = 0) const {
    return view.CellEditorBox(cell, cells, text, measure, now);
  }

  GridCells cells;
  GridDrawn drawn;
  GridView view;
  solibre::display::TextMeasure measure = EightEach;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The text drawn in a cell, or `none`.
std::string TextAt(const GridShown &shown, std::uint32_t row,
                   std::uint32_t column) {
  for (const auto &cell : shown.cells) {
    if (cell.cell == CellPos{.row = row, .column = column}) {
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
  sheet.view.Reveal({.row = 30, .column = 10}, 0);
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
  Expect(shown.cells.front().cell == CellPos{.row = 1, .column = 1});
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
  sheet.drawn.SetPending("ab", true, false);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "ab");
  Expect(!shown.cells[0].at_end);
}

void TestAPendingEditStartedByF2IsDrawnAfterTheShownText() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  sheet.drawn.SetPending("", false, false);
  Expect(TextAt(sheet.Shown(), 0, 0) == "3");
  sheet.drawn.SetPending("4", false, false);
  const GridShown shown = sheet.Shown();
  Expect(TextAt(shown, 0, 0) == "34");
  // It fits the cell, so it stays at the end (grid-editor-follow-ups R25).
  Expect(shown.cells[0].at_end);
}

// Whether the cell A1 of `kind`, holding 7 and drawn with `text` as its
// pending text, or its commit text when `commit`, is drawn at the end.
bool EndsAt(app::CellKind kind, std::string_view text, bool commit,
            const solibre::display::TextMeasure &measure) {
  Sheet sheet;
  sheet.measure = measure;
  sheet.Set(0, 0, "7", kind);
  if (commit) {
    sheet.drawn.SetCommit({.row = 0, .column = 0}, text, false);
  } else {
    sheet.drawn.SetPending(text, true, false);
  }
  return sheet.Shown().cells[0].at_end;
}

// Whether the pending text in a cell of `kind` is drawn at the end.
bool PendingEndsAt(app::CellKind kind, std::string_view text,
                   const solibre::display::TextMeasure &measure = EightEach) {
  return EndsAt(kind, text, false, measure);
}

// Whether the commit text in a cell of `kind` is drawn at the end.
bool CommitEndsAt(app::CellKind kind, std::string_view text,
                  const solibre::display::TextMeasure &measure = EightEach) {
  return EndsAt(kind, text, true, measure);
}

// Covers: grid-editor-follow-ups R25
void TestARightAlignedCellsPendingAndCommitTextsFollowTheFitRule() {
  // 8 units a character and 4 of padding each side: 11 characters fit the
  // cell's 100 units, 12 need 104.
  for (const app::CellKind kind : {kNumber, app::CellKind::kEnd}) {
    Expect(PendingEndsAt(kind, "12345678901"));
    Expect(!PendingEndsAt(kind, "123456789012"));
    Expect(CommitEndsAt(kind, "12345678901"));
    Expect(!CommitEndsAt(kind, "123456789012"));
  }
}

// Covers: grid-editor-follow-ups R25
void TestATextNeedingExactlyTheCellsWidthStillEndsAtTheEnd() {
  // 4 units a character: 23 characters need exactly 100, 24 need 104.
  const std::string exact(23, 'x');
  const std::string over(24, 'x');
  for (const app::CellKind kind : {kNumber, app::CellKind::kEnd}) {
    Expect(PendingEndsAt(kind, exact, FourEach));
    Expect(!PendingEndsAt(kind, over, FourEach));
    Expect(CommitEndsAt(kind, exact, FourEach));
    Expect(!CommitEndsAt(kind, over, FourEach));
  }
}

// Covers: grid-editor-follow-ups R25
void TestAStartCellAndAnEmptyCellDrawPendingAndCommitTextsAtTheStart() {
  Expect(!PendingEndsAt(kStart, "12"));
  Expect(!CommitEndsAt(kStart, "12"));
  Sheet empty;
  empty.drawn.SetPending("12", true, false);
  empty.drawn.SetCommit({.row = 1, .column = 0}, "12", false);
  const GridShown shown = empty.Shown();
  Expect(!shown.cells[0].at_end && !shown.cells[1].at_end);
}

void TestAnEmptyTypedPendingEditDrawsNothing() {
  Sheet sheet;
  sheet.Set(0, 0, "shown");
  sheet.drawn.SetPending("", true, false);
  Expect(TextAt(sheet.Shown(), 0, 0) == "none");
}

void TestWhatTheAppDrewSelectsAndShowsTheSelectedCell() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  sheet.Set(1, 1, "old");
  sheet.drawn.Select({.row = 1, .column = 1});
  Expect(sheet.Shown().selection.x == CellBox({.row = 1, .column = 1}).x);
  Expect(sheet.Shown().columns[1].selected);
  Expect(sheet.Shown().rows[1].selected);
  sheet.drawn.SetPending("ab", true, false);
  Expect(TextAt(sheet.Shown(), 1, 1) == "ab");
  sheet.drawn.SetPending("ab", false, true);
  Expect(TextAt(sheet.Shown(), 1, 1) == "oldab");
  Expect(TextAt(sheet.Shown(), 0, 0) == "3");
  sheet.drawn.ClearPending();
  Expect(TextAt(sheet.Shown(), 1, 1) == "old");
}

void TestACommitIsDrawnUntilTheCellIsSet() {
  Sheet sheet;
  sheet.Set(0, 0, "3", kNumber);
  sheet.drawn.SetCommit({.row = 0, .column = 0}, "4", true);
  Expect(TextAt(sheet.Shown(), 0, 0) == "34");
  sheet.drawn.SetCommit({.row = 0, .column = 0}, "5", false);
  Expect(TextAt(sheet.Shown(), 0, 0) == "5");
  const auto set = std::to_array<CellPos>({{.row = 0, .column = 0}});
  sheet.drawn.CellsSet(set);
  Expect(TextAt(sheet.Shown(), 0, 0) == "3");
  Expect(sheet.Shown().cells[0].at_end);
}

void TestAResizeHoldsWhatWasDrawnInsideTheGrid() {
  Sheet sheet;
  sheet.drawn.Select({.row = 5, .column = 6});
  sheet.drawn.SetCommit({.row = 0, .column = 0}, "4", false);
  sheet.drawn.Resize(3, 4);
  Expect(sheet.drawn.Selected() == CellPos{.row = 2, .column = 3});
  Expect(!sheet.drawn.CommitText({.row = 0, .column = 0}).has_value());
}

void TestHeadersAreLettersAndNumbersWithTheSelectedOneMarked() {
  Sheet sheet;
  sheet.drawn.Select({.row = 2, .column = 1});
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
  sheet.view.Reveal({.row = 10, .column = 3}, 0);
  Expect(sheet.view.ScrollX(0) == 0 && sheet.view.ScrollY(0) == 0);
  sheet.view.Reveal({.row = 30, .column = 0}, 0);
  Expect(sheet.view.ScrollY(0) == 31 * 24 - 484);
  sheet.view.Reveal({.row = 30, .column = 10}, 0);
  Expect(sheet.view.ScrollX(0) == 11 * 100 - 740);
  sheet.view.Reveal({.row = 0, .column = 0}, 0);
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

void TestTheCellEditorFollowsTheScrollAndIsClipped() {
  Sheet sheet;
  const CellPos cell{.row = 30, .column = 10};
  sheet.view.Reveal(cell, 0);
  const auto place = sheet.Editor(cell);
  Expect(place.visible);
  Expect(place.box.width == 100 && place.box.height == 24);
  Expect(place.shown.x >= 48 && place.shown.y >= 24);
  Expect(place.shown.x + place.shown.width <= 48 + 740);
  Expect(place.shown.y + place.shown.height <= 24 + 484);
  sheet.view.Y().ScrollBy(10, 0);
  Expect(sheet.Editor(cell).box.y == place.box.y - 10);
}

void TestAPartlyHiddenCellEditorShowsOnlyItsVisiblePart() {
  Sheet sheet;
  sheet.view.Y().ScrollBy(60, 0);
  const auto place = sheet.Editor({.row = 2, .column = 0});
  Expect(place.visible);
  Expect(place.box.y == 24 + 48 - 60);
  Expect(place.shown.y == 24 && place.shown.height == 12);
  Expect(place.shown.x == place.box.x && place.shown.width == 100);
}

void TestAWhollyHiddenCellEditorIsNotVisible() {
  Sheet sheet;
  sheet.view.Y().ScrollBy(5000, 0);
  Expect(!sheet.Editor({.row = 0, .column = 0}).visible);
  Expect(!sheet.Editor({.row = 999, .column = 25}).visible);
  Sheet across;
  across.view.X().ScrollBy(1000, 0);
  Expect(!across.Editor({.row = 0, .column = 0}).visible);
}

// Covers: grid-editor-follow-ups R14
void TestTheCellEditorIsAsWideAsItsTextNeedsAtLeastTheCell() {
  const Sheet sheet;
  const CellPos cell{.row = 1, .column = 1};
  // 8 units a character and 4 of padding each side.
  Expect(sheet.Editor(cell, "").box.width == 100);
  Expect(sheet.Editor(cell, "hi").box.width == 100);
  // 11 characters need exactly 96 and 12 need 104.
  Expect(sheet.Editor(cell, "12345678901").box.width == 100);
  Expect(sheet.Editor(cell, "123456789012").box.width == 104);
  // 18 characters need 152, and it grows right from the cell's left edge.
  const auto grown = sheet.Editor(cell, "123456789012345678");
  Expect(grown.box.width == 152 && grown.box.height == 24);
  Expect(grown.box.x == 48 + 100 && grown.box.y == 24 + 24);
  Expect(grown.visible && grown.shown.width == 152);
  // Deleting narrows it back, down to the cell's width.
  Expect(sheet.Editor(cell, "1234567890123").box.width == 112);
  Expect(sheet.Editor(cell, "123").box.width == 100);
}

// Covers: grid-editor-follow-ups R14, R15
void TestTheCellEditorStopsAtTheLimitEdge() {
  // 3 columns end at 48 + 300; the cell area is 752 wide, so the last
  // column's edge is nearer.
  const Sheet small(3, 3);
  const CellPos last{.row = 0, .column = 2};
  const std::string long_text(60, 'x');
  const auto at_edge = small.Editor(last, std::string(24, 'x'));
  // 24 characters need 200: the cell's left edge 248 plus 200 is 448, past
  // the column's edge 348, so the editor ends there.
  Expect(at_edge.box.x == 248 && at_edge.box.width == 100);
  const CellPos first{.row = 0, .column = 0};
  // From A, 300 units reach the last column's edge exactly: 36 characters
  // need 296, 37 need 304.
  Expect(small.Editor(first, std::string(36, 'x')).box.width == 296);
  Expect(small.Editor(first, std::string(37, 'x')).box.width == 300);
  Expect(small.Editor(first, long_text).box.width == 300);
  // With both bars the cell area ends at 48 + 740, nearer than column Z's.
  const Sheet big;
  const CellPos middle{.row = 0, .column = 5};
  const double room = 48 + 740 - (48 + 500);
  Expect(big.Editor(middle, long_text).box.width == room);
  Expect(big.Editor(middle, long_text).shown.x + room == 48 + 740);
}

// Covers: grid-editor-follow-ups R14, R19
void TestATextNeedingExactlyTheCellsWidthKeepsItAndEndsAtTheEnd() {
  Sheet sheet;
  sheet.measure = FourEach;
  sheet.Set(0, 0, "7", kNumber);
  const CellPos cell{.row = 0, .column = 0};
  // 23 characters need exactly 100: the cell's width, still at the end.
  const auto exact = sheet.Editor(cell, std::string(23, 'x'));
  Expect(exact.box.width == 100 && exact.at_end);
  // 24 need 104: the editor grows, and the text moves to the text place.
  const auto over = sheet.Editor(cell, std::string(24, 'x'));
  Expect(over.box.width == 104 && !over.at_end);
}

// Covers: grid-editor-follow-ups R14, R15
void TestATextMeetingTheLimitEdgeExactlyFillsTheRoom() {
  Sheet sheet;
  sheet.measure = FourEach;
  // Column F starts at 48 + 500 and the area ends at 48 + 740: 240 of room.
  const CellPos cell{.row = 0, .column = 5};
  // 58 characters need exactly 240, and 57 need 236.
  Expect(sheet.Editor(cell, std::string(57, 'x')).box.width == 236);
  Expect(sheet.Editor(cell, std::string(58, 'x')).box.width == 240);
  Expect(sheet.Editor(cell, std::string(59, 'x')).box.width == 240);
}

// Covers: grid-editor-follow-ups R14, R19
void TestTheGrownWidthIsWholeDevicePixels() {
  Sheet sheet;
  sheet.measure = [](std::string_view) { return 100.2; };
  const CellPos cell{.row = 0, .column = 0};
  // 108.2 units needed: 109 device pixels at scale 1, 216.4 -> 217 at 2.
  // A frame at each scale first: the editor's box rounds to the scale of the
  // view's last `Shown`.
  static_cast<void>(sheet.Shown(0, 1));
  Expect(sheet.Editor(cell, "x").box.width == 109);
  static_cast<void>(sheet.Shown(0, 2));
  Expect(sheet.Editor(cell, "x").box.width == 108.5);
}

// Covers: grid-editor-follow-ups R14, R16
void TestACellPartlyUnderTheVerticalBarKeepsItsWidth() {
  const Sheet sheet;
  // Column H (7) spans 748 to 848 and the area ends at 788.
  const CellPos cell{.row = 0, .column = 7};
  const auto place = sheet.Editor(cell, std::string(40, 'x'));
  Expect(place.box.x == 48 + 700 && place.box.width == 100);
  Expect(place.visible && place.shown.x + place.shown.width == 48 + 740);
}

// Covers: grid-editor-follow-ups R16
void TestAGrownCellEditorMovesWithItsCellAndStaysInTheArea() {
  Sheet sheet;
  const CellPos cell{.row = 2, .column = 3};
  const std::string text(18, 'x');
  const auto before = sheet.Editor(cell, text);
  sheet.view.X().ScrollBy(50, 0);
  sheet.view.Y().ScrollBy(60, 0);
  const auto after = sheet.Editor(cell, text);
  Expect(after.box.x == before.box.x - 50 && after.box.width == 152);
  Expect(after.box.y == before.box.y - 60);
  Expect(after.shown.x >= 48 && after.shown.y >= 24);
  Expect(after.shown.x + after.shown.width <= 48 + 740);
  Expect(after.shown.y + after.shown.height <= 24 + 484);
}

// Covers: grid-editor-follow-ups R19, R25
void TestTheCellEditorsTextEndsAtTheEndOnlyWhileItFitsARightAlignedCell() {
  Sheet sheet;
  sheet.Set(0, 0, "7", kNumber);
  sheet.Set(1, 0, "7", app::CellKind::kEnd);
  sheet.Set(2, 0, "7", kStart);
  for (const std::uint32_t row : {0U, 1U}) {
    const CellPos cell{.row = row, .column = 0};
    Expect(sheet.Editor(cell, "12345678901").at_end);
    Expect(!sheet.Editor(cell, "123456789012").at_end);
  }
  Expect(!sheet.Editor({.row = 2, .column = 0}, "12").at_end);
  // An empty cell has no kind: start-aligned.
  Expect(!sheet.Editor({.row = 3, .column = 0}, "12").at_end);
}

// Covers: grid-editor-follow-ups R14, R18, R21
void TestShownPlacesTheOpenCellEditorAndOutlinesIt() {
  Sheet sheet;
  const CellPos cell{.row = 1, .column = 1};
  sheet.drawn.Select(cell);
  const std::string text(18, 'x');
  const GridShown closed = sheet.Shown();
  Expect(!closed.cell_editor.has_value());
  Expect(closed.selection.width == 100);
  const GridShown open = sheet.view.Shown(
      sheet.cells, sheet.drawn, EightEach, 1, 0,
      solibre::display::OpenCellEditor{.cell = cell, .text = text});
  const CellEditorPlace place = open.cell_editor.value_or(CellEditorPlace{});
  Expect(open.cell_editor.has_value());
  Expect(place.box.width == 152);
  Expect(open.selection.x == place.box.x);
  Expect(open.selection.width == 152 && open.selection.height == 24);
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
  static_cast<void>(sheet.view.Shown(sheet.cells, sheet.drawn, counting, 1, 0));
  const std::size_t first = calls;
  Expect(first > 0);
  Expect(sheet.view.Fitted() == 1);
  static_cast<void>(sheet.view.Shown(sheet.cells, sheet.drawn, counting, 1, 0));
  Expect(calls == first);
  // Another scale measures again.
  static_cast<void>(sheet.view.Shown(sheet.cells, sheet.drawn, counting, 2, 0));
  Expect(calls > first);
  const std::size_t second = calls;
  sheet.view.ForgetFits();
  Expect(sheet.view.Fitted() == 0);
  static_cast<void>(sheet.view.Shown(sheet.cells, sheet.drawn, counting, 2, 0));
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
  TestARightAlignedCellsPendingAndCommitTextsFollowTheFitRule();
  TestATextNeedingExactlyTheCellsWidthStillEndsAtTheEnd();
  TestAStartCellAndAnEmptyCellDrawPendingAndCommitTextsAtTheStart();
  TestAnEmptyTypedPendingEditDrawsNothing();
  TestWhatTheAppDrewSelectsAndShowsTheSelectedCell();
  TestACommitIsDrawnUntilTheCellIsSet();
  TestAResizeHoldsWhatWasDrawnInsideTheGrid();
  TestHeadersAreLettersAndNumbersWithTheSelectedOneMarked();
  TestHeadersScrollOnlyAlongTheirAxis();
  TestARevealScrollsTheLeastItMust();
  TestTheWheelScrollsBothWays();
  TestATouchpadScrollsBothWaysAtOnce();
  TestTheCellEditorFollowsTheScrollAndIsClipped();
  TestAPartlyHiddenCellEditorShowsOnlyItsVisiblePart();
  TestAWhollyHiddenCellEditorIsNotVisible();
  TestTheCellEditorIsAsWideAsItsTextNeedsAtLeastTheCell();
  TestTheCellEditorStopsAtTheLimitEdge();
  TestATextNeedingExactlyTheCellsWidthKeepsItAndEndsAtTheEnd();
  TestATextMeetingTheLimitEdgeExactlyFillsTheRoom();
  TestTheGrownWidthIsWholeDevicePixels();
  TestACellPartlyUnderTheVerticalBarKeepsItsWidth();
  TestAGrownCellEditorMovesWithItsCellAndStaysInTheArea();
  TestTheCellEditorsTextEndsAtTheEndOnlyWhileItFitsARightAlignedCell();
  TestShownPlacesTheOpenCellEditorAndOutlinesIt();
  TestEachBarShowsOnlyForContentLargerThanTheArea();
  TestANumberIsFittedOncePerDigitsAndScale();
  TestTheFittedNumbersAreBounded();
  return check_status();
}
