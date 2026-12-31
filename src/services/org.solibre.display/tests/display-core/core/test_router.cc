// Covers: scene-workers R36, R38, R39, R40; toolkit-demo R37, R47, R50;
// desktop R73; system-settings R10; canvas-slider R6, R22
//
// Where each input event goes: to a worker, or to a move, with
// the grab, the content box the pointer is in and the close button's hover.
#include "core/router.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/cursors.h"
#include "core/decorations.h"
#include "core/input_events.h"
#include "core/windows.h"
#include "drawing/geometry.h"
#include "protocol/worker.h"

// The positions and sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Button;
using solibre::display::Dismissed;
using solibre::display::InputEvent;
using solibre::display::InputRouter;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::PointerAbsolute;
using solibre::display::PointerButton;
using solibre::display::PointerMotion;
using solibre::display::PointF;
using solibre::display::Redraw;
using solibre::display::ResizeEdge;
using solibre::display::Routed;
using solibre::display::Scroll;
using solibre::display::ScrollSource;
using solibre::display::ToWorker;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WindowResized;
using solibre::display::WindowStack;
using solibre::testing::Expect;
namespace worker = solibre::display::protocol::worker;

// A stack with one window and a router over it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record of the test's own state.
struct Rig {
  WindowStack stack{1000, 800};
  InputRouter router;
  WindowKey first{.app = 1, .id = 1};
  WindowKey second{.app = 1, .id = 2};
  solibre::display::PixelRect box;
  // The modifiers held, as the core's shortcuts count them.
  std::uint8_t modifiers = 0;

  Rig() { box = stack.Place(first, "one", 200, 100)->content; }

