// Covers: canvas-slider R12, R15, R17, R19
//
// `Slider` through the public API, over a fake platform: the boxes it is made
// of, the shares of its track that show its value, and what its setters take.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are ids and the slider's sizes: the slider is node 1; its track
// is node 2, holding the filled part, node 3, and the rest, node 4; the knob's
// line is node 5, holding a space, node 6, the knob, node 7, and a space,
// node 8. A vertical slider's children are in the other order.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Key;
using solibre::toolkit::Label;
using solibre::toolkit::Orientation;
using solibre::toolkit::Slider;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

// A slider as the content of the harness's window, node 1.
Slider &MakeSlider(Harness &harness, double value,
                   Orientation orientation = Orientation::kHorizontal) {
  auto made = Slider::Make(0, 100, value, orientation);
  Expect(made.has_value());
  auto content = harness.MakeWindow().SetContent(std::move(*made));
  Expect(content.has_value());
  return content->get();
}

app::SetBox BoxOf(Harness &harness, std::uint32_t node) {
  return LastFor<app::SetBox>(harness.Platform(), node);
}

// Covers: canvas-slider R17, R19
void TestASliderIsAFocusableBoxThatTakesTheLeftButton() {
  Harness harness;
  [[maybe_unused]] const Slider &slider = MakeSlider(harness, 40);

  Expect(harness.Run() == 1);

  const auto set = BoxOf(harness, 1);
  Expect(set.item.role == "slider");
  Expect(set.direction == app::Direction::kNone);
  Expect(set.pointer_buttons == 1);
  Expect(set.keep_drags == app::KeepDrags::kNewest);
  Expect(set.focusable);
  Expect(!set.takes_ring);
}

// Covers: canvas-slider R19
void TestAHorizontalSliderDrawsATrackAndOverItAKnob() {
  Harness harness;
  [[maybe_unused]] const Slider &slider = MakeSlider(harness, 40);

  Expect(harness.Run() == 1);

  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 8);
  for (const std::uint32_t row : {2U, 5U}) {
    const auto set = BoxOf(harness, row);
    Expect(set.direction == app::Direction::kRow);
    Expect(set.item.width == 160 && set.item.height == 24);
    Expect(set.item.grow == 1);
    Expect(set.item.align_self == app::AlignSelf::kStretch);
    Expect(set.align == app::Align::kCentre);
  }
  // The track is inset by half a knob at each end, and the knob centered.
  Expect(BoxOf(harness, 2).container.padding_left == "8" &&
         BoxOf(harness, 2).container.padding_right == "8");
  Expect(BoxOf(harness, 5).justify == app::Justify::kCentre);
  Expect(BoxOf(harness, 3).container.fill == "slider.fill");
  Expect(BoxOf(harness, 4).container.fill == "slider.track");
  for (const std::uint32_t bar : {3U, 4U}) {
    const auto set = BoxOf(harness, bar);
    Expect(set.item.width == 0 && set.item.height == 4);
    Expect(set.container.radius == "2");
  }
  for (const std::uint32_t space : {6U, 8U}) {
    Expect(BoxOf(harness, space).item.width == 0);
  }
  const auto knob = BoxOf(harness, 7);
  Expect(knob.item.width == 16 && knob.item.height == 16);
  Expect(knob.item.shrink == 0);
  Expect(knob.container.radius == "8");
  Expect(knob.container.fill == "slider.knob");
  Expect(knob.container.border == "slider.knob.border");
  Expect(knob.container.border_width == 1);
  Expect(knob.takes_ring);
}

// The grow factors of the track's parts and the knob's spaces, the minimum's
// side first.
struct Shares {
  std::uint16_t filled;
  std::uint16_t unfilled;
  std::uint16_t below;
  std::uint16_t above;
};

