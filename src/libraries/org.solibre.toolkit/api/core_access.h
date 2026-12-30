// The one route from the public classes to an application's internals
// (desktop design, Toolkit): `Application` declares nothing of its core, its
// platform or its menus, only this class a friend, so `Image`, `Menu` and
// `MenuItem` reach them without a friend and an accessor each.
#ifndef SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
#define SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/undo_stack.h>

#include "core/desktop_events.h"
#include "core/desktop_port.h"
#include "core/events.h"
#include "core/field_texts.h"
#include "core/icons.h"
#include "core/menu_model.h"
#include "core/pop_up_answers.h"
#include "core/ports.h"
#include "core/timers.h"
#include "core/window_model.h"
#include "undo_registry.h"

namespace solibre::toolkit::detail {

class WindowNode;

/// The images that show an icon, which the application shows again at each
/// change of scale. It lives as long as the application's state, which each
/// image outlives its own use of: the images go with the windows first.
class ImageSet {
 public:
  void Add(Image &image) { images_.insert(&image); }
  void Remove(Image &image) { images_.erase(&image); }
  [[nodiscard]] bool Has(Image &image) const {
    return images_.contains(&image);
  }
  /// The images now in the set, for a loop that may change it.
  [[nodiscard]] std::set<Image *> Copy() const { return images_; }

 private:
  std::set<Image *> images_;
};

/// What a `Menu` keeps besides its items, held by the application so that
/// the public class keeps the layout it had (ADR 0016): its entries' ids in
/// order, 0 for a separator, and the submenus it owns.
struct MenuEntries {
  std::vector<std::uint32_t> ids;
  std::vector<std::unique_ptr<Submenu>> submenus;
};

class CoreAccess {
 public:
  /// The model of the application's menus.
  [[nodiscard]] static MenuModel &Menus(Application &application);
  /// The entries `menu` keeps, which the application holds for it.
  [[nodiscard]] static MenuEntries &EntriesOf(Application &application,
                                              const Menu &menu);
  /// Takes `menu` out of the application's menus and destroys it, with its
  /// items.
  static void RemoveMenu(Application &application, Menu &menu);
  /// The application's pixel sealer; null before it is connected.
  [[nodiscard]] static PixelSealer *Sealer(const Application &application);
  /// The application's sealer and mapper of text; null before it is
  /// connected.
  [[nodiscard]] static TextMemory *Memory(const Application &application);
  /// The application's reader of icon files; null before it is connected.
  [[nodiscard]] static IconFiles *Files(const Application &application);
  /// The icons the application has read.
  [[nodiscard]] static IconCache &Icons(Application &application);
  /// The images that show an icon.
  [[nodiscard]] static ImageSet &Images(Application &application);
  /// What hears the desktop's messages; null before it is connected.
  [[nodiscard]] static DesktopEvents *Events(Application &application);
  /// What takes the desktop's requests; null before it is connected.
  [[nodiscard]] static DesktopPort *Requests(Application &application);
  /// The text input of the application's plain fields, none while the
  /// application is being destroyed.
  [[nodiscard]] static std::optional<std::reference_wrapper<FieldTexts>> Texts(
      Application &application);
  /// What waits for the answers of the pop-up menus; null before it is
  /// connected.
  [[nodiscard]] static PopUpAnswers *PopUps(Application &application);
  /// A window id nothing has used, for a pop-up menu; none before it is
  /// connected.
  [[nodiscard]] static std::optional<std::uint32_t> NewWindowId(
      Application &application);
  /// The time now, by the application's clock; the epoch before it is
  /// connected.
  [[nodiscard]] static TimePoint Now(Application &application);
  /// Sets a timer like `Application::After`, and names it for `CancelTimer`;
  /// none when the application has no timer queue: before it is connected, or
  /// while it is destroyed.
  [[nodiscard]] static std::optional<TimerHandle> SetTimer(
      Application &application, std::chrono::milliseconds delay,
      std::function<void()> function);
  /// Stops the timer `handle` names, if it still waits. Does nothing when the
  /// application has no timer queue.
  static void CancelTimer(Application &application, const TimerHandle &handle);
  /// How many timers wait; none before the application is connected. For the
  /// tests.
  [[nodiscard]] static std::size_t TimersWaiting(Application &application);
  /// Whether the latest `environment` says this is the desktop's connection.
  [[nodiscard]] static bool IsDesktop(const Application &application);
  /// Makes a window of any kind, which the application owns, after the rules
  /// of a new window.
  [[nodiscard]] static std::expected<std::reference_wrapper<Window>, Error>
  MakeWindow(Application &application, WindowSpec spec);
  /// Whether `window` is a normal window of the application whose creation an
  /// earlier turn sent, which a dialog or a panel window may belong to.
  [[nodiscard]] static bool OwnsShownNormalWindow(
      const Application &application, const Window &window);
  /// Whether the window with the id is to be destroyed at the end of this
  /// turn.
  [[nodiscard]] static bool IsClosing(const Application &application,
                                      std::uint32_t window);
  /// The id the worker knows the window by.
  [[nodiscard]] static std::uint32_t WindowId(const Window &window);
  /// The kind of the window.
  [[nodiscard]] static WindowKind KindOf(const Window &window);
  /// The window's node, which holds what the window has set to hear of it.
  [[nodiscard]] static WindowNode &NodeOf(Window &window);
  /// The application's undo stacks and their ready-made items; null while
  /// the application is being destroyed.
  [[nodiscard]] static UndoRegistry *Undo(Application &application);
  /// The stack is going: no window has it any more.
  static void StackGone(Application &application, const StackEvents &stack);
  /// The stack that Undo and Redo act on now, or null.
  [[nodiscard]] static StackEvents *ActiveStack(Application &application);
  /// Gives the window the stack, which it uses in place of any other.
  static void SetWindowStack(Window &window, undo::UndoStack &stack);
  /// What a stack hears of the worker, or none while nothing of the toolkit
  /// uses it.
  [[nodiscard]] static StackEvents *EventsOf(Application &application,
                                             const undo::UndoStack &stack);
  /// The model of the window the widget is in, or null when it is in none.
  [[nodiscard]] static const WindowModel *WindowOf(const Widget &widget);
  /// The id of the widget's node in its window.
  [[nodiscard]] static std::uint32_t NodeId(const Widget &widget);
  /// The widget's node state.
  [[nodiscard]] static NodeState &StateOf(const Widget &widget);
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