  std::vector<Routed> At(double x, double y, const InputEvent &event) {
    return router.Route(event, PointF{.x = x, .y = y}, stack, modifiers);
  }
  std::vector<Routed> Move(double x, double y) {
    return At(x, y, PointerMotion{.dx = 0, .dy = 0});
  }
  std::vector<Routed> Press(double x, double y, Button button = Button::kLeft) {
    return At(x, y, PointerButton{.button = button, .pressed = true});
  }
  std::vector<Routed> Release(double x, double y,
                              Button button = Button::kLeft) {
    return At(x, y, PointerButton{.button = button, .pressed = false});
  }
  // Inside the content box, `dx` and `dy` from its top left.
  [[nodiscard]] PointF In(double dx, double dy) const {
    return {.x = box.x + dx, .y = box.y + dy};
  }
  [[nodiscard]] PointF TitleBar() const {
    return {.x = box.x + 100.0, .y = box.y - 10.0};
  }
  [[nodiscard]] PointF CloseButton() const {
    return {.x = box.x + 16.0, .y = box.y - 14.0};
  }
  [[nodiscard]] PointF Border() const {
    return {.x = box.x - 0.5, .y = box.y + 50.0};
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

template <typename Message>
std::vector<Message> Workers(const std::vector<Routed> &routed) {
  std::vector<Message> found;
  for (const Routed &item : routed) {
    if (const auto *to = std::get_if<ToWorker>(&item)) {
      if (const auto *message = std::get_if<Message>(&to->message)) {
        found.push_back(*message);
      }
    }
  }
  return found;
}

// A turn of a mouse wheel, `dy` down, with no stop.
Scroll Wheel(std::int32_t dy) {
  return Scroll{
      .source = ScrollSource::kWheel, .dx = 0, .dy = dy, .stop = false};
}

// The areas the redraws ask for, in order.
std::vector<solibre::display::PixelRect> Areas(
    const std::vector<Routed> &routed) {
  std::vector<solibre::display::PixelRect> areas;
  for (const Routed &item : routed) {
    if (const auto *redraw = std::get_if<Redraw>(&item)) {
      areas.push_back(redraw->area);
    }
  }
  return areas;
}

// The windows the routed events say were resized, in order.
std::vector<WindowKey> Resizes(const std::vector<Routed> &routed) {
  std::vector<WindowKey> keys;
  for (const Routed &item : routed) {
    if (const auto *resized = std::get_if<WindowResized>(&item)) {
      keys.push_back(resized->window);
    }
  }
  return keys;
}

std::size_t Redraws(const std::vector<Routed> &routed) {
  std::size_t count = 0;
  for (const Routed &item : routed) {
    count += std::holds_alternative<Redraw>(item) ? 1 : 0;
  }
  return count;
}

using solibre::display::FrameGeometry;
using solibre::display::FrameOf;
using solibre::display::PixelRect;

void TestAHoverOverTheCloseButtonRedrawsOnlyItsSquare() {
  Rig rig;
  const PointF close = rig.CloseButton();
  auto routed = rig.Move(close.x, close.y);
  Expect(Areas(routed) ==
         std::vector<PixelRect>{FrameGeometry(rig.box).close_square});
  routed = rig.Move(900, 700);
  Expect(Areas(routed) ==
         std::vector<PixelRect>{FrameGeometry(rig.box).close_square});
}

void TestAFocusChangeRedrawsTheTitleBarsAndARaiseTheFrame() {
  Rig rig;
  rig.stack.Place(rig.second, "two", 100, 80);
  const PixelRect second_box = rig.stack.Find(rig.second)->content;
  // The first window is under the second: its press raises it, so its whole
  // frame is redrawn, and the title bar of the one that lost the focus.
  const PointF inside = rig.In(1, 1);
  auto routed = rig.Press(inside.x, inside.y);
  Expect(Areas(routed) ==
         std::vector<PixelRect>{FrameGeometry(second_box).title_bar,
                                FrameOf(rig.stack.Find(rig.first)->content)});
  // A press over no window leaves no window focused: its title bar only.
  static_cast<void>(rig.Release(inside.x, inside.y));
  routed = rig.Press(900, 700);
  Expect(Areas(routed) ==
         std::vector<PixelRect>{FrameGeometry(rig.box).title_bar});
}

void TestADragRedrawsTheFrameBeforeAndAfter() {
  Rig rig;
  const PointF bar = rig.TitleBar();
  static_cast<void>(rig.Press(bar.x, bar.y));
  const auto routed = rig.Move(bar.x + 30, bar.y + 12);
  const PixelRect moved{.x = rig.box.x + 30,
                        .y = rig.box.y + 12,
                        .width = rig.box.width,
                        .height = rig.box.height};
  Expect(Areas(routed) ==
         std::vector<PixelRect>{FrameOf(rig.box), FrameOf(moved)});
}

// Covers: system-settings R10: motion over no window goes nowhere.
void TestMotionOverNoWindowGoesNowhere() {
  Rig rig;
  const auto routed = rig.Move(900, 700);

  Expect(routed.empty());
}

void TestEnteringAContentBoxSendsEnterThenMotionThenLeave() {
  Rig rig;
  const PointF inside = rig.In(10.5, 20.5);
  auto routed = rig.Move(inside.x, inside.y);
  const auto enter = Workers<worker::Pointer>(routed);
  Expect(enter.size() == 1);
  Expect(enter.at(0).kind == worker::PointerKind::kEnter);
  Expect(enter.at(0).window == 1);
  Expect(enter.at(0).x == 10 * 256 + 128 && enter.at(0).y == 20 * 256 + 128);
  Expect(enter.at(0).button == worker::Button::kNone);
  routed = rig.Move(inside.x + 5, inside.y);
  const auto motion = Workers<worker::Pointer>(routed);
  Expect(motion.size() == 1);
  Expect(motion.at(0).kind == worker::PointerKind::kMotion);
  Expect(motion.at(0).x == 15 * 256 + 128);
  routed = rig.Move(900, 700);
  const auto leave = Workers<worker::Pointer>(routed);
  Expect(leave.size() == 1);
  Expect(leave.at(0).kind == worker::PointerKind::kLeave);
}

void TestAPositionBetweenUnitsKeepsItsFractionInPoints() {
  Rig rig;
  // A scale of 1.5 puts the pointer at thirds of a logical unit.
  const PointF inside = rig.In(2.0 + 1.0 / 3.0, 4.75);
  const auto routed = rig.Move(inside.x, inside.y);
  const auto enter = Workers<worker::Pointer>(routed);
  Expect(enter.size() == 1);
  Expect(enter.at(0).x == 2 * 256 + 85);
  Expect(enter.at(0).y == 4 * 256 + 192);
}

void TestAPressInTheContentRaisesFocusesAndGrabsUntilEveryButtonIsUp() {
  Rig rig;
  rig.stack.Place(rig.second, "two", 100, 80);
  const PointF inside = rig.In(1, 1);
  Expect(rig.stack.Focused() == rig.second);
  auto routed = rig.Press(inside.x, inside.y);
  Expect(rig.stack.Focused() == rig.first);
  Expect(rig.stack.BottomToTop().back().key == rig.first);
  const auto focus = Workers<worker::Focus>(routed);
  Expect(focus.size() == 2);
  Expect(focus.at(0).window == 2 && !focus.at(0).focused);
  Expect(focus.at(1).window == 1 && focus.at(1).focused);
  Expect(Redraws(routed) == 2);
  const auto press = Workers<worker::Pointer>(routed);
  Expect(press.size() == 1);
  Expect(press.at(0).kind == worker::PointerKind::kPress);
  Expect(press.at(0).button == worker::Button::kLeft);
  // A right press joins the grab, and the pointer far away is still the
  // window's until both are up.
  routed = rig.Press(inside.x, inside.y, Button::kRight);
  Expect(Workers<worker::Pointer>(routed).at(0).button ==
         worker::Button::kRight);
  routed = rig.Move(900, 700);
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kMotion);
  Expect(Workers<worker::Pointer>(routed).at(0).x > 200 * 256);
  routed = rig.Release(900, 700);
  Expect(Workers<worker::Pointer>(routed).size() == 1);
  routed = rig.Move(900, 700);
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kMotion);
  routed = rig.Release(900, 700, Button::kRight);
  const auto last = Workers<worker::Pointer>(routed);
  Expect(last.size() == 2);
  Expect(last.at(0).kind == worker::PointerKind::kRelease);
  Expect(last.at(0).button == worker::Button::kRight);
  Expect(last.at(1).kind == worker::PointerKind::kEnter ||
         last.at(1).kind == worker::PointerKind::kLeave);
  // Free again: motion over nothing goes nowhere.
  Expect(rig.Move(901, 700).empty());
}

