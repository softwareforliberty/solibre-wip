// Where gui-check's lines go: its standard output and its standard error.
#ifndef SOLIBRE_GUI_CHECK_SYS_OUTPUT_H_
#define SOLIBRE_GUI_CHECK_SYS_OUTPUT_H_

#include <string_view>

namespace solibre::gui_check {

/// Writes `line` and a newline to standard output, and flushes it, so the
/// lines of a run come in the order they were made.
void PrintLine(std::string_view line);

/// Writes `line` and a newline to standard error.
void PrintError(std::string_view line);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_OUTPUT_H_
