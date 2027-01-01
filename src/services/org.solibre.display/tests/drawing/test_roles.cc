// Covers: display-core R17; scene-workers R59; desktop R59
//
// The role lists: one name for each enum value, in the spec's order.
#include "drawing/roles.h"

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::display::ColourRole;
using solibre::display::DurationRole;
using solibre::display::FontRole;
using solibre::display::IndexOf;
using solibre::display::kColourRoleNames;
using solibre::display::kDurationRoleNames;
using solibre::display::kFontRoleNames;
using solibre::display::kRadiusRoleNames;
using solibre::display::kSpacingRoleNames;
using solibre::display::RadiusRole;
using solibre::display::SpacingRole;
using solibre::testing::Expect;

// The roles follow `last` one after another, each under its name.
template <std::size_t N>
void ExpectRolesFollow(
    ColourRole last,
    const std::array<std::pair<ColourRole, std::string_view>, N> &wanted) {
  std::size_t index = IndexOf(last);
  for (const auto &[role, name] : wanted) {
    Expect(IndexOf(role) == ++index);
    Expect(kColourRoleNames.at(IndexOf(role)) == name);
  }
}

void TestEachEnumValueIndexesItsName() {
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kDesktopBackground)) ==
        "desktop.background");
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kButtonFillPressed)) ==
        "button.fill.pressed");
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kCursorBorder)) ==
        "cursor.border");
  CHECK(kRadiusRoleNames.at(IndexOf(RadiusRole::kFieldRadius)) ==
        "field.radius");
  CHECK(kRadiusRoleNames.at(IndexOf(RadiusRole::kButtonRadius)) ==
        "button.radius");
  CHECK(kSpacingRoleNames.at(IndexOf(SpacingRole::kCardGap)) == "card.gap");
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kTitle)) == "font.title");
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kBody)) == "font.body");
}

void TestTheDecorationRolesFollowTheSceneRolesInTheSpecsOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 9> wanted = {{
      {ColourRole::kWindowBackground, "window.background"},
      {ColourRole::kWindowTitleFill, "window.title.fill"},
      {ColourRole::kWindowTitleFillInactive, "window.title.fill.inactive"},
      {ColourRole::kWindowTitleFillUnresponsive,
       "window.title.fill.unresponsive"},
      {ColourRole::kWindowTitleText, "window.title.text"},
      {ColourRole::kWindowCloseFill, "window.close.fill"},
      {ColourRole::kWindowCloseFillHover, "window.close.fill.hover"},
      {ColourRole::kWindowBorder, "window.border"},
      {ColourRole::kWindowUnresponsiveOverlay, "window.unresponsive.overlay"},
  }};
  std::size_t index = IndexOf(ColourRole::kCursorBorder);
  for (const auto &[role, name] : wanted) {
    CHECK(IndexOf(role) == ++index);
    CHECK(kColourRoleNames.at(IndexOf(role)) == name);
  }
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kWindowTitle)) ==
        "font.window.title");
}

void TestTheListsHoldEveryRoleOfTheScene() {
  CHECK(kColourRoleNames.size() == 126);
  CHECK(kRadiusRoleNames.size() == 3);
  CHECK(kSpacingRoleNames.size() == 3);
  CHECK(kFontRoleNames.size() == 7);
  CHECK(kDurationRoleNames.size() == 4);
  CHECK(IndexOf(ColourRole::kProgressBar) == 39);
  CHECK(IndexOf(ColourRole::kLinkVisited) == kColourRoleNames.size() - 37);
}

// Covers: canvas-slider R19: the slider's roles come last, in the order of
// the spec's table.
void TestTheSliderRolesFollowTheDisabledLinkInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 12> wanted = {{
      {ColourRole::kSliderTrack, "slider.track"},
      {ColourRole::kSliderTrackDisabled, "slider.track.disabled"},
      {ColourRole::kSliderFill, "slider.fill"},
      {ColourRole::kSliderFillHover, "slider.fill.hover"},
      {ColourRole::kSliderFillPressed, "slider.fill.pressed"},
      {ColourRole::kSliderFillDisabled, "slider.fill.disabled"},
      {ColourRole::kSliderKnob, "slider.knob"},
      {ColourRole::kSliderKnobDisabled, "slider.knob.disabled"},
      {ColourRole::kSliderKnobBorder, "slider.knob.border"},
      {ColourRole::kSliderKnobBorderHover, "slider.knob.border.hover"},
      {ColourRole::kSliderKnobBorderPressed, "slider.knob.border.pressed"},
      {ColourRole::kSliderKnobBorderDisabled, "slider.knob.border.disabled"},
  }};
  ExpectRolesFollow(ColourRole::kLinkVisitedDisabled, wanted);
}

