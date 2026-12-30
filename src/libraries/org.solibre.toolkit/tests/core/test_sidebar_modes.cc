// Covers: toolkit-showcase R17, R18, R19, R20, R21, Q5
//
// The mode of a stack sidebar and its overlay: what each mode shows, how the
// width picks the mode in auto mode, what each button does and how the overlay
// closes, with no window.
#include "core/sidebar_modes.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are widths in units: auto mode's thresholds are 520 and 720.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::SidebarModeKind;
using solibre::toolkit::detail::SidebarModes;
using solibre::toolkit::detail::SidebarModeSetting;
using solibre::toolkit::detail::SidebarOpener;
using solibre::toolkit::detail::SidebarPaneMode;

constexpr SidebarModeSetting kFull{
    .kind = SidebarModeKind::kFull, .narrow = 0, .wide = 0};
constexpr SidebarModeSetting kCompact{
    .kind = SidebarModeKind::kCompact, .narrow = 0, .wide = 0};
constexpr SidebarModeSetting kHidden{
    .kind = SidebarModeKind::kHidden, .narrow = 0, .wide = 0};
constexpr SidebarModeSetting kAuto{
    .kind = SidebarModeKind::kAuto, .narrow = 520, .wide = 720};

// Covers: R21: the thresholds are 0 to 4,096 with narrow below wide, else the
// mode is refused and the one set stays.
void TestAutoThresholdsOutOfRangeOrNotNarrowBelowWideAreRefused() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));

  Expect(
      !modes.Set({.kind = SidebarModeKind::kAuto, .narrow = -1, .wide = 720}));
  Expect(!modes.Set(
      {.kind = SidebarModeKind::kAuto, .narrow = 520, .wide = 4097}));
  Expect(
      !modes.Set({.kind = SidebarModeKind::kAuto, .narrow = 720, .wide = 720}));
  Expect(
      !modes.Set({.kind = SidebarModeKind::kAuto, .narrow = 800, .wide = 720}));

  Expect(modes.Setting().kind == SidebarModeKind::kAuto);
  Expect(modes.Setting().narrow == 520 && modes.Setting().wide == 720);
  Expect(modes.Set({.kind = SidebarModeKind::kAuto, .narrow = 0, .wide = 1}));
  Expect(modes.Set(
      {.kind = SidebarModeKind::kAuto, .narrow = 4095, .wide = 4096}));
}

// Covers: R17, R19, R21: the set modes show the pane, the mode button and the
// menu button as they say.
void TestEachSetModeShowsItsPaneAndButtons() {
  SidebarModes modes;

  Expect(modes.Set(kFull));
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  Expect(modes.Look().mode_button && !modes.Look().menu_button);
  Expect(!modes.Look().overlay);

  Expect(modes.Set(kCompact));
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  Expect(modes.Look().mode_button && !modes.Look().menu_button);

  Expect(modes.Set(kHidden));
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
  Expect(!modes.Look().mode_button && modes.Look().menu_button);
  Expect(!modes.Look().overlay);
}

// Covers: R21: auto mode shows full at or above the wide threshold, compact
// from the narrow threshold up to it, hidden below that.
void TestAutoModeFollowsTheWidthAtItsThresholds() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));

  modes.SetWidth(900);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  modes.SetWidth(720);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  modes.SetWidth(719);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  modes.SetWidth(520);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  Expect(modes.Look().mode_button && !modes.Look().menu_button);
  modes.SetWidth(519);
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
  Expect(!modes.Look().mode_button && modes.Look().menu_button);
  modes.SetWidth(0);
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
}

// Covers: R21: until the split view has a width, auto mode shows full, and a
// width changes nothing in a mode the app set.
void TestAutoModeShowsFullWithoutAWidthAndAWidthMovesNoSetMode() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  Expect(modes.Look().pane == SidebarPaneMode::kFull);

  Expect(modes.Set(kCompact));
  modes.SetWidth(100);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  Expect(modes.Set(kFull));
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
}

// Covers: R18: in full or compact mode the mode button shows the other of the
// two, switches the mode the app set and tells the handler with it.
void TestTheModeButtonSwitchesAFullOrCompactModeAndTellsTheHandler() {
  SidebarModes modes;
  Expect(modes.Set(kFull));

  const auto to_compact = modes.PressModeButton();
  Expect(to_compact.tell == SidebarPaneMode::kCompact);
  Expect(modes.Setting().kind == SidebarModeKind::kCompact);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);

  const auto to_full = modes.PressModeButton();
  Expect(to_full.tell == SidebarPaneMode::kFull);
  Expect(modes.Setting().kind == SidebarModeKind::kFull);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  Expect(!modes.OverlayOpener());
}

