// The demo's Behavior page (toolkit-showcase R29, R30, Demo window): the
// freeze, the count that undoes, and the text that reflows.
#ifndef SOLIBRE_DEMO_PAGES_BEHAVIOR_PAGE_H_
#define SOLIBRE_DEMO_PAGES_BEHAVIOR_PAGE_H_

#include <memory>

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Behavior page: Freeze, Count and Reflow, each a section. The count's
/// steps join the window's undo stack.
[[nodiscard]] Result<BuiltPage> BuildBehaviorPage(
    const PageSpec &spec, const std::shared_ptr<PageHost> &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_BEHAVIOR_PAGE_H_
