// The demo's Collections page (toolkit-showcase R29, Demo window): the list,
// the grid and a scroll view.
#ifndef SOLIBRE_DEMO_PAGES_COLLECTIONS_PAGE_H_
#define SOLIBRE_DEMO_PAGES_COLLECTIONS_PAGE_H_

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Collections page: List, Grid and Scroll view, each a section.
[[nodiscard]] Result<BuiltPage> BuildCollectionsPage(const PageSpec &spec,
                                                     PageHost &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_COLLECTIONS_PAGE_H_
