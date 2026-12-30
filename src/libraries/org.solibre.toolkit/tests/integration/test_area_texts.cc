// Covers: file-tracking R40, R44, R45
//
// The toolkit edits a text area itself: a key or a press of the worker's
// reaches the area's copy through the layout the worker's fonts make, the app
// hears the edit, and the window sends the worker `change-area-text` or
// `set-caret`. The worker's `text-viewport` sizes the layout, and its
// `area-set` frees the texts kept for a press.
// jscpd:ignore-start (the fixture of the field's tests, over an area)
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/active_stack.h"
#include "core/edits.h"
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
namespace edit = solibre::toolkit::detail::edit;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::detail::ActiveStack;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::FieldTexts;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::TextLayouts;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakeOwnStacks;
using solibre::toolkit::testing::FakeStack;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::WorkerMaker;

constexpr std::uint8_t kNone = 0;
constexpr std::uint8_t kSuper = 1;
constexpr std::uint32_t kLowerA = 0x61;
constexpr std::uint32_t kLowerZ = 0x7a;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kLeft = 0xff51;

// One window with a text area the worker knows, the text input over it, and
// the worker's fonts, which have come unless `fonts` says they have not.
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
    texts.Viewport(Key(), app::TextViewport{.window = 1,
                                            .node = node->Id(),
                                            .width = 400,
                                            .height = 100,
                                            .top_paragraph = 0,
                                            .top_y = 0,
                                            .serial = 0});
  }

  [[nodiscard]] FieldKey Key() const {
    return {.window = 1, .node = node->Id()};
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
  // A press, drag or release on the first paragraph at `x`.
  void Pointer(app::TextPointerKind kind, std::int32_t x, std::uint32_t serial,
               std::uint64_t time) {
    texts.Pointer(Key(), app::TextPointer{.window = 1,
                                          .node = node->Id(),
                                          .kind = kind,
                                          .paragraph = 0,
                                          .x = x,
                                          .y = 0,
                                          .serial = serial,
                                          .count = 1,
                                          .modifiers = kNone,
                                          .time = time});
  }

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
  FakeNodeEvents events;
  std::unique_ptr<NodeState> node{
      MakeNode(solibre::display::scene::Kind::kTextArea, &events)};
  FakeOwnStacks own;
  FieldTexts texts{windows, stacks, layouts, own};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)
// jscpd:ignore-end

void TestATypedKeyEditsTheCopyAndTheWorkerAndAppAreTold() {
  Rig rig;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.node->Area()->Body()->Size() == 1);
  Expect(rig.node->Area()->Caret() == 1);
  Expect(rig.events.area_edits.size() == 1);
  const auto out = rig.model.Flush();
  Expect(out.size() == 1);
  if (out.size() != 1) {
    return;
  }
  Expect(Is<app::ChangeAreaTextOut>(out.at(0)));
  const auto &change = As<app::ChangeAreaTextOut>(out.at(0));
  Expect(change.serial == 1 && change.after == 0 && change.text == "a");
  Expect(change.start == 0 && change.end == 0 && change.caret == 1);
}

void TestEnterTypesANewlineAndAMoveOnlySendsTheCaret() {
  Rig rig;
  Expect(rig.Press(kReturn, "\r", kNone, 100));
  Expect(rig.node->Area()->Body()->Size() == 1);
  (void)rig.model.Flush();
  Expect(rig.Press(kLeft, "", kNone, 200));
  Expect(rig.events.area_edits.size() == 1);
  const auto out = rig.model.Flush();
  Expect(out.size() == 1 && Is<app::SetCaret>(out.at(0)));
  Expect(rig.node->Area()->Caret() == 0);
}

// Types "ab", sends it, and presses at the start of the text.
void TypeAbThenPressAtTheStart(Rig &rig) {
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.Press(kLowerA, "b", kNone, 200));
  (void)rig.model.Flush();
  rig.Pointer(app::TextPointerKind::kPress, 0, 2, 300);
}

void TestAPressPlacesTheCaretAndTypingGoesThere() {
  Rig rig;
  TypeAbThenPressAtTheStart(rig);
  Expect(rig.node->Area()->Caret() == 0);
  Expect(rig.Press(kLowerA, "X", kNone, 400));
  Expect(rig.node->Area()->Body()->Copy(0, 3).value_or("") == "Xab");
}

void TestAnAreaSetFreesTheTextsKeptForPresses() {
  Rig rig;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.Press(kLowerA, "b", kNone, 200));
  Expect(rig.texts.KeptChanges(rig.Key()) == 2);
  rig.texts.AreaSet(rig.Key(), 1);
  Expect(rig.texts.KeptChanges(rig.Key()) == 1);
  rig.texts.AreaSet(rig.Key(), 2);
  Expect(rig.texts.KeptChanges(rig.Key()) == 0);
}

