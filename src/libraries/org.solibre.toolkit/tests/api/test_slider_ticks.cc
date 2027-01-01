// Covers: slider-follow-ups R1, R2, R4, R6, R9, R10, R11, R12, R13, R14, R16,
// R19, R23, R27, R28, R29, R30, R31, R32, R33, R34
//
// A slider's tick marks: the boxes of their line, and what the calls that set
// them send over a fake platform.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <array>
#include <cstddef>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/core_access.h"
#include "api/slider_ticks.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/tick_layout.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "slider_content.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"
// jscpd:ignore-end

// The numbers are sizes, in units, and shares of 65,535.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
// jscpd:ignore-start (each file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Orientation;
using solibre::toolkit::Slider;
using solibre::toolkit::TickMarkBar;
using solibre::toolkit::TickMarkColor;
using solibre::toolkit::TickMarkDistance;
using solibre::toolkit::TickMarkLonger;
using solibre::toolkit::TickMarkSides;
using solibre::toolkit::TickMarkSize;
using solibre::toolkit::TickMarkThickness;
using solibre::toolkit::detail::Axis;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::ShownMark;
using solibre::toolkit::detail::SliderLineLook;
using solibre::toolkit::detail::TickLine;
using solibre::toolkit::detail::TickLook;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Event;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeSlider;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr double kKnob = 16;

// Both ends, a quarter and the middle.
std::vector<ShownMark> FourMarks() {
  return {{.share = 0, .end = true},
          {.share = 0.25},
          {.share = 0.5, .middle = true},
          {.share = 1, .end = true}};
}

// The node of a line's box.
const NodeState &LineOf(const TickLine &line) {
  return line.Box().Node().State();
}

// The records of the cells of the marks' line `line`, in order, and of the
// marks in one.
std::vector<Properties> CellsOf(const NodeState &line) {
  std::vector<Properties> cells;
  for (const NodeState *cell : line.Children()) {
    cells.push_back(cell->Props());
  }
  return cells;
}

std::vector<Properties> MarksOf(const NodeState &line, std::size_t cell) {
  std::vector<Properties> marks;
  if (cell < line.Children().size()) {
    for (const NodeState *mark : line.Children().at(cell)->Children()) {
      marks.push_back(mark->Props());
    }
  }
  return marks;
}

// The mark `index` of `marks`, or a box of no size when there is none.
Properties Nth(const std::vector<Properties> &marks, std::size_t index) {
  return index < marks.size() ? marks.at(index) : Properties{};
}

std::vector<int> GrowsOf(const NodeState &line) {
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

  Expect(GrowsOf(LineOf(line)) == std::vector<int>{0, 16384, 16384, 32767, 0});
  for (const Properties &cell : CellsOf(LineOf(line))) {
    Expect(cell.direction == app::Direction::kNone);
    Expect(cell.item.width == 0 && cell.item.height == 44);
  }
}

// Covers: slider-follow-ups R11, R12, R14
void TestEachMarkIsAtItsCellsStartBelowTheKnob() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, FourMarks());

  Expect(MarksOf(LineOf(line), 0).empty());
  for (std::size_t cell = 1; cell <= 4; ++cell) {
    const auto marks = MarksOf(LineOf(line), cell);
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
  Expect(GrowsOf(LineOf(line)) == std::vector<int>{0, 32767, 16384, 16384, 0});
  Expect(IsAt(Nth(MarksOf(LineOf(line), 1), 0), 34, 0, 10, 1));
  Expect(IsAt(Nth(MarksOf(LineOf(line), 3), 0), 34, 0, 6, 1));
}

// Covers: slider-follow-ups R11, R12
void TestBothSidesHaveEachMark() {
  const TickLine line(Axis::kRow, TickLook{.both_sides = true}, kKnob,
                      FourMarks());

  const auto marks = MarksOf(LineOf(line), 2);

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
  Expect(IsAt(Nth(MarksOf(LineOf(line), 2), 0), 0, 24, 1, 6));
}

// Covers: slider-follow-ups R11, R14
void TestThickAndColoredMarksAreThickAndColored() {
  const TickLine line(Axis::kRow,
                      TickLook{.thickness = 2, .role = "slider.tick.faint"},
                      kKnob, FourMarks());

  const Properties set = LineOf(line).Props();
  const auto marks = MarksOf(LineOf(line), 2);

  Expect(set.container.padding_left == "7" &&
         set.container.padding_right == "9");
  Expect(Nth(marks, 0).item.width == 2);
  Expect(Nth(marks, 0).container.fill == "slider.tick.faint");
}

