// The boxes a slider is drawn with, and the line of its tick marks
// (slider-follow-ups R11 to R14).
#ifndef SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_
#define SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_

#include <memory>
#include <utility>

#include <solibre/toolkit/widget.h>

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

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_SLIDER_TICKS_H_