// A set of the app's takes a serial of the copy; the changes typed after the
// worker answered it are made on it.
void TestTypingAfterAnAnsweredSetIsMadeOnTheSetsSerial() {
  Rig rig;
  FakeTextMemory memory;
  Expect(edit::SetAreaText(*rig.node, "ab", memory).has_value());
  const auto sent = rig.model.Flush();
  Expect(As<app::SetAreaTextOut>(sent.at(sent.size() - 1)).serial == 1);
  Expect(rig.node->AnswerArea(std::nullopt));
  rig.texts.AreaSet(rig.Key(), 1);
  Expect(rig.Press(kLowerA, "c", kNone, 100));
  const auto out = rig.model.Flush();
  Expect(!out.empty() && Is<app::ChangeAreaTextOut>(out.at(out.size() - 1)));
  const auto &change = As<app::ChangeAreaTextOut>(out.at(out.size() - 1));
  Expect(change.after == 1 && change.serial == 2);
  Expect(rig.texts.KeptChanges(rig.Key()) == 1);
}

// Covers: file-tracking R46: a refused change puts the copy back on the text
// before it, forgets it and the changes after it, and the app hears it; the
// next change is made on the text the worker applied last.
void TestARefusedChangePutsTheCopyBackAndTheNextChangeIsMadeAfterIt() {
  Rig rig;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.Press(kLowerA, "b", kNone, 200));
  (void)rig.model.Flush();
  rig.texts.AreaRefused(rig.Key(), 1);
  Expect(rig.node->Area()->Body()->Size() == 0);
  Expect(rig.texts.KeptChanges(rig.Key()) == 0);
  Expect(rig.events.area_refusals.size() == 1);
  Expect(rig.Press(kLowerA, "c", kNone, 300));
  const auto out = rig.model.Flush();
  Expect(!out.empty() && Is<app::ChangeAreaTextOut>(out.at(out.size() - 1)));
  if (out.empty()) {
    return;
  }
  const auto &change = As<app::ChangeAreaTextOut>(out.at(out.size() - 1));
  Expect(change.after == 0 && change.serial == 3);
}

// The app hears where the caret is from the copy: after a typed key, a move
// and an undone step.
void TestTheAppHearsTheCaretFromTheCopyAfterEachEditAndMove() {
  Rig rig;
  Expect(rig.Press(kReturn, "\r", kNone, 100));
  Expect(rig.Press(kLowerA, "a", kNone, 200));
  Expect(!rig.events.area_carets.empty());
  const auto typed = rig.events.area_carets.back();
  Expect(typed.line == 2 && typed.column == 2 && typed.lines == 2);
  Expect(rig.Press(kLeft, "", kNone, 300));
  const auto moved = rig.events.area_carets.back();
  Expect(moved.line == 2 && moved.column == 1 && moved.selected == 0);
  const std::size_t heard = rig.events.area_carets.size();
  rig.texts.Apply(rig.Key(),
                  solibre::toolkit::detail::TextChange{.start = 1,
                                                       .removed = "",
                                                       .inserted = "a",
                                                       .caret_before = 1,
                                                       .anchor_before = 1,
                                                       .caret_after = 2,
                                                       .anchor_after = 2},
                  true);
  Expect(rig.events.area_carets.size() == heard + 1);
  Expect(rig.events.area_carets.back().lines == 2);
}

// Undoing a typed step is a new change of the text: it takes the next serial,
// goes to the worker, is kept for presses and the app hears it.
void TestAnUndoneStepIsANewChangeOfTheAreaSentToTheWorker() {
  Rig rig;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  (void)rig.model.Flush();
  const solibre::toolkit::detail::TextChange typed{.start = 0,
                                                   .removed = "",
                                                   .inserted = "a",
                                                   .caret_before = 0,
                                                   .anchor_before = 0,
                                                   .caret_after = 1,
                                                   .anchor_after = 1};
  rig.texts.Apply(rig.Key(), typed, true);
  Expect(rig.node->Area()->Body()->Size() == 0 &&
         rig.node->Area()->Caret() == 0);
  Expect(rig.events.area_edits.size() == 2);
  Expect(rig.texts.KeptChanges(rig.Key()) == 2);
  const auto out = rig.model.Flush();
  Expect(out.size() == 1 && Is<app::ChangeAreaTextOut>(out.at(0)));
  if (out.size() == 1 && Is<app::ChangeAreaTextOut>(out.at(0))) {
    const auto &change = As<app::ChangeAreaTextOut>(out.at(0));
    Expect(change.serial == 2 && change.after == 1 && change.text.empty());
    Expect(change.start == 0 && change.end == 1 && change.caret == 0);
  }
  rig.texts.Apply(rig.Key(), typed, false);
  Expect(rig.node->Area()->Body()->Size() == 1 &&
         rig.node->Area()->Caret() == 1);
  const auto again = rig.model.Flush();
  Expect(again.size() == 1 && Is<app::ChangeAreaTextOut>(again.at(0)));
  if (again.size() == 1 && Is<app::ChangeAreaTextOut>(again.at(0))) {
    const auto &change = As<app::ChangeAreaTextOut>(again.at(0));
    Expect(change.serial == 3 && change.after == 2 && change.text == "a");
    Expect(change.start == 0 && change.end == 0 && change.caret == 1);
  }
}

