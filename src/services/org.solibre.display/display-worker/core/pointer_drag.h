// A window's one tracked drag (image-editor R2): a left or right press on a
// tracked region starts it, the motions and the release go to it wherever the
// pointer is, and it gives the `pointer` messages for the app. Any other
// press, a middle press and motion with no drag give nothing. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POINTER_DRAG_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POINTER_DRAG_H_

#include <optional>

#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

class PointerDrag {
 public:
  explicit PointerDrag(WindowId window) : window_(window) {}

  /// A press of `button` on the tracked region `region`, `x` and `y` units
  /// from its top left. A left or right press with no drag begins one and
  /// gives its `press`.
  [[nodiscard]] std::optional<protocol::app::Pointer> Press(
      NodeId region, protocol::worker::Button button, double x, double y,
      bool shift);

  /// A motion to `x` and `y` units from the region's top left, which gives a
  /// `motion` while a drag holds.
  [[nodiscard]] std::optional<protocol::app::Pointer> Motion(double x, double y,
                                                             bool shift) const;

  /// The release of `button`, which ends the drag when it is the drag's button
  /// and gives its `release`.
  [[nodiscard]] std::optional<protocol::app::Pointer> Release(
      protocol::worker::Button button, double x, double y, bool shift);

  /// The region the drag holds, if there is one.
  [[nodiscard]] std::optional<NodeId> Region() const { return region_; }

  /// Ends the drag with nothing sent, as when the region is gone.
  void Cancel() { region_.reset(); }

 private:
  [[nodiscard]] protocol::app::Pointer Make(NodeId region,
                                            protocol::app::PointerKind kind,
                                            double x, double y,
                                            bool shift) const;

  WindowId window_;
  std::optional<NodeId> region_;
  protocol::app::PointerButton button_ = protocol::app::PointerButton::kLeft;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_POINTER_DRAG_H_
