#include "icons.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/stock_icon.h>

#include "ports.h"

namespace solibre::toolkit::detail {

namespace {

// A PAM pixel is four bytes: red, green, blue and alpha.
constexpr std::size_t kBytesPerPixel = 4;

// The only depth of a channel a PAM icon has: one byte, so `MAXVAL`.
constexpr int kMaxChannel = 255;

// Where each byte of a PAM pixel goes in `0xAARRGGBB`.
constexpr unsigned kAlphaShift = 24;
constexpr unsigned kRedShift = 16;
constexpr unsigned kGreenShift = 8;

// The files an icon is read from, by the factor of the raster.
constexpr std::array<std::string_view, 2> kRasterSuffix{"-1x.pam", "-2x.pam"};

// Takes the next header line off `text`, without its newline.
std::string_view TakeLine(std::string_view &text) {
  const std::size_t end = text.find('\n');
  const std::string_view line = text.substr(0, end);
  text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
  return line;
}

bool ReadNumber(std::string_view text, int &value) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *const end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, value);
  return parsed.ec == std::errc() && parsed.ptr == end;
}

// Whether `line` is `<name> <number>`, and the number.
bool Field(std::string_view line, std::string_view name, int &value) {
  return line.starts_with(name) && line.size() > name.size() &&
         line[name.size()] == ' ' &&
         ReadNumber(line.substr(name.size() + 1), value);
}

// The header's four numbers, each on its line, and its two last lines; false
// for any other header.
bool ReadHeader(std::string_view &text, int &width, int &height) {
  int depth = 0;
  int maxval = 0;
  return TakeLine(text) == "P7" && Field(TakeLine(text), "WIDTH", width) &&
         Field(TakeLine(text), "HEIGHT", height) &&
         Field(TakeLine(text), "DEPTH", depth) &&
         Field(TakeLine(text), "MAXVAL", maxval) &&
         TakeLine(text) == "TUPLTYPE RGB_ALPHA" && TakeLine(text) == "ENDHDR" &&
         std::cmp_equal(depth, kBytesPerPixel) && maxval == kMaxChannel;
}

// Whether a side is one a raster may have.
bool IsSide(int side) { return side >= 1 && side <= kMaxIconSide; }

// Whether `name` is the name of a file in the icons folder.
bool IsFileName(const std::string &name) {
  return !name.empty() && name != "." && name != ".." && !name.contains('/');
}

// The pixel at the four bytes of `text` from `at`: straight RGBA to
// `0xAARRGGBB`.
std::uint32_t PixelAt(std::string_view text, std::size_t at) {
  const auto byte = [&](std::size_t offset) {
    return static_cast<std::uint32_t>(
        static_cast<std::uint8_t>(text.at(at + offset)));
  };
  return (byte(3) << kAlphaShift) | (byte(0) << kRedShift) |
         (byte(1) << kGreenShift) | byte(2);
}

// Reads and decodes one raster; unreadable when it is another size.
std::expected<std::vector<std::uint32_t>, Error> ReadRaster(
    IconFiles &files, const std::string &path, int side) {
  const auto bytes = files.Read(path);
  if (!bytes) {
    return std::unexpected(Error::kIconUnreadable);
  }
  auto raster = DecodePam(*bytes);
  if (!raster || raster->width != side || raster->height != side) {
    return std::unexpected(Error::kIconUnreadable);
  }
  return std::move(raster->pixels);
}

}  // namespace

std::expected<IconPixels, Error> DecodePam(
    std::span<const std::uint8_t> bytes) {
  if (bytes.size() > kMaxIconBytes) {
    return std::unexpected(Error::kIconUnreadable);
  }
  const std::string copy(bytes.begin(), bytes.end());
  std::string_view text = copy;
  int width = 0;
  int height = 0;
  if (!ReadHeader(text, width, height) || !IsSide(width) || !IsSide(height) ||
      text.size() != static_cast<std::size_t>(width) *
                         static_cast<std::size_t>(height) * kBytesPerPixel) {
    return std::unexpected(Error::kIconUnreadable);
  }
  IconPixels icon{.width = width, .height = height, .pixels = {}};
  icon.pixels.reserve(text.size() / kBytesPerPixel);
  for (std::size_t at = 0; at < text.size(); at += kBytesPerPixel) {
    icon.pixels.push_back(PixelAt(text, at));
  }
  return icon;
}

