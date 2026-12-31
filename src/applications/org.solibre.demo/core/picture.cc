// The pixels of the picture's pieces, and the strokes that draw on them.
#include "picture.h"

#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <vector>

namespace solibre::demo {

Picture::Picture() {
  pieces_.fill(std::vector<std::uint32_t>(
      std::size_t{kPieceWidth} * kPieceHeight, kWhite));
}

PicturePixel Picture::PixelAt(double x, double y, int zoom) {
  return {.x = static_cast<int>(std::floor(x / zoom)),
          .y = static_cast<int>(std::floor(y / zoom))};
}

std::vector<std::size_t> Picture::Line(PicturePixel from, PicturePixel to) {
  std::bitset<kPieces> changed;
  // Bresenham's line: `error` is how far the pixel is from the true line, in
  // both axes at once.
  const int across = std::abs(to.x - from.x);
  const int down = -std::abs(to.y - from.y);
  const int step_x = from.x < to.x ? 1 : -1;
  const int step_y = from.y < to.y ? 1 : -1;
  int error = across + down;
  for (PicturePixel pixel = from;;) {
    if (const auto piece = Draw(pixel)) {
      changed[*piece] = true;
    }
    if (pixel == to) {
      break;
    }
    const int twice = 2 * error;
    if (twice >= down) {
      error += down;
      pixel.x += step_x;
    }
    if (twice <= across) {
      error += across;
      pixel.y += step_y;
    }
  }
  std::vector<std::size_t> pieces;
  for (std::size_t index = 0; index < kPieces; ++index) {
    if (changed[index]) {
      pieces.push_back(index);
    }
  }
  return pieces;
}

std::optional<std::size_t> Picture::Draw(PicturePixel pixel) {
  if (pixel.x < 0 || pixel.x >= kWidth || pixel.y < 0 || pixel.y >= kHeight) {
    return std::nullopt;
  }
  const auto x = static_cast<std::size_t>(pixel.x);
  const auto y = static_cast<std::size_t>(pixel.y);
  const std::size_t piece =
      (y / kPieceHeight * std::size_t{kColumns}) + (x / kPieceWidth);
  const std::size_t at =
      (y % kPieceHeight * std::size_t{kPieceWidth}) + (x % kPieceWidth);
  pieces_.at(piece).at(at) = kBlack;
  return piece;
}

std::span<const std::uint32_t> Picture::Piece(std::size_t index) const {
  return pieces_.at(index);
}

}  // namespace solibre::demo
