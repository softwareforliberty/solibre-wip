// The one route from the public classes to an application's internals
// (desktop design, Toolkit): `Application` declares nothing of its core, its
// platform or its menus, only this class a friend, so `Image`, `Menu` and
// `MenuItem` reach them without a friend and an accessor each.
#ifndef SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
#define SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <functional>
#include <set>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/color_picker.h>
#include <solibre/toolkit/color_well.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/desktop_events.h"
#include "core/desktop_port.h"
#include "core/icons.h"
#include "core/menu_model.h"
#include "core/ports.h"
#include "core/window_model.h"

namespace solibre::toolkit::detail {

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

/// What the application's picker and its wells know of each other: the
/// active well, and the picker while it lives. It outlives both, as each holds
/// it, so neither reaches the other after it is gone.
struct PickerLink {
  /// The active well, or null.
  ColorWell *active = nullptr;
  /// The picker, or null once it is destroyed.
  ColorPicker *picker = nullptr;
};

class CoreAccess {
 public:
  /// The application's picker, null until the first `ColorPicker::Of`.
  [[nodiscard]] static std::unique_ptr<ColorPicker> &PickerSlot(
      Application &application);
  /// What the picker and the wells share.
  [[nodiscard]] static std::shared_ptr<PickerLink> Link(
      Application &application);
  /// The model of the application's menus.
  [[nodiscard]] static MenuModel &Menus(Application &application);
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
  /// Whether the latest `environment` says this is the desktop's connection.
  [[nodiscard]] static bool IsDesktop(const Application &application);
  /// Makes a window of any kind, which the application owns, after the rules
  /// of a new window.
  [[nodiscard]] static std::expected<std::reference_wrapper<Window>, Error>
  MakeWindow(Application &application, WindowSpec spec);
  /// The id the worker knows the window by.
  [[nodiscard]] static std::uint32_t WindowId(const Window &window);
  /// The kind of the window.
  [[nodiscard]] static WindowKind KindOf(const Window &window);
  /// The model of the window the widget is in, or null when it is in none.
  [[nodiscard]] static const WindowModel *WindowOf(const Widget &widget);
  /// The id of the widget's node in its window.
  [[nodiscard]] static std::uint32_t NodeId(const Widget &widget);
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
