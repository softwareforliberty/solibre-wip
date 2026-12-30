#include "app_role.h"

#include <expected>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "menu_item_copy.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/kept_messages.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;
namespace worker = protocol::worker;

std::vector<app::MenuItem> ItemsOf(const std::vector<worker::MenuItem> &items) {
  std::vector<app::MenuItem> given;
  given.reserve(items.size());
  for (const worker::MenuItem &item : items) {
    given.push_back(MenuItemAs<app::MenuItem>(item, item.submenu));
  }
  return given;
}

worker::ThemeVariant VariantOf(app::ThemeVariant variant) {
  return variant == app::ThemeVariant::kDark ? worker::ThemeVariant::kDark
                                             : worker::ThemeVariant::kLight;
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
    return worker::Pick{.app = pick->app, .item = pick->item};
  }
  if (const auto *raise = std::get_if<app::RaiseWindow>(&message)) {
    return worker::RaiseWindow{raise->window};
  }
  if (const auto *open = std::get_if<app::OpenDocument>(&message)) {
    return worker::OpenDocument{open->path};
  }
  if (const auto *variant = std::get_if<app::SetVariant>(&message)) {
    return worker::SetVariant{VariantOf(variant->variant)};
  }
  if (const auto *about = std::get_if<app::OpenAbout>(&message)) {
    return worker::OpenAbout{about->app};
  }
  return std::nullopt;
}

// Whether any app may make the request, not the desktop alone.
bool OfAnyApp(const DesktopRequest &request) {
  return std::holds_alternative<worker::RaiseWindow>(request) ||
         std::holds_alternative<worker::OpenDocument>(request) ||
         std::holds_alternative<worker::SetVariant>(request);
}

// The app's message for one of the core's that only the desktop is sent.
std::optional<app::FromWorker> DesktopMessageOf(
    const worker::FromCore &message) {
  if (const auto *found = std::get_if<worker::FoundApp>(&message)) {
    return app::FoundApp{.app = found->app,
                         .count = found->count,
                         .id = found->id,
                         .name = found->name,
                         .bundle = found->bundle,
                         .icon = found->icon};
  }
  if (const auto *state = std::get_if<worker::AppState>(&message)) {
    return app::AppState{.app = state->app,
                         .state = static_cast<app::RunState>(state->state),
                         .windows = state->windows};
  }
  if (const auto *focused = std::get_if<worker::FocusedApp>(&message)) {
    return app::FocusedApp{.app = focused->app, .settings = focused->settings};
  }
  if (const auto *menu = std::get_if<worker::FocusedMenu>(&message)) {
    return app::FocusedMenu{
        .menu = menu->menu, .title = menu->title, .count = menu->count};
  }
  if (const auto *batch = std::get_if<worker::FocusedMenuItems>(&message)) {
    return app::FocusedMenuItems{.target = batch->target,
                                 .list = batch->list,
                                 .count = batch->count,
                                 .items = ItemsOf(batch->items)};
  }
  if (const auto *end = std::get_if<worker::FocusedMenuItemsEnd>(&message)) {
    return app::FocusedMenuItemsEnd{.target = end->target, .list = end->list};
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
  if (std::holds_alternative<worker::About>(message)) {
    return app::About{};
  }
  return std::nullopt;
}

}  // namespace

std::expected<std::optional<DesktopRequest>, std::string> AppRole::ToCore(
    const app::FromApp &message) const {
  std::optional<DesktopRequest> request = RequestOf(message);
  if (const auto *open = std::get_if<app::OpenDocument>(&message)) {
    if (desktop_) {
      return std::unexpected("an open-document from the desktop");
    }
    if (!scene::IsOpenablePath(open->path)) {
      return std::unexpected(
          "an open-document of a path that is not absolute or is over 4095 "
          "bytes");
    }
  }
  if (std::holds_alternative<app::SetVariant>(message) && !theme_right_) {
    return std::unexpected("a set-variant from an app without the theme right");
  }
  if (request && !desktop_ && !OfAnyApp(*request)) {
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
  if (const auto *variant = std::get_if<worker::Variant>(&message)) {
    if (!theme_right_) {
      return std::nullopt;
    }
    return app::Variant{variant->variant == worker::ThemeVariant::kDark
                            ? app::ThemeVariant::kDark
                            : app::ThemeVariant::kLight};
  }
  std::optional<app::FromWorker> desktop = DesktopMessageOf(message);
  if (desktop && !desktop_) {
    return std::unexpected(
        "a message of the desktop's, for an app that is not the desktop");
  }
  return desktop;
}

}  // namespace solibre::display