// Covers: slider-follow-ups R12
void TestALineWithNoMarksHasOnlyItsThickness() {
  const TickLine line(Axis::kRow, TickLook{}, kKnob, {});

  Expect(CellsOf(LineOf(line)).empty());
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

// The worker's report of the size of the slider, node 1, `length` units along
// and 44 across.
app::BoxSized Heard(int length,
                    Orientation orientation = Orientation::kHorizontal) {
  const bool vertical = orientation == Orientation::kVertical;
  return {.window = 1,
          .node = 1,
          .width = vertical ? 44 : length,
          .height = vertical ? length : 44};
}

// The boxes of `slider`'s own lines: the track's, the knob's and, while its
// marks are on, theirs.
std::size_t LinesOf(const Slider &slider) {
  return CoreAccess::StateOf(slider).Children().size();
}

// The line of `slider`'s marks, or the slider's own node when it has none.
const NodeState &MarksLineOf(const Slider &slider) {
  const auto &lines = CoreAccess::StateOf(slider).Children();
  return lines.size() == 3 ? *lines.at(2) : CoreAccess::StateOf(slider);
}

// How many marks show on `slider`.
std::size_t MarkCountOf(const Slider &slider) {
  const std::size_t cells = CellsOf(MarksLineOf(slider)).size();
  return LinesOf(slider) == 3 && cells > 0 ? cells - 1 : 0;
}

// Covers: slider-follow-ups R10, R12
void TestMarksTurnedOnBeforeALengthIsHeardAreAsThickAndShowNone() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run() == 1);

  Expect(BoxOf(harness, 1).report_size);
  Expect(LinesOf(slider) == 3);
  Expect(MarksLineOf(slider).Props().item.height == 44);
  Expect(CellsOf(MarksLineOf(slider)).empty());
}

// Covers: slider-follow-ups R1, R6, R9
void TestTurnedOnWithNoFormTheMarksComeEveryTenPercent() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run({Messages(Heard(160))}) == 1);

  Expect(MarkCountOf(slider) == 11);
  // The ends and the middle are the longer ones.
  for (const std::size_t cell : {1U, 6U, 11U}) {
    Expect(Nth(MarksOf(MarksLineOf(slider), cell), 0).item.height == 10);
  }
  Expect(Nth(MarksOf(MarksLineOf(slider), 2), 0).item.height == 6);
}

// Covers: slider-follow-ups R10, R12
void TestAVerticalSliderGoesByTheHeightTheWorkerReports() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40, Orientation::kVertical);

  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run({Messages(Heard(160, Orientation::kVertical))}) == 1);

  Expect(MarkCountOf(slider) == 11);
}

// How many nodes a run sends that turns marks on and hears `lengths`, one a
// wait.
std::size_t NodesSent(const std::vector<int> &lengths) {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  Expect(slider.SetTickMarks().has_value());
  std::vector<solibre::toolkit::testing::Batch> later;
  later.reserve(lengths.size());
  for (const int length : lengths) {
    later.emplace_back(Messages(Heard(length)));
  }
  Expect(harness.Run(later) == 1);
  return SentOf<app::NodeAdd>(harness.Platform()).size();
}

// Covers: slider-follow-ups R10
void TestALengthThatLeavesTheSameMarksSendsNoBox() {
  Expect(NodesSent({160, 170}) == NodesSent({160}));
}

// Covers: slider-follow-ups R8, R10
void TestALengthThatShowsOtherMarksSwapsTheLine() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run({Messages(Heard(160)), Messages(Heard(60))}) == 1);

  // 44 units of track: every 20 would be 8.8 apart, but lose the middle mark.
  Expect(MarkCountOf(slider) == 3);
}

// Covers: slider-follow-ups R9
void TestATrackShorterThanTheClosestDistanceShowsNoMarks() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run({Messages(Heard(20))}) == 1);

  Expect(MarkCountOf(slider) == 0);
  Expect(MarksLineOf(slider).Props().item.height == 44);
}

// Covers: slider-follow-ups R1, R19
void TestRemovingTheMarksLeavesASliderAsOneThatNeverHadAny() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  InTurns(harness,
          {[&] { Expect(slider.SetTickMarks().has_value()); },
           [&] { Expect(slider.RemoveTickMarks().has_value()); }},
          {Messages(Heard(160))});

  Expect(LinesOf(slider) == 2);
  Expect(!BoxOf(harness, 1).report_size);
}

