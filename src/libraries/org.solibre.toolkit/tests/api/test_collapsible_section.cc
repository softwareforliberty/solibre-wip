// Covers: basic-widgets R2, R4, R15, R16, R17, R18, R19
//
// The collapsible section over a fake worker: its header, the chevron and name
// that show its state, its title, and the content it shows and hides.
// jscpd:ignore-start (each test names the headers it uses)
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/collapsible_section.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/window.h"

// The numbers are the title's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::CollapsibleSection;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::NodeWithText;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestATitleIsOneTo128BytesOfDisplayText() {
  Harness harness;
  Expect(Is(CollapsibleSection::Make(harness.App(), ""), Error::kOutOfRange));
  Expect(Is(CollapsibleSection::Make(harness.App(), std::string(129, 'a')),
            Error::kOutOfRange));
  Expect(
      Is(CollapsibleSection::Make(harness.App(), "\xff"), Error::kOutOfRange));
  Expect(CollapsibleSection::Make(harness.App(), std::string(128, 'a'))
             .has_value());
}

// The nodes of a section placed as the window's content: the root, 1, then
// the header's button.
constexpr std::uint32_t kHeader = 2;

// A section titled `title`, the content of a new window: node 1.
// jscpd:ignore-start (each test places the widget it makes)
CollapsibleSection &Place(Harness &harness, const std::string &title) {
  auto made = CollapsibleSection::Make(harness.App(), title);
  Expect(made.has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(*made));
  Expect(placed.has_value());
  return placed->get();
}
// jscpd:ignore-end

// The text the header shows.
bool Shows(Harness &harness, const std::string &text) {
  const auto shown = SentOf<app::SetText>(harness.Platform());
  return std::ranges::find(shown, text, &app::SetText::text) != shown.end();
}

// The header's button, as the worker was last told of it.
app::SetButton Header(Harness &harness) {
  return LastFor<app::SetButton>(harness.Platform(), kHeader);
}

// The raster the chevron was last read from, at one pixel a unit.
std::string Chevron(Harness &harness) {
  std::string last;
  for (const std::string &path : harness.Platform().icons.reads) {
    if (path.ends_with("-1x.pam") && path.contains("chevron")) {
      last = path;
    }
  }
  return last;
}

// Gives the harness the theme's chevrons.
void AddChevrons(Harness &harness) {
  harness.Platform().icons.AddThemeIcon("/theme", "chevron-down", 16);
  harness.Platform().icons.AddThemeIcon("/theme", "chevron-right", 16);
}

void TestAnExpandedSectionsHeaderShowsAChevronDownAndItsTitle() {
  Harness harness;
  AddChevrons(harness);
  const CollapsibleSection &section = Place(harness, "Sound");

  Expect(harness.Run() == 1);

  Expect(section.IsExpanded());
  Expect(section.Title() == "Sound");
  Expect(Shows(harness, "Sound"));
  Expect(Header(harness).item.label == "Collapse Sound");
  Expect(Chevron(harness) == "/theme/chevron-down-1x.pam");
}

void TestACollapsedSectionPointsItsChevronRightAndOffersToExpand() {
  Harness harness;
  AddChevrons(harness);
  CollapsibleSection &section = Place(harness, "Sound");

  section.SetExpanded(false);

  Expect(harness.Run() == 1);
  Expect(!section.IsExpanded());
  Expect(Header(harness).item.label == "Expand Sound");
  Expect(Chevron(harness) == "/theme/chevron-right-1x.pam");
}

void TestANewTitleRenamesTheHeaderAndARefusedOneChangesNothing() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");

  Expect(section.SetTitle("Video").has_value());
  Expect(Is(section.SetTitle(""), Error::kOutOfRange));
  Expect(Is(section.SetTitle(std::string(129, 'a')), Error::kOutOfRange));

  Expect(harness.Run() == 1);
  Expect(section.Title() == "Video");
  Expect(Shows(harness, "Video"));
  Expect(Header(harness).item.label == "Collapse Video");
}

