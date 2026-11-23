// An image of pixels the app made (toolkit-demo R51, R54).
#ifndef SOLIBRE_TOOLKIT_IMAGE_H_
#define SOLIBRE_TOOLKIT_IMAGE_H_

#include <cstdint>
#include <expected>
#include <span>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

class Application;

/// An image the app draws pixel by pixel. The toolkit keeps the pixels it
/// sent, so a new scene worker is sent them again.
class SOLIBRE_TOOLKIT_EXPORT Image final : public Widget {
 public:
  /// An image with no pixels yet, which seals its pixels through the
  /// `application`, which must outlive the image and be connected before
  /// `SetPixels`.
  explicit Image(Application &application);
  Image(const Image &) = delete;
  Image &operator=(const Image &) = delete;
  Image(Image &&) = delete;
  Image &operator=(Image &&) = delete;
  /// Takes the image out of its window.
  ~Image() override;

  /// Shows `pixels`, `width` by `height` pixels of 32 bits each, row by row,
  /// as `0x00RRGGBB` (the scene draws them opaque). The pixels are copied.
  /// `Error::kNotConnected` before the application is connected, and
  /// `Error::kOutOfRange` when the count is not `width` by `height` or a side
  /// is 0 or over 2,048 pixels.
  [[nodiscard]] std::expected<void, Error> SetPixels(
      std::span<const std::uint32_t> pixels, int width, int height);

 private:
  Application *application_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_IMAGE_H_
