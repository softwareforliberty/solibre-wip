// Covers: basic-widgets R2, R5, R6, R7
//
// A progress bar's value through the public API, and what the app sends for
// it.
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/progress_bar.h"

// The numbers are the spec's: a bar's grow shares out 1,000 thousandths.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::ProgressBar;
using solibre::toolkit::testing::ChildrenOf;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The nodes of a progress bar that is the window's content.
constexpr std::uint32_t kRoot = 1;
constexpr std::uint32_t kTrack = 2;
constexpr std::uint32_t kBar = 3;
constexpr std::uint32_t kRest = 4;

// Runs `change` in a turn after the first, so that what it changes goes in a
// transaction of its own.
void RunWithALaterChange(Harness &harness, std::function<void()> change) {
  harness.App().Post(
      [&harness, change = std::move(change)] { harness.App().Post(change); });
  Expect(harness.Run({Messages(), Messages()}) == 1);
}

void TestAValueSharesTheTrackOutByThousandthsAndStopsTheBar() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);

  RunWithALaterChange(
      harness, [&progress] { Expect(progress.SetValue(0.25).has_value()); });

  Expect(LastFor<app::SetBox>(harness.Platform(), kBar).item.grow == 250);
  Expect(LastFor<app::SetBox>(harness.Platform(), kRest).item.grow == 750);
  const auto stops = SentOf<app::StopAnimation>(harness.Platform());
  Expect(stops.size() == 1);
  Expect(stops.size() == 1 && stops.at(0).node == kBar &&
         stops.at(0).property == app::Property::kOffset);
}

void TestTheValueReadsBackAndIsNoneUntilItIsSet() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);

  Expect(!progress.Value().has_value());
  Expect(progress.SetValue(0.25).has_value());
  Expect(progress.Value() == 0.25);
}

void TestAValueThatIsNoShareIsRefusedAndChangesNothing() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetValue(0.5).has_value());

  RunWithALaterChange(harness, [&progress] {
    for (const double value :
         {-0.1, 1.1, std::numeric_limits<double>::quiet_NaN()}) {
      Expect(Is(progress.SetValue(value), Error::kOutOfRange));
    }
  });

  Expect(progress.Value() == 0.5);
  Expect(LastFor<app::SetBox>(harness.Platform(), kBar).item.grow == 500);
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// Covers: basic-widgets R7
void TestAClearedValueRestoresTheSharesAndStartsTheBarAgain() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetValue(1).has_value());

  RunWithALaterChange(harness, [&progress] {
    Expect(progress.SetValue(std::nullopt).has_value());
  });

  Expect(!progress.Value().has_value());
  Expect(LastFor<app::SetBox>(harness.Platform(), kBar).item.grow == 3);
  Expect(LastFor<app::SetBox>(harness.Platform(), kRest).item.grow == 7);
  const auto animates = SentOf<app::Animate>(harness.Platform());
  Expect(animates.size() == 1);
  Expect(animates.size() == 1 && animates.at(0).node == kBar);
}

// A running bar is left running: clearing it again does not start it over.
void TestClearingABarWithNoValueSendsNothing() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);

  RunWithALaterChange(harness, [&progress] {
    Expect(progress.SetValue(std::nullopt).has_value());
  });

  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// The nodes of a shown label's two texts, in the cell that is the root's last
// child.
struct Texts {
  std::uint32_t widest;
  std::uint32_t percentage;
};

Texts TextsOf(Harness &harness) {
  const std::uint32_t cell = ChildrenOf(harness, kRoot).back();
  return {.widest = ChildrenOf(harness, cell).front(),
          .percentage = ChildrenOf(harness, cell).back()};
}

// The text the node was last sent.
std::string SentText(Harness &harness, std::uint32_t node) {
  return LastFor<app::SetText>(harness.Platform(), node).text;
}

// Covers: basic-widgets R8, R10: after the track a cell that never shrinks
// holds an unseen, unnamed widest percentage and over it the percentage at its
// trailing end.
void TestAShownPercentageIsInACellAfterTheTrack() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetValue(0.5).has_value());
  Expect(progress.SetPercentageShown(true).has_value());

  Expect(harness.Run() == 1);

  const auto root = LastFor<app::SetBox>(harness.Platform(), kRoot);
  Expect(root.align == app::Align::kCentre);
  Expect(root.gap == "8");
  Expect(LastFor<app::SetBox>(harness.Platform(), kTrack).item.height == 6);
  const auto parts = ChildrenOf(harness, kRoot);
  Expect(parts.size() == 2);
  const std::uint32_t cell = parts.back();
  Expect(LastFor<app::SetBox>(harness.Platform(), cell).item.shrink == 0);
  const auto texts = ChildrenOf(harness, cell);
  Expect(texts.size() == 2);
  if (texts.size() != 2) {
    return;
  }
  const auto widest = LastFor<app::SetText>(harness.Platform(), texts.at(0));
  Expect(widest.text == "100%");
  Expect(widest.item.opacity == 0);
  Expect(widest.item.label.empty());
  const auto shown = LastFor<app::SetText>(harness.Platform(), texts.at(1));
  Expect(shown.text == "50%");
  Expect(shown.font == "font.body");
  Expect(shown.colour == "text.body");
  Expect(shown.align == app::TextAlign::kEnd);
  Expect(shown.item.grow == 1);
}

