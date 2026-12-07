#include "editor_state.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "editor_ports.h"
#include "titles.h"

namespace solibre::texteditor {

namespace {

using Kind = Effect::Kind;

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

Effects EditorState::Pressed(DialogId dialog, Button button) {
  static_cast<void>(button);
  const auto shown = std::ranges::find_if(
      alerts_, [dialog](const Alert &each) { return each.dialog == dialog; });
  if (shown == alerts_.end()) {
    return {};
  }
  alerts_.erase(shown);
  Effect close;
  close.kind = Kind::kCloseDialog;
  close.dialog = dialog;
  return {close};
}

Effects EditorState::Escaped(DialogId dialog) {
  return Pressed(dialog, Button::kOk);
}

const Document *EditorState::Find(DocId doc) const {
  const auto found = std::ranges::find_if(
      documents_, [doc](const Document &each) { return each.id == doc; });
  return found == documents_.end() ? nullptr : &*found;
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

MenuState EditorState::Menu() const { return {.close = !documents_.empty()}; }

std::vector<DialogId> EditorState::Alerts() const {
  std::vector<DialogId> shown;
  shown.reserve(alerts_.size());
  for (const Alert &alert : alerts_) {
    shown.push_back(alert.dialog);
  }
  return shown;
}

Effect EditorState::ShowAlert(AlertKind kind, const std::string &name,
                              int error) {
  Alert alert;
  alert.dialog = next_dialog_++;
  alert.kind = kind;
  alerts_.push_back(alert);
  Effect effect;
  effect.kind = Kind::kShowAlert;
  effect.dialog = alert.dialog;
  effect.alert = kind;
  effect.name = name;
  effect.error = error;
  return effect;
}

// Forgets `doc`, which is closed.
void EditorState::Remove(DocId doc) {
  std::erase_if(documents_,
                [doc](const Document &each) { return each.id == doc; });
  std::erase(recent_, doc);
}

}  // namespace solibre::texteditor
