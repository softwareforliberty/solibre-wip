// Covers: scene-workers R36, R42
//
// A window's decorations: their boxes, the role each part is drawn with in
// each state, the title's clip, and the doubling at scale 2, against a fake
// text shaper.
#include "core/decorations.h"

#include <cstddef>
#include <variant>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/windows.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The boxes and the sizes are worked out by hand from the spec's table.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ColourRole;
using solibre::display::DrawDecorations;
using solibre::display::DrawGlyphs;
using solibre::display::DrawList;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::FrameGeometry;
using solibre::display::PixelRect;
using solibre::display::RectF;
using solibre::display::Variant;
using solibre::display::Window;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;

// The sample theme's window-title font: its place among the sorted tokens.
constexpr std::size_t kWindowTitleId = 2;

Window SomeWindow() {
  Window window;
  window.title = "Notes";
  window.content = {.x = 100, .y = 100, .width = 200, .height = 100};
  return window;
}

// What a state draws: the commands of the decorations.
DrawList Drawn(const Window &window, bool focused, bool hovered,
               double scale = 1, FakeShaper *shaper = nullptr,
               bool not_responding = false) {
  const solibre::display::ResolvedTheme theme =
      solibre::display::Resolve(SampleTheme(), Variant::kLight);
  FakeShaper own(scale);
  DrawList list;
  DrawDecorations(list, window, focused, hovered, not_responding, theme,
                  shaper == nullptr ? own : *shaper, scale);
  return list;
}

bool Same(const RectF &rect, double x, double y, double width, double height) {
  return rect.x == x && rect.y == y && rect.width == width &&
         rect.height == height;
}

const FillRect &Fill(const DrawList &list, std::size_t index) {
  return std::get<FillRect>(list.at(index));
}

void TestTheBoxesFollowTheSpecsTable() {
  const auto boxes =
      FrameGeometry(PixelRect{.x = 100, .y = 100, .width = 200, .height = 100});
  Expect(boxes.frame ==
         PixelRect{.x = 99, .y = 71, .width = 202, .height = 130});
  Expect(boxes.title_bar ==
         PixelRect{.x = 100, .y = 72, .width = 200, .height = 28});
  Expect(boxes.title_clip ==
         PixelRect{.x = 132, .y = 72, .width = 136, .height = 28});
  Expect(boxes.content ==
         PixelRect{.x = 100, .y = 100, .width = 200, .height = 100});
  Expect(boxes.close_square ==
         PixelRect{.x = 106, .y = 76, .width = 20, .height = 20});
  Expect(boxes.close_circle ==
         PixelRect{.x = 110, .y = 80, .width = 12, .height = 12});
}

void TestAFocusedWindowIsABorderATitleBarATitleAndACloseButton() {
  const DrawList list = Drawn(SomeWindow(), true, false);
  Expect(list.size() == 7);
  const auto border = SampleColour(ColourRole::kWindowBorder, Variant::kLight);
  for (std::size_t i = 0; i < 4; ++i) {
    Expect(Fill(list, i).colour == border);
  }
  Expect(Fill(list, 0).rect.width == 202 && Fill(list, 0).rect.height == 1);
  Expect(Fill(list, 2).rect.width == 1 && Fill(list, 2).rect.height == 130);
  Expect(Fill(list, 4).colour ==
         SampleColour(ColourRole::kWindowTitleFill, Variant::kLight));
  Expect(Same(Fill(list, 4).rect, 100, 72, 200, 28));
  const auto &title = std::get<DrawGlyphs>(list.at(5));
  Expect(title.colour ==
         SampleColour(ColourRole::kWindowTitleText, Variant::kLight));
  Expect(
      (title.clip == PixelRect{.x = 132, .y = 72, .width = 136, .height = 28}));
  const auto &close = std::get<FillRoundedRect>(list.at(6));
  Expect(close.colour ==
         SampleColour(ColourRole::kWindowCloseFill, Variant::kLight));
  Expect(close.radius == 6);
  Expect(Same(close.rect, 110, 80, 12, 12));
}

// Covers: toolkit-parts R10
void TestAWindowWithoutTheCloseButtonDrawsNoCloseCircle() {
  Window window = SomeWindow();
  window.buttons = solibre::display::TitleBarButtons::FromBits(2);
  const DrawList list = Drawn(window, true, false);
  Expect(list.size() == 6);
  Expect(!std::holds_alternative<FillRoundedRect>(list.back()));
}

