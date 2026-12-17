#include <solibre/toolkit/desktop.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <utility>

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
  constexpr Size kNoMinimum{64, 64};
  detail::WindowSpec spec{title, size, kNoMinimum, false};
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
      SpecOf(kMenuTitle, detail::WindowKind::kMenu, Point{0, 0}, Size{0, 0});
  spec.anchor = static_cast<int>(node);
  return spec;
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
    const Widget &anchor) {
  return MenuWindow(anchor, nullptr);
}

std::expected<std::reference_wrapper<Window>, Error> Desktop::CreateMenuWindow(
    const Widget &anchor, PopUpMenuCore &menu) {
  return MenuWindow(anchor, &menu);
}

std::expected<std::reference_wrapper<Window>, Error> Desktop::MenuWindow(
    const Widget &anchor, PopUpMenuCore *menu) {
  if (const auto ready = Ready(); !ready) {
    return std::unexpected(ready.error());
  }
  auto spec = MenuSpecFor(anchor);
  if (!spec) {
    return std::unexpected(spec.error());
  }
  if (menu != nullptr) {
    if (const auto filled = menu->Fill(*spec); !filled) {
      return std::unexpected(filled.error());
    }
  }
  auto made = detail::CoreAccess::MakeWindow(*application_, *std::move(spec));
  if (made && menu != nullptr) {
    menu->Listen(detail::CoreAccess::WindowId(made->get()));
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
