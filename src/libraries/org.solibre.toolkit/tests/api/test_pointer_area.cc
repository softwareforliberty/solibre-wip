// Covers: canvas-slider R4 to R6, R9, R11
//
// `PointerArea` through the public API, over a fake platform: the box it is,
// its content, what its handler hears, and how a press on it ends.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <chrono>
#include <cstdint>
#include <functional>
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
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/pointer_area.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are ids, places and sizes of one test each.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;
using solibre::toolkit::PointerArea;
using solibre::toolkit::PointerButton;
using solibre::toolkit::PointerEvent;
using solibre::toolkit::PointerPhase;
using solibre::toolkit::Window;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// Covers: canvas-slider R4, R5, R10, R11
void TestAnAreaIsABoxThatTakesEveryButtonAndDrawsNothing() {
  Harness harness;
  [[maybe_unused]] const auto &area = ContentOf<PointerArea>(harness);

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(set.item.role == "group");
  Expect(set.direction == app::Direction::kNone);
  Expect(set.container.fill.empty() && set.container.border.empty());
  Expect(set.pointer_buttons == 7);
  Expect(set.keep_drags == app::KeepDrags::kEvery);
  Expect(!set.focusable);
}

// Covers: canvas-slider R4
void TestTheContentIsTheAreasOneChild() {
  Harness harness;
  auto &area = ContentOf<PointerArea>(harness);

  const auto first = area.SetContent(std::make_unique<Label>("First"));
  Expect(first.has_value());
  const auto second = area.SetContent(std::make_unique<Label>("Second"));
  Expect(second.has_value());

  Expect(harness.Run() == 1);

  // The area is node 1; the first label left before the turn's end.
  const auto added = SentOf<app::NodeAdd>(harness.Platform());
  Expect(added.size() == 2);
  Expect(added.empty() || ParentOf(harness, added.back().node) == 1);
}

// The worker's event of the area, node 1, at places in 1/256 units.
app::BoxPointer Event(app::BoxPointerKind kind, app::BoxButton button,
                      std::int32_t x, std::int32_t y, std::uint8_t modifiers,
                      std::uint64_t time) {
  return app::BoxPointer{.window = 1,
                         .node = 1,
                         .kind = kind,
                         .button = button,
                         .x = x,
                         .y = y,
                         .width = 100 * 256,
                         .height = 50 * 256,
                         .modifiers = modifiers,
                         .time = time};
}

// Covers: canvas-slider R5, R6, R7
void TestEachEventReachesTheHandlerWithItsFields() {
  Harness harness;
  auto &area = ContentOf<PointerArea>(harness);
  std::vector<PointerEvent> heard;
  area.OnPointer(
      [&heard](const PointerEvent &event) { heard.push_back(event); });

  Expect(harness.Run({
             Messages(Event(app::BoxPointerKind::kPress, app::BoxButton::kRight,
                            (3 * 256) + 128, -(2 * 256), 3, 7)),
             Messages(Event(app::BoxPointerKind::kDrag, app::BoxButton::kRight,
                            200 * 256, 1, 0, 8)),
             Messages(Event(app::BoxPointerKind::kRelease,
                            app::BoxButton::kRight, 0, 0, 0, 9)),
             Messages(Event(app::BoxPointerKind::kPress,
                            app::BoxButton::kMiddle, 0, 0, 0, 10)),
             Messages(Event(app::BoxPointerKind::kCancel,
                            app::BoxButton::kMiddle, 0, 0, 0, 11)),
         }) == 1);

  Expect(heard.size() == 5);
  if (heard.size() != 5) {
    return;
  }
  const PointerEvent &press = heard.at(0);
  Expect(press.phase == PointerPhase::kPress);
  Expect(press.button == PointerButton::kRight);
  Expect(press.x == 3.5 && press.y == -2);
  Expect(press.modifiers ==
         Modifiers::None().With(Modifier::kSuper).With(Modifier::kShift));
  Expect(press.time == std::chrono::milliseconds(7));
  Expect(heard.at(1).phase == PointerPhase::kDrag && heard.at(1).x == 200);
  Expect(heard.at(2).phase == PointerPhase::kRelease);
  Expect(heard.at(3).button == PointerButton::kMiddle);
  Expect(heard.at(4).phase == PointerPhase::kCancel);
}

// Covers: canvas-slider R5
void TestAnAreaWithNoHandlerIgnoresItsEvents() {
  Harness harness;
  auto &area = ContentOf<PointerArea>(harness);
  int heard = 0;
  area.OnPointer([&heard](const PointerEvent &) { ++heard; });
  area.OnPointer({});

  Expect(harness.Run({Messages(Event(app::BoxPointerKind::kPress,
                                     app::BoxButton::kLeft, 0, 0, 0, 1))}) ==
         1);

  Expect(heard == 0);
}

