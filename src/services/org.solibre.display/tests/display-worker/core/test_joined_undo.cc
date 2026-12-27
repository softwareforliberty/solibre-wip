// Covers: toolkit-parts R51, R52
//
// A field that joins the app's undo stack reports each of its history's
// steps, sends the app its Super+Z instead of undoing, and undoes or redoes
// the step the app names; one kept out undoes as it always did. The real
// window scene over a committed tree, as the worker drives it.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"
#include "scene/undo_history.h"

// The times, boxes and texts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::TextStepEvent;
using solibre::display::TextStepKind;
using solibre::display::Theme;
using solibre::display::WindowScene;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
// jscpd:ignore-end

constexpr std::int64_t kMs = 1000;
constexpr std::uint32_t kField = 6;
constexpr std::uint32_t kOther = 7;
constexpr std::uint32_t kSuper = 0xffeb;
constexpr std::uint32_t kShift = 0xffe1;
constexpr std::uint32_t kTab = 0xff09;
constexpr std::uint32_t kLowerZ = 0x7a;

using Steps = std::vector<std::pair<std::uint32_t, TextStepEvent>>;

// Window 1 with two fields, the first focused, and the scene over it; each
// field joins the undo stack unless the case says it doesn't.
class Rig {
 public:
  // jscpd:ignore-start (the window every scene test opens)
  explicit Rig(bool joins = true)
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        styling_{&theme_, &layouter_, &unicode_} {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 100, 80, 64, 64, false})
               .has_value());
    Field(kField, 10, joins);
    Field(kOther, 40, joins);
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    (void)scene_->Frame(0, styling_);
    scene_->OnFocus(true, 0);
  }
  // jscpd:ignore-end

  // A key of text `typed`, after 10 ms, whose change the worker writes into
  // the trees. Whether the scene took the key.
  bool Type(const std::string &typed) {
    now_ += 10 * kMs;
    const bool taken =
        scene_->OnKey(worker::Key{1, 0x61, typed, true}, now_, styling_);
    Write();
    return taken;
  }

  // Super+Z, or Super+Shift+Z when `redo`; whether the scene took the key.
  bool SuperZ(bool redo) {
    now_ += 10 * kMs;
    (void)scene_->OnKey(worker::Key{1, kSuper, "", true}, now_, styling_);
    if (redo) {
      (void)scene_->OnKey(worker::Key{1, kShift, "", true}, now_, styling_);
    }
    const bool taken =
        scene_->OnKey(worker::Key{1, kLowerZ, "", true}, now_, styling_);
    Write();
    return taken;
  }

  void Tab() {
    now_ += 10 * kMs;
    (void)scene_->OnKey(worker::Key{1, kTab, "", true}, now_, styling_);
    Write();
  }

  void UndoText(std::uint32_t node, std::uint32_t serial, bool redo) {
    now_ += 10 * kMs;
    scene_->UndoText(node, serial, redo, now_, styling_);
    Write();
  }

  [[nodiscard]] std::string TextOf(std::uint32_t node) const {
    return std::get<solibre::display::FieldProps>(
               trees_.Committed(1)->tree.Find(node)->props)
        .text;
  }

  [[nodiscard]] WindowScene &Scene() { return *scene_; }

 private:
  void Field(std::uint32_t node, int y, bool joins) {
    Expect(trees_.Apply(Added(node, app::NodeKind::kField)).has_value());
    auto field = Placed<app::SetField>(node, 10, y, 80, 20);
    field.item.enabled = true;
    field.max_length = 10;
    field.joins_undo = joins;
    Expect(trees_.Apply(field).has_value());
  }

  // The worker's `SendFieldChanges`: each change into the trees.
  void Write() {
    for (const auto &change : scene_->TakeChanges()) {
      Expect(trees_.ApplyEdit(1, change.node, change.text).has_value());
    }
  }

  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  std::int64_t now_ = 0;
};

TextStepEvent Event(TextStepKind kind, std::uint32_t serial) {
  return {kind, serial};
}

