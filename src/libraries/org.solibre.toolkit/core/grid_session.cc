#include "grid_session.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/types.h>

#include "grid_editor.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"

namespace solibre::toolkit::detail {

void GridSession::TellPending(std::vector<Message> &calls) {
  const std::optional<display::PendingView> pending = input_.Editor().Pending();
  std::optional<DrawnPending> now;
  if (pending) {
    now = DrawnPending{.text = std::string(pending->text),
                       .by_typing = pending->by_typing,
                       .in_linked_field = pending->in_linked_field};
  }
  if (now == drawn_pending_) {
    return;
  }
  calls.emplace_back(display::protocol::app::GridDrawPending{
      .window = 0,
      .node = 0,
      .present = now.has_value(),
      .by_typing = now && now->by_typing,
      .in_linked_field = now && now->in_linked_field,
      .text = now ? now->text : std::string()});
  drawn_pending_ = std::move(now);
}

std::vector<Message> GridSession::Told(const display::GridEffects &effects) {
  namespace app = display::protocol::app;
  std::vector<Message> calls;
  for (const display::GridEvent &event : effects.events) {
    if (event.kind == display::GridEventKind::kCommitted) {
      calls.emplace_back(app::GridDrawCommit{.window = 0,
                                             .node = 0,
                                             .row = event.cell.row,
                                             .column = event.cell.column,
                                             .after_input = event.after_input,
                                             .text = event.text});
    }
  }
  TellPending(calls);
  // The edit the worker was told is open ended with a key or a press.
  const bool open = input_.Editor().OpenField().has_value();
  if (drawn_open_ && !open) {
    calls.emplace_back(app::EndEdit{.window = 0, .node = 0});
  }
  drawn_open_ = open;
  const display::scene::CellPos selected = input_.Editor().Selected();
  if (effects.reveal || selected != drawn_selected_) {
    calls.emplace_back(app::SelectCell{.window = 0,
                                       .node = 0,
                                       .row = selected.row,
                                       .column = selected.column});
    drawn_selected_ = selected;
  }
  return calls;
}

void GridSession::Hear(
    const display::GridEffects &effects, std::uint32_t rows,
    std::uint32_t columns,
    const std::function<void(const display::GridEvent &)> &hear) {
  unheard_.insert(unheard_.end(), effects.events.begin(), effects.events.end());
  if (hearing_) {
    // A handler of the events being heard acted on the grid: the events it
    // made are heard after, in order, once the handler returns.
    return;
  }
  hearing_ = true;
  // By index: a handler may add events, which invalidate iterators.
  // NOLINTNEXTLINE(modernize-loop-convert)
  for (std::size_t at = 0; at < unheard_.size(); ++at) {
    const display::GridEvent event = unheard_.at(at);
    // The serial is had even by an event for a cell outside the grid, as the
    // worker's events were.
    heard_.serial = event.serial;
    if (event.cell.row >= rows || event.cell.column >= columns) {
      continue;
    }
    heard_.selected = Cell{.row = event.cell.row, .column = event.cell.column};
    hear(event);
  }
  unheard_.clear();
  hearing_ = false;
}

}  // namespace solibre::toolkit::detail
