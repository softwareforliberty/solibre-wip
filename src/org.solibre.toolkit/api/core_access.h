// The one route from the public classes to an application's internals
// (desktop design, Toolkit): `Application` declares nothing of its core, its
// platform or its menus, only this class a friend, so `Image`, `Menu` and
// `MenuItem` reach them without a friend and an accessor each.
#ifndef SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
#define SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_

#include <set>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/menu.h>

#include "core/icons.h"
#include "core/menu_model.h"
#include "core/ports.h"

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

class CoreAccess {
 public:
  /// The model of the application's menus.
  [[nodiscard]] static MenuModel &Menus(Application &application);
  /// Takes `menu` out of the application's menus and destroys it, with its
  /// items.
  static void RemoveMenu(Application &application, Menu &menu);
  /// The application's pixel sealer; null before it is connected.
  [[nodiscard]] static PixelSealer *Sealer(const Application &application);
  /// The application's reader of icon files; null before it is connected.
  [[nodiscard]] static IconFiles *Files(const Application &application);
  /// The icons the application has read.
  [[nodiscard]] static IconCache &Icons(Application &application);
  /// The images that show an icon.
  [[nodiscard]] static ImageSet &Images(Application &application);
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_CORE_ACCESS_H_
