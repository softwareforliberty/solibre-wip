// Covers: toolkit-demo R4, R58, R59; toolkit-parts R57
//
// The demo's window through the toolkit's public API over a fake platform:
// each part of the spec's Demo window as the messages it sends, and each
// behaviour of R58: the count, the echo, the digits amended with the edit's
// serial, the freeze through `Sleep` for 10 seconds, the rows the worker
// wants, and the close that no longer ends `Run` (desktop R46, R58).
// jscpd:ignore-start (a test names the headers it uses)
#include "demo_window.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "protocol/app.h"
#include "run_demo.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"

// jscpd:ignore-end

// The numbers are ids, serials and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::DemoWindow;
using solibre::demo::RunDemo;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::CardOf;
using solibre::demo::testing::ChildrenOf;
using solibre::demo::testing::FieldNode;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Error;
using solibre::toolkit::testing::Failed;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::Handshake;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::seconds;

// The window's id.
constexpr std::uint32_t kWindow = 1;

// The paragraph the spec gives, its Hebrew and Arabic words in UTF-8.
constexpr const char *kParagraph =
    "This window is laid out, drawn and animated by its scene worker, so it "
    "keeps working when the app is busy. Resize it to see this text reflow. "
    "Hebrew \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D and Arabic "
    "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 read right to left.";

// An application with the demo's window made, and the sleeps the freeze made.
// The tests read what the fixture keeps.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Demo {
  Demo() {
    auto made = DemoWindow::Make(
        harness.App(), [this](seconds time) { slept.push_back(time); });
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  Harness harness;
  std::vector<seconds> slept;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

void TestTheWindowIsDemoSizedAndResizable() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto creates = SentOf<app::CreateWindow>(demo.harness.Platform());
  Expect(creates.size() == 1);
  Expect(creates.at(0).window == kWindow &&
         creates.at(0).title == "Toolkit Demo");
  Expect(creates.at(0).width == 560 && creates.at(0).height == 640);
  Expect(creates.at(0).min_width == 360 && creates.at(0).min_height == 480);
  Expect(creates.at(0).resizable);
}

// Covers: toolkit-parts R62: the window's root is a tab view whose strip has
// the `Basics` and `Parts` tabs, and the old card is the `Basics` tab.
void TestTheRootIsATabViewOfBasicsAndParts() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t basics = ButtonWith(platform, "Basics");
  const std::uint32_t parts = ButtonWith(platform, "Parts");
  Expect(basics != 0 && parts != 0);
  // Each tab's button is in a cell of its own, the cells in one strip.
  const std::uint32_t strip = ParentOf(platform, ParentOf(platform, basics));
  Expect(strip != 0 && strip == ParentOf(platform, ParentOf(platform, parts)));
  Expect(CardOf(platform) != 1);
  // The strip's first tab is selected: the `Basics` card is shown.
  Expect(LastFor<app::SetBox>(platform, CardOf(platform)).container.fill ==
         "card.fill");
}

void TestTheRootIsAColumnOfTheCardsPaddingGapAndFill() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto card = LastFor<app::SetBox>(demo.harness.Platform(),
                                         CardOf(demo.harness.Platform()));
  Expect(card.direction == app::Direction::kColumn);
  Expect(card.container.fill == "card.fill");
  Expect(card.container.padding_top == "card.padding" &&
         card.container.padding_left == "card.padding" &&
         card.container.padding_right == "card.padding" &&
         card.container.padding_bottom == "card.padding");
  Expect(card.gap == "card.gap");
  Expect(card.align == app::Align::kStretch);
}

void TestTheHeadingAndTheParagraphAreTheSpecsTexts() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const auto heading =
      LastFor<app::SetText>(platform, TextNode(platform, "Toolkit demo"));
  Expect(heading.font == "font.title" && heading.colour == "text.title");
  const auto paragraph =
      LastFor<app::SetText>(platform, TextNode(platform, kParagraph));
  Expect(paragraph.text == kParagraph);
  Expect(paragraph.wrap == app::TextWrap::kWords);
  Expect(paragraph.colour == "text.secondary");
  Expect(ParentOf(platform, paragraph.node) == CardOf(platform));
  Expect(ChildrenOf(platform, CardOf(platform)).size() == 9);
}