// Covers: slider-follow-ups R1, R23
void TestRemovingTheMarksForgetsTheirFormAndKeepsTheLookAndTheLock() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 50);
  Expect(slider.SetTickMarkInterval(25).has_value());
  Expect(slider.SetTickMarkColor(TickMarkColor::kFaint).has_value());
  Expect(slider.SetLocksToTickMarks(true).has_value());

  InTurns(harness,
          {[] {},
           [&] {
             Expect(slider.RemoveTickMarks().has_value());
             Expect(slider.SetTickMarks().has_value());
           }},
          {Messages(Heard(160))});

  Expect(MarkCountOf(slider) == 11);
  Expect(Nth(MarksOf(MarksLineOf(slider), 1), 0).container.fill ==
         "slider.tick.faint");
  Expect(slider.SetValue(42).has_value());
  Expect(slider.Value() == 40);
}

// How many messages a run sends for a slider at 40 that no call touches.
std::size_t SentByAnUntouchedSlider() {
  Harness harness;
  [[maybe_unused]] const Slider &untouched = MakeSlider(harness, 40);
  Expect(harness.Run() == 1);
  return harness.Platform().Sent().size();
}

// Covers: slider-follow-ups R19
void TestRemovingMarksThatAreNotOnSendsNothing() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  Expect(slider.RemoveTickMarks().has_value());
  Expect(harness.Run() == 1);

  Expect(harness.Platform().Sent().size() == SentByAnUntouchedSlider());
}

// Covers: slider-follow-ups R4
void TestTurningTheMarksOnRunsNoHandlerAndKeepsTheValue() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  int calls = 0;
  slider.OnChanged([&calls](double) { ++calls; });

  Expect(slider.SetTickMarks().has_value());

  Expect(harness.Run({Messages(Heard(160))}) == 1);
  Expect(calls == 0);
  Expect(slider.Value() == 40);
}

// A slider of 0 to `maximum` at 0, whose marks are turned on by `set`, once
// the worker has reported 160 units: its marks' cells' grow factors.
std::vector<int> GrowsAfter(
    double maximum,
    const std::function<std::expected<void, Error>(Slider &)> &set) {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);
  Expect(slider.SetRange(0, maximum).has_value());
  Expect(set(slider).has_value());
  Expect(harness.Run({Messages(Heard(160))}) == 1);
  return GrowsOf(MarksLineOf(slider));
}

// Covers: slider-follow-ups R29
void TestEachFormGivesMarksAtTheValuesItDescribes() {
  const auto every50 = GrowsAfter(
      200, [](Slider &slider) { return slider.SetTickMarkInterval(50); });
  // Every 50 of 0 to 200: 5 marks, a quarter apart.
  Expect(every50.size() == 6);
  Expect(GrowsAfter(200, [](Slider &slider) {
           return slider.SetTickMarkPercentage(25);
         }) == every50);
  Expect(GrowsAfter(200, [](Slider &slider) {
           return slider.SetTickMarkCount(5);
         }) == every50);
  Expect(GrowsAfter(200, [](Slider &slider) {
           return slider.SetTickMarkValues({200, 150, 0, 50, 100, 50});
         }) == every50);
}

// Covers: slider-follow-ups R29
void TestAFormReplacesTheOneBefore() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);

  Expect(slider.SetTickMarkInterval(25).has_value());
  Expect(slider.SetTickMarkCount(3).has_value());
  Expect(harness.Run({Messages(Heard(160))}) == 1);

  Expect(MarkCountOf(slider) == 3);
}

// Covers: slider-follow-ups R32
void TestAnEmptyListRemovesTheMarks() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);

  Expect(slider.SetTickMarkInterval(25).has_value());
  Expect(slider.SetTickMarkValues({}).has_value());
  Expect(harness.Run() == 1);

  Expect(LinesOf(slider) == 2);
}

// Covers: slider-follow-ups R2
void TestARefusedFormChangesNeitherTheBoxesNorTheFormNorTheValue() {
  constexpr double kNotANumber = std::numeric_limits<double>::quiet_NaN();
  constexpr double kSmallest = std::numeric_limits<double>::denorm_min();
  std::vector<double> many;
  for (int i = 0; i <= 101; ++i) {
    many.push_back(i / 2.0);
  }
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  std::size_t before = 0;
  std::vector<int> grows;

  InTurns(
      harness,
      {[&] { Expect(slider.SetTickMarkInterval(25).has_value()); },
       [&] {
         before = harness.Platform().Sent().size();
         grows = GrowsOf(MarksLineOf(slider));
         for (const double bad : {0.0, -1.0, kNotANumber, kSmallest}) {
           Expect(Is(slider.SetTickMarkInterval(bad), Error::kOutOfRange));
           Expect(Is(slider.SetTickMarkPercentage(bad), Error::kOutOfRange));
         }
         Expect(Is(slider.SetTickMarkCount(1), Error::kOutOfRange));
         Expect(Is(slider.SetTickMarkValues({0, 101}), Error::kOutOfRange));
         Expect(
             Is(slider.SetTickMarkValues({kNotANumber}), Error::kOutOfRange));
         Expect(Is(slider.SetTickMarkValues(many), Error::kOutOfRange));
         Expect(harness.Platform().Sent().size() == before);
         Expect(GrowsOf(MarksLineOf(slider)) == grows);
       }},
      {Messages(Heard(160))});

  Expect(MarkCountOf(slider) == 5);
  Expect(slider.Value() == 40);
}

