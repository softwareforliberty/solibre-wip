// Covers: toolkit-demo R43, R44, R45, R46, R69; system-settings R11, R28
//
// Motion on a fake clock: the four easings, colours mixed channel by channel
// with alpha, a transition that starts from what was shown, an animation that
// repeats, alternates, is replaced, stopped or removed and then shows the
// committed value, an offset whose ends are resolved from the latest layout
// at each frame, the colours of a control's states, and when anything runs.
#include "core/motion.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"
#include "scene/values.h"

// The numbers are the cases' times (microseconds), colours and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Animator;
using solibre::display::Colour;
using solibre::display::Ease;
using solibre::display::EndedMotion;
using solibre::display::Layout;
using solibre::display::Mix;
using solibre::display::MotionStyle;
using solibre::display::SceneTrees;
using solibre::display::SizeD;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::Easing;
using solibre::display::protocol::app::Property;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::FixedWindow;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kStart = 5000 * kMs;

bool Near(double a, double b, double tolerance = 0.002) {
  return std::abs(a - b) <= tolerance;
}

// A window 1 of 200 by 100 with boxes, and an animator told of each commit.
class Rig {
 public:
  Rig()
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        style_{.theme = &theme_, .variant = Variant::kLight} {
    Expect(trees_.Apply(FixedWindow(200, 100)).has_value());
    (void)trees_.Commit();
    Relayout();
  }

  void Box(std::uint32_t node, const std::string &fill, std::uint8_t opacity,
           const std::string &offset_x = "", int width = 50) {
    Ensure(node);
    auto box = Placed<app::SetBox>(node, 0, 0, width, 20);
    box.item.opacity = opacity;
    box.item.offset_x = offset_x;
    box.container.fill = fill;
    Expect(trees_.Apply(box).has_value());
  }

  // Node `node`, a box under the root, once.
  void Ensure(std::uint32_t node) {
    if (!added_.contains(node)) {
      Expect(trees_.Apply(Added(node, app::NodeKind::kBox)).has_value());
      added_.insert(node);
    }
  }

  void Transition(std::uint32_t node, Property property,
                  const std::string &duration,
                  Easing easing = Easing::kLinear) {
    Expect(trees_
               .Apply(app::SetTransition{.window = 1,
                                         .node = node,
                                         .property = property,
                                         .duration = duration,
                                         .easing = easing})
               .has_value());
  }

  void Animate(std::uint32_t node, Property property, const std::string &from,
               const std::string &to, const std::string &duration,
               std::uint16_t repeat = 1, bool alternate = false,
               Easing easing = Easing::kLinear) {
    app::Animate animate;
    animate.window = 1;
    animate.node = node;
    animate.property = property;
    animate.from = from;
    animate.to = to;
    animate.duration = duration;
    animate.easing = easing;
    animate.repeat = repeat;
    animate.alternate = alternate;
    Expect(trees_.Apply(animate).has_value());
  }

  void Stop(std::uint32_t node, Property property) {
    Expect(trees_
               .Apply(app::StopAnimation{
                   .window = 1, .node = node, .property = property})
               .has_value());
  }

  void Remove(std::uint32_t node) {
    Expect(
        trees_.Apply(app::NodeRemove{.window = 1, .node = node}).has_value());
  }

  // Commits at `now` and tells the animator what changed.
  void Commit(std::int64_t now) {
    const solibre::display::CommitResult result = trees_.Commit();
    if (!result.changed.empty()) {
      animator_.OnCommit(trees_.Committed(1)->tree, result.changed.front(), now,
                         style_, layout_);
    }
    Relayout();
  }

  // What the animator says the fill of node 1 shows, against the committed
  // colour `committed`.
  [[nodiscard]] std::optional<Colour> Fill(std::int64_t now,
                                           Colour committed) const {
    return animator_.Shown(1, Property::kFill, committed, now, style_);
  }

  [[nodiscard]] Animator &Motion() { return animator_; }