// With the label off again the bar is as one that never had it.
void TestAPercentageTurnedOffLeavesTheBarAsItWasMade() {
  Harness plain;
  (void)ContentOf<ProgressBar>(plain);
  Expect(plain.Run() == 1);
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetPercentageShown(true).has_value());

  RunWithALaterChange(harness, [&progress] {
    Expect(progress.SetPercentageShown(false).has_value());
  });

  Expect(harness.Platform().Count<app::NodeRemove>() == 1);
  const auto root = LastFor<app::SetBox>(harness.Platform(), kRoot);
  const auto as_made = LastFor<app::SetBox>(plain.Platform(), kRoot);
  Expect(root.align == as_made.align);
  // No gap is set on a bar as made, which a gap of 0 is too.
  Expect(as_made.gap.empty() && root.gap == "0");
  const auto track = LastFor<app::SetBox>(harness.Platform(), kTrack);
  Expect(track.item.height ==
         LastFor<app::SetBox>(plain.Platform(), kTrack).item.height);
}

void TestShowingOrHidingWhatAlreadyIsSendsNothing() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);

  RunWithALaterChange(harness, [&progress] {
    Expect(progress.SetPercentageShown(false).has_value());
  });

  Expect(harness.Platform().Count<app::Commit>() == 1);
  Harness shown;
  auto &labeled = ContentOf<ProgressBar>(shown);
  Expect(labeled.SetPercentageShown(true).has_value());

  RunWithALaterChange(shown, [&labeled] {
    Expect(labeled.SetPercentageShown(true).has_value());
  });

  Expect(shown.Platform().Count<app::Commit>() == 1);
}

void TestTheShownPercentageFollowsTheValueAndIsEmptyWithoutOne() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetPercentageShown(true).has_value());
  Expect(progress.SetValue(0.25).has_value());

  Expect(harness.Run() == 1);

  const Texts texts = TextsOf(harness);
  Expect(SentText(harness, texts.percentage) == "25%");
  Harness cleared;
  auto &indeterminate = ContentOf<ProgressBar>(cleared);
  Expect(indeterminate.SetValue(0.25).has_value());
  Expect(indeterminate.SetPercentageShown(true).has_value());

  RunWithALaterChange(cleared, [&indeterminate] {
    Expect(indeterminate.SetValue(std::nullopt).has_value());
  });

  // The same nodes as above: the bars were built the same way.
  Expect(
      LastFor<app::SetText>(cleared.Platform(), texts.percentage).text.empty());
  Expect(LastFor<app::SetText>(cleared.Platform(), texts.widest).text ==
         "100%");
}

// Covers: basic-widgets R8, R9: places set while the label is off are kept.
void TestThePlacesAreKeptWhileOffAndShapeBothTexts() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetValue(0.5).has_value());
  Expect(progress.SetPercentagePlaces(1).has_value());
  Expect(progress.SetPercentageShown(true).has_value());

  Expect(harness.Run() == 1);

  const Texts texts = TextsOf(harness);
  Expect(SentText(harness, texts.percentage) == "50.0%");
  Expect(SentText(harness, texts.widest) == "100.0%");
}

void TestPlacesOutsideZeroToThreeAreRefusedAndChangeNothing() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetValue(0.5).has_value());
  Expect(progress.SetPercentageShown(true).has_value());
  Expect(progress.SetPercentagePlaces(3).has_value());

  RunWithALaterChange(harness, [&progress] {
    Expect(Is(progress.SetPercentagePlaces(4), Error::kOutOfRange));
    Expect(Is(progress.SetPercentagePlaces(-1), Error::kOutOfRange));
  });

  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// Only the first value stops the bar, and the widest text depends on the
// places alone.
void TestALaterValueSendsNoStopAndKeepsTheWidestText() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);
  Expect(progress.SetPercentageShown(true).has_value());

  InTurns(harness, {[] {}, [&] { Expect(progress.SetValue(0.25).has_value()); },
                    [&] { Expect(progress.SetValue(0.5).has_value()); }});

  Expect(harness.Platform().Count<app::StopAnimation>() == 1);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(std::ranges::count(texts, TextsOf(harness).widest,
                            &app::SetText::node) == 1);
}

