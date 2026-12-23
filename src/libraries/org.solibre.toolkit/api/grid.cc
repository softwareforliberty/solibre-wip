#include <solibre/toolkit/grid.h>

// jscpd:ignore-start (each file names the headers it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/grid_copy.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "core_access.h"

namespace solibre::toolkit {

namespace {

// A UTF-8 continuation byte is `10xxxxxx`.
constexpr unsigned char kContinuationMask = 0xC0U;
constexpr unsigned char kContinuation = 0x80U;

// The text of `text` cut at `limit` bytes, on a character boundary.
std::string CutAt(std::string_view text, std::size_t limit) {
  if (text.size() <= limit) {
    return std::string(text);
  }
  std::size_t end = limit;
  // Back up to the start of the character that the cut would split.
  while (end > 0 && (static_cast<unsigned char>(text[end]) &
                     kContinuationMask) == kContinuation) {
    --end;
  }
  return std::string(text.substr(0, end));
}

}  // namespace

Grid::Grid(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kGrid,
                                                  detail::GridLook())),
      application_(&application),
      handlers_(std::make_shared<detail::GridHandlers>()) {
  NameClass("Grid");
  Node().SetGridHandlers(handlers_);
}

Grid::~Grid() = default;

std::expected<void, Error> Grid::SetSize(std::uint32_t rows,
                                         std::uint32_t columns) {
  if (rows < 1 || rows > detail::kMaxRows || columns < 1 ||
      columns > detail::kMaxColumns) {
    return std::unexpected(Error::kOutOfRange);
  }
  detail::NodeState &state = Node().State();
  const auto edited = state.Edit([&](detail::Properties &record) {
    record.rows = rows;
    record.columns = columns;
  });
  if (!edited) {
    return edited;
  }
  state.Grid()->Resize(rows, columns);
  Cell &selected = state.Heard().selected;
  selected.row = std::min(selected.row, rows - 1);
  selected.column = std::min(selected.column, columns - 1);
  return {};
}

std::expected<void, Error> Grid::SetCell(std::uint32_t row,
                                         std::uint32_t column,
                                         std::string_view shown,
                                         CellKind kind) {
  detail::NodeState &state = Node().State();
  const detail::Properties &record = state.Props();
  if (row >= record.rows || column >= record.columns) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (shown.size() > detail::kMaxShownBytes) {
    return std::unexpected(Error::kTooLong);
  }
  // One message tells the window the cells wait, for all set in a turn.
  if (!state.GridIsQueued()) {
    if (const auto room = state.CheckRoom(1); !room) {
      return room;
    }
  }
  if (const auto held = state.Grid()->Set(Cell{row, column}, shown, kind);
      !held) {
    return held;
  }
  state.GridQueued();
  return {};
}

std::expected<void, Error> Grid::Select(std::uint32_t row,
                                        std::uint32_t column) {
  detail::NodeState &state = Node().State();
  if (row >= state.Props().rows || column >= state.Props().columns) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (state.Window() != nullptr) {
    if (const auto room = state.CheckRoom(1); !room) {
      return room;
    }
    state.QueueSelect(Cell{row, column});
  }
  state.Heard().selected = Cell{row, column};
  return {};
}

Cell Grid::Selected() const { return Node().State().Heard().selected; }

std::expected<void, Error> Grid::SetFormulaBar(TextField &field) {
  detail::NodeState &bar = detail::CoreAccess::StateOf(field);
  detail::NodeState &state = Node().State();
  if (state.Window() != bar.Window()) {
    return std::unexpected(Error::kOutOfRange);
  }
  state.SetBar(&bar);
  return {};
}

std::expected<void, Error> Grid::OpenEdit(std::uint32_t row,
                                          std::uint32_t column,
                                          TextField &field,
                                          std::string_view text) {
  const detail::NodeState &edit = detail::CoreAccess::StateOf(field);
  detail::NodeState &state = Node().State();
  if (row >= state.Props().rows || column >= state.Props().columns ||
      state.Window() == nullptr || state.Window() != edit.Window()) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto room = state.CheckRoom(1); !room) {
    return room;
  }
  state.QueueOpenEdit(Cell{row, column}, edit,
                      CutAt(text, detail::kMaxEditBytes));
  return {};
}

void Grid::EndEdit() {
  detail::NodeState &state = Node().State();
  if (state.Window() != nullptr && state.CheckRoom(1).has_value()) {
    state.QueueEndEdit();
  }
}

std::expected<void, Error> Grid::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void Grid::OnSelected(std::function<void(Cell)> handler) {
  handlers_->selected = std::move(handler);
}

void Grid::OnStartEdit(std::function<void(Cell, bool)> handler) {
  handlers_->start_edit = std::move(handler);
}

void Grid::OnPending(std::function<void(Cell, const std::string &)> handler) {
  handlers_->pending = std::move(handler);
}

void Grid::OnDropped(std::function<void(Cell)> handler) {
  handlers_->dropped = std::move(handler);
}

void Grid::OnOpened(std::function<void(Cell, bool)> handler) {
  handlers_->opened = std::move(handler);
}

void Grid::OnCommit(std::function<void(Cell, const GridCommit &)> handler) {
  handlers_->commit = std::move(handler);
}

void Grid::OnCancel(std::function<void(Cell)> handler) {
  handlers_->cancel = std::move(handler);
}

void Grid::OnClear(std::function<void(Cell)> handler) {
  handlers_->clear = std::move(handler);
}

void Grid::OnRefused(std::function<void(Error)> handler) {
  handlers_->refused = std::move(handler);
}

void Grid::OnHeld(std::function<void()> handler) {
  handlers_->held = std::move(handler);
}

}  // namespace solibre::toolkit
