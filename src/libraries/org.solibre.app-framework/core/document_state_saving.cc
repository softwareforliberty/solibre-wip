#include "document_state.h"

#include <algorithm>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include <solibre/app-framework/document_files.h>
#include "document_save_name.h"
#include "document_titles.h"
#include "save_start.h"

namespace solibre::appframework::detail {

namespace {

using Kind = Effect::Kind;

}  // namespace

Effects DocumentState::Save(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr || Waiting(doc)) {
    return {};
  }
  if (document->path.empty() || document->deleted || DialogOf(doc)) {
    return SaveAs(doc);
  }
  return {BeginWait(doc, Wait::Action::kSave)};
}

Effects DocumentState::SaveNow(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document != nullptr && document->tracked) {
    return Locate(doc, Wait::Action::kSave);
  }
  return SaveLocated(doc);
}

Effects DocumentState::SaveLocated(DocId doc) {
  const OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (document->path.empty() || document->deleted || DialogOf(doc)) {
    return SaveAsLocated(doc);
  }
  return {WriteTo(*document, document->path, true)};
}

std::string DocumentState::SavedName(const std::string &name) const {
  if (name.empty() || name.contains('.')) {
    return name;
  }
  return name + extension_;
}

Effects DocumentState::SaveAs(DocId doc) {
  return BeginWhenFree(doc, Wait::Action::kSaveAs);
}

Effects DocumentState::SaveAsNow(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document != nullptr && document->tracked && !DialogOf(doc)) {
    return Locate(doc, Wait::Action::kSaveAs);
  }
  return SaveAsLocated(doc);
}

Effects DocumentState::SaveAsLocated(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    return {RaiseDialog(*shown)};
  }
  if (document->deleted) {
    // R11: the file's last name in the last folder.
    const SaveStart start = SaveStartOf(document->path, default_name_);
    return {ShowSave(*document, start.folder, start.name)};
  }
  return {
      ShowSave(*document, "", SuggestedName(document->path, default_name_))};
}

Effects DocumentState::SaveChosen(DialogId dialog, const std::string &folder,
                                  const std::string &name, bool taken) {
  const ShownDialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != ShownDialog::Kind::kSave) {
    return {};
  }
  const DocId doc = shown->doc;
  Effects effects{CloseDialog(dialog)};
  const OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return effects;
  }
  const std::string path = JoinedPath(folder, name);
  if (taken) {
    effects.push_back(ShowAlert(AlertKind::kReplace, NameOf(path, 1), 0, doc));
    dialogs_.back().folder = folder;
    dialogs_.back().name = name;
    return effects;
  }
  effects.push_back(WriteTo(*document, path, false));
  return effects;
}

Effects DocumentState::Written(DocId doc,
                               const std::expected<FileId, int> &result) {
  const auto pending = std::ranges::find_if(
      writes_, [doc](const Pending &each) { return each.doc == doc; });
  OpenDocument *document = FindDocument(doc);
  if (pending == writes_.end() || document == nullptr) {
    std::erase_if(writes_,
                  [doc](const Pending &each) { return each.doc == doc; });
    return {};
  }
  const std::string path = pending->path;
  writes_.erase(pending);
  const bool closing = std::erase(after_save_, doc) > 0;
  if (!result) {
    // A save that doesn't finish ends the pending close and the quit.
    quitting_ = false;
    return {ShowAlert(AlertKind::kSaveFailed, NameOf(path, 1), result.error(),
                      doc)};
  }
  if (closing) {
    return Finish(doc);
  }
  const std::string before = Title(doc);
  // A save to a file the document didn't hold gives it a place in the recent
  // documents, and a watch when it has none (R8, R20).
  const bool gained = document->path != path || document->deleted;
  document->path = path;
  document->file = *result;
  document->edited = false;
  document->deleted = false;
  // R35: the file now holds the document, so a waiting Changed is dropped.
  document->pending_changed = false;
  const std::string after = Title(doc);
  Effects effects;
  if (before != after) {
    effects.push_back(Retitled(doc, after));
  }
  if (document->tracked) {
    effects.push_back(FollowOf(*document));
  } else if (gained) {
    effects.push_back(WatchOf(*document));
  }
  if (gained) {
    effects.push_back(RecentAddOf(*document));
  }
  return effects;
}

Effects DocumentState::OpenWindow() {
  if (const auto shown = OpenDialog()) {
    return {RaiseDialog(*shown)};
  }
  ShownDialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = ShownDialog::Kind::kOpen;
  dialogs_.push_back(dialog);
  Effect effect;
  effect.kind = Kind::kShowOpen;
  effect.dialog = dialog.id;
  if (const auto focused = FocusedDocument()) {
    effect.path = Find(*focused)->path;
  }
  return {effect};
}

Effects DocumentState::OpenChosen(DialogId dialog, const std::string &path) {
  const ShownDialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != ShownDialog::Kind::kOpen) {
    return {};
  }
  Effects effects{CloseDialog(dialog)};
  effects.push_back(Open(path).front());
  return effects;
}

// Shows `document`'s Save window with the name field and folder given.
Effect DocumentState::ShowSave(OpenDocument &document,
                               const std::string &folder,
                               const std::string &name) {
  ShownDialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = ShownDialog::Kind::kSave;
  dialog.doc = document.id;
  dialogs_.push_back(dialog);
  Effect effect;
  effect.kind = Kind::kShowSave;
  effect.dialog = dialog.id;
  effect.doc = document.id;
  effect.path = document.path;
  effect.folder = folder;
  effect.name = name;
  return effect;
}

// Begins writing `document` to `path`, which `Written` ends.
Effect DocumentState::WriteTo(const OpenDocument &document, std::string path,
                              bool replace) {
  const DocId doc = document.id;
  std::erase_if(writes_,
                [doc](const Pending &each) { return each.doc == doc; });
  Effect effect;
  effect.kind = Kind::kWrite;
  effect.doc = doc;
  effect.path = path;
  effect.replace = replace;
  writes_.push_back({.doc = doc, .path = std::move(path)});
  return effect;
}

}  // namespace solibre::appframework::detail
