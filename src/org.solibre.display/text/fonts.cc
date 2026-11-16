#include "fonts.h"

#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/ftmm.h>
#include <freetype/fttypes.h>
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

namespace solibre::display {
namespace {

// FreeType measures sizes and positions in 64ths of a pixel.
constexpr double kSubpixels = 64.0;
// The 16.16 fixed point of the axes' coordinates.
constexpr double kFixed = 65536.0;
// The resolution that makes a point a pixel.
constexpr FT_UInt kResolution = 72;
// The tag of the weight axis, "wght".
constexpr FT_ULong kWeightAxis = 0x77676874;
// Unhinted, and rendered to 256 levels of coverage.
constexpr std::int32_t kLoadFlags = FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP;

using Library = std::unique_ptr<FT_LibraryRec_, decltype(&FT_Done_FreeType)>;
using Face = std::unique_ptr<FT_FaceRec_, decltype(&FT_Done_Face)>;
using HbFont = std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)>;
using HbBuffer = std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)>;

std::string Reason(FT_Error error) {
  const char *text = FT_Error_String(error);
  return text != nullptr ? text : "unknown error";
}

// Sets the weight axis of a variable face, within the axis' range.
void SetWeight(FT_Library library, FT_Face face, double weight) {
  if (!FT_HAS_MULTIPLE_MASTERS(face)) {
    return;
  }
  FT_MM_Var *variations = nullptr;
  if (FT_Get_MM_Var(face, &variations) != 0 || variations == nullptr) {
    return;
  }
  std::vector<FT_Fixed> coordinates;
  const std::span<const FT_Var_Axis> axes(variations->axis,
                                          variations->num_axis);
  for (const FT_Var_Axis &axis : axes) {
    FT_Fixed value = axis.def;
    if (axis.tag == kWeightAxis) {
      value = std::clamp(static_cast<FT_Fixed>(std::lround(weight * kFixed)),
                         axis.minimum, axis.maximum);
    }
    coordinates.push_back(value);
  }
  FT_Set_Var_Design_Coordinates(face, static_cast<FT_UInt>(coordinates.size()),
                                coordinates.data());
  FT_Done_MM_Var(library, variations);
}

}  // namespace

// What is behind a `Fonts`: the library, which outlives its faces, and for
// each role its face, its HarfBuzz font, and the masks made so far, indexed
// by glyph id.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain state that `Fonts` alone reads.
struct Fonts::Impl {
  struct Role {
    Face face{nullptr, FT_Done_Face};
    HbFont font{nullptr, hb_font_destroy};
    std::vector<std::shared_ptr<const GlyphMask>> masks;
  };

  Library library{nullptr, FT_Done_FreeType};
  HbBuffer buffer{nullptr, hb_buffer_destroy};
  std::array<Role, kFontRoleNames.size()> roles;
  std::shared_ptr<const GlyphMask> empty = std::make_shared<GlyphMask>();

  // The mask of glyph `glyph` of `role`, made the first time it is asked.
  std::shared_ptr<const GlyphMask> MaskOf(Role &role,
                                          hb_codepoint_t glyph) const {
    if (glyph >= role.masks.size()) {
      glyph = 0;
    }
    std::shared_ptr<const GlyphMask> &held = role.masks.at(glyph);
    if (held == nullptr) {
      held = Render(*role.face, glyph);
    }
    return held;
  }

