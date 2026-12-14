// The canvas in memory (image-editor R17, R20, R33): straight RGBA pixels in
// pieces of 256 by 256, so a piece is one contiguous block. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_CANVAS_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_CANVAS_H_

#include <cstddef>
#include <expected>
#include <vector>

#include "core/pixels.h"

namespace solibre::imageeditor {

/// The side of a full piece, in pixels.
inline constexpr int kPieceSide = 256;

/// The size limit: each side 1 to this many pixels.
inline constexpr int kMaxSide = 4096;

class Canvas {
 public:
  /// A `width` by `height` canvas of `fill`, or `NoMemory`. Both sides are 1
  /// to `kMaxSide`.
  [[nodiscard]] static std::expected<Canvas, NoMemory> Make(
      int width, int height, Rgba fill, PixelAllocator &allocator);

  [[nodiscard]] int Width() const { return width_; }
  [[nodiscard]] int Height() const { return height_; }
  [[nodiscard]] PixelRect Bounds() const { return {0, 0, width_, height_}; }
  [[nodiscard]] bool Contains(PixelPoint p) const {
    return p.x >= 0 && p.y >= 0 && p.x < width_ && p.y < height_;
  }

  /// The pixel at `p`, which lies inside the canvas.
  [[nodiscard]] Rgba At(int x, int y) const {
    return pieces_[PieceIndexAt(x, y)][PixelOffset(x, y)];
  }
  void Set(int x, int y, Rgba color) {
    pieces_[PieceIndexAt(x, y)][PixelOffset(x, y)] = color;
  }

  /// Sets every pixel to `color`.
  void Clear(Rgba color);

  /// The pixels of `rect`, within the canvas, row by row, or `NoMemory`.
  [[nodiscard]] std::expected<Block<Rgba>, NoMemory> Copy(
      const PixelRect &rect, PixelAllocator &allocator) const;
  /// Writes `block`, laid out as `Copy` gives it, into `rect`.
  void Put(const PixelRect &rect, const Block<Rgba> &block);

  /// The pieces, numbered across then down.
  [[nodiscard]] int PieceColumns() const { return columns_; }
  [[nodiscard]] int PieceRows() const { return rows_; }
  [[nodiscard]] std::size_t PieceCount() const { return pieces_.size(); }
  [[nodiscard]] std::size_t PieceIndexAt(int x, int y) const {
    return static_cast<std::size_t>(y / kPieceSide) *
               static_cast<std::size_t>(columns_) +
           static_cast<std::size_t>(x / kPieceSide);
  }
  /// The pixels of piece `index` and the rectangle they cover.
  [[nodiscard]] PixelRect PieceRect(std::size_t index) const;
  [[nodiscard]] const Block<Rgba> &Piece(std::size_t index) const {
    return pieces_[index];
  }
  [[nodiscard]] Block<Rgba> &Piece(std::size_t index) {
    return pieces_[index];
  }

 private:
  Canvas() = default;
  [[nodiscard]] std::size_t PixelOffset(int x, int y) const {
    const auto w = static_cast<std::size_t>(PieceRect(PieceIndexAt(x, y)).width);
    return static_cast<std::size_t>(y % kPieceSide) * w +
           static_cast<std::size_t>(x % kPieceSide);
  }

  int width_ = 0;
  int height_ = 0;
  int columns_ = 0;
  int rows_ = 0;
  std::vector<Block<Rgba>> pieces_;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_CANVAS_H_
