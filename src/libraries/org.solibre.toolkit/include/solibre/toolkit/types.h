// The plain values of the toolkit's calls, in logical units (toolkit-demo R51):
// typed, so that no call takes a string the scene has to parse.
#ifndef SOLIBRE_TOOLKIT_TYPES_H_
#define SOLIBRE_TOOLKIT_TYPES_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/modifiers.h>

namespace solibre::toolkit {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A width and a height, in logical units.
struct Size {
  /// The width.
  int width = 0;
  /// The height.
  int height = 0;

  /// Whether both sides are equal.
  bool operator==(const Size &other) const = default;
};

/// A width or a height: `auto`, which is the content's size, or units.
struct Length {
  /// `auto`: the content's size.
  static constexpr Length Auto() { return Length{.is_auto = true, .units = 0}; }
  /// `units` logical units.
  static constexpr Length Units(int units) {
    return Length{.is_auto = false, .units = units};
  }

  /// Whether the length is `auto`.
  bool is_auto = true;
  /// The units, when the length is not `auto`.
  int units = 0;

  /// Whether both lengths are the same.
  bool operator==(const Length &other) const = default;
};

/// One axis of an offset: a decimal in logical units, or a decimal percentage
/// of the parent's box less its padding.
struct Offset {
  /// `amount` logical units.
  static constexpr Offset Units(double amount) {
    return Offset{.amount = amount, .percent = false};
  }
  /// `amount` percent of the parent's box.
  static constexpr Offset Percent(double amount) {
    return Offset{.amount = amount, .percent = true};
  }

  /// The units, or the percentage.
  double amount = 0;
  /// Whether `amount` is a percentage.
  bool percent = false;

  /// Whether both offsets are the same.
  bool operator==(const Offset &other) const = default;
};

/// How long a transition or an animation takes: a duration role or token of
/// the theme, or milliseconds.
struct Duration {
  /// The theme's role or token `role`, such as `motion.fade`.
  static Duration Role(std::string role) {
    return Duration{.role = std::move(role),
                    .time = std::chrono::milliseconds{0}};
  }
  /// `time` milliseconds.
  static Duration Milliseconds(std::chrono::milliseconds time) {
    return Duration{.role = {}, .time = time};
  }

  /// The role or token, or empty when the duration is in milliseconds.
  std::string role;
  /// The milliseconds, when `role` is empty.
  std::chrono::milliseconds time{0};

  /// Whether both durations are the same.
  bool operator==(const Duration &other) const = default;
};

/// A spacing or a radius: a role or token of the theme, or units.
struct Metric {
  /// The theme's role or token `role`, such as `card.padding`.
  static Metric Role(std::string role) {
    return Metric{.role = std::move(role), .units = 0};
  }
  /// `amount` logical units.
  static Metric Units(int amount) {
    return Metric{.role = {}, .units = amount};
  }

  /// The role or token, or empty when the metric is in units.
  std::string role;
  /// The units, when `role` is empty.
  int units = 0;