// Desktop R73: each pointer message carries the time of the input event that
// made it, so a worker never times a click by when it handles it.
void TestEachPointerMessageCarriesTheTimeOfItsInputEvent() {
  Rig rig;
  const PointF inside = rig.In(1, 1);
  auto routed = rig.At(inside.x, inside.y,
                       PointerMotion{.dx = 0, .dy = 0, .time_us = 1000});
  Expect(Workers<worker::Pointer>(routed).at(0).time == 1000);
  routed = rig.At(
      inside.x, inside.y,
      PointerButton{.button = Button::kLeft, .pressed = true, .time_us = 2000});
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kPress);
  Expect(Workers<worker::Pointer>(routed).at(0).time == 2000);
  routed =
      rig.At(inside.x, inside.y,
             PointerButton{
                 .button = Button::kLeft, .pressed = false, .time_us = 3000});
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kRelease);
  Expect(Workers<worker::Pointer>(routed).at(0).time == 3000);
  routed =
      rig.At(900, 700, PointerAbsolute{.x = 0.9, .y = 0.9, .time_us = 4000});
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kLeave);
  Expect(Workers<worker::Pointer>(routed).at(0).time == 4000);
}

// Covers: canvas-slider R6, R22: every pointer message, an enter and a leave
// included, and every scroll carries the modifiers held, and none when none
// is.
void TestEachPointerMessageAndScrollCarriesTheHeldModifiers() {
  Rig rig;
  const PointF inside = rig.In(1, 1);
  Expect(
      Workers<worker::Pointer>(rig.Move(inside.x, inside.y)).at(0).modifiers ==
      0);
  rig.modifiers = 5;
  Expect(
      Workers<worker::Pointer>(rig.Press(inside.x, inside.y)).at(0).modifiers ==
      5);
  Expect(Workers<worker::Scroll>(rig.At(inside.x, inside.y, Wheel(120)))
             .at(0)
             .modifiers == 5);
  Expect(Workers<worker::Pointer>(rig.Release(inside.x, inside.y))
             .at(0)
             .modifiers == 5);
  rig.modifiers = 2;
  const auto left = Workers<worker::Pointer>(rig.Move(900, 700));
  Expect(left.at(0).kind == worker::PointerKind::kLeave);
  Expect(left.at(0).modifiers == 2);
  const auto entered = Workers<worker::Pointer>(rig.Move(inside.x, inside.y));
  Expect(entered.at(0).kind == worker::PointerKind::kEnter);
  Expect(entered.at(0).modifiers == 2);
}

void TestAMiddlePressIsRoutedAndOtherButtonsAreIgnored() {
  Rig rig;
  const PointF inside = rig.In(1, 1);
  auto routed = rig.Press(inside.x, inside.y, Button::kMiddle);
  Expect(Workers<worker::Pointer>(routed).at(0).button ==
         worker::Button::kMiddle);
  routed = rig.Release(inside.x, inside.y, Button::kMiddle);
  Expect(Workers<worker::Pointer>(routed).at(0).kind ==
         worker::PointerKind::kRelease);
  Expect(rig.Press(inside.x, inside.y, Button::kOther).empty());
  Expect(rig.Release(inside.x, inside.y, Button::kOther).empty());
}

void TestAPressOverNoWindowGivesTheCardEverythingUntilTheRelease() {
  Rig rig;
  rig.Press(rig.In(1, 1).x, rig.In(1, 1).y);
  rig.Release(rig.In(1, 1).x, rig.In(1, 1).y);
  Expect(rig.stack.Focused() == rig.first);
  rig.Move(900, 700);
  auto routed = rig.Press(900, 700);
  Expect(!rig.stack.Focused());
  const auto lost = Workers<worker::Focus>(routed);
  Expect(lost.size() == 1 && !lost.at(0).focused);
  // Over the window now, the press is still held: the window hears nothing
  // of the motion, and its release is the one pointer message.
  routed = rig.Move(rig.In(5, 5).x, rig.In(5, 5).y);
  Expect(Workers<worker::Pointer>(routed).empty());
  routed = rig.Release(rig.In(5, 5).x, rig.In(5, 5).y);
  Expect(Workers<worker::Pointer>(routed).size() == 1);
}

void TestALeftPressOnTheTitleBarMovesTheWindowAndNoWorkerHearsIt() {
  Rig rig;
  const PointF bar = rig.TitleBar();
  auto routed = rig.Press(bar.x, bar.y);
  Expect(Workers<worker::Pointer>(routed).empty());
  Expect(rig.stack.Focused() == rig.first);
  routed = rig.Move(bar.x + 30, bar.y + 12);
  Expect(Workers<worker::Pointer>(routed).empty());
  Expect(Redraws(routed) == 2);
  Expect(rig.stack.Find(rig.first)->content.x == rig.box.x + 30);
  Expect(rig.stack.Find(rig.first)->content.y == rig.box.y + 12);
  // Over the content box now, a move gives no worker an enter.
  routed = rig.Move(bar.x + 30, bar.y + 40);
  Expect(Workers<worker::Pointer>(routed).empty());
  rig.Release(bar.x + 30, bar.y + 40);
  Expect(rig.stack.Find(rig.first)->content.x == rig.box.x + 30);
  // After the release the motion is the window's again.
  const auto after = rig.Move(bar.x + 30, bar.y + 70);
  Expect(Workers<worker::Pointer>(after).size() == 1);
}

void TestARightPressOnTheTitleBarOrAPressOnTheBorderMovesNothing() {
  Rig rig;
  const PointF bar = rig.TitleBar();
  rig.Press(bar.x, bar.y, Button::kRight);
  rig.Move(bar.x + 30, bar.y + 12);
  Expect(rig.stack.Find(rig.first)->content.x == rig.box.x);
  rig.Release(bar.x + 30, bar.y + 12, Button::kRight);
  rig.Press(900, 700);
  rig.Release(900, 700);
  const PointF edge = rig.Border();
  const auto routed = rig.Press(edge.x, edge.y);
  Expect(rig.stack.Focused() == rig.first);
  Expect(Workers<worker::Pointer>(routed).empty());
  rig.Move(edge.x + 30, edge.y + 12);
  Expect(rig.stack.Find(rig.first)->content.x == rig.box.x);
}

