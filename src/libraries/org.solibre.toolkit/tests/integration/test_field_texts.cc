// Covers: file-tracking R39, R40, R44
//
// The toolkit edits a plain field itself: a key or a press of the worker's
// reaches the field's model through the layout the worker's fonts make, the
// window sends the model whole, the app hears the edit and may amend it, and
// the edit goes to the Typing steps of the window's undo stack when the field
// joins it. Its layout is the worker's, over the same fake fonts.
#include <unistd.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/active_stack.h"
#include "core/field_texts.h"
#include "core/node_state.h"
#include "core/text_layouts.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "core/window_model.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "worker_fonts.h"

// The numbers are ids, keysyms, times and pixels of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::detail::ActiveStack;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::FieldTexts;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::detail::TextLayouts;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakeOwnStacks;
using solibre::toolkit::testing::FakeStack;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::WorkerMaker;
// jscpd:ignore-end

constexpr std::uint8_t kNone = 0;
constexpr std::uint8_t kSuper = 1;
constexpr std::uint32_t kLowerA = 0x61;
constexpr std::uint32_t kLowerZ = 0x7a;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kTab = 0xff09;
constexpr std::uint32_t kBackSpace = 0xff08;

// One window with a field, the text input over it, and the worker's fonts,
// which have come unless `fonts` says they have not.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  explicit Rig(bool fonts = true) {
    Expect(model.Root().Adopt(*node).has_value());
    (void)model.Flush();
    pending.Reset();
    if (fonts) {
      layouts.OnTheme("theme", 1);
      layouts.OnFont(UniqueFd(::dup(1)));
    }
  }

  [[nodiscard]] FieldKey Key() const {
    return {.window = 1, .node = node->Id()};
  }
  // The window has a stack, which the field does not join.
  void KeepOut() {
    stacks.SetStack(1, &window_stack);
    Expect(node->Edit([](Properties &p) { p.joins_undo = false; }).has_value());
  }
  // A key of `keysym` and `text` pressed at `time`.
  bool Press(std::uint32_t keysym, const std::string &text, std::uint8_t mods,
             std::uint64_t time) {
    return texts.Key(Key(),
                     app::Key{.window = 1,
                              .keysym = keysym,
                              .text = text,
                              .pressed = true,
                              .repeat = false,
                              .modifiers = mods,
                              .focus = static_cast<std::int32_t>(node->Id()),
                              .time = time});
  }
  void Text(const std::string &text) {
    Expect(node->Edit([&text](Properties &p) { p.text = text; }).has_value());
    (void)model.Flush();
  }

  // jscpd:ignore-start (a window of one node, as the dispatch's tests have)
  PendingChanges pending;
  FakeWindowEvents window_events;
  WindowModel model{1,
                    WindowSpec{.title = "Title",
                               .size = {.width = 400, .height = 300},
                               .minimum = {.width = 200, .height = 100},
                               .resizable = true},
                    &window_events, pending};
  std::map<std::uint32_t, WindowModel *> windows{{1, &model}};
  ActiveStack stacks;
  WorkerMaker maker;
  TextLayouts layouts{maker};
  // jscpd:ignore-end
  FakeNodeEvents events;
  std::unique_ptr<NodeState> node{
      MakeNode(solibre::display::scene::Kind::kField, &events)};
  FakeOwnStacks own;
  FakeStack window_stack;
  FieldTexts texts{windows, stacks, layouts, own};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestATypedKeyEditsTheModelAndTheWindowSendsItWhole() {
  Rig rig;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.node->Props().text == "a");
  Expect(rig.events.edits == std::vector<std::string>{"a"});
  const auto out = rig.model.Flush();
  Expect(out.size() == 1 && Is<app::SetFieldText>(out.at(0)));
  Expect(As<app::SetFieldText>(out.at(0)).text == "a");
  Expect(As<app::SetFieldText>(out.at(0)).caret == 1);
}

void TestTheAppsAmendmentOfAnEditReplacesTheText() {
  Rig rig;
  rig.events.amended = "A";
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.node->Props().text == "A");
  const auto out = rig.model.Flush();
  Expect(out.size() == 2 && Is<app::SetField>(out.at(0)));
  Expect(As<app::SetFieldText>(out.at(1)).text == "A");
}

void TestAMoveOnlySendsTheCaretAndTheAppHearsNoEdit() {
  Rig rig;
  rig.Text("ab");
  Expect(rig.Press(0xff51, "", kNone, 100));
  Expect(rig.events.edits.empty());
  const auto out = rig.model.Flush();
  Expect(out.size() == 1 && As<app::SetFieldText>(out.at(0)).caret == 1);
}

void TestEnterSubmitsAndAKeyTheFieldDoesNotKnowIsNotTaken() {
  Rig rig;
  Expect(rig.Press(kReturn, "\r", kNone, 100));
  Expect(rig.events.submits == 1);
  Expect(!rig.Press(kTab, "\t", kNone, 200));
  Expect(!rig.Press(kLowerA, "a", 8, 300));
  Expect(rig.events.edits.empty());
}

void TestAPressPlacesTheCaretAndTypingGoesThere() {
  Rig rig;
  rig.Text("abc");
  rig.texts.Pointer(rig.Key(),
                    app::TextPointer{.window = 1,
                                     .node = rig.node->Id(),
                                     .kind = app::TextPointerKind::kPress,
                                     .paragraph = 0,
                                     .x = 20,
                                     .y = 0,
                                     .serial = 0,
                                     .count = 1,
                                     .modifiers = kNone,
                                     .time = 100});
  Expect(rig.node->Model()->caret == 2);
  Expect(rig.Press(kLowerA, "X", kNone, 200));
  Expect(rig.node->Props().text == "abXc");
}