// Covers: slider-follow-ups R4, R30
void TestSetRangeKeepsTheFormAndItsMarksFollow() {
  const auto with = [](double maximum, const auto &set) {
    Harness harness;
    Slider &slider = MakeSlider(harness, 0);
    Expect(set(slider).has_value());
    InTurns(harness, {[&] { Expect(slider.SetRange(0, maximum).has_value()); }},
            {Messages(Heard(160))});
    return MarkCountOf(slider);
  };
  // An interval in values stays, and its marks double; a share or a number of
  // marks stays too, and a list keeps the values within the range.
  Expect(with(200, [](Slider &slider) {
           return slider.SetTickMarkInterval(25);
         }) == 9);
  Expect(with(200, [](Slider &slider) {
           return slider.SetTickMarkPercentage(25);
         }) == 5);
  Expect(with(200, [](Slider &slider) { return slider.SetTickMarkCount(5); }) ==
         5);
  Expect(with(40, [](Slider &slider) {
           return slider.SetTickMarkValues({0, 30, 60});
         }) == 2);
}

// Covers: slider-follow-ups R4
void TestFormsSetInMidDragRunNoHandlerAndTheDragGoesOn() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);
  std::vector<double> changes;
  slider.OnChanged([&](double value) {
    changes.push_back(value);
    Expect(slider.SetTickMarkInterval(25).has_value());
  });

  Expect(harness.Run({Messages(Event(app::BoxPointerKind::kPress, 8)),
                      Messages(Event(app::BoxPointerKind::kDrag, 80)),
                      Messages(Event(app::BoxPointerKind::kDrag, 152))}) == 1);

  Expect(changes == std::vector<double>{50, 100});
  Expect(LinesOf(slider) == 3);
}

// A value of each of a slider's marks' choices.
struct Choices {
  TickMarkSides sides = TickMarkSides::kOne;
  TickMarkLonger longer = TickMarkLonger::kMiddleAndEnds;
  TickMarkDistance distance = TickMarkDistance::k6;
  TickMarkBar bar = TickMarkBar::kCentered;
  TickMarkColor color = TickMarkColor::kStrong;
  TickMarkSize size = TickMarkSize::kRegular;
  TickMarkThickness thickness = TickMarkThickness::k1;
};

// Whether `slider` takes every choice of `choices`.
bool Choose(Slider &slider, const Choices &choices) {
  return slider.SetTickMarkSides(choices.sides).has_value() &&
         slider.SetTickMarkLonger(choices.longer).has_value() &&
         slider.SetTickMarkDistance(choices.distance).has_value() &&
         slider.SetTickMarkBar(choices.bar).has_value() &&
         slider.SetTickMarkColor(choices.color).has_value() &&
         slider.SetTickMarkSize(choices.size).has_value() &&
         slider.SetTickMarkThickness(choices.thickness).has_value();
}

// Every combination of the marks' choices.
std::vector<Choices> EveryChoice() {
  std::vector<Choices> all = {Choices{}};
  const auto times = [&all](auto member, int count) {
    std::vector<Choices> more;
    for (const Choices &choices : all) {
      for (int i = 0; i < count; ++i) {
        Choices next = choices;
        using Value = std::remove_reference_t<decltype(next.*member)>;
        next.*member = static_cast<Value>(i);
        more.push_back(next);
      }
    }
    all = std::move(more);
  };
  times(&Choices::sides, 2);
  times(&Choices::longer, 3);
  times(&Choices::distance, 4);
  times(&Choices::bar, 2);
  times(&Choices::color, 3);
  times(&Choices::size, 3);
  times(&Choices::thickness, 2);
  return all;
}

// The place in its enum of `value`.
template <typename Value>
std::size_t Index(Value value) {
  return static_cast<std::size_t>(value);
}

