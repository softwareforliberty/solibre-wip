#include "editor_state.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "save_name.h"
#include "titles.h"

namespace solibre::texteditor {

namespace {

using Kind = Effect::Kind;

}  // namespace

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
    effects.push_back(WriteTo(*document, JoinedPath(folder, name), true));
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

}  // namespace solibre::texteditor
