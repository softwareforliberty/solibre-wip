#include "document_state.h"

#include <algorithm>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/types.h>
#include "document_save_name.h"
#include "document_titles.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

namespace {

using Kind = Effect::Kind;

}  // namespace

Effects DocumentState::Save(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr || Waiting(doc)) {
    return {};
  }
  if (document->path.empty() || DialogOf(doc)) {
    return SaveAs(doc);
  }
  return {BeginWait(doc, Wait::Action::kSave)};
}

Effects DocumentState::SaveNow(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (document->path.empty() || DialogOf(doc)) {
    return SaveAsNow(doc);
  }
  return {WriteTo(*document, document->path, true)};
}

std::string DocumentState::SavedName(const std::string &name) const {
  if (name.empty() || name.find('.') != std::string::npos) {
    return name;
  }
  return name + extension_;
}

Effects DocumentState::SaveAs(DocId doc) {
  if (Find(doc) == nullptr || Waiting(doc)) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    return {RaiseDialog(*shown)};
  }
  return {BeginWait(doc, Wait::Action::kSaveAs)};
}

Effects DocumentState::SaveAsNow(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    return {RaiseDialog(*shown)};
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
  OpenDocument *document = FindDocument(doc);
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
  document->path = path;
  document->file = *result;
  document->edited = false;
  const std::string after = Title(doc);
  return before == after ? Effects{} : Effects{Retitled(doc, after)};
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
  writes_.push_back({doc, std::move(path)});
  return effect;
}

}  // namespace solibre::toolkit::detail
// jscpd:ignore-end