// The shares a horizontal slider sent last; a vertical one's children are in
// the other order.
Shares SharesOf(Harness &harness,
                Orientation orientation = Orientation::kHorizontal) {
  const bool vertical = orientation == Orientation::kVertical;
  return {.filled = BoxOf(harness, vertical ? 4 : 3).item.grow,
          .unfilled = BoxOf(harness, vertical ? 3 : 4).item.grow,
          .below = BoxOf(harness, vertical ? 8 : 6).item.grow,
          .above = BoxOf(harness, vertical ? 6 : 8).item.grow};
}

// Whether the track and the knob both sit at `filled` of 65,535.
bool Sits(const Shares &shares, std::uint16_t filled) {
  const auto unfilled = static_cast<std::uint16_t>(65535 - filled);
  return shares.filled == filled && shares.below == filled &&
         shares.unfilled == unfilled && shares.above == unfilled;
}

// Covers: canvas-slider R15, R19
void TestTheTracksSharesShowTheValue() {
  for (const auto &[value, filled] : {std::pair<double, std::uint16_t>{0, 0},
                                      {25, 16384},
                                      {40, 26214},
                                      {100, 65535}}) {
    Harness harness;
    [[maybe_unused]] const Slider &slider = MakeSlider(harness, value);

    Expect(harness.Run() == 1);

    Expect(Sits(SharesOf(harness), filled));
  }
}

// Covers: canvas-slider R15, R19
void TestAVerticalSliderHasItsMinimumAtTheBottom() {
  Harness harness;
  [[maybe_unused]] const Slider &slider =
      MakeSlider(harness, 25, Orientation::kVertical);

  Expect(harness.Run() == 1);

  for (const std::uint32_t line : {2U, 5U}) {
    const auto set = BoxOf(harness, line);
    Expect(set.direction == app::Direction::kColumn);
    Expect(set.item.width == 24 && set.item.height == 160);
  }
  Expect(BoxOf(harness, 2).container.padding_top == "8" &&
         BoxOf(harness, 2).container.padding_bottom == "8");
  // The unfilled part and the space to the maximum come first, so at the top.
  Expect(BoxOf(harness, 3).container.fill == "slider.track");
  Expect(BoxOf(harness, 4).container.fill == "slider.fill");
  Expect(BoxOf(harness, 3).item.height == 0 &&
         BoxOf(harness, 3).item.width == 4);
  Expect(BoxOf(harness, 6).item.height == 0);
  Expect(Sits(SharesOf(harness, Orientation::kVertical), 16384));
}

// Covers: canvas-slider R12
void TestMakeRefusesARangeOrValueThatBreaksItsRules() {
  Expect(Is(Slider::Make(100, 0, 50), Error::kOutOfRange));
  Expect(Is(Slider::Make(0, 100, 101), Error::kOutOfRange));
  Expect(Is(Slider::Make(0, std::numeric_limits<double>::infinity(), 1),
            Error::kOutOfRange));
}

// Covers: canvas-slider R12, R15
void TestSetValueSendsTheNewShares() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);

  Expect(slider.SetValue(40).has_value());

  Expect(slider.Value() == 40);
  Expect(harness.Run() == 1);
  Expect(Sits(SharesOf(harness), 26214));
}

// Covers: canvas-slider R12
void TestSetRangeMovesAValueOutsideTheNewRange() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetRange(50, 100).has_value());

  Expect(slider.Value() == 50);
  Expect(harness.Run() == 1);
  Expect(Sits(SharesOf(harness), 0));
}

// Covers: canvas-slider R12
void TestSetStepMovesTheValueToTheNearestAllowedOne() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetStep(25).has_value());

  Expect(slider.Value() == 50);
  Expect(harness.Run() == 1);
  Expect(Sits(SharesOf(harness), 32768));
}

// Covers: canvas-slider R12
void TestARefusedSetterChangesNothing() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(Is(slider.SetValue(101), Error::kOutOfRange));
  Expect(Is(slider.SetRange(5, 5), Error::kOutOfRange));
  Expect(Is(slider.SetStep(101), Error::kOutOfRange));

  Expect(slider.Value() == 40);
  Expect(harness.Run() == 1);
  Expect(Sits(SharesOf(harness), 26214));
}

