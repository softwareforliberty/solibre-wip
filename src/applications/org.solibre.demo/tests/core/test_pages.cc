// Covers: toolkit-showcase R28, R30
//
// The demo's table of pages: eight pages in the spec's order, each with its
// header and icon, and its sections with the class names a search finds.
#include "core/pages.h"

#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::demo::DemoPages;
using solibre::demo::PageSpec;
using solibre::testing::Expect;

// The titles of `pages` that `pick` gives, in order.
template <typename Pick>
std::vector<std::string> Titles(const std::vector<PageSpec> &pages, Pick pick) {
  std::vector<std::string> titles;
  titles.reserve(pages.size());
  for (const PageSpec &page : pages) {
    titles.push_back(pick(page));
  }
  return titles;
}

// Covers: toolkit-showcase R28
void TestThePagesAreTheSpecsEightInOrder() {
  const std::vector<std::string> expected{
      "Text",   "Controls",     "Collections",       "Icons & images",
      "Layout", "Window parts", "Windows & dialogs", "Behavior"};

  Expect(Titles(DemoPages(), [](const PageSpec &page) { return page.title; }) ==
         expected);
}

// Covers: toolkit-showcase R28
void TestTheHeadersGroupWidgetsStructureAndToolkit() {
  const std::vector<std::string> expected{"Widgets",   "Widgets",   "Widgets",
                                          "Widgets",   "Structure", "Structure",
                                          "Structure", "Toolkit"};

  Expect(Titles(DemoPages(),
                [](const PageSpec &page) { return page.header; }) == expected);
}

// Covers: toolkit-showcase R26
void TestEachPageHasTheIconOfItsName() {
  const std::vector<std::string> expected{"text",    "controls", "collections",
                                          "icons",   "layout",   "window-parts",
                                          "windows", "behavior"};

  Expect(Titles(DemoPages(), [](const PageSpec &page) { return page.icon; }) ==
         expected);
}

// Covers: toolkit-showcase R30
// Covers: basic-widgets R41: `Number field` follows `Progress bar`, keyed by
// `NumberField`.
void TestEachSectionIsAChildRowKeyedByTheClassesItShows() {
  const auto &pages = DemoPages();
  const std::vector<std::string> controls{
      "Button", "Switch",      "Checkbox",     "Radio group",  "Select",
      "Slider", "Pop-up menu", "Progress bar", "Number field", "Tooltip"};

  std::vector<std::string> titles;
  for (const auto &section : pages.at(1).sections) {
    titles.push_back(section.title);
  }
  Expect(titles == controls);
  // A search of `Switch` or `RadioGroup` finds its child under `Controls`.
  Expect(pages.at(1).sections.at(1).keywords ==
         std::vector<std::string>{"Switch"});
  Expect(pages.at(1).sections.at(3).keywords ==
         std::vector<std::string>{"RadioGroup"});
  Expect(pages.at(1).sections.at(8).keywords ==
         std::vector<std::string>{"NumberField"});
  // The sidebar section names the four parts the demo's window holds.
  Expect(pages.at(5).sections.at(5).keywords.size() == 4);
}

// Covers: canvas-slider R28, R29: the Icons & images page's `Pointer area`
// section follows Image, keyed by `PointerArea`.
void TestTheIconsPageHasAPointerAreaAfterImage() {
  const auto &sections = DemoPages().at(3).sections;

  Expect(sections.size() == 4 && sections.at(3).title == "Pointer area");
  Expect(sections.back().keywords == std::vector<std::string>{"PointerArea"});
}

// The titles of the sections of the page at `place`.
std::vector<std::string> SectionTitles(std::size_t place) {
  std::vector<std::string> titles;
  for (const auto &section : DemoPages().at(place).sections) {
    titles.push_back(section.title);
  }
  return titles;
}

// Covers: toolkit-polish R54: the Layout page's `Corners and edges` section
// follows Box, keyed by `Box`.
void TestTheLayoutPageHasCornersAndEdgesAfterBox() {
  const auto titles = SectionTitles(4);

  Expect(titles.size() == 11 && titles.at(2) == "Box" &&
         titles.at(3) == "Corners and edges" && titles.at(4) == "Separator");
  Expect(DemoPages().at(4).sections.at(3).keywords ==
         std::vector<std::string>{"Box"});
}

