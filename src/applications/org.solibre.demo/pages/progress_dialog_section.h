// The Windows & dialogs page's `Progress dialog` section (basic-widgets R41):
// pretend work that a closeable dialog and a locked one show.
#ifndef SOLIBRE_DEMO_PAGES_PROGRESS_DIALOG_SECTION_H_
#define SOLIBRE_DEMO_PAGES_PROGRESS_DIALOG_SECTION_H_

#include <memory>

#include <solibre/toolkit/column.h>

#include "demo_result.h"
#include "pages/page_host.h"

namespace solibre::demo {

/// Adds to `section` `Show Closeable Progress Dialog`, whose work of 10 seconds
/// goes on while its dialog is closed and can be canceled, and `Show Locked
/// Progress Dialog`, whose work of 5 seconds neither, each with the caption
/// that says how far its work has come. The closing of the demo's window ends
/// both.
[[nodiscard]] Result<void> AddProgressDialogs(
    const std::shared_ptr<PageHost> &host, toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_PROGRESS_DIALOG_SECTION_H_
