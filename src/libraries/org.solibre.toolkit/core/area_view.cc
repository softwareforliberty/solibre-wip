#include "area_view.h"

#include <cstddef>
#include <memory>
#include <optional>

#include "drawing/glyphs.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/area_lines.h"
#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

void AreaView::SetFont(display::FontId font) {
  if (font != font_) {
    font_ = font;
    area_.reset();
  }
}

void AreaView::SetViewport(double width, double height,
                           std::size_t top_paragraph, double top_y) {
  width_ = width;
  height_ = height;
  top_paragraph_ = top_paragraph;
  top_y_ = top_y;
}

std::optional<std::size_t> AreaView::BoundaryAt(
    const display::scene::TextRope &text, std::size_t paragraph, double x,
    double y) {
  display::AreaLayout *area = Layout();
  if (area == nullptr) {
    return std::nullopt;
  }
  display::AreaLayoutLines lines(*area, text);
  return lines.BoundaryAt({x, lines.PlaceOf(paragraph).top + y});
}

std::unique_ptr<display::AreaLines> AreaView::Lines(
    const display::scene::TextRope &text) {
  display::AreaLayout *area = Layout();
  if (area == nullptr) {
    return nullptr;
  }
  return std::make_unique<display::AreaLayoutLines>(*area, text);
}

double AreaView::Scale() const { return layouts_->Scale(); }

double AreaView::ViewTop(const display::scene::TextRope &text) {
  return Top(text).value_or(0);
}

std::optional<double> AreaView::Top(const display::scene::TextRope &text) {
  display::AreaLayout *area = Layout();
  if (area == nullptr) {
    return std::nullopt;
  }
  display::AreaLayoutLines lines(*area, text);
  return lines.PlaceOf(top_paragraph_).top + top_y_;
}

display::AreaLayout *AreaView::Layout() {
  if (!layouts_->Ready()) {
    area_.reset();
    return nullptr;
  }
  if (area_ == nullptr || generation_ != layouts_->Generation()) {
    area_ = std::make_unique<display::AreaLayout>(
        layouts_->Layouter(), layouts_->Unicode(), font_, width_);
    generation_ = layouts_->Generation();
    laid_width_ = width_;
  } else if (laid_width_ != width_) {
    area_->SetWidth(width_);
    laid_width_ = width_;
  }
  return area_.get();
}

}  // namespace solibre::toolkit::detail
