#include "cases.h"

#include <span>

#include "core/runner.h"
#include "sys/output.h"

namespace solibre::gui_check {

int RunAllCases() {
  // The cases join the table one entry at a time.
  const std::span<const Case> cases;
  return RunCases(cases, PrintLine);
}

}  // namespace solibre::gui_check
