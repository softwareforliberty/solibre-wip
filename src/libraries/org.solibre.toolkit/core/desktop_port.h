// What the desktop asks of the core (desktop R51, R65): `activate`,
// `quit-app`, `open-settings`, `pick`, `raise-window`, `open-document` and
// `set-variant`, `undo-text`, `text-break` and `open-pop-up`,
// checked against the worker's bounds, counted in the turn's transaction and
// sent with the turn's other messages. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DESKTOP_PORT_H_
#define SOLIBRE_TOOLKIT_CORE_DESKTOP_PORT_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "ports.h"
#include "protocol/app.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

class DesktopPort {
 public:
  /// A port that counts its requests in `pending`, which outlives it.
  explicit DesktopPort(PendingChanges &pending) : pending_(&pending) {}

  /// Asks the core to activate the app at the place in dock order.
  /// `Error::kOutOfRange` past place 15, and `Error::kTooManyChanges` when
  /// the transaction is full: nothing is queued then.
  [[nodiscard]] std::expected<void, Error> Activate(std::size_t app);
  /// Asks the core to quit the app, as `Activate` is checked.
  [[nodiscard]] std::expected<void, Error> QuitApp(std::size_t app);
  /// Asks the core to open the app's Settings, as `Activate` is checked.
  [[nodiscard]] std::expected<void, Error> OpenSettings(std::size_t app);
  /// Asks the core to have the app show its About window (toolkit-parts R32),
  /// checked as `Activate` is.
  [[nodiscard]] std::expected<void, Error> OpenAbout(std::size_t app);
  /// Asks the core to pick the app's menu item, which is 1 to 2147483647: as
  /// `Activate` is checked, and `Error::kOutOfRange` for any other item.
  [[nodiscard]] std::expected<void, Error> Pick(std::size_t app,
                                                std::uint32_t item);
  /// Asks the core to raise and focus the desktop's own normal window, as
  /// `Activate` is checked, with `Error::kOutOfRange` for a window id the
  /// worker does not take.
  [[nodiscard]] std::expected<void, Error> RaiseWindow(std::uint32_t window);

  /// Asks the core to open the document at `path` in the app that opens such
  /// documents (text-editor R14). `Error::kPathInvalid` for a path that is
  /// empty, not absolute or over 4,095 bytes, and `Error::kTooManyChanges`
  /// when the transaction is full: nothing is queued then.
  [[nodiscard]] std::expected<void, Error> OpenDocument(
      const std::string &path);

  /// Asks the core to switch the screen to `variant`, as `Activate` is
  /// checked (system-settings R15). The caller has seen to the theme right.
  [[nodiscard]] std::expected<void, Error> SetVariant(Variant variant);

  /// Asks the worker to undo (or, with `redo`, redo) the step `serial` of the
  /// field or text area `node` of `window` (toolkit-parts R51), checked as
  /// `Activate` is.
  [[nodiscard]] std::expected<void, Error> UndoText(std::uint32_t window,
                                                    std::uint32_t node,
                                                    std::uint32_t serial,
                                                    bool redo);
  /// Asks the worker to end the typing run of the field or text area `node`
  /// of `window` if its step is still `serial` (R46, R51), checked as
  /// `Activate` is.
  [[nodiscard]] std::expected<void, Error> TextBreak(std::uint32_t window,
                                                     std::uint32_t node,
                                                     std::uint32_t serial);

  /// Asks the worker to open the pop-up menu `open` (toolkit-parts R24),
  /// checked as `Activate` is.
  [[nodiscard]] std::expected<void, Error> OpenPopUp(
      std::uint32_t pop_up, std::uint32_t owner, int anchor, Point at,
      std::vector<display::protocol::app::MenuItem> items, int beside = -1);

  /// The requests waiting, in order, then none.
  [[nodiscard]] std::vector<Outbound> Flush();

 private:
  [[nodiscard]] std::expected<void, Error> Queue(Message message);

  PendingChanges *pending_;
  std::vector<Outbound> waiting_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DESKTOP_PORT_H_
