// The rows of a sidebar list: their kinds, parents, expansion, search, focus
// and selection, as plain values (toolkit-showcase R3 to R8, R15, R16). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SIDEBAR_ROWS_H_
#define SOLIBRE_TOOLKIT_CORE_SIDEBAR_ROWS_H_

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::toolkit::detail {

/// What a row is: a header, a page row or a child row, one level under the
/// page row before it, its parent.
enum class SidebarRowKind : unsigned char { kHeader, kPage, kChild };

/// One row as the app gave it.
// Plain values that the list reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SidebarRowSpec {
  SidebarRowKind kind = SidebarRowKind::kPage;
  std::string title;
  std::vector<std::string> keywords;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A key that moves among the rows (R4).
enum class SidebarKey : unsigned char {
  kUp,
  kDown,
  kHome,
  kEnd,
  kLeft,
  kRight,
};

/// The rows, in order, with the state that decides which show, which has the
/// focus ring and which is selected.
class SidebarRows {
 public:
  /// Replaces the rows. The selection and the focus are cleared, which the
  /// list sets again by the value it kept (R8). The expansion of a row stays
  /// while a row of the same kind and title is at its place.
  void Set(std::vector<SidebarRowSpec> rows);

  [[nodiscard]] const std::vector<SidebarRowSpec> &Rows() const {
    return rows_;
  }
  /// Whether a row of `title` and `keywords` matches `text`: its title or a
  /// keyword contains it, ASCII letters compared without case and other bytes
  /// exactly (the spec's Match). Any row matches empty text.
  [[nodiscard]] static bool Matches(const SidebarRowSpec &row,
                                    std::string_view text);

  /// The place of the parent of the child at `row`, none for any other row.
  [[nodiscard]] std::optional<std::size_t> ParentOf(std::size_t row) const;
  /// Whether the row at `row` is a page row with a child.
  [[nodiscard]] bool HasChildren(std::size_t row) const;
  /// Whether the parent at `row` shows its children now: the app or the user
  /// expanded it, or the search text matches one of them.
  [[nodiscard]] bool Expanded(std::size_t row) const;
  /// Whether the app or the user expanded the parent at `row`, as the search
  /// text leaves it.
  [[nodiscard]] bool ExpandedByUser(std::size_t row) const;
  /// Expands or collapses the parent at `row`; nothing for any other row.
  /// Collapsing a parent whose child has the focus ring moves it to the
  /// parent (R5).
  void SetExpanded(std::size_t row, bool expanded);
  /// Flips the expansion of the parent at `row` that the app or the user left,
  /// as a click on its arrow does; nothing while the search text is not empty,
  /// when the text, not the user, decides what shows.
  void Toggle(std::size_t row);

  /// Sets the text that filters the rows (R7); empty shows them all.
  void SetSearch(std::string text);
  [[nodiscard]] const std::string &Search() const { return search_; }

  /// Whether the row at `row` is shown now.
  [[nodiscard]] bool Shown(std::size_t row) const;
  /// Whether any row is shown.
  [[nodiscard]] bool AnyShown() const;
  /// The first shown page or child row, in order.
  [[nodiscard]] std::optional<std::size_t> FirstShownSelectable() const;
  /// The first shown page or child row, in order, that matches the search text
  /// itself (R16).
  [[nodiscard]] std::optional<std::size_t> FirstMatching() const;

  /// The selected row.
  [[nodiscard]] std::optional<std::size_t> Selected() const {
    return selected_;
  }
  /// Selects the page or child row at `row`, or none, and gives it the focus
  /// ring; selecting a child expands its parent (R6). False, changing nothing,
  /// for a header or a place past the last row.
  [[nodiscard]] bool Select(std::optional<std::size_t> row);

  /// The row with the focus ring: the one a key moved to, else the selected
  /// one, else, with none selected, the first shown page or child row.
  [[nodiscard]] std::optional<std::size_t> Ring() const;
  /// The row drawn filled: the selected one, or the parent of a selected child
  /// that a collapse hides (R5).
  [[nodiscard]] std::optional<std::size_t> Filled() const;

  /// Moves the focus ring by `key` from the row it is on, or from the
  /// selected row, among the shown page and child rows (R4): Up and Down to
  /// the previous and next, stopping at the ends, from none to the last and the
  /// first; Home and End to the first and last; Left to the parent of a child,
  /// or collapsing an expanded parent; Right expanding a collapsed one. Gives
  /// the row the ring moved to, none when it stayed.
  [[nodiscard]] std::optional<std::size_t> Move(SidebarKey key);

 private:
  [[nodiscard]] bool Selectable(std::size_t row) const;
  // Whether the page or child row at `row` is shown now.
  [[nodiscard]] bool RowShown(std::size_t row) const;
  [[nodiscard]] std::vector<std::size_t> Stops() const;
  [[nodiscard]] std::optional<std::size_t> From() const;
  // Left or Right on the row `from`: expands or collapses a parent, and gives
  // the parent a Left on a child moves to.
  [[nodiscard]] std::optional<std::size_t> Fold(std::size_t from, bool left);

  std::vector<SidebarRowSpec> rows_;
  std::vector<bool> expanded_;
  std::string search_;
  std::optional<std::size_t> selected_;
  std::optional<std::size_t> focused_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SIDEBAR_ROWS_H_
