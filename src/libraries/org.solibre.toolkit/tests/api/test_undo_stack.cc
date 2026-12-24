// Covers: toolkit-parts R51, Q4, app-framework R6
//
// A stack the toolkit used, destroyed with Typing steps held: the steps are
// destroyed unrun and nothing is left for the sanitizers. (The rest of the
// stack's cases moved to the undo library's tests.)
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/core_access.h"
#include "core/typing_steps.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"

// The numbers are ids of the case's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::protocol::app::UndoChange;
using solibre::testing::Expect;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::undo::UndoStack;

// Covers: toolkit-parts R51, Q4: a stack destroyed with Typing steps held,
// pending in the turn and joined in an earlier one, runs none of them and
// leaves nothing for the sanitizers.
void TestAStackWithTypingStepsHeldIsDestroyedWithoutRunningThem() {
  Harness harness;
  const FieldKey field{1, 3};
  auto &window = harness.MakeWindow();
  auto joined = std::make_unique<UndoStack>();
  window.SetUndoStack(*joined);
  CoreAccess::EventsOf(harness.App(), *joined)
      ->TextStep(field, UndoChange::kAdded, 1);
  InTurns(harness, {[&] {
                      // Held in a turn already ended, and one still pending.
                      Expect(joined->CanUndo());
                      CoreAccess::EventsOf(harness.App(), *joined)
                          ->TextStep(field, UndoChange::kAdded, 2);
                      // A window lets go of its stack when it closes, before
                      // the stack goes.
                      window.Close();
                      joined.reset();
                    },
                    [] {}});
  Expect(joined == nullptr);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAStackWithTypingStepsHeldIsDestroyedWithoutRunningThem();
  return check_status();
}
