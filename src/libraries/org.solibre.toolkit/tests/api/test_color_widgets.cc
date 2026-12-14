// Covers: image-editor R9 to R15
//
// The color well, the palette and the app's color picker through the public
// API: their nodes and looks, the click that makes a well active and shows the
// Colors window, each control changing the active well's color, R14's
// acceptance example, and a destroyed well leaving the picker shown.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/color.h"
#include "solibre/toolkit/color_picker.h"
#include "solibre/toolkit/color_well.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/palette.h"

// jscpd:ignore-start (each file names the symbols it uses)
// The numbers are ids and coordinates of the spec's layouts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Color;
using solibre::toolkit::ColorPicker;
using solibre::toolkit::ColorWell;
using solibre::toolkit::Error;
using solibre::toolkit::Palette;
using solibre::toolkit::PointerButton;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// A well alone in a window is node 1, the box inside it node 2. The Colors
// window is window 2: its column is node 1, its palette 2, the palette's 20
// swatches 3 to 22 and its pointer area 23; the hue/saturation box is 24 with
// its image, ring and pointer area 25 to 27; the six rows follow, 4 nodes
// each from 28, their sliders 30, 34, 38, 42, 46 and 50; the hex row is 52,
// its label 53 and its field 54.
constexpr std::uint32_t kWell = 1;
constexpr std::uint32_t kColors = 2;
constexpr std::uint32_t kPalettePointer = 23;
constexpr std::uint32_t kAreaPointer = 27;
constexpr std::uint32_t kHexField = 54;
constexpr std::uint32_t kSliderR = 30;
constexpr std::uint32_t kSliderV = 50;

app::Region Click(std::uint32_t window, std::uint32_t node) {
  return app::Region{window, node, app::RegionKind::kClicked, 1};
}

app::Pointer Pointer(std::uint32_t window, std::uint32_t node,
                     app::PointerKind kind, app::PointerButton button, int x,
                     int y) {
  return app::Pointer{window, node, kind, button, x, y, false};
}

void TestAColorWellIsAButtonHoldingItsColor() {
  Harness harness;
  ColorWell &well = ContentOf<ColorWell>(harness, harness.App());
  Expect(well.GetColor() == Color{});
  Expect(well.SetColor(Color{255, 128, 0}).has_value());
  Expect(well.GetColor() == Color{255, 128, 0});
  bool called = false;
  well.OnChanged([&called](Color) { called = true; });

  Expect(harness.Run() == 1);

  Expect(!called);
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 2 && adds.at(0).kind == app::NodeKind::kButton &&
         adds.at(1).kind == app::NodeKind::kBox);
  const auto set = LastFor<app::SetButton>(harness.Platform(), kWell);
  Expect(set.item.role == "color-well" && set.item.label == "#ff8000");
  Expect(set.item.width == 32 && set.item.height == 32);
  Expect(set.container.border == "color-well.border" &&
         set.container.border_width == 1);
  Expect(set.container.padding_top == "3" && set.enabled);
  Expect(LastFor<app::SetBox>(harness.Platform(), 2).container.fill ==
         "#ff8000");
}

void TestAClickMakesTheWellActiveAndShowsTheColorsWindow() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto &well = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  Expect(well.SetColor(Color{255, 128, 0}).has_value());
  ColorPicker &picker = ColorPicker::Of(harness.App());
  Expect(&picker == &ColorPicker::Of(harness.App()));
  Expect(!picker.IsShown() && picker.ActiveWell() == nullptr);

  // The box is node 1, the well 2.
  Expect(harness.Run({Messages(Click(1, 2))}) == 1);

  Expect(picker.IsShown() && picker.ActiveWell() == &well);
  const auto windows = SentOf<app::CreateWindow>(harness.Platform());
  Expect(windows.size() == 2);
  Expect(windows.at(1).title == "Colors" && windows.at(1).width == 280 &&
         windows.at(1).height == 520 && !windows.at(1).resizable);
  const auto ring = LastFor<app::SetButton>(harness.Platform(), 2);
  Expect(ring.container.border == "focus.ring" &&
         ring.container.border_width == 2);
  // The controls show #ff8000: R 255, G 128, B 0, H 30, S 100, V 100.
  const auto sliders = SentOf<app::SetSlider>(harness.Platform());
  Expect(sliders.size() == 6);
  const std::vector<int> want{255, 128, 0, 30, 100, 100};
  const std::vector<int> top{255, 255, 255, 360, 100, 100};
  for (std::size_t at = 0; at < 6; ++at) {
    Expect(sliders.at(at).value == want.at(at));
    Expect(sliders.at(at).min == 0 && sliders.at(at).max == top.at(at));
  }
  Expect(LastFor<app::SetField>(harness.Platform(), kHexField).text ==
         "#ff8000");
}