 private:
  Animator animator_;
  void Relayout() {
    layout_ = solibre::display::LayOut(trees_.Committed(1)->tree,
                                       SizeD{.width = 200, .height = 100},
                                       theme_, layouter_);
  }

  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  MotionStyle style_;
  Layout layout_;
  std::set<std::uint32_t> added_;
};

constexpr Colour kRed{.red = 255, .green = 0, .blue = 0, .alpha = 255};
constexpr Colour kBlue{.red = 0, .green = 0, .blue = 255, .alpha = 255};

void TestEasingsAreCssCubicBeziers() {
  for (const Easing easing : {Easing::kLinear, Easing::kEaseIn,
                              Easing::kEaseOut, Easing::kEaseInOut}) {
    Expect(Ease(easing, 0) == 0);
    Expect(Ease(easing, 1) == 1);
  }
  Expect(Ease(Easing::kLinear, 0.3) == 0.3);
  Expect(Near(Ease(Easing::kEaseIn, 0.25), 0.0935));
  Expect(Near(Ease(Easing::kEaseIn, 0.5), 0.3154));
  Expect(Near(Ease(Easing::kEaseIn, 0.75), 0.6219));
  Expect(Near(Ease(Easing::kEaseOut, 0.25), 0.3781));
  Expect(Near(Ease(Easing::kEaseOut, 0.5), 0.6846));
  Expect(Near(Ease(Easing::kEaseInOut, 0.25), 0.1292));
  Expect(Near(Ease(Easing::kEaseInOut, 0.5), 0.5));
  Expect(Near(Ease(Easing::kEaseInOut, 0.75), 0.8708));
  // Outside the run it holds the ends.
  Expect(Ease(Easing::kEaseIn, -1) == 0);
  Expect(Ease(Easing::kEaseOut, 2) == 1);
}

void TestColoursMixChannelByChannelAlphaIncluded() {
  const Colour from{.red = 0, .green = 100, .blue = 200, .alpha = 0};
  const Colour to{.red = 100, .green = 200, .blue = 0, .alpha = 255};
  Expect(Mix(from, to, 0) == from);
  Expect(Mix(from, to, 1) == to);
  Expect(Mix(from, to, 0.5) ==
         (Colour{.red = 50, .green = 150, .blue = 100, .alpha = 128}));
  Expect(Mix(0.0, 255.0, 0.5) == 127.5);
}

// Box 1, red, with a fill transition of 100 ms, shown at the start and then
// changed to blue, which is not yet committed.
void ChangeRedToBlueUnderATransition(Rig &rig) {
  rig.Box(1, "#ff0000", 255);
  rig.Transition(1, Property::kFill, "100");
  rig.Commit(kStart);
  rig.Box(1, "#0000ff", 255);
}

void TestAChangeWithATransitionMovesFromWhatWasShown() {
  Rig rig;
  ChangeRedToBlueUnderATransition(rig);
  rig.Commit(kStart + 10 * kMs);
  Expect(rig.Motion().Running(kStart + 10 * kMs));
  // The old colour at the commit, the middle halfway and the end after.
  Expect(rig.Fill(kStart + 10 * kMs, kBlue) == kRed);
  Expect(rig.Fill(kStart + 60 * kMs, kBlue) ==
         (Colour{.red = 128, .green = 0, .blue = 128, .alpha = 255}));
  Expect(!rig.Fill(kStart + 110 * kMs, kBlue).has_value());
  Expect(!rig.Motion().Running(kStart + 110 * kMs));
}

void TestAChangeWithNoTransitionIsShownAtOnce() {
  Rig rig;
  rig.Box(1, "#ff0000", 255);
  rig.Commit(kStart);
  rig.Box(1, "#0000ff", 255);
  rig.Commit(kStart + 10 * kMs);
  Expect(!rig.Fill(kStart + 10 * kMs, kBlue).has_value());
  Expect(!rig.Motion().Running(kStart + 10 * kMs));
}

void TestATransitionOfDurationZeroIsShownAtOnce() {
  Rig rig;
  rig.Box(1, "#ff0000", 255);
  rig.Transition(1, Property::kFill, "0");
  rig.Commit(kStart);
  rig.Box(1, "#0000ff", 255);
  rig.Commit(kStart + 10 * kMs);
  Expect(!rig.Motion().Running(kStart + 10 * kMs));
}

