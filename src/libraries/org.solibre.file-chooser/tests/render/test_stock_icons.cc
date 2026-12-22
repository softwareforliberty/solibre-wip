// Covers: file-libraries R12
//
// The stock icon of each entry kind and each sidebar role.
#include "views/stock_icons.h"

#include <solibre/toolkit/stock_icon.h>

#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/entry_texts.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::filechooser::SidebarButton;
using solibre::filechooser::StockIconOf;
using solibre::fileoperations::EntryKind;
using solibre::testing::Expect;
using solibre::toolkit::StockIcon;

// Covers: file-libraries R12: each kind of document has its own icon, and a
// folder its own.
void TestEachKindOfDocumentHasItsOwnIcon() {
  Expect(StockIconOf(EntryKind::kFolder) == StockIcon::kFolder);
  Expect(StockIconOf(EntryKind::kText) == StockIcon::kText);
  Expect(StockIconOf(EntryKind::kImage) == StockIcon::kImage);
  Expect(StockIconOf(EntryKind::kPdf) == StockIcon::kPdf);
  Expect(StockIconOf(EntryKind::kAudio) == StockIcon::kAudio);
  Expect(StockIconOf(EntryKind::kVideo) == StockIcon::kVideo);
  Expect(StockIconOf(EntryKind::kArchive) == StockIcon::kArchive);
}

// Covers: file-libraries R12: a plain document, a link and any other kind show
// the document icon.
void TestOtherKindsShowTheDocumentIcon() {
  Expect(StockIconOf(EntryKind::kDocument) == StockIcon::kDocument);
  Expect(StockIconOf(EntryKind::kLink) == StockIcon::kDocument);
  Expect(StockIconOf(EntryKind::kOther) == StockIcon::kDocument);
}

// Covers: file-libraries R12: the Trash button shows the Trash's icon, every
// other button the folder's.
void TestTheTrashButtonShowsTheTrashIcon() {
  Expect(StockIconOf(SidebarButton::Role::kTrash) == StockIcon::kTrash);
  Expect(StockIconOf(SidebarButton::Role::kPlace) == StockIcon::kFolder);
  Expect(StockIconOf(SidebarButton::Role::kPinned) == StockIcon::kFolder);
}

}  // namespace

int main() {
  TestEachKindOfDocumentHasItsOwnIcon();
  TestOtherKindsShowTheDocumentIcon();
  TestTheTrashButtonShowsTheTrashIcon();
  return check_status();
}