// Whether the marks of `slider`, whose 41 values are marked and which heard
// 160 units, are as `choices` says (R11, R12). A vertical slider swaps across
// for along: its thickness is a width, and its marks are beside the knob.
bool IsDrawnAs(const Slider &slider, const Choices &choices, bool vertical) {
  // By size, then by whether some marks are longer, then by whether the marks
  // are on one side with the bar not centered.
  constexpr std::array<std::array<std::array<int, 2>, 2>, 3> kThickness = {
      {{{{44, 34}, {36, 30}}}, {{{36, 30}, {28, 26}}}, {{{52, 38}, {44, 34}}}}};
  constexpr std::array<int, 3> kLength = {6, 4, 8};
  constexpr std::array<int, 3> kGap = {4, 2, 6};
  constexpr std::array<std::size_t, 4> kCount = {21, 11, 11, 41};
  constexpr std::array<std::string_view, 3> kRole = {
      "slider.tick", "slider.tick.medium", "slider.tick.faint"};
  const bool none = choices.longer == TickMarkLonger::kNone;
  const bool off = choices.sides == TickMarkSides::kOne &&
                   choices.bar == TickMarkBar::kNotCentered;
  const int thickness =
      kThickness.at(Index(choices.size)).at(none ? 1 : 0).at(off ? 1 : 0);
  const int plain = kLength.at(Index(choices.size));
  const int middle = none ? plain : plain + 4;
  const int end =
      choices.longer == TickMarkLonger::kMiddleAndEnds ? plain + 4 : plain;
  // The knob's center, and where the marks beyond it start.
  const int center = off ? 12 : thickness / 2;
  const int from = center + 8 + kGap.at(Index(choices.size));
  const std::size_t count = kCount.at(Index(choices.distance));
  const std::size_t sides = choices.sides == TickMarkSides::kBoth ? 2 : 1;
  const NodeState &line = MarksLineOf(slider);
  const auto across =
      vertical ? line.Props().item.width : line.Props().item.height;
  if (across != thickness || MarkCountOf(slider) != count) {
    return false;
  }
  const auto is = [&](std::size_t cell, int length) {
    const auto marks = MarksOf(line, cell);
    const int width = static_cast<int>(Index(choices.thickness)) + 1;
    const auto is_from = [&](const Properties &mark, int start) {
      const auto [x, y] = vertical ? std::pair{start, 0} : std::pair{0, start};
      const auto [wide, tall] =
          vertical ? std::pair{length, width} : std::pair{width, length};
      return IsAt(mark, x, y, wide, tall);
    };
    return marks.size() == sides && is_from(marks.at(0), from) &&
           marks.at(0).container.fill == kRole.at(Index(choices.color)) &&
           (sides == 1 ||
            is_from(marks.at(1),
                    center - 8 - kGap.at(Index(choices.size)) - length));
  };
  const auto &lines = CoreAccess::StateOf(slider).Children();
  const auto align = off ? app::Align::kStart : app::Align::kCentre;
  return is(1, end) && is(2, plain) && is((count / 2) + 1, middle) &&
         lines.at(0)->Props().align_items == align &&
         lines.at(1)->Props().align_items == align;
}

// The choices, as the place of each in its enum, and the slider's direction,
// to say which combination failed.
std::string Describe(const Choices &choices, bool vertical) {
  std::string text = vertical ? "vertical:" : "horizontal:";
  for (const std::size_t index :
       {Index(choices.sides), Index(choices.longer), Index(choices.distance),
        Index(choices.bar), Index(choices.color), Index(choices.size),
        Index(choices.thickness)}) {
    text += " " + std::to_string(index);
  }
  return text + "\n";
}

// Covers: slider-follow-ups R11, R12, R23, R27
void TestEveryCombinationOfTheChoicesIsTakenAndDrawn() {
  const auto all = EveryChoice();
  Expect(all.size() == 864);
  for (const Orientation orientation :
       {Orientation::kHorizontal, Orientation::kVertical}) {
    const bool vertical = orientation == Orientation::kVertical;
    Harness harness;
    Slider &slider = MakeSlider(harness, 40, orientation);
    std::size_t tried = 0;
    std::vector<std::function<void()>> turns = {
        [&] { Expect(slider.SetTickMarkCount(41).has_value()); }};
    for (const Choices &choices : all) {
      turns.emplace_back([&slider, &tried, choices, vertical] {
        ++tried;
        Expect(Choose(slider, choices) && IsDrawnAs(slider, choices, vertical),
               Describe(choices, vertical));
      });
    }

    InTurns(harness, std::move(turns), {Messages(Heard(160, orientation))});

    Expect(tried == all.size());
  }
}

