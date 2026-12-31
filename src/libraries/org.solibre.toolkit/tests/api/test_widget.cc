// Covers: toolkit-demo R27, R43, R44, R51, R52, R56; toolkit-parts R28;
// toolkit-showcase R34, R47
//
// What every widget offers, through a box: each item setter sends the value
// the interface takes, and a value outside its range, or one that breaks a rule
// of the scene, gives its error and changes and sends nothing.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/parts.h"
#include "api/testing.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/switch.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are the interface's values and ranges.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AlignSelf;
using solibre::toolkit::Animation;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Duration;
using solibre::toolkit::Easing;
using solibre::toolkit::Error;
using solibre::toolkit::Keyframe;
using solibre::toolkit::Length;
using solibre::toolkit::Offset;
using solibre::toolkit::Orientation;
using solibre::toolkit::Property;
using solibre::toolkit::Row;
using solibre::toolkit::Separator;
using solibre::toolkit::Size;
using solibre::toolkit::Switch;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::ClassesIn;
using solibre::toolkit::detail::Parts;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::ExpectOffsetSweep;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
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

void TestAWidgetHasTheRoleOfAGroupAndNoLabelUntilSet() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetLabel("Settings").has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), kBoxNode);
  Expect(set.item.role == "group");
  Expect(set.item.label == "Settings");
}

// Covers: basic-widgets R29: the app's label goes to the widget's name node,
// and not to its root, where one is set.
void TestALabelGoesToTheWidgetsNameNode() {
  Harness harness;
  Box &box = Content(harness);
  auto part = box.Add(std::make_unique<Box>());
  Expect(part.has_value());
  Parts::Node(box).SetNameNode(Parts::Node(part->get()).State());

  Expect(box.SetLabel("Settings").has_value());

  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), kBoxNode + 1).item.label ==
         "Settings");
  Expect(LastFor<app::SetBox>(harness.Platform(), kBoxNode).item.label.empty());
}

// Covers: basic-widgets R29: a widget with an input node of its own, such as a
// switch, is still named on its root.
void TestASwitchsLabelStaysOnItsRow() {
  Harness harness;
  auto &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));

  Expect(flipper.SetLabel("Night").has_value());

  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), kBoxNode).item.label ==
         "Night");
  Expect(LastFor<app::SetSwitch>(harness.Platform(), kBoxNode + 2).item.label ==
         "Dark mode");
}

void TestTheItemSettersSendTheValuesOfTheInterface() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetPosition(10, 20).has_value());
  Expect(box.SetWidth(Length::Units(300)).has_value());
  Expect(box.SetHeight(Length::Auto()).has_value());
  Expect(box.SetMinSize(Size{.width = 40, .height = 50}).has_value());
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
  Expect(Is(box.SetPosition(0, 32769), Error::kOutOfRange));
  Expect(Is(box.SetWidth(Length::Units(32769)), Error::kOutOfRange));
  Expect(Is(box.SetHeight(Length::Units(-2)), Error::kOutOfRange));
  Expect(Is(box.SetWidth(Length::Units(-1)), Error::kOutOfRange));
  Expect(
      Is(box.SetMinSize(Size{.width = -1, .height = 0}), Error::kOutOfRange));
  Expect(Is(box.SetMaxSize(Length::Units(32769), Length::Auto()),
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
  Expect(box.SetMinSize(Size{.width = 100, .height = 100}).has_value());

  Expect(Is(box.SetMaxSize(Length::Units(50), Length::Auto()),
            Error::kMaximumBelowMinimum));
  Expect(Is(box.SetMaxSize(Length::Auto(), Length::Units(99)),
            Error::kMaximumBelowMinimum));
  Expect(box.SetMaxSize(Length::Units(100), Length::Units(100)).has_value());
  Expect(Is(box.SetMinSize(Size{.width = 101, .height = 0}),
            Error::kMaximumBelowMinimum));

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

  Expect(harness.Run({solibre::toolkit::testing::Messages(),
                      solibre::toolkit::testing::Messages()}) == 1);

  const auto animates = SentOf<app::Animate>(harness.Platform());
  Expect(animates.size() == 1);
  ExpectOffsetSweep(animates.at(0), 5);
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

// jscpd:ignore-start (the separator tests check the same boxes; these two
// are for the mutation of the looks)
// The look of a widget that has a line along one axis: a separator's outer box
// is one unit across, along its axis, and its line grows along the other.
void TestAHorizontalSeparatorIsALineOneUnitHigh() {
  Harness harness;
  (void)ContentOf<Separator>(harness, Orientation::kHorizontal);

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), kBoxNode);
  Expect(outer.direction == app::Direction::kRow);
  Expect(outer.item.height == 1 && outer.item.width == -1);
  const auto line = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(line.item.grow == 1 && line.item.width == 0 && line.item.height == -1);
}

