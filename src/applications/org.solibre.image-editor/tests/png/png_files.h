// Builds PNG files for the codec's tests: any color type and bit depth,
// interlaced or not, with palette and tRNS, and corrupt ones (image-editor
// R47). The pixels are stored uncompressed in the zlib stream.
#ifndef SOLIBRE_IMAGE_EDITOR_TESTS_PNG_PNG_FILES_H_
#define SOLIBRE_IMAGE_EDITOR_TESTS_PNG_PNG_FILES_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace solibre::imageeditor::testing {

using Bytes = std::vector<std::uint8_t>;

inline constexpr std::array<std::uint8_t, 8> kSignature{0x89, 'P',  'N',  'G',
                                                        0x0d, 0x0a, 0x1a, 0x0a};

/// What a test file holds: samples are row by row, each pixel's channels in
/// order (a palette image has one, an index).
struct PngSpec {
  std::uint32_t width = 1;
  std::uint32_t height = 1;
  int depth = 8;
  int color_type = 6;
  bool interlaced = false;
  std::vector<std::uint32_t> samples;
  Bytes palette;  // r, g, b triples
  Bytes trns;
};

inline std::uint32_t Crc(const std::string &type, const Bytes &data) {
  std::uint32_t crc = 0xffffffffU;
  const auto feed = [&crc](std::uint8_t byte) {
    crc ^= byte;
    for (int k = 0; k < 8; ++k) {
      crc = (crc & 1U) != 0 ? (crc >> 1) ^ 0xedb88320U : crc >> 1;
    }
  };
  for (const char c : type) {
    feed(static_cast<std::uint8_t>(c));
  }
  for (const std::uint8_t b : data) {
    feed(b);
  }
  return ~crc;
}

inline void Put32(Bytes &out, std::uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8) {
    out.push_back(static_cast<std::uint8_t>(v >> shift));
  }
}

inline Bytes Chunk(const std::string &type, const Bytes &data) {
  Bytes out;
  Put32(out, static_cast<std::uint32_t>(data.size()));
  out.insert(out.end(), type.begin(), type.end());
  out.insert(out.end(), data.begin(), data.end());
  Put32(out, Crc(type, data));
  return out;
}

/// A zlib stream of `raw` in stored blocks.
inline Bytes Stored(const Bytes &raw) {
  Bytes out{0x78, 0x01};
  std::size_t at = 0;
  do {
    const std::size_t n = std::min<std::size_t>(raw.size() - at, 65535);
    const bool last = at + n == raw.size();
    out.push_back(last ? 1 : 0);
    out.push_back(static_cast<std::uint8_t>(n & 0xff));
    out.push_back(static_cast<std::uint8_t>(n >> 8));
    out.push_back(static_cast<std::uint8_t>(~n & 0xff));
    out.push_back(static_cast<std::uint8_t>((~n >> 8) & 0xff));
    out.insert(out.end(), raw.begin() + static_cast<std::ptrdiff_t>(at),
               raw.begin() + static_cast<std::ptrdiff_t>(at + n));
    at += n;
  } while (at < raw.size());
  std::uint32_t a = 1;
  std::uint32_t b = 0;
  for (const std::uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  Put32(out, (b << 16) | a);
  return out;
}

inline int Channels(int color_type) {
  switch (color_type) {
    case 0:
    case 3:
      return 1;
    case 4:
      return 2;
    case 2:
      return 3;
    default:
      return 4;
  }
}

/// The scanlines of the pixels `xs` of row `y`, filter 0.
inline void PackRow(const PngSpec &spec, std::uint32_t y,
                    const std::vector<std::uint32_t> &xs, Bytes &raw) {
  const int channels = Channels(spec.color_type);
  raw.push_back(0);
  int bits_left = 0;
  std::uint8_t current = 0;
  const auto push_bits = [&](std::uint32_t value, int bits) {
    if (bits == 16) {
      raw.push_back(static_cast<std::uint8_t>(value >> 8));
      raw.push_back(static_cast<std::uint8_t>(value & 0xff));
      return;
    }
    if (bits == 8) {
      raw.push_back(static_cast<std::uint8_t>(value));
      return;
    }
    current = static_cast<std::uint8_t>((std::uint32_t{current} << bits) | value);
    bits_left += bits;
    if (bits_left == 8) {
      raw.push_back(current);
      current = 0;
      bits_left = 0;
    }
  };
  for (const std::uint32_t x : xs) {
    for (int c = 0; c < channels; ++c) {
      push_bits(spec.samples[(y * spec.width + x) * static_cast<std::uint32_t>(channels) +
                             static_cast<std::uint32_t>(c)],
                spec.depth);
    }
  }
  if (bits_left > 0) {
    raw.push_back(static_cast<std::uint8_t>(std::uint32_t{current} << (8 - bits_left)));
  }
}

inline Bytes Scanlines(const PngSpec &spec) {
  Bytes raw;
  if (!spec.interlaced) {
    std::vector<std::uint32_t> xs(spec.width);
    for (std::uint32_t x = 0; x < spec.width; ++x) {
      xs[x] = x;
    }
    for (std::uint32_t y = 0; y < spec.height; ++y) {
      PackRow(spec, y, xs, raw);
    }
    return raw;
  }
  struct Pass {
    std::uint32_t x0, y0, dx, dy;
  };
  const std::array<Pass, 7> passes{{{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8},
                                    {2, 0, 4, 4}, {0, 2, 2, 4}, {1, 0, 2, 2},
                                    {0, 1, 1, 2}}};
  for (const Pass &pass : passes) {
    std::vector<std::uint32_t> xs;
    for (std::uint32_t x = pass.x0; x < spec.width; x += pass.dx) {
      xs.push_back(x);
    }
    if (xs.empty()) {
      continue;
    }
    for (std::uint32_t y = pass.y0; y < spec.height; y += pass.dy) {
      PackRow(spec, y, xs, raw);
    }
  }
  return raw;
}

inline Bytes IhdrData(const PngSpec &spec) {
  Bytes ihdr;
  Put32(ihdr, spec.width);
  Put32(ihdr, spec.height);
  ihdr.push_back(static_cast<std::uint8_t>(spec.depth));
  ihdr.push_back(static_cast<std::uint8_t>(spec.color_type));
  ihdr.push_back(0);
  ihdr.push_back(0);
  ihdr.push_back(spec.interlaced ? 1 : 0);
  return ihdr;
}

inline void Append(Bytes &out, const Bytes &more) {
  out.insert(out.end(), more.begin(), more.end());
}

inline Bytes MakePng(const PngSpec &spec) {
  Bytes out(kSignature.begin(), kSignature.end());
  Append(out, Chunk("IHDR", IhdrData(spec)));
  if (!spec.palette.empty()) {
    Append(out, Chunk("PLTE", spec.palette));
  }
  if (!spec.trns.empty()) {
    Append(out, Chunk("tRNS", spec.trns));
  }
  Append(out, Chunk("IDAT", Stored(Scanlines(spec))));
  Append(out, Chunk("IEND", {}));
  return out;
}

}  // namespace solibre::imageeditor::testing

#endif  // SOLIBRE_IMAGE_EDITOR_TESTS_PNG_PNG_FILES_H_
