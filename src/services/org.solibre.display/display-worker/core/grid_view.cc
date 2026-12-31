#include "grid_view.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "grid_cells.h"
#include "number_fit.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scroller.h"

namespace solibre::display {
namespace {

using protocol::app::CellKind;
using scene::CellPos;
using scene::GridBox;
using scene::kGridCellPadding;
using scene::kGridColumnHeaderHeight;
using scene::kGridColumnWidth;
using scene::kGridRowHeaderWidth;
using scene::kGridRowHeight;

/// A thumb is the bar less this inset on each side across it, as a scroll
/// node's is.
constexpr double kThumbInset = 2;

double ContentWidth(std::uint32_t columns) {
  return static_cast<double>(columns) * kGridColumnWidth;
}

double ContentHeight(std::uint32_t rows) {
  return static_cast<double>(rows) * kGridRowHeight;
}

// The header of column `column`, scrolled `scroll_x` along the header row.
GridHeaderShown ColumnHeader(std::uint32_t column, double scroll_x,
                             bool selected) {
  GridBox box = scene::CellBox({.row = 0, .column = column});
  box.x -= scroll_x;
  box.y = 0;
  return {.text = scene::ColumnName(column), .box = box, .selected = selected};
}

// The header of row `row`, scrolled `scroll_y` down the header column.
GridHeaderShown RowHeader(std::uint32_t row, double scroll_y, bool selected) {
  GridBox box = scene::CellBox({.row = row, .column = 0});
  box.x = 0;
  box.width = kGridRowHeaderWidth;
  box.y -= scroll_y;
  return {.text = std::to_string(row + 1), .box = box, .selected = selected};
}

// The width `text` needs: its measure and the paddings each side.
double NeededWidth(const TextMeasure &measure, std::string_view text) {
  return measure(text) + 2 * kGridCellPadding;
}

// Whether a right-aligned cell's `text` is drawn at the end of the cell: its
// needed width is at most the cell's width (grid-editor-follow-ups R19, R25).
bool FitsTheCell(const TextMeasure &measure, std::string_view text) {
  return NeededWidth(measure, text) <= kGridColumnWidth;
}

// Whether `text` in the cell `held` describes ends at the cell's end: the cell
// is right-aligned (not a start cell) and the text fits it (R19, R25).
bool EndsAtEnd(const std::optional<GridCells::Held> &held,
               const TextMeasure &measure, std::string_view text) {
  return held.has_value() && held->kind != CellKind::kStart &&
         FitsTheCell(measure, text);
}

}  // namespace

GridView::Bars GridView::BarsShown() const {
  const double room_width = width_ - kGridRowHeaderWidth;
  const double room_height = height_ - kGridColumnHeaderHeight;
  Bars bars{.x = ContentWidth(columns_) > room_width,
            .y = ContentHeight(rows_) > room_height};
  // A bar takes room from the other axis, which may then need one.
  bars.x = bars.x ||
           (bars.y && ContentWidth(columns_) > room_width - kGridBarThickness);
  bars.y = bars.y ||
           (bars.x && ContentHeight(rows_) > room_height - kGridBarThickness);
  return bars;
}

GridBox GridView::CellArea() const {
  const Bars bars = BarsShown();
  return {.x = kGridRowHeaderWidth,
          .y = kGridColumnHeaderHeight,
          .width = std::max(0.0, width_ - kGridRowHeaderWidth -
                                     (bars.y ? kGridBarThickness : 0)),
          .height = std::max(0.0, height_ - kGridColumnHeaderHeight -
                                      (bars.x ? kGridBarThickness : 0))};
}

void GridView::SetBox(double width, double height, std::int64_t now) {
  width_ = width;
  height_ = height;
  const GridBox area = CellArea();
  x_.SetExtent(area.width, ContentWidth(columns_), now);
  y_.SetExtent(area.height, ContentHeight(rows_), now);
}

void GridView::Resize(std::uint32_t rows, std::uint32_t columns,
                      std::int64_t now) {
  rows_ = rows;
  columns_ = columns;
  SetBox(width_, height_, now);
}

void GridView::Reveal(CellPos cell, std::int64_t now) {
  const double left = static_cast<double>(cell.column) * kGridColumnWidth;
  const double top = static_cast<double>(cell.row) * kGridRowHeight;
  x_.Reveal(left, left + kGridColumnWidth, now);
  y_.Reveal(top, top + kGridRowHeight, now);
}

void GridView::OnScroll(protocol::worker::ScrollSource source, std::int32_t dx,
                        std::int32_t dy, bool stop, std::int64_t now) {
  if (dx != 0 || stop) {
    x_.OnScroll(source, dx, stop, now);
  }
  if (dy != 0 || stop) {
    y_.OnScroll(source, dy, stop, now);
  }
}

void GridView::ForgetFits() { fits_.clear(); }

const std::string &GridView::FitOf(std::string_view digits,
                                   const TextMeasure &measure) {
  const std::string key(digits);
  if (const auto found = fits_.find(key); found != fits_.end()) {
    return found->second;
  }
  if (fits_.size() >= kMostFittedNumbers) {
    fits_.clear();
  }
  const double width = kGridColumnWidth - 2 * kGridCellPadding;
  return fits_.try_emplace(key, FitNumber(digits, width, measure))
      .first->second;
}

std::string GridView::TextOf(CellPos cell, const GridCells &cells,
                             const GridDrawn &source,
                             const TextMeasure &measure, bool &at_end) {
  std::string text;
  at_end = false;
  const auto held = cells.At(cell);
  if (held) {
    text = held->kind == CellKind::kNumber ? FitOf(held->text, measure)
                                           : std::string(held->text);
    at_end = held->kind != CellKind::kStart;
  }
  if (const auto commit = source.CommitText(cell)) {
    text = commit->after_input ? text + std::string(commit->text)
                               : std::string(commit->text);
    at_end = EndsAtEnd(held, measure, text);
  }
  if (const auto pending = source.Pending();
      pending.has_value() && source.Selected() == cell) {
    text = pending->by_typing ? std::string(pending->text)
                              : text + std::string(pending->text);
    at_end = EndsAtEnd(held, measure, text);
  }
  return text;
}

GridBarShown GridView::BarX(const GridBox &area, std::int64_t now) const {
  GridBarShown bar;
  bar.present = BarsShown().x;
  if (!bar.present) {
    return bar;
  }
  bar.band = {.x = area.x,
              .y = height_ - kGridBarThickness,
              .width = area.width,
              .height = kGridBarThickness};
  const ThumbBox thumb =
      Thumb(area.width, ContentWidth(columns_), x_.Offset(now));
  bar.thumb = {.x = area.x + thumb.top,
               .y = bar.band.y + kThumbInset,
               .width = thumb.length,
               .height = kGridBarThickness - 2 * kThumbInset};
  return bar;
}

GridBarShown GridView::BarY(const GridBox &area, std::int64_t now) const {
  GridBarShown bar;
  bar.present = BarsShown().y;
  if (!bar.present) {
    return bar;
  }
  bar.band = {.x = width_ - kGridBarThickness,
              .y = area.y,
              .width = kGridBarThickness,
              .height = area.height};
  const ThumbBox thumb =
      Thumb(area.height, ContentHeight(rows_), y_.Offset(now));
  bar.thumb = {.x = bar.band.x + kThumbInset,
               .y = area.y + thumb.top,
               .width = kGridBarThickness - 2 * kThumbInset,
               .height = thumb.length};
  return bar;
}

GridShown GridView::Shown(const GridCells &cells, const GridDrawn &source,
                          const TextMeasure &measure, double scale,
                          std::int64_t now,
                          const std::optional<OpenCellEditor> &editor) {
  if (scale != scale_) {
    fits_.clear();
    scale_ = scale;
  }
  GridShown shown;
  shown.area = CellArea();
  const double scroll_x = x_.Offset(now);
  const double scroll_y = y_.Offset(now);
  shown.bar_x = BarX(shown.area, now);
  shown.bar_y = BarY(shown.area, now);
  shown.selection = scene::CellBox(source.Selected());
  shown.selection.x -= scroll_x;
  shown.selection.y -= scroll_y;
  if (editor.has_value()) {
    shown.cell_editor =
        CellEditorBox(editor->cell, cells, editor->text, measure, now);
    shown.selection = shown.cell_editor->box;
  }
  if (shown.area.width <= 0 || shown.area.height <= 0) {
    return shown;
  }
  const auto first_column =
      static_cast<std::uint32_t>(scroll_x / kGridColumnWidth);
  const auto first_row = static_cast<std::uint32_t>(scroll_y / kGridRowHeight);
  const auto last_column = static_cast<std::uint32_t>(
      std::min(static_cast<double>(columns_ - 1),
               (scroll_x + shown.area.width) / kGridColumnWidth));
  const auto last_row = static_cast<std::uint32_t>(
      std::min(static_cast<double>(rows_ - 1),
               (scroll_y + shown.area.height) / kGridRowHeight));
  const CellPos selected = source.Selected();
  for (std::uint32_t column = first_column; column <= last_column; ++column) {
    shown.columns.push_back(
        ColumnHeader(column, scroll_x, column == selected.column));
  }
  for (std::uint32_t row = first_row; row <= last_row; ++row) {
    shown.rows.push_back(RowHeader(row, scroll_y, row == selected.row));
  }
  for (std::uint32_t row = first_row; row <= last_row; ++row) {
    for (std::uint32_t column = first_column; column <= last_column; ++column) {
      GridCellShown one;
      one.cell = {.row = row, .column = column};
      one.text = TextOf(one.cell, cells, source, measure, one.at_end);
      if (one.text.empty()) {
        continue;
      }
      one.box = scene::CellBox(one.cell);
      one.box.x -= scroll_x;
      one.box.y -= scroll_y;
      shown.cells.push_back(std::move(one));
    }
  }
  return shown;
}

std::optional<PendingView> GridDrawn::Pending() const {
  return pending_.transform([](const PendingText &held) {
    return PendingView{.text = held.text,
                       .by_typing = held.by_typing,
                       .in_linked_field = held.in_linked_field};
  });
}

std::optional<CommitView> GridDrawn::CommitText(CellPos cell) const {
  const auto found = commits_.find({cell.row, cell.column});
  if (found == commits_.end()) {
    return std::nullopt;
  }
  return CommitView{.text = found->second.text,
                    .after_input = found->second.after_input};
}

void GridDrawn::SetCommit(CellPos cell, std::string_view text,
                          bool after_input) {
  commits_.insert_or_assign(
      {cell.row, cell.column},
      CommitDrawn{.text = std::string(text), .after_input = after_input});
}

void GridDrawn::CellsSet(std::span<const CellPos> cells) {
  for (const CellPos cell : cells) {
    commits_.erase({cell.row, cell.column});
  }
}

void GridDrawn::Resize(std::uint32_t rows, std::uint32_t columns) {
  selected_.row = std::min(selected_.row, rows - 1);
  selected_.column = std::min(selected_.column, columns - 1);
  commits_.clear();
}

CellEditorPlace GridView::CellEditorBox(CellPos cell, const GridCells &cells,
                                        std::string_view text,
                                        const TextMeasure &measure,
                                        std::int64_t now) const {
  CellEditorPlace place;
  place.box = scene::CellBox(cell);
  place.box.x -= x_.Offset(now);
  place.box.y -= y_.Offset(now);
  const GridBox area = CellArea();
  // The editor grows right to its text's width, up to the limit edge, and is
  // never narrower than its cell, which wins where the edge lies left of the
  // cell's right edge (R14).
  const double last_column_edge =
      kGridRowHeaderWidth + ContentWidth(columns_) - x_.Offset(now);
  const double limit = std::min(area.x + area.width, last_column_edge);
  // Rounded up to a whole device pixel, so the box's device width, which
  // rounds to the nearest, never falls short of the text it holds (R19).
  double needed = NeededWidth(measure, text);
  if (scale_ > 0) {
    needed = std::ceil(needed * scale_) / scale_;
  }
  place.box.width =
      std::max(place.box.width, std::min(needed, limit - place.box.x));
  place.at_end = EndsAtEnd(cells.At(cell), measure, text);
  const double left = std::max(place.box.x, area.x);
  const double top = std::max(place.box.y, area.y);
  const double right =
      std::min(place.box.x + place.box.width, area.x + area.width);
  const double bottom =
      std::min(place.box.y + place.box.height, area.y + area.height);
  place.visible = right > left && bottom > top;
  if (place.visible) {
    place.shown = {
        .x = left, .y = top, .width = right - left, .height = bottom - top};
  }
  return place;
}

}  // namespace solibre::display
