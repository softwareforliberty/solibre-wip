#include <solibre/toolkit/desktop.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/desktop_events.h"
#include "core/desktop_port.h"
#include "core/window_model.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit {
namespace {

// The bar's and the dock's windows are not titled by the desktop's own
// calls: these names are what the worker records and assistive tools read
// until the desktop sets another.
constexpr const char *kBarTitle = "Menu Bar";
constexpr const char *kDockTitle = "Dock";
constexpr const char *kMenuTitle = "Menu";

// A desktop window's spec: no minimum size of its own, which the worker
// ignores for the desktop's kinds, and not resizable.
detail::WindowSpec SpecOf(const char *title, detail::WindowKind kind, Point at,
                          Size size) {
  constexpr Size kNoMinimum{.width = 64, .height = 64};
  detail::WindowSpec spec{
      .title = title, .size = size, .minimum = kNoMinimum, .resizable = false};
  spec.kind = kind;
  spec.at = at;
  return spec;
}

// The spec of a menu window below `anchor`, a widget of the bar's window.
std::expected<detail::WindowSpec, Error> MenuSpecFor(const Widget &anchor) {
  const detail::WindowModel *home = detail::CoreAccess::WindowOf(anchor);
  // The bar's root is no widget the app holds, so node 0 is no anchor either.
  const std::uint32_t node = detail::CoreAccess::NodeId(anchor);
  if (home == nullptr || home->Kind() != detail::WindowKind::kBar ||
      node == 0) {
    return std::unexpected(Error::kAnchorNotInBar);
  }
  detail::WindowSpec spec =
      SpecOf(kMenuTitle, detail::WindowKind::kMenu, Point{.x = 0, .y = 0},
             Size{.width = 0, .height = 0});
  spec.anchor = static_cast<int>(node);
  return spec;
}

// Makes the item of each submenu's place a submenu item of `spec`, and adds
// the submenu's list, whose items are numbered after the menu's own. None of
// them when a place is past the items, a separator's or given twice, or a
// submenu has no item.
std::expected<std::vector<detail::SubmenuPlace>, Error> AddSubmenus(
    detail::WindowSpec &spec, const std::vector<MenuWindowSubmenu> &submenus) {
  auto next = static_cast<std::uint32_t>(spec.items.size()) + 1;
  std::vector<detail::SubmenuPlace> places;
  for (const MenuWindowSubmenu &submenu : submenus) {
    std::vector<detail::SubmenuEntry> entries;
    entries.reserve(submenu.items.size());
    for (const MenuWindowItem &item : submenu.items) {
      entries.push_back({.title = item.title,
                         .enabled = item.enabled,
                         .shortcut = item.shortcut});
    }
    const auto place = detail::AddSubmenu(spec, submenu.at, entries, next);
    if (!place) {
      return std::unexpected(place.error());
    }
    places.push_back(*place);
  }
  return places;
}

// What takes the answers of a menu window that are a submenu's items: it runs
// `pick` with the submenu's place and the item's, closes `window` and says it
// took the answer; any other answer is left to the menu. A submenu's answer
// that comes after `window` closed, however it closed, is taken and reaches
// no one: the window may be gone by then.
std::function<bool(std::uint32_t)> SubmenuPicks(
    std::vector<detail::SubmenuPlace> places,
    std::function<void(std::size_t, std::size_t)> pick, Window &window) {
  const auto open = std::make_shared<bool>(true);
  const std::weak_ptr<bool> watching = open;
  detail::CoreAccess::NodeOf(window).OnClosing(watching, [watching] {
    if (const auto held = watching.lock()) {
      *held = false;
    }
  });
  return [places = std::move(places), pick = std::move(pick), open,
          &window](std::uint32_t item) {
    const auto found =
        std::ranges::find_if(places, [item](const detail::SubmenuPlace &place) {
          return item >= place.first && item - place.first < place.count;
        });
    if (found == places.end()) {
      return false;
    }
    if (!*open) {
      return true;
    }
    pick(found->at, item - found->first);
    window.Close();
    return true;
  };
}

}  // namespace

Desktop::Desktop(Application &application)
    : application_(&application),
      events_(detail::CoreAccess::Events(application)),
      requests_(detail::CoreAccess::Requests(application)) {}