void TestAChangeDuringATransitionStartsFromTheColourShown() {
  Rig rig;
  ChangeRedToBlueUnderATransition(rig);
  rig.Commit(kStart);
  // Halfway to blue, it changes to green.
  rig.Box(1, "#00ff00", 255);
  rig.Commit(kStart + 50 * kMs);
  const Colour green{.red = 0, .green = 255, .blue = 0, .alpha = 255};
  Expect(rig.Fill(kStart + 50 * kMs, green) ==
         (Colour{.red = 128, .green = 0, .blue = 128, .alpha = 255}));
  Expect(rig.Fill(kStart + 100 * kMs, green) ==
         (Colour{.red = 64, .green = 128, .blue = 64, .alpha = 255}));
}

void TestATransitionEasesByItsEasing() {
  Rig rig;
  rig.Box(1, "#ff0000", 255);
  rig.Transition(1, Property::kFill, "100", Easing::kEaseIn);
  rig.Commit(kStart);
  rig.Box(1, "#0000ff", 255);
  rig.Commit(kStart);
  const auto shown = rig.Fill(kStart + 50 * kMs, kBlue);
  Expect(shown.has_value());
  Expect(shown && shown->blue == 80);
}

void TestATransitionOfOpacityMovesAsANumber() {
  Rig rig;
  rig.Box(1, "", 200);
  rig.Transition(1, Property::kOpacity, "100");
  rig.Commit(kStart);
  rig.Box(1, "", 100);
  rig.Commit(kStart);
  const auto half =
      rig.Motion().Shown(1, Property::kOpacity, 100.0, kStart + 50 * kMs);
  Expect(half && *half == 150.0);
  Expect(!rig.Motion().Shown(1, Property::kOpacity, 100.0, kStart + 100 * kMs));
}

void TestAnAnimationRunsFromToOverItsDurationAndThenShowsTheCommittedValue() {
  Rig rig;
  rig.Box(1, "#00ff00", 255);
  rig.Animate(1, Property::kFill, "#ff0000", "#0000ff", "100");
  rig.Commit(kStart);
  Expect(rig.Motion().Running(kStart));
  Expect(rig.Fill(kStart, kRed) == kRed);
  Expect(rig.Fill(kStart + 50 * kMs, kRed) ==
         (Colour{.red = 128, .green = 0, .blue = 128, .alpha = 255}));
  Expect(rig.Fill(kStart + 100 * kMs, kRed) == std::nullopt);
  Expect(!rig.Motion().Running(kStart + 100 * kMs));
  const std::vector<EndedMotion> ended = rig.Motion().Ended(kStart + 100 * kMs);
  Expect(ended.size() == 1);
  Expect(ended.at(0).node == 1);
  Expect(ended.at(0).property == Property::kFill);
  Expect(rig.Motion().Ended(kStart + 100 * kMs).empty());
}

void TestAnAnimationRepeatsItsRunsAndAlternatesBackwards() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "100", 3, true);
  rig.Commit(kStart);
  const auto at = [&](std::int64_t ms) {
    return rig.Motion().Shown(1, Property::kOpacity, 255.0, kStart + ms * kMs);
  };
  Expect(at(25).value_or(-1) == 25.0);
  // The second run goes backwards, the third forwards again.
  Expect(at(125).value_or(-1) == 75.0);
  Expect(at(225).value_or(-1) == 25.0);
  Expect(!at(300).has_value());
  Expect(!rig.Motion().Running(kStart + 300 * kMs));
}

void TestAnAnimationOfRepeatZeroNeverEnds() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "100", 0, false);
  rig.Commit(kStart);
  Expect(rig.Motion().Running(kStart + 1000000 * kMs));
  const auto shown =
      rig.Motion().Shown(1, Property::kOpacity, 255.0, kStart + 1000050 * kMs);
  Expect(shown && *shown == 50.0);
  Expect(rig.Motion().Ended(kStart + 1000000 * kMs).empty());
}

