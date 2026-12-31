// The scene's rules as predicates, one for each row of the Tree rules and
// Limits tables, shared by the scene worker (which rejects with them) and the
// toolkit (which refuses with them), so the two cannot drift. Each says which
// rule a value breaks. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_RULES_H_
#define SOLIBRE_DISPLAY_SCENE_RULES_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace solibre::display::scene {

/// The kinds of node, as the rules see them.
enum class Kind : std::uint8_t {
  kBox,
  kButton,
  kScroll,
  kList,
  kText,
  kField,
  kTextArea,
  kSwitch,
  kChoice,
  kDivider,
  kGrid,
  kSurface,
  kRegion,
};

/// The rules a change of the scene can break.
enum class Rule : std::uint8_t {
  kTooManyChanges,
  kTooManyWindows,
  kWindowTooWide,
  kTooManyDevicePixels,
  kMinimumOutOfRange,
  kTooManyNodes,
  kTooDeep,
  kParentHoldsNothing,
  kControlUnderButton,
  kScrollHoldsOne,
  kRowOutOfRange,
  kRowHeld,
  kRowsBelowChild,
  kBeforeNotAChild,
  kBeforeUnderList,
  kMaximumBelowMinimum,
  kFieldTextTooLong,
  kTextTooLong,
  kWindowTextTooLong,
  kTooManyMotions,
  kTooManyTextAreas,
  kUnknownRole,
  kTooManyMenus,
  kMenuTitleInvalid,
  kMenuItemInvalid,
  kMenuItemRepeated,
  kShortcutInvalid,
  kShortcutRepeated,
  kWindowTooSmall,
  kTooManyGrids,
  kPanelFromDesktop,
  kPopUpFromDesktop,
  kOwnerFromDesktop,
  kOwnerNotAWindow,
  kAnchorNotANode,
  kPopUpTreeMessage,
  kMenuHasNoItems,
  kItemsOnlyForMenu,
  kTabTitleInvalid,
  kTooltipInvalid,
  kDividerPaneNotASibling,
  kDividerRangeInverted,
  kFocusStopOutsideBox,
  kRadioMixed,
  kCheckedNotCheckable,
  kCount,  ///< Not a rule: how many there are.
};

/// How a `choice` looks and behaves: a checkbox, or an option of a radio
/// group.
enum class ChoiceShape : std::uint8_t {
  kBox,
  kRadio,
};

/// A `choice`'s state.
enum class ChoiceState : std::uint8_t {
  kOff,
  kOn,
  kMixed,
};

/// A node as the radio group rule sees one of a parent's children.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that callers fill and the rule reads.
struct Sibling {
  Kind kind = Kind::kBox;
  ChoiceShape shape = ChoiceShape::kBox;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The worker's wording of a rule's problem, which names no window or node.
[[nodiscard]] std::string_view Describe(Rule rule);

/// What a predicate gives: nothing, or the rule that was broken.
using Check = std::expected<void, Rule>;

/// `changes` have been made since the last commit.
[[nodiscard]] Check CheckChanges(std::size_t changes);
/// The app holds `windows` windows.
[[nodiscard]] Check CheckWindowCount(std::size_t windows);
/// A window is `pixels` device pixels across.
[[nodiscard]] Check CheckDevicePixelsAcross(std::int64_t pixels);
/// The app's windows are `pixels` device pixels in all.
[[nodiscard]] Check CheckTotalDevicePixels(std::int64_t pixels);
/// The kinds of window an app may ask for: `normal`, a `panel` window, and the
/// desktop's three.
enum class WindowKind : std::uint8_t {
  kNormal,
  kBar,
  kDock,
  kMenu,
  kPanel,
};

/// A window's `width` and `height`, in units, are each at least the kind's
/// floor: `minimum` for a normal or panel window, 1 for the desktop's. A fitted
/// menu, which gives 0, is not checked by this.
[[nodiscard]] Check CheckWindowSize(WindowKind kind, int width, int height,
                                    int minimum);
/// A `panel` window is not the desktop connection's to ask for (R14).
[[nodiscard]] Check CheckPanelFrom(bool from_desktop);
/// An `open-pop-up` is not the desktop connection's to send (R14).
[[nodiscard]] Check CheckPopUpFrom(bool from_desktop);
/// An `owner` (R12, R14): not the desktop connection's, and the sender's own
/// shown normal window, which the caller finds.
[[nodiscard]] Check CheckOwner(bool from_desktop, bool is_shown_normal_window);
/// An `anchor` (R26): a node of the owner's window, which the caller finds.
[[nodiscard]] Check CheckAnchor(bool is_node_of_owner_window);
/// A node message of an app names neither its pop-up window nor a desktop
/// `menu` window: the worker alone builds their trees (ADR 0027).
[[nodiscard]] Check CheckNodeMessageWindow(bool is_pop_up_or_desktop_menu);
/// A window's `items` are for a `menu` alone, and it has some (R27).
[[nodiscard]] Check CheckWindowHasItems(WindowKind kind, bool has_items);
/// A tab's title is 1 to 32 bytes of display text (R70).
[[nodiscard]] Check CheckTabTitle(std::string_view title);
/// `create-window`'s minimum, 64 to the window's size.
[[nodiscard]] Check CheckWindowMinimum(int min_width, int min_height, int width,
                                       int height);
/// The window holds `nodes` nodes.
[[nodiscard]] Check CheckNodeCount(std::size_t nodes);
/// A node's parent is `parent_depth` levels below the root.
[[nodiscard]] Check CheckDepth(int parent_depth);

/// A `node-add` of `child` under `parent`, which already holds
/// `parent_children`: only a container or a grid holds children, no control is
/// under a button, a scroll holds one, and a grid holds one `field`, its cell
/// editor.
[[nodiscard]] Check CheckChild(Kind parent, Kind child,
                               std::size_t parent_children);
/// A box that reports its pointer events, or takes the focus, takes presses of
/// its own, as a control does, so it is never under a button. The caller finds
/// whether any ancestor is one.
[[nodiscard]] Check CheckPointerBox(bool under_button,
                                    std::uint8_t pointer_buttons,
                                    bool focusable);
/// Whether a node of this kind is a control: one that takes focus, which
/// `focus-field` may name and a button holds none of.
[[nodiscard]] bool IsControl(Kind kind);
/// A node's tooltip (R47): empty, which removes it, or 1 to 255 bytes of
/// display text.
[[nodiscard]] Check CheckTooltip(std::string_view text);
/// A divider (R9): its `pane` is a sibling box of the divider, which the
/// caller finds, and its `min` is not above its `max`.
[[nodiscard]] Check CheckDivider(bool pane_is_a_sibling_box, int min_width,
                                 int max_width);
/// A box's `focus-stop` (R4): -1, or a node inside the box, which the caller
/// finds.
[[nodiscard]] Check CheckFocusStop(std::int32_t node, bool is_inside_the_box);
/// A `choice`'s state (R23): a radio option is never `mixed`.
[[nodiscard]] Check CheckChoice(ChoiceShape shape, ChoiceState state);
/// The radio group of the child at `index` among its parent's `children`: the
/// positions of every radio `choice` among them, in order, the one statement
/// of the group that the worker and the toolkit both use. Empty when that
/// child is no radio `choice`, or `index` is past the children.
[[nodiscard]] std::vector<std::size_t> RadioGroup(
    std::span<const Sibling> children, std::size_t index);
/// A list's row: below its `rows`, and not held by another child.
[[nodiscard]] Check CheckRow(std::uint32_t row, std::uint32_t rows, bool held);
/// A list's `rows` against the highest row a child holds.
[[nodiscard]] Check CheckRowsAgainst(
    std::uint32_t rows, std::optional<std::uint32_t> highest_held_row);
/// `node-add`'s `before`: 0, or a child of the parent, and never under a list.
[[nodiscard]] Check CheckBefore(std::uint32_t before, Kind parent,
                                bool is_child_of_parent);

/// A surface's size, in pixels.
struct PixelSize {
  std::uint32_t width = 0;
  std::uint32_t height = 0;