// Covers: slider-follow-ups R14: the tick marks' roles come last, each before
// its `.disabled`, in the order of the spec's table.
void TestTheTickMarkRolesFollowTheSliderRolesInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 6> wanted = {{
      {ColourRole::kSliderTick, "slider.tick"},
      {ColourRole::kSliderTickDisabled, "slider.tick.disabled"},
      {ColourRole::kSliderTickMedium, "slider.tick.medium"},
      {ColourRole::kSliderTickMediumDisabled, "slider.tick.medium.disabled"},
      {ColourRole::kSliderTickFaint, "slider.tick.faint"},
      {ColourRole::kSliderTickFaintDisabled, "slider.tick.faint.disabled"},
  }};
  ExpectRolesFollow(ColourRole::kSliderKnobBorderDisabled, wanted);
  Expect(IndexOf(ColourRole::kSliderTickFaintDisabled) ==
         kColourRoleNames.size() - 1);
}

// Covers: toolkit-polish R11, R13, R14: the shared disabled color's roles, the
// destructive button's disabled look and the inactive grid selection follow
// the choice roles.
void TestTheToolkitPolishRolesFollowTheChoiceRoles() {
  const std::array<std::pair<ColourRole, std::string_view>, 9> wanted = {{
      {ColourRole::kTextBodyDisabled, "text.body.disabled"},
      {ColourRole::kTextSecondaryDisabled, "text.secondary.disabled"},
      {ColourRole::kTextTitleDisabled, "text.title.disabled"},
      {ColourRole::kChoiceBorderDisabled, "choice.border.disabled"},
      {ColourRole::kButtonDestructiveFillDisabled,
       "button.destructive.fill.disabled"},
      {ColourRole::kButtonDestructiveTextDisabled,
       "button.destructive.text.disabled"},
      {ColourRole::kGridSelectionInactive, "grid.selection.inactive"},
      {ColourRole::kLinkTextDisabled, "link.text.disabled"},
      {ColourRole::kLinkVisitedDisabled, "link.visited.disabled"},
  }};
  ExpectRolesFollow(ColourRole::kChoiceMarkDisabled, wanted);
}

// Covers: toolkit-showcase Stock widgets: the choice roles and the heading
// font follow the link roles, in the order the design lists them.
void TestTheChoiceRolesAndTheHeadingFontFollowTheLinkRoles() {
  const std::array<std::pair<ColourRole, std::string_view>, 9> wanted = {{
      {ColourRole::kChoiceFill, "choice.fill"},
      {ColourRole::kChoiceFillDisabled, "choice.fill.disabled"},
      {ColourRole::kChoiceBorder, "choice.border"},
      {ColourRole::kChoiceFillOn, "choice.fill.on"},
      {ColourRole::kChoiceFillOnHover, "choice.fill.on.hover"},
      {ColourRole::kChoiceFillOnPressed, "choice.fill.on.pressed"},
      {ColourRole::kChoiceFillOnDisabled, "choice.fill.on.disabled"},
      {ColourRole::kChoiceMark, "choice.mark"},
      {ColourRole::kChoiceMarkDisabled, "choice.mark.disabled"},
  }};
  ExpectRolesFollow(ColourRole::kLinkVisited, wanted);
  Expect(kFontRoleNames.at(IndexOf(FontRole::kHeading)) == "font.heading");
}

