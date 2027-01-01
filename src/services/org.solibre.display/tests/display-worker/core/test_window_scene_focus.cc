// Covers: controls-state-in-app-part-1 R12
//
// A window's focus moves inside a group: the focus and its ring follow the
// selection in the frame that first shows it.
#include "core/window_scene.h"

#include <cstdint>
#include <memory>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/scene_tree.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"
#include "worker_rig.h"

// The numbers are the cases' boxes, nodes and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::CommitResult;
using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::WindowScene;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::FixedWindow;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
// jscpd:ignore-end

constexpr std::int64_t kNow = 1000;
constexpr std::uint32_t kGroup = 4;
constexpr std::uint32_t kFirst = 5;
constexpr std::uint32_t kSecond = 6;
constexpr std::uint32_t kField = 7;
constexpr std::uint32_t kScroll = 3;
constexpr std::uint32_t kOtherGroup = 8;
constexpr std::uint32_t kOtherOption = 9;

// Window 1 of 100 by 80 holding a scroll 3, 100 by 60, over a box 4 holding
// radio options 5 (on) at the top and 6 at `second_y`, and a field 7 outside
// them, and the scene over its committed tree, with its first frame shown.
class Rig {
 public:
  explicit Rig(int second_y = 30)
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_},
        second_y_(second_y) {
    Expect(trees_.Apply(FixedWindow(100, 80)).has_value());
    Apply(Added(kScroll, app::NodeKind::kScroll));
    Apply(Placed<app::SetScroll>(kScroll, 0, 0, 100, 60));
    Apply(Added(kGroup, app::NodeKind::kBox, kScroll));
    Apply(Placed<app::SetBox>(kGroup, 0, 0, 40, 200));
    Apply(Added(kFirst, app::NodeKind::kChoice, kGroup));
    Apply(Added(kSecond, app::NodeKind::kChoice, kGroup));
    Select(kFirst);
    Apply(Added(kField, app::NodeKind::kField));
    auto field = Placed<app::SetField>(kField, 50, 0, 40, 20);
    field.item.enabled = true;
    field.max_length = 10;
    Apply(field);
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    Frame();
  }

  void Apply(const app::FromApp &message) {
    Expect(trees_.Apply(message).has_value());
  }

  // The group's selection, as the app sets it.
  void Select(std::uint32_t selected) {
    for (const std::uint32_t node : {kFirst, kSecond}) {
      SetOption(node, node == selected, true);
    }
  }

  // The option at `node` on or off, as the app last selected, enabled or not.
  void SetOption(std::uint32_t node, bool on, bool enabled) {
    auto set = Placed<app::SetChoice>(node, 10, node == kFirst ? 0 : second_y_,
                                      30, 20);
    set.item.enabled = enabled;
    set.shape = app::ChoiceShape::kRadio;
    set.state = on ? app::ChoiceState::kOn : app::ChoiceState::kOff;
    Apply(set);
  }

  // The app's move of the focus from within the group to `node`.
  void Move(std::uint32_t node, bool reveal = true) {
    MoveWithin(kGroup, node, reveal);
  }

  void MoveWithin(std::uint32_t group, std::uint32_t node, bool reveal) {
    Apply(app::FocusField{.window = 1,
                          .node = node,
                          .within = static_cast<std::int32_t>(group),
                          .reveal = reveal});
  }

  // A second group, a box 8 holding a radio option 9, committed.
  void AddSecondGroup() {
    Apply(Added(kOtherGroup, app::NodeKind::kBox));
    Apply(Added(kOtherOption, app::NodeKind::kChoice, kOtherGroup));
    SetOption(kOtherOption, true, true);
    Commit();
    Frame();
  }

  void MoveInTheSecondGroup() { MoveWithin(kOtherGroup, kOtherOption, true); }

  // The app's own focus request and clear.
  void AskForFocus(std::uint32_t node) {
    Apply(app::FocusField{.window = 1, .node = node});
  }
  void AskForNoFocus() { Apply(app::ClearFocus{1}); }

  // Commits and tells the scene, as the worker does.
  void Commit() {
    const CommitResult result = trees_.Commit();
    // A commit of a move alone changes no window.
    scene_->OnCommit(trees_.Committed(1)->tree,
                     result.changed.empty() ? solibre::display::ChangedWindow{}
                                            : result.changed.front(),
                     kNow, styling_);
    for (const auto &request : result.focus) {
      scene_->RequestFocus(request.node);
    }
    for (const auto &move : result.moves) {
      scene_->MoveFocusWithin(move);
    }
  }

  // The window has the keyboard, and the first option its focus.
  void FocusTheFirstOption() { Focus(kFirst); }

  // As FocusTheFirstOption, but with the focus on the field.
  void FocusTheField() { Focus(kField); }

  void SetKeyboardFocus(bool focused) { scene_->OnFocus(focused, kNow); }

  void RequestFocus(std::uint32_t node) { scene_->RequestFocus(node); }

  [[nodiscard]] double TopOf(std::uint32_t node) const {
    for (const auto &entry : scene_->Shown().nodes) {
      if (entry.id == node) {
        return entry.box.y;
      }
    }
    return -1;
  }

  void Focus(std::uint32_t node) {
    scene_->OnFocus(true, kNow);
    scene_->RequestFocus(node);
    Frame();
    Frame();
    Expect(Ringed(node));
  }

  void Frame() { (void)scene_->Frame(kNow, styling_); }

  [[nodiscard]] bool Ringed(std::uint32_t node) const {
    for (const auto &entry : scene_->Shown().nodes) {
      if (entry.id == node) {
        return !entry.ring.Empty();
      }
    }
    return false;
  }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  int second_y_;
};

