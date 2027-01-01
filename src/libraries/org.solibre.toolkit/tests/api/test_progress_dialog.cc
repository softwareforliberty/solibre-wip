// Covers: basic-widgets R2, R35, R36, R37, R38, R39
//
// `ProgressDialog` through the public API, over a fake worker: its window and
// what is in it, its options and what it refuses, the app's changes, and each
// way it is canceled and closed.
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/dialog.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/progress_dialog.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::DialogHandle;
using solibre::toolkit::Error;
using solibre::toolkit::ProgressDialog;
using solibre::toolkit::ProgressDialogOptions;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

// The window the app asks for when it shows a dialog of `options`.
auto WindowOf(const ProgressDialogOptions &options) {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "Copying",
                              "Copying 3 files", options)
             .has_value());
  Expect(harness.Run() == 1);
  auto made = SentOf<app::CreateWindow>(harness.Platform());
  made.resize(1);
  return made.front();
}

void TestWithoutAButtonItIsAFixedWindowOf420By130() {
  const app::CreateWindow made = WindowOf({});

  Expect(made.title == "Copying" && !made.resizable);
  Expect(made.width == 420 && made.height == 130);
}

// The bar is node 3, after the card's column and the text.
constexpr std::uint32_t kBarRoot = 3;

void TestItHoldsItsTextThenABarOf6Units() {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "T", "Copying")
             .has_value());

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, 1) == (std::vector<std::uint32_t>{2, kBarRoot}));
  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "Copying");
  Expect(LastFor<app::SetBox>(harness.Platform(), kBarRoot).item.height == 6);
}

// The row of buttons is node 7, after the bar's root, track, bar and rest, and
// its one button node 8.
constexpr std::uint32_t kRow = 7;
constexpr std::uint32_t kCancel = 8;

void TestACancelTitleAddsItsButtonAfterTheBarAt420By178() {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "T", "x",
                              {.cancel_title = "Stop"})
             .has_value());

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, 1) ==
         (std::vector<std::uint32_t>{2, kBarRoot, kRow}));
  Expect(LastFor<app::SetButton>(harness.Platform(), kCancel).item.label ==
         "Stop");
  Expect(WindowOf({.cancel_title = "Stop"}).height == 178);
}

// The window's `buttons` are the title bar's, 1 being the close button.
void TestOnlyACloseableOneHasACloseButton() {
  Expect(WindowOf({}).buttons == 0);
  Expect(WindowOf({.closeable = true}).buttons == 1);
}

// The bar's own bar is node 5, and its share of the track its grow share.
void TestTheFirstFrameShowsTheStartingValue() {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "T", "x",
                              {.value = 0.25})
             .has_value());

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::Commit>() == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), 5).item.grow == 250);
  Expect(harness.Platform().Count<app::Animate>() == 0);
}

// Its places add a label, whose cell is the bar root's last child, after the
// bar, and make the dialog 14 units taller.
void TestPercentagePlacesAddALabelAnd14Units() {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "T", "x",
                              {.value = 0.5, .percentage_places = 1})
             .has_value());

  Expect(harness.Run() == 1);

  Expect(ChildrenOf(harness, kBarRoot).size() == 2);
  bool shown = false;
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    shown = shown || set.text == "50.0%";
  }
  Expect(shown);
  Expect(WindowOf({.percentage_places = 0}).height == 144);
  Expect(WindowOf({.cancel_title = "Stop", .percentage_places = 0}).height ==
         192);
}

void TestAnOptionOutsideItsLimitsIsRefusedShowingNothing() {
  Harness harness;
  const std::string too_long(65, 'w');
  const std::vector<ProgressDialogOptions> bad{
      {.cancel_title = ""},
      {.cancel_title = too_long},
      {.value = -0.1},
      {.value = 1.1},
      {.value = std::numeric_limits<double>::quiet_NaN()},
      {.percentage_places = -1},
      {.percentage_places = 4}};
  for (const ProgressDialogOptions &refused : bad) {
    const auto shown =
        ProgressDialog::Show(harness.App(), std::nullopt, "T", "x", refused);
    Expect(!shown && shown.error() == Error::kOutOfRange);
  }

  Expect(harness.Run() == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

// A dialog with a bar at a quarter, and its reference for later turns.
ProgressDialog &ShowAtAQuarter(Harness &harness) {
  const auto shown = ProgressDialog::Show(harness.App(), std::nullopt, "T",
                                          "first", {.value = 0.25});
  Expect(shown.has_value());
  return shown->get();
}

void TestALaterTextReplacesTheOld() {
  Harness harness;
  ProgressDialog &dialog = ShowAtAQuarter(harness);

  InTurns(harness,
          {[] {}, [&dialog] { Expect(dialog.SetText("second").has_value()); },
           [] {}});

  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "second");
}

void TestARefusedTextKeepsTheOld() {
  Harness harness;
  ProgressDialog &dialog = ShowAtAQuarter(harness);

  InTurns(harness, {[] {},
                    [&dialog] {
                      const auto set = dialog.SetText(std::string(4097, 'a'));
                      Expect(!set && set.error() == Error::kTextTooLong);
                    },
                    [] {}});

  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "first");
}