// The text the worker took is one the kept texts and the editor know nothing
// of: the next key starts them again.
void TestATextTheWorkerTookStartsTheKeptTextsAgain() {
  Rig rig;
  FakeTextMemory memory;
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.texts.KeptChanges(rig.Key()) == 1);
  Expect(edit::SetAreaText(*rig.node, "xy", memory).has_value());
  (void)rig.model.Flush();
  Expect(rig.node->AnswerArea(std::nullopt));
  Expect(rig.Press(kLowerA, "b", kNone, 200));
  Expect(rig.node->Area()->Body()->Copy(0, 3).value_or("") == "bxy");
  Expect(rig.texts.KeptChanges(rig.Key()) == 1);
}

void TestAViewportOfAnOlderTextMovesWithTheChangesAfterIt() {
  Rig rig;
  TypeAbThenPressAtTheStart(rig);
  Expect(rig.Press(kLowerA, "XY", kNone, 400));
  // The worker laid out "ab" (serial 2): its top paragraph was at byte 1.
  for (const std::uint32_t serial : {2U, 3U}) {
    rig.texts.Viewport(rig.Key(), app::TextViewport{.window = 1,
                                                    .node = rig.node->Id(),
                                                    .width = 400,
                                                    .height = 100,
                                                    .top_paragraph = 1,
                                                    .top_y = 0,
                                                    .serial = serial});
    // A viewport of the newest text moves nowhere.
    Expect(rig.texts.TopParagraph(rig.Key()) == (serial == 2 ? 3 : 1));
  }
}

void TestAnEditWaitsForTheFontsAndThenGoesThrough() {
  Rig rig(false);
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  Expect(rig.node->Area()->Body()->Size() == 0);
  rig.layouts.OnTheme("theme", 1);
  rig.layouts.OnFont(UniqueFd(::dup(1)));
  rig.texts.LayoutReady();
  Expect(rig.node->Area()->Body()->Size() == 1);
}

// jscpd:ignore-start (the same checks as the field's, over an area)
void TestAJoinedAreasEditsGoToItsStacksStepsAndUndoAsksTheStack() {
  Rig rig;
  FakeStack stack;
  rig.stacks.SetStack(1, &stack);
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  const std::string name = "1/" + std::to_string(rig.node->Id());
  Expect(stack.edit_steps.edits ==
         std::vector<std::string>{name + " >a 1 100"});
  Expect(rig.Press(kLowerZ, "z", kSuper, 200));
  Expect(stack.asked == std::vector<bool>{false});
  rig.texts.Focus(rig.Key(), false);
  Expect(!stack.edit_steps.forgotten.empty());
}

// Covers: file-tracking R40
void TestAnAreaKeptOutOfEveryStackHasAStackOfItsOwnThatGoesWithIt() {
  Rig rig;
  FakeStack stack;
  rig.stacks.SetStack(1, &stack);
  Expect(
      rig.node->Edit([](Properties &p) { p.joins_undo = false; }).has_value());
  Expect(rig.Press(kLowerA, "a", kNone, 100));
  const std::string name = "1/" + std::to_string(rig.node->Id());
  Expect(stack.edit_steps.edits.empty());
  Expect(rig.own.stack.edit_steps.edits ==
         std::vector<std::string>{name + " >a 1 100"});
  Expect(rig.Press(kLowerZ, "z", kSuper, 200));
  Expect(rig.own.stack.asked == std::vector<bool>{false});
  rig.texts.Left(rig.Key());
  Expect(!rig.own.gone.empty());
}

void TestAnAreaThatLeftTakesNoKey() {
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
  Expect(rig.texts.KeptChanges(rig.Key()) == 0);
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATypedKeyEditsTheCopyAndTheWorkerAndAppAreTold();
  TestEnterTypesANewlineAndAMoveOnlySendsTheCaret();
  TestAPressPlacesTheCaretAndTypingGoesThere();
  TestAnAreaSetFreesTheTextsKeptForPresses();
  TestTypingAfterAnAnsweredSetIsMadeOnTheSetsSerial();
  TestAnUndoneStepIsANewChangeOfTheAreaSentToTheWorker();
  TestARefusedChangePutsTheCopyBackAndTheNextChangeIsMadeAfterIt();
  TestTheAppHearsTheCaretFromTheCopyAfterEachEditAndMove();
  TestATextTheWorkerTookStartsTheKeptTextsAgain();
  TestAViewportOfAnOlderTextMovesWithTheChangesAfterIt();
  TestAnEditWaitsForTheFontsAndThenGoesThrough();
  TestAJoinedAreasEditsGoToItsStacksStepsAndUndoAsksTheStack();
  TestAnAreaKeptOutOfEveryStackHasAStackOfItsOwnThatGoesWithIt();
  TestAnAreaThatLeftTakesNoKey();
  return check_status();
}
