// The mode of a stack sidebar and its overlay: the mode the app set, the
// thresholds of auto mode, the mode the mode button showed, and the overlay
// with what opened it, as plain values (toolkit-showcase R17 to R21). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SIDEBAR_MODES_H_
#define SOLIBRE_TOOLKIT_CORE_SIDEBAR_MODES_H_

#include <optional>

namespace solibre::toolkit::detail {

/// The mode the app sets (R21).
enum class SidebarModeKind : unsigned char { kFull, kCompact, kHidden, kAuto };

/// A mode with the thresholds of auto mode, which the others leave unread.
// Plain values that the stack sidebar reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SidebarModeSetting {
  SidebarModeKind kind = SidebarModeKind::kFull;
  /// Below this width, in auto mode, the pane is hidden: 0 to 4,096.
  int narrow = 0;
  /// At or above this width, in auto mode, the pane is full: 0 to 4,096,
  /// above `narrow`.
  int wide = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the pane shows (R17, R19).
enum class SidebarPaneMode : unsigned char { kFull, kCompact, kHidden };

/// What opened an overlay, which gets the focus back when it closes (R20).
enum class SidebarOpener : unsigned char {
  kModeButton,
  kSearchButton,
  kMenuButton,
};

/// What the stack sidebar shows now.
// Plain values that the stack sidebar reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SidebarModeLook {
  /// What the pane shows.
  SidebarPaneMode pane = SidebarPaneMode::kFull;
  /// Whether the overlay is drawn over the content pane.
  bool overlay = false;
  /// Whether the mode button is there: not in hidden mode, but in an overlay.
  bool mode_button = true;
  /// Whether the menu button of the content bar is there (R19).
  bool menu_button = false;
};

/// What a press of a button asks of the stack sidebar.
struct SidebarPress {
  /// The mode to tell the app's mode handler, in full or compact mode (R18).
  std::optional<SidebarPaneMode> tell;
  /// Whether the search field gets the focus.
  bool focus_search = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The mode, the thresholds, the mode the button showed and the overlay.
class SidebarModes {
 public:
  /// Sets the mode of the app and drops the mode the button showed. False,
  /// changing nothing, for auto thresholds out of 0 to 4,096 or with `narrow`
  /// not below `wide`.
  [[nodiscard]] bool Set(const SidebarModeSetting &setting);
  /// The mode of the app and its thresholds.
  [[nodiscard]] const SidebarModeSetting &Setting() const;

  /// Takes a new width of the split view. In auto mode, a width in another
  /// range than the last drops the mode the button showed and closes the
  /// overlay. Gives what opened an overlay that closed.
  std::optional<SidebarOpener> SetWidth(int width);

  /// What to show.
  [[nodiscard]] SidebarModeLook Look() const;
  /// What opened the overlay, none without one.
  [[nodiscard]] std::optional<SidebarOpener> OverlayOpener() const;

  /// The mode button (R18).
  SidebarPress PressModeButton();
  /// The menu button of the content bar (R19).
  SidebarPress PressMenuButton();
  /// The search button of the strip (R18).
  SidebarPress PressSearchButton();
  /// Closes the overlay, as a row, an action row, Escape or a click outside
  /// does (R20). Gives what opened it, none when none was open.
  std::optional<SidebarOpener> CloseOverlay();

 private:
  // What the mode of the app and the width show, before the mode button.
  [[nodiscard]] SidebarPaneMode Natural() const;
  // What the pane shows: the mode the button showed, else the natural one.
  [[nodiscard]] SidebarPaneMode Shown() const;
  // The range of `width` by the thresholds: 2 wide, 1 medium, 0 narrow.
  [[nodiscard]] int Range(int width) const;

  SidebarModeSetting setting_;
  std::optional<int> width_;
  std::optional<SidebarPaneMode> button_shown_;
  std::optional<SidebarOpener> opener_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SIDEBAR_MODES_H_
