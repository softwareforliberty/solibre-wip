// The demo's Icons & images page (toolkit-showcase R29, Demo window): the app
// icon, the icon tile, the images and the pointer area.
#ifndef SOLIBRE_DEMO_PAGES_ICONS_PAGE_H_
#define SOLIBRE_DEMO_PAGES_ICONS_PAGE_H_

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Icons & images page: App icon, Icon tile, Image and Pointer area, each
/// a section.
[[nodiscard]] Result<BuiltPage> BuildIconsPage(const PageSpec &spec,
                                               PageHost &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_ICONS_PAGE_H_
