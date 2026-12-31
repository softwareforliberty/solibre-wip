// Covers: toolkit-demo R10, R27, R56
// Covers: toolkit-parts R14, R26, R50, R70, R72
// Covers: text-editor R4, R15
// Covers: spreadsheet R13, R34, R35
//
// The scene's rules and limits as predicates, each at and past its bound.
#include "scene/rules.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/limits.h"

// The numbers are the spec's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

constexpr std::size_t kWindowText = std::size_t{256} * 1024;

namespace scene = solibre::display::scene;
using scene::Check;
using scene::ItemBounds;
using scene::Kind;
using scene::Rule;
using solibre::testing::Expect;

// Whether the check passes.
bool Passes(const Check &check) { return check.has_value(); }

// Whether the check fails with that rule.
bool Fails(const Check &check, Rule rule) {
  return !check.has_value() && check.error() == rule;
}

void TestTheCountsPassBelowTheirLimitAndFailAt() {
  Expect(Passes(scene::CheckChanges(4095)));
  Expect(Fails(scene::CheckChanges(4096), Rule::kTooManyChanges));
  Expect(Passes(scene::CheckWindowCount(255)));
  Expect(Fails(scene::CheckWindowCount(256), Rule::kTooManyWindows));
  Expect(Passes(scene::CheckNodeCount(4095)));
  Expect(Fails(scene::CheckNodeCount(4096), Rule::kTooManyNodes));
  Expect(Passes(scene::CheckDepth(31)));
  Expect(Fails(scene::CheckDepth(32), Rule::kTooDeep));
}

void TestAWindowsDevicePixelsAreLimitedAcrossAndInAll() {
  Expect(Passes(scene::CheckDevicePixelsAcross(8192)));
  Expect(Fails(scene::CheckDevicePixelsAcross(8193), Rule::kWindowTooWide));
  Expect(Passes(scene::CheckTotalDevicePixels(64LL * 1024 * 1024)));
  Expect(Fails(scene::CheckTotalDevicePixels(64LL * 1024 * 1024 + 1),
               Rule::kTooManyDevicePixels));
}

void TestAWindowsMinimumIs64UpToItsSize() {
  Expect(Passes(scene::CheckWindowMinimum(64, 64, 64, 64)));
  Expect(Passes(scene::CheckWindowMinimum(100, 80, 100, 80)));
  Expect(Fails(scene::CheckWindowMinimum(63, 64, 200, 200),
               Rule::kMinimumOutOfRange));
  Expect(Fails(scene::CheckWindowMinimum(64, 63, 200, 200),
               Rule::kMinimumOutOfRange));
  Expect(Fails(scene::CheckWindowMinimum(201, 64, 200, 200),
               Rule::kMinimumOutOfRange));
  Expect(Fails(scene::CheckWindowMinimum(64, 201, 200, 200),
               Rule::kMinimumOutOfRange));
}

// Covers: desktop R35
void TestADesktopWindowIsAtLeastOneUnitAndANormalOneItsMinimum() {
  using scene::WindowKind;
  Expect(Passes(scene::CheckWindowSize(WindowKind::kNormal, 64, 64, 64)));
  Expect(Fails(scene::CheckWindowSize(WindowKind::kNormal, 63, 64, 64),
               Rule::kWindowTooSmall));
  Expect(Fails(scene::CheckWindowSize(WindowKind::kNormal, 64, 63, 64),
               Rule::kWindowTooSmall));
  Expect(Passes(scene::CheckWindowSize(WindowKind::kNormal, 120, 100, 100)));
  Expect(Fails(scene::CheckWindowSize(WindowKind::kNormal, 99, 100, 100),
               Rule::kWindowTooSmall));
  for (const WindowKind kind :
       {WindowKind::kBar, WindowKind::kDock, WindowKind::kMenu}) {
    Expect(Passes(scene::CheckWindowSize(kind, 1, 1, 64)));
    Expect(Passes(scene::CheckWindowSize(kind, 1280, 28, 64)));
    Expect(
        Fails(scene::CheckWindowSize(kind, 0, 28, 64), Rule::kWindowTooSmall));
    Expect(
        Fails(scene::CheckWindowSize(kind, 28, 0, 64), Rule::kWindowTooSmall));
  }
}

