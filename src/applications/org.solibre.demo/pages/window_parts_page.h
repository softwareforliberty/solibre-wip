// The demo's Window parts page (toolkit-showcase R29, Demo window): the
// toolbar and status bar, the breadcrumb bar, the menu bar, the tab view and
// this window's own sidebar.
#ifndef SOLIBRE_DEMO_PAGES_WINDOW_PARTS_PAGE_H_
#define SOLIBRE_DEMO_PAGES_WINDOW_PARTS_PAGE_H_

#include <memory>

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Window parts page: Toolbar and status bar, Breadcrumb bar, Menu bar,
/// Tab view and Sidebar, each a section. The Sidebar section's controls act on
/// the stack sidebar `host` names, once it does.
[[nodiscard]] Result<BuiltPage> BuildWindowPartsPage(
    const PageSpec &spec, const std::shared_ptr<PageHost> &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_WINDOW_PARTS_PAGE_H_
