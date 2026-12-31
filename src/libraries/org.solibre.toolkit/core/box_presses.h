// Each window's one press on a box that takes presses (canvas-slider R5, R9):
// the worker's `box-pointer` messages are given to the box's events, held by a
// reference that is empty once they are destroyed.
#ifndef SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_
#define SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

class NodeEvents;
class NodeState;

/// Each window's press on a box, as the app's side of it knows it.
class BoxPresses {
 public:
  /// The box a window's node id names now, or null when the toolkit has none
  /// or the window is closing.
  using Find = std::function<const NodeState *(std::uint32_t window,
                                               std::uint32_t node)>;

  /// Gives `pointer` to the events of `node`, the box it names, which is null
  /// when the toolkit has none. An event with no tracked press, on a lost one,
  /// or on a box since disabled, hidden or removed, is dropped. A new press
  /// first ends the window's earlier one.
  void Handle(const NodeState *node,
              const display::protocol::app::BoxPointer &pointer);
  /// Marks `window`'s press lost when it is on `node`, which left the window.
  /// It runs no handler.
  void Lose(std::uint32_t window, std::uint32_t node);
  /// Ends with a cancel each press that is marked lost, or whose box `find`
  /// no longer gives as one that hears it, until none is (canvas-slider R9).
  /// A destroyed box hears nothing.
  void EndLost(const Find &find);
  /// Ends every press the same way, as when the worker is replaced.
  void EndAll();

 private:
  struct Press {
    std::uint32_t node = 0;
    std::weak_ptr<NodeEvents> events;
    // The last message given, so that a cancel says where the press was.
    display::protocol::app::BoxPointer last;
    bool lost = false;
  };

  using Presses = std::map<std::uint32_t, Press>;

  // Ends the window's earlier press, then tracks one on `node` if it hears it.
  void Begin(const NodeState *node,
             const display::protocol::app::BoxPointer &pointer);
  // Takes `press` out, then gives its box, if it lives, a cancel.
  void End(Presses::iterator press);

  // Each window's pressed box, by the window's id.
  Presses pressed_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_BOX_PRESSES_H_
