// A pointer area: a region that reports the drags in it (image-editor R2, R8).
#ifndef SOLIBRE_TOOLKIT_POINTER_AREA_H_
#define SOLIBRE_TOOLKIT_POINTER_AREA_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <functional>
#include <memory>

#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A widget with no children and no look of its own, which an app places over
/// what it shows, sized and placed as any widget. A left or right press in it
/// starts a drag: the pointer's presses, motions wherever the pointer goes,
/// and release come to `OnPointer`.
class SOLIBRE_TOOLKIT_EXPORT PointerArea final : public Widget {
 public:
  /// A pointer area with no handler.
  PointerArea();
  PointerArea(const PointerArea &) = delete;
  PointerArea &operator=(const PointerArea &) = delete;
  PointerArea(PointerArea &&) = delete;
  PointerArea &operator=(PointerArea &&) = delete;
  /// Takes the area out of its window.
  ~PointerArea() override;

  /// Sets what runs, on the thread of the event loop, for each press, motion
  /// and release of a drag in the area, in place of any handler.
  void OnPointer(std::function<void(const PointerEvent &)> handler);
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_POINTER_AREA_H_
