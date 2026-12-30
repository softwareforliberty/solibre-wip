// Covers: toolkit-parts R20, R28
//
// The status bar through the public API: its text along the bottom edge, a
// message in its place until cleared, replaced or its duration ends against
// the fake clock, the range of the duration, and the edge line along its top.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/core_access.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/status_bar.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are ids, sizes and milliseconds: the bar is node 1, its row
// node 2 and its text node 3.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::StatusBar;
using solibre::toolkit::StatusBarSize;
using solibre::toolkit::StatusBarStyle;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::milliseconds;
using std::chrono::seconds;
// jscpd:ignore-end

// A short bar's text, its one child.
constexpr std::uint32_t kText = 2;

// Runs the loop once more over what the platform's script holds after a wait
// of `time`: the timers whose time has come run.
int RunAfter(Harness &harness, milliseconds time) {
  harness.Platform().Advance(time);
  harness.Platform().script.push_back(Messages());
  return harness.App().Run();
}

// How many timers wait in the application's timer queue: the bars are its only
// users here.
std::size_t Waiting(Harness &harness) {
  return solibre::toolkit::detail::CoreAccess::TimersWaiting(harness.App());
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

// A short bar, made the way an app asks for one.
StatusBar &MakeShort(Harness &harness) {
  return ContentOf<StatusBar>(harness, harness.App(), StatusBarStyle::Short());
}

// A short bar that is the window's content, so the app can take it away.
StatusBar &MakeShortIn(Harness &harness, auto &window) {
  auto content = window.SetContent(
      std::make_unique<StatusBar>(harness.App(), StatusBarStyle::Short()));
  Expect(content.has_value());
  return content->get();
}

// Covers: toolkit-polish R26
void TestABarMadeWithNoStyleIsFullWidthAndSmall() {
  Harness harness;
  const StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());

  Expect(bar.Style().IsFullWidth());
  Expect(bar.Style().Size() == StatusBarSize::kSmall);
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).item.height == 22);
}

// Covers: toolkit-polish R26, R27, R45, R53
void TestAShortBarIsASmallBoxOverlaidAtItsParentsBottomLeadingCorner() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(!bar.Style().IsFullWidth());
  Expect(bar.Style().Size() == StatusBarSize::kSmall);
  Expect(bar.SetText("12 items").has_value());

  Expect(harness.Run() == 1);

  const auto box = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(box.item.height == 22 &&
         box.item.overlay == app::Overlay::kBottomStart);
  Expect(box.direction == app::Direction::kRow &&
         box.align == app::Align::kCentre);
  Expect(box.container.padding_left == "8" &&
         box.container.padding_right == "8");
  Expect(box.container.padding_top == "0");
  Expect(box.container.fill == "panel" && box.container.border == "line");
  Expect(box.container.border_width == 1 && box.container.radius == "6");
  // The border on its top and right edges, the curve at the corner they meet.
  Expect(box.container.border_edges == 3 && box.container.radius_corners == 2);
  const auto text = LastFor<app::SetText>(harness.Platform(), kText);
  Expect(text.text == "12 items");
  Expect(text.font == "font.body" && text.colour == "text.secondary");
  Expect(text.overflow == app::Overflow::kEllipsis && text.max_lines == 1);
}

// Covers: toolkit-polish R28
void TestAShortBarIsHiddenWhileItHasNeitherTextNorMessage() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).hidden);

  Expect(bar.SetText("Ready").has_value());
  Expect(harness.Run() == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), 1).hidden);

  Expect(bar.SetText("").has_value());
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).hidden);

  Expect(bar.ShowMessage("Copied").has_value());
  Expect(harness.Run() == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), 1).hidden);
}

// Covers: toolkit-polish R30, R33
void TestAShortBarRefusesWidgetsAndTheEdgeLine() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  auto label = std::make_unique<Label>("A");
  const Label &first = *label;

  Expect(Is(bar.Add(std::move(label)), Error::kOutOfRange));
  Expect(
      Is(bar.Insert(first, std::make_unique<Label>("B")), Error::kOutOfRange));
  Expect(Is(bar.SetEdgeLine(true), Error::kOutOfRange));
  Expect(Is(bar.SetEdgeLine(false), Error::kOutOfRange));
}