  /// Whether both metrics are the same.
  bool operator==(const Metric &other) const = default;
};

/// Which of a container's four corners are rounded (toolkit-polish R53). The
/// names are physical and never mirror. All on unless set.
struct Corners {
  /// Whether the top-left corner is rounded.
  bool top_left = true;
  /// Whether the top-right corner is rounded.
  bool top_right = true;
  /// Whether the bottom-right corner is rounded.
  bool bottom_right = true;
  /// Whether the bottom-left corner is rounded.
  bool bottom_left = true;
  /// Whether both are the same.
  bool operator==(const Corners &other) const = default;
};

/// Which of a container's four edges carry its border (toolkit-polish R53).
/// The names are physical and never mirror. All on unless set.
struct Edges {
  /// Whether the top edge carries the border.
  bool top = true;
  /// Whether the right edge carries the border.
  bool right = true;
  /// Whether the bottom edge carries the border.
  bool bottom = true;
  /// Whether the left edge carries the border.
  bool left = true;
  /// Whether both are the same.
  bool operator==(const Edges &other) const = default;
};

/// How a widget lays its children out along its main axis.
enum class Justify : std::uint8_t {
  /// At the start.
  kStart,
  /// In the middle.
  kCentre,
  /// At the end.
  kEnd,
  /// The first at the start, the last at the end, and the space between.
  kSpaceBetween,
};

/// How a widget places its children across its main axis.
enum class Align : std::uint8_t {
  /// At the start.
  kStart,
  /// In the middle.
  kCentre,
  /// At the end.
  kEnd,
  /// Stretched to fill.
  kStretch,
};

/// How a widget places itself across its parent's main axis, whatever the
/// parent's `Align` says.
enum class AlignSelf : std::uint8_t {
  /// As the parent says.
  kAuto,
  /// At the start.
  kStart,
  /// In the middle.
  kCentre,
  /// At the end.
  kEnd,
  /// Stretched to fill.
  kStretch,
};

/// Where a label's lines sit in its box.
enum class TextAlign : std::uint8_t {
  /// At the start of the line.
  kStart,
  /// In the middle.
  kCentre,
  /// At the end of the line.
  kEnd,
};

/// Whether a label breaks its text into lines.
enum class Wrap : std::uint8_t {
  /// One line.
  kNone,
  /// At word breaks, as wide as the box.
  kWords,
};

/// What a label does with the text its last line cannot hold.
enum class Overflow : std::uint8_t {
  /// Cuts it off.
  kClip,
  /// Ends the line with an ellipsis.
  kEllipsis,
};

/// The two fixed heights of a full-width status bar, as Apple's window bottom
/// bars have: small is 22 units, large 32.
enum class StatusBarSize : std::uint8_t { kSmall, kLarge };

/// How a transition or an animation eases its change over its duration.
enum class Easing : std::uint8_t {
  /// At a constant rate.
  kLinear,
  /// Slowly at first.
  kEaseIn,
  /// Slowly at the end.
  kEaseOut,
  /// Slowly at both ends.
  kEaseInOut,
};

/// What a transition or an animation moves.
enum class Property : std::uint8_t {
  /// A box's fill colour.
  kFill,
  /// A box's border colour.
  kBorder,
  /// A text's colour.
  kColour,
  /// A widget's opacity, and its children's.
  kOpacity,
  /// A widget's offset.
  kOffset,
};

/// The value of a property at one end of an animation: its kind is the
/// property's (an opacity, a colour, or a position for an offset).
struct Keyframe {
  /// What the value is.
  enum class Kind : std::uint8_t {
    /// An opacity, 0 to 255.
    kOpacity,
    /// A colour: a role, a token or a `#rrggbb` value.
    kColour,
    /// An offset on both axes.
    kPosition,
  };

  /// An opacity of `value`, 0 (clear) to 255 (solid).
  static Keyframe Opacity(int value) {
    Keyframe keyframe;
    keyframe.kind = Kind::kOpacity;
    keyframe.opacity = value;
    return keyframe;
  }
  /// A colour: a role or token of the theme, or `#rrggbb`.
  static Keyframe Colour(std::string colour) {
    Keyframe keyframe;
    keyframe.kind = Kind::kColour;
    keyframe.colour = std::move(colour);
    return keyframe;
  }
  /// An offset of `x` across and `y` down.
  static Keyframe At(Offset x, Offset y) {
    Keyframe keyframe;
    keyframe.kind = Kind::kPosition;
    keyframe.x = x;
    keyframe.y = y;
    return keyframe;
  }

  /// What the value is.
  Kind kind = Kind::kOpacity;
  /// The opacity, of a `kOpacity` keyframe.
  int opacity = 0;
  /// The colour, of a `kColour` keyframe.
  std::string colour;
  /// The offset across, of a `kPosition` keyframe.
  Offset x;
  /// The offset down, of a `kPosition` keyframe.
  Offset y;

  /// Whether both keyframes are the same.
  bool operator==(const Keyframe &other) const = default;
};

/// An animation of one property, which the scene worker runs by itself.
struct Animation {
  /// The value the animation starts from.
  Keyframe from;
  /// The value the animation ends at.
  Keyframe to;
  /// How long one run from `from` to `to` takes.
  Duration duration;
  /// How the run eases.
  Easing easing = Easing::kLinear;
  /// How many more times it runs after the first, 0 to 1,000.
  int repeat = 0;
  /// Whether every other run goes from `to` back to `from`.
  bool alternate = false;
};

/// How the pixels of an image carry their alpha (desktop R41).
enum class Alpha : std::uint8_t {
  /// `0x00RRGGBB`: drawn opaque.
  kOpaque,
  /// `0xAARRGGBB` with the colour as it is: drawn over what lies below.
  kStraight,
  /// `0xAARRGGBB` with each colour multiplied by the alpha: drawn over what
  /// lies below.
  kPremultiplied,
};

/// A key press or release, as the window with keyboard focus hears it
/// (desktop R67).
struct Key {
  /// The keysym of xkb.
  std::uint32_t keysym = 0;
  /// The UTF-8 text of the key, which may be empty.
  std::string text;
  /// Whether it is a press.
  bool pressed = false;
  /// Whether it is a repeat of the press.
  bool repeat = false;
  /// The modifier keys held as the press or release was sent (toolkit-parts
  /// R3).
  Modifiers modifiers = Modifiers::None();

