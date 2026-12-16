// Which window gets keyboard focus after a change, and what that makes the
// focused app (desktop R14 to R16, R26's return, R72): one pure function over
// the stack's order, what each window's connection is, the focused app and
// one event. A window of the desktop's connection, whatever its kind, leaves
// the focused app as it was; one of a stopped app's or an unidentified
// connection makes it none; focus moved to no window leaves it unchanged.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOCUS_RULES_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOCUS_RULES_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "windows.h"

namespace solibre::display {

/// What a window's connection is (desktop R14): a found app's current run,
/// a stopped found app's leftover, the desktop's, or one the core took on the
/// app socket.
enum class Connection : std::uint8_t {
  kFoundApp,
  kStoppedApp,
  kDesktop,
  kUnidentified
};

/// A window of the stack as the rules see it. Only a found app's has an app,
/// its place in dock order.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the rules read.
struct StackEntry {
  WindowKey key;
  WindowKind kind = WindowKind::kNormal;
  Connection connection = Connection::kUnidentified;
  std::size_t app = 0;
  /// A panel window of an app that is not the focused app.
  bool hidden = false;
  /// Whether the window has the close button, which Super+W needs (R10).
  bool closable = true;
};

/// What happened.
enum class FocusEvent : std::uint8_t {
  /// `window` has keyboard focus now (a press, a shown window, a raise, or
  /// none for a press over no window).
  kFocused,
  /// The focused window went.
  kFocusedGone,
  /// The focused app stopped running.
  kAppStopped,
  /// A menu closed; `window` is the window its removal reported, which had
  /// focus before it.
  kMenuClosed,
};

/// What the rules are asked. Every field is set: a missing one is a compile
/// warning, not a quiet default.
struct FocusInput {
  FocusEvent event;
  /// The stack after the change, the lowest window first.
  std::span<const StackEntry> stack;
  std::optional<WindowKey> window;
  std::optional<std::size_t> focused_app;
};

/// What to do with the window or the app: leave it, make it none, or set it.
enum class FocusChange : std::uint8_t { kUnchanged, kNone, kSet };

struct FocusAnswer {
  FocusChange window = FocusChange::kUnchanged;
  /// The window to focus, for `window` being `kSet`.
  WindowKey key;
  FocusChange app = FocusChange::kUnchanged;
  /// The focused app, for `app` being `kSet`.
  std::size_t app_index = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The focus after the event.
[[nodiscard]] FocusAnswer NextFocus(const FocusInput &input);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOCUS_RULES_H_
