// The Controls page's `Number field` section (basic-widgets R41, R43): a whole
// number, a decimal one, one at its limit and a disabled one.
#ifndef SOLIBRE_DEMO_PAGES_NUMBER_FIELD_SECTION_H_
#define SOLIBRE_DEMO_PAGES_NUMBER_FIELD_SECTION_H_

#include <solibre/toolkit/column.h>

#include "demo_result.h"

namespace solibre::demo {

/// Adds to `section` the four number fields, and the caption that says the
/// first one's value.
[[nodiscard]] Result<void> AddNumberFields(toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_NUMBER_FIELD_SECTION_H_
