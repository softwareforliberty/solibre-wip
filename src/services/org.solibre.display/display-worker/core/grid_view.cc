#include "grid_view.h"

#include <algorithm>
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
#include "scene/grid_editor.h"
#include "scene/grid_geometry.h"
#include "scroller.h"

namespace solibre::display {
namespace {

using protocol::app::CellKind;
using scene::CellPos;
using scene::GridBox;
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

}  // namespace

GridView::Bars GridView::BarsShown() const {
  const double room_width = width_ - kGridRowHeaderWidth;
  const double room_height = height_ - kGridColumnHeaderHeight;
  Bars bars{ContentWidth(columns_) > room_width,
            ContentHeight(rows_) > room_height};
  // A bar takes room from the other axis, which may then need one.
  bars.x = bars.x ||
           (bars.y && ContentWidth(columns_) > room_width - kGridBarThickness);
  bars.y = bars.y ||
           (bars.x && ContentHeight(rows_) > room_height - kGridBarThickness);
  return bars;
}

GridBox GridView::CellArea() const {
  const Bars bars = BarsShown();
  return {kGridRowHeaderWidth, kGridColumnHeaderHeight,
          std::max(0.0, width_ - kGridRowHeaderWidth -
                            (bars.y ? kGridBarThickness : 0)),
          std::max(0.0, height_ - kGridColumnHeaderHeight -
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

template <typename Source>
std::string GridView::TextOf(CellPos cell, const GridCells &cells,
                             const Source &source, const TextMeasure &measure,
                             bool &at_end) {
  std::string text;
  at_end = false;
  if (const auto held = cells.At(cell)) {
    text = held->kind == CellKind::kNumber ? FitOf(held->text, measure)
                                           : std::string(held->text);
    at_end = held->kind != CellKind::kStart;
  }
  if (const auto commit = source.CommitText(cell)) {
    text = commit->after_input ? text + std::string(commit->text)
                               : std::string(commit->text);
    at_end = false;
  }
  if (const auto pending = source.Pending();
      pending.has_value() && source.Selected() == cell) {
    text = pending->by_typing ? std::string(pending->text)
                              : text + std::string(pending->text);
    at_end = false;
  }
  return text;
}

GridBarShown GridView::BarX(const GridBox &area, std::int64_t now) const {
  GridBarShown bar;
  bar.present = BarsShown().x;
  if (!bar.present) {
    return bar;
  }
  bar.band = {area.x, height_ - kGridBarThickness, area.width,
              kGridBarThickness};
  const ThumbBox thumb =
      Thumb(area.width, ContentWidth(columns_), x_.Offset(now));
  bar.thumb = {area.x + thumb.top, bar.band.y + kThumbInset, thumb.length,
               kGridBarThickness - 2 * kThumbInset};
  return bar;
}

GridBarShown GridView::BarY(const GridBox &area, std::int64_t now) const {
  GridBarShown bar;
  bar.present = BarsShown().y;
  if (!bar.present) {
    return bar;
  }
  bar.band = {width_ - kGridBarThickness, area.y, kGridBarThickness,
              area.height};
  const ThumbBox thumb =
      Thumb(area.height, ContentHeight(rows_), y_.Offset(now));
  bar.thumb = {bar.band.x + kThumbInset, area.y + thumb.top,
               kGridBarThickness - 2 * kThumbInset, thumb.length};
  return bar;
}

template <typename Source>
GridShown GridView::ShownFrom(const GridCells &cells, const Source &source,
                              const TextMeasure &measure, double scale,
                              std::int64_t now) {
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
  for (std::uint32_t column = first_column; column <= last_column; ++column) {
    GridBox box = scene::CellBox({0, column});
    box.x -= scroll_x;
    box.y = 0;
    shown.columns.push_back(
        {scene::ColumnName(column), box, column == source.Selected().column});
  }
  for (std::uint32_t row = first_row; row <= last_row; ++row) {
    GridBox box = scene::CellBox({row, 0});
    box.x = 0;
    box.width = kGridRowHeaderWidth;
    box.y -= scroll_y;
    shown.rows.push_back(
        {std::to_string(row + 1), box, row == source.Selected().row});
  }
  for (std::uint32_t row = first_row; row <= last_row; ++row) {
    for (std::uint32_t column = first_column; column <= last_column; ++column) {
      GridCellShown one;
      one.cell = {row, column};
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

GridShown GridView::Shown(const GridCells &cells, const GridEditor &editor,
                          const TextMeasure &measure, double scale,
                          std::int64_t now) {
  return ShownFrom(cells, editor, measure, scale, now);
}

GridShown GridView::Shown(const GridCells &cells, const GridDrawn &drawn,
                          const TextMeasure &measure, double scale,
                          std::int64_t now) {
  return ShownFrom(cells, drawn, measure, scale, now);
}

std::optional<PendingView> GridDrawn::Pending() const {
  return pending_.transform([](const PendingText &held) {
    return PendingView{held.text, held.by_typing, held.in_bar};
  });
}

std::optional<CommitView> GridDrawn::CommitText(CellPos cell) const {
  const auto found = commits_.find({cell.row, cell.column});
  if (found == commits_.end()) {
    return std::nullopt;
  }
  return CommitView{found->second.text, found->second.after_input};
}

void GridDrawn::SetCommit(CellPos cell, std::string_view text,
                          bool after_input) {
  commits_.insert_or_assign({cell.row, cell.column},
                            CommitDrawn{std::string(text), after_input});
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

EditFieldPlace GridView::EditFieldBox(CellPos cell, std::int64_t now) const {
  EditFieldPlace place;
  place.box = scene::CellBox(cell);
  place.box.x -= x_.Offset(now);
  place.box.y -= y_.Offset(now);
  const GridBox area = CellArea();
  const double left = std::max(place.box.x, area.x);
  const double top = std::max(place.box.y, area.y);
  const double right =
      std::min(place.box.x + place.box.width, area.x + area.width);
  const double bottom =
      std::min(place.box.y + place.box.height, area.y + area.height);
  place.visible = right > left && bottom > top;
  if (place.visible) {
    place.shown = {left, top, right - left, bottom - top};
  }
  return place;
}

}  // namespace solibre::display
