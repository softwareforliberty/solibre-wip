// Covers: toolkit-showcase R24, R25
//
// The select through the public API: a button in the `select` role showing the
// selected option's title and a chevron; a click opening a pop-up menu of the
// options below it with the selected one checked; a pick selecting, retitling
// and telling the app; nothing chosen changing nothing; each refusal; and Up
// and Down on a focused, closed select.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/select.h"
// jscpd:ignore-end

// The numbers are ids: the select is node 1, its title node 2 and its chevron
// node 3; the first pop-up menu is the window made next, 2.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Error;
using solibre::toolkit::Select;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kSelect = 1;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kDown = 0xff54;

// A select of Small (1), Medium (2), a separator and Large (3).
Select<int> &PlaceSelect(Harness &harness) {
  auto made = std::make_unique<Select<int>>(harness.App());
  Expect(made->AddOption("Small", 1).has_value());
  Expect(made->AddOption("Medium", 2).has_value());
  Expect(made->AddSeparator().has_value());
  Expect(made->AddOption("Large", 3).has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(made));
  Expect(placed.has_value());
  return placed->get();
}

Batch Click() {
  return Messages(app::Region{.window = 1,
                              .region = kSelect,
                              .kind = app::RegionKind::kClicked,
                              .count = 1});
}

Batch KeyDown(std::uint32_t keysym) {
  return Messages(app::Key{.window = 1,
                           .keysym = keysym,
                           .text = "",
                           .pressed = true,
                           .repeat = false,
                           .modifiers = 0,
                           .focus = kSelect});
}

std::string TitleOf(Harness &harness) {
  return LastFor<app::SetButton>(harness.Platform(), kSelect).item.label;
}

void TestTheFirstOptionAddedIsSelectedAndTitlesTheButton() {
  Harness harness;
  const Select<int> &select = PlaceSelect(harness);

  Expect(harness.Run() == 1);

  Expect(select.Selected() == std::optional<int>(1));
  const auto button = LastFor<app::SetButton>(harness.Platform(), kSelect);
  Expect(button.item.role == "select" && button.item.label == "Small");
  Expect(button.item.enabled);
}

void TestAClickOpensTheMenuWithTheSelectedOptionChecked() {
  Harness harness;
  (void)PlaceSelect(harness);

  Expect(harness.Run({Click()}) == 1);

  const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
  Expect(opens.size() == 1);
  Expect(opens.at(0).anchor == 1 && opens.at(0).beside == -1);
  Expect(opens.at(0).items.size() == 4);
  Expect(opens.at(0).items.at(0).title == "Small");
  Expect(opens.at(0).items.at(0).checked);
  Expect(!opens.at(0).items.at(1).checked);
  Expect(opens.at(0).items.at(2).item == 0);
  Expect(opens.at(0).items.at(3).title == "Large");
}

// A select placed as `PlaceSelect` does, with the values it tells the app
// kept in `heard`.
Select<int> &PlaceHeardSelect(Harness &harness, std::vector<int> &heard) {
  Select<int> &select = PlaceSelect(harness);
  select.OnChanged([&heard](int value) { heard.push_back(value); });
  return select;
}

void TestAPickSelectsRetitlesAndTellsTheApp() {
  Harness harness;
  std::vector<int> heard;
  const Select<int> &select = PlaceHeardSelect(harness, heard);

  Expect(harness.Run({Click(), Messages(app::PopUpAnswer{.pop_up = 2,
                                                         .item = 4})}) == 1);

  Expect(select.Selected() == std::optional<int>(3));
  Expect(TitleOf(harness) == "Large");
  Expect(heard == std::vector<int>{3});
}

void TestTheNextMenuChecksTheNewSelection() {
  Harness harness;
  (void)PlaceSelect(harness);

  Expect(
      harness.Run({Click(), Messages(app::PopUpAnswer{.pop_up = 2, .item = 2}),
                   Click()}) == 1);

  const auto opens = SentOf<app::OpenPopUp>(harness.Platform());
  Expect(opens.size() == 2);
  Expect(!opens.at(1).items.at(0).checked && opens.at(1).items.at(1).checked);
}

void TestNothingChosenChangesNothing() {
  Harness harness;
  Select<int> &select = PlaceSelect(harness);
  int heard = 0;
  select.OnChanged([&heard](int) { ++heard; });

  Expect(harness.Run({Click(), Messages(app::PopUpAnswer{.pop_up = 2,
                                                         .item = 0})}) == 1);

  Expect(select.Selected() == std::optional<int>(1));
  Expect(TitleOf(harness) == "Small" && heard == 0);
}

void TestAClickWithNoOptionOpensNothingAndTheButtonShowsOnlyTheChevron() {
  Harness harness;
  auto placed = harness.MakeWindow().SetContent(
      std::make_unique<Select<int>>(harness.App()));
  Expect(placed.has_value());

  Expect(harness.Run({Click()}) == 1);

  Expect(SentOf<app::OpenPopUp>(harness.Platform()).empty());
  Expect(!placed->get().Selected().has_value());
  Expect(TitleOf(harness).empty());
}