void TestAVerticalSeparatorIsALineOneUnitWide() {
  Harness harness;
  (void)ContentOf<Separator>(harness, Orientation::kVertical);

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), kBoxNode);
  Expect(outer.direction == app::Direction::kColumn);
  Expect(outer.item.width == 1 && outer.item.height == -1);
  const auto line = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(line.item.grow == 1 && line.item.height == 0 && line.item.width == -1);
}
// jscpd:ignore-end

// Runs the harness's window and gives the text of each `set-tooltip` it sent.
std::vector<std::string> TooltipTextsSent(Harness &harness) {
  Expect(harness.Run() == 1);
  std::vector<std::string> texts;
  for (const auto &tip : SentOf<app::SetTooltip>(harness.Platform())) {
    texts.push_back(tip.text);
  }
  return texts;
}

// Covers: toolkit-showcase R47: the tooltip is sent with the node, as the text
// of `set-tooltip`, which is also the node's accessible description.
void TestATooltipIsSentWithTheNodeAsItsDescription() {
  Harness harness;
  Box &box = Content(harness);
  Expect(!box.Tooltip().has_value());
  Expect(box.SetTooltip(std::string("Tooltips show after a short pause."))
             .has_value());
  Expect(box.Tooltip() == "Tooltips show after a short pause.");

  Expect(harness.Run() == 1);

  const auto tooltips = SentOf<app::SetTooltip>(harness.Platform());
  Expect(tooltips.size() == 1);
  Expect(tooltips.at(0).node == kBoxNode);
  Expect(tooltips.at(0).text == "Tooltips show after a short pause.");
  Expect(tooltips.at(0).beside == -1);
}

// Covers: toolkit-showcase R47: an empty text or one of over 255 bytes is
// refused as out of range, changing and sending nothing.
void TestAnEmptyOrTooLongTooltipIsRefusedAndSendsNothing() {
  Harness harness;
  Box &box = Content(harness);

  Expect(Is(box.SetTooltip(std::string()), Error::kOutOfRange));
  Expect(Is(box.SetTooltip(std::string(256, 'a')), Error::kOutOfRange));
  Expect(!box.Tooltip().has_value());
  Expect(box.SetTooltip(std::string(255, 'a')).has_value());
  Expect(Is(box.SetTooltip(std::string(256, 'b')), Error::kOutOfRange));
  Expect(box.Tooltip() == std::string(255, 'a'));

  Expect(TooltipTextsSent(harness) ==
         std::vector<std::string>{std::string(255, 'a')});
}

// Covers: toolkit-showcase R47: setting none removes the tooltip, which the
// worker is told as an empty text; a widget that never had one is sent none.
void TestSettingNoTooltipRemovesIt() {
  Harness harness;
  Box &box = Content(harness);
  Expect(box.SetTooltip(std::nullopt).has_value());
  Expect(box.SetTooltip(std::string("Hi")).has_value());
  Expect(box.SetTooltip(std::nullopt).has_value());
  Expect(!box.Tooltip().has_value());

  Expect(TooltipTextsSent(harness) == std::vector<std::string>{""});
}

// Covers: toolkit-showcase R17, R47: a tooltip given the widget it shows beside
// names that widget's node in `set-tooltip`, and one given none names none.
void TestATooltipBesideAWidgetNamesItsNode() {
  Harness harness;
  Box &box = Content(harness);
  const auto row = box.Add(std::make_unique<Row>());
  Expect(row.has_value());
  const auto column = box.Add(std::make_unique<Column>());
  Expect(column.has_value());
  Expect(solibre::toolkit::detail::Parts::Tooltip(row->get(), "Beside", &box)
             .has_value());
  Expect(solibre::toolkit::detail::Parts::Tooltip(column->get(), "Below")
             .has_value());

  Expect(harness.Run() == 1);

  const auto tooltips = SentOf<app::SetTooltip>(harness.Platform());
  Expect(tooltips.size() == 2);
  Expect(tooltips.at(0).text == "Beside" &&
         std::cmp_equal(tooltips.at(0).beside, kBoxNode));
  Expect(tooltips.at(1).text == "Below" && tooltips.at(1).beside == -1);
}