void TestAnAnimationOfDurationZeroEndsAtTheCommitThatAddsIt() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "0");
  rig.Commit(kStart);
  Expect(!rig.Motion().Running(kStart));
  Expect(!rig.Motion().Shown(1, Property::kOpacity, 255.0, kStart));
  const std::vector<EndedMotion> ended = rig.Motion().Ended(kStart);
  Expect(ended.size() == 1);
}

void TestAnotherAnimationOfTheSamePropertyReplacesIt() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "100");
  rig.Commit(kStart);
  rig.Animate(1, Property::kOpacity, "200", "100", "100");
  rig.Commit(kStart + 50 * kMs);
  const auto shown =
      rig.Motion().Shown(1, Property::kOpacity, 255.0, kStart + 50 * kMs);
  Expect(shown && *shown == 200.0);
}

void TestStopAnimationEndsItAndShowsTheCommittedValueAtOnce() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "100");
  rig.Commit(kStart);
  rig.Stop(1, Property::kOpacity);
  rig.Commit(kStart + 10 * kMs);
  Expect(!rig.Motion().Shown(1, Property::kOpacity, 255.0, kStart + 10 * kMs));
  Expect(!rig.Motion().Running(kStart + 10 * kMs));
}

void TestARemovedNodesMotionEnds() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Box(2, "", 255);
  rig.Animate(1, Property::kOpacity, "0", "100", "100", 0);
  rig.Commit(kStart);
  Expect(rig.Motion().Running(kStart));
  rig.Remove(1);
  rig.Commit(kStart + 10 * kMs);
  Expect(!rig.Motion().Running(kStart + 10 * kMs));
}

void TestACommitDuringAnAnimationIsShownOnlyAfterItEndsWithNoTransition() {
  Rig rig;
  rig.Box(1, "#00ff00", 255);
  rig.Transition(1, Property::kFill, "100");
  rig.Animate(1, Property::kFill, "#ff0000", "#0000ff", "100");
  rig.Commit(kStart);
  rig.Box(1, "#ffffff", 255);
  rig.Commit(kStart + 30 * kMs);
  const Colour white{.red = 255, .green = 255, .blue = 255, .alpha = 255};
  Expect(rig.Fill(kStart + 50 * kMs, white) ==
         (Colour{.red = 128, .green = 0, .blue = 128, .alpha = 255}));
  Expect(!rig.Fill(kStart + 100 * kMs, white).has_value());
  Expect(!rig.Motion().Running(kStart + 100 * kMs));
}

void TestAnOffsetsEndsAreResolvedFromTheLatestLayoutAtEachFrame() {
  Rig rig;
  rig.Box(1, "", 255, "", 20);
  rig.Animate(1, Property::kOffset, "0% 0", "50% 10", "1000");
  rig.Commit(kStart);
  const scene::OffsetPair committed{};
  // The box's parent is the content box, 200 wide and 100 high.
  const auto half = rig.Motion().Shown(1, Property::kOffset, committed,
                                       SizeD{.width = 200, .height = 100},
                                       kStart + 500 * kMs);
  Expect(half && half->x == 50 && half->y == 5);
  // The window grew to 400 wide with no commit: the same time, new units.
  const auto grown = rig.Motion().Shown(1, Property::kOffset, committed,
                                        SizeD{.width = 400, .height = 100},
                                        kStart + 500 * kMs);
  Expect(grown && grown->x == 100);
}

void TestAnOffsetsEndsMayMixUnitsAndPercentages() {
  Rig rig;
  rig.Box(1, "", 255, "", 20);
  rig.Animate(1, Property::kOffset, "10 0", "50% 0", "1000");
  rig.Commit(kStart);
  const auto shown = rig.Motion().Shown(
      1, Property::kOffset, scene::OffsetPair{},
      SizeD{.width = 200, .height = 100}, kStart + 500 * kMs);
  // 10 units to 100 units: 55 halfway.
  Expect(shown && shown->x == 55);
}

