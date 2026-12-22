// The path bar (files-app R14): a toolkit breadcrumb bar of the shown folder's
// path over a `Browser`. Files' window and Text Editor's Save and Open windows
// both show it above the list.
#ifndef SOLIBRE_FILE_CHOOSER_PATH_BAR_H_
#define SOLIBRE_FILE_CHOOSER_PATH_BAR_H_

#include <cstddef>
#include <functional>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/breadcrumb_bar.h>
#include <solibre/toolkit/container.h>

#include <solibre/file-chooser/browser.h>

namespace solibre::filechooser {

/// A breadcrumb bar of the shown folder's path, over a `Browser`.
class PathBar {
 public:
  /// What runs, after the click's handler has returned, once a click on a
  /// crumb has shown its folder, so the owner can show the browser as it is.
  using Navigated = std::function<void()>;

  /// A bar of `browser`, in the windows of `application`, which is
  /// connected. The two outlive the bar.
  PathBar(toolkit::Application &application, Browser &browser,
          Navigated on_navigated);
  PathBar(const PathBar &) = delete;
  PathBar &operator=(const PathBar &) = delete;
  PathBar(PathBar &&) = delete;
  PathBar &operator=(PathBar &&) = delete;
  ~PathBar() = default;

  /// Adds the bar to `container`, which the bar doesn't own, and
  /// shows the browser's crumbs in it; whether it could.
  [[nodiscard]] bool Build(toolkit::Container &container);
  /// Shows the browser's crumbs again. Never from a crumb's own handler.
  void Refresh();
  /// Forgets the bar, for its container is emptied: `Refresh` does nothing
  /// until the next `Build`.
  void Detach() { bar_ = nullptr; }

 private:
  toolkit::Application *application_;
  Browser *browser_;
  Navigated on_navigated_;
  void Clicked(std::size_t index);

  toolkit::BreadcrumbBar *bar_ = nullptr;
  std::vector<Crumb> crumbs_;
};

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_PATH_BAR_H_