void TestOnlyAContainerHoldsChildren() {
  for (const Kind parent :
       {Kind::kBox, Kind::kButton, Kind::kScroll, Kind::kList}) {
    Expect(Passes(scene::CheckChild(parent, Kind::kText, 0)));
  }
  // Covers: system-settings R11: a switch's parent rules are a field's.
  for (const Kind parent : {Kind::kText, Kind::kField, Kind::kTextArea,
                            Kind::kSwitch, Kind::kSurface, Kind::kRegion}) {
    Expect(Fails(scene::CheckChild(parent, Kind::kBox, 0),
                 Rule::kParentHoldsNothing));
  }
}

// Covers: toolkit-showcase R22, R23, R9: a choice holds its text and its mark
// and is a control; a divider holds nothing.
void TestAChoiceIsAControlThatHoldsChildrenAndADividerHoldsNone() {
  Expect(Passes(scene::CheckChild(Kind::kChoice, Kind::kText, 0)));
  Expect(Passes(scene::CheckChild(Kind::kChoice, Kind::kBox, 3)));
  Expect(Fails(scene::CheckChild(Kind::kDivider, Kind::kBox, 0),
               Rule::kParentHoldsNothing));
  Expect(scene::IsControl(Kind::kChoice));
  Expect(scene::IsControl(Kind::kField));
  Expect(!scene::IsControl(Kind::kBox));
  Expect(!scene::IsControl(Kind::kText));
  Expect(!scene::IsControl(Kind::kDivider));
}

void TestAControlIsNotUnderAButton() {
  for (const Kind control : {Kind::kButton, Kind::kField, Kind::kTextArea,
                             Kind::kSwitch, Kind::kChoice, Kind::kList}) {
    Expect(Fails(scene::CheckChild(Kind::kButton, control, 0),
                 Rule::kControlUnderButton));
    Expect(Passes(scene::CheckChild(Kind::kBox, control, 0)));
  }
  for (const Kind other : {Kind::kBox, Kind::kScroll, Kind::kText,
                           Kind::kSurface, Kind::kRegion}) {
    Expect(Passes(scene::CheckChild(Kind::kButton, other, 0)));
  }
}

void TestAScrollHoldsExactlyOneChild() {
  Expect(Passes(scene::CheckChild(Kind::kScroll, Kind::kBox, 0)));
  Expect(Fails(scene::CheckChild(Kind::kScroll, Kind::kBox, 1),
               Rule::kScrollHoldsOne));
  Expect(Passes(scene::CheckChild(Kind::kBox, Kind::kBox, 1000)));
}

void TestARowIsBelowTheRowsAndNotHeld() {
  Expect(Passes(scene::CheckRow(0, 1, false)));
  Expect(Passes(scene::CheckRow(999999, 1000000, false)));
  Expect(Fails(scene::CheckRow(1000000, 1000000, false), Rule::kRowOutOfRange));
  Expect(Fails(scene::CheckRow(0, 0, false), Rule::kRowOutOfRange));
  Expect(Fails(scene::CheckRow(3, 10, true), Rule::kRowHeld));
}

void TestTheRowsStayAboveEveryHeldRow() {
  Expect(Passes(scene::CheckRowsAgainst(0, std::nullopt)));
  Expect(Passes(scene::CheckRowsAgainst(5, 4)));
  Expect(Fails(scene::CheckRowsAgainst(4, 4), Rule::kRowsBelowChild));
  Expect(Fails(scene::CheckRowsAgainst(0, 0), Rule::kRowsBelowChild));
}

void TestBeforeIsZeroOrAChildOfTheParentAndNeverUnderAList() {
  Expect(Passes(scene::CheckBefore(0, Kind::kBox, false)));
  Expect(Passes(scene::CheckBefore(0, Kind::kList, false)));
  Expect(Passes(scene::CheckBefore(7, Kind::kBox, true)));
  Expect(
      Fails(scene::CheckBefore(7, Kind::kBox, false), Rule::kBeforeNotAChild));
  Expect(
      Fails(scene::CheckBefore(7, Kind::kList, true), Rule::kBeforeUnderList));
  Expect(
      Fails(scene::CheckBefore(7, Kind::kList, false), Rule::kBeforeUnderList));
}

