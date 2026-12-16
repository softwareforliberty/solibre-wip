// What the app is to its worker (desktop R34): the desktop or not, from the
// core's `start`, which decides whether the app may send the desktop's
// requests and be sent the desktop's messages, and the relay of both ways:
// the core's messages for the app, as the app's, and the app's requests of
// the desktop, as the core's. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_ROLE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_ROLE_H_

#include <expected>
#include <optional>
#include <string>
#include <variant>

#include "protocol/app.h"
#include "protocol/worker.h"

namespace solibre::display {

/// What an app asks the core for: the desktop's four requests and its
/// `open-about` (toolkit-parts R32), and any app's
/// `raise-window` and any app but the desktop's `open-document` (text-editor
/// R14, R16), and the `set-variant` of an app that holds the theme right
/// (system-settings R7).
using DesktopRequest =
    std::variant<protocol::worker::Activate, protocol::worker::QuitApp,
                 protocol::worker::OpenSettings, protocol::worker::Pick,
                 protocol::worker::RaiseWindow, protocol::worker::OpenDocument,
                 protocol::worker::SetVariant, protocol::worker::OpenAbout>;

class AppRole {
 public:
  /// A role that is the desktop's when `desktop`.
  explicit AppRole(bool desktop = false) : desktop_(desktop) {}

  /// Whether the app is the desktop, from `start`.
  void SetDesktop(bool desktop) { desktop_ = desktop; }
  [[nodiscard]] bool Desktop() const { return desktop_; }

  /// Whether the app holds the theme right, from `start` (system-settings
  /// R7): only then may it send `set-variant`, and only then is it sent
  /// `variant`.
  void SetThemeRight(bool right) { theme_right_ = right; }
  [[nodiscard]] bool ThemeRight() const { return theme_right_; }

  /// The app's message as the core's request, when it is one of the
  /// desktop's: nothing for any other message. The problem is the app's
  /// protocol error of sending one when it is not the desktop, or of sending
  /// a `set-variant` without the theme right.
  [[nodiscard]] std::expected<std::optional<DesktopRequest>, std::string>
  ToCore(const protocol::app::FromApp &message) const;

  /// The core's message as the app's, when it is one the app is sent
  /// (`quit`, `reopen`, `settings`, `picked`, `about`, `variant` when the app
  /// holds the
  /// theme right, and for the desktop `found-app` to `dismiss`): nothing for
  /// any other message. The problem is the
  /// core's protocol error of sending a desktop message to an app that is
  /// not the desktop.
  [[nodiscard]] std::expected<std::optional<protocol::app::FromWorker>,
                              std::string>
  ToApp(const protocol::worker::FromCore &message) const;

 private:
  bool desktop_;
  bool theme_right_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_APP_ROLE_H_
