// A sink and a memory for the codec's tests: pixels in a vector, allocations
// that fail on demand, and a count of what is still held (image-editor R47).
#ifndef SOLIBRE_IMAGE_EDITOR_TESTS_PNG_CODEC_RIG_H_
#define SOLIBRE_IMAGE_EDITOR_TESTS_PNG_CODEC_RIG_H_

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "png/editor_png.h"
#include "tests/png/png_files.h"

namespace solibre::imageeditor::testing {

/// Allocates like malloc for `budget` more blocks, then none.
struct Memory {
  std::size_t budget = static_cast<std::size_t>(-1);
  long live = 0;

  editor_png_memory Port() {
    return editor_png_memory{
        this,
        [](void *self, std::size_t bytes) -> void * {
          auto *m = static_cast<Memory *>(self);
          if (m->budget == 0) {
            return nullptr;
          }
          --m->budget;
          ++m->live;
          return std::malloc(bytes);  // NOLINT(cppcoreguidelines-no-malloc)
        },
        [](void *self, void *block) {
          --static_cast<Memory *>(self)->live;
          std::free(block);  // NOLINT(cppcoreguidelines-no-malloc)
        }};
  }
};

/// Decoded pixels, RGBA row by row.
struct Picture {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint8_t> rgba;
  bool refuse_size = false;
  int sizes = 0;

  editor_png_sink Sink() {
    return editor_png_sink{
        this,
        [](void *self, std::uint32_t w, std::uint32_t h) {
          auto *p = static_cast<Picture *>(self);
          ++p->sizes;
          if (p->refuse_size) {
            return 1;
          }
          p->width = w;
          p->height = h;
          p->rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
          return 0;
        },
        [](void *self, std::uint32_t y, std::uint8_t *row) {
          auto *p = static_cast<Picture *>(self);
          std::memcpy(row, &p->rgba[static_cast<std::size_t>(y) * p->width * 4],
                      static_cast<std::size_t>(p->width) * 4);
        },
        [](void *self, std::uint32_t y, const std::uint8_t *row) {
          auto *p = static_cast<Picture *>(self);
          std::memcpy(&p->rgba[static_cast<std::size_t>(y) * p->width * 4], row,
                      static_cast<std::size_t>(p->width) * 4);
        }};
  }

  [[nodiscard]] std::uint32_t At(std::uint32_t x, std::uint32_t y) const {
    const std::size_t i = (static_cast<std::size_t>(y) * width + x) * 4;
    return (static_cast<std::uint32_t>(rgba[i]) << 24) |
           (static_cast<std::uint32_t>(rgba[i + 1]) << 16) |
           (static_cast<std::uint32_t>(rgba[i + 2]) << 8) | rgba[i + 3];
  }
};

inline editor_png_status Decode(const Bytes &file, std::uint32_t max_side,
                                Memory &memory, Picture &picture) {
  const editor_png_memory port = memory.Port();
  const editor_png_sink sink = picture.Sink();
  return editor_png_decode(file.data(), file.size(), max_side, &port, &sink);
}

}  // namespace solibre::imageeditor::testing

#endif  // SOLIBRE_IMAGE_EDITOR_TESTS_PNG_CODEC_RIG_H_
