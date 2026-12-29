// What the worker tells the desktop (desktop R51): its six messages turned into
// the toolkit's own values, kept from `Connect` on until a handler is set,
// and given to it then. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DESKTOP_EVENTS_H_
#define SOLIBRE_TOOLKIT_CORE_DESKTOP_EVENTS_H_

#include <cstddef>
#include <functional>
#include <map>
#include <optional>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/types.h>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

class DesktopEvents {
 public:
  /// Events whose gathered menus take their room from `memory`, which
  /// outlives it: a focused set it can't give room for is dropped whole, and
  /// the desktop keeps the set it last showed (file-tracking R42).
  explicit DesktopEvents(memory::MemoryPort &memory = memory::HeapMemory())
      : memory_(&memory) {}

  /// Sets what hears each found app, and gives it each one that came before,
  /// the newest of each app, in dock order. An empty handler hears nothing and
  /// leaves what came kept.
  void OnFoundApp(std::function<void(const FoundAppInfo &)> handler);
  /// Sets what hears each app's state, and gives it the newest of each app
  /// that came before, in dock order.
  void OnAppState(std::function<void(const AppStateInfo &)> handler);
  /// Sets what hears the focused app with its menus, and gives it the newest
  /// whole set that came before.
  void OnFocusedApp(std::function<void(const FocusedAppInfo &)> handler);
  /// Sets what hears a `dismiss`; one that came before is gone.
  void OnDismiss(std::function<void()> handler);
  /// Takes every handler away, as the desktop's calls end; what comes then
  /// is kept again.
  void Clear();

  /// Gives `message` to the `On` of its kind when it is one of the desktop's
  /// six; false for any other, which it leaves alone.
  [[nodiscard]] bool Handle(const display::protocol::app::FromWorker &message);

  /// A `found-app`.
  void On(const display::protocol::app::FoundApp &found);
  /// An `app-state`.
  void On(const display::protocol::app::AppState &state);
  /// A `focused-app`, which begins a focused set.
  void On(const display::protocol::app::FocusedApp &focused);
  /// A `focused-menu`, a further menu of the set.
  void On(const display::protocol::app::FocusedMenu &menu);
  /// A `focused-menu-items`, a batch of a menu's items, or of the list of the
  /// submenu item it names.
  void On(const display::protocol::app::FocusedMenuItems &batch);
  /// A `focused-menu-items-end`, which ends a list: nothing to do.
  void On(const display::protocol::app::FocusedMenuItemsEnd &end);
  /// A `focused-menus-end`, which ends the set: it is given at once, or kept
  /// for the handler.
  void On(const display::protocol::app::FocusedMenusEnd &end);
  /// A `dismiss`: given at once, or dropped.
  void On(const display::protocol::app::Dismiss &dismiss);

 private:
  /// Whether the memory gives `bytes`, which it takes back at once.
  [[nodiscard]] bool Fits(std::size_t bytes) const;

  memory::MemoryPort *memory_;
  std::function<void(const FoundAppInfo &)> on_found_app_;
  std::function<void(const AppStateInfo &)> on_app_state_;
  std::function<void(const FocusedAppInfo &)> on_focused_app_;
  std::function<void()> on_dismiss_;
  // What came before a handler, the newest of each app.
  std::map<std::size_t, FoundAppInfo> found_;
  std::map<std::size_t, AppStateInfo> states_;
  // The set being gathered, and the newest whole one waiting for a handler.
  FocusedAppInfo gathering_;
  std::optional<FocusedAppInfo> focused_;
  // Whether the set being gathered can't be held, and so is dropped at its
  // end; and where each submenu item of it is: its menu and the item's id.
  bool dropped_ = false;
  std::map<std::pair<std::size_t, std::uint32_t>, std::size_t> submenu_at_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DESKTOP_EVENTS_H_
