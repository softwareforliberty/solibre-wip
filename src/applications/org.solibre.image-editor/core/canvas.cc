#include "core/canvas.h"

#include <algorithm>
#include <utility>

namespace solibre::imageeditor {

std::expected<Canvas, NoMemory> Canvas::Make(int width, int height, Rgba fill,
                                             PixelAllocator &allocator) {
  Canvas canvas;
  canvas.width_ = width;
  canvas.height_ = height;
  canvas.columns_ = (width + kPieceSide - 1) / kPieceSide;
  canvas.rows_ = (height + kPieceSide - 1) / kPieceSide;
  canvas.pieces_.resize(static_cast<std::size_t>(canvas.columns_) *
                        static_cast<std::size_t>(canvas.rows_));
  for (std::size_t i = 0; i < canvas.pieces_.size(); ++i) {
    const PixelRect rect = canvas.PieceRect(i);
    auto block = Block<Rgba>::Make(
        static_cast<std::size_t>(rect.width) *
            static_cast<std::size_t>(rect.height),
        allocator);
    if (!block) {
      return std::unexpected(NoMemory{});
    }
    canvas.pieces_[i] = std::move(*block);
  }
  canvas.Clear(fill);
  return canvas;
}

PixelRect Canvas::PieceRect(std::size_t index) const {
  const int column = static_cast<int>(index % static_cast<std::size_t>(columns_));
  const int row = static_cast<int>(index / static_cast<std::size_t>(columns_));
  const int x = column * kPieceSide;
  const int y = row * kPieceSide;
  return PixelRect{x, y, std::min(kPieceSide, width_ - x),
                   std::min(kPieceSide, height_ - y)};
}

void Canvas::Clear(Rgba color) {
  for (Block<Rgba> &piece : pieces_) {
    std::fill(piece.Data(), piece.Data() + piece.Count(), color);
  }
}

std::expected<Block<Rgba>, NoMemory> Canvas::Copy(
    const PixelRect &rect, PixelAllocator &allocator) const {
  const PixelRect r = Intersection(rect, Bounds());
  auto block = Block<Rgba>::Make(
      static_cast<std::size_t>(r.width) * static_cast<std::size_t>(r.height),
      allocator);
  if (!block) {
    return std::unexpected(NoMemory{});
  }
  std::size_t out = 0;
  for (int y = r.y; y < r.y + r.height; ++y) {
    for (int x = r.x; x < r.x + r.width; ++x) {
      (*block)[out++] = At(x, y);
    }
  }
  return std::move(*block);
}

void Canvas::Put(const PixelRect &rect, const Block<Rgba> &block) {
  std::size_t in = 0;
  for (int y = rect.y; y < rect.y + rect.height; ++y) {
    for (int x = rect.x; x < rect.x + rect.width; ++x) {
      Set(x, y, block[in++]);
    }
  }
}

}  // namespace solibre::imageeditor
