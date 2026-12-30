// What the renderer's tests share: an image the renderer draws into, and the
// reference images it is compared with. A reference is a PPM that the build
// decodes from the committed PNG under build/obj/references/; run with
// WRITE_REFERENCES=<folder>, a test writes the PPMs it would compare instead.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_REFERENCE_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_REFERENCE_H_

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "drawing/draw_list.h"

// The image's numbers are bytes and shifts of a pixel.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace solibre::display::testing {

/// Where the build puts the decoded references, from the repository's root.
inline constexpr const char *kReferenceFolder = "build/obj/references";

/// XRGB8888 pixels, `width` by `height`, with no padding between rows.
// A plain buffer for the tests to read.
struct Image {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;

  Image(int width_in, int height_in, std::uint32_t fill)
      : width(width_in),
        height(height_in),
        pixels(static_cast<std::size_t>(width_in) *
                   static_cast<std::size_t>(height_in),
               fill) {}

  [[nodiscard]] PixelTarget Target() {
    return {
        .pixels = pixels, .width = width, .height = height, .stride = width};
  }
  [[nodiscard]] std::uint32_t At(int x, int y) const {
    return pixels.at(
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) +
        static_cast<std::size_t>(x));
  }
};

/// An XRGB pixel of the three channels.
constexpr std::uint32_t Rgb(std::uint32_t red, std::uint32_t green,
                            std::uint32_t blue) {
  return (red << 16) | (green << 8) | blue;
}

inline int Channel(std::uint32_t pixel, int shift) {
  return static_cast<int>((pixel >> shift) & 0xFFU);
}

/// An offline match (the spec's definition): every channel of every pixel
/// within 2 of the other's.
inline bool OfflineMatch(const Image &a, const Image &b) {
  if (a.width != b.width || a.height != b.height) {
    return false;
  }
  for (std::size_t i = 0; i < a.pixels.size(); ++i) {
    for (const int shift : {0, 8, 16}) {
      const int difference =
          Channel(a.pixels.at(i), shift) - Channel(b.pixels.at(i), shift);
      if (difference > 2 || difference < -2) {
        return false;
      }
    }
  }
  return true;
}

inline std::string PpmBytes(const Image &image) {
  std::string out = "P6\n" + std::to_string(image.width) + " " +
                    std::to_string(image.height) + "\n255\n";
  for (const std::uint32_t pixel : image.pixels) {
    for (const int shift : {16, 8, 0}) {
      out.push_back(static_cast<char>(Channel(pixel, shift)));
    }
  }
  return out;
}

inline std::optional<Image> ReadPpm(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  const std::string data((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  std::istringstream header(data);
  std::string magic;
  int width = 0;
  int height = 0;
  int depth = 0;
  header >> magic >> width >> height >> depth;
  const auto pixel_start = static_cast<std::size_t>(header.tellg()) + 1;
  const auto count =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  if (magic != "P6" || depth != 255 || width <= 0 || height <= 0 ||
      data.size() != pixel_start + (count * 3)) {
    return std::nullopt;
  }
  Image image(width, height, 0);
  for (std::size_t i = 0; i < count; ++i) {
    const auto byte = [&](std::size_t offset) {
      return static_cast<std::uint32_t>(
          static_cast<unsigned char>(data.at(pixel_start + (i * 3) + offset)));
    };
    image.pixels.at(i) = Rgb(byte(0), byte(1), byte(2));
  }
  return image;
}

/// The folder that WRITE_REFERENCES names, when a run is to write the
/// references instead of comparing with them.
inline std::optional<std::string> FolderToWrite() {
  // The tests run one after another, so no other thread changes the
  // environment, and the folder only says where a developer's run writes.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  const char *folder = std::getenv("WRITE_REFERENCES");  // flawfinder: ignore
  if (folder == nullptr) {
    return std::nullopt;
  }
  return folder;
}

/// One line of a boxes file the smoke test reads: `<name> <x> <y> <width>
/// <height>`, in screen pixels, which each test's box is written as.
inline std::string BoxFileLine(const std::string &name, int x, int y, int width,
                               int height) {
  std::ostringstream line;
  line << name << " " << x << " " << y << " " << width << " " << height << "\n";
  return line.str();
}

/// Whether `image` is an offline match for the reference called `name`, or,
/// when WRITE_REFERENCES names a folder, writes it there and is.
inline bool MatchesReference(const std::string &name, const Image &image) {
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream out(*folder + "/" + name + ".ppm", std::ios::binary);
    out << PpmBytes(image);
    return static_cast<bool>(out);
  }
  const std::optional<Image> reference =
      ReadPpm(std::string(kReferenceFolder) + "/" + name + ".ppm");
  if (!reference) {
    std::cerr << "no reference image " << name << "\n";
    return false;
  }
  return OfflineMatch(image, *reference);
}

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_REFERENCE_H_