// Covers: toolkit-demo R60
void TestTheThemeAdditionsFollowTheSceneRolesInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 17> wanted = {{
      {ColourRole::kFocusRing, "focus.ring"},
      {ColourRole::kButtonFillDisabled, "button.fill.disabled"},
      {ColourRole::kButtonTextDisabled, "button.text.disabled"},
      {ColourRole::kFieldBorderFocus, "field.border.focus"},
      {ColourRole::kFieldFillDisabled, "field.fill.disabled"},
      {ColourRole::kFieldCaret, "field.caret"},
      {ColourRole::kFieldSelection, "field.selection"},
      {ColourRole::kFieldPlaceholder, "field.placeholder"},
      {ColourRole::kScrollIndicator, "scroll.indicator"},
      {ColourRole::kScrollBarTrack, "scroll.bar.track"},
      {ColourRole::kScrollBarThumb, "scroll.bar.thumb"},
      {ColourRole::kScrollBarThumbHover, "scroll.bar.thumb.hover"},
      {ColourRole::kScrollBarThumbPressed, "scroll.bar.thumb.pressed"},
      {ColourRole::kListRowFill, "list.row.fill"},
      {ColourRole::kListRowPlaceholder, "list.row.placeholder"},
      {ColourRole::kProgressTrack, "progress.track"},
      {ColourRole::kProgressBar, "progress.bar"},
  }};
  std::size_t index = IndexOf(ColourRole::kWindowUnresponsiveOverlay);
  for (const auto &[role, name] : wanted) {
    Expect(IndexOf(role) == ++index);
    Expect(kColourRoleNames.at(IndexOf(role)) == name);
  }
  Expect(kSpacingRoleNames.at(IndexOf(SpacingRole::kScrollBarWidth)) ==
         "scroll.bar.width");
  Expect(kDurationRoleNames.at(IndexOf(DurationRole::kMotionState)) ==
         "motion.state");
  Expect(kDurationRoleNames.at(IndexOf(DurationRole::kMotionScroll)) ==
         "motion.scroll");
  Expect(kDurationRoleNames.at(IndexOf(DurationRole::kMotionFade)) ==
         "motion.fade");
  Expect(kDurationRoleNames.at(IndexOf(DurationRole::kMotionProgress)) ==
         "motion.progress");
}

// Covers: desktop R59
void TestTheDesktopsAdditionsFollowToolkitDemosInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 24> wanted = {{
      {ColourRole::kMenubarFill, "menubar.fill"},
      {ColourRole::kMenubarBorder, "menubar.border"},
      {ColourRole::kMenubarText, "menubar.text"},
      {ColourRole::kMenubarTitleFillOpen, "menubar.title.fill.open"},
      {ColourRole::kMenuFill, "menu.fill"},
      {ColourRole::kMenuBorder, "menu.border"},
      {ColourRole::kMenuText, "menu.text"},
      {ColourRole::kMenuShortcut, "menu.shortcut"},
      {ColourRole::kMenuTextHover, "menu.text.hover"},
      {ColourRole::kMenuTextDisabled, "menu.text.disabled"},
      {ColourRole::kMenuShortcutHover, "menu.shortcut.hover"},
      {ColourRole::kMenuShortcutDisabled, "menu.shortcut.disabled"},
      {ColourRole::kMenuItemFillHover, "menu.item.fill.hover"},
      {ColourRole::kMenuSeparator, "menu.separator"},
      {ColourRole::kDockFill, "dock.fill"},
      {ColourRole::kDockBorder, "dock.border"},
      {ColourRole::kDockRunning, "dock.running"},
      {ColourRole::kDockActive, "dock.active"},
      {ColourRole::kDockTileHover, "dock.tile.hover"},
      {ColourRole::kDockTilePressed, "dock.tile.pressed"},
      {ColourRole::kSidebarFill, "sidebar.fill"},
      {ColourRole::kSidebarItemFillSelected, "sidebar.item.fill.selected"},
      {ColourRole::kListRowFillSelected, "list.row.fill.selected"},
      {ColourRole::kListRowTextSelected, "list.row.text.selected"},
  }};
  ExpectRolesFollow(ColourRole::kProgressBar, wanted);
  Expect(kFontRoleNames.at(IndexOf(FontRole::kMenu)) == "font.menu");
  Expect(kFontRoleNames.at(IndexOf(FontRole::kMenuApp)) == "font.menu.app");
  Expect(IndexOf(FontRole::kMenu) == IndexOf(FontRole::kWindowTitle) + 1);
}

// Covers: text-editor R30: the text area's two colours and the mono font follow
// the desktop's roles.
void TestTheTextEditorsAdditionsFollowTheDesktopsInTheTablesOrder() {
  CHECK(IndexOf(ColourRole::kTextAreaFill) ==
        IndexOf(ColourRole::kListRowTextSelected) + 1);
  CHECK(IndexOf(ColourRole::kTextAreaFillDisabled) ==
        IndexOf(ColourRole::kTextAreaFill) + 1);
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kTextAreaFill)) ==
        "text-area.fill");
  CHECK(kColourRoleNames.at(IndexOf(ColourRole::kTextAreaFillDisabled)) ==
        "text-area.fill.disabled");
  CHECK(IndexOf(FontRole::kMono) == IndexOf(FontRole::kMenuApp) + 1);
  CHECK(kFontRoleNames.at(IndexOf(FontRole::kMono)) == "font.mono");
}