// Covers: toolkit-polish R33
void TestATextOverFourThousandNinetySixBytesIsRefusedAndNothingChanges() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);

  Expect(Is(bar.SetText(std::string(4097, 'a')), Error::kOutOfRange));
  Expect(bar.SetText(std::string(4096, 'a')).has_value());
  Expect(Is(bar.ShowMessage(std::string(4097, 'b')), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(TextShown(harness).size() == 4096);
}

void TestAMessageTakesTheTextsPlaceUntilItsDurationEnds() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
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
  StatusBar &bar = MakeShort(harness);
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
  StatusBar &bar = MakeShort(harness);
  Expect(bar.ShowMessage("Copied", seconds{1}).has_value());
  Expect(bar.SetText("3 items").has_value());
  Expect(Begin(harness) == 1);
  Expect(TextShown(harness) == "Copied");

  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(TextShown(harness) == "3 items");
}

void TestALaterMessageRestartsTheDuration() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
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
  StatusBar &bar = MakeShort(harness);
  Expect(bar.SetText("text").has_value());
  Expect(Is(bar.ShowMessage("Msg", milliseconds{99}), Error::kOutOfRange));
  Expect(Is(bar.ShowMessage("Msg", seconds{3601}), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(TextShown(harness) == "text");
}

// Covers: status-bar-timer-cancel R7
void TestDestroyingABarCancelsItsTimer() {
  Harness harness;
  auto &window = harness.MakeWindow();
  StatusBar &bar = MakeShortIn(harness, window);
  Expect(bar.ShowMessage("Copied", seconds{1}).has_value());
  Expect(Waiting(harness) == 1);
  Expect(window.SetContent(std::make_unique<Label>("Other")).has_value());
  Expect(Waiting(harness) == 0);
  Expect(Begin(harness) == 1);

  Expect(RunAfter(harness, seconds{2}) == 1);
}

// Covers: status-bar-timer-cancel R7
void TestATimerTakenOutToRunWhenTheBarGoesFindsTheBarGone() {
  Harness harness;
  auto &window = harness.MakeWindow();
  StatusBar &bar = MakeShortIn(harness, window);
  int later = 0;
  // Set first, so it runs first in the batch with the bar's timer, and takes
  // the bar away after that timer has been taken out of the queue.
  harness.App().After(seconds{1}, [&] {
    Expect(window.SetContent(std::make_unique<Label>("Other")).has_value());
  });
  harness.App().After(seconds{2}, [&later] { ++later; });
  Expect(bar.ShowMessage("Copied", seconds{1}).has_value());
  Expect(Begin(harness) == 1);

  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(Waiting(harness) == 1);
  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(later == 1);
}

// Covers: status-bar-timer-cancel R5, R6
void TestAnOldTimerRunningLeavesTheNewerOneAlone() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  // Set first, so it runs first in the batch with the bar's timer: it sets a
  // newer timer, and the clock moves past that timer's deadline, before the
  // bar's old timer runs.
  harness.App().After(seconds{1}, [&] {
    bar.ClearMessage();
    Expect(bar.ShowMessage("Newer", milliseconds{100}).has_value());
    harness.Platform().Advance(milliseconds{200});
  });
  Expect(bar.ShowMessage("Older", seconds{1}).has_value());
  Expect(Begin(harness) == 1);

  Expect(RunAfter(harness, seconds{1}) == 1);

  Expect(TextShown(harness).empty());
  Expect(Waiting(harness) == 0);
}

// The text nodes the app sent, in the order they were added.
std::vector<app::NodeAdd> TextNodes(Harness &harness) {
  std::vector<app::NodeAdd> texts;
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.kind == app::NodeKind::kText) {
      texts.push_back(add);
    }
  }
  return texts;
}

// Covers: toolkit-polish R29, R45
void TestAFullWidthBarSpansItsParentAndIsTwentyTwoOrThirtyTwoHigh() {
  Harness harness;
  const StatusBar &small = ContentOf<StatusBar>(harness, harness.App());
  Expect(small.Style().IsFullWidth());
  Expect(harness.Run() == 1);
  const auto box = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(box.item.align_self == app::AlignSelf::kStretch);
  Expect(box.container.fill.empty());
  Expect(box.item.height == 22);

  Harness other;
  const StatusBar &large = ContentOf<StatusBar>(
      other, other.App(), StatusBarStyle::FullWidth(StatusBarSize::kLarge));
  Expect(large.Style().Size() == StatusBarSize::kLarge);
  Expect(other.Run() == 1);
  Expect(LastFor<app::SetBox>(other.Platform(), 1).item.height == 32);
}

