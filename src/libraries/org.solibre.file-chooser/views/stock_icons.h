// The stock icon of each entry kind and sidebar role (file-libraries R12): the
// one place the chooser names an icon. The icon theme holds the rasters.
#ifndef SOLIBRE_FILE_CHOOSER_VIEWS_STOCK_ICONS_H_
#define SOLIBRE_FILE_CHOOSER_VIEWS_STOCK_ICONS_H_

#include <solibre/toolkit/stock_icon.h>

#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/entry_texts.h>

namespace solibre::filechooser {

/// The icon of an entry of `kind`: its own for a folder and each kind of
/// document, and the document icon for a link and any other kind.
[[nodiscard]] toolkit::StockIcon StockIconOf(fileoperations::EntryKind kind);

/// The icon of a sidebar button of `role`: the Trash's, else the folder's.
[[nodiscard]] toolkit::StockIcon StockIconOf(SidebarButton::Role role);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_VIEWS_STOCK_ICONS_H_
