// Which flip control each message of one read is the last waiting input of, so
// that the control's handler runs once, after it
// (controls-state-in-app-part-1 R9).
#ifndef SOLIBRE_TOOLKIT_CORE_FLIP_INPUTS_H_
#define SOLIBRE_TOOLKIT_CORE_FLIP_INPUTS_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

class NodeEvents;
class NodeState;

/// The flip controls of one read's clicks and arrow keys.
class FlipInputs {
 public:
  /// The node a window's node id names now, or null.
  using Find = std::function<const NodeState *(std::uint32_t window,
                                               std::uint32_t node)>;

  /// Takes the waiting `messages` of one read, before any is handled. A click
  /// on a switch or a checkbox is that control's input; a click on a radio
  /// option, and an arrow key pressed while one has the focus, are its
  /// group's. An input its control ignores counts too.
  FlipInputs(const std::vector<display::protocol::app::FromWorker> &messages,
             const Find &find);

  /// The control whose last waiting input is message `index`, or null when
  /// that message is none's or its control has been destroyed since.
  [[nodiscard]] std::shared_ptr<NodeEvents> SettledBy(std::size_t index) const;

 private:
  // For each message, the control it is the last input of, if any.
  std::vector<std::weak_ptr<NodeEvents>> settled_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_FLIP_INPUTS_H_
