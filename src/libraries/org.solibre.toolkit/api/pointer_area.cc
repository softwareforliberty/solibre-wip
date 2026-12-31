// `PointerArea`: a box that gives the app the presses, drags and releases on
// it.
#include <solibre/toolkit/pointer_area.h>

#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/events.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

PointerPhase PhaseOf(detail::BoxPointerKind kind) {
  switch (kind) {
    case detail::BoxPointerKind::kPress:
      return PointerPhase::kPress;
    case detail::BoxPointerKind::kDrag:
      return PointerPhase::kDrag;
    case detail::BoxPointerKind::kRelease:
      return PointerPhase::kRelease;
    case detail::BoxPointerKind::kCancel:
      return PointerPhase::kCancel;
  }
  return PointerPhase::kCancel;
}

PointerButton ButtonOf(detail::BoxButton button) {
  switch (button) {
    case detail::BoxButton::kLeft:
      return PointerButton::kLeft;
    case detail::BoxButton::kRight:
      return PointerButton::kRight;
    case detail::BoxButton::kMiddle:
      return PointerButton::kMiddle;
  }
  return PointerButton::kLeft;
}

}  // namespace

PointerArea::PointerArea()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::PointerAreaLook())) {
  NameClass("PointerArea");
}

PointerArea::~PointerArea() { LeaveParent(); }

std::expected<std::reference_wrapper<Widget>, Error> PointerArea::Place(
    std::unique_ptr<Widget> content) {
  detail::NodeState *old_state =
      content_ ? &detail::Parts::Node(*content_).State() : nullptr;
  return ReplaceContent(content_, old_state, std::move(content));
}

void PointerArea::OnPointer(
    std::function<void(const PointerEvent &event)> handler) {
  if (!handler) {
    Node().OnPointer({});
    return;
  }
  Node().OnPointer(
      [handler = std::move(handler)](const detail::PointerInput &input) {
        handler({.phase = PhaseOf(input.kind),
                 .button = ButtonOf(input.button),
                 .x = input.x,
                 .y = input.y,
                 .modifiers = input.modifiers,
                 .time = std::chrono::milliseconds(input.time)});
      });
}

}  // namespace solibre::toolkit
