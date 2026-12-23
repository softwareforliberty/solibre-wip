#include "desktop_port.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "ports.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

// Whether `value` is within the bounds of a field.
template <typename Bounds>
bool Within(const Bounds &bounds, std::uint64_t value) {
  return value >= static_cast<std::uint64_t>(bounds.min) &&
         value <= static_cast<std::uint64_t>(bounds.max);
}

}  // namespace

std::expected<void, Error> DesktopPort::Activate(std::size_t app) {
  if (!Within(app::kActivateApp, app)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::Activate{static_cast<std::uint32_t>(app)});
}

std::expected<void, Error> DesktopPort::QuitApp(std::size_t app) {
  if (!Within(app::kQuitAppApp, app)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::QuitApp{static_cast<std::uint32_t>(app)});
}

std::expected<void, Error> DesktopPort::OpenSettings(std::size_t app) {
  if (!Within(app::kOpenSettingsApp, app)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::OpenSettings{static_cast<std::uint32_t>(app)});
}

std::expected<void, Error> DesktopPort::OpenAbout(std::size_t app) {
  if (!Within(app::kOpenAboutApp, app)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::OpenAbout{static_cast<std::uint32_t>(app)});
}

std::expected<void, Error> DesktopPort::Pick(std::size_t app,
                                             std::uint32_t item) {
  if (!Within(app::kPickApp, app) || !Within(app::kPickItem, item)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::Pick{static_cast<std::uint32_t>(app), item});
}

std::expected<void, Error> DesktopPort::RaiseWindow(std::uint32_t window) {
  if (!Within(app::kRaiseWindowWindow, window)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::RaiseWindow{window});
}

std::expected<void, Error> DesktopPort::OpenDocument(const std::string &path) {
  if (!Within(app::kOpenDocumentPath, path.size()) || path.front() != '/') {
    return std::unexpected(Error::kPathInvalid);
  }
  return Queue(app::OpenDocument{path});
}

std::expected<void, Error> DesktopPort::SetVariant(Variant variant) {
  return Queue(app::SetVariant{variant == Variant::kDark
                                   ? app::ThemeVariant::kDark
                                   : app::ThemeVariant::kLight});
}

std::expected<void, Error> DesktopPort::UndoText(std::uint32_t window,
                                                 std::uint32_t node,
                                                 std::uint32_t serial,
                                                 bool redo) {
  if (!Within(app::kUndoTextWindow, window) ||
      !Within(app::kUndoTextNode, node)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::UndoText{window, node, serial, redo});
}

std::expected<void, Error> DesktopPort::TextBreak(std::uint32_t window,
                                                  std::uint32_t node,
                                                  std::uint32_t serial) {
  if (!Within(app::kTextBreakWindow, window) ||
      !Within(app::kTextBreakNode, node)) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Queue(app::TextBreak{window, node, serial});
}

std::expected<void, Error> DesktopPort::OpenPopUp(
    std::uint32_t pop_up, std::uint32_t owner, int anchor, Point at,
    std::vector<app::MenuItem> items, int beside) {
  return Queue(app::OpenPopUp{pop_up, owner, anchor, at.x, at.y,
                              std::move(items), beside});
}

std::vector<Outbound> DesktopPort::Flush() {
  return std::exchange(waiting_, {});
}

std::expected<void, Error> DesktopPort::Queue(Message message) {
  if (const auto room = pending_->Room(1); !room) {
    return room;
  }
  pending_->Add(1);
  waiting_.push_back({std::move(message), nullptr});
  return {};
}

}  // namespace solibre::toolkit::detail