// Covers: canvas-slider R11
void TestAnAreaUnderAButtonIsRefused() {
  Harness harness;
  auto &button = ContentOf<Button>(harness, std::string("Tile"));

  Expect(Is(button.SetContent(std::make_unique<PointerArea>()),
            Error::kControlUnderButton));

  Expect(harness.Run() == 1);
}

// An area in a column, node 2, which records the phases it hears.
struct Pressed {
  Pressed()
      : window(harness.MakeWindow()),
        column(window.SetContent(std::make_unique<Column>())->get()) {
    auto added = column.Add(std::make_unique<PointerArea>());
    Expect(added.has_value());
    area = &added->get();
    area->OnPointer(
        [this](const PointerEvent &event) { heard.push_back(event.phase); });
  }

  // Presses the area, then runs `change` in the next turn of the app.
  void PressThen(const std::function<void()> &change) {
    app::BoxPointer press =
        Event(app::BoxPointerKind::kPress, app::BoxButton::kLeft, 0, 0, 0, 1);
    press.node = 2;
    InTurns(harness, {[] {}, change}, {Messages(press)});
  }

  Harness harness;
  Window &window;
  Column &column;
  PointerArea *area = nullptr;
  std::vector<PointerPhase> heard;
};

const std::vector<PointerPhase> kPressAndCancel{PointerPhase::kPress,
                                                PointerPhase::kCancel};

// Covers: canvas-slider R9
void TestAnAreaTakenOutOfItsWindowInAPressIsCancelled() {
  Pressed pressed;
  std::unique_ptr<PointerArea> kept;

  pressed.PressThen([&] {
    auto removed = pressed.column.Remove(*pressed.area);
    Expect(removed.has_value());
    kept = std::move(*removed);
  });

  Expect(pressed.heard == kPressAndCancel);
}

// Covers: canvas-slider R9
void TestAnAreaTakenOutAndAddedAgainInATurnIsCancelledOnce() {
  Pressed pressed;

  pressed.PressThen([&] {
    auto removed = pressed.column.Remove(*pressed.area);
    Expect(removed.has_value() &&
           pressed.column.Add(std::move(*removed)).has_value());
  });

  Expect(pressed.heard == kPressAndCancel);
}

// Covers: canvas-slider R9
void TestAnAreaThatIsDestroyedInAPressHearsNothingMore() {
  Pressed pressed;

  pressed.PressThen(
      [&] { Expect(pressed.column.Remove(*pressed.area).has_value()); });

  Expect(pressed.heard == std::vector<PointerPhase>{PointerPhase::kPress});
}

// Covers: canvas-slider R9: a cancel's handler may destroy its own area.
void TestACancelsHandlerMayDestroyItsArea() {
  Pressed pressed;
  pressed.area->OnPointer([&pressed](const PointerEvent &event) {
    pressed.heard.push_back(event.phase);
    if (event.phase == PointerPhase::kCancel) {
      Expect(pressed.column.Remove(*pressed.area).has_value());
    }
  });

  pressed.PressThen(
      [&] { Expect(pressed.area->SetEnabled(false).has_value()); });

  Expect(pressed.heard == kPressAndCancel);
}

// Covers: canvas-slider R9: a cancel's handler may close the window.
void TestACancelsHandlerMayCloseTheWindow() {
  Pressed pressed;
  pressed.area->OnPointer([&pressed](const PointerEvent &event) {
    pressed.heard.push_back(event.phase);
    if (event.phase == PointerPhase::kCancel) {
      pressed.window.Close();
    }
  });

  pressed.PressThen(
      [&] { Expect(pressed.area->SetEnabled(false).has_value()); });

  Expect(pressed.heard == kPressAndCancel);
  Expect(pressed.harness.Platform().Count<app::DestroyWindow>() == 1);
}

}  // namespace

int main() {
  TestAnAreaUnderAButtonIsRefused();
  TestAnAreaTakenOutOfItsWindowInAPressIsCancelled();
  TestAnAreaTakenOutAndAddedAgainInATurnIsCancelledOnce();
  TestAnAreaThatIsDestroyedInAPressHearsNothingMore();
  TestACancelsHandlerMayDestroyItsArea();
  TestACancelsHandlerMayCloseTheWindow();
  TestAnAreaIsABoxThatTakesEveryButtonAndDrawsNothing();
  TestTheContentIsTheAreasOneChild();
  TestEachEventReachesTheHandlerWithItsFields();
  TestAnAreaWithNoHandlerIgnoresItsEvents();
  return check_status();
}
// NOLINTEND(misc-non-private-member-variables-in-classes)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
