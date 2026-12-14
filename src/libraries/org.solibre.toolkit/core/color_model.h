// The picker's color (image-editor R14): R, G, B with its own H, S and V,
// kept so that a color without hue or saturation doesn't forget them. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_COLOR_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_COLOR_MODEL_H_

#include <cstdint>
#include <vector>

namespace solibre::toolkit::detail {

/// The hue/saturation area's size in units (Colors window).
inline constexpr int kAreaWidth = 232;
inline constexpr int kAreaHeight = 160;

/// The greatest hue, and the greatest saturation and value.
inline constexpr int kMaxHue = 360;
inline constexpr int kMaxPercent = 100;

/// Hue and saturation.
struct HueSaturation {
  int hue = 0;
  int saturation = 0;
  bool operator==(const HueSaturation &) const = default;
};

class PickerColor {
 public:
  /// Black, with hue, saturation and value 0.
  PickerColor() = default;

  /// Sets R, G and B, and H, S and V from them, rounded, but keeps H while S
  /// or V is 0, and S while V is 0.
  void SetRgb(int r, int g, int b);
  /// Sets H (0 to 360), S and V (0 to 100), clamped, and R, G and B from
  /// them, each rounded to the nearest integer.
  void SetHsv(int h, int s, int v);

  [[nodiscard]] int R() const { return r_; }
  [[nodiscard]] int G() const { return g_; }
  [[nodiscard]] int B() const { return b_; }
  [[nodiscard]] int H() const { return h_; }
  [[nodiscard]] int S() const { return s_; }
  [[nodiscard]] int V() const { return v_; }

 private:
  int r_ = 0;
  int g_ = 0;
  int b_ = 0;
  int h_ = 0;
  int s_ = 0;
  int v_ = 0;
};

/// The hue and saturation at the place (`x`, `y`) in units from the area's
/// top left: H is round(360 x / 232) and S round(100 - 100 y / 160), each
/// clamped to its range.
[[nodiscard]] HueSaturation HueSaturationAt(int x, int y);

/// The area's pixels at `scale`, as opaque `0x00RRGGBB` row by row: hue from
/// 0 at the left to 360 at the right, saturation from 100 at the top to 0 at
/// the bottom, at value 100.
[[nodiscard]] std::vector<std::uint32_t> AreaPixels(int scale);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_COLOR_MODEL_H_
