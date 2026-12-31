// The picture the Pointer area section draws on (canvas-slider R28): its
// pixels, as the four image pieces that show them, and which pixel is at a
// place of the zoomed picture. Pure.
#ifndef SOLIBRE_DEMO_CORE_PICTURE_H_
#define SOLIBRE_DEMO_CORE_PICTURE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace solibre::demo {

/// A pixel of the picture, or of the plane around it.
struct PicturePixel {
  int x = 0;
  int y = 0;

  friend bool operator==(const PicturePixel &, const PicturePixel &) = default;
};

/// A white picture, held as `kColumns` by `kRows` pieces in rows from the top
/// left, each `0x00RRGGBB` pixels row by row.
class Picture {
 public:
  static constexpr int kPieceWidth = 160;
  static constexpr int kPieceHeight = 100;
  static constexpr int kColumns = 2;
  static constexpr int kRows = 2;
  static constexpr int kWidth = kColumns * kPieceWidth;
  static constexpr int kHeight = kRows * kPieceHeight;
  static constexpr std::size_t kPieces =
      static_cast<std::size_t>(kColumns) * kRows;
  static constexpr std::uint32_t kWhite = 0x00ffffff;
  static constexpr std::uint32_t kBlack = 0x00000000;

  Picture();

  /// The pixel at (`x`, `y`) units from the picture's top left when `zoom`
  /// units show each pixel, both rounded down.
  [[nodiscard]] static PicturePixel PixelAt(double x, double y, int zoom);

  /// Draws a black line one pixel wide from `from` to `to`, and gives the
  /// pieces it changed, in order. Pixels outside the picture draw nothing.
  std::vector<std::size_t> Line(PicturePixel from, PicturePixel to);

  /// The pixels of piece `index`, which is under `kPieces`.
  [[nodiscard]] std::span<const std::uint32_t> Piece(std::size_t index) const;

 private:
  /// Draws `pixel` black and gives its piece, or nothing outside the picture.
  std::optional<std::size_t> Draw(PicturePixel pixel);

  std::array<std::vector<std::uint32_t>, kPieces> pieces_;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_PICTURE_H_
