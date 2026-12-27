// Covers: toolkit-parts R51, R52
//
// The worker ends a joined field's typing run before it sends the app any
// other input, and never sends the app a key the field took: typing in one
// run merges into one Typing step, a click or an app step between keys splits
// it. The real window scene feeds the toolkit's stack.
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../../../../services/org.solibre.display/tests/display-worker/core/placed.h"
#include "../../../../services/org.solibre.display/tests/display-worker/core/rule_unicode.h"
#include "../../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "core/scene_tree.h"
#include "core/typing_steps.h"
#include "core/window_scene.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_layout.h"
#include "scene/undo_history.h"
#include "solibre/undo/undo_stack.h"

// The times, boxes and texts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::TextStepKind;
using solibre::display::Theme;
using solibre::display::WindowScene;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::TextHistory;
using solibre::toolkit::detail::TypingSteps;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;
namespace app = solibre::display::protocol::app;
namespace dtest = solibre::display::testing;
namespace worker = solibre::display::protocol::worker;

constexpr std::int64_t kMs = 1000;
constexpr std::uint32_t kField = 6;
constexpr std::uint32_t kButton = 7;

// The wire's word for a step's report, as the worker's own table has it.
app::UndoChange ChangeOf(TextStepKind kind) {
  using Pair = std::pair<TextStepKind, app::UndoChange>;
  static constexpr std::array<Pair, 6> kWords{
      Pair{TextStepKind::kAdded, app::UndoChange::kAdded},
      Pair{TextStepKind::kMerged, app::UndoChange::kMerged},
      Pair{TextStepKind::kUndone, app::UndoChange::kUndone},
      Pair{TextStepKind::kRedone, app::UndoChange::kRedone},
      Pair{TextStepKind::kStale, app::UndoChange::kStale},
      Pair{TextStepKind::kCleared, app::UndoChange::kCleared}};
  const auto *const found = std::ranges::find(kWords, kind, &Pair::first);
  return found == kWords.end() ? app::UndoChange::kStale : found->second;
}

// A window of a joined field and a button, the worker's scene over it, and the
// toolkit's stack hearing what the scene reports, in order. The app's step is
// registered when the button's `clicked` arrives, as an app would.
class Rig final : public TextHistory {
 public:
  explicit Rig(FailingMemory &memory)
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(dtest::SampleTheme()),
        styling_{&theme_, &layouter_, &unicode_},
        steps_(memory),
        typing_(steps_, *this) {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 100, 80, 64, 64, false})
               .has_value());
    Expect(
        trees_.Apply(dtest::Added(kField, app::NodeKind::kField)).has_value());
    auto field = dtest::Placed<app::SetField>(kField, 10, 10, 80, 20);
    field.item.enabled = true;
    field.max_length = 10;
    field.joins_undo = true;
    Expect(trees_.Apply(field).has_value());
    Expect(trees_.Apply(dtest::Added(kButton, app::NodeKind::kButton))
               .has_value());
    auto button = dtest::Placed<app::SetButton>(kButton, 10, 40, 30, 20);
    button.container.fill = "button.fill";
    button.item.enabled = true;
    Expect(trees_.Apply(button).has_value());
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    (void)scene_->Frame(0, styling_);
    scene_->OnFocus(true, 0);
  }

  void UndoText(const FieldKey & /*field*/, std::uint32_t /*serial*/,
                bool /*redo*/) override {}
  void TextBreak(const FieldKey & /*field*/,
                 std::uint32_t /*serial*/) override {}

  // A key of text `typed`: the field must take it, so the app gets no key.
  void Type(const std::string &typed) {
    now_ += 10 * kMs;
    Expect(scene_->OnKey(worker::Key{1, 0x61, typed, true}, now_, styling_));
    Expect(scene_->TakeEvents().empty() && scene_->TakeSubmitted().empty());
    // The worker writes the new text into the tree, as `SendFieldChanges`.
    for (const auto &change : scene_->TakeChanges()) {
      Expect(trees_.ApplyEdit(1, change.node, change.text).has_value());
    }
    Hear();
  }

  // A click on the button: `clicked` reaches the app, which registers a step.
  void Click() {
    now_ += 10 * kMs;
    for (const auto kind :
         {worker::PointerKind::kPress, worker::PointerKind::kRelease}) {
      scene_->OnPointer({1, kind, worker::Button::kLeft, 20 * 256, 50 * 256},
                        now_, styling_);
    }
    // The worker ends the runs when it sends the app anything: the same call
    // `Worker::SendSceneEvents` makes before its first `ToApp`.
    const auto events = scene_->TakeEvents();
    Expect(!events.empty());
    scene_->EndTypingRuns();
    Hear();
    // Registering a step of the app's own ends every field's run, as the
    // stack's break handler does (app-framework R5).
    Expect(steps_.Register("Count", [] { return UndoResult::kChanged; })
               .has_value());
    steps_.EndTurn();
  }

  void Hear() {
    for (const auto &[node, event] : scene_->TakeTextSteps()) {
      kinds_.push_back(event.kind);
      typing_.OnReport(FieldKey{1, node}, ChangeOf(event.kind), event.serial);
    }
    steps_.EndTurn();
  }

  [[nodiscard]] const std::vector<TextStepKind> &Kinds() const {
    return kinds_;
  }
  UndoStack &Steps() { return steps_; }

 private:
  SceneTrees trees_;
  dtest::FakeShaper shaper_;
  dtest::RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  UndoStack steps_;
  TypingSteps typing_;
  std::vector<TextStepKind> kinds_;
  std::int64_t now_ = 1000 * kMs;
};

void TestKeysTheFieldTookNeverReachTheAppSoTypingMergesIntoOneStep() {
  FailingMemory memory;
  Rig rig(memory);
  rig.Type("a");
  rig.Type("b");
  rig.Type("c");
  // One `added` then two `merged`: a run no key of the field's broke.
  Expect((rig.Kinds() == std::vector<TextStepKind>{TextStepKind::kAdded,
                                                   TextStepKind::kMerged,
                                                   TextStepKind::kMerged}));
  Expect(rig.Steps().UndoName() == "Typing");
  Expect(rig.Steps().Undo().has_value());
  Expect(!rig.Steps().CanUndo());
}

void TestAClickSplitsTheRunAndTheStepsKeepTheirOrder() {
  FailingMemory memory;
  Rig rig(memory);
  rig.Type("a");
  rig.Click();
  rig.Type("b");
  Expect((rig.Kinds() == std::vector<TextStepKind>{TextStepKind::kAdded,
                                                   TextStepKind::kAdded}));
  // b's Typing step on top of Count, on top of a's.
  Expect(rig.Steps().UndoName() == "Typing");
  Expect(rig.Steps().Undo().has_value());
  Expect(rig.Steps().UndoName() == "Count");
  Expect(rig.Steps().Undo().has_value());
  Expect(rig.Steps().UndoName() == "Typing");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestKeysTheFieldTookNeverReachTheAppSoTypingMergesIntoOneStep();
  TestAClickSplitsTheRunAndTheStepsKeepTheirOrder();
  return check_status();
}