// An app may set a value once per file of thousands in one turn.
void TestManyValuesInOneTurnAreAllTaken() {
  Harness harness;
  auto &progress = ContentOf<ProgressBar>(harness);

  RunWithALaterChange(harness, [&progress] {
    for (int file = 0; file < 5000; ++file) {
      Expect(progress.SetValue(file / 5000.0).has_value());
    }
  });
}

// Fills the turn's changes but for `spare`: a box added counts 2, an edit of
// a sent label 1.
void LeaveRoom(Column &column, Label &label, int spare) {
  constexpr int kMostChanges = 4096;
  const int used = spare % 2;
  if (used == 1) {
    Expect(label.SetText("edited").has_value());
  }
  for (int box = 0; box < (kMostChanges - used - spare) / 2; ++box) {
    Expect(column.Add(std::make_unique<Box>()).has_value());
  }
}

// The last message of a type for the node of the bar's window, the first:
// the column's window numbers its nodes alike.
template <typename Type>
Type LastOfTheBar(Harness &harness, std::uint32_t node) {
  Type last;
  for (const Type &one : SentOf<Type>(harness.Platform())) {
    if (one.window == 1 && one.node == node) {
      last = one;
    }
  }
  return last;
}

// A value is taken whole or not at all. With room for one change, the bar's
// share alone would fit, and with room for two, both shares. A first value
// also stops the bar's animation and a cleared one starts it: with room for
// all but that one, neither is taken.
void TestAValueTheTurnHasNoRoomForChangesNothing() {
  // The nodes after the bar's are its cell, widest text and percentage.
  constexpr std::uint32_t kPercentage = 7;
  struct Case {
    int spare;
    std::optional<double> from;
    std::optional<double> to;
    std::uint16_t bar;
    std::uint16_t rest;
    std::string percentage;
  };
  const std::array cases{Case{.spare = 1,
                              .from = 0.25,
                              .to = 0.75,
                              .bar = 250,
                              .rest = 750,
                              .percentage = "25%"},
                         Case{.spare = 2,
                              .from = 0.25,
                              .to = 0.75,
                              .bar = 250,
                              .rest = 750,
                              .percentage = "25%"},
                         Case{.spare = 3,
                              .from = {},
                              .to = 0.75,
                              .bar = 3,
                              .rest = 7,
                              .percentage = ""},
                         Case{.spare = 3,
                              .from = 0.25,
                              .to = {},
                              .bar = 250,
                              .rest = 750,
                              .percentage = "25%"}};
  for (const Case &one : cases) {
    Harness harness;
    auto &progress = ContentOf<ProgressBar>(harness);
    Expect(progress.SetPercentageShown(true).has_value());
    Expect(progress.SetValue(one.from).has_value());
    auto &column = ContentOf<Column>(harness);
    auto added = column.Add(std::make_unique<Label>("x"));
    Expect(added.has_value());
    Label &label = added->get();

    RunWithALaterChange(harness, [&] {
      LeaveRoom(column, label, one.spare);
      Expect(Is(progress.SetValue(one.to), Error::kTooManyChanges));
    });

    Expect(progress.Value() == one.from);
    Expect(LastOfTheBar<app::SetBox>(harness, kBar).item.grow == one.bar);
    Expect(LastOfTheBar<app::SetBox>(harness, kRest).item.grow == one.rest);
    Expect(LastOfTheBar<app::SetText>(harness, kPercentage).text ==
           one.percentage);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAValueSharesTheTrackOutByThousandthsAndStopsTheBar();
  TestTheValueReadsBackAndIsNoneUntilItIsSet();
  TestAValueThatIsNoShareIsRefusedAndChangesNothing();
  TestAClearedValueRestoresTheSharesAndStartsTheBarAgain();
  TestClearingABarWithNoValueSendsNothing();
  TestAShownPercentageIsInACellAfterTheTrack();
  TestAPercentageTurnedOffLeavesTheBarAsItWasMade();
  TestShowingOrHidingWhatAlreadyIsSendsNothing();
  TestTheShownPercentageFollowsTheValueAndIsEmptyWithoutOne();
  TestThePlacesAreKeptWhileOffAndShapeBothTexts();
  TestPlacesOutsideZeroToThreeAreRefusedAndChangeNothing();
  TestALaterValueSendsNoStopAndKeepsTheWidestText();
  TestManyValuesInOneTurnAreAllTaken();
  TestAValueTheTurnHasNoRoomForChangesNothing();
  return check_status();
}
