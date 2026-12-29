// Covers: toolkit-parts R50, R52, Q4
//
// The ready-made Undo and Redo items and the stacks of windows and the app:
// the items' titles and state following the active stack, a pick acting on
// it, the active stack following window focus, and an error the pick gets
// dropped with the step staying.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../menu_lists.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/menu.h"
#include "solibre/toolkit/undo_items.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"

// The ids are the first windows' and items'.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::AddUndoItems;
using solibre::toolkit::Menu;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;

// The turn each item is picked in is the second; the first registers.
constexpr std::uint32_t kUndoItem = 1;
constexpr std::uint32_t kRedoItem = 2;

Menu &EditMenu(Harness &harness) {
  auto menu = harness.App().AddMenu("Edit");
  Expect(menu.has_value());
  Expect(AddUndoItems(harness.App(), menu->get()).has_value());
  return menu->get();
}

// A reversal that counts how often it ran, and registers its own opposite.
struct Counter {
  UndoStack *stack = nullptr;
  int undone = 0;
  int redone = 0;

  std::function<UndoResult()> Reversal(bool undo) {
    return [this, undo] {
      ++(undo ? undone : redone);
      [[maybe_unused]] const auto again =
          stack->Register("Count", Reversal(!undo));
      return UndoResult::kChanged;
    };
  }
};

// Builds the Edit menu and has the app's stack take one `Count` step of
// `counter` in the next turn.
void PostACountStep(Harness &harness, Counter &counter) {
  static_cast<void>(EditMenu(harness));
  counter.stack = &harness.App().UndoStack();
  harness.App().Post([&] {
    Expect(
        counter.stack->Register("Count", counter.Reversal(true)).has_value());
  });
}

// The last `set-menu` for the Edit menu: its items' titles and enabled
// states.
const auto &LastEdit(
    const std::vector<solibre::toolkit::testing::Listed<app::SetMenu>> &sets) {
  return sets.back();
}

void TestTheItemsAreDisabledWithNoStepAndTakeTheirShortcuts() {
  Harness harness;
  static_cast<void>(EditMenu(harness));
  Expect(harness.Run({Messages(), Messages()}) == 1);
  const auto sets = SentOf<app::SetMenu>(harness.Platform());
  Expect(!sets.empty());
  const auto &items = LastEdit(sets).items;
  Expect(items.size() == 2);
  Expect(items.at(0).title == "Undo" && !items.at(0).enabled);
  Expect(items.at(0).shortcut == "Super+Z");
  Expect(items.at(1).title == "Redo" && !items.at(1).enabled);
  Expect(items.at(1).shortcut == "Super+Shift+Z");
}

void TestTheItemsFollowTheAppsStacksSteps() {
  Harness harness;
  Counter counter;
  PostACountStep(harness, counter);
  Expect(harness.Run(
             {Messages(), Messages(app::Picked{kUndoItem}), Messages()}) == 1);
  const auto sets = SentOf<app::SetMenu>(harness.Platform());
  // Titled with the step's name once it joined, then after the pick the
  // other way round.
  Expect(sets.size() >= 3);
  const auto &first = sets.at(sets.size() - 2).items;
  Expect(first.at(0).title == "Undo Count" && first.at(0).enabled);
  Expect(first.at(1).title == "Redo" && !first.at(1).enabled);
  const auto &last = LastEdit(sets).items;
  Expect(last.at(0).title == "Undo" && !last.at(0).enabled);
  Expect(last.at(1).title == "Redo Count" && last.at(1).enabled);
  Expect(counter.undone == 1);
}

void TestARedoPickRunsTheRedoStep() {
  Harness harness;
  Counter counter;
  PostACountStep(harness, counter);
  Expect(harness.Run({Messages(), Messages(app::Picked{kUndoItem}),
                      Messages(app::Picked{kRedoItem})}) == 1);
  Expect(counter.undone == 1 && counter.redone == 1);
}

void TestTheActiveStackIsTheOneOfTheWindowThatLastHadFocus() {
  Harness harness;
  static_cast<void>(EditMenu(harness));
  auto &first = harness.MakeWindow();
  auto &second = harness.MakeWindow();
  UndoStack &own = first.UndoStack();
  // A window's stack is the same one each time, and is not the app's.
  Expect(&first.UndoStack() == &own);
  Expect(&own != &harness.App().UndoStack());
  Expect(&second.UndoStack() != &own);
  Counter in_first{&own};
  Counter in_second{&second.UndoStack()};
  harness.App().Post([&] {
    Expect(own.Register("First", in_first.Reversal(true)).has_value());
    Expect(second.UndoStack()
               .Register("Second", in_second.Reversal(true))
               .has_value());
  });
  Expect(harness.Run({Messages(), Messages(app::Focus{1, true}),
                      Messages(app::Picked{kUndoItem}),
                      Messages(app::Focus{2, true}),
                      Messages(app::Picked{kUndoItem})}) == 1);
  Expect(in_first.undone == 1 && in_second.undone == 1);
}