std::vector<std::uint32_t> Premultiplied(
    std::span<const std::uint32_t> straight) {
  constexpr auto kChannelMax = static_cast<std::uint32_t>(kMaxChannel);
  constexpr std::uint32_t kByte = 0xFFU;
  std::vector<std::uint32_t> out;
  out.reserve(straight.size());
  for (const std::uint32_t pixel : straight) {
    const std::uint32_t alpha = pixel >> kAlphaShift;
    std::uint32_t result = alpha << kAlphaShift;
    for (const unsigned shift : {0U, kGreenShift, kRedShift}) {
      const std::uint32_t channel = (pixel >> shift) & kByte;
      // Rounded to the nearest.
      result |= (((channel * alpha) + (kChannelMax / 2)) / kChannelMax)
                << shift;
    }
    out.push_back(result);
  }
  return out;
}

std::string StockIconName(StockIcon icon) {
  // In the order of `StockIcon`'s values.
  static constexpr std::array<std::string_view, 14> kNames{
      "folder", "document", "text",          "image",       "pdf",
      "audio",  "video",    "archive",       "trash",       "sidebar",
      "menu",   "search",   "chevron-right", "chevron-down"};
  const auto at = static_cast<std::size_t>(icon);
  return at < kNames.size() ? std::string(kNames.at(at)) : std::string();
}

std::size_t RasterIndexFor(double scale) { return scale > 1.0 ? 1 : 0; }

std::expected<std::shared_ptr<const Icon>, Error> IconCache::Load(
    IconFiles &files, const std::string &folder, const std::string &name,
    int size) {
  if (size < 1 || size > kLargestIcon || !IsFileName(name)) {
    return std::unexpected(Error::kIconUnreadable);
  }
  return LoadPath(
      files, (std::filesystem::path(folder) / "icons" / name).string(), size);
}

std::expected<std::shared_ptr<const Icon>, Error> IconCache::LoadPath(
    IconFiles &files, const std::string &path, int size) {
  const auto kept = std::ranges::find_if(entries_, [&](const Entry &entry) {
    return entry.size == size && entry.path == path;
  });
  if (kept != entries_.end()) {
    entries_.splice(entries_.begin(), entries_, kept);
    return entries_.front().icon;
  }
  auto icon = std::make_shared<Icon>();
  icon->size = size;
  for (std::size_t factor = 0; factor < kRasterSuffix.size(); ++factor) {
    auto raster =
        ReadRaster(files, path + std::string(kRasterSuffix.at(factor)),
                   size * static_cast<int>(factor + 1));
    if (!raster) {
      return std::unexpected(raster.error());
    }
    icon->rasters.at(factor) = *std::move(raster);
  }
  entries_.push_front({.path = path, .size = size, .icon = icon});
  if (entries_.size() > kMaxIcons) {
    entries_.pop_back();
  }
  return icon;
}

std::expected<std::shared_ptr<const Icon>, Error> IconCache::LoadStock(
    IconFiles &files, StockIcon icon, int size) {
  if (size < 1 || size > kLargestIcon) {
    return std::unexpected(Error::kIconUnreadable);
  }
  const std::string name = StockIconName(icon);
  const std::string theme = files.ThemeFolder();
  auto own =
      LoadPath(files, (std::filesystem::path(theme) / name).string(), size);
  const std::string fallback = files.DefaultThemeFolder();
  if (own || fallback == theme) {
    return own;
  }
  return LoadPath(files, (std::filesystem::path(fallback) / name).string(),
                  size);
}

}  // namespace solibre::toolkit::detail
