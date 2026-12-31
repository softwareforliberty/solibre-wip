#include "widget_node.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"

namespace solibre::toolkit::detail {

WidgetNode::WidgetNode(Kind kind, Properties properties)
    : state_(kind, std::move(properties), this) {}

void WidgetNode::OnClicked(std::function<void()> handler) {
  if (!handler) {
    on_clicked_ = nullptr;
    return;
  }
  on_clicked_ = [handler = std::move(handler)](std::uint32_t /*count*/) {
    handler();
  };
}

void WidgetNode::OnClicked(std::function<void(std::uint32_t)> handler) {
  on_clicked_ = std::move(handler);
}

void WidgetNode::OnEdited(
    std::function<std::optional<std::string>(const std::string &)> handler) {
  on_edited_ = std::move(handler);
}

void WidgetNode::OnSubmitted(std::function<void()> handler) {
  on_submitted_ = std::move(handler);
}

void WidgetNode::OnRowsWanted(std::function<void(const RowsChange &)> handler) {
  on_rows_wanted_ = std::move(handler);
}

// Each handler is copied before it runs, so one that removes its own widget
// does not destroy the function that is running.
void WidgetNode::Region(display::protocol::app::RegionKind event,
                        std::uint32_t count) {
  if (event != display::protocol::app::RegionKind::kClicked || !on_clicked_) {
    return;
  }
  const auto handler = on_clicked_;
  handler(count);
}

std::optional<std::string> WidgetNode::Edited(const std::string &text) {
  if (!on_edited_) {
    return std::nullopt;
  }
  const auto handler = on_edited_;
  return handler(text);
}

void WidgetNode::Submitted() {
  if (!on_submitted_) {
    return;
  }
  const auto handler = on_submitted_;
  handler();
}

void WidgetNode::RowsWanted(const RowsChange &change) {
  if (!on_rows_wanted_) {
    return;
  }
  const auto handler = on_rows_wanted_;
  handler(change);
}

void WidgetNode::OnHovered(std::function<void(bool)> handler) {
  on_hovered_ = std::move(handler);
}

void WidgetNode::Hovered(bool inside) {
  if (!on_hovered_) {
    return;
  }
  const auto handler = on_hovered_;
  handler(inside);
}

void WidgetNode::OnFlipped(std::function<void(bool)> handler) {
  on_flipped_ = std::move(handler);
}

void WidgetNode::Flipped(bool on) {
  if (!on_flipped_) {
    return;
  }
  const auto handler = on_flipped_;
  handler(on);
}

void WidgetNode::OnPointer(std::function<void(const PointerEvent &)> handler) {
  on_pointer_ = std::move(handler);
}

void WidgetNode::Pointer(const PointerEvent &event) {
  if (!on_pointer_) {
    return;
  }
  const auto handler = on_pointer_;
  handler(event);
}

void WidgetNode::OnSlid(std::function<void(int)> handler) {
  on_slid_ = std::move(handler);
}

void WidgetNode::Slid(int value) {
  if (!on_slid_) {
    return;
  }
  const auto handler = on_slid_;
  handler(value);
}

void WidgetNode::OnAreaEdited(
    std::function<void(const AppliedEdit &)> handler) {
  on_area_edited_ = std::move(handler);
}

void WidgetNode::OnAreaRefused(std::function<void(AreaRefusal)> handler) {
  on_area_refused_ = std::move(handler);
}

void WidgetNode::AreaEdited(const AppliedEdit &edit) {
  if (!on_area_edited_) {
    return;
  }
  const auto handler = on_area_edited_;
  handler(edit);
}

void WidgetNode::AreaRefused(AreaRefusal reason) {
  if (!on_area_refused_) {
    return;
  }
  const auto handler = on_area_refused_;
  handler(reason);
}

}  // namespace solibre::toolkit::detail
