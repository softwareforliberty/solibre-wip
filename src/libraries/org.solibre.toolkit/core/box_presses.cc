// The presses `BoxPresses` tracks (canvas-slider R9).
#include "box_presses.h"

#include <algorithm>
#include <cstdint>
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
  if (pointer.kind == app::BoxPointerKind::kPress) {
    Begin(node, pointer);
    return;
  }
  const std::shared_ptr<NodeEvents> events = Hearing(node);
  const auto press = pressed_.find(pointer.window);
  // The worker has ended its press, so one whose end can't be heard is lost.
  if (events == nullptr && pointer.kind != app::BoxPointerKind::kDrag) {
    Lose(pointer.window, pointer.node);
  }
  // A box the toolkit made anew may have the pressed one's id, so the press
  // is the box's only while its events are the same.
  if (press == pressed_.end() || press->second.lost || events == nullptr ||
      press->second.events.lock() != events) {
    return;
  }
  if (pointer.kind != app::BoxPointerKind::kDrag) {
    pressed_.erase(press);
  } else {
    press->second.last = pointer;
  }
  events->Pointer(pointer);
}

void BoxPresses::Begin(const NodeState *node, const app::BoxPointer &pointer) {
  // Weak, as the earlier press's cancel may destroy the box.
  const std::weak_ptr<NodeEvents> heard = Hearing(node);
  if (const auto earlier = pressed_.find(pointer.window);
      earlier != pressed_.end()) {
    End(earlier);
  }
  if (const std::shared_ptr<NodeEvents> events = heard.lock()) {
    pressed_.insert_or_assign(
        pointer.window,
        Press{.node = pointer.node, .events = events, .last = pointer});
    events->Pointer(pointer);
  }
}

void BoxPresses::Lose(std::uint32_t window, std::uint32_t node) {
  const auto press = pressed_.find(window);
  if (press != pressed_.end() && press->second.node == node) {
    press->second.lost = true;
  }
}

void BoxPresses::EndLost(const Find &find) {
  const auto lost = [&find](const auto &entry) {
    const auto &[window, press] = entry;
    // A destroyed box's press is dropped too, so none outlives its window.
    return press.lost || press.events.expired() ||
           Hearing(find(window, press.node)) != press.events.lock();
  };
  // Looked for anew each time: a cancel's handler may lose another press.
  for (auto press = std::ranges::find_if(pressed_, lost);
       press != pressed_.end(); press = std::ranges::find_if(pressed_, lost)) {
    End(press);
  }
}

void BoxPresses::EndAll() {
  while (!pressed_.empty()) {
    End(pressed_.begin());
  }
}

void BoxPresses::End(Presses::iterator press) {
  // Taken out first, as the handler may destroy the box or its window.
  const auto ended = pressed_.extract(press);
  Press &was = ended.mapped();
  if (const std::shared_ptr<NodeEvents> events = was.events.lock()) {
    was.last.kind = app::BoxPointerKind::kCancel;
    events->Pointer(was.last);
  }
}

}  // namespace solibre::toolkit::detail