// Covers: system-settings R20: the switch's ten colours follow the text
// area's, in the spec's Theme additions order.
void TestTheSwitchAdditionsFollowTheTextEditorsInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 10> wanted = {{
      {ColourRole::kSwitchTrack, "switch.track"},
      {ColourRole::kSwitchTrackHover, "switch.track.hover"},
      {ColourRole::kSwitchTrackPressed, "switch.track.pressed"},
      {ColourRole::kSwitchTrackOn, "switch.track.on"},
      {ColourRole::kSwitchTrackOnHover, "switch.track.on.hover"},
      {ColourRole::kSwitchTrackOnPressed, "switch.track.on.pressed"},
      {ColourRole::kSwitchTrackDisabled, "switch.track.disabled"},
      {ColourRole::kSwitchTrackOnDisabled, "switch.track.on.disabled"},
      {ColourRole::kSwitchKnob, "switch.knob"},
      {ColourRole::kSwitchKnobDisabled, "switch.knob.disabled"},
  }};
  std::size_t index = IndexOf(ColourRole::kTextAreaFillDisabled);
  for (const auto &[role, name] : wanted) {
    CHECK(IndexOf(role) == ++index);
    CHECK(kColourRoleNames.at(IndexOf(role)) == name);
  }
}

// Covers: spreadsheet R35: the grid's additions follow the switch's, in the
// spec's Theme additions order.
void TestTheGridAdditionsFollowTheSwitchesInTheTablesOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 7> wanted = {{
      {ColourRole::kGridFill, "grid.fill"},
      {ColourRole::kGridFillDisabled, "grid.fill.disabled"},
      {ColourRole::kGridLine, "grid.line"},
      {ColourRole::kGridHeaderFill, "grid.header.fill"},
      {ColourRole::kGridHeaderText, "grid.header.text"},
      {ColourRole::kGridHeaderSelected, "grid.header.selected"},
      {ColourRole::kGridSelection, "grid.selection"},
  }};
  std::size_t index = IndexOf(ColourRole::kSwitchKnobDisabled);
  for (const auto &[role, name] : wanted) {
    CHECK(IndexOf(role) == ++index);
    CHECK(kColourRoleNames.at(IndexOf(role)) == name);
  }
}

// Covers: toolkit-parts R28, R38, R72: the separator, the destructive button
// and the link follow the grid's, in the spec's Theme additions order.
void TestTheSeparatorDestructiveAndLinkAdditionsFollowTheGridsInOrder() {
  const std::array<std::pair<ColourRole, std::string_view>, 7> wanted = {{
      {ColourRole::kSeparator, "separator"},
      {ColourRole::kButtonDestructiveFill, "button.destructive.fill"},
      {ColourRole::kButtonDestructiveFillHover,
       "button.destructive.fill.hover"},
      {ColourRole::kButtonDestructiveFillPressed,
       "button.destructive.fill.pressed"},
      {ColourRole::kButtonDestructiveText, "button.destructive.text"},
      {ColourRole::kLinkText, "link.text"},
      {ColourRole::kLinkVisited, "link.visited"},
  }};
  std::size_t index = IndexOf(ColourRole::kGridSelection);
  for (const auto &[role, name] : wanted) {
    CHECK(IndexOf(role) == ++index);
    CHECK(kColourRoleNames.at(IndexOf(role)) == name);
  }
}

}  // namespace

int main() {
  TestEachEnumValueIndexesItsName();
  TestTheDecorationRolesFollowTheSceneRolesInTheSpecsOrder();
  TestTheListsHoldEveryRoleOfTheScene();
  TestTheChoiceRolesAndTheHeadingFontFollowTheLinkRoles();
  TestTheToolkitPolishRolesFollowTheChoiceRoles();
  TestTheThemeAdditionsFollowTheSceneRolesInTheTablesOrder();
  TestTheDesktopsAdditionsFollowToolkitDemosInTheTablesOrder();
  TestTheTextEditorsAdditionsFollowTheDesktopsInTheTablesOrder();
  TestTheSwitchAdditionsFollowTheTextEditorsInTheTablesOrder();
  TestTheGridAdditionsFollowTheSwitchesInTheTablesOrder();
  TestTheSeparatorDestructiveAndLinkAdditionsFollowTheGridsInOrder();
  TestTheSliderRolesFollowTheDisabledLinkInTheTablesOrder();
  TestTheTickMarkRolesFollowTheSliderRolesInTheTablesOrder();
  return check_status();
}
