// What a grid shows, with no app (spreadsheet R13, R14, R15, R17, R21, R24):
// its two scrollers, the cell area, the cells in view with the text each
// draws (pending and commit texts over the cells' own, numbers fitted to the
// cell), the headers, the selection and both scroll bars, and the open cell
// editor's box, grown to its text up to the limit edge, moved by the scroll
// and clipped to the cell area (grid-editor-follow-ups R14 to R16). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_VIEW_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_VIEW_H_

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "grid_cells.h"
#include "number_fit.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scroller.h"

namespace solibre::display {

/// A scroll bar's thickness, in units, which the cell area leaves to each
/// bar that shows.
inline constexpr double kGridBarThickness = 12;
/// The most fitted numbers a view keeps, which it forgets when it is full.
inline constexpr std::size_t kMostFittedNumbers = 2048;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the drawing reads.
/// One cell with a text to draw: its box in the grid's units as scrolled.
struct GridCellShown {
  scene::CellPos cell;
  scene::GridBox box;
  std::string text;
  /// Drawn at the end of the cell, as a number is; the rest at the start.
  bool at_end = false;
};

/// One header: its box in the grid's units as scrolled, along the axis it
/// scrolls on only.
struct GridHeaderShown {
  std::string text;
  scene::GridBox box;
  bool selected = false;
};

/// One scroll bar, in the grid's units: where it is and its thumb.
struct GridBarShown {
  bool present = false;
  scene::GridBox band;
  scene::GridBox thumb;
};

/// Where the cell editor is: its box in the grid's units as scrolled, the
/// cell's left edge to its text's width at most (R14), the part of it the cell
/// area shows, whether that part has any area, and whether its text ends at
/// the end text place (R19).
struct CellEditorPlace {
  scene::GridBox box;
  scene::GridBox shown;
  bool visible = false;
  bool at_end = false;
};

/// Everything a grid draws.
struct GridShown {
  scene::GridBox area;
  std::vector<GridCellShown> cells;
  std::vector<GridHeaderShown> columns;
  std::vector<GridHeaderShown> rows;
  /// The selected cell's box, or the open cell editor's grown box.
  scene::GridBox selection;
  GridBarShown bar_x;
  GridBarShown bar_y;
  /// Where the cell editor is, while an edit is open in it.
  std::optional<CellEditorPlace> cell_editor;
};

/// The cell editor an edit is open in: its cell and the whole text it holds.
struct OpenCellEditor {
  scene::CellPos cell;
  std::string_view text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the app's grid editor has told the worker to draw: the selected cell,
/// the pending text and the commit texts, the source a `GridView` reads.
class GridDrawn {
 public:
  void Select(scene::CellPos cell) { selected_ = cell; }
  /// The selected cell draws `text`, in the linked field or the cell.
  void SetPending(std::string_view text, bool by_typing, bool in_linked_field) {
    pending_ = PendingText{.text = std::string(text),
                           .by_typing = by_typing,
                           .in_linked_field = in_linked_field};
  }
  void ClearPending() { pending_.reset(); }
  /// `cell` draws `text` until the app sets it.
  void SetCommit(scene::CellPos cell, std::string_view text, bool after_input);
  /// The app set these cells: their commit texts are dropped.
  void CellsSet(std::span<const scene::CellPos> cells);

  /// The grid is now `rows` by `columns`: the selection is held inside it and
  /// the commit texts are dropped.
  void Resize(std::uint32_t rows, std::uint32_t columns);

  [[nodiscard]] scene::CellPos Selected() const { return selected_; }
  [[nodiscard]] std::optional<PendingView> Pending() const;
  [[nodiscard]] std::optional<CommitView> CommitText(scene::CellPos cell) const;