// Covers: basic-widgets R41: the Layout page ends with `Group box`, keyed by
// `GroupBox`, and `Collapsible section`, keyed by `CollapsibleSection`, after
// `Grow and shrink`.
void TestTheLayoutPageEndsWithGroupBoxAndCollapsibleSection() {
  const auto titles = SectionTitles(4);
  const auto &sections = DemoPages().at(4).sections;

  Expect(titles.size() == 11 && titles.at(8) == "Grow and shrink" &&
         titles.at(9) == "Group box" && titles.at(10) == "Collapsible section");
  Expect(sections.at(9).keywords == std::vector<std::string>{"GroupBox"});
  Expect(sections.back().keywords ==
         std::vector<std::string>{"CollapsibleSection"});
}

// Covers: basic-widgets R41: the Windows & dialogs page ends with `Input
// dialog`, keyed by `InputDialog`, and `Progress dialog`, keyed by
// `ProgressDialog`, after `About window`.
void TestTheWindowsPageEndsWithInputDialogAndProgressDialog() {
  const auto titles = SectionTitles(6);
  const auto &sections = DemoPages().at(6).sections;

  Expect(titles.size() == 8 && titles.at(5) == "About window" &&
         titles.at(6) == "Input dialog" && titles.at(7) == "Progress dialog");
  Expect(sections.at(6).keywords == std::vector<std::string>{"InputDialog"});
  Expect(sections.back().keywords ==
         std::vector<std::string>{"ProgressDialog"});
}

// Covers: toolkit-polish R40: the Window parts page's first section is two:
// the short bar's, keyed by `Toolbar` and `StatusBar`, and the full-width
// one, keyed by `StatusBar`.
void TestTheWindowPartsPageHasTheShortAndFullWidthStatusBarSections() {
  const auto titles = SectionTitles(5);

  Expect(titles.size() == 6 && titles.at(0) == "Toolbar and short status bar" &&
         titles.at(1) == "Full-width status bar (the default)" &&
         titles.at(2) == "Breadcrumb bar");
  const auto &sections = DemoPages().at(5).sections;
  Expect(sections.at(0).keywords ==
         std::vector<std::string>{"Toolbar", "StatusBar"});
  Expect(sections.at(1).keywords == std::vector<std::string>{"StatusBar"});
}

// Covers: toolkit-polish R39: the Behavior page's sections end with `Linked
// label`, keyed by `Label`, and `Disabled container`, after Reflow.
void TestTheBehaviorPageEndsWithTheLinkedLabelAndDisabledContainerSections() {
  const auto &sections = DemoPages().at(7).sections;
  std::vector<std::string> titles;
  titles.reserve(sections.size());
  for (const auto &section : sections) {
    titles.push_back(section.title);
  }
  Expect(titles ==
         (std::vector<std::string>{"Freeze", "Count", "Reflow", "Linked label",
                                   "Disabled container"}));
  Expect(sections.size() == 5 &&
         sections.at(3).keywords == std::vector<std::string>{"Label"});
}

}  // namespace

int main() {
  TestTheLayoutPageHasCornersAndEdgesAfterBox();
  TestTheWindowPartsPageHasTheShortAndFullWidthStatusBarSections();
  TestTheBehaviorPageEndsWithTheLinkedLabelAndDisabledContainerSections();
  TestThePagesAreTheSpecsEightInOrder();
  TestTheHeadersGroupWidgetsStructureAndToolkit();
  TestEachPageHasTheIconOfItsName();
  TestEachSectionIsAChildRowKeyedByTheClassesItShows();
  TestTheIconsPageHasAPointerAreaAfterImage();
  TestTheLayoutPageEndsWithGroupBoxAndCollapsibleSection();
  TestTheWindowsPageEndsWithInputDialogAndProgressDialog();
  return check_status();
}
