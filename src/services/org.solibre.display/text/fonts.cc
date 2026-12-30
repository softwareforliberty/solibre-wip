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
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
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
// opened up front for each file, each token's file, each fallback's file, and
// the faces made so far, one for each (file, size, weight) that some text has
// asked for, with its HarfBuzz font and the masks made so far, indexed by
// glyph id. A face is made the first time text is shaped in it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain state that `Fonts` alone reads.
struct Fonts::Impl {
  // The face of one file at one size and weight, whichever token or fallback
  // asked for it.
  struct Sized {
    Face face{nullptr, FT_Done_Face};
    HbFont font{nullptr, hb_font_destroy};
    /// A face with colour glyph tables: HarfBuzz's advances and no masks.
    bool colour = false;
    std::vector<std::shared_ptr<const GlyphMask>> masks;
  };
  using Key = std::tuple<std::size_t, double, double>;

  struct Token {
    FontToken spec;
    /// The place of the token's file in `FontFiles`.
    std::size_t file = 0;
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
  /// The place in `FontFiles` of each fallback's file.
  std::vector<std::size_t> fallback_files;
  std::map<Key, Sized> sized;
  std::shared_ptr<const GlyphMask> empty = std::make_shared<GlyphMask>();

  // The place in `FontFiles` of the face's file, or nothing when the face
  // names no token or no fallback.
  [[nodiscard]] std::optional<std::size_t> FileOf(const FaceRef &face) const {
    if (face.token >= tokens.size()) {
      return std::nullopt;
    }
    if (!face.fallback) {
      return tokens.at(face.token).file;
    }
    if (*face.fallback >= fallback_files.size()) {
      return std::nullopt;
    }
    return fallback_files.at(*face.fallback);
  }

  // The face at its token's size and weight, made from its file's bytes the
  // first time it is asked, or nothing when `face` names no font or the face
  // can't be made.
  Sized *Ready(const FaceRef &face) {
    const std::optional<std::size_t> file = FileOf(face);
    if (!file) {
      return nullptr;
    }
    const FontToken &spec = tokens.at(face.token).spec;
    const Key key{*file, spec.size, spec.weight};
    if (const auto found = sized.find(key); found != sized.end()) {
      return found->second.face != nullptr ? &found->second : nullptr;
    }
    Sized &made = sized[key];
    return Make(made, *file, spec) ? &made : nullptr;
  }

  bool Make(Sized &made, std::size_t file, const FontToken &spec) {
    const std::span<const std::uint8_t> data = bytes.at(file);
    FT_Face face = nullptr;
    if (FT_New_Memory_Face(library.get(), data.data(),
                           static_cast<FT_Long>(data.size()), 0, &face) != 0) {
      return false;
    }
    Face owned(face, FT_Done_Face);
    if (FT_Set_Char_Size(face, 0, std::lround(spec.size * scale * kSubpixels),
                         kResolution, kResolution) != 0) {
      return false;
    }
    SetWeight(library.get(), face, spec.weight);
    made.font.reset(hb_ft_font_create_referenced(face));
    hb_ft_font_set_load_flags(made.font.get(), kLoadFlags);
    made.colour = FT_HAS_COLOR(face);
    made.masks.resize(static_cast<std::size_t>(face->num_glyphs));
    made.face = std::move(owned);
    return true;
  }

