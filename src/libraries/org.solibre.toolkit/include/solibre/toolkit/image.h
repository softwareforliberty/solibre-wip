// An image of pixels the app made, or of an icon of its bundle (toolkit-demo
// R51, R54; desktop R37, R41, R42).
#ifndef SOLIBRE_TOOLKIT_IMAGE_H_
#define SOLIBRE_TOOLKIT_IMAGE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

class Application;
class AppIcon;

namespace detail {
class IconCache;
class IconFiles;
class ImageSet;
struct Icon;
}  // namespace detail

/// An image the app draws pixel by pixel, or an icon of its bundle. The
/// toolkit keeps the pixels it sent, so a new scene worker is sent them
/// again.
class SOLIBRE_TOOLKIT_EXPORT Image final : public Widget {
 public:
  /// An image with no pixels yet, which seals its pixels through the
  /// `application`, which must outlive the image and be connected before
  /// `SetPixels` or `SetIcon`.
  explicit Image(Application &application);
  Image(const Image &) = delete;
  Image &operator=(const Image &) = delete;
  Image(Image &&) = delete;
  Image &operator=(Image &&) = delete;
  /// Takes the image out of its window.
  ~Image() override;

  /// Shows `pixels`, `width` by `height` pixels of 32 bits each, row by row,
  /// as `alpha` says: `kOpaque` as `0x00RRGGBB` (the scene draws them opaque),
  /// `kStraight` as `0xAARRGGBB`, and `kPremultiplied` as such with the colour
  /// multiplied by the alpha; the last two are drawn over what lies below.
  /// The pixels are copied, and an icon the image showed is no longer shown
  /// again at a change of scale. `Error::kNotConnected` before the
  /// application is connected, and `Error::kOutOfRange` when the count is not
  /// `width` by `height` or a side is 0 or over 2,048 pixels.
  [[nodiscard]] std::expected<void, Error> SetPixels(
      std::span<const std::uint32_t> pixels, int width, int height,
      Alpha alpha = Alpha::kOpaque);

  /// Reads both rasters of the icon `name` of the bundle at `folder`
  /// (`icons/<name>-1x.pam` and `icons/<name>-2x.pam`), which are `size` by
  /// `size` pixels and twice that, and shows the one the scale needs, `size`
  /// by `size` units, again at each change of scale. The icons read are kept,
  /// at most 64, so asking for one again reads nothing.
  /// `Error::kIconUnreadable`, changing nothing, when `size` is not 1 to 48
  /// units, `name` is not a file name, or a raster cannot be read or is
  /// another size; `Error::kNotConnected` before the application is
  /// connected.
  [[nodiscard]] std::expected<void, Error> SetIcon(const std::string &folder,
                                                   const std::string &name,
                                                   int size);

  /// Shows the stock icon `icon`, `size` units across, as `SetIcon` shows an
  /// icon: the icon theme's, or, when the theme lacks it, the default
  /// theme's, again at each change of scale. The errors are `SetIcon`'s,
  /// `Error::kIconUnreadable` also when neither theme has the icon.
  [[nodiscard]] std::expected<void, Error> SetStockIcon(StockIcon icon,
                                                        int size);

 private:
  friend class Application;
  friend class AppIcon;

  /// Shows the icon `icon` of `bundle` as `SetIcon` does, 48 units across in
  /// its files, `shown` units across on screen, or the toolkit's generic app
  /// icon in its place when `icon` is empty or cannot be read.
  [[nodiscard]] std::expected<void, Error> SetAppIcon(const std::string &bundle,
                                                      const std::string &icon,
                                                      int shown);
  /// Draws the icon shown `shown` units across, when it shows one.
  [[nodiscard]] std::expected<void, Error> SetIconSide(int shown);
  /// Loads and shows `name` of `folder`, `size` units across in its files and
  /// `shown` on screen.
  [[nodiscard]] std::expected<void, Error> ShowIcon(const std::string &folder,
                                                    const std::string &name,
                                                    int size, int shown);
  /// What loads an icon from the application's icon files and cache.
  using IconLoader =
      std::function<std::expected<std::shared_ptr<const detail::Icon>, Error>(
          detail::IconFiles &, detail::IconCache &)>;
  /// Shows the icon `load` gives `shown` units across, and keeps it to show
  /// again at each change of scale; `Error::kNotConnected` before the
  /// application is connected.
  [[nodiscard]] std::expected<void, Error> ShowFrom(const IconLoader &load,
                                                    int shown);
  /// Seals and shows the pixels, whatever the image showed before.
  [[nodiscard]] std::expected<void, Error> Put(
      std::span<const std::uint32_t> pixels, int width, int height,
      Alpha alpha);
  /// Shows the raster `scale` needs of the icon, if it is not the one shown.
  void Rescale(double scale);
  /// Shows `icon` at `scale`, `shown` units across.
  [[nodiscard]] std::expected<void, Error> Show(const detail::Icon &icon,
                                                double scale, int shown);

  Application *application_;
  /// The application's images that show an icon, which this one is in while
  /// it does; it outlives every image of the application.
  detail::ImageSet *icon_images_;
  /// The icon shown, and which of its rasters; none for pixels the app made.
  std::shared_ptr<const detail::Icon> icon_;
  std::size_t shown_ = 0;
  /// The side the icon is drawn, in units.
  int icon_side_ = 0;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_IMAGE_H_