 private:
  struct PendingText {
    std::string text;
    bool by_typing = false;
    bool in_linked_field = false;
  };
  struct CommitDrawn {
    std::string text;
    bool after_input = false;
  };
  scene::CellPos selected_;
  std::optional<PendingText> pending_;
  /// By row and column.
  std::map<std::pair<std::uint32_t, std::uint32_t>, CommitDrawn> commits_;
};

class GridView {
 public:
  GridView(std::uint32_t rows, std::uint32_t columns)
      : rows_(rows), columns_(columns) {}

  /// The grid is now `rows` by `columns`.
  void Resize(std::uint32_t rows, std::uint32_t columns, std::int64_t now);

  /// The grid's box, from which the scrollers' extents follow.
  void SetBox(double width, double height, std::int64_t now);

  /// The grid less its headers and the scroll bars that show.
  [[nodiscard]] scene::GridBox CellArea() const;

  /// Scrolls, on each axis, the least that shows the whole cell (R17).
  void Reveal(scene::CellPos cell, std::int64_t now);

  /// The scroll event of `source`: `dx` scrolls across and `dy` down, as a
  /// `scroll` node's scroller does (R13).
  void OnScroll(protocol::worker::ScrollSource source, std::int32_t dx,
                std::int32_t dy, bool stop, std::int64_t now);

  /// What the grid draws at `now`. `measure` gives a text's width in
  /// `font.body` at `scale`; a number's fitted text is kept per its digits
  /// until the scale changes or `ForgetFits` says the font did. With an edit
  /// open in the cell editor, `editor` names it, the grid's selection is its
  /// box and `cell_editor` its place.
  [[nodiscard]] GridShown Shown(
      const GridCells &cells, const GridDrawn &source,
      const TextMeasure &measure, double scale, std::int64_t now,
      const std::optional<OpenCellEditor> &editor = std::nullopt);

  /// The cell editor of `cell`, holding `text`: as wide as the text needs,
  /// never less than the cell and no further than the limit edge, which is
  /// the nearer of the cell area's right edge and the last column's (R14).
  [[nodiscard]] CellEditorPlace CellEditorBox(scene::CellPos cell,
                                              const GridCells &cells,
                                              std::string_view text,
                                              const TextMeasure &measure,
                                              std::int64_t now) const;

  /// Forgets the fitted numbers, as when the font changes.
  void ForgetFits();

  [[nodiscard]] double ScrollX(std::int64_t now) const {
    return x_.Offset(now);
  }
  [[nodiscard]] double ScrollY(std::int64_t now) const {
    return y_.Offset(now);
  }
  [[nodiscard]] Scroller &X() { return x_; }
  [[nodiscard]] Scroller &Y() { return y_; }
  [[nodiscard]] const Scroller &X() const { return x_; }
  [[nodiscard]] const Scroller &Y() const { return y_; }
  /// How many numbers are fitted and kept.
  [[nodiscard]] std::size_t Fitted() const { return fits_.size(); }

 private:
  /// The bars that show, from the box and the sheet's size.
  struct Bars {
    bool x = false;
    bool y = false;
  };
  [[nodiscard]] Bars BarsShown() const;
  [[nodiscard]] GridBarShown BarX(const scene::GridBox &area,
                                  std::int64_t now) const;
  [[nodiscard]] GridBarShown BarY(const scene::GridBox &area,
                                  std::int64_t now) const;
  /// The text a cell draws: its own, a number fitted, then what a pending or
  /// committed edit changes of it.
  [[nodiscard]] std::string TextOf(scene::CellPos cell, const GridCells &cells,
                                   const GridDrawn &source,
                                   const TextMeasure &measure, bool &at_end);
  [[nodiscard]] const std::string &FitOf(std::string_view digits,
                                         const TextMeasure &measure);

  std::uint32_t rows_;
  std::uint32_t columns_;
  double width_ = 0;
  double height_ = 0;
  double scale_ = 0;
  Scroller x_;
  Scroller y_;
  std::unordered_map<std::string, std::string> fits_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_VIEW_H_
