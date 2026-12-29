// The File menu's Open Recent submenu (file-tracking R19, R22, R23, R25): the
// recent documents newest first, then a separator and Clear Menu, rebuilt as
// the list changes.
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>

#include "core/document_state.h"
#include "core/recent_documents.h"
#include "document_impl.h"

namespace solibre::appframework {

void DocumentController::Impl::AddRecentMenu(toolkit::Menu &menu) {
  if (auto made = menu.AddSubmenu("Open Recent")) {
    recent_menu_ = &made->second.get();
  }
  RebuildRecentMenu();
}

void DocumentController::Impl::RebuildRecentMenu() {
  if (recent_menu_ == nullptr || shown_recent_ == recent_.Paths()) {
    return;
  }
  shown_recent_ = recent_.Paths();
  while (recent_menu_->Size() > 0 && recent_menu_->RemoveAt(0)) {
  }
  const std::vector<std::string> titles = recent_.Titles();
  const std::vector<std::string> paths = recent_.Paths();
  for (const auto &[title, path] : std::views::zip(titles, paths)) {
    if (auto item = recent_menu_->AddItem(title)) {
      item->get().OnPicked(Guarded([this, path] { OpenRecent(path); }));
    }
  }
  if (!titles.empty()) {
    toolkit::Ignore(recent_menu_->AddSeparator());
  }
  if (auto clear = recent_menu_->AddItem("Clear Menu")) {
    clear->get().OnPicked(Guarded([this] {
      recent_changed_ = recent_.Clear() || recent_changed_;
      KeepRecent();
    }));
    toolkit::Ignore(clear->get().SetEnabled(!titles.empty()));
  }
}

void DocumentController::Impl::OpenRecent(const std::string &path) {
  if (!PathExists(path)) {
    recent_changed_ = recent_.Drop(path) || recent_changed_;
  }
  Apply(detail::DocumentState::Open(path));
}

}  // namespace solibre::appframework