void TestAMaximumIsNotBelowItsMinimum() {
  const int none = scene::kNoMaximum;
  Expect(Passes(scene::CheckItem(ItemBounds{.min_width = 0,
                                            .max_width = none,
                                            .min_height = 0,
                                            .max_height = none})));
  Expect(Passes(scene::CheckItem(ItemBounds{
      .min_width = 10, .max_width = 10, .min_height = 20, .max_height = 20})));
  Expect(Fails(scene::CheckItem(ItemBounds{.min_width = 10,
                                           .max_width = 9,
                                           .min_height = 0,
                                           .max_height = none}),
               Rule::kMaximumBelowMinimum));
  Expect(Fails(scene::CheckItem(ItemBounds{.min_width = 0,
                                           .max_width = none,
                                           .min_height = 20,
                                           .max_height = 19}),
               Rule::kMaximumBelowMinimum));
  Expect(Passes(scene::CheckItem(ItemBounds{
      .min_width = 0, .max_width = 0, .min_height = 0, .max_height = 0})));
}

void TestAFieldsTextIsNoLongerThanItsMaximumInCodePoints() {
  Expect(Passes(scene::CheckFieldText("", 1)));
  Expect(Passes(scene::CheckFieldText("abc", 3)));
  Expect(Fails(scene::CheckFieldText("abcd", 3), Rule::kFieldTextTooLong));
  // Two code points in four bytes; three in six.
  Expect(Passes(scene::CheckFieldText("\xC3\xA9\xE2\x82\xAC", 2)));
  Expect(Fails(scene::CheckFieldText("\xC3\xA9\xE2\x82\xAC", 1),
               Rule::kFieldTextTooLong));
  Expect(Passes(scene::CheckFieldText("\xF0\x9F\x98\x80", 1)));
}

void TestATextNodesTextIsAtMost4096Bytes() {
  Expect(Passes(scene::CheckText(std::string(4096, 'a'))));
  Expect(Fails(scene::CheckText(std::string(4097, 'a')), Rule::kTextTooLong));
}

void TestAWindowHoldsFourTextAreas() {
  scene::WindowCounts counts;
  counts.text_areas = 3;
  Expect(Passes(counts.CheckTextArea()));
  counts.text_areas = 4;
  Expect(Fails(counts.CheckTextArea(), Rule::kTooManyTextAreas));
}

// Covers: grid-cell-editor R1: a grid holds one field, its cell editor, and
// nothing else.
void TestAGridHoldsOneFieldAndNothingElse() {
  Expect(Passes(scene::CheckChild(Kind::kGrid, Kind::kField, 0)));
  Expect(Fails(scene::CheckChild(Kind::kGrid, Kind::kField, 1),
               Rule::kParentHoldsNothing));
  Expect(Fails(scene::CheckChild(Kind::kGrid, Kind::kText, 0),
               Rule::kParentHoldsNothing));
  Expect(Fails(scene::CheckChild(Kind::kGrid, Kind::kGrid, 0),
               Rule::kParentHoldsNothing));
}

// A grid is a control, so it is held as a field is.
void TestAGridsParentRulesAreAFields() {
  for (const Kind parent :
       {Kind::kBox, Kind::kButton, Kind::kScroll, Kind::kList, Kind::kText,
        Kind::kField, Kind::kSurface, Kind::kRegion}) {
    for (const std::size_t held : {std::size_t{0}, std::size_t{1}}) {
      const auto grid = scene::CheckChild(parent, Kind::kGrid, held);
      const auto field = scene::CheckChild(parent, Kind::kField, held);
      Expect(grid.has_value() == field.has_value());
      Expect(grid.has_value() || grid.error() == field.error());
    }
  }
  Expect(Fails(scene::CheckChild(Kind::kButton, Kind::kGrid, 0),
               Rule::kControlUnderButton));
  Expect(Passes(scene::CheckChild(Kind::kBox, Kind::kGrid, 3)));
}

void TestAWindowHoldsOneGrid() {
  scene::WindowCounts counts;
  Expect(Passes(counts.CheckGrid()));
  counts.grids = 1;
  Expect(Fails(counts.CheckGrid(), Rule::kTooManyGrids));
  Expect(scene::kMaxGrids == 1);
}