void TestATransitionOfAnOffsetMovesFromTheCommittedOffsetToTheNewOne() {
  Rig rig;
  rig.Box(1, "", 255, "10");
  rig.Transition(1, Property::kOffset, "100");
  rig.Commit(kStart);
  rig.Box(1, "", 255, "50%");
  rig.Commit(kStart);
  const scene::OffsetPair now{.x = {.amount = 50, .percent = true},
                              .y = {.amount = 0, .percent = false}};
  const auto shown =
      rig.Motion().Shown(1, Property::kOffset, now,
                         SizeD{.width = 200, .height = 100}, kStart + 50 * kMs);
  Expect(shown && shown->x == 55);
}

void TestAControlsStateColoursMoveOverTheDurationEasedOut() {
  Animator animator;
  const Colour first{.red = 0, .green = 0, .blue = 0, .alpha = 255};
  const Colour second{.red = 100, .green = 100, .blue = 100, .alpha = 255};
  // The first target is shown at once.
  Expect(animator.ShownColour(1, 0, first, kStart, 120) == first);
  Expect(!animator.Running(kStart));
  // A new target is moved to over 120 ms, eased out.
  Expect(animator.ShownColour(1, 0, second, kStart + kMs, 120) == first);
  Expect(animator.Running(kStart + kMs));
  const Colour halfway =
      animator.ShownColour(1, 0, second, kStart + 61 * kMs, 120);
  Expect(halfway.red > 50 && halfway.red < 100);
  Expect(animator.ShownColour(1, 0, second, kStart + 121 * kMs, 120) == second);
  Expect(!animator.Running(kStart + 121 * kMs));
  // Another slot or node has its own track.
  Expect(animator.ShownColour(1, 1, second, kStart, 120) == second);
  Expect(animator.ShownColour(2, 0, second, kStart, 120) == second);
}

// Covers: system-settings R11, R28: a switch's knob moves as its track's
// colour does, over `motion.state`, eased out.
void TestASwitchsKnobPlaceMovesOverTheDurationEasedOut() {
  Animator animator;
  // The first target is shown at once.
  Expect(animator.ShownPlace(1, 0.0, kStart, 120) == 0.0);
  Expect(!animator.Running(kStart));
  // A flip is moved to over 120 ms, eased out.
  Expect(animator.ShownPlace(1, 1.0, kStart + kMs, 120) == 0.0);
  Expect(animator.Running(kStart + kMs));
  const double halfway = animator.ShownPlace(1, 1.0, kStart + 61 * kMs, 120);
  Expect(halfway > 0.5 && halfway < 1.0);
  // A flip back in the middle starts from where the knob is.
  const double back = animator.ShownPlace(1, 0.0, kStart + 61 * kMs, 120);
  Expect(back == halfway);
  const double later = animator.ShownPlace(1, 0.0, kStart + 91 * kMs, 120);
  Expect(later < halfway && later > 0.0);
  Expect(animator.ShownPlace(1, 0.0, kStart + 200 * kMs, 120) == 0.0);
  Expect(!animator.Running(kStart + 200 * kMs));
  // Another node has its own track.
  Expect(animator.ShownPlace(2, 1.0, kStart, 120) == 1.0);
}

// Covers: system-settings R11: a duration of 0 shows a flip at once, and a
// variant change, which snaps, does not move the knob.
void TestASwitchsKnobJumpsWhenTheDurationIsZeroOrTheAnimatorSnaps() {
  Animator animator;
  Expect(animator.ShownPlace(1, 0.0, kStart, 0) == 0.0);
  Expect(animator.ShownPlace(1, 1.0, kStart + kMs, 0) == 1.0);
  Expect(!animator.Running(kStart + kMs));
  Expect(animator.ShownPlace(2, 0.0, kStart, 120) == 0.0);
  Expect(animator.ShownPlace(2, 1.0, kStart + kMs, 120) == 0.0);
  animator.Snap();
  Expect(animator.ShownPlace(2, 1.0, kStart + 2 * kMs, 120) == 1.0);
  Expect(!animator.Running(kStart + 2 * kMs));
}

