// Runs the cases in order and prints a line for each (R31).
#ifndef SOLIBRE_GUI_CHECK_CORE_RUNNER_H_
#define SOLIBRE_GUI_CHECK_CORE_RUNNER_H_

#include <functional>
#include <span>
#include <string_view>

#include "values.h"

namespace solibre::gui_check {

/// One case: its name, and what it does.
struct Case {
  std::string_view name;
  std::function<CaseOutcome()> run;
};

/// Where the lines go.
using LineSink = std::function<void(std::string_view)>;

/// Runs each case in order, whatever the one before gave, and writes its
/// line to `sink` as soon as it ends. Gives R31's status: 0 when every case
/// passed, 1 otherwise.
[[nodiscard]] int RunCases(std::span<const Case> cases, const LineSink &sink);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_RUNNER_H_