void TestTypingInAJoinedFieldReportsItsStepsInOrder() {
  Rig rig;
  Expect(rig.Type("a"));
  Expect(rig.Type("b"));
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 2);
  Expect(steps.at(0).first == kField);
  Expect(steps.at(0).second == Event(TextStepKind::kAdded, 1));
  Expect(steps.at(1).second == Event(TextStepKind::kMerged, 1));
  Expect(rig.Scene().TakeTextSteps().empty());
}

void TestAFieldKeptOutReportsNothingAndUndoesItself() {
  Rig rig(false);
  Expect(rig.Type("a"));
  Expect(rig.Scene().TakeTextSteps().empty());
  Expect(rig.SuperZ(false));
  Expect(rig.TextOf(kField).empty());
  Expect(rig.Scene().TakeUndoAsked().empty());
}

void TestSuperZInAJoinedFieldAsksTheAppAndChangesNothing() {
  Rig rig;
  Expect(rig.Type("a"));
  (void)rig.Scene().TakeTextSteps();
  Expect(rig.SuperZ(false));
  Expect(rig.TextOf(kField) == "a");
  Expect(rig.SuperZ(true));
  const std::vector<bool> asked = rig.Scene().TakeUndoAsked();
  Expect(asked.size() == 2);
  Expect(!asked.at(0));
  Expect(asked.at(1));
  Expect(rig.Scene().TakeTextSteps().empty());
  Expect(rig.Scene().TakeUndoAsked().empty());
}

void TestTheAppsUndoTextUndoesAndRedoesTheNamedStep() {
  Rig rig;
  Expect(rig.Type("a"));
  Expect(rig.Type("b"));
  (void)rig.Scene().TakeTextSteps();
  rig.UndoText(kField, 1, false);
  Expect(rig.TextOf(kField).empty());
  rig.UndoText(kField, 1, true);
  Expect(rig.TextOf(kField) == "ab");
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 2);
  Expect(steps.at(0).second == Event(TextStepKind::kUndone, 1));
  Expect(steps.at(1).second == Event(TextStepKind::kRedone, 1));
}

void TestAnUndoTextOfAnotherSerialIsStaleAndChangesNothing() {
  Rig rig;
  Expect(rig.Type("a"));
  (void)rig.Scene().TakeTextSteps();
  rig.UndoText(kField, 9, false);
  Expect(rig.TextOf(kField) == "a");
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 1);
  Expect(steps.at(0).second == Event(TextStepKind::kStale, 9));
}

void TestATextBreakEndsTheRunOnlyWhileItsStepIsTheSerialNamed() {
  Rig rig;
  Expect(rig.Type("a"));
  rig.Scene().TextBreak(kField, 1);
  Expect(rig.Type("b"));
  rig.Scene().TextBreak(kField, 7);
  Expect(rig.Type("c"));
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 3);
  Expect(steps.at(1).second == Event(TextStepKind::kAdded, 2));
  Expect(steps.at(2).second == Event(TextStepKind::kMerged, 2));
}

void TestEndingTheRunsSplitsTheTypingOfEveryJoinedField() {
  Rig rig;
  Expect(rig.Type("a"));
  rig.Scene().EndTypingRuns();
  Expect(rig.Type("b"));
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 2);
  Expect(steps.at(1).second == Event(TextStepKind::kAdded, 2));
}

void TestAJoinedFieldLosingTheFocusForgetsItsHistory() {
  Rig rig;
  Expect(rig.Type("a"));
  (void)rig.Scene().TakeTextSteps();
  rig.Tab();
  const Steps steps = rig.Scene().TakeTextSteps();
  Expect(steps.size() == 1);
  Expect(steps.at(0).first == kField);
  Expect(steps.at(0).second == Event(TextStepKind::kCleared, 0));
}

}  // namespace

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTypingInAJoinedFieldReportsItsStepsInOrder();
  TestAFieldKeptOutReportsNothingAndUndoesItself();
  TestSuperZInAJoinedFieldAsksTheAppAndChangesNothing();
  TestTheAppsUndoTextUndoesAndRedoesTheNamedStep();
  TestAnUndoTextOfAnotherSerialIsStaleAndChangesNothing();
  TestATextBreakEndsTheRunOnlyWhileItsStepIsTheSerialNamed();
  TestEndingTheRunsSplitsTheTypingOfEveryJoinedField();
  TestAJoinedFieldLosingTheFocusForgetsItsHistory();
  return check_status();
}