// Covers: slider-follow-ups R27
void TestEachClosestDistanceShowsAsManyMarksAsHaveRoom() {
  std::vector<std::size_t> counts;
  for (const TickMarkDistance distance :
       {TickMarkDistance::k6, TickMarkDistance::k8, TickMarkDistance::k12,
        TickMarkDistance::kNone}) {
    Harness harness;
    Slider &slider = MakeSlider(harness, 40);
    Expect(slider.SetTickMarkCount(17).has_value());
    Expect(slider.SetTickMarkDistance(distance).has_value());
    Expect(harness.Run({Messages(Heard(160))}) == 1);
    counts.push_back(MarkCountOf(slider));
  }

  Expect(counts == std::vector<std::size_t>{17, 17, 9, 17});
}

// Covers: slider-follow-ups R28
void TestAChoiceSetBeforeTheMarksAreOnSendsNothing() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  Expect(Choose(slider, {.sides = TickMarkSides::kBoth,
                         .bar = TickMarkBar::kNotCentered,
                         .color = TickMarkColor::kFaint,
                         .size = TickMarkSize::kAiry}));
  Expect(harness.Run() == 1);

  Expect(harness.Platform().Sent().size() == SentByAnUntouchedSlider());
}

// Covers: slider-follow-ups R28
void TestAChoiceSetBeforeTheMarksAreOnIsKept() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetTickMarkSides(TickMarkSides::kBoth).has_value());
  Expect(LinesOf(slider) == 2);
  Expect(slider.SetTickMarks().has_value());
  Expect(harness.Run({Messages(Heard(160))}) == 1);

  Expect(MarksOf(MarksLineOf(slider), 1).size() == 2);
}

// Covers: slider-follow-ups R16, R28
void TestAChoiceRunsNoHandlerAndKeepsTheValue() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  int changes = 0;
  slider.OnChanged([&](double /*value*/) { ++changes; });
  Expect(slider.SetTickMarks().has_value());

  Expect(Choose(slider, {.sides = TickMarkSides::kBoth,
                         .bar = TickMarkBar::kNotCentered,
                         .size = TickMarkSize::kAiry}));
  Expect(harness.Run() == 1);

  Expect(changes == 0);
  Expect(slider.Value() == 40);
}

// Covers: slider-follow-ups R12
void TestRemovingTheMarksCentersABarThatWasNot() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  Expect(slider.SetTickMarkBar(TickMarkBar::kNotCentered).has_value());
  Expect(slider.SetTickMarks().has_value());

  Expect(slider.RemoveTickMarks().has_value());
  Expect(harness.Run() == 1);

  for (const NodeState *line : CoreAccess::StateOf(slider).Children()) {
    Expect(line->Props().align_items == app::Align::kCentre);
  }
}

// Covers: slider-follow-ups R31, R33
void TestLockingMovesTheValueToAMarkAndUnlockingLeavesIt() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  // No call of the app's runs the handler.
  slider.OnChanged([](double /*value*/) { Expect(false); });
  Expect(slider.SetStep(5).has_value());
  Expect(slider.SetTickMarkInterval(25).has_value());

  Expect(slider.SetLocksToTickMarks(true).has_value());
  Expect(slider.Value() == 50);
  Expect(slider.SetValue(30).has_value());
  Expect(slider.Value() == 25);
  Expect(slider.SetLocksToTickMarks(false).has_value());
  Expect(slider.Value() == 25);
}

// Covers: slider-follow-ups R31
void TestALockedSliderStopsAtAMarkThatIsLeftOut() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  Expect(slider.SetTickMarkPercentage(2).has_value());
  Expect(slider.SetLocksToTickMarks(true).has_value());
  std::size_t marks = 0;

  InTurns(harness,
          {[] {},
           [&] {
             marks = MarkCountOf(slider);
             Expect(slider.SetValue(42).has_value());
           }},
          {Messages(Heard(160))});

  // Only every tenth percent has room to show, and 42 is still a stop.
  Expect(marks == 11);
  Expect(slider.Value() == 42);
}

// How many boxes and how many records a run sends for a slider with marks,
// locked, that hears its length and then `events`, one a wait.
std::pair<std::size_t, std::size_t> SentFor(
    const std::vector<app::BoxPointer> &events) {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);
  Expect(slider.SetTickMarks().has_value());
  Expect(slider.SetLocksToTickMarks(true).has_value());
  std::vector<solibre::toolkit::testing::Batch> later = {Messages(Heard(160))};
  for (const app::BoxPointer &event : events) {
    later.emplace_back(Messages(event));
  }
  Expect(harness.Run(later) == 1);
  return {SentOf<app::NodeAdd>(harness.Platform()).size(),
          SentOf<app::SetBox>(harness.Platform()).size()};
}

