// How the controller follows each document's file and keeps the recent
// documents (file-tracking R8 to R13, R20 to R27): the watch on the watcher's
// descriptor, the reports it gives, and the file's place before a save.
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/recent_store.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/ports.h>
#include <solibre/file-operations/system.h>
#include <solibre/file-operations/watcher.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/descriptor_watch.h>

#include "core/document_state.h"
#include "core/recent_documents.h"
#include "document_impl.h"

namespace solibre::appframework {

namespace {

using fileoperations::WatchReport;
using fileoperations::WatchStart;

// The identity the watcher compares a file with: the one the app read.
fileoperations::Identity IdentityOf(FileId file) {
  return {.device = file.device, .inode = file.inode};
}

}  // namespace

// R8: with no watcher given, the system's, or none, and every document is
// untracked then; R26, R24: the recent documents as kept, less what names
// nothing.
void DocumentController::Impl::StartTracking() {
  if (watcher_ == nullptr) {
    if (auto opened = fileoperations::SysFileWatcher::Open()) {
      own_watcher_ = std::move(*opened);
      watcher_ = own_watcher_.get();
    }
  }
  if (watcher_ != nullptr) {
    auto watch = application_->Watch(watcher_->Descriptor(),
                                     Guarded([this] { OnReports(); }));
    if (watch) {
      watch_ = std::move(*watch);
    }
  }
  if (recent_store_ == nullptr) {
    own_recent_store_ = MakeRecentStore(*application_);
    recent_store_ = own_recent_store_.get();
  }
  kept_ = recent_store_->Load();
  // The list is kept newest first: adding from the oldest keeps its order.
  for (const std::string &path : std::views::reverse(kept_)) {
    static_cast<void>(recent_.Add(path));
  }
  static_cast<void>(recent_.KeepExisting(
      [this](const std::string &path) { return PathExists(path); }));
  KeepRecent();
}

bool DocumentController::Impl::PathExists(const std::string &path) const {
  return files_->Exists(fileoperations::Parent(path),
                        fileoperations::BaseName(path));
}

// R8, R3: the file read is watched, and `Tracked` follows the watch made; a
// file at the path that is not the one read is a Changed at once.
detail::Effects DocumentController::Impl::Watch(const detail::Effect &effect) {
  if (watcher_ == nullptr || !effect.file) {
    return {};
  }
  const auto started =
      watcher_->Watch(effect.path, IdentityOf(*effect.file), effect.doc);
  state_.Tracked(effect.doc, started.has_value());
  if (started && *started == WatchStart::kChanged) {
    return state_.Changed(effect.doc);
  }
  return {};
}

// R12: the watch follows the file a save or a reload gave the document; a
// watch that can't leaves the document untracked.
void DocumentController::Impl::Follow(const detail::Effect &effect) {
  if (watcher_ == nullptr || watcher_->Follow(effect.doc, effect.path)) {
    return;
  }
  watcher_->End(effect.doc);
  state_.Tracked(effect.doc, false);
}

detail::Location DocumentController::Impl::WhereIs(detail::DocId doc) const {
  detail::Location where;
  if (watcher_ != nullptr) {
    where.path = watcher_->Path(doc);
  }
  if (where.path) {
    where.in_trash =
        fileoperations::Below(*where.path, fileoperations::TrashFolder());
  }
  return where;
}

// R10: where the file is now, for what waits on it.
detail::Effects DocumentController::Impl::Locate(detail::DocId doc) {
  return state_.Located(doc, WhereIs(doc));
}

// R9, R11, R13, R14: what the watcher reports of each file.
void DocumentController::Impl::OnReports() {
  if (watcher_ == nullptr) {
    return;
  }
  const std::string trash = fileoperations::TrashFolder();
  for (const WatchReport &report : watcher_->TakeReports()) {
    const auto doc = static_cast<detail::DocId>(report.key);
    switch (report.kind) {
      case WatchReport::Kind::kMoved:
        Apply(state_.Moved(doc, report.path,
                           fileoperations::Below(report.path, trash)));
        break;
      case WatchReport::Kind::kDeleted:
        Apply(state_.Deleted(doc));
        break;
      case WatchReport::Kind::kChanged:
        Apply(state_.Changed(doc));
        break;
    }
  }
}

// R20, R21: the list takes the change; it is written once the effects being
// carried are done.
void DocumentController::Impl::Recent(const detail::Effect &effect) {
  bool changed = false;
  switch (effect.kind) {
    case detail::Effect::Kind::kRecentAdd:
      changed = recent_.Add(effect.path);
      break;
    case detail::Effect::Kind::kRecentMove:
      changed = recent_.Move(effect.previous, effect.path);
      break;
    default:
      changed = recent_.Drop(effect.path);
      break;
  }
  recent_changed_ = recent_changed_ || changed;
}

// R10, R26: each tracked document's file is asked for before the list is
// written, so a folder renamed above one is followed in it; a list that
// equals what was last written isn't written again, and one that can't be
// stays in memory for the next change.
void DocumentController::Impl::KeepRecent() {
  if (keeping_) {
    return;
  }
  keeping_ = true;
  while (recent_changed_) {
    recent_changed_ = false;
    std::vector<detail::DocId> tracked;
    for (const detail::OpenDocument &document : state_.Documents()) {
      if (document.tracked) {
        tracked.push_back(document.id);
      }
    }
    for (const detail::DocId doc : tracked) {
      Apply(Locate(doc));
    }
  }
  keeping_ = false;
  if (recent_.Paths() != kept_ && recent_store_->Store(recent_.Paths())) {
    kept_ = recent_.Paths();
  }
  RebuildRecentMenu();
}

// R11: the Save window of a deleted document begins in its file's last folder
// when that is below the home folder, outside the Trash, and exists. Any
// other folder the state gives, such as the one a Replace the user declined
// was chosen in, is the user's own.
std::string DocumentController::Impl::SaveFolder(
    const detail::Effect &effect) const {
  const detail::OpenDocument *saved = state_.Find(effect.doc);
  if (saved == nullptr || !saved->deleted ||
      effect.folder != fileoperations::Parent(saved->path)) {
    return effect.folder;
  }
  const std::string &folder = effect.folder;
  const bool allowed =
      fileoperations::AtOrBelow(folder, fileoperations::HomeFolder()) &&
      !fileoperations::AtOrBelow(folder, fileoperations::TrashFolder());
  return allowed && PathExists(folder) ? folder : std::string();
}

detail::Effects DocumentController::Impl::Track(const detail::Effect &effect) {
  switch (effect.kind) {
    case detail::Effect::Kind::kWatch:
      return Watch(effect);
    case detail::Effect::Kind::kLocate:
      return Locate(effect.doc);
    case detail::Effect::Kind::kReload:
      return Reload(effect.doc);
    case detail::Effect::Kind::kFollow:
      Follow(effect);
      break;
    case detail::Effect::Kind::kUnwatch:
      if (watcher_ != nullptr) {
        watcher_->End(effect.doc);
      }
      break;
    case detail::Effect::Kind::kRecentAdd:
    case detail::Effect::Kind::kRecentMove:
    case detail::Effect::Kind::kRecentDrop:
      Recent(effect);
      break;
    default:
      Act(effect);
      break;
  }
  return {};
}

}  // namespace solibre::appframework