// R14's acceptance example, through the value slider.
void TestValueZeroThenHundredGivesBlackThenTheColorAgain() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto &well = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  Expect(well.SetColor(Color{255, 128, 0}).has_value());
  std::vector<std::string> heard;
  well.OnChanged([&heard](Color c) { heard.push_back(c.Hex()); });

  Expect(harness.Run({Messages(Click(1, 2)),
                      Messages(app::Slid{kColors, kSliderV, 1, 0}),
                      Messages(app::Slid{kColors, kSliderV, 2, 100})}) == 1);

  Expect(heard == (std::vector<std::string>{"#000000", "#ff8000"}));
  Expect(well.GetColor() == Color{255, 128, 0});
  // The hue and the saturation stayed through value 0.
  const auto sliders = SentOf<app::SetSlider>(harness.Platform());
  Expect(sliders.back().value == 100);
}

void TestEachControlSetsTheActiveWellsColor() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto &well = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  std::vector<std::string> heard;
  well.OnChanged([&heard](Color c) { heard.push_back(c.Hex()); });

  Expect(harness.Run(
             {Messages(Click(1, 2)),
              Messages(app::Slid{kColors, kSliderR, 1, 255}),
              Messages(app::Edited{kColors, kHexField, 1, "#00ff00"}),
              Messages(app::Edited{kColors, kHexField, 2, "nonsense"}),
              Messages(Pointer(kColors, kPalettePointer,
                               app::PointerKind::kPress,
                               app::PointerButton::kLeft, 56, 2),
                       Pointer(kColors, kPalettePointer,
                               app::PointerKind::kRelease,
                               app::PointerButton::kLeft, 56, 2)),
              Messages(Pointer(kColors, kAreaPointer, app::PointerKind::kPress,
                               app::PointerButton::kLeft, 116, 80),
                       Pointer(kColors, kAreaPointer, app::PointerKind::kPress,
                               app::PointerButton::kRight, 0, 0))}) == 1);

  // Text `Color` refuses changes nothing, and the right button's press in the
  // hue/saturation area changes nothing.
  Expect(heard.size() == 4);
  Expect(heard.at(0) == "#ff0000" && heard.at(1) == "#00ff00" &&
         heard.at(2) == "#ed1c24");
  // The area sets hue 180 and saturation 50, keeping #ed1c24's value of 93.
  Expect(heard.at(3) == "#77eded");
  Expect(well.GetColor().Hex() == heard.back());
}

void TestASecondWellTakesTheRingAndClosingLeavesNoneActive() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto &first = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  auto &second = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  ColorPicker &picker = ColorPicker::Of(harness.App());

  // The wells are nodes 2 and 4.
  Expect(harness.Run({Messages(Click(1, 2)), Messages(Click(1, 4)),
                      Messages(app::Key{kColors, 0xff1b, "", true, false})}) ==
         1);

  Expect(picker.ActiveWell() == nullptr && !picker.IsShown());
  const auto ring = LastFor<app::SetButton>(harness.Platform(), 2);
  Expect(ring.container.border == "color-well.border");
  Expect(LastFor<app::SetButton>(harness.Platform(), 4).container.border ==
         "color-well.border");
  Expect(SentOf<app::DestroyWindow>(harness.Platform()).size() == 1);
  (void)first;
  (void)second;
}

void TestADestroyedActiveWellLeavesThePickerShown() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto &well = box.Add(std::make_unique<ColorWell>(harness.App()))->get();
  auto &remove = box.Add(std::make_unique<Button>(std::string("Remove")))->get();
  Expect(well.SetColor(Color{1, 2, 3}).has_value());
  ColorPicker &picker = ColorPicker::Of(harness.App());
  bool shown_after = false;
  bool none_active = false;
  remove.OnClicked([&]() {
    Expect(box.Remove(well) != nullptr);
    shown_after = picker.IsShown();
    none_active = picker.ActiveWell() == nullptr;
  });

  // The well is node 2, its inner box 3, the button 4.
  Expect(harness.Run({Messages(Click(1, 2)), Messages(Click(1, 4)),
                      Messages(app::Slid{kColors, kSliderR, 1, 9})}) == 1);

  Expect(shown_after && none_active);
  // It goes on showing its color, which an edit changes without a well.
  Expect(picker.IsShown());
  const auto sliders = SentOf<app::SetSlider>(harness.Platform());
  Expect(sliders.size() >= 6);
  Expect(picker.ActiveWell() == nullptr);
}