void TestAWindowGivenAnotherStackActsOnThatStack() {
  Harness harness;
  static_cast<void>(EditMenu(harness));
  auto &window = harness.MakeWindow();
  // A stack that outlives the window using it: the app's.
  UndoStack &shared = harness.App().UndoStack();
  window.SetUndoStack(shared);
  Expect(&window.UndoStack() == &shared);
  Counter counter{&shared};
  harness.App().Post([&] {
    Expect(shared.Register("Count", counter.Reversal(true)).has_value());
  });
  Expect(harness.Run({Messages(), Messages(app::Focus{1, true}),
                      Messages(app::Picked{kUndoItem})}) == 1);
  Expect(counter.undone == 1);
}

// Covers: toolkit-parts R53, app-framework R6: a window's use of a shared
// stack ends when the window closes, so a document's stack may go once its
// window has closed, and the window then makes its own on its next use.
void TestAWindowLetsGoOfTheSharedStackItUsedWhenItCloses() {
  Harness harness;
  auto &window = harness.MakeWindow();
  {
    UndoStack shared;
    window.SetUndoStack(shared);
    Expect(&window.UndoStack() == &shared);
    window.Close();
  }
  const UndoStack &own = window.UndoStack();
  Expect(!own.CanUndo());
}

// Covers: app-framework R6: the toolkit ends the turn of a stack the app made
// and gave to a window, so two steps of one turn are one, and its `OnChanged`
// runs once, at the turn's end.
void TestTheTurnOfAGivenStackEndsOnceAtTheEventLoopsTurnsEnd() {
  // The stack outlives the window's use of it (app-framework R6).
  UndoStack stack;
  Harness harness;
  auto &window = harness.MakeWindow();
  window.SetUndoStack(stack);
  int changed = 0;
  bool joined_in_turn = true;
  stack.OnChanged([&changed] { ++changed; });
  harness.App().Post([&] {
    Expect(
        stack.Register("One", [] { return UndoResult::kChanged; }).has_value());
    Expect(
        stack.Register("Two", [] { return UndoResult::kChanged; }).has_value());
    joined_in_turn = stack.CanUndo();
  });
  Expect(harness.Run({Messages()}) == 1);
  Expect(!joined_in_turn);
  Expect(stack.CanUndo() && stack.UndoName() == "One");
  Expect(changed == 1);
  Expect(stack.Undo().has_value());
  Expect(!stack.CanUndo());
}

// Covers: app-framework R6: a handler that closes the focused window at the
// turn's end frees the link of its stack, which the turn then does not read.
void TestAHandlerThatClosesTheFocusedWindowEndsTheTurnSafely() {
  UndoStack stack;
  Harness harness;
  static_cast<void>(EditMenu(harness));
  auto &window = harness.MakeWindow();
  window.SetUndoStack(stack);
  Counter counter{&stack};
  stack.OnChanged([&] {
    if (stack.CanRedo()) {
      window.Close();
    }
  });
  harness.App().Post([&] {
    Expect(stack.Register("Count", counter.Reversal(true)).has_value());
  });
  Expect(harness.Run({Messages(), Messages(app::Focus{1, true}),
                      Messages(app::Picked{kUndoItem})}) == 1);
  Expect(counter.undone == 1 && stack.CanRedo());
}

void TestAPickThatGivesNoMemoryChangesNothingAndTheStepStays() {
  // The stack outlives the window's use of it (app-framework R6).
  FailingMemory memory;
  UndoStack stack(memory);
  Harness harness;
  static_cast<void>(EditMenu(harness));
  auto &window = harness.MakeWindow();
  window.SetUndoStack(stack);
  Counter counter{&stack};
  harness.App().Post([&] {
    Expect(stack.Register("Count", counter.Reversal(true)).has_value());
  });
  harness.App().Post([&] { memory.FailFrom(0); });
  Expect(harness.Run({Messages(), Messages(app::Focus{1, true}),
                      Messages(app::Picked{kUndoItem})}) == 1);
  Expect(counter.undone == 0 && stack.CanUndo());
  memory.FailFrom(-1);
  Expect(stack.Undo().has_value() && counter.undone == 1);
}

void TestAnItemOfNoStackStaysDisabledAndDoesNothing() {
  Harness harness;
  static_cast<void>(EditMenu(harness));
  Expect(harness.Run({Messages(), Messages(app::Picked{kUndoItem},
                                           app::Picked{kRedoItem})}) == 1);
  const auto sets = SentOf<app::SetMenu>(harness.Platform());
  Expect(!LastEdit(sets).items.at(0).enabled);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)

int main() {
  TestTheItemsAreDisabledWithNoStepAndTakeTheirShortcuts();
  TestTheItemsFollowTheAppsStacksSteps();
  TestARedoPickRunsTheRedoStep();
  TestTheActiveStackIsTheOneOfTheWindowThatLastHadFocus();
  TestAWindowGivenAnotherStackActsOnThatStack();
  TestAWindowLetsGoOfTheSharedStackItUsedWhenItCloses();
  TestTheTurnOfAGivenStackEndsOnceAtTheEventLoopsTurnsEnd();
  TestAHandlerThatClosesTheFocusedWindowEndsTheTurnSafely();
  TestAPickThatGivesNoMemoryChangesNothingAndTheStepStays();
  TestAnItemOfNoStackStaysDisabledAndDoesNothing();
  return check_status();
}