Desktop::~Desktop() {
  if (events_ != nullptr) {
    events_->Clear();
  }
}

void Desktop::OnFoundApp(std::function<void(const FoundAppInfo &)> handler) {
  if (events_ != nullptr) {
    events_->OnFoundApp(std::move(handler));
  }
}

void Desktop::OnAppState(std::function<void(const AppStateInfo &)> handler) {
  if (events_ != nullptr) {
    events_->OnAppState(std::move(handler));
  }
}

void Desktop::OnFocusedApp(
    std::function<void(const FocusedAppInfo &)> handler) {
  if (events_ != nullptr) {
    events_->OnFocusedApp(std::move(handler));
  }
}

void Desktop::OnDismiss(std::function<void()> handler) {
  if (events_ != nullptr) {
    events_->OnDismiss(std::move(handler));
  }
}

std::expected<void, Error> Desktop::Activate(std::size_t app) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  return requests_->Activate(app);
}

std::expected<void, Error> Desktop::QuitApp(std::size_t app) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  return requests_->QuitApp(app);
}

std::expected<void, Error> Desktop::OpenSettings(std::size_t app) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  return requests_->OpenSettings(app);
}

std::expected<void, Error> Desktop::ShowAbout(std::size_t app) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  return requests_->OpenAbout(app);
}

std::expected<void, Error> Desktop::Pick(std::size_t app, std::uint32_t item) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  return requests_->Pick(app, item);
}

std::expected<void, Error> Desktop::RaiseWindow(const Window &window) {
  if (const auto ready = Ready(); !ready) {
    return ready;
  }
  if (detail::CoreAccess::KindOf(window) != detail::WindowKind::kNormal) {
    return std::unexpected(Error::kOutOfRange);
  }
  return requests_->RaiseWindow(detail::CoreAccess::WindowId(window));
}

std::expected<std::reference_wrapper<Window>, Error> Desktop::CreateWindow(
    DesktopWindowKind kind, Point at, Size size) {
  if (const auto ready = Ready(); !ready) {
    return std::unexpected(ready.error());
  }
  const bool bar = kind == DesktopWindowKind::kBar;
  return detail::CoreAccess::MakeWindow(
      *application_,
      SpecOf(bar ? kBarTitle : kDockTitle,
             bar ? detail::WindowKind::kBar : detail::WindowKind::kDock, at,
             size));
}

std::expected<std::reference_wrapper<Window>, Error> Desktop::CreateMenuWindow(
    const Widget &anchor, PopUpMenuCore &menu) {
  return CreateMenuWindow(anchor, menu, {}, {});
}

std::expected<std::reference_wrapper<Window>, Error> Desktop::CreateMenuWindow(
    const Widget &anchor, PopUpMenuCore &menu,
    const std::vector<MenuWindowSubmenu> &submenus,
    std::function<void(std::size_t, std::size_t)> on_submenu_pick) {
  if (const auto ready = Ready(); !ready) {
    return std::unexpected(ready.error());
  }
  auto spec = MenuSpecFor(anchor);
  if (!spec) {
    return std::unexpected(spec.error());
  }
  if (const auto filled = menu.Fill(*spec); !filled) {
    return std::unexpected(filled.error());
  }
  auto places = AddSubmenus(*spec, submenus);
  if (!places) {
    return std::unexpected(places.error());
  }
  if (!submenus.empty()) {
    spec->submenu_window = detail::CoreAccess::NewWindowId(*application_);
    if (!spec->submenu_window) {
      return std::unexpected(Error::kNotConnected);
    }
  }
  auto made = detail::CoreAccess::MakeWindow(*application_, *std::move(spec));
  if (made) {
    Window &window = made->get();
    menu.Listen(
        detail::CoreAccess::WindowId(window),
        SubmenuPicks(*std::move(places), std::move(on_submenu_pick), window));
  }
  return made;
}

std::expected<void, Error> Desktop::Ready() const {
  if (requests_ == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  if (!detail::CoreAccess::IsDesktop(*application_)) {
    return std::unexpected(Error::kNotDesktop);
  }
  return {};
}

}  // namespace solibre::toolkit
