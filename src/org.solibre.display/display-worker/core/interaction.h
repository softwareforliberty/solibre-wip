// A window's pointer: what is under it, the hover, the press and its grab,
// read against the frame as it is shown (R21, Scene nodes' hit tests). It
// gives `Effects` for its owner to apply, and never reads the scene trees.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_

#include <optional>
#include <vector>

#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

/// What one event asks of the window's owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct Effects {
  /// Region events for the app, in order.
  std::vector<protocol::app::Region> events;
  /// Whether what is shown changed, so a frame is wanted.
  bool redraw = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Interaction {
 public:
  explicit Interaction(WindowId window) : window_(window) {}

  /// A pointer event of the window over `frame`. A left press on the region
  /// or enabled button that holds the point (the last in tree order, each box
  /// as drawn with its clips) gives `pressed`; the left release after it gives
  /// `released` to the same node and then `clicked` when the pointer is over
  /// it, and nothing when the node is gone or disabled by then. A disabled
  /// button takes a press and sends nothing. Motion, enter and leave move the
  /// hover.
  [[nodiscard]] Effects OnPointer(const protocol::worker::Pointer &event,
                                  const ResolvedFrame &frame);

  /// The region or button under the pointer, if any.
  [[nodiscard]] std::optional<NodeId> Hovered() const { return hovered_; }

 private:
  /// The node that takes a point in device pixels, if any.
  [[nodiscard]] static std::optional<NodeId> Hit(const ResolvedFrame &frame,
                                                 double x, double y);
  Effects Press(const ResolvedFrame &frame, double x, double y);
  Effects Release(const ResolvedFrame &frame, double x, double y);
  Effects Hover(std::optional<NodeId> now);

  WindowId window_;
  std::optional<NodeId> hovered_;
  std::optional<NodeId> pressed_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_
