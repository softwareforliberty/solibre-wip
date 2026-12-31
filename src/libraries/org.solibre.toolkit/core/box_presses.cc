// The presses `BoxPresses` tracks (canvas-slider R9).
#include "box_presses.h"

#include <memory>

#include "events.h"
#include "node_state.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {

namespace app = display::protocol::app;

namespace {

// The events that hear a press on `node`, or null when it takes none: there is
// no node, or the app has since disabled or hidden it.
std::shared_ptr<NodeEvents> Hearing(const NodeState *node) {
  if (node == nullptr || node->Events() == nullptr ||
      !node->EnabledInWindow() || node->InHiddenBox()) {
    return nullptr;
  }
  return node->Events()->Weak().lock();
}

}  // namespace

void BoxPresses::Handle(const NodeState *node,
                        const display::protocol::app::BoxPointer &pointer) {
  const std::shared_ptr<NodeEvents> events = Hearing(node);
  if (pointer.kind == app::BoxPointerKind::kPress) {
    if (events != nullptr) {
      pressed_.insert_or_assign(pointer.window, events);
      events->Pointer(pointer);
    }
    return;
  }
  const auto press = pressed_.find(pointer.window);
  // A box the toolkit made anew may have the pressed one's id, so the press
  // is the box's only while its events are the same.
  if (press == pressed_.end() || events == nullptr ||
      press->second.lock() != events) {
    return;
  }
  if (pointer.kind != app::BoxPointerKind::kDrag) {
    pressed_.erase(press);
  }
  events->Pointer(pointer);
}

}  // namespace solibre::toolkit::detail