  friend bool operator==(const PixelSize &, const PixelSize &) = default;
};

/// Whether a `set-surface` of `next` may leave its pixels out, keeping those
/// the surface holds. `held` is none for a surface without pixels.
[[nodiscard]] bool KeepsPixels(std::optional<PixelSize> held, PixelSize next);

/// An item's `max-` is `kNoMaximum` for `none`.
inline constexpr int kNoMaximum = -1;

/// An item's size limits.
struct ItemBounds {
  int min_width = 0;
  int max_width = kNoMaximum;
  int min_height = 0;
  int max_height = kNoMaximum;
};

/// Each `max-` is `none` or not below its `min-`.
[[nodiscard]] Check CheckItem(const ItemBounds &bounds);
/// A field's text is at most `max_length` code points.
[[nodiscard]] Check CheckFieldText(std::string_view text,
                                   std::size_t max_length);
/// A node's `role` is empty or an accessibility role (R27).
[[nodiscard]] Check CheckRole(std::string_view role);

/// Whether a node of this kind may be a grid's `linked-field`, or the `field`
/// of an `open-edit`: a `field`. A grid names a node of its own window, as the
/// pending tree has it; any other is a protocol error, not a rule of the
/// toolkit's.
[[nodiscard]] bool IsGridField(Kind kind);
/// Whether a node of this kind may be a grid message's `node`: a grid.
[[nodiscard]] bool IsGridNode(Kind kind);

/// A `text` node's text is at most 4,096 bytes.
[[nodiscard]] Check CheckText(std::string_view text);

/// What one window holds, which each change is checked against.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain count that the window's owner keeps and the checks read.
struct WindowCounts {
  std::size_t nodes = 0;
  std::size_t text_bytes = 0;
  /// Transitions and running animations.
  std::size_t motions = 0;
  /// Text areas.
  std::size_t text_areas = 0;
  /// Grids.
  std::size_t grids = 0;

  /// Whether one more node fits.
  [[nodiscard]] Check CheckNode() const;
  /// Whether `added` more text bytes fit.
  [[nodiscard]] Check CheckText(std::size_t added) const;
  /// Whether one more transition or animation fits.
  [[nodiscard]] Check CheckMotion() const;
  /// Whether one more text area fits.
  [[nodiscard]] Check CheckTextArea() const;
  /// Whether one more grid fits.
  [[nodiscard]] Check CheckGrid() const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Whether `name` is one of the accessibility roles of the scene.
[[nodiscard]] bool IsAccessibilityRole(std::string_view name);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_RULES_H_
