// Covers: toolkit-parts R20, R28
//
// The status bar through the public API: its text along the bottom edge, a
// message in its place until cleared, replaced or its duration ends against
// the fake clock, the range of the duration, and the edge line along its top.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/status_bar.h"
// jscpd:ignore-end

// The numbers are ids, sizes and milliseconds: the bar is node 1, its row
// node 2 and its text node 3.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::StatusBar;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::milliseconds;
using std::chrono::seconds;
// jscpd:ignore-end

constexpr std::uint32_t kText = 3;

// Runs the loop once more over what the platform's script holds after a wait
// of `time`: the timers whose time has come run.
int RunAfter(Harness &harness, milliseconds time) {
  harness.Platform().Advance(time);
  harness.Platform().script.push_back(Messages());
  return harness.App().Run();
}

// Runs the loop's first turn: the handshake, then one empty wait.
int Begin(Harness &harness) {
  harness.Platform().script.push_back(solibre::toolkit::testing::Handshake());
  harness.Platform().script.push_back(Messages());
  return harness.App().Run();
}

std::string TextShown(Harness &harness) {
  return LastFor<app::SetText>(harness.Platform(), kText).text;
}

void TestAStatusBarIsARowTwentyFourHighOfItsText() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.SetText("12 items").has_value());

  Expect(harness.Run() == 1);

  const auto outer = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(outer.item.height == 24 && outer.direction == app::Direction::kColumn);
  const auto row = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(row.direction == app::Direction::kRow && row.item.grow == 1);
  Expect(row.container.padding_left == "8" &&
         row.container.padding_right == "8");
  Expect(row.container.padding_top == "0");
  Expect(row.align == app::Align::kCentre);
  const auto text = LastFor<app::SetText>(harness.Platform(), kText);
  Expect(text.text == "12 items");
  Expect(text.font == "font.body" && text.colour == "text.secondary");
  Expect(text.overflow == app::Overflow::kEllipsis && text.max_lines == 1);
  Expect(text.item.grow == 1);
}

void TestAMessageTakesTheTextsPlaceUntilItsDurationEnds() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.SetText("12 items").has_value());
  Expect(bar.ShowMessage("Copied", seconds{2}).has_value());
  Expect(Begin(harness) == 1);
  Expect(TextShown(harness) == "Copied");

  Expect(RunAfter(harness, milliseconds{1999}) == 1);
  Expect(TextShown(harness) == "Copied");
  Expect(RunAfter(harness, milliseconds{1}) == 1);
  Expect(TextShown(harness) == "12 items");
}

void TestAMessageWithNoDurationStaysUntilCleared() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.SetText("12 items").has_value());
  Expect(bar.ShowMessage("Working").has_value());
  Expect(Begin(harness) == 1);
  Expect(RunAfter(harness, std::chrono::hours{2}) == 1);
  Expect(TextShown(harness) == "Working");

  bar.ClearMessage();
  Expect(RunAfter(harness, milliseconds{0}) == 1);
  Expect(TextShown(harness) == "12 items");
}

void TestTheTextSetMeanwhileShowsOnceTheMessageGoes() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.ShowMessage("Copied", seconds{1}).has_value());
  Expect(bar.SetText("3 items").has_value());
  Expect(Begin(harness) == 1);
  Expect(TextShown(harness) == "Copied");

  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(TextShown(harness) == "3 items");
}

void TestALaterMessageRestartsTheDuration() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.ShowMessage("One", seconds{1}).has_value());
  Expect(Begin(harness) == 1);
  harness.Platform().Advance(milliseconds{600});
  Expect(bar.ShowMessage("Two", seconds{1}).has_value());

  // The first message's time has come; the second's has not.
  Expect(RunAfter(harness, milliseconds{500}) == 1);
  Expect(TextShown(harness) == "Two");
  Expect(RunAfter(harness, milliseconds{500}) == 1);
  Expect(TextShown(harness).empty());
}

void TestADurationOutOfRangeShowsNothingNew() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.SetText("text").has_value());
  Expect(Is(bar.ShowMessage("Msg", milliseconds{99}), Error::kOutOfRange));
  Expect(Is(bar.ShowMessage("Msg", seconds{3601}), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(TextShown(harness) == "text");
}

void TestATimerThatOutlivesTheBarDoesNothing() {
  Harness harness;
  auto &window = harness.MakeWindow();
  auto content = window.SetContent(std::make_unique<StatusBar>(harness.App()));
  Expect(content.has_value());
  Expect(content->get().ShowMessage("Copied", seconds{1}).has_value());
  Expect(window.SetContent(std::make_unique<Label>("Other")).has_value());
  Expect(Begin(harness) == 1);

  Expect(RunAfter(harness, seconds{2}) == 1);
}

void TestTheEdgeLineIsASeparatorAlongTheTop() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(bar.SetEdgeLine(true).has_value());
  Expect(bar.SetEdgeLine(true).has_value());

  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::NodeAdd>(harness.Platform());
  Expect(sent.size() == 5);
  // The separator, a box of its line, is the outer box's child before the row
  // (node 2), so it is sent first.
  Expect(sent.at(1).node == 4 && sent.at(1).parent == 1);
  Expect(sent.at(2).node == 5 && sent.at(2).parent == 4);
  Expect(sent.at(3).node == 2 && sent.at(3).parent == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 5).container.fill ==
         "separator");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAStatusBarIsARowTwentyFourHighOfItsText();
  TestAMessageTakesTheTextsPlaceUntilItsDurationEnds();
  TestAMessageWithNoDurationStaysUntilCleared();
  TestTheTextSetMeanwhileShowsOnceTheMessageGoes();
  TestALaterMessageRestartsTheDuration();
  TestADurationOutOfRangeShowsNothingNew();
  TestATimerThatOutlivesTheBarDoesNothing();
  TestTheEdgeLineIsASeparatorAlongTheTop();
  return check_status();
}
