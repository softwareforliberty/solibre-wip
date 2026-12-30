// A grid of cells, whose shown texts live in the display's scene worker
// (spreadsheet R33, R34).
#ifndef SOLIBRE_TOOLKIT_GRID_H_
#define SOLIBRE_TOOLKIT_GRID_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class TextField;

namespace detail {
struct GridHandlers;
}  // namespace detail

/// A grid of at most 1,000,000 rows and 1,024 columns, which keeps each
/// cell's shown text and selects, edits and scrolls itself in the worker. It
/// is 1 row by 1 column until `SetSize`. At most one grid is in a window: a
/// second placed there gives `kLimit` and is not placed.
class SOLIBRE_TOOLKIT_EXPORT Grid final : public Widget {
 public:
  /// A grid through the `application`, which must outlive it.
  explicit Grid(Application &application);
  Grid(const Grid &) = delete;
  Grid &operator=(const Grid &) = delete;
  Grid(Grid &&) = delete;
  Grid &operator=(Grid &&) = delete;
  /// Takes the grid out of its window.
  ~Grid() override;

  /// Sets the size: 1 to 1,000,000 rows and 1 to 1,024 columns, else
  /// `kOutOfRange`. A smaller size drops the cells past it and moves a
  /// selection past it to the last row or column.
  [[nodiscard]] std::expected<void, Error> SetSize(std::uint32_t rows,
                                                   std::uint32_t columns);
  /// Sets a cell's shown text, sent whether it differs or not; an empty one
  /// clears it. `kOutOfRange` for a cell outside the grid, `kTooLong` for a
  /// text of over 256 bytes, `kTextInvalid` for a text that is not valid
  /// UTF-8 or, of a `kNumber` cell, not a finite number in Number syntax,
  /// `kNoMemory` when the toolkit cannot hold it. Nothing changes then.
  [[nodiscard]] std::expected<void, Error> SetCell(std::uint32_t row,
                                                   std::uint32_t column,
                                                   std::string_view shown,
                                                   CellKind kind);
  /// Selects a cell, dropping a pending edit; ignored by the worker when a
  /// move, edit start or pending text change that the app hadn't yet had
  /// when it called came first. `kOutOfRange` for a cell outside the grid.
  [[nodiscard]] std::expected<void, Error> Select(std::uint32_t row,
                                                  std::uint32_t column);
  /// The selected cell as the app last heard it: the cell of the latest grid
  /// event given to it, or of its own `Select` made since.
  [[nodiscard]] Cell Selected() const;
  /// Sets the field linked to the grid: it shows the selected cell's edit, and
  /// a press on it starts one. `kOutOfRange` for a field
  /// outside the grid's window.
  [[nodiscard]] std::expected<void, Error> SetLinkedField(TextField &field);
  /// Opens an edit of the cell in `field`, the edit field or the linked field,
  /// holding `text`, cut at 1,024 bytes on a character boundary, then the
  /// pending text; ignored by the worker unless the cell is the selected one
  /// and no move or dropped edit that the app hadn't yet had came first.
  /// `kOutOfRange` for a cell outside the grid or a field outside its window.
  [[nodiscard]] std::expected<void, Error> OpenEdit(std::uint32_t row,
                                                    std::uint32_t column,
                                                    TextField &field,
                                                    std::string_view text);
  /// Opens an edit of the cell in the grid's cell editor, or in its linked
  /// field, by `place`, as the form above does, holding `text`. The other
  /// field is set to `text` too, and the grid keeps the two in step while the
  /// edit is open. `kOutOfRange` for a cell outside the grid, a grid in no
  /// window, and `kLinkedField` with no linked field set; nothing opens then.
  [[nodiscard]] std::expected<void, Error> OpenEdit(std::uint32_t row,
                                                    std::uint32_t column,
                                                    EditPlace place,
                                                    std::string_view text);
  /// Commits an open edit with no move, answered by `OnCommit`; nothing with
  /// none open.
  void EndEdit();

  /// Runs for each of the worker's selection moves, never for the app's own
  /// `Select`.
  void OnSelected(std::function<void(Cell cell)> handler);
  /// Runs for an edit started by F2 or a press of count 2, or, in the linked
  /// field, by a press on it.
  void OnStartEdit(std::function<void(Cell cell, EditPlace place)> handler);
  /// Runs with the whole pending text after each change to it.
  void OnPending(
      std::function<void(Cell cell, const std::string &text)> handler);
  /// Runs when Escape or the app's `Select` drops a pending edit.
  void OnDropped(std::function<void(Cell cell)> handler);
  /// Runs when an edit opens, `place` says where.
  void OnOpened(std::function<void(Cell cell, EditPlace place)> handler);
  /// Runs for each commit of an edit.
  void OnCommit(
      std::function<void(Cell cell, const GridCommit &commit)> handler);
  /// Runs when Escape cancels an open edit.
  void OnCancel(std::function<void(Cell cell)> handler);
  /// Runs for BackSpace or Delete with no edit open or pending.
  void OnClear(std::function<void(Cell cell)> handler);
  /// Runs when the cells the app set could not be held, by the worker or by
  /// the toolkit: `kNoMemory`. They are sent again with the next group.
  void OnRefused(std::function<void(Error error)> handler);
  /// Runs when the worker holds a group of the cells the app set, whole: the
  /// answer to each group that is not `OnRefused`'s.
  void OnHeld(std::function<void()> handler);

 private:
  std::shared_ptr<detail::GridHandlers> handlers_;
  // The cell editor, the grid's one child: the grid makes it, and no app
  // sees it (grid-cell-editor R1).
  std::unique_ptr<TextField> cell_editor_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_GRID_H_
