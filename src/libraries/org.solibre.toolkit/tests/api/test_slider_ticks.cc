// Covers: slider-follow-ups R11, R12, R13, R14
//
// A slider's tick marks: the boxes of their line, and what the calls that set
// them send over a fake platform.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/slider_ticks.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/tick_layout.h"
#include "protocol/app.h"
// jscpd:ignore-end

// The numbers are sizes, in units, and shares of 65,535.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::detail::Axis;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::ShownMark;
using solibre::toolkit::detail::SliderLineLook;
using solibre::toolkit::detail::TickLine;
using solibre::toolkit::detail::TickLook;

constexpr double kKnob = 16;

// Both ends, a quarter and the middle.
std::vector<ShownMark> FourMarks() {
  return {{.share = 0, .end = true},
          {.share = 0.25},
          {.share = 0.5, .middle = true},
          {.share = 1, .end = true}};
}

// The node of a line's box, and the record of one of its parts.
const NodeState &LineOf(const TickLine &line) {
  return line.Box().Node().State();
}

// The records of a line's cells, in order, and of the marks in each.
std::vector<Properties> CellsOf(const TickLine &line) {
  std::vector<Properties> cells;
  for (const NodeState *cell : LineOf(line).Children()) {
    cells.push_back(cell->Props());
  }
  return cells;
}

std::vector<Properties> MarksOf(const TickLine &line, std::size_t cell) {
  std::vector<Properties> marks;
  if (cell < LineOf(line).Children().size()) {
    for (const NodeState *mark : LineOf(line).Children().at(cell)->Children()) {
      marks.push_back(mark->Props());
    }
  }
  return marks;
}

// The mark `index` of `marks`, or a box of no size when there is none.
Properties Nth(const std::vector<Properties> &marks, std::size_t index) {
  return index < marks.size() ? marks.at(index) : Properties{};
}

std::vector<int> GrowsOf(const TickLine &line) {
  std::vector<int> grows;
  for (const Properties &cell : CellsOf(line)) {
    grows.push_back(cell.item.grow);
  }
  return grows;
}

// Whether a mark's box is `width` by `height` units at (x, y) of its cell.
bool IsAt(const Properties &mark, int x, int y, int width, int height) {
  return mark.item.x == x && mark.item.y == y && mark.item.width == width &&
         mark.item.height == height;
}

// Covers: slider-follow-ups R12
void TestTheLineIsAsLongAsTheSliderAndAsThickAsTheChoicesSay() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  const Properties set = LineOf(line).Props();

  Expect(set.direction == app::Direction::kRow);
  Expect(set.item.width == 160 && set.item.height == 44);
  Expect(set.item.grow == 1);
  Expect(set.item.align_self == app::AlignSelf::kStretch);
  Expect(set.align_items == app::Align::kCentre);
}

// Covers: slider-follow-ups R7
void TestTheLineIsInsetSoThatAMarksCenterIsTheKnobs() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  const Properties set = LineOf(line).Props();

  Expect(set.container.padding_left == "7.5");
  Expect(set.container.padding_right == "8.5");
}

// Covers: slider-follow-ups R7
void TestTheCellsShareTheTrackAsTheKnobDoes() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  Expect(GrowsOf(line) == std::vector<int>{0, 16384, 16384, 32767, 0});
  for (const Properties &cell : CellsOf(line)) {
    Expect(cell.direction == app::Direction::kNone);
    Expect(cell.item.width == 0 && cell.item.height == 44);
  }
}

// Covers: slider-follow-ups R11, R12, R14
void TestEachMarkIsAtItsCellsStartBelowTheKnob() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  Expect(MarksOf(line, 0).empty());
  for (std::size_t cell = 1; cell <= 4; ++cell) {
    const auto marks = MarksOf(line, cell);
    // The ends and the middle are 4 units longer.
    const int length = cell == 2 ? 6 : 10;
    Expect(marks.size() == 1 && IsAt(Nth(marks, 0), 0, 34, 1, length));
    Expect(Nth(marks, 0).container.fill == "slider.tick");
  }
}

