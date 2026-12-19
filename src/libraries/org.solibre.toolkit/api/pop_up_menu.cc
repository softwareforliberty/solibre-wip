// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/pop_up_menu.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/desktop_port.h"
#include "core/node_state.h"
#include "core/pop_up_answers.h"
#include "core/pop_up_items.h"
#include "core/window_model.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit {

// What the menu holds, shared with the answer that waits for the worker, which
// may outlive the menu.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct PopUpMenuCore::State {
  detail::PopUpItems items;
  std::function<void(std::optional<std::size_t>)> handler;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

PopUpMenuCore::PopUpMenuCore(Application &application)
    : application_(&application), state_(std::make_shared<State>()) {}

PopUpMenuCore::~PopUpMenuCore() = default;

std::expected<void, Error> PopUpMenuCore::AddItem(std::string title,
                                                  std::string shortcut) {
  return state_->items.AddItem(std::move(title), std::move(shortcut));
}

std::expected<void, Error> PopUpMenuCore::AddSeparator() {
  return state_->items.AddSeparator();
}

std::expected<void, Error> PopUpMenuCore::SetEnabled(std::size_t index,
                                                     bool enabled) {
  return state_->items.SetEnabled(index, enabled);
}

std::size_t PopUpMenuCore::Size() const { return state_->items.Size(); }

void PopUpMenuCore::OnPicked(
    std::function<void(std::optional<std::size_t>)> handler) {
  state_->handler = std::move(handler);
}

namespace {

// Whether the widget, or a box it is in, is hidden (R70): it has no box to
// anchor a menu at, which the worker answers by ending the app.
bool InAHiddenBox(const Widget &widget) {
  for (const detail::NodeState *node = &detail::CoreAccess::StateOf(widget);
       node != nullptr; node = node->Parent()) {
    if (node->Props().hidden) {
      return true;
    }
  }
  return false;
}

}  // namespace

std::expected<void, Error> PopUpMenuCore::Show(const Widget &anchor) {
  const detail::WindowModel *home = detail::CoreAccess::WindowOf(anchor);
  if (home == nullptr || home->Kind() != detail::WindowKind::kNormal ||
      !home->Created() || InAHiddenBox(anchor) ||
      detail::CoreAccess::IsClosing(*application_, home->Id())) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Open(home->Id(), static_cast<int>(detail::CoreAccess::NodeId(anchor)),
              Point{0, 0});
}

std::expected<void, Error> PopUpMenuCore::Show(Window &window, Point at) {
  if (!detail::CoreAccess::OwnsShownNormalWindow(*application_, window) ||
      detail::CoreAccess::IsClosing(*application_,
                                    detail::CoreAccess::WindowId(window))) {
    return std::unexpected(Error::kOutOfRange);
  }
  const auto size = detail::CoreAccess::NodeOf(window).Model().CurrentSize();
  if (at.x < 0 || at.y < 0 || at.x >= size.width || at.y >= size.height) {
    return std::unexpected(Error::kOutOfRange);
  }
  return Open(detail::CoreAccess::WindowId(window), -1, at);
}

std::expected<void, Error> PopUpMenuCore::Open(std::uint32_t owner, int anchor,
                                               Point at) {
  if (detail::CoreAccess::IsDesktop(*application_)) {
    // The desktop's menus are windows of its own: `Desktop::CreateMenuWindow`.
    return std::unexpected(Error::kOutOfRange);
  }
  auto wire = state_->items.Wire();
  if (!wire) {
    return std::unexpected(wire.error());
  }
  detail::DesktopPort *const requests =
      detail::CoreAccess::Requests(*application_);
  const auto id = detail::CoreAccess::NewWindowId(*application_);
  if (requests == nullptr || !id) {
    return std::unexpected(Error::kNotConnected);
  }
  if (const auto queued =
          requests->OpenPopUp(*id, owner, anchor, at, *std::move(wire));
      !queued) {
    return queued;
  }
  Listen(*id);
  return {};
}

std::expected<void, Error> PopUpMenuCore::Fill(detail::WindowSpec &spec) const {
  auto wire = state_->items.Wire();
  if (!wire) {
    return std::unexpected(wire.error());
  }
  spec.items = *std::move(wire);
  return {};
}

void PopUpMenuCore::Listen(std::uint32_t id) {
  detail::PopUpAnswers *const answers =
      detail::CoreAccess::PopUps(*application_);
  if (answers == nullptr) {
    return;
  }
  answers->Wait(id, [held = std::weak_ptr<State>(state_)](std::uint32_t item) {
    const auto state = held.lock();
    if (!state) {
      return;
    }
    const auto handler = state->handler;
    if (handler) {
      handler(state->items.IndexOf(item));
    }
  });
}

}  // namespace solibre::toolkit