void TestTheRouterSaysWhichWindowsCloseButtonIsHovered() {
  Rig rig;
  Expect(!rig.router.CloseHovered().has_value());
  const PointF close = rig.CloseButton();
  static_cast<void>(rig.Move(close.x, close.y));
  Expect(rig.router.CloseHovered() == rig.first);
  static_cast<void>(rig.Move(900, 700));
  Expect(!rig.router.CloseHovered().has_value());
}

void TestAClickOnTheCloseButtonSendsCloseOnlyWhenTheReleaseIsOverIt() {
  Rig rig;
  const PointF close = rig.CloseButton();
  auto routed = rig.Move(close.x, close.y);
  Expect(Redraws(routed) == 1);
  routed = rig.Press(close.x, close.y);
  Expect(Workers<worker::Close>(routed).empty());
  routed = rig.Release(close.x, close.y);
  Expect(Workers<worker::Close>(routed).size() == 1);
  Expect(Workers<worker::Close>(routed).at(0).window == 1);
  // Pressed there and released elsewhere is no click, and the hover ends.
  rig.Press(close.x, close.y);
  routed = rig.Release(rig.TitleBar().x, rig.TitleBar().y);
  Expect(Workers<worker::Close>(routed).empty());
  Expect(Redraws(routed) == 1);
  // A right click on it does nothing.
  rig.Press(close.x, close.y, Button::kRight);
  Expect(Workers<worker::Close>(rig.Release(close.x, close.y, Button::kRight))
             .empty());
}

// Covers: system-settings R10: with no focused window a key goes nowhere.
void TestKeysGoToTheFocusedWorkerOrNowhere() {
  Rig rig;
  rig.Press(900, 700);
  rig.Release(900, 700);
  auto routed = rig.At(0, 0, KeyPress{.text = "a", .keysym = 0x61});
  Expect(routed.empty());
  routed = rig.At(0, 0, KeyRelease{.keysym = 0x61});
  Expect(routed.empty());
  const PointF inside = rig.In(1, 1);
  rig.Press(inside.x, inside.y);
  rig.Release(inside.x, inside.y);
  routed = rig.At(0, 0, KeyPress{.text = "a", .keysym = 0x61});
  const auto down = Workers<worker::Key>(routed);
  Expect(down.size() == 1);
  Expect(down.at(0).window == 1 && down.at(0).keysym == 0x61 &&
         down.at(0).text == "a" && down.at(0).pressed);
  routed = rig.At(0, 0, KeyRelease{.keysym = 0x61});
  const auto up = Workers<worker::Key>(routed);
  Expect(up.size() == 1);
  Expect(up.at(0).keysym == 0x61 && up.at(0).text.empty());
  Expect(!up.at(0).pressed);
}

// Covers: toolkit-demo R50: the I-beam over a window's content whose worker
// asked for the text cursor, the arrow everywhere else.
void TestTheCursorIsTheIBeamOnlyOverTheContentOfAWindowThatAskedForIt() {
  const Rig rig;
  using solibre::display::CursorShape;
  using solibre::display::Hit;
  using solibre::display::Part;
  using Shape = solibre::display::protocol::worker::CursorShape;
  const Hit content{.window = rig.first, .part = Part::kContent};
  Expect(InputRouter::CursorFor(content, Shape::kText) == CursorShape::kIBeam);
  Expect(InputRouter::CursorFor(content, Shape::kArrow) == CursorShape::kArrow);
  Expect(InputRouter::CursorFor(content, Shape::kPointer) ==
         CursorShape::kPointer);
  // Covers: toolkit-showcase R9: a divider's `across` is the two-headed arrow.
  Expect(InputRouter::CursorFor(content, Shape::kAcross) ==
         CursorShape::kHorizontal);
  Expect(
      InputRouter::CursorFor(Hit{.window = rig.first, .part = Part::kTitleBar},
                             Shape::kPointer) == CursorShape::kArrow);
  Expect(InputRouter::CursorFor(
             Hit{.window = rig.first, .part = Part::kTitleBar}, Shape::kText) ==
         CursorShape::kArrow);
  Expect(InputRouter::CursorFor(Hit{.window = rig.first, .part = Part::kBorder},
                                Shape::kText) == CursorShape::kArrow);
  Expect(InputRouter::CursorFor(
             Hit{.window = rig.first, .part = Part::kCloseButton},
             Shape::kText) == CursorShape::kArrow);
  Expect(InputRouter::CursorFor(std::nullopt, Shape::kText) ==
         CursorShape::kArrow);
}

// Covers: toolkit-demo R37: a scroll event goes to the worker of the window
// under the pointer, whichever window has keyboard focus.
void TestAScrollGoesToTheWindowUnderThePointer() {
  Rig rig;
  const PointF inside = rig.In(10, 20);
  const auto routed = rig.At(inside.x, inside.y,
                             Scroll{.source = ScrollSource::kFinger,
                                    .dx = 256,
                                    .dy = -512,
                                    .stop = false});
  const auto scrolls = Workers<worker::Scroll>(routed);
  Expect(scrolls.size() == 1);
  Expect(scrolls.at(0).window == 1);
  Expect(scrolls.at(0).source == worker::ScrollSource::kFinger);
  Expect(scrolls.at(0).dx == 256 && scrolls.at(0).dy == -512);
  Expect(!scrolls.at(0).stop);
  Expect(Redraws(routed) == 0);
}