void TestALaterValueMovesTheBarAndReaching1LeavesItOpen() {
  Harness harness;
  ProgressDialog &dialog = ShowAtAQuarter(harness);

  InTurns(harness,
          {[] {}, [&dialog] { Expect(dialog.SetValue(1).has_value()); },
           [&dialog] { Expect(!dialog.SetValue(1.5).has_value()); }});

  Expect(LastFor<app::SetBox>(harness.Platform(), 5).item.grow == 1000);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

// The dialog's window, its owner's being 1.
constexpr std::uint32_t kDialogWindow = 2;

// What the user and the app do to leave a dialog.
enum class Way : std::uint8_t {
  kButton,
  kEscape,
  kCloseButton,  // Super+W is sent alike.
  kOwnerClosed,
  kCloseCall,
};

// What came of it: how often each handler ran, and whether the dialog stayed.
struct Outcome {
  int canceled = 0;
  int closed = 0;
  bool open = false;
  friend bool operator==(const Outcome &, const Outcome &) = default;
};

// The message the worker sends for `way`, if it is the user's.
Batch MessageOf(Way way) {
  switch (way) {
    case Way::kButton:
      return Messages(app::Region{.window = kDialogWindow,
                                  .region = kCancel,
                                  .kind = app::RegionKind::kClicked,
                                  .count = 1});
    case Way::kEscape:
      return Messages(app::Key{.window = kDialogWindow,
                               .keysym = 0xff1b,
                               .text = "",
                               .pressed = true,
                               .repeat = false});
    case Way::kCloseButton:
      return Messages(app::Close{kDialogWindow});
    case Way::kOwnerClosed:
      return Messages(app::Close{1});
    case Way::kCloseCall:
      break;
  }
  return Messages();
}

// Shows a dialog owned by another window, closeable or not and with or
// without a cancel button, then leaves it by each of `ways`, one to a turn.
Outcome Leave(bool closeable, bool button, const std::vector<Way> &ways) {
  Harness harness;
  Window &owner = harness.MakeWindow();
  Outcome outcome;
  DialogHandle handle;
  std::vector<std::function<void()>> turns{
      [] {},
      [&] {
        ProgressDialogOptions options{.closeable = closeable};
        if (button) {
          options.cancel_title = "Stop";
        }
        const auto shown = ProgressDialog::Show(harness.App(), std::ref(owner),
                                                "T", "x", options);
        Expect(shown.has_value());
        handle = shown->get().Handle();
        shown->get().OnCanceled([&outcome] { ++outcome.canceled; });
        shown->get().OnClosed([&outcome] { ++outcome.closed; });
      }};
  std::vector<Batch> later{Messages()};
  for (const Way way : ways) {
    later.push_back(MessageOf(way));
    turns.emplace_back([&handle, way] {
      if (way == Way::kCloseCall) {
        handle.Close();
      }
    });
  }
  // A turn for what the last one posted.
  turns.emplace_back([] {});

  InTurns(harness, turns, later);

  outcome.open = handle.IsOpen();
  return outcome;
}

void TestTheCancelButtonAsksToCancelAndStays() {
  for (const bool closeable : {false, true}) {
    Expect(Leave(closeable, true, {Way::kButton}) ==
           (Outcome{.canceled = 1, .open = true}));
  }
}

// A click the worker had sent before the button went disabled still arrives.
void TestLaterPressesDoNothing() {
  Expect(Leave(false, true, {Way::kButton, Way::kButton}) ==
         (Outcome{.canceled = 1, .open = true}));
}

// Covers: basic-widgets R37: an app's handler may close the dialog, so it
// never runs inside the press: a key handled after the press, in the same
// turn, is heard first.
void TestTheCancelHandlerRunsInALaterTurnThanThePress() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  std::vector<std::string> heard;
  owner.OnKey([&heard](const solibre::toolkit::Key &key) {
    if (key.pressed) {
      heard.emplace_back("key");
    }
  });

  // The owner must be shown before it can own the dialog.
  InTurns(
      harness,
      {[&] {
         const auto dialog =
             ProgressDialog::Show(harness.App(), std::ref(owner), "T", "x",
                                  {.cancel_title = "Stop"});
         Expect(dialog.has_value());
         dialog->get().OnCanceled([&heard] { heard.emplace_back("canceled"); });
       },
       [] {}, [] {}},
      {Messages(app::Region{.window = kDialogWindow,
                            .region = kCancel,
                            .kind = app::RegionKind::kClicked,
                            .count = 1},
                app::Key{.window = 1,
                         .keysym = 0x61,
                         .text = "a",
                         .pressed = true,
                         .repeat = false})});

  Expect(heard == std::vector<std::string>{"key", "canceled"});
}

