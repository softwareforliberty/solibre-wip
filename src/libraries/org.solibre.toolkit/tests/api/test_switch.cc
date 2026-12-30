// Covers: system-settings R14, R28, R31, R32
//
// The switch through the public API: its default look (a row of the text and
// the switch node), role and label, each setter, the flips that reach
// `OnFlipped` only when they change what the switch shows, and `SetOn` sending
// the latest serial heard as `seen`.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/switch.h"

// The numbers are ids and serials: the row is node 1, its text 2, the switch 3.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Error;
using solibre::toolkit::Switch;
// jscpd:ignore-end
// jscpd:ignore-start (each file names the harness symbols it uses)
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kRow = 1;
constexpr std::uint32_t kText = 2;
constexpr std::uint32_t kTrack = 3;

// The user's flip of the switch node `flipped` to on, as its `nth` flip.
app::Flipped FlippedOn(std::uint32_t nth, std::uint32_t flipped = kTrack) {
  return app::Flipped{.window = 1, .node = flipped, .serial = nth, .on = true};
}

// The same flip, to off.
app::Flipped FlippedOff(std::uint32_t nth, std::uint32_t flipped = kTrack) {
  app::Flipped flip = FlippedOn(nth, flipped);
  flip.on = false;
  return flip;
}

void TestASwitchIsARowOfItsTextAndTheSwitchNode() {
  Harness harness;
  const Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  Expect(!flipper.IsOn());

  Expect(harness.Run() == 1);

  const auto row = LastFor<app::SetBox>(harness.Platform(), kRow);
  Expect(row.direction == app::Direction::kRow);
  Expect(row.gap == "card.gap");
  Expect(row.align == app::Align::kCentre);
  const auto text = LastFor<app::SetText>(harness.Platform(), kText);
  Expect(text.text == "Dark mode");
  Expect(text.font == "font.body" && text.colour == "text.body");
  Expect(text.item.grow == 1);
  const auto track = LastFor<app::SetSwitch>(harness.Platform(), kTrack);
  Expect(track.item.role == "switch" && track.item.label == "Dark mode");
  Expect(track.item.width == 40 && track.item.height == 24);
  Expect(!track.on && track.item.enabled && track.seen == 0);
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 3);
  Expect(adds.at(1).parent == kRow && adds.at(1).kind == app::NodeKind::kText);
  Expect(adds.at(2).parent == kRow &&
         adds.at(2).kind == app::NodeKind::kSwitch);
}

void TestTheSettersSendTheValuesOfTheInterface() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  Expect(flipper.SetText("Night").has_value());
  Expect(flipper.SetOn(true).has_value());
  Expect(flipper.IsOn());
  Expect(flipper.SetEnabled(false).has_value());
  Expect(Is(flipper.SetText(std::string(4097, 'a')), Error::kTextTooLong));

  Expect(harness.Run() == 1);

  const auto track = LastFor<app::SetSwitch>(harness.Platform(), kTrack);
  Expect(track.on && track.item.enabled);
  Expect(!LastFor<app::SetBox>(harness.Platform(), kRow).item.enabled);
  Expect(track.item.label == "Night");
  Expect(LastFor<app::SetText>(harness.Platform(), kText).text == "Night");
}

void TestAFlipThatChangesTheSwitchCallsTheHandlerOnce() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  std::vector<bool> flips;
  flipper.OnFlipped([&flips](bool on) { flips.push_back(on); });

  Expect(harness.Run({Messages(FlippedOn(1)), Messages(FlippedOn(2)),
                      Messages(FlippedOff(3))}) == 1);

  Expect(flips == (std::vector<bool>{true, false}));
  Expect(!flipper.IsOn());
  // Nothing of the worker's flips is sent back.
  Expect(SentOf<app::SetSwitch>(harness.Platform()).size() == 1);
}

void TestTheHandlerSeesTheNewStateInIsOn() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  bool seen_on = false;
  flipper.OnFlipped(
      [&flipper, &seen_on](bool on) { seen_on = on && flipper.IsOn(); });

  Expect(harness.Run({Messages(FlippedOn(1))}) == 1);

  Expect(seen_on);
}

void TestSetOnAfterAFlipSendsTheLatestSerialAsSeen() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  flipper.OnFlipped(
      [&flipper](bool) { Expect(flipper.SetOn(false).has_value()); });

  Expect(harness.Run({Messages(FlippedOn(4))}) == 1);

  const auto sets = SentOf<app::SetSwitch>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(!sets.at(1).on && sets.at(1).seen == 4);
}

void TestAFlipToTheStateTheAppSetCallsNoHandler() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  Expect(flipper.SetOn(true).has_value());
  int calls = 0;
  flipper.OnFlipped([&calls](bool) { ++calls; });

  Expect(harness.Run({Messages(FlippedOn(6))}) == 1);

  Expect(calls == 0);
  Expect(flipper.IsOn());
}