// Covers: controls-state-in-app-part-1 R12: the first frame that shows the new
// selection has its ring, so no later frame is needed for it.
void TestTheFirstFrameWithTheNewSelectionHasItsRing() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Frame();
  Expect(rig.Ringed(kSecond));
  Expect(!rig.Ringed(kFirst));
}

// Covers: controls-state-in-app-part-1 R12: a focus that is outside the group
// stays where it is.
void TestAFocusOutsideTheGroupStays() {
  Rig rig;
  rig.FocusTheField();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Frame();
  Expect(rig.Ringed(kField));
  Expect(!rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: a window without keyboard focus
// follows too, and shows the ring once it has the keyboard again.
void TestAWindowWithoutKeyboardFocusFollowsToo() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.SetKeyboardFocus(false);
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Frame();
  rig.SetKeyboardFocus(true);
  rig.Frame();
  Expect(rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: a focus request still waiting for
// the window to gain the keyboard is left alone.
void TestAWaitingFocusRequestIsLeftAlone() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.SetKeyboardFocus(false);
  rig.RequestFocus(kField);
  rig.Frame();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Frame();
  rig.SetKeyboardFocus(true);
  rig.Frame();
  Expect(rig.Ringed(kField));
  Expect(!rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: a move that reveals scrolls the
// option into view, in the frame that shows the selection.
void TestARevealingMoveScrollsTheOptionIntoView() {
  Rig rig(100);
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Frame();
  // The option's bottom, 120, is brought to the scroll's bottom, 60.
  Expect(rig.TopOf(kSecond) == 40);
}

// Covers: controls-state-in-app-part-1 R12: a move that doesn't reveal, as for
// a click or the app's own selection, scrolls nothing.
void TestAMoveThatDoesNotRevealScrollsNothing() {
  Rig rig(100);
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond, false);
  rig.Commit();
  rig.Frame();
  Expect(rig.TopOf(kSecond) == 100);
}

// Covers: controls-state-in-app-part-1 R12: the app's own focus request in the
// same commit decides where the focus ends.
void TestTheAppsFocusRequestOfTheSameCommitWins() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.AskForFocus(kField);
  rig.Commit();
  rig.Frame();
  rig.Frame();
  Expect(rig.Ringed(kField));
  Expect(!rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: so does the app's clear.
void TestTheAppsClearOfTheSameCommitWins() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.AskForNoFocus();
  rig.Commit();
  rig.Frame();
  rig.Frame();
  Expect(!rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: a move to an option that a later
// commit disables, before a frame is made, moves nothing.
void TestAMoveToAnOptionDisabledSinceMovesNothing() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.Move(kSecond);
  rig.Commit();
  rig.SetOption(kSecond, false, false);
  rig.Commit();
  rig.Frame();
  Expect(!rig.Ringed(kSecond));
  Expect(rig.Ringed(kFirst));
}

// Covers: controls-state-in-app-part-1 R12: the moves of two commits made
// before one frame all apply, in order.
void TestTheMovesOfTwoCommitsBeforeAFrameBothApply() {
  Rig rig;
  rig.AddSecondGroup();
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.MoveInTheSecondGroup();
  rig.Commit();
  rig.Frame();
  Expect(rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: of two commits' moves within one
// group before a frame, the last decides.
void TestTheLastOfTwoCommitsMovesInOneGroupDecides() {
  Rig rig;
  rig.FocusTheFirstOption();
  rig.Select(kSecond);
  rig.Move(kSecond);
  rig.Commit();
  rig.Select(kFirst);
  rig.Move(kFirst);
  rig.Commit();
  rig.Frame();
  Expect(rig.Ringed(kFirst));
  Expect(!rig.Ringed(kSecond));
}

// Covers: controls-state-in-app-part-1 R12: the worker gives a commit's moves
// to their window's scene. Fields stand for the options, as the app is told
// when one takes the focus.
void TestTheWorkerGivesACommitsMovesToItsWindow() {
  using solibre::display::testing::Apply;
  using solibre::display::testing::MakeWindow;
  solibre::display::testing::Rig rig;
  MakeWindow(rig.worker);
  Apply(rig.worker, Added(kGroup, app::NodeKind::kBox));
  for (const std::uint32_t node : {kFirst, kSecond}) {
    Apply(rig.worker, Added(node, app::NodeKind::kField, kGroup));
    auto field = Placed<app::SetField>(node, 0, 0, 40, 20);
    field.item.enabled = true;
    field.max_length = 10;
    Apply(rig.worker, field);
  }
  Apply(rig.worker, app::Commit{});
  for (const std::uint32_t buffer : {1U, 2U}) {
    Expect(
        rig.worker.OnCore(solibre::display::protocol::worker::Release{buffer})
            .has_value());
  }
  Expect(rig.worker
             .OnCore(solibre::display::protocol::worker::Focus{.window = 1,
                                                               .focused = true})
             .has_value());
  rig.output.ForgetLog();
  Apply(rig.worker,
        app::FocusField{.window = 1,
                        .node = kSecond,
                        .within = static_cast<std::int32_t>(kGroup)});
  Apply(rig.worker, app::Commit{});
  Expect(rig.output.Count("app field-focus 1 6 on") == 1);
}

}  // namespace

int main() {
  TestTheWorkerGivesACommitsMovesToItsWindow();
  TestTheAppsFocusRequestOfTheSameCommitWins();
  TestTheAppsClearOfTheSameCommitWins();
  TestAMoveToAnOptionDisabledSinceMovesNothing();
  TestTheMovesOfTwoCommitsBeforeAFrameBothApply();
  TestTheLastOfTwoCommitsMovesInOneGroupDecides();
  TestAWindowWithoutKeyboardFocusFollowsToo();
  TestAWaitingFocusRequestIsLeftAlone();
  TestARevealingMoveScrollsTheOptionIntoView();
  TestAMoveThatDoesNotRevealScrollsNothing();
  TestTheFirstFrameWithTheNewSelectionHasItsRing();
  TestAFocusOutsideTheGroupStays();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
