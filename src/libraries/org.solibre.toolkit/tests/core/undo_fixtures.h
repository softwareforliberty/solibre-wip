// What the undo steps' tests share: an app with a value, and a change that
// registers its reversal before it changes the value (R49).
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_CORE_UNDO_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_CORE_UNDO_FIXTURES_H_

#include <string>
#include <vector>

#include "core/undo_steps.h"

namespace solibre::toolkit::detail::testing {

/// An app: a value, and a change that registers its reversal first.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Doc {
  explicit Doc(UndoSteps *stack) : steps(stack) {}
  UndoSteps *steps;
  int value = 0;
  std::vector<std::string> log;

  /// Sets the value back, and registers the redo of the same size.
  struct Restore {
    Doc *doc;
    int to;
    UndoOutcome operator()() const {
      const int now = doc->value;
      doc->value = to;
      doc->log.push_back("restore " + std::to_string(to));
      const auto redo = doc->steps->Register("Set", Restore{doc, now});
      static_cast<void>(redo);
      return UndoOutcome::kChanged;
    }
  };

  bool Set(int to, StepOptions options = {}) {
    if (!steps->Register("Set", Restore{this, value}, options)) {
      return false;
    }
    value = to;
    return true;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::detail::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_CORE_UNDO_FIXTURES_H_
