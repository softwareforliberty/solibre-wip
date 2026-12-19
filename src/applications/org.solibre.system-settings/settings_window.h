// The Settings window (system-settings R18, Settings window): System Settings'
// one window, which holds the `Dark mode` switch.
#ifndef SOLIBRE_SYSTEM_SETTINGS_SETTINGS_WINDOW_H_
#define SOLIBRE_SYSTEM_SETTINGS_SETTINGS_WINDOW_H_

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/window.h>

namespace solibre::systemsettings {

/// Where System Settings says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// The name System Settings' lines begin with, followed by a colon and a space.
inline constexpr std::string_view kName = "system-settings";

/// System Settings' one window, with its `Dark mode` switch.
class SettingsWindow {
 public:
  /// A Settings window of `application`, which is connected and outlives it.
  /// Each line goes to `say`.
  SettingsWindow(toolkit::Application &application, Say say);
  SettingsWindow(const SettingsWindow &) = delete;
  SettingsWindow &operator=(const SettingsWindow &) = delete;
  SettingsWindow(SettingsWindow &&) = delete;
  SettingsWindow &operator=(SettingsWindow &&) = delete;
  /// Stops the application and the window telling this of a variant, a flip
  /// or a close, without calling the window or its switch, which the toolkit
  /// may have freed already. The window, if open, is the toolkit's, and goes
  /// when the loop ends.
  ~SettingsWindow();

  /// Makes the window, its switch on while the variant is dark, unless one is
  /// open (system-settings R17: at most one). False when the display refuses
  /// the window.
  [[nodiscard]] bool Show();

 private:
  // Sets the switch to the state of the variant the screen is in.
  void ShowCurrentVariant();
  // The user flipped the switch to `on`: asks for the variant it means.
  void Flipped(bool on);

  toolkit::Application *application_;
  Say say_;
  // The open window and its switch, null when none is open.
  toolkit::Window *window_ = nullptr;
  toolkit::Switch *toggle_ = nullptr;
  // What the handlers hold to reach this: null once this is destroyed, for
  // the handlers outlive it in the toolkit's window.
  std::shared_ptr<SettingsWindow *> self_;
};

}  // namespace solibre::systemsettings

#endif  // SOLIBRE_SYSTEM_SETTINGS_SETTINGS_WINDOW_H_
