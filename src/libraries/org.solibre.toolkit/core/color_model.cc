#include "core/color_model.h"

#include <algorithm>
#include <cmath>

namespace solibre::toolkit::detail {

namespace {

constexpr double kSector = 60.0;
constexpr int kChannelMax = 255;

struct Channels {
  int r;
  int g;
  int b;
};

// The standard HSV to RGB conversion, each channel rounded.
Channels FromHsv(int h, int s, int v) {
  const double value = v / 100.0;
  const double chroma = value * (s / 100.0);
  const double sector = (h % kMaxHue) / kSector;
  const double x = chroma * (1 - std::abs(std::fmod(sector, 2.0) - 1));
  double r = 0;
  double g = 0;
  double b = 0;
  switch (static_cast<int>(sector)) {
    case 0:
      r = chroma;
      g = x;
      break;
    case 1:
      r = x;
      g = chroma;
      break;
    case 2:
      g = chroma;
      b = x;
      break;
    case 3:
      g = x;
      b = chroma;
      break;
    case 4:
      r = x;
      b = chroma;
      break;
    default:
      r = chroma;
      b = x;
      break;
  }
  const double m = value - chroma;
  const auto channel = [m](double c) {
    return static_cast<int>(std::lround((c + m) * kChannelMax));
  };
  return {channel(r), channel(g), channel(b)};
}

}  // namespace

void PickerColor::SetRgb(int r, int g, int b) {
  r_ = std::clamp(r, 0, kChannelMax);
  g_ = std::clamp(g, 0, kChannelMax);
  b_ = std::clamp(b, 0, kChannelMax);
  const int top = std::max({r_, g_, b_});
  const int bottom = std::min({r_, g_, b_});
  const double delta = top - bottom;
  v_ = static_cast<int>(std::lround(top * 100.0 / kChannelMax));
  const int saturation =
      top == 0 ? 0 : static_cast<int>(std::lround(delta * 100.0 / top));
  if (delta > 0 && top != 0) {
    double hue = 0;
    if (top == r_) {
      hue = std::fmod((g_ - b_) / delta, 6.0);
    } else if (top == g_) {
      hue = (b_ - r_) / delta + 2;
    } else {
      hue = (r_ - g_) / delta + 4;
    }
    hue *= kSector;
    if (hue < 0) {
      hue += kMaxHue;
    }
    // S rounded to 0 keeps the old hue, as an exact 0 does.
    if (saturation > 0 && v_ > 0) {
      h_ = static_cast<int>(std::lround(hue));
    }
  }
  if (v_ > 0) {
    s_ = saturation;
  }
}

void PickerColor::SetHsv(int h, int s, int v) {
  h_ = std::clamp(h, 0, kMaxHue);
  s_ = std::clamp(s, 0, kMaxPercent);
  v_ = std::clamp(v, 0, kMaxPercent);
  const Channels c = FromHsv(h_, s_, v_);
  r_ = c.r;
  g_ = c.g;
  b_ = c.b;
}

HueSaturation HueSaturationAt(int x, int y) {
  const int hue = static_cast<int>(
      std::lround(static_cast<double>(kMaxHue) * x / kAreaWidth));
  const int saturation = static_cast<int>(std::lround(
      kMaxPercent - static_cast<double>(kMaxPercent) * y / kAreaHeight));
  return {std::clamp(hue, 0, kMaxHue), std::clamp(saturation, 0, kMaxPercent)};
}

std::vector<std::uint32_t> AreaPixels(int scale) {
  const int width = kAreaWidth * scale;
  const int height = kAreaHeight * scale;
  std::vector<std::uint32_t> pixels;
  pixels.reserve(static_cast<std::size_t>(width) *
                 static_cast<std::size_t>(height));
  for (int py = 0; py < height; ++py) {
    for (int px = 0; px < width; ++px) {
      // The pixel's center, in units.
      const double x = (px + 0.5) / scale;
      const double y = (py + 0.5) / scale;
      const int h = static_cast<int>(std::lround(kMaxHue * x / kAreaWidth));
      const int s = static_cast<int>(
          std::lround(kMaxPercent - kMaxPercent * y / kAreaHeight));
      const Channels c = FromHsv(std::clamp(h, 0, kMaxHue),
                                 std::clamp(s, 0, kMaxPercent), kMaxPercent);
      pixels.push_back((static_cast<std::uint32_t>(c.r) << 16) |
                       (static_cast<std::uint32_t>(c.g) << 8) |
                       static_cast<std::uint32_t>(c.b));
    }
  }
  return pixels;
}

}  // namespace solibre::toolkit::detail