// R17: the header is the section's one Tab stop, so it is one button.
void TestTheHeaderIsTheSectionsOneButton() {
  Harness harness;
  (void)Place(harness, "Sound");

  Expect(harness.Run() == 1);

  int buttons = 0;
  for (const auto &added : SentOf<app::NodeAdd>(harness.Platform())) {
    buttons += added.kind == app::NodeKind::kButton ? 1 : 0;
  }
  Expect(buttons == 1);
  Expect(ParentOf(harness, kHeader) == 1);
}

// R4, toolkit-polish R55: the ring setting is the header's.
void TestTheFocusRingSettingCoversTheHeader() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");

  Expect(section.SetFocusRing(false).has_value());

  Expect(harness.Run() == 1);
  Expect(!Header(harness).item.focus_ring);
}

// A click of the pointer, Space or Enter on the header.
Batch ClickOnTheHeader() {
  return Messages(app::Region{.window = 1,
                              .region = kHeader,
                              .kind = app::RegionKind::kClicked,
                              .count = 1});
}

void TestAClickTellsTheHandlerOnceWithTheNewStateAfterTheSectionHasIt() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");
  std::vector<bool> heard;
  section.OnToggled([&heard, &section](bool expanded) {
    Expect(section.IsExpanded() == expanded);
    heard.push_back(expanded);
  });

  Expect(harness.Run({ClickOnTheHeader()}) == 1);

  Expect(heard == std::vector<bool>{false});
  Expect(Header(harness).item.label == "Expand Sound");
}

// The box the content shown as `text` is in, as the worker was last told.
app::SetBox ContentBox(Harness &harness, const std::string &text) {
  return LastFor<app::SetBox>(harness.Platform(),
                              ParentOf(harness, NodeWithText(harness, text)));
}

// A section holding a label of "Inside".
CollapsibleSection &Filled(Harness &harness) {
  CollapsibleSection &section = Place(harness, "Sound");
  Expect(section.SetContent(std::make_unique<Label>("Inside")).has_value());
  return section;
}

void TestTheContentShowsUnderTheHeader() {
  Harness harness;
  (void)Filled(harness);

  Expect(harness.Run() == 1);

  Expect(!ContentBox(harness, "Inside").hidden);
  Expect(ParentOf(harness, ContentBox(harness, "Inside").node) == 1);
}

void TestCollapsingHidesTheContentAndExpandingShowsItAgain() {
  Harness harness;
  CollapsibleSection &section = Filled(harness);

  InTurns(harness, {[&section] { section.SetExpanded(false); },
                    [&section] { section.SetExpanded(true); }});

  std::vector<bool> hidden;
  const std::uint32_t box = ContentBox(harness, "Inside").node;
  for (const auto &set : SentOf<app::SetBox>(harness.Platform())) {
    if (set.node == box) {
      hidden.push_back(set.hidden);
    }
  }
  Expect(hidden.size() >= 2 && hidden[hidden.size() - 2] && !hidden.back());
  // Hidden, not removed: the label is made once.
  Expect(std::ranges::count(SentOf<app::SetText>(harness.Platform()), "Inside",
                            &app::SetText::text) == 1);
}

void TestContentPutInACollapsedSectionIsHiddenAtOnce() {
  Harness harness;
  CollapsibleSection &section = Filled(harness);
  section.SetExpanded(false);

  Expect(section.SetContent(std::make_unique<Label>("New")).has_value());

  Expect(harness.Run() == 1);
  Expect(ContentBox(harness, "New").hidden);
}

// R15: with no content there is no gap, so its box stays hidden.
void TestAnExpandedSectionWithNoContentKeepsItsBoxHidden() {
  Harness harness;
  (void)Place(harness, "Sound");

  Expect(harness.Run() == 1);

  int hidden = 0;
  for (const auto &added : SentOf<app::NodeAdd>(harness.Platform())) {
    if (added.parent == 1 && added.kind == app::NodeKind::kBox) {
      hidden +=
          LastFor<app::SetBox>(harness.Platform(), added.node).hidden ? 1 : 0;
    }
  }
  Expect(hidden == 1);
}