// Covers: slider-follow-ups R34
void TestADragSendsFourSharesAndKeepsTheLine() {
  const auto still = SentFor({});
  const auto dragged = SentFor({Event(app::BoxPointerKind::kPress, 8),
                                Event(app::BoxPointerKind::kDrag, 80),
                                Event(app::BoxPointerKind::kDrag, 152)});

  Expect(dragged.first == still.first);
  // Two changes of the value, each the four shares of the track and knob.
  Expect(dragged.second == still.second + 8);
}

// A slider of 0 to 100 at 40 under what `column` holds.
Slider &AddSlider(Column &column) {
  auto made = Slider::Make(0, 100, 40);
  Expect(made.has_value());
  auto added = column.Add(std::move(*made));
  Expect(added.has_value());
  return added->get();
}

// The worker's report that `slider` is `length` units along.
app::BoxSized HeardBy(const Slider &slider, int length) {
  app::BoxSized heard = Heard(length);
  heard.node = CoreAccess::StateOf(slider).Id();
  return heard;
}

// The slider's record: whether it asks for its size.
bool AsksItsSize(const Slider &slider) {
  return CoreAccess::StateOf(slider).Props().report_size;
}

// Whether the track's line and the knob's hold what they hold in the middle.
bool IsCentered(const Slider &slider) {
  const auto &lines = CoreAccess::StateOf(slider).Children();
  return lines.at(0)->Props().align_items == app::Align::kCentre &&
         lines.at(1)->Props().align_items == app::Align::kCentre;
}

// The labels that fill a window, and the refusal that ended them.
struct Filling {
  std::vector<std::reference_wrapper<Label>> labels;
  std::optional<Error> refusal;
};

// Adds labels to `column` until one is refused or a turn has added its share,
// and nothing once the window has no room.
void Fill(Column &column, Filling &filling) {
  constexpr int kATurn = 800;
  for (int i = 0; i < kATurn && filling.refusal != Error::kTooManyNodes; ++i) {
    auto added = column.Add(std::make_unique<Label>("x"));
    if (!added) {
      filling.refusal = added.error();
      return;
    }
    filling.labels.emplace_back(added->get());
  }
}

// The turns that leave `column`'s window with no room, more than enough.
std::vector<std::function<void()>> Fills(Column &column, Filling &filling) {
  constexpr std::size_t kTurns = 6;
  return {kTurns, [&column, &filling] { Fill(column, filling); }};
}

// Covers: slider-follow-ups R2, R4
void TestAWindowWithNoRoomRefusesTheMarksAndKeepsEverything() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  Slider &slider = AddSlider(column);
  Filling filling;
  std::expected<void, Error> on;
  auto turns = Fills(column, filling);
  turns.emplace_back([&] {
    // Marks that are off move no line, so this is taken.
    Expect(slider.SetTickMarkBar(TickMarkBar::kNotCentered).has_value());
    on = slider.SetTickMarks();
  });

  InTurns(harness, std::move(turns));

  Expect(filling.refusal == Error::kTooManyNodes);
  Expect(Is(on, Error::kTooManyNodes));
  Expect(LinesOf(slider) == 2 && !AsksItsSize(slider) && IsCentered(slider));
}

// Covers: slider-follow-ups R2, R4
void TestATurnWithNoRoomForChangesRefusesTheMarks() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  Slider &slider = AddSlider(column);
  std::expected<void, Error> on;

  InTurns(harness, {[&] {
            constexpr int kTooMany = 3000;
            for (int i = 0; i < kTooMany; ++i) {
              if (!column.Add(std::make_unique<Label>("x"))) {
                break;
              }
            }
            on = slider.SetTickMarks();
          }});

  Expect(Is(on, Error::kTooManyChanges));
  Expect(LinesOf(slider) == 2 && !AsksItsSize(slider));
}

// Covers: slider-follow-ups R2, R4
void TestASwapThatALengthAsksForInAFullWindowIsTriedAgainLater() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  Slider &slider = AddSlider(column);
  Filling filling;
  std::vector<std::size_t> shown;
  std::vector<std::function<void()>> turns = {
      [&] { Expect(slider.SetTickMarks().has_value()); }};
  // The length heard before these turns shows 3 marks.
  for (auto &fill : Fills(column, filling)) {
    turns.push_back(std::move(fill));
  }
  const std::size_t heard_again = turns.size();
  turns.emplace_back([&] {
    shown.push_back(MarkCountOf(slider));
    // None of these calls for other marks, so none is refused.
    Expect(slider.SetValue(60).has_value());
    Expect(slider.SetStep(5).has_value());
    Expect(slider.SetLocksToTickMarks(false).has_value());
    Expect(slider.SetTickMarkSides(TickMarkSides::kOne).has_value());
    // This one does, and there is no room for them.
    Expect(Is(slider.SetTickMarkCount(21), Error::kTooManyNodes));
    for (int i = 0; i < 40; ++i) {
      Expect(column.Remove(filling.labels.back().get()).has_value());
      filling.labels.pop_back();
    }
  });
  turns.emplace_back([&] {
    Expect(slider.SetTickMarkSides(TickMarkSides::kOne).has_value());
    shown.push_back(MarkCountOf(slider));
  });
  std::vector<solibre::toolkit::testing::Batch> later(heard_again, Messages());
  later.front() = Messages(HeardBy(slider, 40));
  later.back() = Messages(HeardBy(slider, 160));

  InTurns(harness, std::move(turns), std::move(later));

  Expect(shown == std::vector<std::size_t>{3, 11});
}

