#include <solibre/toolkit/container.h>

#include <algorithm>
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/node_state.h"
#include "core/widget_node.h"
// jscpd:ignore-end

namespace solibre::toolkit {

Container::Container(std::unique_ptr<detail::WidgetNode> node)
    : Widget(std::move(node)) {}

Container::~Container() {
  LeaveParent();
  Clear();
}

std::expected<void, Error> Container::SetGap(const Metric &gap) {
  return detail::edit::SetGap(Node().State(), gap);
}

std::expected<void, Error> Container::SetPadding(const Metric &all) {
  return detail::edit::SetPadding(Node().State(), all, all, all, all);
}

std::expected<void, Error> Container::SetPadding(const Metric &top,
                                                 const Metric &right,
                                                 const Metric &bottom,
                                                 const Metric &left) {
  return detail::edit::SetPadding(Node().State(), top, right, bottom, left);
}

std::expected<void, Error> Container::SetJustify(Justify justify) {
  return detail::edit::SetJustify(Node().State(), justify);
}

std::expected<void, Error> Container::SetAlign(Align align) {
  return detail::edit::SetAlign(Node().State(), align);
}

std::expected<void, Error> Container::SetFill(const std::string &colour) {
  return detail::edit::SetFill(Node().State(), colour);
}

std::expected<void, Error> Container::SetBorder(const std::string &colour,
                                                int width) {
  return detail::edit::SetBorder(Node().State(), colour, width);
}

std::expected<void, Error> Container::SetRadius(const Metric &radius) {
  return detail::edit::SetRadius(Node().State(), radius);
}

std::expected<void, Error> Container::SetCorners(const Corners &corners) {
  return detail::edit::SetCorners(Node().State(), corners);
}

std::expected<void, Error> Container::SetBorderEdges(const Edges &edges) {
  return detail::edit::SetBorderEdges(Node().State(), edges);
}

std::expected<void, Error> Container::SetClip(bool clip) {
  return detail::edit::SetClip(Node().State(), clip);
}

std::expected<std::reference_wrapper<Widget>, Error> Container::Place(
    std::unique_ptr<Widget> child, const Widget *before) {
  detail::Placement placement;
  if (before != nullptr) {
    placement.before = &before->Node().State();
  }
  if (const auto adopted =
          Node().State().Adopt(child->Node().State(), placement);
      !adopted) {
    return std::unexpected(adopted.error());
  }
  children_.push_back(std::move(child));
  return std::ref(*children_.back());
}

std::unique_ptr<Widget> Container::Take(Widget &child) {
  const auto found = std::ranges::find_if(
      children_, [&child](const auto &owned) { return owned.get() == &child; });
  if (found == children_.end()) {
    return nullptr;
  }
  Node().State().Release(child.Node().State());
  std::unique_ptr<Widget> taken = std::move(*found);
  children_.erase(found);
  return taken;
}

void Container::Clear() {
  // Last first, so that no child is found among those that are left.
  while (!children_.empty()) {
    Node().State().Release(children_.back()->Node().State());
    children_.pop_back();
  }
}

}  // namespace solibre::toolkit
