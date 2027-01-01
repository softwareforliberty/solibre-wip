// The scene's and the windows' decorations' roles: one enum for each kind of
// token a role names, with the role names. The one list that the theme's
// checks, the scene and the text edge share.
#ifndef SOLIBRE_DISPLAY_DRAWING_ROLES_H_
#define SOLIBRE_DISPLAY_DRAWING_ROLES_H_

#include <array>
#include <cstddef>
#include <string_view>

namespace solibre::display {

// Each enum lists its roles in the order the spec's The scene gives them,
// which is the order `missing role` reports them in.

enum class ColourRole : std::size_t {
  kDesktopBackground,
  kCardFill,
  kCardBorder,
  kTextTitle,
  kTextSecondary,
  kTextBody,
  kFieldFill,
  kFieldBorder,
  kButtonFill,
  kButtonFillHover,
  kButtonFillPressed,
  kButtonText,
  kCursorFill,
  kCursorBorder,
  kWindowBackground,
  kWindowTitleFill,
  kWindowTitleFillInactive,
  kWindowTitleFillUnresponsive,
  kWindowTitleText,
  kWindowCloseFill,
  kWindowCloseFillHover,
  kWindowBorder,
  kWindowUnresponsiveOverlay,
  // toolkit-demo's Theme additions, in the table's order.
  kFocusRing,
  kButtonFillDisabled,
  kButtonTextDisabled,
  kFieldBorderFocus,
  kFieldFillDisabled,
  kFieldCaret,
  kFieldSelection,
  kFieldPlaceholder,
  kScrollIndicator,
  kScrollBarTrack,
  kScrollBarThumb,
  kScrollBarThumbHover,
  kScrollBarThumbPressed,
  kListRowFill,
  kListRowPlaceholder,
  kProgressTrack,
  kProgressBar,
  // The desktop's Theme additions, in the table's order.
  kMenubarFill,
  kMenubarBorder,
  kMenubarText,
  kMenubarTitleFillOpen,
  kMenuFill,
  kMenuBorder,
  kMenuText,
  kMenuShortcut,
  kMenuTextHover,
  kMenuTextDisabled,
  kMenuShortcutHover,
  kMenuShortcutDisabled,
  kMenuItemFillHover,
  kMenuSeparator,
  kDockFill,
  kDockBorder,
  kDockRunning,
  kDockActive,
  kDockTileHover,
  kDockTilePressed,
  kSidebarFill,
  kSidebarItemFillSelected,
  kListRowFillSelected,
  kListRowTextSelected,
  // The text area's Theme additions, in the table's order.
  kTextAreaFill,
  kTextAreaFillDisabled,
  // The switch's Theme additions, in the table's order.
  kSwitchTrack,
  kSwitchTrackHover,
  kSwitchTrackPressed,
  kSwitchTrackOn,
  kSwitchTrackOnHover,
  kSwitchTrackOnPressed,
  kSwitchTrackDisabled,
  kSwitchTrackOnDisabled,
  kSwitchKnob,
  kSwitchKnobDisabled,
  // The grid's Theme additions (spreadsheet R35).
  kGridFill,
  kGridFillDisabled,
  kGridLine,
  kGridHeaderFill,
  kGridHeaderText,
  kGridHeaderSelected,
  kGridSelection,
  // The separator, the destructive button and the link.
  kSeparator,
  kButtonDestructiveFill,
  kButtonDestructiveFillHover,
  kButtonDestructiveFillPressed,
  kButtonDestructiveText,
  kLinkText,
  kLinkVisited,
  // The choices' (checkbox and radio option): only the mark box has a fill
  // (toolkit-showcase R22, R23).
  kChoiceFill,
  kChoiceFillDisabled,
  kChoiceBorder,
  kChoiceFillOn,
  kChoiceFillOnHover,
  kChoiceFillOnPressed,
  kChoiceFillOnDisabled,
  kChoiceMark,
  kChoiceMarkDisabled,
  // The shared disabled color's roles, the choice border, the destructive
  // button's disabled look and the grid's inactive selection (toolkit-polish
  // R6, R11 to R14, R22).
  kTextBodyDisabled,
  kTextSecondaryDisabled,
  kTextTitleDisabled,
  kChoiceBorderDisabled,
  kButtonDestructiveFillDisabled,
  kButtonDestructiveTextDisabled,
  kGridSelectionInactive,
  kLinkTextDisabled,
  kLinkVisitedDisabled,
  // The slider's (canvas-slider R19).
  kSliderTrack,
  kSliderTrackDisabled,
  kSliderFill,
  kSliderFillHover,
  kSliderFillPressed,
  kSliderFillDisabled,
  kSliderKnob,
  kSliderKnobDisabled,
  kSliderKnobBorder,
  kSliderKnobBorderHover,
  kSliderKnobBorderPressed,
  kSliderKnobBorderDisabled,
  kSliderTick,
  kSliderTickDisabled,
  kSliderTickMedium,
  kSliderTickMediumDisabled,
  kSliderTickFaint,
  kSliderTickFaintDisabled,
};

enum class RadiusRole : std::size_t {
  kCardRadius,
  kFieldRadius,
  kButtonRadius,
};

enum class SpacingRole : std::size_t {
  kCardPadding,
  kCardGap,
  kScrollBarWidth,
};

enum class DurationRole : std::size_t {
  kMotionState,
  kMotionScroll,
  kMotionFade,
  kMotionProgress,
};

enum class FontRole : std::size_t {
  kTitle,
  kBody,
  kWindowTitle,
  // The desktop's.
  kMenu,
  kMenuApp,
  // The text area's.
  kMono,
  // The demo's headings (toolkit-showcase R29).
  kHeading,
};

/// The role names, indexed by the role.
inline constexpr std::array<std::string_view, 126> kColourRoleNames = {
    "desktop.background",
    "card.fill",
    "card.border",
    "text.title",
    "text.secondary",
    "text.body",
    "field.fill",
    "field.border",
    "button.fill",
    "button.fill.hover",
    "button.fill.pressed",
    "button.text",
    "cursor.fill",
    "cursor.border",
    "window.background",
    "window.title.fill",
    "window.title.fill.inactive",
    "window.title.fill.unresponsive",
    "window.title.text",
    "window.close.fill",
    "window.close.fill.hover",
    "window.border",
    "window.unresponsive.overlay",
    "focus.ring",
    "button.fill.disabled",
    "button.text.disabled",
    "field.border.focus",
    "field.fill.disabled",
    "field.caret",
    "field.selection",
    "field.placeholder",
    "scroll.indicator",
    "scroll.bar.track",
    "scroll.bar.thumb",
    "scroll.bar.thumb.hover",
    "scroll.bar.thumb.pressed",
    "list.row.fill",
    "list.row.placeholder",
    "progress.track",
    "progress.bar",
    "menubar.fill",
    "menubar.border",
    "menubar.text",
    "menubar.title.fill.open",
    "menu.fill",
    "menu.border",
    "menu.text",
    "menu.shortcut",
    "menu.text.hover",
    "menu.text.disabled",
    "menu.shortcut.hover",
    "menu.shortcut.disabled",
    "menu.item.fill.hover",
    "menu.separator",
    "dock.fill",
    "dock.border",
    "dock.running",
    "dock.active",
    "dock.tile.hover",
    "dock.tile.pressed",
    "sidebar.fill",
    "sidebar.item.fill.selected",
    "list.row.fill.selected",
    "list.row.text.selected",
    "text-area.fill",
    "text-area.fill.disabled",
    "switch.track",
    "switch.track.hover",
    "switch.track.pressed",
    "switch.track.on",
    "switch.track.on.hover",
    "switch.track.on.pressed",
    "switch.track.disabled",
    "switch.track.on.disabled",
    "switch.knob",
    "switch.knob.disabled",
    "grid.fill",
    "grid.fill.disabled",
    "grid.line",
    "grid.header.fill",
    "grid.header.text",
    "grid.header.selected",
    "grid.selection",
    "separator",
    "button.destructive.fill",
    "button.destructive.fill.hover",
    "button.destructive.fill.pressed",
    "button.destructive.text",
    "link.text",
    "link.visited",
    "choice.fill",
    "choice.fill.disabled",
    "choice.border",
    "choice.fill.on",
    "choice.fill.on.hover",
    "choice.fill.on.pressed",
    "choice.fill.on.disabled",
    "choice.mark",
    "choice.mark.disabled",
    "text.body.disabled",
    "text.secondary.disabled",
    "text.title.disabled",
    "choice.border.disabled",
    "button.destructive.fill.disabled",
    "button.destructive.text.disabled",
    "grid.selection.inactive",
    "link.text.disabled",
    "link.visited.disabled",
    "slider.track",
    "slider.track.disabled",
    "slider.fill",
    "slider.fill.hover",
    "slider.fill.pressed",
    "slider.fill.disabled",
    "slider.knob",
    "slider.knob.disabled",
    "slider.knob.border",
    "slider.knob.border.hover",
    "slider.knob.border.pressed",
    "slider.knob.border.disabled",
    "slider.tick",
    "slider.tick.disabled",
    "slider.tick.medium",
    "slider.tick.medium.disabled",
    "slider.tick.faint",
    "slider.tick.faint.disabled"};
inline constexpr std::array<std::string_view, 3> kRadiusRoleNames = {
    "card.radius", "field.radius", "button.radius"};
inline constexpr std::array<std::string_view, 3> kSpacingRoleNames = {
    "card.padding", "card.gap", "scroll.bar.width"};
inline constexpr std::array<std::string_view, 4> kDurationRoleNames = {
    "motion.state", "motion.scroll", "motion.fade", "motion.progress"};

/// How many of each kind's roles the scene-workers spec already required: the
/// theme's `missing role` check reports these first, then the rest in the
/// order of toolkit-demo's table.
inline constexpr std::size_t kSceneColourRoles = 23;
inline constexpr std::size_t kSceneSpacingRoles = 2;
inline constexpr std::array<std::string_view, 7> kFontRoleNames = {
    "font.title",    "font.body", "font.window.title", "font.menu",
    "font.menu.app", "font.mono", "font.heading"};

/// A role's place in its kind's array.
template <typename Role>
[[nodiscard]] constexpr std::size_t IndexOf(Role role) {
  return static_cast<std::size_t>(role);
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_ROLES_H_