void TestTheTitleIsShapedInTheWindowTitleFont() {
  FakeShaper shaper;
  const DrawList list = Drawn(SomeWindow(), true, false, 1, &shaper);
  Expect(shaper.Calls().size() == 1);
  Expect(shaper.Calls().front().first == kWindowTitleId);
  Expect(shaper.Calls().front().second == "Notes");
  Expect(!list.empty());
}

void TestAnUnfocusedWindowTakesTheInactiveFill() {
  const DrawList list = Drawn(SomeWindow(), false, false);
  Expect(Fill(list, 4).colour ==
         SampleColour(ColourRole::kWindowTitleFillInactive, Variant::kLight));
}

void TestTheHoveredCloseButtonTakesTheHoverFill() {
  const DrawList list = Drawn(SomeWindow(), true, true);
  Expect(std::get<FillRoundedRect>(list.at(6)).colour ==
         SampleColour(ColourRole::kWindowCloseFillHover, Variant::kLight));
}

void TestAnUnresponsiveWindowTakesItsFillFocusedOrNotAndAnOverlay() {
  Window window = SomeWindow();
  window.unresponsive = true;
  for (const bool focused : {true, false}) {
    const DrawList list = Drawn(window, focused, false);
    Expect(list.size() == 8);
    Expect(Fill(list, 4).colour ==
           SampleColour(ColourRole::kWindowTitleFillUnresponsive,
                        Variant::kLight));
    Expect(
        Fill(list, 7).colour ==
        SampleColour(ColourRole::kWindowUnresponsiveOverlay, Variant::kLight));
    Expect(Same(Fill(list, 7).rect, 100, 100, 200, 100));
  }
}

// Covers: toolkit-demo R48, Decorations: the not-responding mark is the title
// bar's fill and the title's words, with no overlay, so the content stays live.
void TestANotRespondingWindowHasTheMarkedFillAndTitleAndNoOverlay() {
  for (const bool focused : {true, false}) {
    FakeShaper shaper;
    const DrawList list = Drawn(SomeWindow(), focused, false, 1, &shaper, true);
    Expect(list.size() == 7);
    Expect(Fill(list, 4).colour ==
           SampleColour(ColourRole::kWindowTitleFillUnresponsive,
                        Variant::kLight));
    Expect(shaper.Calls().size() == 1);
    Expect(shaper.Calls().front().second == "Notes (not responding)");
  }
}

void TestAnUnresponsiveWindowTakesPrecedenceOverTheNotRespondingMark() {
  Window window = SomeWindow();
  window.unresponsive = true;
  FakeShaper shaper;
  const DrawList list = Drawn(window, true, false, 1, &shaper, true);
  Expect(list.size() == 8);
  Expect(shaper.Calls().front().second == "Notes");
}

void TestAtScaleTwoEveryBoxAndTheRadiusDouble() {
  const DrawList list = Drawn(SomeWindow(), true, false, 2);
  Expect(Same(Fill(list, 4).rect, 200, 144, 400, 56));
  Expect(Fill(list, 0).rect.width == 404 && Fill(list, 0).rect.height == 2);
  const auto &title = std::get<DrawGlyphs>(list.at(5));
  Expect((title.clip ==
          PixelRect{.x = 264, .y = 144, .width = 272, .height = 56}));
  const auto &close = std::get<FillRoundedRect>(list.at(6));
  Expect(close.radius == 12);
  Expect(Same(close.rect, 220, 160, 24, 24));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheBoxesFollowTheSpecsTable();
  TestAFocusedWindowIsABorderATitleBarATitleAndACloseButton();
  TestAWindowWithoutTheCloseButtonDrawsNoCloseCircle();
  TestTheTitleIsShapedInTheWindowTitleFont();
  TestAnUnfocusedWindowTakesTheInactiveFill();
  TestTheHoveredCloseButtonTakesTheHoverFill();
  TestAnUnresponsiveWindowTakesItsFillFocusedOrNotAndAnOverlay();
  TestANotRespondingWindowHasTheMarkedFillAndTitleAndNoOverlay();
  TestAnUnresponsiveWindowTakesPrecedenceOverTheNotRespondingMark();
  TestAtScaleTwoEveryBoxAndTheRadiusDouble();
  return check_status();
}