void TestAScrollGoesToTheWindowUnderThePointerNotTheFocusedOne() {
  Rig rig;
  const auto *other = rig.stack.Place(rig.second, "two", 200, 100);
  Expect(other != nullptr);
  // The second window was placed last and has the focus; the first shows at
  // the top left of its content box, which the second does not cover.
  Expect(rig.stack.Focused() == rig.second);
  const PointF over = rig.In(2, 2);
  const auto under = rig.stack.At(over);
  Expect(under.has_value());
  Expect(under && under->window == rig.first);
  const auto routed = rig.At(over.x, over.y, Wheel(120));
  const auto scrolls = Workers<worker::Scroll>(routed);
  Expect(scrolls.size() == 1);
  Expect(scrolls.at(0).window == rig.first.id);
  Expect(scrolls.at(0).source == worker::ScrollSource::kWheel);
  Expect(scrolls.at(0).dy == 120);
  Expect(rig.stack.Focused() == rig.second);
}

void TestAScrollOverNoContentGoesToNoWorker() {
  Rig rig;
  // The desktop, the title bar, the border and the close button.
  for (const PointF at : {PointF{.x = 900, .y = 700}, rig.TitleBar(),
                          rig.Border(), rig.CloseButton()}) {
    Expect(Workers<worker::Scroll>(rig.At(at.x, at.y, Wheel(120))).empty());
  }
}

// A scroll is no motion: it enters and leaves no window.
void TestAScrollChangesNeitherTheGrabNorTheWindowThePointerIsIn() {
  Rig rig;
  const PointF inside = rig.In(10, 20);
  auto routed = rig.At(inside.x, inside.y, Wheel(120));
  Expect(Workers<worker::Pointer>(routed).empty());
  // With a press held, the scroll still goes to the window under the pointer.
  rig.Press(inside.x, inside.y);
  routed = rig.At(inside.x, inside.y, Wheel(-120));
  Expect(Workers<worker::Scroll>(routed).size() == 1);
  Expect(Workers<worker::Pointer>(routed).empty());
}

// A rig whose window can be resized: its frame is (39, 43) to (241, 173), and
// its resize band 5 units outside that.
Rig ResizableRig() {
  Rig rig;
  rig.stack.Find(rig.first)->resizable = true;
  return rig;
}

// Covers: toolkit-demo R47: a left press in a resize area, then motion,
// resizes the window until the release, and no worker hears the press.
void TestALeftPressInAResizeAreaResizesTheWindowByTheMotionUntilTheRelease() {
  Rig rig = ResizableRig();
  auto routed = rig.Press(243, 120);
  Expect(Workers<worker::Pointer>(routed).empty());
  Expect(Resizes(routed).empty());
  routed = rig.Move(263, 130);
  Expect(Resizes(routed) == std::vector<WindowKey>{rig.first});
  Expect(rig.stack.Find(rig.first)->content ==
         PixelRect{.x = 40, .y = 72, .width = 220, .height = 100});
  // The frame before and after are redrawn.
  Expect(
      Areas(routed) ==
      std::vector<PixelRect>{
          FrameOf(PixelRect{.x = 40, .y = 72, .width = 200, .height = 100}),
          FrameOf(PixelRect{.x = 40, .y = 72, .width = 220, .height = 100})});
  // The motion counts from the press, not from the last motion.
  routed = rig.Move(253, 400);
  Expect(rig.stack.Find(rig.first)->content ==
         PixelRect{.x = 40, .y = 72, .width = 210, .height = 100});
  Expect(Workers<worker::Pointer>(routed).empty());
  // The pointer over the window's content sends nothing to its worker, and
  // far to the left it is the window's minimum.
  routed = rig.Move(100, 100);
  Expect(Workers<worker::Pointer>(routed).empty());
  Expect(rig.stack.Find(rig.first)->content.width == 64);
  // The release is no press of the window's: it is the window the pointer is
  // then over that is entered.
  routed = rig.Release(100, 100);
  const auto entered = Workers<worker::Pointer>(routed);
  Expect(entered.size() == 1 &&
         entered.at(0).kind == worker::PointerKind::kEnter);
  Expect(Resizes(rig.Move(900, 700)).empty());
}

void TestAMotionThatChangesNothingResizesNothing() {
  Rig rig = ResizableRig();
  rig.Press(243, 120);
  const auto routed = rig.Move(243, 400);
  Expect(Resizes(routed).empty() && Redraws(routed) == 0);
}

// Covers: toolkit-demo R47: a corner resizes both sizes, and the left and
// top edges move the window.
void TestACornerResizesBothSizesAndTheTopLeftMovesTheWindow() {
  Rig rig = ResizableRig();
  rig.Press(243, 175);
  rig.Move(253, 195);
  Expect(rig.stack.Find(rig.first)->content ==
         PixelRect{.x = 40, .y = 72, .width = 210, .height = 120});
  rig.Release(253, 195);
  rig.Press(37, 41);
  rig.Move(27, 31);
  Expect(rig.stack.Find(rig.first)->content ==
         PixelRect{.x = 30, .y = 62, .width = 220, .height = 130});
}

