// The click a worker reports on a widget's region, as a test hands it to the
// app.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_REGION_CLICK_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_REGION_CLICK_H_

#include <cstdint>

#include "protocol/app.h"

namespace solibre::toolkit::testing {

/// One click on the region `clicked` of the window `on`.
inline display::protocol::app::Region RegionClicked(std::uint32_t on,
                                                    std::uint32_t clicked) {
  return {.window = on,
          .region = clicked,
          .kind = display::protocol::app::RegionKind::kClicked,
          .count = 1};
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_REGION_CLICK_H_