  /// Whether both keys are the same.
  bool operator==(const Key &other) const = default;
};

/// A click on a button (toolkit-parts R4).
struct Click {
  /// How many clicks in a row on the button, each pressed within 500 ms of
  /// the one before: 1 for a click and 2 for the second of a double click (1
  /// to 255).
  std::uint32_t count = 1;
  /// The modifier keys held as the click was made.
  Modifiers modifiers = Modifiers::None();

  /// Whether both clicks are the same.
  bool operator==(const Click &other) const = default;
};

/// A place on the screen, in logical units (desktop R35).
struct Point {
  /// Across.
  int x = 0;
  /// Down.
  int y = 0;

  /// Whether both places are the same.
  bool operator==(const Point &other) const = default;
};

/// An app the core found, as the desktop is told of it (`found-app`, desktop
/// R51).
struct FoundAppInfo {
  /// Its place in dock order, from 0.
  std::size_t app = 0;
  /// How many apps were found.
  std::size_t count = 0;
  /// Its app id.
  std::string id;
  /// Its name.
  std::string name;
  /// Its bundle folder's path.
  std::string bundle;
  /// The name of its icon, or none.
  std::optional<std::string> icon;

  /// Whether both are the same.
  bool operator==(const FoundAppInfo &other) const = default;
};

/// Whether an app runs, as the desktop is told of it.
enum class AppRunState : std::uint8_t {
  /// It does not run.
  kStopped,
  /// It was started and has shown no window yet.
  kStarting,
  /// It runs.
  kRunning,
  /// It runs and does not answer.
  kNotResponding,
};

/// An app's state and its window count (`app-state`).
struct AppStateInfo {
  /// Its place in dock order.
  std::size_t app = 0;
  /// Whether it runs.
  AppRunState state = AppRunState::kStopped;
  /// How many windows it has.
  std::size_t windows = 0;

  /// Whether both are the same.
  bool operator==(const AppStateInfo &other) const = default;
};

/// An item of a menu the focused app declared.
struct MenuItemInfo {  // NOLINT(misc-no-recursion): copying copies the submenu
  /// Its id, 0 for a separator.
  std::uint32_t item = 0;
  /// Its title, or none for a separator.
  std::optional<std::string> title;
  /// Whether it can be picked.
  bool enabled = true;
  /// Its shortcut, or empty.
  std::string shortcut;
  /// Whether it shows its check mark, or none for an item that isn't
  /// checkable.
  std::optional<bool> checked = std::nullopt;
  /// Whether it opens a submenu (file-tracking R29).
  bool is_submenu = false;
  /// The submenu's items, none of which opens one.
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::vector<MenuItemInfo> submenu = {};

  /// Whether both are the same.
  // NOLINTNEXTLINE(misc-no-recursion): compares the submenu's items too
  bool operator==(const MenuItemInfo &other) const = default;
};

/// A further menu of the focused app.
struct MenuInfo {
  /// Its title.
  std::string title;
  /// Its items, in order.
  std::vector<MenuItemInfo> items;

  /// Whether both are the same.
  bool operator==(const MenuInfo &other) const = default;
};

/// The focused app, its Settings state and its further menus
/// (`focused-app`, its `focused-menu`s and `focused-menus-end`).
struct FocusedAppInfo {
  /// Its place in dock order, or none.
  std::optional<std::size_t> app;
  /// Whether it handles Settings.
  bool settings = false;
  /// Its further menus, in order.
  std::vector<MenuInfo> menus;