void TestOnlyALeftPressInAResizeAreaStartsAResize() {
  Rig rig = ResizableRig();
  auto routed = rig.Press(243, 120, Button::kRight);
  Expect(Workers<worker::Pointer>(routed).empty());
  routed = rig.Move(263, 120);
  Expect(Resizes(routed).empty());
  Expect(rig.stack.Find(rig.first)->content.width == 200);
  rig.Release(263, 120, Button::kRight);
  // The press of a window that is not resizable is over nothing.
  Rig fixed;
  routed = fixed.Press(243, 120);
  Expect(Workers<worker::Pointer>(routed).empty());
}

void TestAPressInAResizeAreaRaisesAndFocusesItsWindow() {
  Rig rig = ResizableRig();
  rig.stack.Place(rig.second, "two", 100, 80,
                  PixelRect{.x = 400, .y = 300, .width = 0, .height = 0});
  Expect(rig.stack.Focused() == rig.second);
  const auto routed = rig.Press(243, 120);
  Expect(rig.stack.Focused() == rig.first);
  Expect(rig.stack.BottomToTop().back().key == rig.first);
  Expect(Workers<worker::Focus>(routed).size() == 2);
}

// Covers: toolkit-demo R50: the router says the edge being resized, which the
// cursor keeps while the grab lasts, and the cursor over each area.
void TestTheResizeGrabKeepsItsEdgeUntilTheRelease() {
  Rig rig = ResizableRig();
  Expect(!rig.router.ResizeGrab().has_value());
  rig.Press(243, 120);
  Expect(rig.router.ResizeGrab() == ResizeEdge::kRight);
  rig.Move(100, 100);
  Expect(rig.router.ResizeGrab() == ResizeEdge::kRight);
  rig.Release(100, 100);
  Expect(!rig.router.ResizeGrab().has_value());
}

void TestTheCursorOverAResizeAreaIsTheTwoHeadedArrowOfItsEdge() {
  using solibre::display::CursorShape;
  using solibre::display::Hit;
  using solibre::display::Part;
  using Shape = solibre::display::protocol::worker::CursorShape;
  const WindowKey key{.app = 1, .id = 1};
  const auto shape = [&key](ResizeEdge edge) {
    return InputRouter::CursorFor(
        Hit{.window = key, .part = Part::kResize, .edge = edge}, Shape::kText);
  };
  Expect(shape(ResizeEdge::kLeft) == CursorShape::kHorizontal);
  Expect(shape(ResizeEdge::kRight) == CursorShape::kHorizontal);
  Expect(shape(ResizeEdge::kTop) == CursorShape::kVertical);
  Expect(shape(ResizeEdge::kBottom) == CursorShape::kVertical);
  Expect(shape(ResizeEdge::kTopLeft) == CursorShape::kDiagonalDown);
  Expect(shape(ResizeEdge::kBottomRight) == CursorShape::kDiagonalDown);
  Expect(shape(ResizeEdge::kTopRight) == CursorShape::kDiagonalUp);
  Expect(shape(ResizeEdge::kBottomLeft) == CursorShape::kDiagonalUp);
  Expect(InputRouter::CursorForEdge(ResizeEdge::kBottom) ==
         CursorShape::kVertical);
}

void TestAForgottenWindowEndsItsResize() {
  Rig rig = ResizableRig();
  rig.Press(243, 120);
  rig.stack.Remove(rig.first);
  rig.router.Forget(rig.first);
  Expect(!rig.router.ResizeGrab().has_value());
  Expect(Resizes(rig.Move(263, 120)).empty());
}

void TestAForgottenWindowEndsItsGrabAndHover() {
  Rig rig;
  const PointF inside = rig.In(1, 1);
  rig.Press(inside.x, inside.y);
  rig.stack.Remove(rig.first);
  rig.router.Forget(rig.first);
  const auto routed = rig.Move(900, 700);
  Expect(routed.empty());
}

void TestAbsoluteMotionIsRoutedLikeRelativeMotion() {
  Rig rig;
  const auto routed = rig.At(900, 700, PointerAbsolute{.x = 0.9, .y = 0.9});
  Expect(routed.empty());
}

constexpr WindowKey kBar{.app = 9, .id = 1};
constexpr WindowKey kDock{.app = 9, .id = 2};
constexpr WindowKey kMenu{.app = 9, .id = 3};

// The rig with the desktop's windows over its window: the bar across the top,
// a dock at the bottom and, when `menu` is true, a menu below the bar.
Rig DesktopRig(bool menu) {
  Rig rig;
  rig.stack.PlaceDesktop(
      kBar, WindowKind::kBar, "",
      PixelRect{.x = 0, .y = 0, .width = 1000, .height = 28});
  rig.stack.PlaceDesktop(
      kDock, WindowKind::kDock, "",
      PixelRect{.x = 300, .y = 732, .width = 200, .height = 68});
  if (menu) {
    rig.stack.PlaceDesktop(
        kMenu, WindowKind::kMenu, "",
        PixelRect{.x = 100, .y = 28, .width = 150, .height = 100});
  }
  return rig;
}

std::size_t Dismissals(const std::vector<Routed> &routed) {
  std::size_t count = 0;
  for (const Routed &item : routed) {
    count += std::holds_alternative<Dismissed>(item) ? 1 : 0;
  }
  return count;
}

