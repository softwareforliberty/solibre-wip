#include "pages/collections_page.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/grid.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/list.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The numbers are the Collections page's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Column;
using toolkit::Label;
using toolkit::Length;

constexpr std::uint32_t kListRows = 1000;
constexpr int kListRowHeight = 28;
constexpr int kListHeight = 240;
constexpr std::uint32_t kGridRows = 50;
constexpr std::uint32_t kGridColumns = 8;
constexpr int kGridHeight = 240;
constexpr int kLines = 20;
constexpr int kScrollHeight = 160;

// The List section: a thousand rows of text, 28 high, in a list 240 high.
Result<void> AddList(Column &section) {
  const auto list = AddTo(section, std::make_unique<toolkit::List>());
  if (!list) {
    return std::unexpected(list.error());
  }
  list->get().SetRowBuilder(
      [](std::uint32_t row) -> std::unique_ptr<toolkit::Widget> {
        return std::make_unique<Label>("Row " + std::to_string(row + 1));
      });
  return All({list->get().SetRowCount(kListRows),
              list->get().SetRowHeight(kListRowHeight),
              list->get().SetHeight(Length::Units(kListHeight))});
}

// The Grid section: 8 columns of 50 rows of numbers, in a grid 240 high.
Result<void> AddGrid(PageHost &host, Column &section) {
  const auto grid = AddTo(section, std::make_unique<toolkit::Grid>(host.App()));
  if (!grid) {
    return std::unexpected(grid.error());
  }
  if (const auto sized = grid->get().SetSize(kGridRows, kGridColumns); !sized) {
    return std::unexpected(sized.error());
  }
  for (std::uint32_t row = 0; row < kGridRows; ++row) {
    for (std::uint32_t column = 0; column < kGridColumns; ++column) {
      if (const auto set = grid->get().SetCell(
              row, column, std::to_string(row * kGridColumns + column),
              toolkit::CellKind::kNumber);
          !set) {
        return std::unexpected(set.error());
      }
    }
  }
  return grid->get().SetHeight(Length::Units(kGridHeight));
}

// The Scroll view section: twenty lines in a view 160 high.
Result<void> AddScrollView(Column &section) {
  const auto view = AddTo(section, std::make_unique<toolkit::ScrollView>());
  auto lines = std::make_unique<Column>();
  if (!view) {
    return std::unexpected(view.error());
  }
  for (int line = 1; line <= kLines; ++line) {
    if (const auto added =
            lines->Add(std::make_unique<Label>("Line " + std::to_string(line)));
        !added) {
      return std::unexpected(added.error());
    }
  }
  if (const auto set = view->get().SetContent(std::move(lines)); !set) {
    return std::unexpected(set.error());
  }
  return view->get().SetHeight(Length::Units(kScrollHeight));
}

}  // namespace

Result<BuiltPage> BuildCollectionsPage(PageHost &host) {
  auto page = PageBuilder::Make("Collections");
  if (!page) {
    return std::unexpected(page.error());
  }
  if (const auto built = All({InSection(*page, "List", AddList),
                              InSection(*page, "Grid",
                                        [&host](Column &section) {
                                          return AddGrid(host, section);
                                        }),
                              InSection(*page, "Scroll view", AddScrollView)});
      !built) {
    return std::unexpected(built.error());
  }
  return page->Finish();
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