void TestAnEditWaitsForTheFontsAndThenGoesThrough() {
  Rig rig(false);
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.node->Props().text.empty());
  rig.layouts.OnTheme("theme", 1);
  rig.layouts.OnFont(UniqueFd(::dup(1)));
  rig.texts.LayoutReady();
  Expect(rig.node->Props().text == "a");
}

void TestAJoinedFieldsEditsGoToItsStacksStepsAndLosingFocusEndsThem() {
  Rig rig;
  FakeStack stack;
  rig.stacks.SetStack(1, &stack);
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  const std::string name = "1/" + std::to_string(rig.node->Id());
  Expect(stack.edit_steps.edits ==
         std::vector<std::string>{name + " >a 1 100"});
  rig.texts.Focus(rig.Key(), false);
  Expect(!stack.edit_steps.forgotten.empty());
}

// jscpd:ignore-start (each case types a letter in a field kept out)
// Covers: file-tracking R40
void TestAFieldThatJoinsNoStackHasStepsOnAStackOfItsOwnNotTheWindows() {
  Rig rig;
  rig.KeepOut();
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  const std::string name = "1/" + std::to_string(rig.node->Id());
  Expect(rig.window_stack.edit_steps.edits.empty());
  Expect(rig.own.stack.edit_steps.edits ==
         std::vector<std::string>{name + " >a 1 100"});
  Expect(rig.node->Props().text == "a");
}

// Covers: file-tracking R40
void TestTheOwnStackOfAFieldGoesWithItsFocusAndWithTheField() {
  Rig rig;
  rig.KeepOut();
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  const std::string name = "1/" + std::to_string(rig.node->Id());
  rig.texts.Focus(rig.Key(), false);
  Expect(rig.own.gone == std::vector<std::string>{name});
  Expect(rig.Press(kLowerA, "b", kNone, 200));
  rig.texts.Left(rig.Key());
  Expect(rig.own.gone == (std::vector<std::string>{name, name}));
}

// jscpd:ignore-end
// Covers: file-tracking R40
void TestUndoAndRedoKeysAskTheOwnStackOfAFieldThatJoinsNoStack() {
  Rig rig;
  rig.KeepOut();
  Expect(rig.Press(kLowerZ, "z", kSuper, 100));
  Expect(rig.Press(kLowerZ, "Z", kSuper | 2, 200));
  Expect(rig.window_stack.asked.empty());
  Expect(rig.own.stack.asked == (std::vector<bool>{false, true}));
}

void TestUndoAndRedoKeysAskTheWindowsStackOfAJoinedField() {
  Rig rig;
  FakeStack stack;
  rig.stacks.SetStack(1, &stack);
  Expect(rig.Press(kLowerZ, "z", kSuper, 100));
  Expect(rig.Press(kLowerZ, "Z", kSuper | 2, 200));
  Expect(stack.asked == (std::vector<bool>{false, true}));
  Expect(rig.node->Props().text.empty());
}

void TestAnUndoOfAStepChangesTheModelAndTheAppHearsIt() {
  Rig rig;
  rig.Text("ab");
  const TextChange change{.start = 2,
                          .removed = "",
                          .inserted = "c",
                          .caret_before = 2,
                          .anchor_before = 2,
                          .caret_after = 3,
                          .anchor_after = 3};
  rig.texts.Apply(rig.Key(), change, false);
  Expect(rig.node->Props().text == "abc");
  rig.texts.Apply(rig.Key(), change, true);
  Expect(rig.node->Props().text == "ab" && rig.node->Model()->caret == 2);
  Expect(rig.events.edits == (std::vector<std::string>{"abc", "ab"}));
  Expect(rig.Press(kBackSpace, "", kNone, 300));
  Expect(rig.node->Props().text == "a");
}

void TestAFieldThatLeftTakesNoKey() {
  Rig rig;
  const FieldKey gone{.window = 1, .node = rig.node->Id() + 40};
  Expect(!rig.texts.Key(gone, app::Key{.window = 1,
                                       .keysym = kLowerA,
                                       .text = "a",
                                       .pressed = true,
                                       .repeat = false,
                                       .modifiers = 0,
                                       .focus = 0,
                                       .time = 1}));
  rig.texts.Left(rig.Key());
  rig.texts.WindowGone(1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATypedKeyEditsTheModelAndTheWindowSendsItWhole();
  TestTheAppsAmendmentOfAnEditReplacesTheText();
  TestAMoveOnlySendsTheCaretAndTheAppHearsNoEdit();
  TestEnterSubmitsAndAKeyTheFieldDoesNotKnowIsNotTaken();
  TestAPressPlacesTheCaretAndTypingGoesThere();
  TestAnEditWaitsForTheFontsAndThenGoesThrough();
  TestAJoinedFieldsEditsGoToItsStacksStepsAndLosingFocusEndsThem();
  TestAFieldThatJoinsNoStackHasStepsOnAStackOfItsOwnNotTheWindows();
  TestUndoAndRedoKeysAskTheOwnStackOfAFieldThatJoinsNoStack();
  TestTheOwnStackOfAFieldGoesWithItsFocusAndWithTheField();
  TestUndoAndRedoKeysAskTheWindowsStackOfAJoinedField();
  TestAnUndoOfAStepChangesTheModelAndTheAppHearsIt();
  TestAFieldThatLeftTakesNoKey();
  return check_status();
}