// A grid's `linked-field`, and the `field` of an `open-edit`, name a field.
void TestAGridsLinkedFieldAndCellEditorAreFieldNodes() {
  Expect(scene::IsGridField(Kind::kField));
  for (const Kind kind : {Kind::kBox, Kind::kButton, Kind::kScroll, Kind::kList,
                          Kind::kText, Kind::kTextArea, Kind::kSwitch,
                          Kind::kGrid, Kind::kSurface, Kind::kRegion}) {
    Expect(!scene::IsGridField(kind));
  }
}

// A grid message's `node` is a grid.
void TestAGridMessagesNodeIsAGrid() {
  Expect(scene::IsGridNode(Kind::kGrid));
  for (const Kind kind : {Kind::kBox, Kind::kButton, Kind::kScroll, Kind::kList,
                          Kind::kText, Kind::kField, Kind::kTextArea,
                          Kind::kSwitch, Kind::kSurface, Kind::kRegion}) {
    Expect(!scene::IsGridNode(kind));
  }
}

void TestTheLimitsOfAGridAreTheSpecs() {
  Expect(scene::kMaxGridRows == 1000000);
  Expect(scene::kMaxGridColumns == 1024);
  Expect(scene::kMaxCellTextBytes == 256);
  Expect(scene::kMaxCellsPerSet == 256);
  Expect(scene::kMaxCellSetTextBytes == 8192);
  Expect(scene::kMaxGridEditBytes == 1024);
}

void TestTheLimitsOfTextAreasAndOpensAreTheSpecs() {
  Expect(scene::kMaxTextAreas == 4);
  Expect(scene::kMaxAreaEditInlineBytes == 8192);
  Expect(scene::kMaxKeptOpens == 8);
  Expect(scene::kMaxOpenPathBytes == 4095);
}

void TestAWindowHolds256KiBOfTextAnd256Motions() {
  scene::WindowCounts counts;
  Expect(Passes(counts.CheckText(kWindowText)));
  Expect(Fails(counts.CheckText(kWindowText + 1), Rule::kWindowTextTooLong));
  counts.text_bytes = 100;
  Expect(Passes(counts.CheckText(kWindowText - 100)));
  Expect(Fails(counts.CheckText(kWindowText - 99), Rule::kWindowTextTooLong));
  counts.motions = 255;
  Expect(Passes(counts.CheckMotion()));
  counts.motions = 256;
  Expect(Fails(counts.CheckMotion(), Rule::kTooManyMotions));
  counts.nodes = 4095;
  Expect(Passes(counts.CheckNode()));
  counts.nodes = 4096;
  Expect(Fails(counts.CheckNode(), Rule::kTooManyNodes));
}

// Covers: desktop R68, system-settings R11, R14, spreadsheet R35: the four
// roles the desktop adds to toolkit-demo's nine, text-editor's `text-area`,
// the `switch` and the `grid`.
// Covers: toolkit-showcase Accessibility roles: and the six the showcase adds;
// toolkit-polish R50: and the checkable menu item's.
// Covers: canvas-slider R19: and the slider's.
void TestTheAccessibilityRolesAreTheSpecsTwentyFive() {
  for (const char *role :
       {"window", "group",     "button",   "text-field",        "label",
        "list",   "list-item", "image",    "progress",          "menu-bar",
        "menu",   "menu-item", "toolbar",  "text-area",         "switch",
        "grid",   "link",      "checkbox", "radio-group",       "radio",
        "select", "separator", "heading",  "menu-item-checkbox"}) {
    Expect(scene::IsAccessibilityRole(role));
  }
  Expect(scene::IsAccessibilityRole("slider"));
  for (const char *role : {"", "Window", "text", "Checkbox", "button ",
                           "list-items", "menubar", "Menu"}) {
    Expect(!scene::IsAccessibilityRole(role));
  }
}

// R27: a role is one of the thirteen, or empty.
void TestARoleIsAnAccessibilityRoleOrEmpty() {
  Expect(scene::CheckRole("").has_value());
  Expect(scene::CheckRole("progress").has_value());
  Expect(scene::CheckRole("list-item").has_value());
  Expect(scene::CheckRole("text-area").has_value());
  const auto bad = scene::CheckRole("Checkbox");
  Expect(!bad.has_value() && bad.error() == Rule::kUnknownRole);
  Expect(!scene::CheckRole("Window").has_value());
  Expect(scene::CheckRole("radio-group").has_value());
}