void TestTheFieldsAndTheEchoAreAsTheSpecSays() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t field = FieldNode(platform, "Type something");
  const std::uint32_t digits = FieldNode(platform, "Digits only");
  Expect(field != 0 && digits != 0);
  Expect(LastFor<app::SetField>(platform, field).item.width == -1);
  Expect(LastFor<app::SetField>(platform, digits).item.width == 160);
  const std::uint32_t echo = TextNode(platform, "You typed: ");
  Expect(echo != 0);
  const auto echo_text = LastFor<app::SetText>(platform, echo);
  Expect(echo_text.colour == "text.secondary");
  Expect(echo_text.max_lines == 1);
  Expect(echo_text.overflow == app::Overflow::kEllipsis);
  Expect(echo_text.wrap == app::TextWrap::kNone);
  // In the card's order: the field, its echo, then the digits.
  const auto children = ChildrenOf(platform, CardOf(platform));
  Expect(children.at(2) == field && children.at(3) == echo &&
         children.at(4) == digits);
}

void TestTheButtonsRowHoldsTheCountItsLabelAndADisabledButton() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t count = ButtonWith(platform, "Count");
  const std::uint32_t clicks = TextNode(platform, "Clicks: 0");
  const std::uint32_t disabled = ButtonWith(platform, "Disabled");
  const std::uint32_t row = ParentOf(platform, count);
  Expect(count != 0 && clicks != 0 && disabled != 0 && row != 0);
  Expect(ChildrenOf(platform, row) ==
         (std::vector<std::uint32_t>{count, clicks, disabled}));
  const auto row_box = LastFor<app::SetBox>(platform, row);
  Expect(row_box.direction == app::Direction::kRow);
  Expect(row_box.gap == "card.gap");
  Expect(LastFor<app::SetButton>(platform, count).item.shrink == 0);
  Expect(LastFor<app::SetText>(platform, clicks).item.shrink == 0);
  Expect(LastFor<app::SetButton>(platform, disabled).item.shrink == 0);
  Expect(LastFor<app::SetButton>(platform, count).enabled);
  Expect(!LastFor<app::SetButton>(platform, disabled).enabled);
}

void TestTheFreezeRowHoldsOneButtonThatDoesNotShrink() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t freeze = ButtonWith(platform, "Freeze for 10 seconds");
  Expect(freeze != 0);
  const std::uint32_t row = ParentOf(platform, freeze);
  Expect(row != 0 && row != CardOf(platform));
  Expect(ChildrenOf(platform, row) == std::vector<std::uint32_t>{freeze});
  Expect(LastFor<app::SetBox>(platform, row).direction == app::Direction::kRow);
  Expect(LastFor<app::SetButton>(platform, freeze).item.shrink == 0);
}

void TestTheProgressBarAndTheListTakeTheRestOfTheCard() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  const auto lists = SentOf<app::SetList>(platform);
  Expect(lists.size() == 1);
  Expect(lists.at(0).rows == 1000 && lists.at(0).row_height == 28);
  Expect(lists.at(0).item.grow == 1);
  Expect(ParentOf(platform, lists.at(0).node) == CardOf(platform));
  const auto animates = SentOf<app::Animate>(platform);
  Expect(animates.size() == 1);
  Expect(animates.at(0).from == "0% 0" && animates.at(0).to == "70% 0");
  // The progress bar is the track, a box of fill progress.track, 6 high.
  bool found = false;
  for (const auto &box : SentOf<app::SetBox>(platform)) {
    if (box.container.fill == "progress.track") {
      found = true;
      Expect(box.item.height == 6);
      Expect(ParentOf(platform, box.node) == CardOf(platform));
    }
  }
  Expect(found);
}

void TestEachClickOnTheCountButtonShowsTheCount() {
  Demo demo;

  // The ids are those of the first transaction, so a first run finds them.
  Expect(demo.harness.Run() == 1);
  const FakePlatform &first = demo.harness.Platform();
  const std::uint32_t count = ButtonWith(first, "Count");
  const std::uint32_t clicks = TextNode(first, "Clicks: 0");

  Demo second;
  const app::Region click{kWindow, count, app::RegionKind::kClicked, 1};
  Expect(second.harness.Run({Messages(click), Messages(click)}) == 1);

  const auto texts = SentOf<app::SetText>(second.harness.Platform());
  std::vector<std::string> shown;
  for (const auto &set : texts) {
    if (set.node == clicks) {
      shown.push_back(set.text);
    }
  }
  Expect(shown ==
         (std::vector<std::string>{"Clicks: 0", "Clicks: 1", "Clicks: 2"}));
  Expect(second.slept.empty());
}