void TestAPaletteHoldsItsSwatchesAndPicksWithTheButton() {
  Harness harness;
  Palette &palette = ContentOf<Palette>(harness);
  std::vector<std::pair<std::size_t, PointerButton>> picked;
  palette.OnPicked([&picked](std::size_t index, PointerButton button) {
    picked.emplace_back(index, button);
  });

  // The palette is node 1, its swatches 2 to 21 and its pointer area 22.
  Expect(harness.Run({Messages(
             Pointer(1, 22, app::PointerKind::kPress, app::PointerButton::kLeft,
                     3, 3),
             Pointer(1, 22, app::PointerKind::kRelease,
                     app::PointerButton::kLeft, 3, 3),
             Pointer(1, 22, app::PointerKind::kPress,
                     app::PointerButton::kRight, 18 * 9 + 2, 18 + 2),
             Pointer(1, 22, app::PointerKind::kRelease,
                     app::PointerButton::kRight, 18 * 9 + 2, 18 + 2),
             // From one swatch to another, and into a gap: not clicks.
             Pointer(1, 22, app::PointerKind::kPress,
                     app::PointerButton::kLeft, 3, 3),
             Pointer(1, 22, app::PointerKind::kRelease,
                     app::PointerButton::kLeft, 21, 3),
             Pointer(1, 22, app::PointerKind::kPress,
                     app::PointerButton::kLeft, 17, 3),
             Pointer(1, 22, app::PointerKind::kRelease,
                     app::PointerButton::kLeft, 17, 3))}) == 1);

  Expect(picked.size() == 2);
  Expect(picked.at(0) == std::make_pair(std::size_t{0}, PointerButton::kLeft));
  Expect(picked.at(1) ==
         std::make_pair(std::size_t{19}, PointerButton::kRight));
  const auto swatch = LastFor<app::SetBox>(harness.Platform(), 3);
  Expect(swatch.item.role == "swatch" && swatch.item.label == "#7f7f7f");
  Expect(swatch.item.width == 16 && swatch.item.height == 16);
  Expect(swatch.container.fill == "#7f7f7f" &&
         swatch.container.border == "swatch.border" &&
         swatch.container.border_width == 1);
  Expect(swatch.item.x == 18 && swatch.item.y == 0);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).item.width == 10 * 16 + 18);
  Expect(LastFor<app::SetRegion>(harness.Platform(), 22).track);
}

void TestAPaletteTakesOneToTwoHundredFiftySixColorsInOneToThirtyTwoColumns() {
  Harness harness;
  Palette &palette = ContentOf<Palette>(harness);
  const std::vector<Color> three(3, Color{1, 2, 3});
  Expect(palette.SetColors(three, 2).has_value());
  Expect(Is(palette.SetColors({}, 2), Error::kOutOfRange));
  Expect(Is(palette.SetColors(std::vector<Color>(257), 2), Error::kOutOfRange));
  Expect(Is(palette.SetColors(three, 0), Error::kOutOfRange));
  Expect(Is(palette.SetColors(three, 33), Error::kOutOfRange));
  Expect(Palette::DefaultColors().size() == 20);
  Expect(Palette::DefaultColors()[0] == Color{0, 0, 0});
  Expect(Palette::DefaultColors()[19] == Color::Parse("#c8bfe7").value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAColorWellIsAButtonHoldingItsColor();
  TestAClickMakesTheWellActiveAndShowsTheColorsWindow();
  TestValueZeroThenHundredGivesBlackThenTheColorAgain();
  TestEachControlSetsTheActiveWellsColor();
  TestASecondWellTakesTheRingAndClosingLeavesNoneActive();
  TestADestroyedActiveWellLeavesThePickerShown();
  TestAPaletteHoldsItsSwatchesAndPicksWithTheButton();
  TestAPaletteTakesOneToTwoHundredFiftySixColorsInOneToThirtyTwoColumns();
  return check_status();
}