  /// Whether both are the same.
  bool operator==(const FocusedAppInfo &other) const = default;
};

/// What the About window shows of an app (toolkit-parts R31, R33), from its
/// manifest: its name and id, and each other value the manifest gives. A value
/// the manifest leaves out is none.
struct AboutValues {
  /// The app's name, 1 to 64 bytes; empty when no bundle started the app.
  std::string name;
  /// The app's id, as the manifest has it; empty when no bundle started the
  /// app.
  std::string id;
  /// The icon of the app's bundle the About window shows, as an app's icon
  /// is named; none for the generic icon.
  std::optional<std::string> icon;
  /// The version, 1 to 32 bytes.
  std::optional<std::string> version;
  /// The build, 1 to 32 bytes.
  std::optional<std::string> build;
  /// The developer, 1 to 64 bytes.
  std::optional<std::string> developer;
  /// A summary of the app, 1 to 255 bytes.
  std::optional<std::string> summary;
  /// The copyright line, 1 to 128 bytes.
  std::optional<std::string> copyright;
  /// A link, 9 to 255 bytes starting `https://`.
  std::optional<std::string> website;
  /// A link, as `website`.
  std::optional<std::string> support;
  /// A link, as `website`.
  std::optional<std::string> issues;
  /// The license, 1 to 64 bytes.
  std::optional<std::string> license;
  /// The credits, 1 to 512 bytes.
  std::optional<std::string> credits;
};

/// The values an app sets in place of its manifest's, each ranged as the
/// manifest's is (R31): a value set replaces the manifest's, and one left none
/// leaves it.
// jscpd:ignore-start (the options repeat the values' fields, each optional)
struct AboutOptions {
  /// Replaces the name.
  std::optional<std::string> name;
  /// Replaces the icon.
  std::optional<std::string> icon;
  /// Replaces the version.
  std::optional<std::string> version;
  /// Replaces the build.
  std::optional<std::string> build;
  /// Replaces the developer.
  std::optional<std::string> developer;
  /// Replaces the summary.
  std::optional<std::string> summary;
  /// Replaces the copyright.
  std::optional<std::string> copyright;
  /// Replaces the website.
  std::optional<std::string> website;
  /// Replaces the support link.
  std::optional<std::string> support;
  /// Replaces the issues link.
  std::optional<std::string> issues;
  /// Replaces the license.
  std::optional<std::string> license;
  /// Replaces the credits.
  std::optional<std::string> credits;
};
// jscpd:ignore-end

/// What the app learns of the screen it is on (desktop R51).
struct Environment {
  /// The scale of the screen: 1 is one device pixel to a unit.
  double scale = 1;
  /// The screen's size, in units.
  Size screen;
  /// Whether this is the desktop's connection.
  bool desktop = false;
  /// The path of the bundle folder whose start made the connection, or none
  /// when none did.
  std::optional<std::string> bundle;
  /// Whether an `open` waits for this start (text-editor R14): the app was
  /// started to open a document, which `Application::OnOpen` gives it.
  bool opening = false;
  /// Whether the connection holds the theme right, so it may set the variant
  /// (system-settings R7, R15).
  bool theme = false;
  /// What the About window shows of the app (R31).
  AboutValues about;
};

/// Why the worker did not set a text area's text (text-editor R10).
enum class AreaRefusal : std::uint8_t {
  /// An edit was made first: the text was set from an older copy. Declared
  /// only, so `kNoMemory` keeps its value (ADR 0016): it is never given.
  kStale,
  /// The worker could not hold the text.
  kNoMemory,
};

/// Where a text area's caret is (toolkit-polish R44): 1-based line and column
/// of the caret, counting code points, the code points the selection holds,
/// and the lines the text has.
struct TextAreaCaret {
  /// The caret's line, from 1.
  std::uint64_t line = 1;
  /// The caret's column, from 1.
  std::uint64_t column = 1;
  /// The code points selected.
  std::uint64_t selected = 0;
  /// The lines the text has.
  std::uint64_t lines = 1;
  /// Whether both are the same.
  bool operator==(const TextAreaCaret &other) const = default;
};

/// A variant of the theme: the whole screen is drawn in one (system-settings
/// R15).
enum class Variant : std::uint8_t {
  /// The light variant.
  kLight,
  /// The dark variant.
  kDark,
};

/// How a cell's shown text is placed.
enum class CellKind : std::uint8_t {
  /// Aligned at the start of the cell.
  kStart,
  /// Aligned at the end of the cell.
  kEnd,
  /// A number: at the end, and rounded to fit the cell.
  kNumber,
};

/// Where an edit is, which is where it started or opened.
enum class EditPlace : std::uint8_t {
  /// In the cell, in the grid's cell editor.
  kCell,
  /// In the linked field.
  kLinkedField,
};

/// What a commit of an edit says.
struct GridCommit {
  /// The committed text.
  std::string text;
  /// Whether the committed text follows the cell's input, which an edit
  /// started by F2, a press of count 2 or the linked field means: the app
  /// composes the new input from its own, then `text`.
  bool after_input = false;
};

/// A cell of a grid, counted from 0 (spreadsheet R33).
struct Cell {
  /// The row.
  std::uint32_t row = 0;
  /// The column.
  std::uint32_t column = 0;

  /// Whether both are equal.
  bool operator==(const Cell &other) const = default;
  /// Row first, then column.
  auto operator<=>(const Cell &other) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TYPES_H_
