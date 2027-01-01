#include "widget_node.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "drawing/geometry.h"
#include "edits.h"
#include "events.h"
#include "grid_editor.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "rows.h"

namespace solibre::toolkit::detail {

namespace {

// Runs `handler` with `arguments` when the app set one.
template <typename Handler, typename... Arguments>
void Call(const Handler &handler, const Arguments &...arguments) {
  if (handler) {
    handler(arguments...);
  }
}

// Where the edit an event tells of is.
EditPlace EditPlaceOf(const display::GridEvent &event) {
  return event.in_linked_field ? EditPlace::kLinkedField : EditPlace::kCell;
}

}  // namespace

WidgetNode::WidgetNode(Kind kind, Properties properties)
    : state_(kind, std::move(properties), this) {}

void WidgetNode::SetInputNode(NodeState &node) { input_node_ = &node; }

std::vector<NodeState *> WidgetNode::FocusNodes() {
  std::vector<NodeState *> nodes{input_node_};
  nodes.insert(nodes.end(), inner_focus_nodes_.begin(),
               inner_focus_nodes_.end());
  return nodes;
}

void WidgetNode::AddFocusNode(NodeState &node) {
  inner_focus_nodes_.push_back(&node);
  if (!focus_ring_) {
    [[maybe_unused]] const auto set = edit::SetFocusRing(node, false);
  }
}

void WidgetNode::ClearFocusNodes() { inner_focus_nodes_.clear(); }

std::expected<void, Error> WidgetNode::SetFocusRing(bool on) {
  const std::vector<NodeState *> nodes = FocusNodes();
  for (std::size_t done = 0; done < nodes.size(); ++done) {
    if (const auto set = edit::SetFocusRing(*nodes.at(done), on); !set) {
      // The nodes before it go back, so the setting and what is drawn agree.
      for (std::size_t back = 0; back < done; ++back) {
        [[maybe_unused]] const auto undone =
            edit::SetFocusRing(*nodes.at(back), focus_ring_);
      }
      return set;
    }
  }
  focus_ring_ = on;
  return {};
}

void WidgetNode::OnClicked(std::function<void()> handler) {
  if (!handler) {
    on_clicked_ = nullptr;
    return;
  }
  on_clicked_ = [handler = std::move(handler)](Click /*click*/) { handler(); };
}

void WidgetNode::OnClicked(std::function<void(Click)> handler) {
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
void WidgetNode::Region(display::protocol::app::RegionKind event, Click click) {
  if (event != display::protocol::app::RegionKind::kClicked || !on_clicked_) {
    return;
  }
  const auto handler = on_clicked_;
  handler(click);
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

void WidgetNode::ReadState(std::function<std::size_t()> read) {
  read_state_ = std::move(read);
  known_state_ = read_state_();
}

void WidgetNode::Settle() {
  if (!read_state_) {
    return;
  }
  const std::size_t now = read_state_();
  if (now != known_state_) {
    Flipped(now != 0);
  }
}

void WidgetNode::Flipped(bool on) {
  if (read_state_) {
    known_state_ = read_state_();
  }
  if (!on_flipped_) {
    return;
  }
  const auto handler = on_flipped_;
  handler(on);
}

void WidgetNode::OnDivided(std::function<void(std::int32_t)> handler) {
  on_divided_ = std::move(handler);
}

void WidgetNode::Divided(std::int32_t width) {
  if (!on_divided_) {
    return;
  }
  // A copy, so that the handler may set another without ending itself.
  const auto handler = on_divided_;
  handler(width);
}

void WidgetNode::OnBoxSized(
    std::function<void(std::int32_t, std::int32_t)> handler) {
  on_box_sized_ = std::move(handler);
}

void WidgetNode::BoxSized(std::int32_t width, std::int32_t height) {
  if (!on_box_sized_) {
    return;
  }
  const auto handler = on_box_sized_;
  handler(width, height);
}

void WidgetNode::OnPointer(std::function<void(const PointerInput &)> handler) {
  on_pointer_ = std::move(handler);
}

void WidgetNode::Pointer(const display::protocol::app::BoxPointer &pointer) {
  if (!on_pointer_) {
    return;
  }
  // The wire's places and sizes are in points.
  constexpr double kPerUnit = display::kPointsPerUnit;
  const auto handler = on_pointer_;
  handler({.kind = pointer.kind,
           .button = pointer.button,
           .x = pointer.x / kPerUnit,
           .y = pointer.y / kPerUnit,
           .width = pointer.width / kPerUnit,
           .height = pointer.height / kPerUnit,
           .modifiers = Modifiers::FromBits(pointer.modifiers),
           .time = pointer.time});
}

std::weak_ptr<NodeEvents> WidgetNode::Weak() {
  return std::shared_ptr<NodeEvents>(life_, this);
}

void WidgetNode::OnBoxKey(std::function<bool(const toolkit::Key &)> handler) {
  on_box_key_ = std::move(handler);
}

bool WidgetNode::BoxKey(const toolkit::Key &key) {
  if (!on_box_key_) {
    return false;
  }
  // A copy, so that the handler may set another without ending itself.
  const auto handler = on_box_key_;
  return handler(key);
}

void WidgetNode::OnFocusChanged(std::function<void(bool)> handler) {
  on_focus_changed_ = std::move(handler);
}

void WidgetNode::FocusChanged(bool focused) {
  if (!on_focus_changed_) {
    return;
  }
  const auto handler = on_focus_changed_;
  handler(focused);
}

void WidgetNode::OnAreaEdited(
    std::function<void(const AppliedEdit &)> handler) {
  on_area_edited_ = std::move(handler);
}

void WidgetNode::OnAreaRefused(std::function<void(AreaRefusal)> handler) {
  on_area_refused_ = std::move(handler);
}

void WidgetNode::OnAreaHeld(std::function<void()> handler) {
  on_area_held_ = std::move(handler);
}

void WidgetNode::AreaHeld() {
  if (!on_area_held_) {
    return;
  }
  const auto handler = on_area_held_;
  handler();
}

void WidgetNode::AreaEdited(const AppliedEdit &edit) {
  if (!on_area_edited_) {
    return;
  }
  const auto handler = on_area_edited_;
  handler(edit);
}

void WidgetNode::OnAreaCaret(
    std::function<void(const TextAreaCaret &)> handler) {
  on_area_caret_ = std::move(handler);
}

void WidgetNode::AreaCaret(const TextAreaCaret &caret) {
  if (last_caret_ == caret) {
    return;
  }
  last_caret_ = caret;
  if (!on_area_caret_) {
    return;
  }
  const auto handler = on_area_caret_;
  handler(caret);
}

void WidgetNode::AreaRefused(AreaRefusal reason) {
  if (!on_area_refused_) {
    return;
  }
  const auto handler = on_area_refused_;
  handler(reason);
}

void WidgetNode::SetGridHandlers(std::shared_ptr<GridHandlers> handlers) {
  grid_handlers_ = std::move(handlers);
}

void WidgetNode::GridEvent(const display::GridEvent &event) {
  if (!grid_handlers_) {
    return;
  }
  const GridHandlers &on = *grid_handlers_;
  const Cell cell{.row = event.cell.row, .column = event.cell.column};
  switch (event.kind) {
    case display::GridEventKind::kSelected:
      Call(on.selected, cell);
      break;
    case display::GridEventKind::kStartEdit:
      Call(on.start_edit, cell, EditPlaceOf(event));
      break;
    case display::GridEventKind::kPending:
      Call(on.pending, cell, event.text);
      break;
    case display::GridEventKind::kDropped:
      Call(on.dropped, cell);
      break;
    case display::GridEventKind::kOpened:
      Call(on.opened, cell, EditPlaceOf(event));
      break;
    case display::GridEventKind::kCommitted:
      Call(on.commit, cell,
           GridCommit{.text = event.text, .after_input = event.after_input});
      break;
    case display::GridEventKind::kCancelled:
      Call(on.cancel, cell);
      break;
    case display::GridEventKind::kCleared:
      Call(on.clear, cell);
      break;
  }
}

void WidgetNode::GridAnswer(bool refused) {
  // Both the worker's refusal and a group the toolkit could not build are no
  // memory (spreadsheet R33, R49).
  if (!grid_handlers_) {
    return;
  }
  if (refused && grid_handlers_->refused) {
    grid_handlers_->refused(Error::kNoMemory);
  } else if (!refused && grid_handlers_->held) {
    grid_handlers_->held();
  }
}

void WidgetNode::SetKeyTaker(
    std::function<bool(const toolkit::Key &, TimePoint)> taker) {
  key_taker_ = std::move(taker);
}

void WidgetNode::SetFocusKeyTaker(
    std::function<bool(const toolkit::Key &, TimePoint)> taker) {
  focus_key_taker_ = std::move(taker);
}

bool WidgetNode::FocusKeyPressed(const toolkit::Key &key, TimePoint now) {
  if (!focus_key_taker_ || !State().EnabledInWindow()) {
    return false;
  }
  // A copy: the taker may set another taker, which destroys the one running.
  const auto taker = focus_key_taker_;
  return taker(key, now);
}

bool WidgetNode::TakesKeys() const { return static_cast<bool>(key_taker_); }

void WidgetNode::SetListKeys(bool list_keys) { list_keys_ = list_keys; }

bool WidgetNode::TakesListKeys() const {
  return list_keys_ && static_cast<bool>(key_taker_);
}

bool WidgetNode::KeyPressed(const toolkit::Key &key, TimePoint now) {
  if (!key_taker_ || !State().EnabledInWindow()) {
    return false;
  }
  const auto taker = key_taker_;
  return taker(key, now);
}

}  // namespace solibre::toolkit::detail
