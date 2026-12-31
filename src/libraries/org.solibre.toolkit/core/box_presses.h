// Each window's one press on a box that takes presses (canvas-slider R5, R9):
// the worker's `box-pointer` messages are given to the box's events, held by a
// reference that is empty once they are destroyed.
#ifndef SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_
#define SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_

#include <cstdint>
#include <map>
#include <memory>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

class NodeEvents;
class NodeState;

class BoxPresses {
 public:
  /// Gives `pointer` to the events of `node`, the box it names, which is null
  /// when the toolkit has none. An event with no tracked press, or on a box
  /// since disabled, hidden or removed, is dropped.
  void Handle(const NodeState *node,
              const display::protocol::app::BoxPointer &pointer);

 private:
  // Each window's pressed box, by the window's id.
  std::map<std::uint32_t, std::weak_ptr<NodeEvents>> pressed_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_
