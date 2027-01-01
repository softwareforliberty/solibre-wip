// The Controls page's `Progress bar` section (basic-widgets R41 to R43): a
// bar that runs, bars at set values, with and without their percentage, and
// one that two buttons move.
#ifndef SOLIBRE_DEMO_PAGES_PROGRESS_SECTION_H_
#define SOLIBRE_DEMO_PAGES_PROGRESS_SECTION_H_

#include <solibre/toolkit/column.h>

#include "demo_result.h"

namespace solibre::demo {

/// Adds to `section` the progress bars, the running one first, and the `Less`
/// and `More` buttons of the last.
[[nodiscard]] Result<void> AddProgressBars(toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_PROGRESS_SECTION_H_
