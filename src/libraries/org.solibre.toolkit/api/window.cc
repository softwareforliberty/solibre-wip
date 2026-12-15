#include <solibre/toolkit/window.h>
// jscpd:ignore-start (each file names the headers it uses)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
// jscpd:ignore-end
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "core/window_model.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit {

Window::Window(std::unique_ptr<detail::WindowNode> node)
    : node_(std::move(node)) {}

Window::~Window() = default;

std::expected<std::reference_wrapper<Widget>, Error> Window::Place(
    std::unique_ptr<Widget> content) {
  if (const auto fills = detail::edit::FillParent(content->Node().State());
      !fills) {
    return std::unexpected(fills.error());
  }
  detail::NodeState *old_state =
      node_->Content() ? &node_->Content()->Node().State() : nullptr;
  if (const auto replaced = detail::edit::ReplaceChild(
          node_->Model().Root(), old_state, content->Node().State());
      !replaced) {
    return std::unexpected(replaced.error());
  }
  node_->Content() = std::move(content);
  return std::ref(*node_->Content());
}

std::uint32_t detail::CoreAccess::WindowId(const Window &window) {
  return window.node_->Model().Id();
}

detail::WindowNode &detail::CoreAccess::NodeOf(Window &window) {
  return *window.node_;
}

detail::WindowKind detail::CoreAccess::KindOf(const Window &window) {
  return window.node_->Model().Kind();
}

std::expected<void, Error> Window::SetTitle(std::string title) {
  return node_->Model().SetTitle(std::move(title));
}

std::expected<void, Error> Window::Raise() {
  if (node_->Model().Kind() != detail::WindowKind::kNormal) {
    return std::unexpected(Error::kOutOfRange);
  }
  return node_->Requests().RaiseWindow(node_->Model().Id());
}

void Window::ClearFocus() { node_->Model().RequestClearFocus(); }

void Window::Close() { node_->RequestClose(); }

void Window::OnClose(std::function<bool()> handler) {
  node_->OnClose(std::move(handler));
}

void Window::OnResized(std::function<void(Size)> handler) {
  node_->OnResized(std::move(handler));
}

void Window::OnKey(std::function<void(const Key &)> handler) {
  node_->OnKey(std::move(handler));
}

void Window::OnFocused(std::function<void(bool)> handler) {
  node_->OnFocused(std::move(handler));
}

}  // namespace solibre::toolkit
