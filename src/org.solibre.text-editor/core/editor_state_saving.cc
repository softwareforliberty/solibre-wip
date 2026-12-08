#include "editor_state.h"

#include <algorithm>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "editor_ports.h"
#include "save_name.h"
#include "titles.h"

namespace solibre::texteditor {

namespace {

using Kind = Effect::Kind;

}  // namespace

Effects EditorState::Save(DocId doc) {
  Document *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (document->path.empty() || DialogOf(doc)) {
    return SaveAs(doc);
  }
  return {WriteTo(*document, document->path, true)};
}

Effects EditorState::SaveAs(DocId doc) {
  Document *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    Effect raise;
    raise.kind = Kind::kRaiseDialog;
    raise.dialog = *shown;
    return {raise};
  }
  return {ShowSave(*document, "", SuggestedName(document->path))};
}

Effects EditorState::SaveChosen(DialogId dialog, const std::string &folder,
                                const std::string &name, bool taken) {
  const Dialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != Dialog::Kind::kSave) {
    return {};
  }
  const DocId doc = shown->doc;
  Effects effects{CloseDialog(dialog)};
  Document *document = FindDocument(doc);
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

Effects EditorState::Written(DocId doc,
                             const std::expected<FileId, int> &result) {
  const auto pending = std::ranges::find_if(
      writes_, [doc](const Pending &each) { return each.doc == doc; });
  Document *document = FindDocument(doc);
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

Effects EditorState::OpenWindow() {
  if (const auto shown = OpenDialog()) {
    Effect raise;
    raise.kind = Kind::kRaiseDialog;
    raise.dialog = *shown;
    return {raise};
  }
  Dialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = Dialog::Kind::kOpen;
  dialogs_.push_back(dialog);
  Effect effect;
  effect.kind = Kind::kShowOpen;
  effect.dialog = dialog.id;
  if (const auto focused = FocusedDocument()) {
    effect.path = Find(*focused)->path;
  }
  return {effect};
}

Effects EditorState::OpenChosen(DialogId dialog, const std::string &path) {
  const Dialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != Dialog::Kind::kOpen) {
    return {};
  }
  Effects effects{CloseDialog(dialog)};
  effects.push_back(Open(path).front());
  return effects;
}

// Shows `document`'s Save window with the name field and folder given.
Effect EditorState::ShowSave(Document &document, const std::string &folder,
                             const std::string &name) {
  Dialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = Dialog::Kind::kSave;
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
Effect EditorState::WriteTo(const Document &document, std::string path,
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

}  // namespace solibre::texteditor
