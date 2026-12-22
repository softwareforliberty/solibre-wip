#include "stock_icons.h"

#include <array>
#include <cstddef>

#include <solibre/toolkit/stock_icon.h>

#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/entry_texts.h>

namespace solibre::filechooser {

toolkit::StockIcon StockIconOf(fileoperations::EntryKind kind) {
  using toolkit::StockIcon;
  // In the order of `EntryKind`.
  static constexpr std::array<StockIcon, 10> kIcons{
      StockIcon::kFolder,   StockIcon::kDocument, StockIcon::kDocument,
      StockIcon::kDocument, StockIcon::kText,     StockIcon::kImage,
      StockIcon::kPdf,      StockIcon::kAudio,    StockIcon::kVideo,
      StockIcon::kArchive};
  return kIcons.at(static_cast<std::size_t>(kind));
}

toolkit::StockIcon StockIconOf(SidebarButton::Role role) {
  return role == SidebarButton::Role::kTrash ? toolkit::StockIcon::kTrash
                                             : toolkit::StockIcon::kFolder;
}

}  // namespace solibre::filechooser
