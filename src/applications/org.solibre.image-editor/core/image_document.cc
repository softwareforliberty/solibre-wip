#include "core/image_document.h"

#include <algorithm>
#include <utility>

namespace solibre::imageeditor {

namespace {

constexpr Rgba kWhite{255, 255, 255, 255};

}  // namespace

std::expected<ImageDocument, NoMemory> ImageDocument::Make(
    int width, int height, PixelAllocator &allocator) {
  auto canvas = Canvas::Make(width, height, kWhite, allocator);
  if (!canvas) {
    return std::unexpected(canvas.error());
  }
  return ImageDocument(std::move(*canvas), allocator);
}

ImageDocument ImageDocument::Of(Canvas canvas, PixelAllocator &allocator) {
  return ImageDocument(std::move(canvas), allocator);
}

std::expected<DragUpdate, NoMemory> ImageDocument::Press(
    Tool tool, const DrawSettings &settings, PixelPoint pixel, bool shift) {
  if (drag_ || ended_early_) {
    return DragUpdate{};
  }
  drag_.emplace(tool, settings, canvas_, *allocator_);
  auto update = drag_->Press(pixel, shift);
  if (!update) {
    drag_.reset();
  }
  return update;
}

std::expected<DragUpdate, NoMemory> ImageDocument::Motion(PixelPoint pixel,
                                                          bool shift) {
  if (!drag_) {
    return DragUpdate{};
  }
  auto update = drag_->Motion(pixel, shift);
  if (!update) {
    drag_.reset();
  }
  return update;
}

void ImageDocument::Record(DragEnd end) {
  if (end.step) {
    history_.Push(std::move(*end.step));
  } else if (end.lost) {
    history_.Lose();
  }
}

DragUpdate ImageDocument::Finish() {
  Record(drag_->End());
  drag_.reset();
  return DragUpdate{};
}

DragUpdate ImageDocument::Release() {
  if (ended_early_) {
    ended_early_ = false;
    return DragUpdate{};
  }
  if (!drag_) {
    return DragUpdate{};
  }
  return Finish();
}

DragUpdate ImageDocument::EndDrag() {
  if (!drag_) {
    return DragUpdate{};
  }
  ended_early_ = true;
  return Finish();
}

std::optional<PixelRect> ImageDocument::Undo() {
  if (Dragging()) {
    return std::nullopt;
  }
  const UndoStep *step = history_.Undo();
  if (step == nullptr) {
    return std::nullopt;
  }
  canvas_.Put(step->rect, step->before);
  return step->rect;
}

std::optional<PixelRect> ImageDocument::Redo() {
  if (Dragging()) {
    return std::nullopt;
  }
  const UndoStep *step = history_.Redo();
  if (step == nullptr) {
    return std::nullopt;
  }
  canvas_.Put(step->rect, step->after);
  return step->rect;
}

std::optional<PixelRect> ImageDocument::ClearCanvas() {
  if (Dragging()) {
    return std::nullopt;
  }
  int x0 = canvas_.Width();
  int y0 = canvas_.Height();
  int x1 = -1;
  int y1 = -1;
  for (int y = 0; y < canvas_.Height(); ++y) {
    for (int x = 0; x < canvas_.Width(); ++x) {
      if (canvas_.At(x, y) != kWhite) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x);
        y1 = std::max(y1, y);
      }
    }
  }
  if (x1 < 0) {
    return std::nullopt;
  }
  const PixelRect rect{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  auto before = canvas_.Copy(rect, *allocator_);
  canvas_.Clear(kWhite);
  auto after = canvas_.Copy(rect, *allocator_);
  if (before && after) {
    history_.Push(UndoStep{rect, std::move(*before), std::move(*after)});
  } else {
    history_.Lose();
  }
  return rect;
}

}  // namespace solibre::imageeditor
