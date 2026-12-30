// The handshake of one core channel, the first and each reconnect (R5, R23,
// R28, R33): `hello` and the version, `start` on the first channel alone, then
// `theme` and exactly as many `font`s as it says. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CORE_SESSION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CORE_SESSION_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "protocol/worker.h"
#include "worker_output.h"

namespace solibre::display {

/// What a channel's handshake gives once its last `font` has come: the theme
/// to use and the font files, in the order of `FontFiles(theme)`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value handed over once.
struct CoreHandshake {
  Theme theme;
  /// The theme's text as the core sent it, which the app is sent as well.
  std::string theme_text;
  Variant variant = Variant::kLight;
  /// The core's scale, `theme`'s 256ths of it divided out.
  double scale = 1;
  std::vector<kit::UniqueFd> fonts;
  /// Whether the app is the desktop and the bundle folder whose start made
  /// it, from `start`, and the screen's size in units, from `screen` (desktop
  /// R34, R42).
  bool desktop = false;
  std::string bundle;
  /// Whether an `open` waits for this start, from `start` (text-editor R14).
  bool opening = false;
  /// Whether the app holds the theme right, from `start` (system-settings R7).
  bool theme_right = false;
  /// The app's About values, from `start` (toolkit-parts R31).
  protocol::worker::AboutValues about;
  int screen_width = 0;
  int screen_height = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class CoreSession {
 public:
  /// `first` for the worker's first core channel, which starts with `start`,
  /// false for a reconnect, which does not.
  CoreSession(WorkerOutput &output, bool first)
      : output_(&output), first_(first) {}

  /// Takes the next message of the channel. Nothing until the last `font`
  /// arrives, which gives the handshake; the problem for a message out of
  /// order, no common version, a theme that can't be read or parsed, or a
  /// `fonts` count that isn't the theme's number of font files.
  [[nodiscard]] std::expected<std::optional<CoreHandshake>, std::string>
  OnMessage(protocol::worker::FromCore message);

  /// The `session` of the channel's `start`, once it has come.
  [[nodiscard]] std::optional<std::uint32_t> Session() const {
    return session_;
  }

 private:
  enum class Wants { kHello, kStart, kTheme, kFont, kDone };

  /// The problem for a message that is not the one the handshake wants.
  [[nodiscard]] std::string_view Missing() const;

  std::expected<std::optional<CoreHandshake>, std::string> OnHello(
      const protocol::worker::Hello &hello);
  std::expected<std::optional<CoreHandshake>, std::string> OnTheme(
      protocol::worker::Theme theme);
  std::expected<std::optional<CoreHandshake>, std::string> OnFont(
      protocol::worker::Font font);

  WorkerOutput *output_;
  bool first_;
  Wants wants_ = Wants::kHello;
  std::optional<std::uint32_t> session_;
  CoreHandshake handshake_;
  std::size_t fonts_wanted_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CORE_SESSION_H_