// Covers: toolkit-polish R30
void TestAFullWidthBarHoldsItsWidgetsInOrderAsAToolbarDoes() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  const auto first = bar.Add(std::make_unique<Label>("A"));
  auto last = bar.Add(std::make_unique<Label>("C"));
  Expect(first.has_value() && last.has_value());
  Expect(bar.Insert(last->get(), std::make_unique<Label>("B")).has_value());

  Expect(harness.Run() == 1);

  const auto texts = TextNodes(harness);
  Expect(texts.size() == 3);
  const auto row = LastFor<app::SetBox>(harness.Platform(), texts.at(0).parent);
  Expect(texts.at(1).parent == texts.at(0).parent &&
         texts.at(2).parent == texts.at(0).parent);
  Expect(LastFor<app::SetText>(harness.Platform(), texts.at(0).node).text ==
         "A");
  Expect(LastFor<app::SetText>(harness.Platform(), texts.at(1).node).text ==
         "B");
  Expect(LastFor<app::SetText>(harness.Platform(), texts.at(2).node).text ==
         "C");
  Expect(row.direction == app::Direction::kRow && row.gap == "8");
  Expect(row.container.padding_left == "8" &&
         row.container.padding_right == "8");
  Expect(row.container.padding_top == "0" && row.align == app::Align::kCentre);
}

// Covers: toolkit-polish R30
void TestARemovedWidgetIsGivenBackAndClearDestroysTheRest() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  auto first = bar.Add(std::make_unique<Label>("A"));
  Expect(bar.Add(std::make_unique<Label>("B")).has_value());
  Expect(first.has_value());

  auto removed = bar.Remove(first->get());
  Expect(removed.has_value());
  Expect(Is(bar.Remove(**removed), Error::kOutOfRange));
  bar.Clear();

  Expect(harness.Run() == 1);

  Expect(TextNodes(harness).empty());
}

// Covers: toolkit-polish R30
void TestABarWidgetTallerThanTheBarIsClippedToIt() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  // A button is 36 high, taller than the 22 of a small bar.
  Expect(bar.Add(std::make_unique<Button>("Tall")).has_value());

  Expect(harness.Run() == 1);

  const auto &box = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(box.container.clip);
  Expect(box.item.height == 22);
}

// Covers: toolkit-polish R29
void TestTheEdgeLineIsASeparatorAlongTheTopUntilTurnedOff() {
  Harness harness;
  (void)ContentOf<StatusBar>(harness, harness.App());

  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::NodeAdd>(harness.Platform());
  // The bar, the separator's box and its line, then the lane and its row:
  // the separator is along the top.
  Expect(sent.size() == 5);
  if (sent.size() < 5) {
    return;
  }
  Expect(sent.at(1).parent == 1 && sent.at(2).parent == sent.at(1).node);
  Expect(sent.at(3).parent == 1 && sent.at(4).parent == sent.at(3).node);
  Expect(LastFor<app::SetBox>(harness.Platform(), sent.at(2).node)
             .container.fill == "separator");

  Harness off;
  StatusBar &plain = ContentOf<StatusBar>(off, off.App());
  Expect(plain.SetEdgeLine(false).has_value());
  Expect(plain.SetEdgeLine(false).has_value());
  Expect(off.Run() == 1);
  Expect(SentOf<app::NodeAdd>(off.Platform()).size() == 3);
}

// Covers: toolkit-polish R33
void TestAFullWidthBarRefusesTextAndShowsNone() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());

  Expect(Is(bar.SetText("Ready"), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(TextNodes(harness).empty());
}

// The text node that shows `text`, if the app sent one.
std::optional<app::NodeAdd> TextShowing(Harness &harness,
                                        const std::string &text) {
  for (const auto &add : TextNodes(harness)) {
    if (LastFor<app::SetText>(harness.Platform(), add.node).text == text) {
      return add;
    }
  }
  return std::nullopt;
}

// A full-width bar of `size` with one widget and a message: the widget's row
// is hidden and the message is drawn in its place until it ends.
void CheckAMessageTakesTheWidgetsPlace(StatusBarSize size) {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App(),
                                        StatusBarStyle::FullWidth(size));
  Expect(bar.Add(std::make_unique<Label>("Item")).has_value());
  Expect(bar.ShowMessage("Copied", seconds{2}).has_value());
  Expect(Begin(harness) == 1);
  const auto widget = TextShowing(harness, "Item");
  const auto message = TextShowing(harness, "Copied");
  Expect(widget.has_value() && message.has_value());
  if (!widget || !message) {
    return;
  }
  Expect(LastFor<app::SetBox>(harness.Platform(), widget->parent).hidden);
  Expect(!LastFor<app::SetBox>(harness.Platform(), message->parent).hidden);
  const auto text = LastFor<app::SetText>(harness.Platform(), message->node);
  Expect(text.font == "font.body" && text.colour == "text.secondary");
  Expect(text.overflow == app::Overflow::kEllipsis && text.max_lines == 1);

  Expect(RunAfter(harness, seconds{2}) == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), widget->parent).hidden);
  Expect(LastFor<app::SetBox>(harness.Platform(), message->parent).hidden);
}