// Covers: R18, R21: in auto mode at a wide width the mode button shows the
// other mode in place, the set mode stays auto and the handler isn't called;
// pressed again it shows the first mode.
void TestTheModeButtonOfAutoModeShowsTheOtherModeInPlaceAndTellsNobody() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  modes.SetWidth(900);

  const auto shown = modes.PressModeButton();

  Expect(!shown.tell);
  Expect(modes.Setting().kind == SidebarModeKind::kAuto);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  Expect(!modes.Look().overlay);

  const auto back = modes.PressModeButton();
  Expect(!back.tell);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  Expect(modes.Setting().kind == SidebarModeKind::kAuto);
}

// Covers: R18, R20, R21: in auto mode at a medium width the mode button opens
// the overlay, and inside the overlay it closes it, the handler never called.
void TestTheModeButtonOfAutoModeAtAMediumWidthOpensAndClosesTheOverlay() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  modes.SetWidth(600);

  const auto opened = modes.PressModeButton();

  Expect(!opened.tell);
  Expect(modes.Look().overlay);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  Expect(modes.OverlayOpener() == SidebarOpener::kModeButton);
  Expect(modes.Look().mode_button);

  const auto closed = modes.PressModeButton();
  Expect(!closed.tell);
  Expect(!modes.Look().overlay && !modes.OverlayOpener());
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
}

// Covers: R19, R21: hidden mode has no mode button, so a press changes nothing.
void TestAHiddenSidebarHasNoModeButton() {
  SidebarModes modes;
  Expect(modes.Set(kHidden));

  const auto pressed = modes.PressModeButton();

  Expect(!pressed.tell && !pressed.focus_search);
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
  Expect(!modes.Look().overlay);
}

// Covers: R19, R20: the menu button of the hidden mode opens the overlay.
void TestTheMenuButtonOfAHiddenSidebarOpensTheOverlay() {
  SidebarModes modes;
  Expect(modes.Set(kHidden));

  const auto pressed = modes.PressMenuButton();

  Expect(!pressed.tell && !pressed.focus_search);
  Expect(modes.Look().overlay);
  Expect(modes.OverlayOpener() == SidebarOpener::kMenuButton);
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
}

// Covers: R19, R21: auto mode at a narrow width has the menu button too, and
// no menu button is there in any other mode.
void TestTheMenuButtonOpensTheOverlayOfAnAutoSidebarOnlyWhenItIsHidden() {
  SidebarModes narrow;
  Expect(narrow.Set(kAuto));
  narrow.SetWidth(300);
  Expect(narrow.Look().menu_button);
  narrow.PressMenuButton();
  Expect(narrow.OverlayOpener() == SidebarOpener::kMenuButton);

  SidebarModes wide;
  Expect(wide.Set(kAuto));
  wide.SetWidth(900);
  Expect(!wide.Look().menu_button);
  wide.PressMenuButton();
  Expect(!wide.Look().overlay);
}

// Covers: R18: the search button shows the sidebar full the way the mode
// button does, and asks for the search field's focus.
void TestTheSearchButtonOfACompactSidebarShowsItFullAndFocusesTheSearch() {
  SidebarModes modes;
  Expect(modes.Set(kCompact));

  const auto pressed = modes.PressSearchButton();

  Expect(pressed.tell == SidebarPaneMode::kFull && pressed.focus_search);
  Expect(modes.Setting().kind == SidebarModeKind::kFull);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
  Expect(!modes.Look().overlay);
}

// Covers: R18, R20, R21: in auto mode the search button opens the overlay at a
// medium width, and shows the full list in place after the mode button showed
// the strip at a wide one, telling nobody either way.
void TestTheSearchButtonOfAnAutoSidebarOpensTheOverlayOrShowsFullInPlace() {
  SidebarModes medium;
  Expect(medium.Set(kAuto));
  medium.SetWidth(600);
  const auto opened = medium.PressSearchButton();
  Expect(!opened.tell && opened.focus_search);
  Expect(medium.OverlayOpener() == SidebarOpener::kSearchButton);

  SidebarModes wide;
  Expect(wide.Set(kAuto));
  wide.SetWidth(900);
  wide.PressModeButton();
  Expect(wide.Look().pane == SidebarPaneMode::kCompact);
  const auto shown = wide.PressSearchButton();
  Expect(!shown.tell && shown.focus_search);
  Expect(wide.Look().pane == SidebarPaneMode::kFull);
  Expect(!wide.Look().overlay);
  Expect(wide.Setting().kind == SidebarModeKind::kAuto);
}