void TestASwitchNeedsNoHandlerToTakeAFlip() {
  Harness harness;
  const Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));

  Expect(harness.Run({Messages(FlippedOn(1))}) == 1);

  Expect(flipper.IsOn());
}

void TestASwitchInAButtonIsRefusedAsAControl() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Menu"));

  Expect(Is(button.SetContent(std::make_unique<Switch>(std::string("x"))),
            Error::kControlUnderButton));
}

// Covers: system-settings R32: of the flips of one switch that wait when the
// toolkit reads, only the last is handled, and its serial is the one sent.
void TestOnlyTheLastOfTheFlipsThatWaitIsHandled() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  std::vector<bool> flips;
  flipper.OnFlipped([&flipper, &flips](bool on) {
    flips.push_back(on);
    Expect(flipper.SetOn(on).has_value());
  });

  Expect(harness.Run({Messages(FlippedOn(1), FlippedOff(2), FlippedOn(3))}) ==
         1);

  Expect(flips == std::vector<bool>{true});
  const auto sets = SentOf<app::SetSwitch>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).on && sets.at(1).seen == 3);
}

void TestAStoppedAppThatEndsWhereItBeganHandlesNoFlip() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  int calls = 0;
  flipper.OnFlipped([&calls](bool) { ++calls; });

  Expect(harness.Run({Messages(FlippedOn(1), FlippedOff(2))}) == 1);

  Expect(calls == 0);
  Expect(!flipper.IsOn());
}

void TestTheFlipsOfTwoSwitchesAreHandledApart() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto first = box.Add(std::make_unique<Switch>(std::string("One")));
  auto second = box.Add(std::make_unique<Switch>(std::string("Two")));
  Expect(first.has_value() && second.has_value());
  std::vector<bool> heard;
  static_cast<Switch &>(first->get()).OnFlipped([&heard](bool) {
    heard.push_back(true);
  });
  static_cast<Switch &>(second->get()).OnFlipped([&heard](bool) {
    heard.push_back(false);
  });

  // The first switch's track is node 4, the second's node 7.
  Expect(harness.Run({Messages(FlippedOn(1, 4), FlippedOn(1, 7),
                               FlippedOff(2, 4), FlippedOn(3, 4))}) == 1);

  Expect(heard == (std::vector<bool>{false, true}));
}

// Covers: toolkit-polish R55: the setting is the switch node's, which takes
// the focus; the row and the text keep theirs, and it is on until turned off.
void TestTheFocusRingSettingIsSentOnTheSwitchNode() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  Expect(flipper.HasFocusRing());
  Expect(flipper.SetFocusRing(false).has_value());
  Expect(!flipper.HasFocusRing());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetSwitch>(harness.Platform(), kTrack).item.focus_ring);
  Expect(LastFor<app::SetBox>(harness.Platform(), kRow).item.focus_ring);
  Expect(LastFor<app::SetText>(harness.Platform(), kText).item.focus_ring);
}

void TestTurningTheFocusRingBackOnSendsItOnTheSwitchNode() {
  Harness harness;
  Switch &flipper = ContentOf<Switch>(harness, std::string("Dark mode"));
  Expect(flipper.SetFocusRing(false).has_value());
  flipper.OnFlipped([&flipper](bool /*on*/) {
    Expect(flipper.SetFocusRing(true).has_value());
  });

  Expect(harness.Run({Messages(FlippedOn(1))}) == 1);

  Expect(flipper.HasFocusRing());
  const auto sets = SentOf<app::SetSwitch>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(!sets.at(0).item.focus_ring && sets.at(1).item.focus_ring);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestTheFocusRingSettingIsSentOnTheSwitchNode();
  TestTurningTheFocusRingBackOnSendsItOnTheSwitchNode();
  TestASwitchIsARowOfItsTextAndTheSwitchNode();
  TestTheSettersSendTheValuesOfTheInterface();
  TestAFlipThatChangesTheSwitchCallsTheHandlerOnce();
  TestTheHandlerSeesTheNewStateInIsOn();
  TestSetOnAfterAFlipSendsTheLatestSerialAsSeen();
  TestAFlipToTheStateTheAppSetCallsNoHandler();
  TestASwitchNeedsNoHandlerToTakeAFlip();
  TestASwitchInAButtonIsRefusedAsAControl();
  TestOnlyTheLastOfTheFlipsThatWaitIsHandled();
  TestAStoppedAppThatEndsWhereItBeganHandlesNoFlip();
  TestTheFlipsOfTwoSwitchesAreHandledApart();
  return check_status();
}
