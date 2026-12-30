// A font face loaded with FreeType, shaped with HarfBuzz and rendered.
#include "shaper.h"

#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/fttypes.h>
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/values.h"

namespace solibre::gui_check {
namespace {

constexpr FT_UInt kPixelsPerEm = 16;

struct LibraryDeleter {
  void operator()(FT_LibraryRec_ *library) const { FT_Done_FreeType(library); }
};
struct FaceDeleter {
  void operator()(FT_FaceRec_ *face) const { FT_Done_Face(face); }
};
struct FontDeleter {
  void operator()(hb_font_t *font) const { hb_font_destroy(font); }
};
struct BufferDeleter {
  void operator()(hb_buffer_t *buffer) const { hb_buffer_destroy(buffer); }
};

}  // namespace

// The members are destroyed in reverse order: the HarfBuzz font, which holds
// the face, then the face, then the library it belongs to.
struct Face::Impl {
  std::unique_ptr<FT_LibraryRec_, LibraryDeleter> library;
  std::unique_ptr<FT_FaceRec_, FaceDeleter> face;
  std::unique_ptr<hb_font_t, FontDeleter> font;
};

Face::Face(Passkey /*key*/) : impl_(std::make_unique<Impl>()) {}

Face::~Face() = default;

std::expected<std::unique_ptr<Face>, std::string> Face::Load(
    const std::string &path) {
  auto loaded = std::make_unique<Face>(Passkey{});
  Impl &impl = *loaded->impl_;
  FT_Library library = nullptr;
  FT_Error error = FT_Init_FreeType(&library);
  impl.library.reset(library);
  FT_Face face = nullptr;
  if (error == 0) {
    error = FT_New_Face(library, path.c_str(), 0, &face);
    impl.face.reset(face);
  }
  if (error == 0) {
    error = FT_Set_Pixel_Sizes(face, 0, kPixelsPerEm);
  }
  if (error != 0) {
    return std::unexpected(path + ": " + FT_Error_String(error));
  }
  impl.font.reset(hb_ft_font_create_referenced(face));
  hb_ft_font_set_load_flags(impl.font.get(), FT_LOAD_NO_HINTING);
  return loaded;
}

std::vector<Glyph> Face::Shape(std::string_view text) const {
  const std::unique_ptr<hb_buffer_t, BufferDeleter> buffer(hb_buffer_create());
  const auto size = static_cast<int>(text.size());
  hb_buffer_add_utf8(buffer.get(), text.data(), size, 0, size);
  hb_buffer_guess_segment_properties(buffer.get());
  hb_shape(impl_->font.get(), buffer.get(), nullptr, 0);
  unsigned count = 0;
  const std::span<const hb_glyph_info_t> infos(
      hb_buffer_get_glyph_infos(buffer.get(), &count), count);
  const std::span<const hb_glyph_position_t> positions(
      hb_buffer_get_glyph_positions(buffer.get(), &count), count);
  std::vector<Glyph> glyphs;
  glyphs.reserve(count);
  for (std::size_t index = 0; index < count; ++index) {
    glyphs.push_back({.id = infos[index].codepoint,
                      .cluster = infos[index].cluster,
                      .x_advance = positions[index].x_advance,
                      .y_advance = positions[index].y_advance,
                      .x_offset = positions[index].x_offset,
                      .y_offset = positions[index].y_offset});
  }
  return glyphs;
}

bool Face::RenderHasInk(char32_t character) const {
  FT_Face face = impl_->face.get();
  const FT_UInt index = FT_Get_Char_Index(face, character);
  if (FT_Load_Glyph(face, index, FT_LOAD_RENDER) != 0) {
    return false;
  }
  const FT_Bitmap &bitmap = face->glyph->bitmap;
  const auto pitch = static_cast<std::size_t>(std::abs(bitmap.pitch));
  const std::span<const unsigned char> pixels(bitmap.buffer,
                                              bitmap.rows * pitch);
  return std::ranges::any_of(pixels,
                             [](unsigned char pixel) { return pixel != 0; });
}

}  // namespace solibre::gui_check
