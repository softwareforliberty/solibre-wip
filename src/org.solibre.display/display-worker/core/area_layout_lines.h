// `AreaLayout` as the `AreaLines` of a given rope: each call lays out the
// span it reads, if need be. Holds the layout and the rope by reference, so
// it lives no longer than a call's use of them. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_LINES_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_LINES_H_

#include <cstddef>
#include <optional>
#include <utility>

#include "area_layout.h"
#include "area_lines.h"
#include "drawing/geometry.h"
#include "scene/text_rope.h"

namespace solibre::display {

class AreaLayoutLines final : public AreaLines {
 public:
  /// The lines of `text` as `layout` lays them; both outlive this.
  AreaLayoutLines(AreaLayout &layout, const scene::TextRope &text)
      : layout_(&layout), text_(&text) {}

  [[nodiscard]] std::size_t BoundaryAt(const PointF &at) override;
  [[nodiscard]] std::size_t GraphemeAt(const PointF &at) override;
  [[nodiscard]] LinePlace PlaceOf(std::size_t byte) override;
  [[nodiscard]] std::optional<std::size_t> Above(std::size_t byte,
                                                 double x) override;
  [[nodiscard]] std::optional<std::size_t> Below(std::size_t byte,
                                                 double x) override;
  [[nodiscard]] std::size_t Before(std::size_t byte) override;
  [[nodiscard]] std::size_t After(std::size_t byte) override;
  [[nodiscard]] std::size_t WordBefore(std::size_t byte) override;
  [[nodiscard]] std::size_t WordAfter(std::size_t byte) override;
  [[nodiscard]] std::pair<std::size_t, std::size_t> SegmentAt(
      std::size_t byte) override;
  [[nodiscard]] std::pair<std::size_t, std::size_t> ParagraphAround(
      std::size_t byte) override;
  [[nodiscard]] std::size_t Size() override { return text_->Size(); }
  [[nodiscard]] double ContentHeight() override {
    return layout_->ContentHeight(*text_);
  }

 private:
  AreaLayout *layout_;
  const scene::TextRope *text_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_LINES_H_
