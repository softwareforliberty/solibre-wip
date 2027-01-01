// A window's one press on a box that takes the button: what is under way, and
// the `box-pointer` each of its events gives, in 1/256 units from the box in
// the frame shown, or, for a divider, which its own drag moves, from where it
// was at the press. It reads no value and keeps none, only where the press is.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_

#include <cstdint>
#include <optional>

#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

/// The press a window holds on a box, from its button down to its button up.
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

  /// Ends the press without a release (R9): the `cancel` at the last place
  /// given, none while no press holds.
  [[nodiscard]] std::optional<protocol::app::BoxPointer> End();

  /// The pressed box, none while no press holds.
  [[nodiscard]] std::optional<NodeId> Node() const;

  /// The last message of the press that holds, none while none does.
  [[nodiscard]] const std::optional<protocol::app::BoxPointer> &Held() const {
    return held_;
  }

  /// Whether a box whose `pointer-buttons` is `buttons` takes the button.
  [[nodiscard]] static bool Takes(std::uint8_t buttons,
                                  protocol::app::BoxButton button);

 private:
  std::uint32_t window_;
  // The last message of the press that holds.
  std::optional<protocol::app::BoxPointer> held_;
  // Where a pressed divider's top left was at the press, in units; none for a
  // box, whose places are from where it is shown now.
  std::optional<PointF> divider_was_at_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_PRESS_H_
