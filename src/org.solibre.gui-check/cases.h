// The twelve cases of `gui-check` with no arguments (R31).
#ifndef SOLIBRE_GUI_CHECK_CASES_H_
#define SOLIBRE_GUI_CHECK_CASES_H_

namespace solibre::gui_check {

/// Runs every case in order, printing a line for each; gives the exit
/// status.
[[nodiscard]] int RunAllCases();

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CASES_H_
