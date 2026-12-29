// What a toolkit call that cannot be made gives back (toolkit-demo R56).
#ifndef SOLIBRE_TOOLKIT_ERROR_H_
#define SOLIBRE_TOOLKIT_ERROR_H_

#include <cstdint>
#include <expected>
#include <initializer_list>
#include <optional>

/// The toolkit: the windows and widgets an app builds on the scene worker.
namespace solibre::toolkit {

/// One value for each rule of the scene's Tree rules and Limits that a call
/// can break, and one for each way the connection is wrong. A call that gives
/// one has changed nothing and sent nothing.
enum class Error : std::uint8_t {
  /// The application has no connection to the scene worker yet.
  kNotConnected,
  /// The application is connected already.
  kAlreadyConnected,
  /// More than 4,096 changes before one commit.
  kTooManyChanges,
  /// More than 256 windows.
  kTooManyWindows,
  /// A window wider than the worker holds: over 4,096 units, or 8,192 device
  /// pixels across.
  kWindowTooWide,
  /// Windows of more than 64 Mi device pixels in all.
  kTooManyDevicePixels,
  /// A window's minimum size outside 64 to the window's size.
  kMinimumOutOfRange,
  /// More than 4,096 widgets in a window.
  kTooManyNodes,
  /// A widget nested more than 32 levels deep.
  kTooDeep,
  /// A parent that holds no children: a label, a field, an image.
  kParentHoldsNothing,
  /// A control (a button, a field or a list) under a button.
  kControlUnderButton,
  /// A second child under a scroll view.
  kScrollHoldsOne,
  /// A list row at or past the list's row count.
  kRowOutOfRange,
  /// A list row another child holds.
  kRowHeld,
  /// A list's row count at or below a row a child holds. No public call gives
  /// it (`List::SetRowCount` drops those rows first); it keeps its place for
  /// the ABI.
  kRowsBelowChild,
  /// A `before` widget that is not a child of the parent.
  kBeforeNotAChild,
  /// A `before` widget under a list, whose rows are placed by their number.
  kBeforeUnderList,
  /// A maximum size below its minimum.
  kMaximumBelowMinimum,
  /// A field's text longer than its maximum length.
  kFieldTextTooLong,
  /// A text longer than 4,096 bytes.
  kTextTooLong,
  /// More than 256 KiB of text in one window.
  kWindowTextTooLong,
  /// More than 256 transitions and animations in one window.
  kTooManyMotions,
  /// More than 4 text areas in one window.
  kTooManyTextAreas,
  /// A role that is not an accessibility role.
  kUnknownRole,
  /// A value outside what the scene takes: a title that is empty or longer
  /// than 128 bytes, or a length, offset or duration out of its range.
  kOutOfRange,
  /// A ninth further menu (desktop R49).
  kTooManyMenus,
  /// A menu title that is not 1 to 64 bytes of display text.
  kMenuTitleInvalid,
  /// A 33rd item in a menu, separators counted. Declared only, so no later
  /// value shifts (ADR 0016): no menu has an item limit now, and it is never
  /// given.
  kTooManyMenuItems,
  /// An item id above 2147483647, or a title that is not at most 64 bytes of
  /// display text, or not empty for a separator.
  kMenuItemInvalid,
  /// An item id that another item of the app has.
  kMenuItemRepeated,
  /// A shortcut the desktop's Limits do not allow, `Super+Q` and `Super+W`
  /// included.
  kShortcutInvalid,
  /// A shortcut that another item of the app has.
  kShortcutRepeated,
  /// A window smaller than its kind allows.
  kWindowTooSmall,
  /// An icon whose size is not 1 to 48 units, whose name is not a file name,
  /// or whose rasters cannot be read or are another size (desktop R37).
  kIconUnreadable,
  /// A call only the desktop's connection may make (desktop R51).
  kNotDesktop,
  /// A menu window anchored to a widget that is not in the bar's window.
  kAnchorNotInBar,
  /// A second bar or dock window, or a third menu window.
  kTooManyDesktopWindows,
  /// A text that is not text: not valid UTF-8, or holding a NUL (text-editor
  /// R2).
  kTextInvalid,
  /// A text the toolkit cannot hold, for want of memory.
  kNoMemory,
  /// A path that is not absolute, or is empty or over 4,095 bytes (text-editor
  /// R14).
  kPathInvalid,
  /// A call the connection has no right to make: setting the variant without
  /// the theme right (system-settings R15).
  kNotPermitted,
  /// A shown text of a grid cell over 256 bytes (spreadsheet R33).
  kTooLong,
  /// A second grid in a window (spreadsheet Toolkit API).
  kLimit,
};

// The helpers below are function objects, not functions, so that a call
// `Ignore(result)` in an app's namespace never finds them by argument-dependent
// lookup (the argument's type is `solibre::toolkit::Error`) next to an app's
// own helper of the same name, which an app keeps until it moves onto these.

/// The type of `Ignore`.
struct IgnoreFn {
  /// Drops what a toolkit call gave, for a caller that goes on whatever it
  /// says: the values it sets are its own, and a failure changes nothing it
  /// depends on. A dropped result is said, not forgotten.
  template <typename T>
  void operator()(const std::expected<T, Error> & /*result*/) const {}
  /// Drops a `bool`, such as whether a window was shown, on purpose.
  void operator()(bool /*result*/) const {}
};

/// Drops a result on purpose, as `IgnoreFn` says.
// NOLINTNEXTLINE(readability-identifier-naming): called as a function.
inline constexpr IgnoreFn Ignore{};

/// The type of `FirstError`.
struct FirstErrorFn {
  /// The error of the first of `results`, each a `std::expected` of any value
  /// whose error is `Error`, that failed, or none when all succeeded.
  template <typename... Results>
  [[nodiscard]] std::optional<Error> operator()(
      const Results &...results) const {
    std::optional<Error> first;
    const auto note = [&first](const auto &result) {
      if (!first && !result) {
        first = result.error();
      }
    };
    (note(results), ...);
    return first;
  }
};

/// The first error of several results, as `FirstErrorFn` says.
// NOLINTNEXTLINE(readability-identifier-naming): called as a function.
inline constexpr FirstErrorFn FirstError{};

/// The type of `All`.
struct AllFn {
  /// The first error of `steps`, each a call that gave
  /// `std::expected<void, Error>`, or success when none failed. Every step has
  /// run by the time it is given.
  [[nodiscard]] std::expected<void, Error> operator()(
      std::initializer_list<std::expected<void, Error>> steps) const {
    for (const std::expected<void, Error> &step : steps) {
      if (!step) {
        return std::unexpected(step.error());
      }
    }
    return {};
  }
};

/// The first error of several steps, as `AllFn` says.
// NOLINTNEXTLINE(readability-identifier-naming): called as a function.
inline constexpr AllFn All{};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_ERROR_H_
