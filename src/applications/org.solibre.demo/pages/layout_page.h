// The demo's Layout page (toolkit-showcase R29, Demo window): the rows, the
// columns, the box, the separator, the card layout, the gap, the align, the
// grow and shrink, the group box and the collapsible section.
#ifndef SOLIBRE_DEMO_PAGES_LAYOUT_PAGE_H_
#define SOLIBRE_DEMO_PAGES_LAYOUT_PAGE_H_

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Layout page: Row, Column, Box, Separator, Card layout, Gap, Align, Grow
/// and shrink, Group box and Collapsible section, each a section.
[[nodiscard]] Result<BuiltPage> BuildLayoutPage(const PageSpec &spec,
                                                PageHost &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_LAYOUT_PAGE_H_
