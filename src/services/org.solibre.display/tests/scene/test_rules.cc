// Covers: toolkit-demo R10, R27, R56
// Covers: text-editor R4, R15
//
// The scene's rules and limits as predicates, each at and past its bound.
#include "scene/rules.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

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
  // Covers: image-editor R4: so are a slider's.
  for (const Kind parent : {Kind::kText, Kind::kField, Kind::kTextArea,
                            Kind::kSwitch, Kind::kSlider, Kind::kSurface,
                            Kind::kRegion}) {
    Expect(Fails(scene::CheckChild(parent, Kind::kBox, 0),
                 Rule::kParentHoldsNothing));
  }
}

void TestAControlIsNotUnderAButton() {
  for (const Kind control : {Kind::kButton, Kind::kField, Kind::kTextArea,
                             Kind::kSwitch, Kind::kSlider, Kind::kList}) {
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
  Expect(Passes(scene::CheckItem(ItemBounds{0, none, 0, none})));
  Expect(Passes(scene::CheckItem(ItemBounds{10, 10, 20, 20})));
  Expect(Fails(scene::CheckItem(ItemBounds{10, 9, 0, none}),
               Rule::kMaximumBelowMinimum));
  Expect(Fails(scene::CheckItem(ItemBounds{0, none, 20, 19}),
               Rule::kMaximumBelowMinimum));
  Expect(Passes(scene::CheckItem(ItemBounds{0, 0, 0, 0})));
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

// Covers: image-editor R4, Limits
void TestAWindowHoldsThirtyTwoSliders() {
  scene::WindowCounts counts;
  counts.sliders = 31;
  Expect(Passes(counts.CheckSlider()));
  counts.sliders = 32;
  Expect(Fails(counts.CheckSlider(), Rule::kTooManySliders));
  Expect(scene::Describe(Rule::kTooManySliders) ==
         "more than 32 sliders in a window");
}

// Covers: image-editor R3, R4, Limits, ADR 0017
void TestTheLimitsOfSlidersMotionsAndLengthsAreTheSpecs() {
  Expect(scene::kMaxSliders == 32);
  Expect(scene::kMaxKeptMotions == 1024);
  Expect(scene::kMaxLengthUnits == 32768);
}

void TestTheLimitsOfTextAreasAndOpensAreTheSpecs() {
  Expect(scene::kMaxTextAreas == 4);
  Expect(scene::kMaxPendingAreaEdits == 256);
  Expect(scene::kMaxPendingAreaEditBytes == std::size_t{64} * 1024);
  Expect(scene::kMaxAreaEditInlineBytes == 8192);
  Expect(scene::kMaxUndoSteps == 100);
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

// Covers: desktop R68, system-settings R11, R14: the four roles the desktop
// adds to toolkit-demo's nine, text-editor's `text-area` and the `switch`.
void TestTheAccessibilityRolesAreTheSpecsFifteen() {
  for (const char *role :
       {"window", "group", "button", "text-field", "label", "list", "list-item",
        "image", "progress", "menu-bar", "menu", "menu-item", "toolbar",
        "text-area", "switch"}) {
    Expect(scene::IsAccessibilityRole(role));
  }
  for (const char *role : {"", "Window", "text", "checkbox", "button ",
                           "list-items", "menubar", "Menu"}) {
    Expect(!scene::IsAccessibilityRole(role));
  }
}

// Covers: image-editor R4, R10, R11: the roles gain `slider`, `color-well`
// and `swatch`.
void TestTheAccessibilityRolesGainSliderColorWellAndSwatch() {
  for (const char *role : {"slider", "color-well", "swatch"}) {
    Expect(scene::IsAccessibilityRole(role));
    Expect(scene::CheckRole(role).has_value());
  }
  for (const char *role : {"color", "colour-well", "Slider", "swatches"}) {
    Expect(!scene::IsAccessibilityRole(role));
  }
}

// R27: a role is one of the thirteen, or empty.
void TestARoleIsAnAccessibilityRoleOrEmpty() {
  Expect(scene::CheckRole("").has_value());
  Expect(scene::CheckRole("progress").has_value());
  Expect(scene::CheckRole("list-item").has_value());
  Expect(scene::CheckRole("text-area").has_value());
  const auto bad = scene::CheckRole("checkbox");
  Expect(!bad.has_value() && bad.error() == Rule::kUnknownRole);
  Expect(!scene::CheckRole("Window").has_value());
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
  TestAWindowHoldsThirtyTwoSliders();
  TestTheLimitsOfSlidersMotionsAndLengthsAreTheSpecs();
  TestTheAccessibilityRolesGainSliderColorWellAndSwatch();
  TestAWindowsDevicePixelsAreLimitedAcrossAndInAll();
  TestAWindowsMinimumIs64UpToItsSize();
  TestADesktopWindowIsAtLeastOneUnitAndANormalOneItsMinimum();
  TestOnlyAContainerHoldsChildren();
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
  TestTheAccessibilityRolesAreTheSpecsFifteen();
  TestARoleIsAnAccessibilityRoleOrEmpty();
  TestEveryRuleHasAProblemText();
  return check_status();
}
