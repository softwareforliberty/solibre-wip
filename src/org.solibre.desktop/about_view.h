// The About window (desktop R39, About windows): an ordinary window of the
// desktop's, at most one, showing the system's or an app's information.
#ifndef SOLIBRE_DESKTOP_ABOUT_VIEW_H_
#define SOLIBRE_DESKTOP_ABOUT_VIEW_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/window.h>

#include "core/about_content.h"

namespace solibre::desktop {

class AboutView {
 public:
  /// An About window made by `application` and raised by `desktop`, which
  /// outlive it, whose icon falls back on the `app` icon of `own_bundle`;
  /// `closed` runs when the user closes the window with its button.
  AboutView(toolkit::Application &application, toolkit::Desktop &desktop,
            std::string own_bundle, std::function<void()> closed);

  /// Shows `content`, closing the window shown; false when the window can't
  /// be made.
  [[nodiscard]] bool Show(const AboutContent &content);
  /// Raises the window shown above the other windows and focuses it.
  void Raise();
  /// Closes the window shown, if there is one.
  void Close();
  [[nodiscard]] bool IsShown() const { return window_ != nullptr; }

 private:
  toolkit::Application *application_;
  toolkit::Desktop *desktop_;
  std::string own_bundle_;
  std::function<void()> closed_;
  toolkit::Window *window_ = nullptr;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_ABOUT_VIEW_H_