  std::shared_ptr<const GlyphMask> Render(FT_FaceRec_ &face,
                                          hb_codepoint_t glyph) const {
    if (FT_Load_Glyph(&face, glyph, kLoadFlags) != 0 ||
        FT_Render_Glyph(face.glyph, FT_RENDER_MODE_NORMAL) != 0) {
      return empty;
    }
    const FT_Bitmap &bitmap = face.glyph->bitmap;
    if (bitmap.width == 0 || bitmap.rows == 0 ||
        bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) {
      return empty;
    }
    auto mask = std::make_shared<GlyphMask>();
    mask->width = static_cast<int>(bitmap.width);
    mask->height = static_cast<int>(bitmap.rows);
    mask->bearing_x = face.glyph->bitmap_left;
    mask->bearing_y = face.glyph->bitmap_top;
    const auto pitch = static_cast<std::size_t>(std::abs(bitmap.pitch));
    const std::span<const unsigned char> rows(bitmap.buffer,
                                              pitch * bitmap.rows);
    mask->coverage.reserve(static_cast<std::size_t>(bitmap.width) *
                           bitmap.rows);
    for (unsigned int y = 0; y < bitmap.rows; ++y) {
      const auto row = rows.subspan(y * pitch, bitmap.width);
      mask->coverage.insert(mask->coverage.end(), row.begin(), row.end());
    }
    return mask;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Fonts::Fonts(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Fonts::Fonts(Fonts &&other) noexcept : impl_(std::move(other.impl_)) {}
Fonts &Fonts::operator=(Fonts &&other) noexcept {
  impl_ = std::move(other.impl_);
  return *this;
}
Fonts::~Fonts() = default;

std::expected<Fonts, FontError> Fonts::Load(
    const std::array<FontToken, kFontRoleNames.size()> &fonts, double scale,
    const FontLocator &locator) {
  auto impl = std::make_unique<Impl>();
  FT_Library library = nullptr;
  if (const FT_Error error = FT_Init_FreeType(&library); error != 0) {
    return std::unexpected(FontError{"", "", Reason(error)});
  }
  impl->library.reset(library);
  impl->buffer.reset(hb_buffer_create());
  for (std::size_t i = 0; i < fonts.size(); ++i) {
    const FontToken &token = fonts.at(i);
    const std::string path = locator(token.ref);
    FT_Face face = nullptr;
    if (const FT_Error error = FT_New_Face(library, path.c_str(), 0, &face);
        error != 0) {
      return std::unexpected(FontError{token.name, path, Reason(error)});
    }
    Impl::Role &role = impl->roles.at(i);
    role.face.reset(face);
    if (const FT_Error error = FT_Set_Char_Size(
            face, 0, std::lround(token.size * scale * kSubpixels), kResolution,
            kResolution);
        error != 0) {
      return std::unexpected(FontError{token.name, path, Reason(error)});
    }
    SetWeight(library, face, token.weight);
    role.font.reset(hb_ft_font_create_referenced(face));
    hb_ft_font_set_load_flags(role.font.get(), kLoadFlags);
    role.masks.resize(static_cast<std::size_t>(face->num_glyphs));
  }
  return Fonts(std::move(impl));
}

GlyphRun Fonts::Shape(FontRole role_name, std::string_view text) {
  Impl::Role &role = impl_->roles.at(IndexOf(role_name));
  GlyphRun run;
  const FT_Size_Metrics &metrics = role.face->size->metrics;
  run.ascender = static_cast<double>(metrics.ascender) / kSubpixels;
  run.descender = static_cast<double>(metrics.descender) / kSubpixels;
  hb_buffer_t *buffer = impl_->buffer.get();
  hb_buffer_clear_contents(buffer);
  hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0,
                     static_cast<int>(text.size()));
  hb_buffer_guess_segment_properties(buffer);
  hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
  hb_shape(role.font.get(), buffer, nullptr, 0);
  unsigned int count = 0;
  const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(buffer, &count);
  const hb_glyph_position_t *position =
      hb_buffer_get_glyph_positions(buffer, &count);
  const std::span<const hb_glyph_info_t> infos(info, count);
  const std::span<const hb_glyph_position_t> positions(position, count);
  double pen = 0;
  for (std::size_t i = 0; i < infos.size(); ++i) {
    const hb_glyph_position_t &at = positions[i];
    run.glyphs.push_back({impl_->MaskOf(role, infos[i].codepoint),
                          pen + (static_cast<double>(at.x_offset) / kSubpixels),
                          -static_cast<double>(at.y_offset) / kSubpixels});
    pen += static_cast<double>(at.x_advance) / kSubpixels;
  }
  run.advance = pen;
  return run;
}

}  // namespace solibre::display