// Covers: system-settings R11: a node that is gone has no place track (a
// switch's knob has one).
void TestARemovedNodeLosesItsPlaceTrack() {
  Rig rig;
  rig.Box(1, "", 255);
  rig.Commit(kStart);
  Expect(rig.Motion().ShownPlace(1, 0.0, kStart, 120) == 0.0);
  Expect(rig.Motion().ShownPlace(1, 1.0, kStart + kMs, 120) == 0.0);
  Expect(rig.Motion().Running(kStart + kMs));
  rig.Remove(1);
  rig.Commit(kStart + 2 * kMs);
  Expect(!rig.Motion().Running(kStart + 2 * kMs));
}

void TestSnapJumpsEveryTransitionAndStateToItsEndAndKeepsAnimations() {
  Rig rig;
  rig.Box(1, "#ff0000", 255);
  rig.Box(2, "", 255);
  rig.Transition(1, Property::kFill, "100");
  rig.Animate(2, Property::kOpacity, "0", "100", "1000", 0);
  rig.Commit(kStart);
  rig.Box(1, "#0000ff", 255);
  rig.Commit(kStart);
  const Colour first{.red = 0, .green = 0, .blue = 0, .alpha = 255};
  const Colour second{.red = 100, .green = 100, .blue = 100, .alpha = 255};
  Expect(rig.Motion().ShownColour(7, 0, first, kStart, 120) == first);
  Expect(rig.Motion().ShownColour(7, 0, second, kStart, 120) == first);
  Expect(rig.Fill(kStart + 10 * kMs, kBlue).has_value());
  rig.Motion().Snap();
  Expect(!rig.Fill(kStart + 10 * kMs, kBlue).has_value());
  Expect(rig.Motion().ShownColour(7, 0, second, kStart + kMs, 120) == second);
  Expect(rig.Motion().Running(kStart + 10 * kMs));
  Expect(rig.Motion()
             .Shown(2, Property::kOpacity, 255.0, kStart + 500 * kMs)
             .has_value());
}

void TestNothingRunsOnAnAnimatorThatWasToldNothing() {
  const Animator animator;
  Expect(!animator.Running(0));
  Expect(!animator.Shown(1, Property::kFill, kRed, 0, {}).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEasingsAreCssCubicBeziers();
  TestColoursMixChannelByChannelAlphaIncluded();
  TestAChangeWithATransitionMovesFromWhatWasShown();
  TestAChangeWithNoTransitionIsShownAtOnce();
  TestATransitionOfDurationZeroIsShownAtOnce();
  TestAChangeDuringATransitionStartsFromTheColourShown();
  TestATransitionEasesByItsEasing();
  TestATransitionOfOpacityMovesAsANumber();
  TestAnAnimationRunsFromToOverItsDurationAndThenShowsTheCommittedValue();
  TestAnAnimationRepeatsItsRunsAndAlternatesBackwards();
  TestAnAnimationOfRepeatZeroNeverEnds();
  TestAnAnimationOfDurationZeroEndsAtTheCommitThatAddsIt();
  TestAnotherAnimationOfTheSamePropertyReplacesIt();
  TestStopAnimationEndsItAndShowsTheCommittedValueAtOnce();
  TestARemovedNodesMotionEnds();
  TestACommitDuringAnAnimationIsShownOnlyAfterItEndsWithNoTransition();
  TestAnOffsetsEndsAreResolvedFromTheLatestLayoutAtEachFrame();
  TestAnOffsetsEndsMayMixUnitsAndPercentages();
  TestATransitionOfAnOffsetMovesFromTheCommittedOffsetToTheNewOne();
  TestAControlsStateColoursMoveOverTheDurationEasedOut();
  TestASwitchsKnobPlaceMovesOverTheDurationEasedOut();
  TestASwitchsKnobJumpsWhenTheDurationIsZeroOrTheAnimatorSnaps();
  TestARemovedNodeLosesItsPlaceTrack();
  TestSnapJumpsEveryTransitionAndStateToItsEndAndKeepsAnimations();
  TestNothingRunsOnAnAnimatorThatWasToldNothing();
  return check_status();
}
