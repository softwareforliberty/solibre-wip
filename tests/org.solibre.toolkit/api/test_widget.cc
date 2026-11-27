// Covers: toolkit-demo R27, R43, R44, R51, R52, R56
//
// What every widget offers, through a box: each item setter sends the value
// the interface takes, and a value outside its range, or one that breaks a rule
// of the scene, gives its error and changes and sends nothing.
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are the interface's values and ranges.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AlignSelf;
using solibre::toolkit::Animation;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::Box;
using solibre::toolkit::Duration;
using solibre::toolkit::Easing;
using solibre::toolkit::Error;
using solibre::toolkit::Keyframe;
using solibre::toolkit::Length;
using solibre::toolkit::Offset;
// jscpd:ignore-end
using solibre::toolkit::Property;
using solibre::toolkit::Size;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::SentOf;
using std::chrono::milliseconds;

// A box that is the content of the harness's window, node 1.
constexpr std::uint32_t kBoxNode = 1;

Box &Content(Harness &harness) {
  auto content = harness.MakeWindow().SetContent(std::make_unique<Box>());
  Expect(content.has_value());
  return content->get();
}

bool Is(const auto &result, Error error) {
  return !result.has_value() && result.error() == error;
}

void TestAWidgetHasTheRoleOfAGroupAndNoLabelUntilSet() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetLabel("Settings").has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), kBoxNode);
  Expect(set.item.role == "group");
  Expect(set.item.label == "Settings");
}

void TestTheItemSettersSendTheValuesOfTheInterface() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetPosition(10, 20).has_value());
  Expect(box.SetWidth(Length::Units(300)).has_value());
  Expect(box.SetHeight(Length::Auto()).has_value());
  Expect(box.SetMinSize(Size{40, 50}).has_value());
  Expect(box.SetMaxSize(Length::Units(400), Length::Auto()).has_value());
  Expect(box.SetGrow(3).has_value());
  Expect(box.SetShrink(0).has_value());
  Expect(box.SetAlignSelf(AlignSelf::kCentre).has_value());
  Expect(box.SetOpacity(128).has_value());
  Expect(box.SetOffset(Offset::Percent(30), Offset::Units(-4.5)).has_value());

  Expect(harness.Run() == 1);

  const auto item = LastFor<app::SetBox>(harness.Platform(), kBoxNode).item;
  Expect(item.x == 10 && item.y == 20);
  Expect(item.width == 300 && item.height == -1);
  Expect(item.min_width == 40 && item.min_height == 50);
  Expect(item.max_width == 400 && item.max_height == -1);
  Expect(item.grow == 3 && item.shrink == 0);
  Expect(item.align_self == app::AlignSelf::kCentre);
  Expect(item.opacity == 128);
  Expect(item.offset_x == "30%" && item.offset_y == "-4.5");
}

void TestAValueOutsideItsRangeIsRefusedAndNothingChanges() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetGrow(2).has_value());

  Expect(Is(box.SetPosition(-1, 0), Error::kOutOfRange));
  Expect(Is(box.SetPosition(0, 8193), Error::kOutOfRange));
  Expect(Is(box.SetWidth(Length::Units(8193)), Error::kOutOfRange));
  Expect(Is(box.SetHeight(Length::Units(-2)), Error::kOutOfRange));
  Expect(Is(box.SetMinSize(Size{-1, 0}), Error::kOutOfRange));
  Expect(Is(box.SetMaxSize(Length::Units(9000), Length::Auto()),
            Error::kOutOfRange));
  Expect(Is(box.SetGrow(1001), Error::kOutOfRange));
  Expect(Is(box.SetShrink(-1), Error::kOutOfRange));
  Expect(Is(box.SetOpacity(256), Error::kOutOfRange));
  Expect(Is(box.SetOffset(Offset::Units(9000), Offset::Units(0)),
            Error::kOutOfRange));
  Expect(Is(box.SetOffset(Offset::Percent(101), Offset::Units(0)),
            Error::kOutOfRange));
  Expect(Is(box.SetLabel(std::string(257, 'a')), Error::kTextTooLong));

  Expect(harness.Run() == 1);

  const auto item = LastFor<app::SetBox>(harness.Platform(), kBoxNode).item;
  Expect(item.grow == 2);
  Expect(item.x == 0 && item.opacity == 255);
  Expect(item.label.empty());
}

void TestAMaximumBelowTheMinimumIsRefused() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetMinSize(Size{100, 100}).has_value());

  Expect(Is(box.SetMaxSize(Length::Units(50), Length::Auto()),
            Error::kMaximumBelowMinimum));
  Expect(Is(box.SetMaxSize(Length::Auto(), Length::Units(99)),
            Error::kMaximumBelowMinimum));
  Expect(box.SetMaxSize(Length::Units(100), Length::Units(100)).has_value());
  Expect(Is(box.SetMinSize(Size{101, 0}), Error::kMaximumBelowMinimum));

  Expect(harness.Run() == 1);
  const auto item = LastFor<app::SetBox>(harness.Platform(), kBoxNode).item;
  Expect(item.max_width == 100 && item.min_width == 100);
}

