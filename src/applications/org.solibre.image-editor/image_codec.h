// PNG files to and from the canvas (image-editor R36 to R38): the C codec's
// callbacks, answered with the canvas's pieces.
#ifndef SOLIBRE_IMAGE_EDITOR_IMAGE_CODEC_H_
#define SOLIBRE_IMAGE_EDITOR_IMAGE_CODEC_H_

#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "core/canvas.h"
#include "core/pixels.h"

namespace solibre::imageeditor {

/// Why a PNG could not be read or written.
enum class CodecFailure : std::uint8_t {
  /// The bytes don't start with the PNG signature.
  kNotPng,
  /// A side is past the size limit.
  kTooLarge,
  /// Truncated, or a bad critical chunk.
  kDamaged,
  /// No memory for the pixels.
  kNoMemory,
};

/// The image in `bytes` as a canvas, whose pixels `allocator` holds.
[[nodiscard]] std::expected<Canvas, CodecFailure> DecodePng(
    std::span<const char> bytes, PixelAllocator &allocator);

/// The canvas as a PNG file: 8-bit RGBA, not interlaced.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, CodecFailure> EncodePng(
    const Canvas &canvas);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_IMAGE_CODEC_H_
