#include "editor_state.h"

#include <algorithm>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "editor_ports.h"
#include "save_name.h"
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

// The path of the file `name` in `folder`.
std::string Joined(const std::string &folder, const std::string &name) {
  return folder.ends_with('/') ? folder + name : folder + '/' + name;
}

Effect Retitled(DocId doc, std::string title) {
  Effect effect;
  effect.kind = Kind::kRetitle;
  effect.doc = doc;
  effect.name = std::move(title);
  return effect;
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

Effects EditorState::Edited(DocId doc, bool edited) {
  Document *document = FindDocument(doc);
  if (document == nullptr || document->edited == edited) {
    return {};
  }
  document->edited = edited;
  return {Retitled(doc, Title(doc))};
}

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
  const std::string path = Joined(folder, name);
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

Effects EditorState::Pressed(DialogId dialog, Button button) {
  const Dialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != Dialog::Kind::kAlert) {
    return {};
  }
  const DocId doc = shown->doc;
  const AlertKind alert = shown->alert;
  const std::string folder = shown->folder;
  const std::string name = shown->name;
  Effects effects{CloseDialog(dialog)};
  if (alert == AlertKind::kSaveChanges) {
    return Decided(doc, button, std::move(effects));
  }
  Document *document = FindDocument(doc);
  if (alert != AlertKind::kReplace || document == nullptr) {
    return effects;
  }
  if (button == Button::kReplace) {
    effects.push_back(WriteTo(*document, Joined(folder, name), true));
  } else {
    effects.push_back(ShowSave(*document, folder, name));
  }
  return effects;
}

// What Save changes' button asks for, after its alert closed: Save writes (or
// shows the Save window) and closes the window once it is written, Don't Save
// closes the window, and Cancel keeps it and ends a quit.
Effects EditorState::Decided(DocId doc, Button button, Effects effects) {
  if (button == Button::kDontSave) {
    for (Effect &effect : Finish(doc)) {
      effects.push_back(std::move(effect));
    }
    return effects;
  }
  if (button != Button::kSave) {
    quitting_ = false;
    return effects;
  }
  if (std::ranges::find(after_save_, doc) == after_save_.end()) {
    after_save_.push_back(doc);
  }
  for (Effect &effect : Save(doc)) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects EditorState::Escaped(DialogId dialog) {
  const Dialog *shown = FindDialog(dialog);
  if (shown == nullptr) {
    return {};
  }
  if (shown->kind == Dialog::Kind::kAlert) {
    const bool cancels = shown->alert == AlertKind::kReplace ||
                         shown->alert == AlertKind::kSaveChanges;
    return Pressed(dialog, cancels ? Button::kCancel : Button::kOk);
  }
  // A Save window closed any way ends the save that waits for it, and a quit.
  if (std::erase(after_save_, shown->doc) > 0) {
    quitting_ = false;
  }
  return {CloseDialog(dialog)};
}

Effects EditorState::Close(DocId doc) {
  const Document *document = Find(doc);
  if (document == nullptr) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    Effect raise;
    raise.kind = Kind::kRaiseDialog;
    raise.dialog = *shown;
    return {raise};
  }
  if (document->edited) {
    return {ShowAlert(AlertKind::kSaveChanges,
                      NameOf(document->path, document->untitled), 0, doc)};
  }
  Remove(doc);
  Effect close;
  close.kind = Kind::kCloseDocument;
  close.doc = doc;
  return {close};
}

Effects EditorState::Gone(DocId doc) {
  if (Find(doc) == nullptr) {
    return {};
  }
  Effects effects;
  const std::vector<Dialog> shown = dialogs_;
  for (const Dialog &dialog : shown) {
    if (dialog.doc == doc && dialog.kind != Dialog::Kind::kOpen) {
      effects.push_back(CloseDialog(dialog.id));
    }
  }
  Remove(doc);
  for (Effect &effect : Walk()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects EditorState::Quit() {
  Effects effects;
  const std::vector<Dialog> shown = dialogs_;
  for (const Dialog &dialog : shown) {
    effects.push_back(CloseDialog(dialog.id));
  }
  // Every window closed ends the saves that waited for them.
  after_save_.clear();
  quitting_ = true;
  for (Effect &effect : Walk()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

bool EditorState::CanQuit() const {
  return dialogs_.empty() &&
         std::ranges::none_of(documents_,
                              [](const Document &each) { return each.edited; });
}

// The next step of a quit: Save changes for the first edited document, or,
// when none is left, the quit itself. A step that shows Save changes waits for
// its button.
Effects EditorState::Walk() {
  if (!quitting_ || std::ranges::any_of(dialogs_, [](const Dialog &each) {
        return each.alert == AlertKind::kSaveChanges &&
               each.kind == Dialog::Kind::kAlert;
      })) {
    return {};
  }
  const auto edited = std::ranges::find_if(
      documents_, [](const Document &each) { return each.edited; });
  if (edited == documents_.end()) {
    quitting_ = false;
    Effect quit;
    quit.kind = Kind::kQuit;
    return {quit};
  }
  return {ShowAlert(AlertKind::kSaveChanges,
                    NameOf(edited->path, edited->untitled), 0, edited->id)};
}

// Closes `doc`'s window, which a quit then goes on from.
Effects EditorState::Finish(DocId doc) {
  Remove(doc);
  Effect close;
  close.kind = Kind::kCloseDocument;
  close.doc = doc;
  Effects effects{close};
  for (Effect &effect : Walk()) {
    effects.push_back(std::move(effect));
  }
  return effects;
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
  const auto found = std::ranges::find_if(
      documents_, [doc](const Document &each) { return each.id == doc; });
  return found == documents_.end() ? nullptr : &*found;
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
