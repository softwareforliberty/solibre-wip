// The demo's Controls page (toolkit-showcase R29, R32, R48, Demo window): the
// buttons, the choices, the sliders, the pop-up menu, the progress bars, the
// number fields and the tooltip.
#ifndef SOLIBRE_DEMO_PAGES_CONTROLS_PAGE_H_
#define SOLIBRE_DEMO_PAGES_CONTROLS_PAGE_H_

#include <memory>

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

/// The Controls page: Button, Switch, Checkbox, Radio group, Select, Slider,
/// Pop-up menu, Progress bar, Number field and Tooltip, each a section. `host`
/// is kept by the callbacks the page sets.
[[nodiscard]] Result<BuiltPage> BuildControlsPage(
    const PageSpec &spec, const std::shared_ptr<PageHost> &host);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_CONTROLS_PAGE_H_
