// A slider as the content of a harness's window, which the tests of `Slider`
// start from.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_SLIDER_CONTENT_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_SLIDER_CONTENT_H_

#include <cstdint>
#include <utility>

#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/slider.h"

namespace solibre::toolkit::testing {

/// A slider of 0 to 100 at `value` as the content of the harness's window,
/// node 1.
inline Slider &MakeSlider(Harness &harness, double value,
                          Orientation orientation = Orientation::kHorizontal) {
  constexpr double kMaximum = 100;
  auto made = Slider::Make(0, kMaximum, value, orientation);
  solibre::testing::Expect(made.has_value());
  auto content = harness.MakeWindow().SetContent(std::move(*made));
  solibre::testing::Expect(content.has_value());
  return content->get();
}

/// The last record sent for the box `node`.
inline display::protocol::app::SetBox BoxOf(Harness &harness,
                                            std::uint32_t node) {
  return LastFor<display::protocol::app::SetBox>(harness.Platform(), node);
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_SLIDER_CONTENT_H_
