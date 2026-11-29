#include "app_role.h"

#include <expected>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "protocol/app.h"
#include "protocol/worker.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;
namespace worker = protocol::worker;

std::vector<app::MenuItem> ItemsOf(const std::vector<worker::MenuItem> &items) {
  std::vector<app::MenuItem> given;
  given.reserve(items.size());
  for (const worker::MenuItem &item : items) {
    given.push_back({item.item, item.title, item.enabled, item.shortcut});
  }
  return given;
}

// The desktop's request in the app's message, if it is one.
std::optional<DesktopRequest> RequestOf(const app::FromApp &message) {
  if (const auto *activate = std::get_if<app::Activate>(&message)) {
    return worker::Activate{activate->app};
  }
  if (const auto *quit = std::get_if<app::QuitApp>(&message)) {
    return worker::QuitApp{quit->app};
  }
  if (const auto *settings = std::get_if<app::OpenSettings>(&message)) {
    return worker::OpenSettings{settings->app};
  }
  if (const auto *pick = std::get_if<app::Pick>(&message)) {
    return worker::Pick{pick->app, pick->item};
  }
  if (const auto *raise = std::get_if<app::RaiseWindow>(&message)) {
    return worker::RaiseWindow{raise->window};
  }
  return std::nullopt;
}

// The app's message for one of the core's that only the desktop is sent.
std::optional<app::FromWorker> DesktopMessageOf(
    const worker::FromCore &message) {
  if (const auto *found = std::get_if<worker::FoundApp>(&message)) {
    return app::FoundApp{found->app,  found->count,  found->id,
                         found->name, found->bundle, found->icon};
  }
  if (const auto *state = std::get_if<worker::AppState>(&message)) {
    return app::AppState{state->app, static_cast<app::RunState>(state->state),
                         state->windows};
  }
  if (const auto *focused = std::get_if<worker::FocusedApp>(&message)) {
    return app::FocusedApp{focused->app, focused->settings};
  }
  if (const auto *menu = std::get_if<worker::FocusedMenu>(&message)) {
    return app::FocusedMenu{menu->menu, menu->title, ItemsOf(menu->items)};
  }
  if (std::holds_alternative<worker::FocusedMenusEnd>(message)) {
    return app::FocusedMenusEnd{};
  }
  if (std::holds_alternative<worker::Dismiss>(message)) {
    return app::Dismiss{};
  }
  return std::nullopt;
}

// The app's message for one of the core's that any app is sent.
std::optional<app::FromWorker> AppMessageOf(const worker::FromCore &message) {
  if (std::holds_alternative<worker::Quit>(message)) {
    return app::Quit{};
  }
  if (std::holds_alternative<worker::Reopen>(message)) {
    return app::Reopen{};
  }
  if (std::holds_alternative<worker::Settings>(message)) {
    return app::Settings{};
  }
  if (const auto *picked = std::get_if<worker::Picked>(&message)) {
    return app::Picked{picked->item};
  }
  return std::nullopt;
}

}  // namespace

std::expected<std::optional<DesktopRequest>, std::string> AppRole::ToCore(
    const app::FromApp &message) const {
  std::optional<DesktopRequest> request = RequestOf(message);
  if (request && !desktop_) {
    return std::unexpected(
        "a request of the desktop, from an app that is not the desktop");
  }
  return request;
}

std::expected<std::optional<app::FromWorker>, std::string> AppRole::ToApp(
    const worker::FromCore &message) const {
  if (auto given = AppMessageOf(message)) {
    return given;
  }
  std::optional<app::FromWorker> desktop = DesktopMessageOf(message);
  if (desktop && !desktop_) {
    return std::unexpected(
        "a message of the desktop's, for an app that is not the desktop");
  }
  return desktop;
}

}  // namespace solibre::display