// Covers: desktop R35: a press on a desktop window goes to its worker, and
// changes neither the focus nor the order.
void TestAPressOnADesktopWindowGoesToItsWorkerAndRaisesAndFocusesNothing() {
  Rig rig = DesktopRig(false);
  const auto focused = rig.stack.Focused();
  const auto order = rig.stack.BottomToTop().size();
  const auto routed = rig.Press(310.5, 740);
  const auto pressed = Workers<worker::Pointer>(routed);
  Expect(pressed.size() == 1 && routed.size() == 1);
  Expect(pressed.at(0).window == kDock.id);
  Expect(pressed.at(0).kind == worker::PointerKind::kPress);
  Expect(pressed.at(0).button == worker::Button::kLeft);
  Expect(pressed.at(0).x == 10 * 256 + 128 && pressed.at(0).y == 8 * 256);
  Expect(Workers<worker::Focus>(routed).empty());
  Expect(rig.stack.Focused() == focused);
  Expect(rig.stack.BottomToTop().size() == order);
  const auto released = rig.Release(310.5, 740);
  Expect(Workers<worker::Pointer>(released).size() == 1);
  Expect(Workers<worker::Pointer>(released).at(0).kind ==
         worker::PointerKind::kRelease);
}

void TestADesktopWindowHasNoFrameForAPressOrAHover() {
  Rig rig = DesktopRig(false);
  // Just above the dock, where a normal window's title bar would be.
  const auto routed = rig.Press(310, 731);
  Expect(Workers<worker::Pointer>(routed).empty());
  static_cast<void>(rig.Release(310, 731));
  const auto moved = rig.Move(310, 740);
  Expect(Redraws(moved) == 0);
  Expect(rig.router.CloseHovered() == std::nullopt);
}

void TestAPressOnADesktopWindowStaysWithItUntilEveryButtonIsUp() {
  Rig rig = DesktopRig(false);
  static_cast<void>(rig.Press(310, 740));
  const auto moved = rig.Move(900, 500);
  Expect(Workers<worker::Pointer>(moved).size() == 1);
  Expect(Workers<worker::Pointer>(moved).at(0).kind ==
         worker::PointerKind::kMotion);
  static_cast<void>(rig.Press(310, 740, Button::kRight));
  static_cast<void>(rig.Release(310, 740));
  const auto last = rig.Release(310, 740, Button::kRight);
  Expect(Workers<worker::Pointer>(last).size() == 1);
  // Free again: the window hears the pointer leave once, then nothing.
  static_cast<void>(rig.Move(901, 500));
  Expect(rig.Move(900, 500).empty());
}

constexpr WindowKey kPopUp{.app = 1, .id = 5};

// A rig with an app's pop-up menu open over its window.
Rig PopUpRig() {
  Rig rig;
  const auto placed = rig.stack.PlacePopUp(
      kPopUp, rig.first,
      solibre::display::PixelRect{
          .x = 300, .y = 300, .width = 100, .height = 100});
  Expect(placed.window != nullptr);
  return rig;
}

// Covers: toolkit-parts R26: a press outside an app's pop-up names it in the
// dismissal and is swallowed with its release; a press on it is the app's.
void TestAPressOutsideAPopUpNamesItAndIsSwallowed() {
  Rig rig = PopUpRig();
  static_cast<void>(rig.Move(40, 80));
  const auto routed = rig.Press(40, 80);
  Expect(Dismissals(routed) == 1 && routed.size() == 1);
  Expect(std::get<Dismissed>(routed.at(0)).pop_up == kPopUp);
  Expect(rig.Release(40, 80).empty());
}

void TestAPressOnAPopUpGoesToItsWorker() {
  Rig rig = PopUpRig();
  const auto routed = rig.Press(310, 310);
  Expect(Dismissals(routed) == 0);
  Expect(Workers<worker::Pointer>(routed).size() == 1);
  Expect(Workers<worker::Pointer>(routed).at(0).window == kPopUp.id);
}

// Covers: desktop R26: a press that dismisses the menu goes nowhere else, and
// its release with it.
void TestAPressOnANormalWindowWithAMenuShownDismissesAndIsSwallowed() {
  Rig rig = DesktopRig(true);
  const auto focused = rig.stack.Focused();
  const PointF inside = rig.In(5, 5);
  static_cast<void>(rig.Move(inside.x, inside.y));
  const auto routed = rig.Press(inside.x, inside.y);
  Expect(Dismissals(routed) == 1 && routed.size() == 1);
  Expect(rig.stack.Focused() == focused);
  const auto moved = rig.Move(inside.x + 4, inside.y + 4);
  Expect(moved.empty());
  const auto released = rig.Release(inside.x, inside.y);
  Expect(released.empty());
  // Once released, a press is a press again.
  rig.stack.Remove(kMenu);
  const auto next = rig.Press(inside.x, inside.y);
  Expect(Workers<worker::Pointer>(next).size() == 1);
}

void TestAPressOverNoWindowWithAMenuShownDismissesAndGoesNoFurther() {
  Rig rig = DesktopRig(true);
  static_cast<void>(rig.Move(900, 600));
  const auto routed = rig.Press(900, 600);
  Expect(Dismissals(routed) == 1 && routed.size() == 1);
  Expect(rig.Release(900, 600).empty());
}

void TestAPressOnTheDockWithAMenuShownDismissesAndGoesToNoWorker() {
  Rig rig = DesktopRig(true);
  static_cast<void>(rig.Move(310, 740));
  const auto routed = rig.Press(310, 740);
  Expect(Dismissals(routed) == 1 && routed.size() == 1);
  Expect(rig.Release(310, 740).empty());
}