// jscpd:ignore-start (a case's setup, as its neighbors')
// The click of the button with `text`, found by a first run, in the demo's
// window.
app::Region ClickOn(const std::string &text) {
  Demo first;
  Expect(first.harness.Run() == 1);
  return app::Region{kWindow, ButtonWith(first.harness.Platform(), text),
                     app::RegionKind::kClicked, 1};
}

// Covers: toolkit-demo R4: a second `Show Inspector` makes no second panel
// window, and a panel window needs no raise.
void TestASecondShowInspectorMakesNoSecondWindow() {
  const app::Region show = ClickOn("Show Inspector");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(show)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  Expect(SentOf<app::CreateWindow>(platform).size() == 2);
  Expect(SentOf<app::RaiseWindow>(platform).empty());
}

// Covers: toolkit-demo R4: a second `Show Options Window` raises the window
// it made, and makes no other.
void TestASecondShowOptionsWindowRaisesTheFirst() {
  const app::Region show = ClickOn("Show Options Window");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(show)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  Expect(SentOf<app::CreateWindow>(platform).size() == 2);
  const auto raises = SentOf<app::RaiseWindow>(platform);
  Expect(raises.size() == 1 && raises.front().window == 2);
}

// jscpd:ignore-end
void TestTheEchoFollowsTheFieldsText() {
  Demo demo;
  Expect(demo.harness.Run() == 1);
  const std::uint32_t field =
      FieldNode(demo.harness.Platform(), "Type something");
  const std::uint32_t echo = TextNode(demo.harness.Platform(), "You typed: ");

  Demo second;
  Expect(second.harness.Run(
             {Messages(app::Edited{kWindow, field, 1, "he"}),
              Messages(app::Edited{kWindow, field, 2, "hello"})}) == 1);

  std::vector<std::string> shown;
  for (const auto &set : SentOf<app::SetText>(second.harness.Platform())) {
    if (set.node == echo) {
      shown.push_back(set.text);
    }
  }
  Expect(shown == (std::vector<std::string>{"You typed: ", "You typed: he",
                                            "You typed: hello"}));
  // The field itself is left as the user made it: each of the three fields,
  // the Parts tab's search field too, is sent once.
  Expect(SentOf<app::SetField>(second.harness.Platform()).size() == 3);
}

void TestTheDigitsFieldIsAmendedToItsDigitsWithTheEditsSerial() {
  Demo demo;
  Expect(demo.harness.Run() == 1);
  const std::uint32_t digits =
      FieldNode(demo.harness.Platform(), "Digits only");

  Demo second;
  Expect(second.harness.Run(
             {Messages(app::Edited{kWindow, digits, 5, "12ab3"})}) == 1);

  std::vector<app::SetField> sets;
  for (const auto &set : SentOf<app::SetField>(second.harness.Platform())) {
    if (set.node == digits) {
      sets.push_back(set);
    }
  }
  Expect(sets.size() == 2);
  Expect(sets.at(1).text == "123" && sets.at(1).seen == 5);
}

void TestTheFreezeButtonSleepsTenSecondsOnceForEachClick() {
  Demo demo;
  Expect(demo.harness.Run() == 1);
  const std::uint32_t freeze =
      ButtonWith(demo.harness.Platform(), "Freeze for 10 seconds");

  Demo second;
  const app::Region click{kWindow, freeze, app::RegionKind::kClicked, 1};
  Expect(second.harness.Run({Messages(click), Messages(click)}) == 1);

  Expect(second.slept == (std::vector<seconds>{seconds{10}, seconds{10}}));
}

void TestTheListRowsAreTheLabelsTheWorkerWants() {
  Demo demo;
  Expect(demo.harness.Run() == 1);
  const std::uint32_t list =
      SentOf<app::SetList>(demo.harness.Platform()).at(0).node;

  Demo second;
  Expect(second.harness.Run(
             {Messages(app::RowsWanted{kWindow, list, 0, 2}),
              Messages(app::RowsWanted{kWindow, list, 998, 999})}) == 1);

  const FakePlatform &platform = second.harness.Platform();
  for (const char *row : {"Row 1", "Row 2", "Row 3", "Row 999", "Row 1000"}) {
    const std::uint32_t label = TextNode(platform, row);
    Expect(label != 0);
    // The label is in its row's box, the list's child.
    Expect(ParentOf(platform, ParentOf(platform, label)) == list);
  }
  Expect(TextNode(platform, "Row 4") == 0);
}

