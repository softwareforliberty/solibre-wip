// Runs functions in the turns of an undo stack, for the tests of what an app
// does across turns (app-framework R4): the stack knows no event loop, so a
// test is its own owner and ends each turn.
#ifndef TESTS_ORG_SOLIBRE_UNDO_SUPPORT_TURNS_H_
#define TESTS_ORG_SOLIBRE_UNDO_SUPPORT_TURNS_H_

#include <functional>
#include <vector>

#include <solibre/undo/undo_stack.h>

namespace solibre::undo::testing {

/// Runs each function in a turn of its own, in order, and ends the turn of
/// `stack` after each.
inline void InTurns(UndoStack &stack,
                    const std::vector<std::function<void()>> &steps) {
  for (const std::function<void()> &step : steps) {
    step();
    stack.EndTurn();
  }
}

}  // namespace solibre::undo::testing

#endif  // TESTS_ORG_SOLIBRE_UNDO_SUPPORT_TURNS_H_
