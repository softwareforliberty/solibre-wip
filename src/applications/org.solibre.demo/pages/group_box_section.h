// The Layout page's `Group box` section (basic-widgets R41, R43): a group of
// controls under a title, and a disabled one.
#ifndef SOLIBRE_DEMO_PAGES_GROUP_BOX_SECTION_H_
#define SOLIBRE_DEMO_PAGES_GROUP_BOX_SECTION_H_

#include <solibre/toolkit/column.h>

#include "demo_result.h"

namespace solibre::demo {

/// Adds to `section` the `Shipping` group box and the disabled `Billing` one.
[[nodiscard]] Result<void> AddGroupBoxes(toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_GROUP_BOX_SECTION_H_
