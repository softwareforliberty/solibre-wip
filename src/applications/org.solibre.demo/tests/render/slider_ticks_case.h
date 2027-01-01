// The `slider ticks` reference case (slider-follow-ups R23): the toolkit's own
// `Slider` widgets with tick marks, drawn by the worker once the app has heard
// their lengths.
#ifndef SOLIBRE_DEMO_TESTS_RENDER_SLIDER_TICKS_CASE_H_
#define SOLIBRE_DEMO_TESTS_RENDER_SLIDER_TICKS_CASE_H_

#include <cstdint>
#include <memory>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "api/core_access.h"
#include "drawing/theme.h"
#include "slider_case.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"

// The numbers are places in units and a slider's values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo::testing {

// Adds a slider at `value` with marks to `board`, in the place `place` of two
// columns, counted along the rows.
inline toolkit::Slider &Marked(toolkit::Box &board, int place,
                               double value = 40) {
  toolkit::Slider &slider = AddSlider(board, value, 16 + ((place % 2) * 176),
                                      16 + ((place / 2) * 56));
  solibre::testing::Expect(slider.SetTickMarks().has_value());
  return slider;
}

// The sliders that show one choice each that isn't the default, and one with a
// list, in the places from 7 on.
inline void AddTheChoices(toolkit::Box &board) {
  using solibre::testing::Expect;
  Expect(Marked(board, 7)
             .SetTickMarkSides(toolkit::TickMarkSides::kBoth)
             .has_value());
  Expect(Marked(board, 8)
             .SetTickMarkLonger(toolkit::TickMarkLonger::kMiddle)
             .has_value());
  Expect(Marked(board, 9)
             .SetTickMarkLonger(toolkit::TickMarkLonger::kNone)
             .has_value());
  int place = 10;
  for (const auto distance :
       {toolkit::TickMarkDistance::k8, toolkit::TickMarkDistance::k12,
        toolkit::TickMarkDistance::kNone}) {
    toolkit::Slider &slider = Marked(board, place++);
    Expect(slider.SetTickMarkCount(41).has_value());
    Expect(slider.SetTickMarkDistance(distance).has_value());
  }
  Expect(Marked(board, 13)
             .SetTickMarkBar(toolkit::TickMarkBar::kNotCentered)
             .has_value());
  place = 14;
  for (const bool enabled : {true, false}) {
    for (const auto color :
         {toolkit::TickMarkColor::kMedium, toolkit::TickMarkColor::kFaint}) {
      toolkit::Slider &slider = Marked(board, place++);
      Expect(slider.SetTickMarkColor(color).has_value());
      Expect(slider.SetEnabled(enabled).has_value());
    }
  }
  Expect(Marked(board, 18)
             .SetTickMarkSize(toolkit::TickMarkSize::kCompact)
             .has_value());
  Expect(Marked(board, 19)
             .SetTickMarkSize(toolkit::TickMarkSize::kAiry)
             .has_value());
  Expect(Marked(board, 20)
             .SetTickMarkThickness(toolkit::TickMarkThickness::k2)
             .has_value());
  Expect(Marked(board, 21).SetTickMarkValues({0, 10, 50, 100}).has_value());
}

// The case in `variant` at `scale`: in two columns, sliders at 0, 50 and 100,
// focused, disabled and with marks left out, then the choices; to their right,
// vertical ones at 0, 50 and 100.
inline display::testing::Image SliderTicksImage(display::Variant variant,
                                                double scale) {
  constexpr int kWide = 532;
  constexpr int kHigh = 640;
  // jscpd:ignore-start (each case's rig joins a window of its own to a worker's
  // screen)
  toolkit::testing::Joined joined(
      toolkit::testing::StageOptions{.scale = scale,
                                     .desktop = false,
                                     .bundle = "",
                                     .screen_width = 1280,
                                     .screen_height = 720});
  auto window = joined.application.CreateWindow(
      "slider ticks", {.width = kWide, .height = kHigh});
  solibre::testing::Expect(window.has_value());
  auto content = window->get().SetContent(std::make_unique<toolkit::Box>());
  solibre::testing::Expect(content.has_value());
  toolkit::Box &board = content->get();
  // jscpd:ignore-end
  toolkit::Slider &first = Marked(board, 0, 0);
  Marked(board, 1, 50);
  Marked(board, 2, 100);
  const std::uint32_t focused =
      toolkit::detail::CoreAccess::StateOf(Marked(board, 3)).Id();
  solibre::testing::Expect(Marked(board, 4).SetEnabled(false).has_value());
  solibre::testing::Expect(Marked(board, 5).SetTickMarkCount(101).has_value());
  AddTheChoices(board);
  int x = 376;
  for (const double value : {0.0, 50.0, 100.0}) {
    toolkit::Slider &upright =
        AddSlider(board, value, x, 16, toolkit::Orientation::kVertical);
    solibre::testing::Expect(upright.SetTickMarks().has_value());
    x += 48;
  }
  // A window reports no size before its second commit, so the app commits a
  // change once it is open, and then has turns to hear the sizes and send the
  // marks.
  for (const double value : {1.0, 0.0}) {
    joined.loop->Then([&joined, &first, value] {
      joined.application.Post([&first, value] {
        solibre::testing::Expect(first.SetValue(value).has_value());
      });
    });
  }
  joined.loop->Then([] {});
  joined.loop->Then([] {});
  solibre::testing::Expect(joined.Run() == 1);
  solibre::testing::Expect(joined.loop->Rejected().empty());
  const display::StatesOf states = [focused](std::uint32_t node) {
    return display::ControlStates{.disabled = false,
                                  .pressed = false,
                                  .hover = false,
                                  .focus = node == focused};
  };
  return joined.stage.Drawn(joined.loop->Mirror().Committed(1)->tree,
                            {.width = kWide, .height = kHigh}, variant,
                            &states);
}

// Covers: slider-follow-ups R15, R23
inline void TestTheSliderTicksCaseMatchesItsReferences() {
  using display::Variant;
  using display::testing::MatchesReference;
  solibre::testing::Expect(
      MatchesReference("slider-ticks", SliderTicksImage(Variant::kLight, 1)));
  solibre::testing::Expect(MatchesReference(
      "slider-ticks-dark", SliderTicksImage(Variant::kDark, 1)));
  solibre::testing::Expect(
      MatchesReference("slider-ticks-2", SliderTicksImage(Variant::kLight, 2)));
  solibre::testing::Expect(MatchesReference(
      "slider-ticks-dark-2", SliderTicksImage(Variant::kDark, 2)));
}

}  // namespace solibre::demo::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // SOLIBRE_DEMO_TESTS_RENDER_SLIDER_TICKS_CASE_H_
