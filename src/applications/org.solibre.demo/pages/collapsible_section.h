// The Layout page's `Collapsible section` section (basic-widgets R41, R43): a
// section that is expanded and one that is collapsed, and what the first says.
#ifndef SOLIBRE_DEMO_PAGES_COLLAPSIBLE_SECTION_H_
#define SOLIBRE_DEMO_PAGES_COLLAPSIBLE_SECTION_H_

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>

#include "demo_result.h"

namespace solibre::demo {

/// Adds to `section` `Details`, expanded, `More options`, collapsed, and the
/// caption that says whether `Details` is expanded. The sections are read for
/// `application`, which must outlive them.
[[nodiscard]] Result<void> AddCollapsibleSections(
    toolkit::Application &application, toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_COLLAPSIBLE_SECTION_H_