// Covers: canvas-slider R1
void TestASetBoxCarriesNoValue() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);

  InTurns(harness, {[] {}, [&] { Expect(slider.SetValue(100).has_value()); }});

  for (const std::uint32_t node : {3U, 4U, 6U, 8U}) {
    std::vector<app::SetBox> sent;
    for (const app::SetBox &set : SentOf<app::SetBox>(harness.Platform())) {
      if (set.node == node) {
        sent.push_back(set);
      }
    }
    Expect(sent.size() == 2);
    if (sent.size() == 2) {
      app::SetBox later = sent.at(1);
      later.item.grow = sent.at(0).item.grow;
      const auto first = app::Encode(sent.at(0));
      const auto second = app::Encode(later);
      Expect(first.has_value() && second.has_value());
      if (first.has_value() && second.has_value()) {
        Expect(first->bytes == second->bytes);
      }
    }
  }
}

// Covers: canvas-slider R17, R19
void TestTheFocusRingAndTheNameAreTheOuterBoxs() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);

  Expect(slider.SetFocusRing(false).has_value());
  Expect(slider.SetLabel("Volume").has_value());

  Expect(harness.Run() == 1);

  Expect(!BoxOf(harness, 1).item.focus_ring);
  Expect(BoxOf(harness, 1).item.label == "Volume");
}

// Covers: canvas-slider R19
void TestALinkedLabelNamesTheSlider() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  auto made = Slider::Make(0, 100, 40);
  Expect(made.has_value());
  auto name = column.Add(std::make_unique<Label>("Volume"));
  auto slider = column.Add(std::move(*made));
  Expect(name.has_value() && slider.has_value());

  Expect(name->get().SetFor(slider->get()).has_value());

  Expect(harness.Run() == 1);

  // The column is node 1, the label 2 and the slider 3.
  Expect(BoxOf(harness, 3).item.label == "Volume");
}

// Covers: canvas-slider R19
void TestASliderUnderAButtonIsRefused() {
  Harness harness;
  auto &button = ContentOf<Button>(harness, std::string("Tile"));
  auto made = Slider::Make(0, 100, 40);
  Expect(made.has_value());

  Expect(Is(button.SetContent(std::move(*made)), Error::kControlUnderButton));

  Expect(harness.Run() == 1);
}

// The worker's event of the slider, node `node`, at (x, y) units from the
// top left of its box of `width` by `height` units.
app::BoxPointer Event(app::BoxPointerKind kind, std::int32_t x,
                      std::int32_t y = 12, std::int32_t width = 160,
                      std::int32_t height = 24, std::uint32_t node = 1) {
  return app::BoxPointer{.window = 1,
                         .node = node,
                         .kind = kind,
                         .button = app::BoxButton::kLeft,
                         .x = x * 256,
                         .y = y * 256,
                         .width = width * 256,
                         .height = height * 256,
                         .modifiers = 0,
                         .time = 0};
}

// The values `slider`'s `OnChanged` is told, each as `Value` then gives it.
void Record(Slider &slider, std::vector<double> &changes) {
  slider.OnChanged([&slider, &changes](double value) {
    Expect(slider.Value() == value);
    changes.push_back(value);
  });
}

// A slider at 0 whose changes are recorded.
struct Watched {
  Watched() { Record(slider, changes); }

  // Sends the slider a press, then each of `later`, a turn apart.
  void Point(std::int32_t press, const app::BoxPointer &then,
             const app::BoxPointer &last) {
    Expect(harness.Run({Messages(Event(app::BoxPointerKind::kPress, press)),
                        Messages(then), Messages(last)}) == 1);
  }

