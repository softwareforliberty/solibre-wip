// The demo's Text page (toolkit-showcase R29, Demo window): the label, the
// link and the fields.
#ifndef SOLIBRE_DEMO_PAGES_TEXT_PAGE_H_
#define SOLIBRE_DEMO_PAGES_TEXT_PAGE_H_

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Text page: Label, Link, Text field, Digits field, Search field and
/// Text area, each a section.
[[nodiscard]] Result<BuiltPage> BuildTextPage(PageHost &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_TEXT_PAGE_H_
