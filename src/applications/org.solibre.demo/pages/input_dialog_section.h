// The Windows & dialogs page's `Input dialog` section (basic-widgets R41): two
// buttons that ask for a line of text, and what each was answered.
#ifndef SOLIBRE_DEMO_PAGES_INPUT_DIALOG_SECTION_H_
#define SOLIBRE_DEMO_PAGES_INPUT_DIALOG_SECTION_H_

#include <memory>

#include <solibre/toolkit/column.h>

#include "demo_result.h"
#include "pages/page_host.h"

namespace solibre::demo {

/// Adds to `section` `Show Input Dialog`, which asks for a name, and `Show
/// Checked Input Dialog`, which asks for a number, each with the caption that
/// says its answer. A button raises its dialog while it is open.
[[nodiscard]] Result<void> AddInputDialogs(
    const std::shared_ptr<PageHost> &host, toolkit::Column &section);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_INPUT_DIALOG_SECTION_H_