// Covers: slider-follow-ups R11, R12
void TestAColumnRunsFromTheMaximumAndItsMarksAreBesideTheKnob() {
  const TickLine line(Axis::kColumn, TickLook{}, kKnob, FourMarks());

  const Properties set = LineOf(line).Props();

  Expect(set.direction == app::Direction::kColumn);
  Expect(set.item.width == 44 && set.item.height == 160);
  Expect(set.container.padding_top == "7.5");
  Expect(set.container.padding_bottom == "8.5");
  // 65,535 less the share of each, from the greatest.
  Expect(GrowsOf(line) == std::vector<int>{0, 32767, 16384, 16384, 0});
  Expect(IsAt(Nth(MarksOf(line, 1), 0), 34, 0, 10, 1));
  Expect(IsAt(Nth(MarksOf(line, 3), 0), 34, 0, 6, 1));
}

// Covers: slider-follow-ups R11, R12
void TestBothSidesHaveEachMark() {
  const TickLine line(Axis::kRow, TickLook{.both_sides = true}, kKnob,
                      FourMarks());

  const auto marks = MarksOf(line, 2);

  Expect(marks.size() == 2);
  Expect(IsAt(Nth(marks, 0), 0, 34, 1, 6));
  Expect(IsAt(Nth(marks, 1), 0, 4, 1, 6));
}

// Covers: slider-follow-ups R12, R13
void TestABarNotCenteredStartsTheCellsAtTheEdge() {
  const TickLine line(Axis::kRow, TickLook{.centered = false}, kKnob,
                      FourMarks());

  const Properties set = LineOf(line).Props();

  Expect(set.item.height == 34);
  Expect(set.align_items == app::Align::kStart);
  Expect(IsAt(Nth(MarksOf(line, 2), 0), 0, 24, 1, 6));
}

// Covers: slider-follow-ups R11, R14
void TestThickAndColoredMarksAreThickAndColored() {
  const TickLine line(Axis::kRow,
                      TickLook{.thickness = 2, .role = "slider.tick.faint"},
                      kKnob, FourMarks());

  const Properties set = LineOf(line).Props();
  const auto marks = MarksOf(line, 2);

  Expect(set.container.padding_left == "7" &&
         set.container.padding_right == "9");
  Expect(Nth(marks, 0).item.width == 2);
  Expect(Nth(marks, 0).container.fill == "slider.tick.faint");
}

// Covers: slider-follow-ups R12
void TestALineWithNoMarksHasOnlyItsThickness() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, {});

  Expect(CellsOf(line).empty());
  Expect(LineOf(line).Props().item.height == 44);
}

// Covers: slider-follow-ups R4
void TestALineSaysWhetherItAlreadyShowsALookAndMarks() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  auto fewer = FourMarks();
  fewer.pop_back();

  Expect(line.Shows(TickLook{}, FourMarks()));
  Expect(!line.Shows(TickLook{.both_sides = true}, FourMarks()));
  Expect(!line.Shows(TickLook{}, fewer));
}

// Covers: slider-follow-ups R12
void TestALineOfABarNotCenteredPutsWhatItHoldsByTheKnobsCenter() {
  for (const Axis axis : {Axis::kRow, Axis::kColumn}) {
    for (const bool knob : {false, true}) {
      const Properties set = SliderLineLook(axis, knob, 16, 12);
      const std::string &across = axis == Axis::kRow
                                      ? set.container.padding_top
                                      : set.container.padding_left;
      Expect(set.align_items == app::Align::kStart);
      // 12 less half the knob, or half the 4-unit track.
      Expect(across == (knob ? "4" : "10"));
    }
  }
}

}  // namespace

int main() {
  TestTheLineIsAsLongAsTheSliderAndAsThickAsTheChoicesSay();
  TestTheLineIsInsetSoThatAMarksCenterIsTheKnobs();
  TestTheCellsShareTheTrackAsTheKnobDoes();
  TestEachMarkIsAtItsCellsStartBelowTheKnob();
  TestAColumnRunsFromTheMaximumAndItsMarksAreBesideTheKnob();
  TestBothSidesHaveEachMark();
  TestABarNotCenteredStartsTheCellsAtTheEdge();
  TestThickAndColoredMarksAreThickAndColored();
  TestALineWithNoMarksHasOnlyItsThickness();
  TestALineSaysWhetherItAlreadyShowsALookAndMarks();
  TestALineOfABarNotCenteredPutsWhatItHoldsByTheKnobsCenter();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
