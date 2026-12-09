#include "editor_state.h"

#include <algorithm>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "editor_ports.h"
#include "titles.h"

namespace solibre::texteditor {

namespace {

using Kind = Effect::Kind;

// The document of `documents` with the id `doc`, over either constness, or
// null.
template <typename Documents>
auto *FindById(Documents &documents, DocId doc) {
  const auto found = std::ranges::find_if(
      documents, [doc](const Document &each) { return each.id == doc; });
  return found == documents.end() ? nullptr : &*found;
}

AlertKind AlertOf(const ReadFailure &failure) {
  switch (failure.kind) {
    case ReadFailure::Kind::kNotAFile:
      return AlertKind::kNotAFile;
    case ReadFailure::Kind::kNoMemory:
      return AlertKind::kNoMemory;
    case ReadFailure::Kind::kError:
      break;
  }
  return AlertKind::kOpenFailed;
}

}  // namespace

Effects EditorState::Start(bool opening) {
  return opening ? Effects{} : ShowUntitled();
}

Effects EditorState::Reopen() { return ShowUntitled(); }

Effects EditorState::New() { return ShowUntitled(); }

// A new document with no file, numbered from the lowest number no open
// untitled document has, which has the keyboard focus as it opens.
Effects EditorState::ShowUntitled() {
  std::vector<int> taken;
  for (const Document &document : documents_) {
    if (document.path.empty()) {
      taken.push_back(document.untitled);
    }
  }
  Document document;
  document.id = next_doc_++;
  document.untitled = LowestFreeUntitled(taken);
  documents_.push_back(document);
  recent_.insert(recent_.begin(), document.id);
  Effect effect;
  effect.kind = Kind::kShowDocument;
  effect.doc = document.id;
  effect.name = Title(document.id);
  return {effect};
}

Effects EditorState::Open(const std::string &path) {
  Effect effect;
  effect.kind = Kind::kRead;
  effect.path = path;
  return {effect};
}

Effects EditorState::ReadDone(const std::string &path,
                              const OpenResult &result) {
  if (const auto *text = std::get_if<ReadText>(&result)) {
    const auto held = std::ranges::find_if(
        documents_,
        [text](const Document &each) { return each.file == text->file; });
    Effect effect;
    if (held != documents_.end()) {
      effect.kind = Kind::kRaiseDocument;
      effect.doc = held->id;
      return {effect};
    }
    Document document;
    document.id = next_doc_++;
    document.path = path;
    document.file = text->file;
    document.ending = text->ending;
    documents_.push_back(document);
    recent_.insert(recent_.begin(), document.id);
    effect.kind = Kind::kShowDocument;
    effect.doc = document.id;
    effect.path = path;
    effect.name = Title(document.id);
    return {effect};
  }
  const std::string name = NameOf(path, 1);
  if (const auto *failure = std::get_if<ReadFailure>(&result)) {
    return {ShowAlert(AlertOf(*failure), name, failure->error)};
  }
  return {ShowAlert(AlertKind::kNotText, name, 0)};
}

Effects EditorState::TextRefused(DocId doc) {
  const Document *document = Find(doc);
  if (document == nullptr) {
    return {};
  }
  const std::string name = NameOf(document->path, document->untitled);
  Remove(doc);
  Effect close;
  close.kind = Kind::kCloseDocument;
  close.doc = doc;
  return {close, ShowAlert(AlertKind::kNoMemory, name, 0)};
}

void EditorState::Focused(DocId doc) {
  const auto at = std::ranges::find(recent_, doc);
  if (at != recent_.end()) {
    std::rotate(recent_.begin(), at, at + 1);
  }
}

Effects EditorState::Edited(DocId doc, bool edited) {
  Document *document = FindDocument(doc);
  if (document == nullptr || document->edited == edited) {
    return {};
  }
  document->edited = edited;
  return {Retitled(doc, Title(doc))};
}

Effect EditorState::Retitled(DocId doc, std::string title) {
  Effect effect;
  effect.kind = Kind::kRetitle;
  effect.doc = doc;
  effect.name = std::move(title);
  return effect;
}

const Document *EditorState::Find(DocId doc) const {
  return FindById(documents_, doc);
}

std::string EditorState::Title(DocId doc) const {
  const Document *document = Find(doc);
  return document == nullptr
             ? std::string()
             : TitleOf(document->path, document->untitled, document->edited);
}

std::optional<DocId> EditorState::FocusedDocument() const {
  if (recent_.empty()) {
    return std::nullopt;
  }
  return recent_.front();
}

MenuState EditorState::Menu() const {
  const bool any = !documents_.empty();
  return {.close = any, .save = any, .save_as = any};
}

std::vector<DialogId> EditorState::Alerts() const {
  std::vector<DialogId> shown;
  for (const Dialog &dialog : dialogs_) {
    if (dialog.kind == Dialog::Kind::kAlert) {
      shown.push_back(dialog.id);
    }
  }
  return shown;
}

std::optional<DialogId> EditorState::DialogOf(DocId doc) const {
  const auto found = std::ranges::find_if(dialogs_, [doc](const Dialog &each) {
    return each.doc == doc && each.kind != Dialog::Kind::kOpen;
  });
  if (found == dialogs_.end()) {
    return std::nullopt;
  }
  return found->id;
}

std::optional<DialogId> EditorState::OpenDialog() const {
  const auto found = std::ranges::find_if(dialogs_, [](const Dialog &each) {
    return each.kind == Dialog::Kind::kOpen;
  });
  if (found == dialogs_.end()) {
    return std::nullopt;
  }
  return found->id;
}

Effect EditorState::ShowAlert(AlertKind kind, const std::string &name,
                              int error, DocId doc) {
  Dialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = Dialog::Kind::kAlert;
  dialog.alert = kind;
  dialog.doc = doc;
  dialogs_.push_back(dialog);
  Effect effect;
  effect.kind = Kind::kShowAlert;
  effect.dialog = dialog.id;
  effect.alert = kind;
  effect.name = name;
  effect.error = error;
  return effect;
}

// Raises the dialog or alert that already asks about a document.
Effect EditorState::RaiseDialog(DialogId dialog) {
  Effect effect;
  effect.kind = Kind::kRaiseDialog;
  effect.dialog = dialog;
  return effect;
}

// Closes the dialog or alert, which is forgotten.
Effect EditorState::CloseDialog(DialogId dialog) {
  std::erase_if(dialogs_,
                [dialog](const Dialog &each) { return each.id == dialog; });
  Effect effect;
  effect.kind = Kind::kCloseDialog;
  effect.dialog = dialog;
  return effect;
}

EditorState::Dialog *EditorState::FindDialog(DialogId id) {
  const auto found = std::ranges::find_if(
      dialogs_, [id](const Dialog &each) { return each.id == id; });
  return found == dialogs_.end() ? nullptr : &*found;
}

Document *EditorState::FindDocument(DocId doc) {
  return FindById(documents_, doc);
}

// Forgets `doc`, which is closed.
void EditorState::Remove(DocId doc) {
  std::erase_if(documents_,
                [doc](const Document &each) { return each.id == doc; });
  std::erase(recent_, doc);
  std::erase(after_save_, doc);
  std::erase_if(writes_,
                [doc](const Pending &each) { return each.doc == doc; });
}

}  // namespace solibre::texteditor
