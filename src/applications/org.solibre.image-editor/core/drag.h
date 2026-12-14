// One drag with one tool (image-editor R22 to R31): it draws into the canvas
// as the pointer goes, backing up each piece the first time it touches it,
// and at its end gives the undo step. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_DRAG_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_DRAG_H_

#include <expected>
#include <optional>
#include <vector>

#include "core/canvas.h"
#include "core/raster.h"
#include "core/pixels.h"
#include "core/tool.h"
#include "core/undo_history.h"

namespace solibre::imageeditor {

/// What a press or a motion did.
struct DragUpdate {
  /// The rectangle of pixels that now show differently, to redisplay.
  std::optional<PixelRect> dirty;
  /// The color the eyedropper picked.
  std::optional<Rgb> picked;
};

/// What a drag's end made.
struct DragEnd {
  /// The step of the drag's changes, none when it changed no pixel.
  std::optional<UndoStep> step;
  /// Pixels changed but no step could be made: the changes stay made.
  bool lost = false;
  /// The rectangle to redisplay when the drag's pixels were taken back.
  std::optional<PixelRect> dirty;
};

class Drag {
 public:
  Drag(Tool tool, const DrawSettings &settings, Canvas &canvas,
       PixelAllocator &allocator);

  /// The press, at `pixel` (which may lie outside the canvas).
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Press(PixelPoint pixel,
                                                          bool shift);
  /// A motion to `pixel`.
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Motion(PixelPoint pixel,
                                                           bool shift);
  /// The end: the canvas stays as drawn, and the changes are one step.
  [[nodiscard]] DragEnd End();
  /// Takes every pixel back to what it was at the press; gives the rectangle
  /// that changed, if any.
  [[nodiscard]] std::optional<PixelRect> Cancel();

 private:
  [[nodiscard]] bool Backup(std::size_t piece);
  [[nodiscard]] bool Write(int x, int y, Rgba color);
  [[nodiscard]] bool Touch(const PixelRect &rect);
  void Mark(const PixelRect &rect);
  void Release();
  void Restore(const PixelRect &rect);
  [[nodiscard]] Rgba BackedUp(int x, int y) const;
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Failed();

  [[nodiscard]] std::expected<DragUpdate, NoMemory> StampPoint(PixelPoint at);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> StrokeSegment(PointF a,
                                                                 PointF b);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> PencilTo(PixelPoint from,
                                                          PixelPoint at);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> FillAt(PixelPoint at);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Shape(PixelPoint to,
                                                          bool shift);
  [[nodiscard]] std::expected<DragUpdate, NoMemory> Update(
      std::optional<PixelRect> dirty);

  Tool tool_;
  DrawSettings settings_;
  Canvas *canvas_;
  PixelAllocator *allocator_;
  Rgb color_;
  // Each piece's pixels at the press, once the drag touched it.
  std::vector<Block<Rgba>> backup_;
  // A stroke's highest coverage so far at each pixel of a backed-up piece.
  std::vector<Block<float>> coverage_;
  PixelPoint start_;
  PixelPoint last_;
  // Every pixel the drag wrote, and what the current shape wrote.
  PixelRect written_;
  PixelRect shape_;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_DRAG_H_