// Covers: toolkit-polish R32, R45
void TestAMessageOnASmallFullWidthBarTakesTheWidgetsPlace() {
  CheckAMessageTakesTheWidgetsPlace(StatusBarSize::kSmall);
}

// Covers: toolkit-polish R32, R45
void TestAMessageOnALargeFullWidthBarTakesTheWidgetsPlace() {
  CheckAMessageTakesTheWidgetsPlace(StatusBarSize::kLarge);
}

// Covers: toolkit-polish R32
void TestAMessageOver4096BytesIsRefusedOnEitherStyle() {
  Harness harness;
  StatusBar &bar = ContentOf<StatusBar>(harness, harness.App());
  Expect(Is(bar.ShowMessage(std::string(4097, 'x')), Error::kOutOfRange));
  Expect(bar.ShowMessage(std::string(4096, 'x')).has_value());
}

// Turns `bar`'s shown setting off and on: the bar is hidden while it is off.
void ExpectHiddenWhileOff(Harness &harness, StatusBar &bar) {
  Expect(bar.IsShown());
  bar.SetShown(false);
  Expect(!bar.IsShown());
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).hidden);

  bar.SetShown(true);
  Expect(harness.Run() == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), 1).hidden);
}

// Covers: toolkit-polish R31, R42
void TestTheShownSettingIsOnUntilTheAppTurnsItOff() {
  Harness harness;
  ExpectHiddenWhileOff(harness, ContentOf<StatusBar>(harness, harness.App()));
}

// Covers: toolkit-polish R28, R42
void TestAShortBarWithTextIsHiddenWhileItsShownSettingIsOff() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(bar.SetText("Ready").has_value());
  ExpectHiddenWhileOff(harness, bar);
}

// Covers: toolkit-polish R42
void TestARunningMessageIsKeptWhileTheBarIsOff() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(bar.ShowMessage("Copied", seconds{3}).has_value());
  Expect(Begin(harness) == 1);
  bar.SetShown(false);
  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).hidden);

  bar.SetShown(true);
  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(!LastFor<app::SetBox>(harness.Platform(), 1).hidden);
  Expect(TextShown(harness) == "Copied");

  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 1).hidden);
}

// Covers: toolkit-polish R32
void TestOneTimerWaitsForTheCurrentDeadline() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(bar.ShowMessage("One", seconds{1}).has_value());
  Expect(bar.ShowMessage("Two", seconds{2}).has_value());
  Expect(bar.ShowMessage("Three", seconds{3}).has_value());
  Expect(Begin(harness) == 1);

  // The first timer has come: the next wait is for the message's deadline,
  // 3 seconds from the start, not for a timer of an earlier message.
  Expect(RunAfter(harness, seconds{1}) == 1);
  Expect(TextShown(harness) == "Three");
  // The next wait is the one that asks for the timer.
  Expect(RunAfter(harness, milliseconds{0}) == 1);
  Expect(harness.Platform().deadlines.back() ==
         harness.Platform().Now() + seconds{2});
}

// Covers: toolkit-polish R32, status-bar-timer-cancel R4
void TestALaterMessageThatEndsSoonerStillEndsOnTime() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(bar.ShowMessage("Long", seconds{10}).has_value());
  Expect(bar.ShowMessage("Short", seconds{1}).has_value());
  Expect(Begin(harness) == 1);

  Expect(RunAfter(harness, milliseconds{999}) == 1);
  Expect(TextShown(harness) == "Short");
  Expect(RunAfter(harness, milliseconds{1}) == 1);
  Expect(TextShown(harness).empty());
}

// Covers: status-bar-timer-cancel R5
void TestMessagesEndingSoonerAndSoonerLeaveOneTimerWaiting() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  for (int seconds_left = 100; seconds_left >= 1; --seconds_left) {
    Expect(bar.ShowMessage("Msg", seconds{seconds_left}).has_value());
  }
  Expect(Begin(harness) == 1);

  Expect(Waiting(harness) == 1);
  Expect(harness.Platform().deadlines.back() ==
         harness.Platform().Now() + seconds{1});
}

