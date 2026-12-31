// A window's one press on a box that takes the button: what is under way, and
// the `box-pointer` each of its events gives, in 1/256 units from the box in
// the frame shown. It reads no value and keeps none, only where the press is.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_

#include <cstdint>
#include <optional>

#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

class BoxPress {
 public:
  explicit BoxPress(std::uint32_t window) : window_(window) {}

  /// A press on `box`: none while a press holds, or when the box is disabled
  /// or doesn't take the button.
  [[nodiscard]] std::optional<protocol::app::BoxPointer> Press(
      const ResolvedNode &box, const protocol::worker::Pointer &event);

  /// A move with the button held, over `box` as it is shown now, which is
  /// the pressed one.
  [[nodiscard]] std::optional<protocol::app::BoxPointer> Drag(
      const ResolvedNode &box, const protocol::worker::Pointer &event);

  /// A release, which ends the press when it is of the button held.
  [[nodiscard]] std::optional<protocol::app::BoxPointer> Release(
      const ResolvedNode &box, const protocol::worker::Pointer &event);

  /// The pressed box, none while no press holds.
  [[nodiscard]] std::optional<NodeId> Node() const;

 private:
  std::uint32_t window_;
  // The last message of the press that holds.
  std::optional<protocol::app::BoxPointer> held_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_
