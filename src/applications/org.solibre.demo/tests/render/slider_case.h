// The `slider` reference case (canvas-slider R30): the toolkit's own `Slider`
// widgets, horizontal and vertical at the minimum, middle and maximum, and one
// each hovered, pressed, focused and disabled, drawn by the worker.
#ifndef SOLIBRE_DEMO_TESTS_RENDER_SLIDER_CASE_H_
#define SOLIBRE_DEMO_TESTS_RENDER_SLIDER_CASE_H_

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "api/core_access.h"
#include "drawing/theme.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"

// The numbers are places in units and a slider's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo::testing {

// Adds a slider of 0 to 100 at `value` to `board` at (`x`, `y`).
inline toolkit::Slider &AddSlider(
    toolkit::Box &board, double value, int x, int y,
    toolkit::Orientation orientation = toolkit::Orientation::kHorizontal) {
  auto made = toolkit::Slider::Make(0, 100, value, orientation);
  solibre::testing::Expect(made.has_value());
  auto added = board.Add(std::move(*made));
  solibre::testing::Expect(added.has_value());
  solibre::testing::Expect(added->get().SetPosition(x, y).has_value());
  return added->get();
}

// The case in `variant` at `scale`: down the left, horizontal sliders at 0, 50
// and 100, then at 40 hovered, pressed, focused and disabled; to their right,
// vertical ones at 0, 50 and 100.
inline display::testing::Image SliderImage(display::Variant variant,
                                           double scale) {
  toolkit::testing::Joined joined(
      toolkit::testing::StageOptions{.scale = scale,
                                     .desktop = false,
                                     .bundle = "",
                                     .screen_width = 1280,
                                     .screen_height = 720});
  auto window =
      joined.application.CreateWindow("slider", {.width = 296, .height = 240});
  solibre::testing::Expect(window.has_value());
  auto content = window->get().SetContent(std::make_unique<toolkit::Box>());
  solibre::testing::Expect(content.has_value());
  toolkit::Box &board = content->get();
  AddSlider(board, 0, 16, 16);
  AddSlider(board, 50, 16, 48);
  AddSlider(board, 100, 16, 80);
  const std::uint32_t hovered =
      toolkit::detail::CoreAccess::StateOf(AddSlider(board, 40, 16, 112)).Id();
  const std::uint32_t pressed =
      toolkit::detail::CoreAccess::StateOf(AddSlider(board, 40, 16, 144)).Id();
  const std::uint32_t focused =
      toolkit::detail::CoreAccess::StateOf(AddSlider(board, 40, 16, 176)).Id();
  solibre::testing::Expect(
      AddSlider(board, 40, 16, 208).SetEnabled(false).has_value());
  const std::array<std::pair<double, int>, 3> upright = {
      std::pair{0.0, 192}, std::pair{50.0, 224}, std::pair{100.0, 256}};
  for (const auto &[value, x] : upright) {
    AddSlider(board, value, x, 16, toolkit::Orientation::kVertical);
  }
  solibre::testing::Expect(joined.Run() == 1);
  solibre::testing::Expect(joined.loop->Rejected().empty());
  const display::StatesOf states = [hovered, pressed,
                                    focused](std::uint32_t node) {
    return display::ControlStates{.disabled = false,
                                  .pressed = node == pressed,
                                  .hover = node == hovered || node == pressed,
                                  .focus = node == focused};
  };
  return joined.stage.Drawn(joined.loop->Mirror().Committed(1)->tree,
                            {.width = 296, .height = 240}, variant, &states);
}

// Covers: canvas-slider R30
inline void TestTheSliderCaseMatchesItsReferences() {
  using display::Variant;
  using display::testing::MatchesReference;
  solibre::testing::Expect(
      MatchesReference("slider", SliderImage(Variant::kLight, 1)));
  solibre::testing::Expect(
      MatchesReference("slider-dark", SliderImage(Variant::kDark, 1)));
  solibre::testing::Expect(
      MatchesReference("slider-2", SliderImage(Variant::kLight, 2)));
  solibre::testing::Expect(
      MatchesReference("slider-dark-2", SliderImage(Variant::kDark, 2)));
}

}  // namespace solibre::demo::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // SOLIBRE_DEMO_TESTS_RENDER_SLIDER_CASE_H_
