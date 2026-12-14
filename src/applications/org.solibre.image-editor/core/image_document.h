// One document's pixels, undo steps and the drag in progress (image-editor
// R17, R22, R30 to R34). Pure; it must not move while a drag is in progress.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_IMAGE_DOCUMENT_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_IMAGE_DOCUMENT_H_

#include <expected>
#include <optional>

#include "core/canvas.h"
#include "core/drag.h"
#include "core/undo_history.h"

namespace solibre::imageeditor {

class ImageDocument {
 public:
  /// A `width` by `height` document, white and opaque (R17), or `NoMemory`.
  [[nodiscard]] static std::expected<ImageDocument, NoMemory> Make(
      int width, int height, PixelAllocator &allocator);
  /// A document of an opened image's pixels, not edited.
  [[nodiscard]] static ImageDocument Of(Canvas canvas,
                                        PixelAllocator &allocator);

  [[nodiscard]] const Canvas &GetCanvas() const { return canvas_; }

  /// A press with `tool` and the colors and sizes it takes. Nothing happens
  /// while a drag lasts.
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Press(
      Tool tool, const DrawSettings &settings, PixelPoint pixel, bool shift);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Motion(PixelPoint pixel,
                                                           bool shift);
  /// The release: the drag's changes become one undo step.
  [[nodiscard]] DragUpdate Release();
  /// Ends the drag as its release would (R22) and ignores its later events
  /// until its release. Nothing happens with no drag.
  [[nodiscard]] DragUpdate EndDrag();
  /// Whether a drag lasts.
  [[nodiscard]] bool Dragging() const { return drag_.has_value(); }

  /// Undo and Redo: the rectangle restored, or none. Nothing happens while a
  /// drag lasts.
  [[nodiscard]] std::optional<PixelRect> Undo();
  [[nodiscard]] std::optional<PixelRect> Redo();
  [[nodiscard]] bool CanUndo() const { return !Dragging() && history_.CanUndo(); }
  [[nodiscard]] bool CanRedo() const { return !Dragging() && history_.CanRedo(); }

  /// Clear Canvas (R34): every pixel `#ffffff` with alpha 255, as one step.
  /// Gives the rectangle changed, or none. Nothing happens while a drag
  /// lasts.
  [[nodiscard]] std::optional<PixelRect> ClearCanvas();

  [[nodiscard]] bool Edited() const { return history_.Edited(); }
  void MarkSaved() { history_.MarkSaved(); }

 private:
  ImageDocument(Canvas canvas, PixelAllocator &allocator)
      : canvas_(std::move(canvas)), allocator_(&allocator) {}
  [[nodiscard]] DragUpdate Finish();
  void Record(DragEnd end);

  Canvas canvas_;
  PixelAllocator *allocator_;
  UndoHistory history_;
  std::optional<Drag> drag_;
  bool ended_early_ = false;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_IMAGE_DOCUMENT_H_