// Covers: desktop R46, R58: the window goes, and the loop with it only when
// the connection ends.
void TestClosingTheWindowDoesNotEndTheLoop() {
  Demo demo;

  const int status = demo.harness.Run({Messages(app::Close{kWindow})});

  Expect(status == 1);
  Expect(demo.harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestTheDemoIsNotMadeOnAnApplicationThatIsNotConnected() {
  Application application;

  const auto made = DemoWindow::Make(application, [](seconds) {});

  Expect(!made.has_value() && made.error() == Error::kNotConnected);
}

// How a run of the demo ended, and the lines it said.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Outcome {
  int status = 0;
  std::vector<std::string> lines;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

Outcome RunTheDemo(Application &application) {
  Outcome outcome;
  outcome.status = RunDemo(
      application, [](seconds) {},
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// Covers: toolkit-demo R57, R58: with no display to connect to the demo says
// so and exits 1.
void TestTheDemoSaysWhenThereIsNoDisplayToConnectTo() {
  Application application;

  const Outcome outcome = RunTheDemo(application);

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot connect to the display"});
}

// Covers: toolkit-demo R57, R58: a window the toolkit refuses is said, and the
// demo exits 1.
void TestTheDemoSaysWhenItCannotMakeTheWindow() {
  Harness harness;
  // A connection holds at most 256 windows, so the demo's is the 257th.
  constexpr int kWindowsAlreadyMade = 256;
  for (int window = 0; window < kWindowsAlreadyMade; ++window) {
    (void)harness.MakeWindow({64, 64}, {64, 64});
  }

  const Outcome outcome = RunTheDemo(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot make the window"});
}

// Covers: toolkit-demo R57, R58: a connection that failed has its cause said
// after `Run`, with the status 1.
void TestTheDemoSaysWhyTheConnectionFailed() {
  Harness harness;
  harness.Script({Failed("cannot receive: errno 5")});

  const Outcome outcome = RunTheDemo(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot receive: errno 5"});
}

// Covers: toolkit-demo R57, R58: a connection that ends in order exits 1 with
// no cause, and says nothing.
void TestTheDemoSaysNothingWhenTheConnectionEndsInOrder() {
  Harness ended;
  ended.Platform().script.push_back(Handshake());

  const Outcome outcome = RunTheDemo(ended.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines.empty());
}

// Covers: desktop R46, R58: a window that is closed does not exit the demo, so
// it says nothing; only the connection's end, which the script now brings,
// gives its status 1.
void TestClosingTheDemoWindowDoesNotExitItAndSaysNothing() {
  Harness closed;
  closed.Platform().script.push_back(Handshake());
  closed.Platform().script.push_back(Messages(app::Close{kWindow}));
  closed.Platform().script.push_back(Messages());

  const Outcome outcome = RunTheDemo(closed.App());

  Expect(outcome.status == 1);
  Expect(closed.Platform().deadlines.size() == 4);
  Expect(outcome.lines.empty());
}

// Runs the demo over the handshake and then `later`, and expects it to end
// with the status 1 and say nothing.
void RunTheDemoQuietly(
    Harness &harness,
    const std::vector<solibre::toolkit::testing::Batch> &later) {
  harness.Script(later);
  const Outcome outcome = RunTheDemo(harness.App());
  Expect(outcome.status == 1 && outcome.lines.empty());
}

// Covers: toolkit-parts R57, R50: the demo's menus are its Edit menu after the
// app menu, holding the ready-made Undo and Redo, and reopening adds no second.
void TestTheDemoHasOneEditMenuOfUndoAndRedo() {
  Harness harness;
  RunTheDemoQuietly(harness, {Messages(app::Close{kWindow}),
                              Messages(app::Reopen{}), Messages()});

  const auto sets = SentOf<app::SetMenu>(harness.Platform());
  Expect(!sets.empty());
  if (sets.empty()) {
    return;
  }
  const auto &items = sets.back().items;
  Expect(items.size() == 2);
  Expect(items.size() == 2 && items.at(0).title == "Undo");
  Expect(items.size() == 2 && items.at(1).title == "Redo");
  Expect(sets.back().title == "Edit");
}

// Covers: desktop R58, toolkit-demo R58: on `reopen` the demo opens its window
// again, titled `Toolkit Demo`, in its initial state: the two clicks made in
// the first window are not in the second.
void TestReopenOpensTheWindowAgainInItsInitialState() {
  Demo ids;
  Expect(ids.harness.Run() == 1);
  const std::uint32_t count = ButtonWith(ids.harness.Platform(), "Count");
  const app::Region click{kWindow, count, app::RegionKind::kClicked, 1};
  Harness harness;
  RunTheDemoQuietly(harness,
                    {Messages(click, click), Messages(app::Close{kWindow}),
                     Messages(app::Reopen{}), Messages()});
  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  if (creates.size() == 2) {
    Expect(creates.at(1).window == kWindow + 1);
    Expect(creates.at(1).title == "Toolkit Demo");
    Expect(creates.at(1).width == 560 && creates.at(1).height == 640);
  }
  std::vector<std::string> second;
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    if (set.window == kWindow + 1 && set.text.starts_with("Clicks: ")) {
      second.push_back(set.text);
    }
  }
  Expect(second == std::vector<std::string>{"Clicks: 0"});
}

// Covers: desktop R58: a `reopen` the toolkit cannot make a window for says
// nothing and changes nothing.
void TestReopenWithNoRoomForAWindowSaysNothing() {
  Harness harness;
  // A connection holds at most 256 windows: 255 are made, then the demo's is
  // the 256th, and the one a `reopen` asks for the 257th.
  constexpr int kWindowsToFill = 255;
  for (int window = 0; window < kWindowsToFill; ++window) {
    (void)harness.MakeWindow({64, 64}, {64, 64});
  }
  RunTheDemoQuietly(harness, {Messages(app::Reopen{}), Messages()});
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 256);
}

// Covers: toolkit-parts R57: the demo's fields join its window's undo stack.
void TestTheDemosFieldsJoinItsWindowsStack() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  for (const char *placeholder : {"Type something", "Digits only"}) {
    const std::uint32_t node = FieldNode(platform, placeholder);
    Expect(node != 0);
    bool joins = false;
    for (const auto &set : SentOf<app::SetField>(platform)) {
      if (set.node == node) {
        joins = set.joins_undo;
      }
    }
    Expect(joins);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheDemosFieldsJoinItsWindowsStack();
  TestTheWindowIsDemoSizedAndResizable();
  TestTheRootIsATabViewOfBasicsAndParts();
  TestTheRootIsAColumnOfTheCardsPaddingGapAndFill();
  TestTheHeadingAndTheParagraphAreTheSpecsTexts();
  TestTheFieldsAndTheEchoAreAsTheSpecSays();
  TestTheButtonsRowHoldsTheCountItsLabelAndADisabledButton();
  TestTheFreezeRowHoldsOneButtonThatDoesNotShrink();
  TestTheProgressBarAndTheListTakeTheRestOfTheCard();
  TestEachClickOnTheCountButtonShowsTheCount();
  TestTheEchoFollowsTheFieldsText();
  TestASecondShowInspectorMakesNoSecondWindow();
  TestASecondShowOptionsWindowRaisesTheFirst();
  TestTheDigitsFieldIsAmendedToItsDigitsWithTheEditsSerial();
  TestTheFreezeButtonSleepsTenSecondsOnceForEachClick();
  TestTheListRowsAreTheLabelsTheWorkerWants();
  TestClosingTheWindowDoesNotEndTheLoop();
  TestTheDemoIsNotMadeOnAnApplicationThatIsNotConnected();
  TestTheDemoSaysWhenThereIsNoDisplayToConnectTo();
  TestTheDemoSaysWhenItCannotMakeTheWindow();
  TestTheDemoSaysWhyTheConnectionFailed();
  TestTheDemoSaysNothingWhenTheConnectionEndsInOrder();
  TestClosingTheDemoWindowDoesNotExitItAndSaysNothing();
  TestTheDemoHasOneEditMenuOfUndoAndRedo();
  TestReopenOpensTheWindowAgainInItsInitialState();
  TestReopenWithNoRoomForAWindowSaysNothing();
  return check_status();
}