void TestARefusedSetSelectedOrSetEnabledKeepsTheSelection() {
  Harness harness;
  Select<int> &select = PlaceSelect(harness);

  Expect(Is(select.SetSelected(9), Error::kOutOfRange));
  Expect(Is(select.SetEnabled(7, true), Error::kOutOfRange));
  Expect(Is(select.SetEnabled(2, true), Error::kOutOfRange));
  Expect(select.SetEnabled(3, false).has_value());
  Expect(Is(select.SetSelected(3), Error::kOutOfRange));
  Expect(select.SetSelected(2).has_value());
  Expect(select.Selected() == std::optional<int>(2));
  Expect(select.SetEnabled(1, false).has_value());
  Expect(select.Selected() == std::optional<int>(2));
  Expect(Is(select.SetSelected(2), Error::kOutOfRange));
}

void TestUpAndDownSelectTheNeighboursSkippingSeparatorsAndStopAtTheEnds() {
  Harness harness;
  std::vector<int> heard;
  const Select<int> &select = PlaceHeardSelect(harness, heard);

  Expect(harness.Run({KeyDown(kUp), KeyDown(kDown), KeyDown(kDown),
                      KeyDown(kDown)}) == 1);

  Expect(select.Selected() == std::optional<int>(3));
  Expect(heard == (std::vector<int>{2, 3}));
  Expect(TitleOf(harness) == "Large");
}

void TestUpAndDownSkipADisabledOption() {
  Harness harness;
  Select<int> &select = PlaceSelect(harness);
  Expect(select.SetEnabled(1, false).has_value());

  Expect(harness.Run({KeyDown(kDown)}) == 1);

  Expect(select.Selected() == std::optional<int>(3));
}

void TestKeysWhileTheMenuIsOpenAndOnADisabledSelectAreLeftAlone() {
  Harness open;
  const Select<int> &opened = PlaceSelect(open);
  Expect(open.Run({Click(), KeyDown(kDown)}) == 1);
  Expect(opened.Selected() == std::optional<int>(1));

  Harness off;
  Select<int> &disabled = PlaceSelect(off);
  Expect(disabled.SetEnabled(false).has_value());
  Expect(off.Run({Click(), KeyDown(kDown)}) == 1);
  Expect(disabled.Selected() == std::optional<int>(1));
  Expect(SentOf<app::OpenPopUp>(off.Platform()).empty());
}

// Covers: toolkit-polish R2, R4: a select in a disabled container takes no
// key and opens nothing, as one disabled itself, and takes them again once the
// container is enabled.
void TestASelectInADisabledContainerTakesNoKeyAndOpensNothing() {
  constexpr std::uint32_t kInside = 2;
  const auto place = [](Harness &harness, Box *&box, Select<int> *&select) {
    auto made = std::make_unique<Box>();
    auto inner = std::make_unique<Select<int>>(harness.App());
    Expect(inner->AddOption("Small", 1).has_value());
    Expect(inner->AddOption("Medium", 2).has_value());
    select = inner.get();
    Expect(made->Add(std::move(inner)).has_value());
    box = made.get();
    Expect(harness.MakeWindow().SetContent(std::move(made)).has_value());
  };
  const auto down = [] {
    return Messages(app::Key{.window = 1,
                             .keysym = kDown,
                             .text = "",
                             .pressed = true,
                             .repeat = false,
                             .modifiers = 0,
                             .focus = kInside});
  };
  const auto click = [] {
    return Messages(app::Region{.window = 1,
                                .region = kInside,
                                .kind = app::RegionKind::kClicked,
                                .count = 1});
  };

  Harness off;
  Box *box = nullptr;
  Select<int> *select = nullptr;
  place(off, box, select);
  Expect(box->SetEnabled(false).has_value());
  Expect(select->IsEnabled() && !select->IsEnabledInWindow());
  Expect(off.Run({down(), click()}) == 1);
  Expect(select->Selected() == std::optional<int>(1));
  Expect(SentOf<app::OpenPopUp>(off.Platform()).empty());

  Harness on;
  place(on, box, select);
  Expect(box->SetEnabled(false).has_value());
  Expect(box->SetEnabled(true).has_value());
  Expect(on.Run({down()}) == 1);
  Expect(select->Selected() == std::optional<int>(2));
}

// Covers: file-tracking R42: no count of options bounds a select.
void TestASelectHoldsMoreThan32Options() {
  Harness harness;
  Select<int> select(harness.App());
  for (int option = 0; option < 40; ++option) {
    Expect(select.AddOption("Option", option).has_value());
  }
  Expect(select.AddSeparator().has_value());
}

void TestADisabledSelectIsSentDisabled() {
  Harness harness;
  Select<int> &select = PlaceSelect(harness);
  Expect(select.SetEnabled(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetButton>(harness.Platform(), kSelect).item.enabled);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstOptionAddedIsSelectedAndTitlesTheButton();
  TestAClickOpensTheMenuWithTheSelectedOptionChecked();
  TestAPickSelectsRetitlesAndTellsTheApp();
  TestTheNextMenuChecksTheNewSelection();
  TestNothingChosenChangesNothing();
  TestAClickWithNoOptionOpensNothingAndTheButtonShowsOnlyTheChevron();
  TestARefusedSetSelectedOrSetEnabledKeepsTheSelection();
  TestUpAndDownSelectTheNeighboursSkippingSeparatorsAndStopAtTheEnds();
  TestUpAndDownSkipADisabledOption();
  TestKeysWhileTheMenuIsOpenAndOnADisabledSelectAreLeftAlone();
  TestASelectInADisabledContainerTakesNoKeyAndOpensNothing();
  TestASelectHoldsMoreThan32Options();
  TestADisabledSelectIsSentDisabled();
  return check_status();
}
