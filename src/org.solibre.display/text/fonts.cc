#include "fonts.h"

#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/ftmm.h>
#include <freetype/fttypes.h>
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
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

// What is behind a `Fonts`: the library, which outlives its faces, the face
// opened up front for each file, and for each token its sized face, its
// HarfBuzz font, and the masks made so far, indexed by glyph id. The sized
// faces are made the first time their token shapes text.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain state that `Fonts` alone reads.
struct Fonts::Impl {
  struct Token {
    FontToken spec;
    /// The place of the token's file in `FontFiles`.
    std::size_t file = 0;
    bool made = false;
    Face face{nullptr, FT_Done_Face};
    HbFont font{nullptr, hb_font_destroy};
    std::vector<std::shared_ptr<const GlyphMask>> masks;
  };

  Library library{nullptr, FT_Done_FreeType};
  HbBuffer buffer{nullptr, hb_buffer_destroy};
  double scale = 1;
  /// The files' bytes, which the source keeps, and the face of each, which
  /// proved FreeType can load it.
  std::vector<std::span<const std::uint8_t>> bytes;
  std::vector<Face> opened;
  /// By `FontId`.
  std::vector<Token> tokens;
  std::shared_ptr<const GlyphMask> empty = std::make_shared<GlyphMask>();

  // The token's sized face, made from its file's bytes the first time it is
  // asked, or nothing when `font` names no token or the face can't be made.
  Token *Ready(FontId font) {
    if (font >= tokens.size()) {
      return nullptr;
    }
    Token &token = tokens.at(font);
    if (!token.made && !Make(token)) {
      return nullptr;
    }
    return &token;
  }

  bool Make(Token &token) {
    const std::span<const std::uint8_t> file = bytes.at(token.file);
    FT_Face face = nullptr;
    if (FT_New_Memory_Face(library.get(), file.data(),
                           static_cast<FT_Long>(file.size()), 0, &face) != 0) {
      return false;
    }
    token.face.reset(face);
    if (FT_Set_Char_Size(face, 0,
                         std::lround(token.spec.size * scale * kSubpixels),
                         kResolution, kResolution) != 0) {
      return false;
    }
    SetWeight(library.get(), face, token.spec.weight);
    token.font.reset(hb_ft_font_create_referenced(face));
    hb_ft_font_set_load_flags(token.font.get(), kLoadFlags);
    token.masks.resize(static_cast<std::size_t>(face->num_glyphs));
    token.made = true;
    return true;
  }

  // The mask of glyph `glyph` of `token`, made the first time it is asked.
  std::shared_ptr<const GlyphMask> MaskOf(Token &token,
                                          hb_codepoint_t glyph) const {
    if (glyph >= token.masks.size()) {
      glyph = 0;
    }
    std::shared_ptr<const GlyphMask> &held = token.masks.at(glyph);
    if (held == nullptr) {
      held = Render(*token.face, glyph);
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

namespace {

// The first token the file names, in the order the theme's file names them.
std::string FirstTokenOf(const Theme &theme, const FontRef &file) {
  for (const std::string &name : theme.font_order) {
    const FontRef &ref = theme.fonts.at(name).ref;
    if (ref.bundle == file.bundle && ref.file == file.file) {
      return name;
    }
  }
  return {};
}

// The place of the file in the list, which holds every file a token names.
std::size_t IndexOf(const std::vector<FontRef> &files, const FontRef &file) {
  std::size_t index = 0;
  while (index < files.size() && !(files.at(index).bundle == file.bundle &&
                                   files.at(index).file == file.file)) {
    ++index;
  }
  return index;
}

}  // namespace

std::expected<Fonts, FontError> Fonts::Load(const Theme &theme, double scale,
                                            FontSource &source) {
  auto impl = std::make_unique<Impl>();
  FT_Library library = nullptr;
  if (const FT_Error error = FT_Init_FreeType(&library); error != 0) {
    return std::unexpected(FontError{"", "", Reason(error)});
  }
  impl->library.reset(library);
  impl->buffer.reset(hb_buffer_create());
  impl->scale = scale;
  const std::vector<FontRef> files = FontFiles(theme);
  for (std::size_t i = 0; i < files.size(); ++i) {
    const std::span<const std::uint8_t> bytes = source.Bytes(i);
    FT_Face face = nullptr;
    if (const FT_Error error =
            FT_New_Memory_Face(library, bytes.data(),
                               static_cast<FT_Long>(bytes.size()), 0, &face);
        error != 0) {
      return std::unexpected(FontError{FirstTokenOf(theme, files.at(i)),
                                       source.Describe(i), Reason(error)});
    }
    impl->bytes.push_back(bytes);
    impl->opened.emplace_back(face, FT_Done_Face);
  }
  for (const auto &[name, token] : theme.fonts) {
    Impl::Token made;
    made.spec = token;
    made.file = IndexOf(files, token.ref);
    impl->tokens.push_back(std::move(made));
  }
  return Fonts(std::move(impl));
}

GlyphRun Fonts::Shape(FontId font, std::string_view text) {
  Impl::Token *token = impl_->Ready(font);
  GlyphRun run;
  if (token == nullptr) {
    return run;
  }
  const FT_Size_Metrics &metrics = token->face->size->metrics;
  run.ascender = static_cast<double>(metrics.ascender) / kSubpixels;
  run.descender = static_cast<double>(metrics.descender) / kSubpixels;
  hb_buffer_t *buffer = impl_->buffer.get();
  hb_buffer_clear_contents(buffer);
  hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0,
                     static_cast<int>(text.size()));
  hb_buffer_guess_segment_properties(buffer);
  hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
  hb_shape(token->font.get(), buffer, nullptr, 0);
  unsigned int count = 0;
  const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(buffer, &count);
  const hb_glyph_position_t *position =
      hb_buffer_get_glyph_positions(buffer, &count);
  const std::span<const hb_glyph_info_t> infos(info, count);
  const std::span<const hb_glyph_position_t> positions(position, count);
  double pen = 0;
  for (std::size_t i = 0; i < infos.size(); ++i) {
    const hb_glyph_position_t &at = positions[i];
    run.glyphs.push_back({impl_->MaskOf(*token, infos[i].codepoint),
                          pen + (static_cast<double>(at.x_offset) / kSubpixels),
                          -static_cast<double>(at.y_offset) / kSubpixels});
    pen += static_cast<double>(at.x_advance) / kSubpixels;
  }
  run.advance = pen;
  return run;
}

}  // namespace solibre::display