// R19
void TestASectionWithNoContentStillToggles() {
  Harness harness;
  const CollapsibleSection &section = Place(harness, "Sound");

  Expect(harness.Run({ClickOnTheHeader()}) == 1);

  Expect(!section.IsExpanded());
}

// R4, R17: a disabled section doesn't toggle, whatever the worker reports.
void TestAClickOnADisabledSectionChangesNothing() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");
  int heard = 0;
  section.OnToggled([&heard](bool) { ++heard; });
  Expect(section.SetEnabled(false).has_value());

  Expect(harness.Run({ClickOnTheHeader()}) == 1);

  Expect(section.IsExpanded() && heard == 0);
}

// Covers: basic-widgets R16: the click on the inner header was made while it
// still showed, and comes once the outer section has hidden it.
void TestAClickThatComesOnceTheSectionIsHiddenChangesNothing() {
  constexpr std::uint32_t kInnerHeader = 8;
  Harness harness;
  CollapsibleSection &outer = Place(harness, "Sound");
  auto made = CollapsibleSection::Make(harness.App(), "Inner");
  Expect(made.has_value());
  auto placed = outer.SetContent(std::move(*made));
  Expect(placed.has_value());
  const CollapsibleSection &inner = placed->get();
  int heard = 0;
  placed->get().OnToggled([&heard](bool) { ++heard; });

  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = kHeader,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1},
                               app::Region{.window = 1,
                                           .region = kInnerHeader,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1})}) == 1);

  Expect(ParentOf(harness, ParentOf(harness, NodeWithText(harness, "Inner"))) ==
         kInnerHeader);
  Expect(!outer.IsExpanded());
  Expect(inner.IsExpanded() && heard == 0);
}

// R17
void TestSetExpandedTellsNoHandler() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");
  int heard = 0;
  section.OnToggled([&heard](bool) { ++heard; });

  section.SetExpanded(false);
  section.SetExpanded(true);

  Expect(harness.Run() == 1);
  Expect(heard == 0);
}

// R4, toolkit-polish R55: the content keeps its own ring setting.
void TestTheFocusRingSettingDoesNotCoverTheContent() {
  Harness harness;
  CollapsibleSection &section = Place(harness, "Sound");
  Expect(section.SetContent(std::make_unique<Button>("Inside")).has_value());

  Expect(section.SetFocusRing(false).has_value());

  Expect(harness.Run() == 1);
  const std::uint32_t button =
      ParentOf(harness, NodeWithText(harness, "Inside"));
  Expect(LastFor<app::SetButton>(harness.Platform(), button).item.focus_ring);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATitleIsOneTo128BytesOfDisplayText();
  TestAnExpandedSectionsHeaderShowsAChevronDownAndItsTitle();
  TestACollapsedSectionPointsItsChevronRightAndOffersToExpand();
  TestANewTitleRenamesTheHeaderAndARefusedOneChangesNothing();
  TestTheHeaderIsTheSectionsOneButton();
  TestTheFocusRingSettingCoversTheHeader();
  TestAClickTellsTheHandlerOnceWithTheNewStateAfterTheSectionHasIt();
  TestTheContentShowsUnderTheHeader();
  TestCollapsingHidesTheContentAndExpandingShowsItAgain();
  TestContentPutInACollapsedSectionIsHiddenAtOnce();
  TestAnExpandedSectionWithNoContentKeepsItsBoxHidden();
  TestASectionWithNoContentStillToggles();
  TestAClickOnADisabledSectionChangesNothing();
  TestAClickThatComesOnceTheSectionIsHiddenChangesNothing();
  TestSetExpandedTellsNoHandler();
  TestTheFocusRingSettingDoesNotCoverTheContent();
  return check_status();
}
