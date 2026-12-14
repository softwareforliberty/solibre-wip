// The canvas as the user sees it (image-editor R20 to R22): the scroll view
// holding the pieces of the canvas as images, at the zoom, with a pointer
// area over them.
#ifndef SOLIBRE_IMAGE_EDITOR_CANVAS_VIEW_H_
#define SOLIBRE_IMAGE_EDITOR_CANVAS_VIEW_H_

#include <functional>
#include <memory>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/pointer_area.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/types.h>

#include "core/canvas.h"
#include "core/pixels.h"
#include "core/zoom.h"

namespace solibre::imageeditor {

/// The scroll view of one document's canvas.
class CanvasView {
 public:
  /// A view of `application`'s, which is connected. It shows no pieces until
  /// `Show`.
  explicit CanvasView(toolkit::Application &application);
  CanvasView(const CanvasView &) = delete;
  CanvasView &operator=(const CanvasView &) = delete;
  CanvasView(CanvasView &&) = delete;
  CanvasView &operator=(CanvasView &&) = delete;
  ~CanvasView() = default;

  /// Takes the scroll view, which a window then owns.
  [[nodiscard]] std::unique_ptr<toolkit::ScrollView> TakeScrollView();
  /// What runs for each pointer event of the canvas.
  void OnPointer(std::function<void(const toolkit::PointerEvent &)> handler);

  /// Shows all of `canvas` at `zoom`, keeping the center of the shown part.
  void Show(const Canvas &canvas, Zoom zoom);
  /// Shows again the pieces that `rect` touches.
  void Refresh(const Canvas &canvas, const PixelRect &rect, Zoom zoom);

 private:
  void ShowPiece(const Canvas &canvas, std::size_t index, Zoom zoom);

  toolkit::Application *application_;
  std::unique_ptr<toolkit::ScrollView> scroll_;
  toolkit::Box *surround_ = nullptr;
  toolkit::PointerArea *area_ = nullptr;
  std::vector<toolkit::Image *> pieces_;
  std::function<void(const toolkit::PointerEvent &)> on_pointer_;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CANVAS_VIEW_H_
