// Covers: file-tracking R40, R47; toolkit-parts R51
//
// The Typing steps of an undo stack over the model of a field or area: a
// step for each edit, the keys of one run joining by their times, a break
// ending the run, a refusal dropping what came after it, and the memory the
// records are held in.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-start (each case sets up the same rig, as the cases of one
// table would)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::detail::TextModel;
using solibre::toolkit::detail::TypingSteps;
using solibre::undo::UndoStack;

/// A model that writes down what it was asked.
class FakeModel final : public TextModel {
 public:
  void Apply(const FieldKey &field, const TextChange &change,
             bool reverse) override {
    asked.push_back(std::string(reverse ? "reverse " : "apply ") +
                    std::to_string(field.node) + " " +
                    std::to_string(change.start) + " [" +
                    std::string(change.removed) + "] [" +
                    std::string(change.inserted) + "]");
  }
  [[nodiscard]] std::string Last() const {
    return asked.empty() ? std::string() : asked.back();
  }
  std::vector<std::string> asked;
};

constexpr FieldKey kField{.window = 1, .node = 3};
constexpr FieldKey kOther{.window = 1, .node = 4};

/// Typing `typed` where the caret is at `at`.
TextChange Typed(std::size_t at, std::string_view typed) {
  return {.start = at,
          .removed = {},
          .inserted = typed,
          .caret_before = at,
          .anchor_before = at,
          .caret_after = at + typed.size(),
          .anchor_after = at + typed.size()};
}

void TestAnEditIsATypingStepWhoseUndoReversesItOnTheModel() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "ab"), 1, 100));
  Expect(stack.CanUndo() && stack.UndoName() == "Typing");
  Expect(stack.Undo().has_value());
  Expect(model.asked == std::vector<std::string>{"reverse 3 0 [] [ab]"});
  Expect(stack.CanRedo() && stack.RedoName() == "Typing");
  Expect(stack.Redo().has_value());
  Expect(model.Last() == "apply 3 0 [] [ab]" && stack.CanUndo());
}

void TestKeysWithinASecondJoinOneStepAndALaterKeyStartsAnother() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 600));
  Expect(typing.OnEdit(kField, Typed(2, "c"), 3, 1500));
  Expect(typing.OnEdit(kField, Typed(3, "d"), 4, 2600));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 3 [] [d]");
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [abc]");
  Expect(!stack.CanUndo());
}

// Covers: file-tracking R40, R47: a run ends only where growing it would take
// the stack past its byte limit; the key past it is a step of its own.
void TestARunEndsWhereGrowingItWouldPassTheStacksByteLimit() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  stack.SetByteLimit(stack.HeldBytes() + 100);
  // One more byte fits, and joins the run.
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  // Five hundred more would pass the limit: a step of its own.
  const std::string more(500, 'c');
  Expect(typing.OnEdit(kField, Typed(2, more), 3, 300));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 2 [] [" + more + "]");
}

// Covers: file-tracking R40: a key that fits within the limit joins the run.
void TestAKeyThatFitsWithinTheByteLimitJoinsTheRun() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  stack.SetByteLimit(stack.HeldBytes() + 100);
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [ab]");
  Expect(!stack.CanUndo());
}

// Covers: file-tracking R40, R47: the test asks for the room the text really
// takes, which doubles, not for the keystroke's bytes.
void TestARunEndsWhereItsTextWouldDoubleItsRoomPastTheLimit() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(typing.OnEdit(kField, Typed(2, "c"), 3, 300));
  Expect(typing.OnEdit(kField, Typed(3, "d"), 4, 400));
  // The text holds four bytes in room for four; one more takes four more.
  stack.SetByteLimit(stack.HeldBytes() + 3);
  Expect(typing.OnEdit(kField, Typed(4, "e"), 5, 500));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 4 [] [e]");
}

// Covers: file-tracking R40: with no byte limit a run never ends for size.
void TestARunWithNoByteLimitNeverEndsForItsSize() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  const std::string more(5000, 'c');
  Expect(typing.OnEdit(kField, Typed(1, more), 2, 200));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [a" + more + "]");
}

void TestAJoinMakesTheStackNotCleanAtItsMark() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(stack.SetClean().has_value() && stack.IsClean());
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(!stack.IsClean());
}

void TestABreakEndsTheRunOfEveryField() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(kOther, Typed(0, "x"), 1, 100));
  typing.BreakAll();
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(typing.OnEdit(kOther, Typed(1, "y"), 2, 200));
  Expect(stack.Undo().has_value() && stack.Undo().has_value());
  Expect(stack.Undo().has_value() && stack.Undo().has_value());
  Expect(!stack.CanUndo());
  Expect(model.asked.size() == 4);
}

void TestTwoFieldsHaveRunsOfTheirOwn() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(kOther, Typed(0, "x"), 1, 150));
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 4 0 [] [x]");
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [ab]");
}

void TestForgettingAFieldDropsItsStepsAndStartsItsRunsAnew() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  typing.Forget(kField);
  Expect(!stack.CanUndo());
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 1 [] [b]");
}

void TestDroppedRemovesTheStepsMadeAfterTheRefusedSerial() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  typing.BreakAll();
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  typing.BreakAll();
  Expect(typing.OnEdit(kField, Typed(2, "c"), 3, 300));
  typing.Dropped(kField, 1);
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [a]");
  Expect(!stack.CanUndo());
  // The next typing is a step of its own.
  Expect(typing.OnEdit(kField, Typed(1, "d"), 2, 400));
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 1 [] [d]");
}