void TestATransitionIsSentOnceAndReplacesTheLastOfItsProperty() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetTransition(Property::kFill, Duration::Role("motion.fade"),
                           Easing::kEaseOut)
             .has_value());
  Expect(box.SetTransition(Property::kOpacity,
                           Duration::Milliseconds(milliseconds{250}),
                           Easing::kLinear)
             .has_value());
  Expect(box.SetTransition(Property::kFill,
                           Duration::Milliseconds(milliseconds{100}),
                           Easing::kEaseIn)
             .has_value());

  Expect(harness.Run() == 1);

  const auto transitions = SentOf<app::SetTransition>(harness.Platform());
  Expect(transitions.size() == 2);
  Expect(transitions.at(0).property == app::Property::kOpacity);
  Expect(transitions.at(0).duration == "250");
  Expect(transitions.at(0).easing == app::Easing::kLinear);
  Expect(transitions.at(1).property == app::Property::kFill);
  Expect(transitions.at(1).duration == "100");
  Expect(transitions.at(1).easing == app::Easing::kEaseIn);
  Expect(transitions.at(1).window == 1 && transitions.at(1).node == kBoxNode);
}

void TestARefusedMotionSendsNothing() {
  Harness harness;
  Box &box = Content(harness);

  Expect(Is(box.SetTransition(Property::kFill,
                              Duration::Milliseconds(milliseconds{10001}),
                              Easing::kLinear),
            Error::kOutOfRange));
  Animation animation;
  animation.from = Keyframe::Opacity(0);
  animation.to = Keyframe::Colour("#fff");
  animation.duration = Duration::Role("motion.fade");
  Expect(Is(box.Animate(Property::kOpacity, animation), Error::kOutOfRange));
  animation.to = Keyframe::Opacity(255);
  animation.repeat = 1001;
  Expect(Is(box.Animate(Property::kOpacity, animation), Error::kOutOfRange));
  animation.repeat = 0;
  animation.duration = Duration::Milliseconds(milliseconds{-1});
  Expect(Is(box.Animate(Property::kOpacity, animation), Error::kOutOfRange));

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::SetTransition>() == 0);
  Expect(harness.Platform().Count<app::Animate>() == 0);
}

void TestAnAnimationIsSentAndStopped() {
  Harness harness;
  Box &box = Content(harness);
  Animation animation;
  animation.from = Keyframe::At(Offset::Percent(0), Offset::Units(0));
  animation.to = Keyframe::At(Offset::Percent(70), Offset::Units(0));
  animation.duration = Duration::Role("motion.progress");
  animation.easing = Easing::kEaseInOut;
  animation.repeat = 5;
  animation.alternate = true;
  Expect(box.Animate(Property::kOffset, animation).has_value());
  // A stop of what the worker was told of goes in a later transaction.
  harness.App().Post([&box, &harness] {
    harness.App().Post(
        [&box] { Expect(box.StopAnimation(Property::kOffset).has_value()); });
  });

  Expect(harness.Run({solibre::toolkit::testing::Messages({}),
                      solibre::toolkit::testing::Messages({})}) == 1);

  const auto animates = SentOf<app::Animate>(harness.Platform());
  Expect(animates.size() == 1);
  Expect(animates.at(0).property == app::Property::kOffset);
  Expect(animates.at(0).from == "0% 0" && animates.at(0).to == "70% 0");
  Expect(animates.at(0).duration == "motion.progress");
  Expect(animates.at(0).easing == app::Easing::kEaseInOut);
  Expect(animates.at(0).repeat == 5 && animates.at(0).alternate);
  const auto stops = SentOf<app::StopAnimation>(harness.Platform());
  Expect(stops.size() == 1);
  Expect(stops.at(0).property == app::Property::kOffset);
}

void TestMoreMotionsThanTheWindowAllowsAreRefused() {
  Harness harness;
  Box &box = Content(harness);
  Animation animation;
  animation.from = Keyframe::Opacity(0);
  animation.to = Keyframe::Opacity(255);
  animation.duration = Duration::Role("motion.fade");
  // The window holds 256 transitions and animations, this one among them.
  Expect(box.Animate(Property::kOpacity, animation).has_value());
  for (int i = 0; i < 300; ++i) {
    auto child = box.Add(std::make_unique<Box>());
    Expect(child.has_value());
    const auto set = child->get().Animate(Property::kOpacity, animation);
    Expect(set.has_value() == (i < 255));
    if (!set) {
      Expect(set.error() == Error::kTooManyMotions);
    }
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWidgetHasTheRoleOfAGroupAndNoLabelUntilSet();
  TestTheItemSettersSendTheValuesOfTheInterface();
  TestAValueOutsideItsRangeIsRefusedAndNothingChanges();
  TestAMaximumBelowTheMinimumIsRefused();
  TestATransitionIsSentOnceAndReplacesTheLastOfItsProperty();
  TestARefusedMotionSendsNothing();
  TestAnAnimationIsSentAndStopped();
  TestMoreMotionsThanTheWindowAllowsAreRefused();
  return check_status();
}
