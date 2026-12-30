// Covers: toolkit-showcase R13, R14, R17
//
// The table of rows a stack sidebar derives from its pages: its headers, page
// rows and child rows in order, and the one lookup from a page to its row,
// with no window.
#include "core/sidebar_table.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are page and section indexes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::SidebarTable;
using solibre::toolkit::detail::TablePage;
using solibre::toolkit::detail::TableRow;
using solibre::toolkit::detail::TableRowKind;

using Pages = std::vector<std::optional<TablePage>>;

TableRow Header(const std::string &title) {
  return {.kind = TableRowKind::kHeader,
          .header = title,
          .page = 0,
          .section = std::nullopt};
}

TableRow Page(std::size_t page) {
  return {.kind = TableRowKind::kPage,
          .header = "",
          .page = page,
          .section = std::nullopt};
}

TableRow Child(std::size_t page, std::size_t section) {
  return {.kind = TableRowKind::kChild,
          .header = "",
          .page = page,
          .section = section};
}

// Covers: R14: a page row under a header the table has not shown yet starts
// that header, and a page row with none joins the group before it.
void TestAHeaderStartsOnceAndARowWithNoneJoinsTheGroupBeforeIt() {
  SidebarTable table;

  table.Build({TablePage{.header = "Pages", .children = 0, .listed = true},
               TablePage{.header = std::nullopt, .children = 0, .listed = true},
               TablePage{.header = "Pages", .children = 0, .listed = true},
               TablePage{.header = "Window", .children = 0, .listed = true}});

  Expect(table.Rows() ==
         (std::vector<TableRow>{Header("Pages"), Page(0), Page(1), Page(2),
                                Header("Window"), Page(3)}));
}

// Covers: R14: each child row follows its page row, one per section.
void TestEachSectionIsAChildRowAfterItsPageRow() {
  SidebarTable table;

  table.Build(
      {TablePage{.header = "Pages", .children = 2, .listed = true},
       TablePage{.header = std::nullopt, .children = 0, .listed = true},
       TablePage{.header = std::nullopt, .children = 1, .listed = true}});

  Expect(table.Rows() ==
         (std::vector<TableRow>{Header("Pages"), Page(0), Child(0, 0),
                                Child(0, 1), Page(1), Page(2), Child(2, 0)}));
}

// Covers: R14, R15: a page the app has not set and a footer page have no row,
// and the one lookup gives the place of each row there is.
void TestAPageNotSetOrInTheFooterHasNoRowAndPlaceOfFindsTheOthers() {
  SidebarTable table;

  table.Build(
      {TablePage{.header = "Pages", .children = 1, .listed = true},
       std::nullopt,
       TablePage{.header = std::nullopt, .children = 0, .listed = false},
       TablePage{.header = std::nullopt, .children = 0, .listed = true}});

  Expect(table.Rows() == (std::vector<TableRow>{Header("Pages"), Page(0),
                                                Child(0, 0), Page(3)}));
  Expect(table.PlaceOf(0) == std::optional<std::size_t>(1));
  Expect(table.PlaceOf(0, 0) == std::optional<std::size_t>(2));
  Expect(table.PlaceOf(3) == std::optional<std::size_t>(3));
  Expect(!table.PlaceOf(1) && !table.PlaceOf(2));
  Expect(!table.PlaceOf(0, 1) && !table.PlaceOf(9));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAHeaderStartsOnceAndARowWithNoneJoinsTheGroupBeforeIt();
  TestEachSectionIsAChildRowAfterItsPageRow();
  TestAPageNotSetOrInTheFooterHasNoRowAndPlaceOfFindsTheOthers();
  return check_status();
}