// Covers: toolkit-parts R11, R14: a panel window is sized as a normal one.
void TestAPanelWindowIsAtLeastItsMinimumAsANormalOneIs() {
  using scene::WindowKind;
  Expect(Passes(scene::CheckWindowSize(WindowKind::kPanel, 240, 200, 64)));
  Expect(Fails(scene::CheckWindowSize(WindowKind::kPanel, 63, 200, 64),
               Rule::kWindowTooSmall));
}

// Covers: toolkit-parts R14: the desktop's connection asks for no panel
// window, no pop-up menu and no owner.
void TestTheDesktopAsksForNoPanelPopUpOrOwner() {
  Expect(Passes(scene::CheckPanelFrom(false)));
  Expect(Fails(scene::CheckPanelFrom(true), Rule::kPanelFromDesktop));
  Expect(Passes(scene::CheckPopUpFrom(false)));
  Expect(Fails(scene::CheckPopUpFrom(true), Rule::kPopUpFromDesktop));
  Expect(Passes(scene::CheckOwner(false, true)));
  Expect(Fails(scene::CheckOwner(true, true), Rule::kOwnerFromDesktop));
}

// Covers: toolkit-parts R14, R26: an owner is the sender's own shown normal
// window, an anchor a node of the owner's window.
void TestAnOwnerIsAShownNormalWindowAndAnAnchorANode() {
  Expect(Fails(scene::CheckOwner(false, false), Rule::kOwnerNotAWindow));
  Expect(Passes(scene::CheckAnchor(true)));
  Expect(Fails(scene::CheckAnchor(false), Rule::kAnchorNotANode));
}

// Covers: toolkit-parts R14, R26: the worker alone builds a pop-up's tree and
// a desktop menu's, so a node message naming one is a rule broken.
void TestANodeMessageNamesNoPopUpOrDesktopMenuWindow() {
  Expect(Passes(scene::CheckNodeMessageWindow(false)));
  Expect(Fails(scene::CheckNodeMessageWindow(true), Rule::kPopUpTreeMessage));
}

// Covers: toolkit-parts R14: only a `menu` window carries items.
void TestOnlyAMenuWindowCarriesItems() {
  using scene::WindowKind;
  Expect(Passes(scene::CheckWindowHasItems(WindowKind::kMenu, true)));
  Expect(Fails(scene::CheckWindowHasItems(WindowKind::kMenu, false),
               Rule::kMenuHasNoItems));
  for (const WindowKind kind : {WindowKind::kNormal, WindowKind::kPanel,
                                WindowKind::kBar, WindowKind::kDock}) {
    Expect(Passes(scene::CheckWindowHasItems(kind, false)));
    Expect(
        Fails(scene::CheckWindowHasItems(kind, true), Rule::kItemsOnlyForMenu));
  }
}

// Covers: toolkit-parts R70: a tab's title is 1 to 32 bytes of display text.
void TestATabTitleIs1To32BytesOfDisplayText() {
  Expect(Passes(scene::CheckTabTitle("Basics")));
  Expect(Passes(scene::CheckTabTitle("x")));
  Expect(Passes(scene::CheckTabTitle(std::string(32, 'a'))));
  Expect(Fails(scene::CheckTabTitle(""), Rule::kTabTitleInvalid));
  Expect(Fails(scene::CheckTabTitle(std::string(33, 'a')),
               Rule::kTabTitleInvalid));
  Expect(Fails(scene::CheckTabTitle("a\nb"), Rule::kTabTitleInvalid));
  Expect(Fails(scene::CheckTabTitle("\xC3"), Rule::kTabTitleInvalid));
}

// Covers: toolkit-parts R70, R50, R24, Limits
void TestTheNewLimitsAreTheSpecs() {
  Expect(scene::kMaxWatches == 64);
  Expect(scene::kMaxTabs == 16);
  Expect(scene::kMaxTabTitleBytes == 32);
  Expect(scene::kMaxUndoNameBytes == 59);
  Expect(scene::kMaxUndoLimit == 1000);
}

// Covers: canvas-slider R24: a length of an item is up to 32,768 units.
void TestAnItemsLengthIsUpTo32768Units() {
  Expect(scene::kMaxLengthUnits == 32768);
}