void TestACancelDisablesItsButton() {
  Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "T", "x",
                              {.cancel_title = "Stop"})
             .has_value());

  InTurns(harness, {[] {}, [] {}, [] {}},
          {Messages(app::Region{.window = 1,
                                .region = kCancel,
                                .kind = app::RegionKind::kClicked,
                                .count = 1})});

  Expect(!LastFor<app::SetButton>(harness.Platform(), kCancel).item.enabled);
}

// Escape asks as the button does, so the two together ask once.
void TestEscapeAsksToCancelWhereThereIsAButton() {
  for (const bool closeable : {false, true}) {
    Expect(Leave(closeable, true, {Way::kEscape, Way::kButton}) ==
           (Outcome{.canceled = 1, .open = true}));
  }
}

// Closing stops no work: the cancel handler isn't called.
void TestTheCloseButtonClosesACloseableOneAlone() {
  for (const bool button : {false, true}) {
    Expect(Leave(true, button, {Way::kCloseButton}) == (Outcome{.closed = 1}));
    // A close the display never offers, which changes nothing.
    Expect(Leave(false, button, {Way::kCloseButton}) ==
           (Outcome{.open = true}));
  }
}

void TestTheOwnerClosingClosesEveryOne() {
  for (const bool closeable : {false, true}) {
    for (const bool button : {false, true}) {
      Expect(Leave(closeable, button, {Way::kOwnerClosed}) ==
             (Outcome{.closed = 1}));
    }
  }
}

void TestEscapeWithoutAButtonClosesACloseableOneAlone() {
  Expect(Leave(true, false, {Way::kEscape}) == (Outcome{.closed = 1}));
  Expect(Leave(false, false, {Way::kEscape}) == (Outcome{.open = true}));
}

void TestAfterACancelItStillClosesTheWaysItCould() {
  Expect(Leave(true, true, {Way::kButton, Way::kCloseButton}) ==
         (Outcome{.canceled = 1, .closed = 1}));
  Expect(Leave(false, true, {Way::kButton, Way::kOwnerClosed}) ==
         (Outcome{.canceled = 1, .closed = 1}));
}

void TestTheAppsCloseCallsNeitherHandler() {
  for (const bool closeable : {false, true}) {
    for (const bool button : {false, true}) {
      Expect(Leave(closeable, button, {Way::kCloseCall}) == Outcome{});
    }
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWithoutAButtonItIsAFixedWindowOf420By130();
  TestItHoldsItsTextThenABarOf6Units();
  TestACancelTitleAddsItsButtonAfterTheBarAt420By178();
  TestOnlyACloseableOneHasACloseButton();
  TestTheFirstFrameShowsTheStartingValue();
  TestPercentagePlacesAddALabelAnd14Units();
  TestAnOptionOutsideItsLimitsIsRefusedShowingNothing();
  TestALaterTextReplacesTheOld();
  TestARefusedTextKeepsTheOld();
  TestALaterValueMovesTheBarAndReaching1LeavesItOpen();
  TestTheCancelButtonAsksToCancelAndStays();
  TestLaterPressesDoNothing();
  TestTheCancelHandlerRunsInALaterTurnThanThePress();
  TestACancelDisablesItsButton();
  TestEscapeAsksToCancelWhereThereIsAButton();
  TestTheCloseButtonClosesACloseableOneAlone();
  TestTheOwnerClosingClosesEveryOne();
  TestEscapeWithoutAButtonClosesACloseableOneAlone();
  TestAfterACancelItStillClosesTheWaysItCould();
  TestTheAppsCloseCallsNeitherHandler();
  return check_status();
}
