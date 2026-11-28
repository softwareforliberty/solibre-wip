// What the desktop's worker has been told of the apps (desktop R33, R34): the
// messages that bring it up to date with an `AppsView`, "each as it changes"
// and whole for a new desktop, one rule. A message counts as taken only when
// the core's output says so, and a focused set only when all of it is. The
// messages are the core's own values; the model that sends them makes the
// wire's from them. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_FEED_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_FEED_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "app_model.h"
#include "found_apps.h"
#include "scene/menus.h"

namespace solibre::display {

/// A found app, with how many there are (`found-app`).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the model turns into the wire's messages.
struct DesktopFoundApp {
  std::uint32_t app = 0;
  std::uint32_t count = 0;
  std::string id;
  std::string name;
  std::string bundle;
  std::string icon;
};

/// An app's state as the desktop knows it: `kStopped`, `kStarting` (a pending
/// start too), `kRunning` or `kNotResponding` (`app-state`).
struct DesktopAppState {
  std::uint32_t app = 0;
  RunState state = RunState::kStopped;
  std::uint32_t windows = 0;
  friend bool operator==(const DesktopAppState &,
                         const DesktopAppState &) = default;
};

/// The first message of a focused set: the app, or -1 for none, and whether it
/// handles Settings (`focused-app`).
struct DesktopFocusedApp {
  std::int32_t app = -1;
  bool settings = false;
};

/// One of its menus (`focused-menu`).
struct DesktopFocusedMenu {
  std::uint32_t menu = 0;
  scene::MenuSpec spec;
};

/// The end of a focused set (`focused-menus-end`).
struct DesktopFocusedMenusEnd {};

/// Closes the open menu (`dismiss`), which the feed never proposes.
struct DesktopDismiss {};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the feed proposes sending the desktop's worker.
using DesktopMessage =
    std::variant<DesktopFoundApp, DesktopAppState, DesktopFocusedApp,
                 DesktopFocusedMenu, DesktopFocusedMenusEnd, DesktopDismiss>;

class DesktopFeed {
 public:
  /// The messages, in order, that bring the desktop up to date with `view`:
  /// each found app it has not been told, each state that changed, then the
  /// focused set, whole, when it changed.
  [[nodiscard]] std::vector<DesktopMessage> Changes(const FoundApps &apps,
                                                    const AppsView &view);

  /// The output took the message; a focused set counts when its end is taken.
  void Taken(const DesktopMessage &message);

  /// A new desktop: it has been told nothing.
  void Reset();

 private:
  std::vector<bool> found_;
  std::vector<std::optional<DesktopAppState>> told_;
  std::optional<FocusedView> focused_;
  /// The set last proposed, which counts as told once its end is taken.
  FocusedView proposed_;
  bool in_set_ = false;
};

/// The messages that tell a focused set, from its `focused-app` to its end.
[[nodiscard]] std::vector<DesktopMessage> FocusedSet(const FocusedView &view);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DESKTOP_FEED_H_
