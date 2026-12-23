// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/separator.h>

#include <expected>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

namespace detail {

// The line a separator draws, which the separator alone reaches.
class SeparatorLine final : public Widget {
 public:
  explicit SeparatorLine(Axis axis)
      : Widget(std::make_unique<WidgetNode>(Kind::kBox,
                                            SeparatorLineLook(axis))) {}
  SeparatorLine(const SeparatorLine &) = delete;
  SeparatorLine &operator=(const SeparatorLine &) = delete;
  SeparatorLine(SeparatorLine &&) = delete;
  SeparatorLine &operator=(SeparatorLine &&) = delete;
  ~SeparatorLine() override = default;

  using Widget::Node;
};

namespace {

Axis AxisOf(Orientation orientation) {
  return orientation == Orientation::kHorizontal ? Axis::kRow : Axis::kColumn;
}

}  // namespace

}  // namespace detail

Separator::Separator(Orientation orientation)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox,
          detail::SeparatorLook(detail::AxisOf(orientation)))),
      orientation_(orientation),
      line_(std::make_unique<detail::SeparatorLine>(
          detail::AxisOf(orientation))) {
  NameClass("Separator");
  [[maybe_unused]] const auto joined =
      Node().State().Adopt(line_->Node().State());
}

Separator::~Separator() { LeaveParent(); }

std::expected<void, Error> Separator::SetColor(const std::string &color) {
  return detail::edit::SetFill(line_->Node().State(), color);
}

std::expected<void, Error> Separator::SetInsets(const Metric &start,
                                                const Metric &end) {
  const Metric none = Metric::Units(0);
  if (orientation_ == Orientation::kHorizontal) {
    return detail::edit::SetPadding(Node().State(), none, end, none, start);
  }
  return detail::edit::SetPadding(Node().State(), start, none, end, none);
}

}  // namespace solibre::toolkit