// Covers: R20: a row, an action row, Escape and a click outside close the
// overlay, which gives what opened it, to get the focus back.
void TestClosingTheOverlayGivesWhatOpenedItAndNothingTheSecondTime() {
  SidebarModes modes;
  Expect(modes.Set(kHidden));
  modes.PressMenuButton();

  Expect(modes.CloseOverlay() == SidebarOpener::kMenuButton);
  Expect(!modes.Look().overlay && !modes.OverlayOpener());
  Expect(!modes.CloseOverlay());
}

// Covers: R20, R21: the split view widening to the wide threshold closes the
// overlay, and a width in the same range as the last leaves it open.
void TestWideningToTheWideThresholdClosesTheOverlay() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  modes.SetWidth(600);
  modes.PressModeButton();

  Expect(!modes.SetWidth(650));
  Expect(modes.Look().overlay);
  Expect(!modes.SetWidth(719));
  Expect(modes.Look().overlay);
  Expect(modes.SetWidth(720) == SidebarOpener::kModeButton);
  Expect(!modes.Look().overlay);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
}

// Covers: R21: an overlay goes when the width crosses either threshold.
void TestNarrowingBelowTheNarrowThresholdClosesTheOverlayToo() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  modes.SetWidth(600);
  modes.PressSearchButton();

  Expect(modes.SetWidth(519) == SidebarOpener::kSearchButton);
  Expect(!modes.Look().overlay);
  Expect(modes.Look().pane == SidebarPaneMode::kHidden);
}

// Covers: R21: a mode the mode button showed goes when the width crosses a
// threshold, and stays through widths in the same range.
void TestAModeTheButtonShowedGoesWhenTheWidthCrossesAThreshold() {
  SidebarModes modes;
  Expect(modes.Set(kAuto));
  modes.SetWidth(900);
  modes.PressModeButton();

  modes.SetWidth(1000);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  modes.SetWidth(700);
  Expect(modes.Look().pane == SidebarPaneMode::kCompact);
  modes.SetWidth(800);
  Expect(modes.Look().pane == SidebarPaneMode::kFull);
}

// Covers: R21: a width changes no overlay of a mode the app set.
void TestAWidthLeavesTheOverlayOfASetModeOpen() {
  SidebarModes modes;
  Expect(modes.Set(kHidden));
  modes.PressMenuButton();

  Expect(!modes.SetWidth(2000));
  Expect(!modes.SetWidth(10));
  Expect(modes.Look().overlay);
}

// Covers: R21: setting a mode drops the mode the button showed and closes the
// overlay.
void TestSettingAModeDropsWhatTheButtonShowedAndTheOverlay() {
  SidebarModes shown;
  Expect(shown.Set(kAuto));
  shown.SetWidth(900);
  shown.PressModeButton();
  Expect(shown.Set(kAuto));
  Expect(shown.Look().pane == SidebarPaneMode::kFull);

  SidebarModes overlaid;
  Expect(overlaid.Set(kHidden));
  overlaid.PressMenuButton();
  Expect(overlaid.Set(kHidden));
  Expect(!overlaid.Look().overlay);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheMenuButtonOfAHiddenSidebarOpensTheOverlay();
  TestTheMenuButtonOpensTheOverlayOfAnAutoSidebarOnlyWhenItIsHidden();
  TestTheSearchButtonOfACompactSidebarShowsItFullAndFocusesTheSearch();
  TestTheSearchButtonOfAnAutoSidebarOpensTheOverlayOrShowsFullInPlace();
  TestClosingTheOverlayGivesWhatOpenedItAndNothingTheSecondTime();
  TestWideningToTheWideThresholdClosesTheOverlay();
  TestNarrowingBelowTheNarrowThresholdClosesTheOverlayToo();
  TestAModeTheButtonShowedGoesWhenTheWidthCrossesAThreshold();
  TestAWidthLeavesTheOverlayOfASetModeOpen();
  TestSettingAModeDropsWhatTheButtonShowedAndTheOverlay();
  TestTheModeButtonSwitchesAFullOrCompactModeAndTellsTheHandler();
  TestTheModeButtonOfAutoModeShowsTheOtherModeInPlaceAndTellsNobody();
  TestTheModeButtonOfAutoModeAtAMediumWidthOpensAndClosesTheOverlay();
  TestAHiddenSidebarHasNoModeButton();
  TestAutoThresholdsOutOfRangeOrNotNarrowBelowWideAreRefused();
  TestEachSetModeShowsItsPaneAndButtons();
  TestAutoModeFollowsTheWidthAtItsThresholds();
  TestAutoModeShowsFullWithoutAWidthAndAWidthMovesNoSetMode();
  return check_status();
}
