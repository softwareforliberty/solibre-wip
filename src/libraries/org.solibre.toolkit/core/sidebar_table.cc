#include "sidebar_table.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace solibre::toolkit::detail {

void SidebarTable::Build(const std::vector<std::optional<TablePage>> &pages) {
  rows_.clear();
  std::optional<std::string> header;
  for (std::size_t index = 0; index < pages.size(); ++index) {
    const std::optional<TablePage> &page = pages.at(index);
    if (!page || !page->listed) {
      continue;
    }
    if (page->header && page->header != header) {
      rows_.push_back({.kind = TableRowKind::kHeader,
                       .header = *page->header,
                       .page = 0,
                       .section = std::nullopt});
    }
    if (page->header) {
      header = page->header;
    }
    rows_.push_back({.kind = TableRowKind::kPage,
                     .header = "",
                     .page = index,
                     .section = std::nullopt});
    for (std::size_t section = 0; section < page->children; ++section) {
      rows_.push_back({.kind = TableRowKind::kChild,
                       .header = "",
                       .page = index,
                       .section = section});
    }
  }
}

std::optional<std::size_t> SidebarTable::PlaceOf(
    std::size_t page, std::optional<std::size_t> section) const {
  const auto found = std::ranges::find_if(rows_, [&](const TableRow &row) {
    return row.kind != TableRowKind::kHeader && row.page == page &&
           row.section == section;
  });
  if (found == rows_.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - rows_.begin());
}

}  // namespace solibre::toolkit::detail
