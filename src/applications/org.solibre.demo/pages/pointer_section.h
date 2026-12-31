// The Icons & images page's `Pointer area` section (canvas-slider R28): a
// pointer area over a picture in a view that zooms it.
#ifndef SOLIBRE_DEMO_PAGES_POINTER_SECTION_H_
#define SOLIBRE_DEMO_PAGES_POINTER_SECTION_H_

#include <solibre/toolkit/column.h>

#include "demo_result.h"
#include "pages/page_host.h"

namespace solibre::demo {

/// Adds to `section` the pointer area over a white picture of four image
/// pieces in a two-way view, and the caption that says each event.
[[nodiscard]] Result<void> AddPointerArea(const PageHost &host,
                                          toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_POINTER_SECTION_H_