  Harness harness;
  Slider &slider = MakeSlider(harness, 0);
  std::vector<double> changes;
};

// Covers: canvas-slider R13, R14
void TestAPressMovesTheKnobAndTellsTheAppOnce() {
  Watched watched;
  auto &[harness, slider, changes] = watched;

  watched.Point(80, Event(app::BoxPointerKind::kDrag, 80),
                Event(app::BoxPointerKind::kRelease, 80));

  Expect(changes == std::vector<double>{50});
  Expect(Sits(SharesOf(harness), 32768));
}

// Covers: canvas-slider R13, R14
void TestADragAndTheReleaseMoveTheValue() {
  Watched watched;
  auto &[harness, slider, changes] = watched;

  watched.Point(8, Event(app::BoxPointerKind::kDrag, 80),
                Event(app::BoxPointerKind::kRelease, 200));

  Expect(changes == std::vector<double>{50, 100});
  Expect(slider.Value() == 100);
}

// Covers: canvas-slider R9, R18
void TestACancelKeepsTheValueAndEndsTheDrag() {
  Watched watched;
  auto &[harness, slider, changes] = watched;

  watched.Point(80, Event(app::BoxPointerKind::kCancel, 80),
                Event(app::BoxPointerKind::kDrag, 152));

  Expect(slider.Value() == 50);
  Expect(changes == std::vector<double>{50});
}

// Covers: canvas-slider R14, R15
void TestAVerticalSliderGoesByTheHeightFromTheTop() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0, Orientation::kVertical);

  Expect(harness.Run({Messages(
             Event(app::BoxPointerKind::kPress, 12, 8, 24, 160))}) == 1);

  Expect(slider.Value() == 100);
}

// Covers: canvas-slider R14
// The knob of a slider at its minimum is centered 8 units along and 12
// across: a press level with it but 10 units off that line is beside it.
void TestAPressBesideTheKnobMovesItThere() {
  for (const Orientation orientation :
       {Orientation::kHorizontal, Orientation::kVertical}) {
    const bool vertical = orientation == Orientation::kVertical;
    Harness harness;
    Slider &slider = MakeSlider(harness, 0, orientation);

    Expect(harness.Run({Messages(
               vertical ? Event(app::BoxPointerKind::kPress, 2, 148, 24, 160)
                        : Event(app::BoxPointerKind::kPress, 12, 2))}) == 1);

    Expect(slider.Value() > 0);
  }
}

// Covers: canvas-slider R13
void TestAValueTheHandlerSetsIsTheOneSent() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 0);
  int calls = 0;
  slider.OnChanged([&slider, &calls](double) {
    ++calls;
    Expect(slider.SetValue(25).has_value());
  });

  Expect(harness.Run({Messages(Event(app::BoxPointerKind::kPress, 80))}) == 1);

  Expect(calls == 1);
  Expect(slider.Value() == 25);
  Expect(Sits(SharesOf(harness), 16384));
}

// Covers: canvas-slider R13
void TestTheAppsOwnCallsRunNoHandler() {
  Harness harness;
  Slider &slider = MakeSlider(harness, 40);
  std::vector<double> changes;
  Record(slider, changes);

  Expect(slider.SetValue(10).has_value());
  Expect(slider.SetRange(50, 100).has_value());
  Expect(slider.SetStep(25).has_value());

  Expect(changes.empty());
}

// Covers: canvas-slider R13
void TestAHandlerMayDestroyTheSlider() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  auto made = Slider::Make(0, 100, 0);
  Expect(made.has_value());
  auto added = column.Add(std::move(*made));
  Expect(added.has_value());
  Slider *slider = &added->get();
  int calls = 0;
  slider->OnChanged([&column, &calls, slider](double) {
    ++calls;
    Expect(column.Remove(*slider).has_value());
  });

  // The column is node 1 and the slider 2.
  Expect(harness.Run({Messages(
             Event(app::BoxPointerKind::kPress, 80, 12, 160, 24, 2))}) == 1);

  Expect(calls == 1);
}

