// Runs a table of cases in order and prints a line for each.
#include "runner.h"

#include <span>

#include "lines.h"
#include "values.h"

namespace solibre::gui_check {

int RunCases(std::span<const Case> cases, const LineSink &sink) {
  int status = 0;
  for (const Case &item : cases) {
    const CaseOutcome outcome = item.run();
    sink(CaseLine(item.name, outcome));
    if (!outcome) {
      status = 1;
    }
  }
  return status;
}

}  // namespace solibre::gui_check
