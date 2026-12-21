// The icon files of an app bundle (desktop R37, R41, R42, Icon files): PAM
// rasters of straight RGBA read into the pixels the scene takes, the raster a
// scale needs, and the cache that reads each icon once. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ICONS_H_
#define SOLIBRE_TOOLKIT_CORE_ICONS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <list>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/stock_icon.h>

#include "ports.h"

namespace solibre::toolkit::detail {

inline constexpr std::size_t kKibibyte = 1024;

/// The most bytes an icon file holds (Icon files).
inline constexpr std::size_t kMaxIconBytes = 40 * kKibibyte;

/// The largest icon, in units: `SetIcon`'s `size` is 1 to this.
inline constexpr int kLargestIcon = 48;

/// The side of an app's icon in its files, in units (desktop Icon files), and
/// the name of the toolkit's generic one, which an app's icon falls back on.
inline constexpr int kAppIconSide = 48;
inline constexpr const char *kGenericIcon = "app";

/// The most pixels along a side of a raster: the 2x raster of the largest
/// icon.
inline constexpr int kMaxIconSide = kLargestIcon * 2;

/// How many icons the cache keeps (the design's Approach): enough for the
/// icons of one folder view and the dock, which are rebuilt at each change.
inline constexpr std::size_t kMaxIcons = 64;

/// A decoded raster: `width` by `height` pixels as `0xAARRGGBB`, straight.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the image reads.
struct IconPixels {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;
};

/// An icon of a bundle: its size in units and its two rasters, the 1x one
/// `size` pixels across and the 2x one twice that.
struct Icon {
  int size = 0;
  std::array<std::vector<std::uint32_t>, 2> rasters;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The file name of a stock icon in a theme, without its `-1x.pam` or
/// `-2x.pam`.
[[nodiscard]] std::string StockIconName(StockIcon icon);

/// Reads a PAM of `P7`, `WIDTH`, `HEIGHT`, `DEPTH 4`, `MAXVAL 255` and
/// `TUPLTYPE RGB_ALPHA`, then rows of straight RGBA, in at most 40 KiB;
/// `Error::kIconUnreadable` for any other header, size or length.
[[nodiscard]] std::expected<IconPixels, Error> DecodePam(
    std::span<const std::uint8_t> bytes);

/// Multiplies each pixel's colour by its alpha, rounding to the nearest.
[[nodiscard]] std::vector<std::uint32_t> Premultiplied(
    std::span<const std::uint32_t> straight);

/// Which of an icon's rasters a scale needs: 0, the 1x one, up to a scale of
/// 1, and 1, the 2x one, above it (desktop R42).
[[nodiscard]] std::size_t RasterIndexFor(double scale);

/// The icons read so far, at most `kMaxIcons`, the least recently used
/// dropped, so a view rebuilt at each change reads and decodes each icon once.
class IconCache {
 public:
  /// The icon `name` of the bundle at `folder`, `size` units: both rasters,
  /// read from `folder/icons/<name>-1x.pam` and `-2x.pam` through `files`
  /// unless it is kept. `Error::kIconUnreadable`, keeping nothing, when `size`
  /// is not 1 to 48, `name` is not a file name, or a raster cannot be read or
  /// is another size.
  [[nodiscard]] std::expected<std::shared_ptr<const Icon>, Error> Load(
      IconFiles &files, const std::string &folder, const std::string &name,
      int size);

  /// The stock icon `icon`, `size` units: both rasters, read from
  /// `<theme>/<name>-1x.pam` and `-2x.pam`, or, when the theme lacks either
  /// and is not the default theme, from the default theme's, unless it is
  /// kept. `Error::kIconUnreadable`, keeping nothing, when `size` is not 1 to
  /// 48, or neither theme has both rasters at that size.
  [[nodiscard]] std::expected<std::shared_ptr<const Icon>, Error> LoadStock(
      IconFiles &files, StockIcon icon, int size);

 private:
  /// The icon whose rasters are `path`-1x.pam and `path`-2x.pam, kept or
  /// read now and kept.
  [[nodiscard]] std::expected<std::shared_ptr<const Icon>, Error> LoadPath(
      IconFiles &files, const std::string &path, int size);

  struct Entry {
    std::string path;
    int size = 0;
    std::shared_ptr<const Icon> icon;
  };

  /// The most recently used first.
  std::list<Entry> entries_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ICONS_H_