void TestAPressOnTheBarOrTheMenuWithAMenuShownGoesToTheirWorker() {
  Rig rig = DesktopRig(true);
  auto routed = rig.Press(600, 10);
  Expect(Dismissals(routed) == 0);
  Expect(Workers<worker::Pointer>(routed).size() == 1);
  Expect(Workers<worker::Pointer>(routed).at(0).window == kBar.id);
  static_cast<void>(rig.Release(600, 10));
  routed = rig.Press(150, 60);
  Expect(Dismissals(routed) == 0);
  Expect(Workers<worker::Pointer>(routed).size() == 1);
  Expect(Workers<worker::Pointer>(routed).at(0).window == kMenu.id);
}

void TestASecondButtonPressedDuringASwallowedPressIsSwallowedToo() {
  Rig rig = DesktopRig(true);
  static_cast<void>(rig.Move(900, 600));
  Expect(Dismissals(rig.Press(900, 600)) == 1);
  Expect(rig.Press(900, 600, Button::kRight).empty());
  Expect(rig.Release(900, 600).empty());
  Expect(rig.Release(900, 600, Button::kRight).empty());
  rig.stack.Remove(kMenu);
  Expect(Dismissals(rig.Press(900, 600)) == 0);
}

void TestAForgottenWindowDoesNotEndASwallowedPress() {
  Rig rig = DesktopRig(true);
  const PointF inside = rig.In(5, 5);
  static_cast<void>(rig.Move(inside.x, inside.y));
  Expect(Dismissals(rig.Press(inside.x, inside.y)) == 1);
  rig.stack.Remove(rig.first);
  rig.router.Forget(rig.first);
  Expect(rig.Release(inside.x, inside.y).empty());
}

void TestARaiseKeepsANormalWindowBelowTheDesktopsAndRedrawsNoDesktopFrame() {
  Rig rig = DesktopRig(false);
  rig.stack.Place(rig.second, "two", 100, 80);
  const PointF inside = rig.In(1, 1);
  const auto routed = rig.Press(inside.x, inside.y);
  Expect(rig.stack.BottomToTop().at(1).key == rig.first);
  Expect(rig.stack.BottomToTop().at(2).key == kBar);
  Expect(Workers<worker::Focus>(routed).size() == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressOnADesktopWindowGoesToItsWorkerAndRaisesAndFocusesNothing();
  TestADesktopWindowHasNoFrameForAPressOrAHover();
  TestAPressOnADesktopWindowStaysWithItUntilEveryButtonIsUp();
  TestAPressOnANormalWindowWithAMenuShownDismissesAndIsSwallowed();
  TestAPressOutsideAPopUpNamesItAndIsSwallowed();
  TestAPressOnAPopUpGoesToItsWorker();
  TestAPressOverNoWindowWithAMenuShownDismissesAndGoesNoFurther();
  TestAPressOnTheDockWithAMenuShownDismissesAndGoesToNoWorker();
  TestAPressOnTheBarOrTheMenuWithAMenuShownGoesToTheirWorker();
  TestASecondButtonPressedDuringASwallowedPressIsSwallowedToo();
  TestAForgottenWindowDoesNotEndASwallowedPress();
  TestARaiseKeepsANormalWindowBelowTheDesktopsAndRedrawsNoDesktopFrame();
  TestAHoverOverTheCloseButtonRedrawsOnlyItsSquare();
  TestAFocusChangeRedrawsTheTitleBarsAndARaiseTheFrame();
  TestADragRedrawsTheFrameBeforeAndAfter();
  TestMotionOverNoWindowGoesNowhere();
  TestEnteringAContentBoxSendsEnterThenMotionThenLeave();
  TestAPositionBetweenUnitsKeepsItsFractionInPoints();
  TestAPressInTheContentRaisesFocusesAndGrabsUntilEveryButtonIsUp();
  TestEachPointerMessageCarriesTheTimeOfItsInputEvent();
  TestEachPointerMessageAndScrollCarriesTheHeldModifiers();
  TestAMiddlePressIsRoutedAndOtherButtonsAreIgnored();
  TestAPressOverNoWindowGivesTheCardEverythingUntilTheRelease();
  TestALeftPressOnTheTitleBarMovesTheWindowAndNoWorkerHearsIt();
  TestARightPressOnTheTitleBarOrAPressOnTheBorderMovesNothing();
  TestTheRouterSaysWhichWindowsCloseButtonIsHovered();
  TestAClickOnTheCloseButtonSendsCloseOnlyWhenTheReleaseIsOverIt();
  TestKeysGoToTheFocusedWorkerOrNowhere();
  TestTheCursorIsTheIBeamOnlyOverTheContentOfAWindowThatAskedForIt();
  TestAScrollGoesToTheWindowUnderThePointer();
  TestAScrollGoesToTheWindowUnderThePointerNotTheFocusedOne();
  TestAScrollOverNoContentGoesToNoWorker();
  TestAScrollChangesNeitherTheGrabNorTheWindowThePointerIsIn();
  TestALeftPressInAResizeAreaResizesTheWindowByTheMotionUntilTheRelease();
  TestAMotionThatChangesNothingResizesNothing();
  TestACornerResizesBothSizesAndTheTopLeftMovesTheWindow();
  TestOnlyALeftPressInAResizeAreaStartsAResize();
  TestAPressInAResizeAreaRaisesAndFocusesItsWindow();
  TestTheResizeGrabKeepsItsEdgeUntilTheRelease();
  TestTheCursorOverAResizeAreaIsTheTwoHeadedArrowOfItsEdge();
  TestAForgottenWindowEndsItsResize();
  TestAForgottenWindowEndsItsGrabAndHover();
  TestAbsoluteMotionIsRoutedLikeRelativeMotion();
  return check_status();
}
