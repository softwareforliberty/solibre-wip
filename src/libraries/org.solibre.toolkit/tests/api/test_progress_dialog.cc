// Covers: basic-widgets R2, R35, R36
//
// `ProgressDialog` through the public API, over a fake worker: its window and
// what is in it, its options and what it refuses, and the app's changes.
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/progress_dialog.h"

// The numbers are ids and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::ProgressDialog;
using solibre::toolkit::ProgressDialogOptions;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::LastFor;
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

void TestALaterTextReplacesTheOldAndResizesNothing() {
  Harness harness;
  ProgressDialog &dialog = ShowAtAQuarter(harness);

  InTurns(harness,
          {[] {}, [&dialog] { Expect(dialog.SetText("second").has_value()); },
           [] {}});

  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "second");
  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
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
  TestALaterTextReplacesTheOldAndResizesNothing();
  TestARefusedTextKeepsTheOld();
  TestALaterValueMovesTheBarAndReaching1LeavesItOpen();
  return check_status();
}