void TestDroppedAlsoDropsAnOpenStepAJoinedEditOfWhichWasRefused() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  typing.Dropped(kField, 1);
  Expect(!stack.CanUndo());
}

void TestAnEditTheStackCannotHoldDropsTheFieldsOlderStepsAndTheMark() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  typing.BreakAll();
  Expect(stack.SetClean().has_value() && stack.IsClean());
  memory.FailFrom(0);
  Expect(!typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  memory.FailFrom(-1);
  Expect(typing.Unheld() == 1);
  Expect(!stack.CanUndo() && !stack.IsClean());
}

void TestAJoinTheMemoryCannotHoldDropsTheFieldsStepsAndTheMark() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  memory.FailFrom(0);
  Expect(!typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  memory.FailFrom(-1);
  Expect(typing.Unheld() == 1 && !stack.CanUndo());
}

// Every allocation of an edit's path failing in turn leaves no leak (R47).
void TestEveryAllocationFailingInTurnLeavesNoLeak() {
  bool unheld_somewhere = false;
  for (std::int64_t at = 0; at < 20; ++at) {
    FailingMemory memory(at);
    {
      FakeModel model;
      UndoStack stack(memory);
      TypingSteps typing(stack, model);
      static_cast<void>(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
      static_cast<void>(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
      typing.BreakAll();
      static_cast<void>(typing.OnEdit(kOther, Typed(0, "x"), 1, 300));
      const auto undone = stack.Undo();
      const auto redone = stack.Redo();
      static_cast<void>(undone);
      static_cast<void>(redone);
      typing.Dropped(kField, 0);
      typing.Forget(kOther);
      unheld_somewhere = unheld_somewhere || typing.Unheld() > 0;
    }
    Expect(memory.live() == 0, "leak at " + std::to_string(at));
  }
  Expect(unheld_somewhere);
}

// The records are in the stack's memory: the Typing steps go first, with or
// without the stand-ins' reset, and the stack frees what is left.
void TestTheTypingStepsGoBeforeTheStackWithOrWithoutAReset() {
  for (const bool reset_first : {false, true}) {
    FailingMemory memory;
    FakeModel model;
    auto stack = std::make_unique<UndoStack>(memory);
    auto typing = std::make_unique<TypingSteps>(*stack, model);
    Expect(typing->OnEdit(kField, Typed(0, "a"), 1, 100));
    typing->BreakAll();
    Expect(typing->OnEdit(kField, Typed(1, "b"), 2, 200));
    Expect(stack->Undo().has_value());
    if (reset_first) {
      stack->StandIns().Reset();
    }
    typing.reset();
    stack.reset();
    Expect(memory.live() == 0);
  }
}

// jscpd:ignore-end

// An app step between two Typing steps keeps the order they came in.
void TestATypingStepAndAnAppStepKeepTheOrderTheyCameIn() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  int undone = 0;
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(stack
             .Register("Set",
                       [&undone] {
                         ++undone;
                         return solibre::undo::UndoResult::kChanged;
                       })
             .has_value());
  Expect(typing.OnEdit(kField, Typed(1, "b"), 2, 200));
  stack.EndTurn();
  Expect(stack.Undo().has_value() && model.Last() == "reverse 3 1 [] [b]");
  Expect(stack.Undo().has_value() && undone == 1);
  Expect(stack.Undo().has_value() && model.Last() == "reverse 3 0 [] [a]");
  Expect(!stack.CanUndo());
}

// Fields of one node id in two windows are two fields, and a window's going
// drops the steps of its fields only.
void TestForgettingAWindowDropsItsFieldsStepsOnly() {
  FailingMemory memory;
  FakeModel model;
  UndoStack stack(memory);
  TypingSteps typing(stack, model);
  const FieldKey elsewhere{.window = 2, .node = 3};
  Expect(typing.OnEdit(kField, Typed(0, "a"), 1, 100));
  Expect(typing.OnEdit(elsewhere, Typed(0, "x"), 1, 100));
  typing.ForgetWindow(1);
  Expect(stack.Undo().has_value());
  Expect(model.Last() == "reverse 3 0 [] [x]");
  Expect(!stack.CanUndo());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAnEditIsATypingStepWhoseUndoReversesItOnTheModel();
  TestKeysWithinASecondJoinOneStepAndALaterKeyStartsAnother();
  TestARunEndsWhereGrowingItWouldPassTheStacksByteLimit();
  TestAKeyThatFitsWithinTheByteLimitJoinsTheRun();
  TestARunEndsWhereItsTextWouldDoubleItsRoomPastTheLimit();
  TestARunWithNoByteLimitNeverEndsForItsSize();
  TestAJoinMakesTheStackNotCleanAtItsMark();
  TestABreakEndsTheRunOfEveryField();
  TestTwoFieldsHaveRunsOfTheirOwn();
  TestForgettingAFieldDropsItsStepsAndStartsItsRunsAnew();
  TestDroppedRemovesTheStepsMadeAfterTheRefusedSerial();
  TestDroppedAlsoDropsAnOpenStepAJoinedEditOfWhichWasRefused();
  TestAnEditTheStackCannotHoldDropsTheFieldsOlderStepsAndTheMark();
  TestAJoinTheMemoryCannotHoldDropsTheFieldsStepsAndTheMark();
  TestEveryAllocationFailingInTurnLeavesNoLeak();
  TestTheTypingStepsGoBeforeTheStackWithOrWithoutAReset();
  TestATypingStepAndAnAppStepKeepTheOrderTheyCameIn();
  TestForgettingAWindowDropsItsFieldsStepsOnly();
  return check_status();
}