// Columns in `column` down to where a slider's marks are one level too deep.
Column &DeepIn(Column &column) {
  constexpr int kDown = 28;
  Column *at = &column;
  for (int i = 0; i < kDown; ++i) {
    auto next = at->Add(std::make_unique<Column>());
    Expect(next.has_value());
    at = &next->get();
  }
  return *at;
}

// Covers: slider-follow-ups R2, R4, R19
void TestARefusedSetRangeKeepsTheRangeTheValueAndTheShares() {
  Harness harness;
  Slider &slider = AddSlider(DeepIn(ContentOf<Column>(harness)));
  Expect(slider.SetTickMarkInterval(25).has_value());
  std::vector<int> before;

  InTurns(harness,
          {[] {},
           [&] {
             // The line has no room for its marks, which are a level too deep.
             Expect(MarkCountOf(slider) == 0);
             before = GrowsOf(*CoreAccess::StateOf(slider).Children().at(0));
             Expect(Is(slider.SetRange(0, 200), Error::kTooDeep));
             Expect(GrowsOf(*CoreAccess::StateOf(slider).Children().at(0)) ==
                    before);
             Expect(Is(slider.SetTickMarkCount(3), Error::kTooDeep));
             Expect(slider.Value() == 40);
             Expect(slider.SetLocksToTickMarks(true).has_value());
           }},
          {Messages(HeardBy(slider, 160))});

  // The nearest mark of every 25 of 0 to 100 still, so of neither the range
  // nor the count refused.
  Expect(slider.Value() == 50);
}

}  // namespace

int main() {
  TestAWindowWithNoRoomRefusesTheMarksAndKeepsEverything();
  TestATurnWithNoRoomForChangesRefusesTheMarks();
  TestASwapThatALengthAsksForInAFullWindowIsTriedAgainLater();
  TestARefusedSetRangeKeepsTheRangeTheValueAndTheShares();
  TestLockingMovesTheValueToAMarkAndUnlockingLeavesIt();
  TestALockedSliderStopsAtAMarkThatIsLeftOut();
  TestADragSendsFourSharesAndKeepsTheLine();
  TestEveryCombinationOfTheChoicesIsTakenAndDrawn();
  TestEachClosestDistanceShowsAsManyMarksAsHaveRoom();
  TestAChoiceSetBeforeTheMarksAreOnSendsNothing();
  TestAChoiceSetBeforeTheMarksAreOnIsKept();
  TestAChoiceRunsNoHandlerAndKeepsTheValue();
  TestRemovingTheMarksCentersABarThatWasNot();
  TestEachFormGivesMarksAtTheValuesItDescribes();
  TestAFormReplacesTheOneBefore();
  TestAnEmptyListRemovesTheMarks();
  TestARefusedFormChangesNeitherTheBoxesNorTheFormNorTheValue();
  TestSetRangeKeepsTheFormAndItsMarksFollow();
  TestFormsSetInMidDragRunNoHandlerAndTheDragGoesOn();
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
  TestMarksTurnedOnBeforeALengthIsHeardAreAsThickAndShowNone();
  TestTurnedOnWithNoFormTheMarksComeEveryTenPercent();
  TestAVerticalSliderGoesByTheHeightTheWorkerReports();
  TestALengthThatLeavesTheSameMarksSendsNoBox();
  TestALengthThatShowsOtherMarksSwapsTheLine();
  TestATrackShorterThanTheClosestDistanceShowsNoMarks();
  TestRemovingTheMarksLeavesASliderAsOneThatNeverHadAny();
  TestRemovingTheMarksForgetsTheirFormAndKeepsTheLookAndTheLock();
  TestRemovingMarksThatAreNotOnSendsNothing();
  TestTurningTheMarksOnRunsNoHandlerAndKeepsTheValue();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
