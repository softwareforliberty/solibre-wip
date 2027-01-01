// The boxes a slider is drawn with, and the line of its tick marks
// (slider-follow-ups R11 to R14).
#ifndef SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_
#define SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_

#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/widget.h>

#include "core/looks.h"
#include "core/tick_layout.h"
#include "core/widget_node.h"

namespace solibre::toolkit::detail {

// A box of a slider's, which the slider alone reaches.
class SliderPart final : public Widget {
 public:
  explicit SliderPart(Properties look)
      : Widget(std::make_unique<WidgetNode>(Kind::kBox, std::move(look))) {}
  SliderPart(const SliderPart &) = delete;
  SliderPart &operator=(const SliderPart &) = delete;
  SliderPart(SliderPart &&) = delete;
  SliderPart &operator=(SliderPart &&) = delete;
  ~SliderPart() override = default;

  using Widget::Node;
};

// The line of a slider's tick marks, built outside any window: a cell for the
// room before the first mark and one for each mark, in the order of the line,
// which the cells' grow factors share as the knob's spaces share it.
class TickLine {
 public:
  TickLine(Axis axis, const TickLook &look, double knob_size,
           std::vector<ShownMark> shown);

  [[nodiscard]] SliderPart &Box() const { return *line_; }

  // Whether the line already shows `shown` as `look` draws them.
  [[nodiscard]] bool Shows(const TickLook &look,
                           const std::vector<ShownMark> &shown) const;

 private:
  TickLook look_;
  std::vector<ShownMark> shown_;
  // The line before its cells, and they before their marks, so that each part
  // goes before what holds it.
  std::unique_ptr<SliderPart> line_;
  std::vector<std::unique_ptr<SliderPart>> cells_;
  std::vector<std::unique_ptr<SliderPart>> marks_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_