// Covers: canvas-slider R11, R19: a box that reports its pointer, or takes the
// focus, is never under a button.
void TestAPointerBoxUnderAButtonIsRefused() {
  Expect(
      Fails(scene::CheckPointerBox(true, 1, false), Rule::kControlUnderButton));
  Expect(
      Fails(scene::CheckPointerBox(true, 0, true), Rule::kControlUnderButton));
  Expect(Passes(scene::CheckPointerBox(true, 0, false)));
  Expect(Passes(scene::CheckPointerBox(false, 1, true)));
}

// Covers: canvas-slider R26: pixels are left out only where the surface holds
// some of the same size.
void TestASurfaceKeepsOnlyPixelsItHoldsOfTheSameSize() {
  const scene::PixelSize tile{.width = 256, .height = 128};
  Expect(scene::KeepsPixels(tile, tile));
  Expect(!scene::KeepsPixels(std::nullopt, tile));
  Expect(!scene::KeepsPixels(tile, {.width = 128, .height = 128}));
  Expect(!scene::KeepsPixels(tile, {.width = 256, .height = 256}));
}

// Covers: toolkit-showcase R47, Limits: a tooltip is empty or 1 to 255 bytes
// of display text.
void TestATooltipIsEmptyOr1To255BytesOfDisplayText() {
  Expect(Passes(scene::CheckTooltip("")));
  Expect(Passes(scene::CheckTooltip("Save")));
  Expect(Passes(scene::CheckTooltip(std::string(255, 'a'))));
  Expect(
      Fails(scene::CheckTooltip(std::string(256, 'a')), Rule::kTooltipInvalid));
  Expect(Fails(scene::CheckTooltip("a\nb"), Rule::kTooltipInvalid));
  Expect(Fails(scene::CheckTooltip("\xC3"), Rule::kTooltipInvalid));
}

// Covers: toolkit-showcase R9, Limits: a divider's pane is a sibling box and
// its minimum is not above its maximum.
void TestADividersPaneIsASiblingBoxAndItsMinimumIsNotAboveItsMaximum() {
  Expect(Passes(scene::CheckDivider(true, 160, 320)));
  Expect(Passes(scene::CheckDivider(true, 200, 200)));
  Expect(
      Fails(scene::CheckDivider(true, 321, 320), Rule::kDividerRangeInverted));
  Expect(Fails(scene::CheckDivider(false, 160, 320),
               Rule::kDividerPaneNotASibling));
  Expect(Fails(scene::CheckDivider(false, 321, 320),
               Rule::kDividerPaneNotASibling));
}

// Covers: toolkit-showcase R4: a focus stop is -1 or a node inside its box.
void TestAFocusStopIsNoneOrANodeInsideItsBox() {
  Expect(Passes(scene::CheckFocusStop(-1, false)));
  Expect(Passes(scene::CheckFocusStop(7, true)));
  Expect(Fails(scene::CheckFocusStop(7, false), Rule::kFocusStopOutsideBox));
}

// Covers: toolkit-showcase R23: a radio option is never mixed.
void TestARadioChoiceIsNeverMixed() {
  using scene::ChoiceShape;
  using scene::ChoiceState;
  Expect(Passes(scene::CheckChoice(ChoiceShape::kBox, ChoiceState::kMixed)));
  Expect(Passes(scene::CheckChoice(ChoiceShape::kRadio, ChoiceState::kOn)));
  Expect(Passes(scene::CheckChoice(ChoiceShape::kRadio, ChoiceState::kOff)));
  Expect(Fails(scene::CheckChoice(ChoiceShape::kRadio, ChoiceState::kMixed),
               Rule::kRadioMixed));
}

// Covers: toolkit-showcase R23: a radio group is the radio choices under one
// parent.
void TestARadioGroupIsTheRadioChoicesUnderOneParent() {
  using scene::ChoiceShape;
  using scene::Sibling;
  using Group = std::vector<std::size_t>;
  const std::vector<Sibling> children = {
      {.kind = Kind::kText, .shape = ChoiceShape::kBox},
      {.kind = Kind::kChoice, .shape = ChoiceShape::kRadio},
      {.kind = Kind::kChoice, .shape = ChoiceShape::kBox},
      {.kind = Kind::kChoice, .shape = ChoiceShape::kRadio},
      {.kind = Kind::kBox, .shape = ChoiceShape::kRadio},
      {.kind = Kind::kChoice, .shape = ChoiceShape::kRadio}};
  const Group group = {1, 3, 5};
  Expect(scene::RadioGroup(children, 1) == group);
  Expect(scene::RadioGroup(children, 5) == group);
  Expect(scene::RadioGroup(children, 0).empty());
  Expect(scene::RadioGroup(children, 2).empty());
  Expect(scene::RadioGroup(children, 4).empty());
  Expect(scene::RadioGroup(children, 6).empty());
}