// Covers: toolkit-showcase R34, R47: each widget names its class in its node,
// which the tests read.
void TestEachWidgetNamesItsClassInItsNode() {
  Harness harness;
  Box &box = Content(harness);
  Expect(ClassesIn(box) == (std::set<std::string>{"Box"}));
  const auto row = box.Add(std::make_unique<Row>());
  Expect(row.has_value());
  Expect(ClassesIn(row->get()) == (std::set<std::string>{"Row"}));
  const auto column = box.Add(std::make_unique<Column>());
  Expect(column.has_value());
  Expect(ClassesIn(column->get()) == (std::set<std::string>{"Column"}));
  const auto button = box.Add(std::make_unique<Button>("OK"));
  Expect(button.has_value());
  Expect(ClassesIn(button->get()) ==
         (std::set<std::string>{"Button", "Label"}));
  Expect(ClassesIn(box) ==
         (std::set<std::string>{"Box", "Row", "Column", "Button", "Label"}));
}

// Covers: toolkit-polish R1, R4: `SetEnabled` is the widget's own setting,
// sent once on its node, and what is set on a widget below it stays.
void TestSetEnabledIsTheOwnSettingAndSendsOneRecordOnTheNode() {
  Harness harness;
  Box &box = Content(harness);
  const auto button = box.Add(std::make_unique<Button>("OK"));
  Expect(button.has_value());
  Expect(box.IsEnabled() && box.IsEnabledInWindow());
  Expect(box.SetEnabled(false).has_value());
  Expect(box.SetEnabled(true).has_value());
  Expect(box.SetEnabled(false).has_value());
  Expect(!box.IsEnabled() && !box.IsEnabledInWindow());
  Expect(button->get().IsEnabled() && !button->get().IsEnabledInWindow());

  Expect(harness.Run() == 1);

  std::size_t records = 0;
  for (const auto &sent : SentOf<app::SetBox>(harness.Platform())) {
    records += sent.node == kBoxNode ? 1 : 0;
  }
  Expect(records == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), kBoxNode).item.enabled);
  Expect(
      LastFor<app::SetButton>(harness.Platform(), kBoxNode + 1).item.enabled);
}

// Covers: toolkit-polish R4: a widget's own setting survives its ancestors
// being disabled and enabled again, and it is enabled in its window only
// when it and every ancestor are.
void TestAnOwnSettingSurvivesTheAncestorsBeingDisabledAndEnabled() {
  Harness harness;
  Box &box = Content(harness);
  const auto button = box.Add(std::make_unique<Button>("OK"));
  Expect(button.has_value());
  Widget &inner = button->get();
  Expect(inner.SetEnabled(false).has_value());
  Expect(box.SetEnabled(false).has_value());
  Expect(box.SetEnabled(true).has_value());
  Expect(!inner.IsEnabled() && !inner.IsEnabledInWindow());
  Expect(inner.SetEnabled(true).has_value());
  Expect(inner.IsEnabled() && inner.IsEnabledInWindow());
  Expect(box.SetEnabled(false).has_value());
  Expect(inner.IsEnabled() && !inner.IsEnabledInWindow());
}
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAWidgetHasTheRoleOfAGroupAndNoLabelUntilSet();
  TestALabelGoesToTheWidgetsNameNode();
  TestASwitchsLabelStaysOnItsRow();
  TestTheItemSettersSendTheValuesOfTheInterface();
  TestAValueOutsideItsRangeIsRefusedAndNothingChanges();
  TestAMaximumBelowTheMinimumIsRefused();
  TestATransitionIsSentOnceAndReplacesTheLastOfItsProperty();
  TestARefusedMotionSendsNothing();
  TestAnAnimationIsSentAndStopped();
  TestMoreMotionsThanTheWindowAllowsAreRefused();
  TestAHorizontalSeparatorIsALineOneUnitHigh();
  TestAVerticalSeparatorIsALineOneUnitWide();
  TestATooltipIsSentWithTheNodeAsItsDescription();
  TestAnEmptyOrTooLongTooltipIsRefusedAndSendsNothing();
  TestSettingNoTooltipRemovesIt();
  TestATooltipBesideAWidgetNamesItsNode();
  TestEachWidgetNamesItsClassInItsNode();
  TestSetEnabledIsTheOwnSettingAndSendsOneRecordOnTheNode();
  TestAnOwnSettingSurvivesTheAncestorsBeingDisabledAndEnabled();
  return check_status();
}
