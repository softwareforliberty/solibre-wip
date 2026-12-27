// What the toolkit knows of how the worker shows an area (file-tracking R40,
// R44): its shown size and the paragraph at its top, as the worker's
// `text-viewport` says, and a layout of the text it places a press by. A
// press names a paragraph by its start and a point within it, so no y in the
// whole text, which each side only estimates, crosses. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_VIEW_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_VIEW_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "drawing/glyphs.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/text_rope.h"
#include "text_input.h"
#include "text_layouts.h"

namespace solibre::toolkit::detail {

class AreaView final : public AreaGeometry {
 public:
  /// A view whose layout is made by `layouts` in `font`, which outlive it.
  AreaView(TextLayouts &layouts, display::FontId font)
      : layouts_(&layouts), font_(font) {}

  /// The area's geometry for its editor (`AreaGeometry`): the lines of
  /// `text` as the layout makes them, null before it is made; the scale of
  /// the layouts; the shown height and the top of the shown content (0 before
  /// a layout is made).
  [[nodiscard]] std::unique_ptr<display::AreaLines> Lines(
      const display::scene::TextRope &text) override;
  [[nodiscard]] double Scale() const override;
  [[nodiscard]] double ViewHeight() const override { return height_; }
  [[nodiscard]] double ViewTop(const display::scene::TextRope &text) override;

  /// The font the area is laid out in, which the theme names once its layout
  /// is made; a layout of another font is made anew.
  void SetFont(display::FontId font);

  /// The worker's `text-viewport`: the shown size and the top shown
  /// paragraph and the y within it.
  void SetViewport(double width, double height, std::size_t top_paragraph,
                   double top_y);

  [[nodiscard]] double Width() const { return width_; }
  [[nodiscard]] double Height() const { return height_; }
  [[nodiscard]] std::size_t TopParagraph() const { return top_paragraph_; }
  [[nodiscard]] double TopY() const { return top_y_; }

  /// The byte of `text` nearest the point `(x, y)` within the paragraph
  /// that starts at byte `paragraph`; none when no layout is made yet.
  [[nodiscard]] std::optional<std::size_t> BoundaryAt(
      const display::scene::TextRope &text, std::size_t paragraph, double x,
      double y);

  /// The top of the content that the worker shows, in the layout's own
  /// units; none when no layout is made yet.
  [[nodiscard]] std::optional<double> Top(const display::scene::TextRope &text);

  /// Whether a layout of the text is held, which a new theme or scale, or a
  /// new width, makes anew.
  [[nodiscard]] bool HasLayout() const { return area_ != nullptr; }

 private:
  /// The layout, made again when the layouts' generation or the width
  /// changed; null when `layouts_` has none.
  display::AreaLayout *Layout();

  TextLayouts *layouts_;
  display::FontId font_;
  double width_ = 0;
  double height_ = 0;
  std::size_t top_paragraph_ = 0;
  double top_y_ = 0;
  std::unique_ptr<display::AreaLayout> area_;
  std::uint64_t generation_ = 0;
  double laid_width_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_VIEW_H_