// Covers: toolkit-showcase Limits
void TestTheShowcaseLimitsAreTheSpecs() {
  Expect(scene::kMaxTooltipBytes == 255);
  Expect(scene::kMaxSidebarRows == 512);
  Expect(scene::kMaxSidebarKeywords == 16);
  Expect(scene::kMaxSidebarKeywordBytes == 64);
  Expect(scene::kMinRadioOptions == 2);
  Expect(scene::kMaxRadioOptions == 16);
  Expect(scene::kMaxPages == 64);
  Expect(scene::kMaxDividerUnits == 4096);
}

void TestEveryRuleHasAProblemText() {
  for (std::uint8_t at = 0; at < static_cast<std::uint8_t>(Rule::kCount);
       ++at) {
    Expect(!scene::Describe(static_cast<Rule>(at)).empty());
  }
  Expect(scene::Describe(Rule::kTooManyChanges) ==
         "more than 4096 changes before a commit");
  Expect(scene::Describe(Rule::kTooManyDevicePixels) ==
         "windows are more than 64 Mi device pixels in all");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCountsPassBelowTheirLimitAndFailAt();
  TestAGridHoldsOneFieldAndNothingElse();
  TestAGridsParentRulesAreAFields();
  TestAWindowHoldsOneGrid();
  TestAGridsLinkedFieldAndCellEditorAreFieldNodes();
  TestAGridMessagesNodeIsAGrid();
  TestTheLimitsOfAGridAreTheSpecs();
  TestAWindowsDevicePixelsAreLimitedAcrossAndInAll();
  TestAWindowsMinimumIs64UpToItsSize();
  TestADesktopWindowIsAtLeastOneUnitAndANormalOneItsMinimum();
  TestOnlyAContainerHoldsChildren();
  TestAChoiceIsAControlThatHoldsChildrenAndADividerHoldsNone();
  TestAControlIsNotUnderAButton();
  TestAScrollHoldsExactlyOneChild();
  TestARowIsBelowTheRowsAndNotHeld();
  TestTheRowsStayAboveEveryHeldRow();
  TestBeforeIsZeroOrAChildOfTheParentAndNeverUnderAList();
  TestAMaximumIsNotBelowItsMinimum();
  TestAFieldsTextIsNoLongerThanItsMaximumInCodePoints();
  TestATextNodesTextIsAtMost4096Bytes();
  TestAWindowHoldsFourTextAreas();
  TestTheLimitsOfTextAreasAndOpensAreTheSpecs();
  TestAWindowHolds256KiBOfTextAnd256Motions();
  TestTheAccessibilityRolesAreTheSpecsTwentyFive();
  TestARoleIsAnAccessibilityRoleOrEmpty();
  TestAPanelWindowIsAtLeastItsMinimumAsANormalOneIs();
  TestTheDesktopAsksForNoPanelPopUpOrOwner();
  TestAnOwnerIsAShownNormalWindowAndAnAnchorANode();
  TestANodeMessageNamesNoPopUpOrDesktopMenuWindow();
  TestOnlyAMenuWindowCarriesItems();
  TestATabTitleIs1To32BytesOfDisplayText();
  TestTheNewLimitsAreTheSpecs();
  TestAnItemsLengthIsUpTo32768Units();
  TestAPointerBoxUnderAButtonIsRefused();
  TestASurfaceKeepsOnlyPixelsItHoldsOfTheSameSize();
  TestATooltipIsEmptyOr1To255BytesOfDisplayText();
  TestADividersPaneIsASiblingBoxAndItsMinimumIsNotAboveItsMaximum();
  TestAFocusStopIsNoneOrANodeInsideItsBox();
  TestARadioChoiceIsNeverMixed();
  TestARadioGroupIsTheRadioChoicesUnderOneParent();
  TestTheShowcaseLimitsAreTheSpecs();
  TestEveryRuleHasAProblemText();
  return check_status();
}