// Covers: status-bar-timer-cancel R6
void TestAClearedMessageLeavesNoTimerWaiting() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(Begin(harness) == 1);
  Expect(bar.ShowMessage("Cleared", seconds{5}).has_value());
  Expect(Waiting(harness) == 1);

  bar.ClearMessage();

  Expect(Waiting(harness) == 0);
}

// Covers: status-bar-timer-cancel R6
void TestAMessageWithNoDurationLeavesNoTimerWaiting() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(Begin(harness) == 1);
  Expect(bar.ShowMessage("Timed", seconds{5}).has_value());

  Expect(bar.ShowMessage("Kept", std::nullopt).has_value());

  Expect(Waiting(harness) == 0);
}

// Covers: status-bar-timer-cancel R6
void TestAMessageThatEndedLeavesNoTimerWaiting() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(Begin(harness) == 1);
  Expect(bar.ShowMessage("Ends", seconds{1}).has_value());

  Expect(RunAfter(harness, seconds{1}) == 1);

  Expect(TextShown(harness).empty());
  Expect(Waiting(harness) == 0);
}

// Covers: status-bar-timer-cancel R8
void TestDestroyingAnApplicationHoldingATimedMessageEndsCleanly() {
  Harness harness;
  StatusBar &bar = MakeShort(harness);
  Expect(bar.ShowMessage("Showing", seconds{5}).has_value());
  Expect(Begin(harness) == 1);
}

// Covers: status-bar-timer-cancel R8
void TestABarOnAnUnconnectedApplicationSetsAndCancelsNothing() {
  // The application connected to nothing: a bar on it has no timer queue.
  solibre::toolkit::Application application;
  StatusBar bar(application, StatusBarStyle::Short());
  Expect(bar.ShowMessage("Showing", seconds{5}).has_value());
  bar.ClearMessage();
  Expect(bar.ShowMessage("Showing", seconds{5}).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAClearedMessageLeavesNoTimerWaiting();
  TestAMessageWithNoDurationLeavesNoTimerWaiting();
  TestAMessageThatEndedLeavesNoTimerWaiting();
  TestDestroyingAnApplicationHoldingATimedMessageEndsCleanly();
  TestABarOnAnUnconnectedApplicationSetsAndCancelsNothing();
  TestMessagesEndingSoonerAndSoonerLeaveOneTimerWaiting();
  TestAMessageOnASmallFullWidthBarTakesTheWidgetsPlace();
  TestAMessageOnALargeFullWidthBarTakesTheWidgetsPlace();
  TestAMessageOver4096BytesIsRefusedOnEitherStyle();
  TestTheShownSettingIsOnUntilTheAppTurnsItOff();
  TestAShortBarWithTextIsHiddenWhileItsShownSettingIsOff();
  TestARunningMessageIsKeptWhileTheBarIsOff();
  TestOneTimerWaitsForTheCurrentDeadline();
  TestALaterMessageThatEndsSoonerStillEndsOnTime();
  TestABarMadeWithNoStyleIsFullWidthAndSmall();
  TestAShortBarIsASmallBoxOverlaidAtItsParentsBottomLeadingCorner();
  TestAShortBarIsHiddenWhileItHasNeitherTextNorMessage();
  TestAShortBarRefusesWidgetsAndTheEdgeLine();
  TestATextOverFourThousandNinetySixBytesIsRefusedAndNothingChanges();
  TestAMessageTakesTheTextsPlaceUntilItsDurationEnds();
  TestAMessageWithNoDurationStaysUntilCleared();
  TestTheTextSetMeanwhileShowsOnceTheMessageGoes();
  TestALaterMessageRestartsTheDuration();
  TestADurationOutOfRangeShowsNothingNew();
  TestDestroyingABarCancelsItsTimer();
  TestATimerTakenOutToRunWhenTheBarGoesFindsTheBarGone();
  TestAnOldTimerRunningLeavesTheNewerOneAlone();
  TestAFullWidthBarSpansItsParentAndIsTwentyTwoOrThirtyTwoHigh();
  TestAFullWidthBarHoldsItsWidgetsInOrderAsAToolbarDoes();
  TestARemovedWidgetIsGivenBackAndClearDestroysTheRest();
  TestABarWidgetTallerThanTheBarIsClippedToIt();
  TestTheEdgeLineIsASeparatorAlongTheTopUntilTurnedOff();
  TestAFullWidthBarRefusesTextAndShowsNone();
  return check_status();
}
