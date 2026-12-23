// The one table of rows a stack sidebar derives from its pages: headers, page
// rows and their child rows, in order, with one lookup from a page to its row.
// The full list and the compact strip both render from it (toolkit-showcase
// R13, R14, R17). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SIDEBAR_TABLE_H_
#define SOLIBRE_TOOLKIT_CORE_SIDEBAR_TABLE_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace solibre::toolkit::detail {

/// What a page gives the table (R14).
// Plain values that the table reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct TablePage {
  /// The header the row sits under; a row with none joins the group before it.
  std::optional<std::string> header;
  /// How many child rows, one per section of the page.
  std::size_t children = 0;
  /// Whether the page has a row in the list; a footer page has none.
  bool listed = true;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a row of the table is.
enum class TableRowKind : unsigned char { kHeader, kPage, kChild };

/// A row of the table.
// Plain values that the stack sidebar reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct TableRow {
  TableRowKind kind = TableRowKind::kPage;
  /// The header's title, for a header.
  std::string header;
  /// The index of the page, for a page row or a child row.
  std::size_t page = 0;
  /// The index of the section among the page's, for a child row.
  std::optional<std::size_t> section;

  /// Whether both rows are the same.
  bool operator==(const TableRow &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The rows of the pages the app set.
class SidebarTable {
 public:
  /// Derives the rows from the pages, by their index in the stack; a page the
  /// app has not set is left out, as is a page with no list row.
  void Build(const std::vector<std::optional<TablePage>> &pages);

  /// The rows, in order.
  [[nodiscard]] const std::vector<TableRow> &Rows() const { return rows_; }
  /// The place of the row of `section` of `page`, or of the page itself with
  /// no section; none for a row the table has not.
  [[nodiscard]] std::optional<std::size_t> PlaceOf(
      std::size_t page, std::optional<std::size_t> section = {}) const;

 private:
  std::vector<TableRow> rows_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SIDEBAR_TABLE_H_
