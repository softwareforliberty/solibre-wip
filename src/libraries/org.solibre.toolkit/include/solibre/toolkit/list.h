// A list of many rows, of which only the wanted ones are built (toolkit-demo
// R42, R51; files-app R38).
#ifndef SOLIBRE_TOOLKIT_LIST_H_
#define SOLIBRE_TOOLKIT_LIST_H_

// jscpd:ignore-start (each header names what it uses)
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Box;

namespace detail {
class ListKeys;
}  // namespace detail

/// A list of rows of one height, which the user scrolls. The scene worker
/// says which rows it wants shown, and the list builds those rows with its
/// builder and drops the rows it no longer wants, so a list of a million rows
/// holds a few widgets.
class SOLIBRE_TOOLKIT_EXPORT List final : public Widget {
 public:
  /// A list of no rows.
  List();
  List(const List &) = delete;
  List &operator=(const List &) = delete;
  List(List &&) = delete;
  List &operator=(List &&) = delete;
  /// Takes the list and its rows out of its window.
  ~List() override;

  /// Sets how many rows the list has, 0 to 1,000,000. The rows held at or
  /// past the new count are dropped first.
  [[nodiscard]] std::expected<void, Error> SetRowCount(int rows);
  /// Sets the height of every row, 1 to 1,024 units.
  [[nodiscard]] std::expected<void, Error> SetRowHeight(int height);
  /// Scrolls the list to `row` at the end of the event loop's turn, after its
  /// layout: by the least distance that shows the whole row, or to its top
  /// when the row is higher than the list; a row already wholly shown doesn't
  /// move it. `Error::kOutOfRange` for a row at or past the row count, which
  /// sends nothing. The last call of a turn wins, and the user's scrolling
  /// afterwards moves the list as before.
  [[nodiscard]] std::expected<void, Error> ScrollTo(std::uint32_t row);
  /// Sets the selected row, or none (toolkit-parts R6). The app draws the
  /// selection. `Error::kOutOfRange` for a row the list doesn't have, the
  /// selection staying. A smaller `SetRowCount` that takes the selected row
  /// away leaves none selected.
  [[nodiscard]] std::expected<void, Error> SetSelected(
      std::optional<std::uint32_t> row);
  /// The selected row, or none.
  [[nodiscard]] std::optional<std::uint32_t> Selected() const;
  /// Sets what runs, on the thread of the event loop, with the row each
  /// selection the list's keys (R7, R8) make selects. `SetSelected` calls
  /// nothing.
  void OnSelected(std::function<void(std::uint32_t row)> handler);
  /// Turns the list's keys on or off, off by default. While they are on, the
  /// list acts on each press its window gives the app with no Super, Alt or
  /// Ctrl held: Home and End select the first and last row; Page Up and Page
  /// Down move the selection by the rows shown, at least 1, stopping at the
  /// ends (Page Down with none selected takes the first row, Page Up the
  /// last); each selection scrolls to its row as `ScrollTo` does. A press the
  /// list takes reaches no `Window::OnKey` handler. `Error::kOutOfRange`
  /// when another list of the window has its keys on, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetKeysEnabled(bool enabled);
  /// Turns type-ahead on, while the list's keys are on: a press of text that
  /// is no control character's, with no Super, Alt or Ctrl held, adds its text
  /// to a search that starts again a second after the last such press, and
  /// selects the first row whose text, `text_of_row` of its number, starts
  /// with the search, ASCII letters compared without case; with none, the
  /// selection stays. An empty function turns it off.
  void SetTypeAhead(std::function<std::string(std::uint32_t row)> text_of_row);
  /// Sets what makes the widget of a row, given the row's number from 0. The
  /// list puts it in a box of its own, the row's box, which fills the row.
  void SetRowBuilder(
      std::function<std::unique_ptr<Widget>(std::uint32_t)> builder);
  /// Sets what runs, with a row's number, just before the list destroys the
  /// widget its builder made for that row: as the worker stops wanting the
  /// row or a smaller `SetRowCount` takes it. It runs too for a widget the
  /// list cannot place, whose destruction has begun by then. An app that holds
  /// that widget forgets it there. It is not called when the list itself is
  /// destroyed.
  void OnRowDropped(std::function<void(std::uint32_t)> handler);

 private:
  [[nodiscard]] std::expected<void, Error> SetRowCountOf(int rows);
  void Build(std::uint32_t row);
  void Drop(std::uint32_t row);
  void Notify(std::uint32_t row) const;
  // A press of the window's, as the keys of the list take it: whether it did.
  [[nodiscard]] bool TakeKey(const Key &key,
                             std::chrono::steady_clock::time_point now);
  // Selects `row`, scrolls to it and tells the handler.
  void Select(std::uint32_t row);

  std::function<std::unique_ptr<Widget>(std::uint32_t)> builder_;
  std::function<void(std::uint32_t)> on_row_dropped_;
  std::map<std::uint32_t, std::unique_ptr<Box>> rows_;
  std::function<void(std::uint32_t)> on_selected_;
  std::unique_ptr<detail::ListKeys> keys_;
  std::optional<std::uint32_t> selected_;
  std::uint32_t row_count_ = 0;
  // The rows the list's box shows, as far as the rows the worker wants say.
  std::uint32_t rows_shown_ = 1;
  bool keys_enabled_ = false;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_LIST_H_
