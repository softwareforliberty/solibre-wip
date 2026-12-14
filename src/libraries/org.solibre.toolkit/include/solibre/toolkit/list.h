// A list of many rows, of which only the wanted ones are built (toolkit-demo
// R42, R51; files-app R38).
#ifndef SOLIBRE_TOOLKIT_LIST_H_
#define SOLIBRE_TOOLKIT_LIST_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

class Box;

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
  void Build(std::uint32_t row);
  void Drop(std::uint32_t row);
  void Notify(std::uint32_t row) const;

  std::function<std::unique_ptr<Widget>(std::uint32_t)> builder_;
  std::function<void(std::uint32_t)> on_row_dropped_;
  std::map<std::uint32_t, std::unique_ptr<Box>> rows_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_LIST_H_