  // The mask of glyph `glyph` of `face`, made the first time it is asked, and
  // none for a colour face's.
  std::shared_ptr<const GlyphMask> MaskOf(Sized &face,
                                          hb_codepoint_t glyph) const {
    if (face.colour) {
      return empty;
    }
    if (glyph >= face.masks.size()) {
      glyph = 0;
    }
    std::shared_ptr<const GlyphMask> &held = face.masks.at(glyph);
    if (held == nullptr) {
      held = Render(*face.face, glyph);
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

// The first token the file names, in the order the theme's file names them;
// when only a fallback names it, `fallback <n>`, `n` from 1.
std::string FirstTokenOf(const Theme &theme, const FontRef &file) {
  for (const std::string &name : theme.font_order) {
    const FontRef &ref = theme.fonts.at(name).ref;
    if (ref.bundle == file.bundle && ref.file == file.file) {
      return name;
    }
  }
  for (std::size_t i = 0; i < theme.fallbacks.size(); ++i) {
    const FontRef &ref = theme.fallbacks.at(i);
    if (ref.bundle == file.bundle && ref.file == file.file) {
      return "fallback " + std::to_string(i + 1);
    }
  }
  return {};
}

// The place of the file in the list, which holds every file a token or a
// fallback names.
std::size_t IndexOf(const std::vector<FontRef> &files, const FontRef &file) {
  const auto found = std::ranges::find_if(files, [&file](const FontRef &other) {
    return other.bundle == file.bundle && other.file == file.file;
  });
  return static_cast<std::size_t>(found - files.begin());
}

// The metrics of a sized face, in pixels.
FontMetrics MetricsOf(const FT_Size_Metrics &metrics) {
  return {.ascender = static_cast<double>(metrics.ascender) / kSubpixels,
          .descender = static_cast<double>(metrics.descender) / kSubpixels};
}

// What HarfBuzz made of a buffer: the glyphs and where they go.
struct ShapedBuffer {
  std::span<const hb_glyph_info_t> infos;
  std::span<const hb_glyph_position_t> positions;
};

// Shapes the buffer with the font, and gives the glyphs it holds.
ShapedBuffer ShapeBuffer(hb_buffer_t *buffer, hb_font_t *font) {
  hb_shape(font, buffer, nullptr, 0);
  unsigned int count = 0;
  const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(buffer, &count);
  const hb_glyph_position_t *position =
      hb_buffer_get_glyph_positions(buffer, &count);
  return {.infos = {info, count}, .positions = {position, count}};
}

}  // namespace

std::expected<Fonts, FontError> Fonts::Load(const Theme &theme, double scale,
                                            FontSource &source) {
  auto impl = std::make_unique<Impl>();
  FT_Library library = nullptr;
  if (const FT_Error error = FT_Init_FreeType(&library); error != 0) {
    return std::unexpected(
        FontError{.token = "", .path = "", .reason = Reason(error)});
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
      return std::unexpected(
          FontError{.token = FirstTokenOf(theme, files.at(i)),
                    .path = source.Describe(i),
                    .reason = Reason(error)});
    }
    impl->bytes.push_back(bytes);
    impl->opened.emplace_back(face, FT_Done_Face);
  }
  for (const auto &[name, token] : theme.fonts) {
    impl->tokens.push_back({.spec = token, .file = IndexOf(files, token.ref)});
  }
  for (const FontRef &fallback : theme.fallbacks) {
    impl->fallback_files.push_back(IndexOf(files, fallback));
  }
  return Fonts(std::move(impl));
}

std::size_t Fonts::FallbackCount() const {
  return impl_->fallback_files.size();
}

bool Fonts::Covers(FaceRef face, char32_t code_point) {
  const std::optional<std::size_t> file = impl_->FileOf(face);
  return file && FT_Get_Char_Index(impl_->opened.at(*file).get(),
                                   static_cast<FT_ULong>(code_point)) != 0;
}

FontMetrics Fonts::Metrics(FontId font) {
  const Impl::Sized *face =
      impl_->Ready({.token = font, .fallback = std::nullopt});
  return face == nullptr ? FontMetrics{} : MetricsOf(face->face->size->metrics);
}

GlyphRun Fonts::Shape(FontId font, std::string_view text) {
  Impl::Sized *face = impl_->Ready({.token = font, .fallback = std::nullopt});
  GlyphRun run;
  if (face == nullptr) {
    return run;
  }
  const FontMetrics metrics = MetricsOf(face->face->size->metrics);
  run.ascender = metrics.ascender;
  run.descender = metrics.descender;
  hb_buffer_t *buffer = impl_->buffer.get();
  hb_buffer_clear_contents(buffer);
  hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0,
                     static_cast<int>(text.size()));
  hb_buffer_guess_segment_properties(buffer);
  hb_buffer_set_direction(buffer, HB_DIRECTION_LTR);
  const ShapedBuffer shaped = ShapeBuffer(buffer, face->font.get());
  const auto &[infos, positions] = shaped;
  double pen = 0;
  for (std::size_t i = 0; i < infos.size(); ++i) {
    const hb_glyph_position_t &at = positions[i];
    run.glyphs.push_back(
        {.mask = impl_->MaskOf(*face, infos[i].codepoint),
         .x = pen + (static_cast<double>(at.x_offset) / kSubpixels),
         .y = -static_cast<double>(at.y_offset) / kSubpixels});
    pen += static_cast<double>(at.x_advance) / kSubpixels;
  }
  run.advance = pen;
  return run;
}

ShapedRun Fonts::ShapeRun(FaceRef face, std::string_view text,
                          Direction direction, Script script) {
  Impl::Sized *sized = impl_->Ready(face);
  ShapedRun run;
  if (sized == nullptr || text.empty()) {
    return run;
  }
  hb_buffer_t *buffer = impl_->buffer.get();
  hb_buffer_clear_contents(buffer);
  hb_buffer_add_utf8(buffer, text.data(), static_cast<int>(text.size()), 0,
                     static_cast<int>(text.size()));
  hb_buffer_set_direction(buffer, direction == Direction::kRightToLeft
                                      ? HB_DIRECTION_RTL
                                      : HB_DIRECTION_LTR);
  if (script != 0) {
    hb_buffer_set_script(buffer, hb_script_from_iso15924_tag(script));
  }
  hb_buffer_guess_segment_properties(buffer);
  const ShapedBuffer shaped = ShapeBuffer(buffer, sized->font.get());
  const auto &[infos, positions] = shaped;
  for (std::size_t i = 0; i < infos.size(); ++i) {
    const hb_glyph_position_t &at = positions[i];
    const double advance = static_cast<double>(at.x_advance) / kSubpixels;
    run.glyphs.push_back(
        {.mask = impl_->MaskOf(*sized, infos[i].codepoint),
         .x_offset = static_cast<double>(at.x_offset) / kSubpixels,
         .y_offset = -static_cast<double>(at.y_offset) / kSubpixels,
         .advance = advance,
         .cluster = infos[i].cluster});
    run.advance += advance;
  }
  return run;
}

}  // namespace solibre::display