// A slider as the content of a window whose `OnKey` counts the keys that
// reach it.
struct Keyed {
  explicit Keyed(double value) {
    auto made = Slider::Make(0, 100, value);
    Expect(made.has_value());
    auto &window = harness.MakeWindow();
    auto content = window.SetContent(std::move(*made));
    Expect(content.has_value());
    slider = &content->get();
    window.OnKey([this](const Key &) { ++reached; });
  }

  // Presses `keysym` with `modifiers` while the slider has the focus.
  void Press(std::uint32_t keysym, std::uint8_t modifiers = 0) {
    Expect(harness.Run({Messages(app::Key{.window = 1,
                                          .keysym = keysym,
                                          .text = "",
                                          .pressed = true,
                                          .repeat = false,
                                          .modifiers = modifiers,
                                          .focus = 1})}) == 1);
  }

  Harness harness;
  Slider *slider = nullptr;
  int reached = 0;
};

constexpr std::uint32_t kEndKey = 0xff57;
constexpr std::uint32_t kRightKey = 0xff53;

// Covers: canvas-slider R13, R16
void TestAKeyOfTheSlidersSetsTheValueAndStopsThere() {
  Keyed keyed(40);
  std::vector<double> changes;
  Record(*keyed.slider, changes);

  keyed.Press(kRightKey);

  Expect(changes == std::vector<double>{41});
  Expect(keyed.reached == 0);
}

// Covers: canvas-slider R13, R16
void TestAKeyAtAnEndChangesNothingAndStillStopsThere() {
  Keyed keyed(100);
  std::vector<double> changes;
  Record(*keyed.slider, changes);

  keyed.Press(kEndKey);

  Expect(changes.empty());
  Expect(keyed.reached == 0);
}

// Covers: canvas-slider R16
void TestAKeyWithAModifierOrNotTheSlidersReachesTheWindow() {
  Keyed shifted(40);
  shifted.Press(kRightKey, 2);
  Expect(shifted.slider->Value() == 40);
  Expect(shifted.reached == 1);

  Keyed letter(40);
  letter.Press('a');
  Expect(letter.slider->Value() == 40);
  Expect(letter.reached == 1);
}

}  // namespace

int main() {
  TestAPressMovesTheKnobAndTellsTheAppOnce();
  TestADragAndTheReleaseMoveTheValue();
  TestACancelKeepsTheValueAndEndsTheDrag();
  TestAVerticalSliderGoesByTheHeightFromTheTop();
  TestAPressBesideTheKnobMovesItThere();
  TestAValueTheHandlerSetsIsTheOneSent();
  TestTheAppsOwnCallsRunNoHandler();
  TestAHandlerMayDestroyTheSlider();
  TestAKeyOfTheSlidersSetsTheValueAndStopsThere();
  TestAKeyAtAnEndChangesNothingAndStillStopsThere();
  TestAKeyWithAModifierOrNotTheSlidersReachesTheWindow();
  TestTheFocusRingAndTheNameAreTheOuterBoxs();
  TestALinkedLabelNamesTheSlider();
  TestASliderUnderAButtonIsRefused();
  TestMakeRefusesARangeOrValueThatBreaksItsRules();
  TestSetValueSendsTheNewShares();
  TestSetRangeMovesAValueOutsideTheNewRange();
  TestSetStepMovesTheValueToTheNearestAllowedOne();
  TestARefusedSetterChangesNothing();
  TestASetBoxCarriesNoValue();
  TestASliderIsAFocusableBoxThatTakesTheLeftButton();
  TestAHorizontalSliderDrawsATrackAndOverItAKnob();
  TestTheTracksSharesShowTheValue();
  TestAVerticalSliderHasItsMinimumAtTheBottom();
  return check_status();
}
// NOLINTEND(misc-non-private-member-variables-in-classes)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
