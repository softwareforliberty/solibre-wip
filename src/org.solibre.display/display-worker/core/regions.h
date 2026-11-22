// R29: the core's pointer events as region events for the app. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_REGIONS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_REGIONS_H_

#include <optional>
#include <vector>

#include "layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {

class RegionTracker {
 public:
  /// The region events a pointer event of `window` gives, over the window's
  /// committed `tree` laid out as `layout`. A left press over a region (the
  /// last in tree order that holds the point) gives `pressed`; the left
  /// release after it gives `released` to the same region and then `clicked`
  /// when the pointer is over it. Anything else gives none.
  [[nodiscard]] std::vector<protocol::app::Region> OnPointer(
      WindowId window, const Tree &tree, const Layout &layout,
      const protocol::worker::Pointer &event);

  /// The window is gone: a press on one of its regions ends.
  void Forget(WindowId window);

 private:
  struct Press {
    WindowId window = 0;
    NodeId region = 0;
  };

  std::optional<Press> press_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_REGIONS_H_
