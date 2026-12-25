#include "document_state.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "document_save_name.h"
#include "document_titles.h"

namespace solibre::appframework::detail {

namespace {

using Kind = Effect::Kind;

void Append(Effects &to, Effects from) {
  for (Effect &effect : from) {
    to.push_back(std::move(effect));
  }
}

// The button an alert's Escape presses: its cancel, or its OK.
AlertButton EscapeButton(AlertKind alert) {
  switch (alert) {
    case AlertKind::kReplace:
    case AlertKind::kSaveChanges:
      return AlertButton::kCancel;
    case AlertKind::kChanged:
      return AlertButton::kKeepAsIs;
    case AlertKind::kNotAFile:
    case AlertKind::kNoMemory:
    case AlertKind::kUnreadable:
    case AlertKind::kOpenFailed:
    case AlertKind::kSaveFailed:
    case AlertKind::kTooBig:
      break;
  }
  return AlertButton::kOk;
}

}  // namespace

Effects DocumentState::Close(DocId doc) {
  return BeginWhenFree(doc, Wait::Action::kClose);
}

Effects DocumentState::BeginWhenFree(DocId doc, Wait::Action action) {
  if (Find(doc) == nullptr || Waiting(doc)) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    return {RaiseDialog(*shown)};
  }
  return {BeginWait(doc, action)};
}

Effects DocumentState::CloseNow(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr) {
    return {};
  }
  if (const auto shown = DialogOf(doc)) {
    return {RaiseDialog(*shown)};
  }
  if (document->edited) {
    return {ShowAlert(AlertKind::kSaveChanges,
                      NameOf(document->path, document->untitled), 0, doc)};
  }
  return Closed(doc);
}

Effects DocumentState::Gone(DocId doc) {
  if (Find(doc) == nullptr) {
    return {};
  }
  Effects effects;
  const std::vector<ShownDialog> shown = dialogs_;
  for (const ShownDialog &dialog : shown) {
    if (dialog.doc == doc && dialog.kind != ShownDialog::Kind::kOpen) {
      effects.push_back(CloseDialog(dialog.id));
    }
  }
  const bool quit_wait = std::ranges::any_of(waits_, [doc](const Wait &each) {
    return each.doc == doc && each.action == Wait::Action::kQuit;
  });
  Append(effects, UnwatchBeforeRemoval(doc));
  Remove(doc);
  Append(effects, Walk());
  if (quit_wait) {
    Append(effects, EndedQuitWait());
  }
  Append(effects, ReleaseHeldQuit());
  return effects;
}

Effects DocumentState::Quit() {
  if (!waits_.empty()) {
    quit_held_ = true;
    return {};
  }
  Effects settles;
  for (const OpenDocument &document : documents_) {
    settles.push_back(BeginWait(document.id, Wait::Action::kQuit));
  }
  return settles.empty() ? QuitNow() : settles;
}

Effects DocumentState::QuitNow() {
  Effects effects;
  const std::vector<ShownDialog> shown = dialogs_;
  for (const ShownDialog &dialog : shown) {
    effects.push_back(CloseDialog(dialog.id));
    // R18: a quit closes a Changed alert as Keep As-Is.
    if (dialog.kind == ShownDialog::Kind::kAlert &&
        dialog.alert == AlertKind::kChanged) {
      Append(effects, KeepAsIs(dialog.doc));
    }
  }
  // Every window closed ends the saves that waited for them.
  after_save_.clear();
  quitting_ = true;
  for (Effect &effect : Walk()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

bool DocumentState::CanQuit() const {
  return dialogs_.empty() &&
         std::ranges::none_of(
             documents_, [](const OpenDocument &each) { return each.edited; });
}

// The next step of a quit: Save changes for the first edited document, or,
// when none is left, the quit itself. A step that shows Save changes waits for
// its button.
Effects DocumentState::Walk() {
  if (!quitting_ || std::ranges::any_of(dialogs_, [](const ShownDialog &each) {
        return each.alert == AlertKind::kSaveChanges &&
               each.kind == ShownDialog::Kind::kAlert;
      })) {
    return {};
  }
  const auto edited = std::ranges::find_if(
      documents_, [](const OpenDocument &each) { return each.edited; });
  if (edited == documents_.end()) {
    quitting_ = false;
    Effect quit;
    quit.kind = Kind::kQuit;
    return {quit};
  }
  return {ShowAlert(AlertKind::kSaveChanges,
                    NameOf(edited->path, edited->untitled), 0, edited->id)};
}

Effects DocumentState::Closed(DocId doc) {
  Effects effects = UnwatchBeforeRemoval(doc);
  Remove(doc);
  Effect close;
  close.kind = Kind::kCloseDocument;
  close.doc = doc;
  effects.push_back(close);
  return effects;
}

// Closes `doc`'s window, which a quit then goes on from.
Effects DocumentState::Finish(DocId doc) {
  Effects effects = Closed(doc);
  for (Effect &effect : Walk()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects DocumentState::Pressed(DialogId dialog, AlertButton button) {
  const ShownDialog *shown = FindDialog(dialog);
  if (shown == nullptr || shown->kind != ShownDialog::Kind::kAlert) {
    return {};
  }
  const DocId doc = shown->doc;
  Effects effects = PressedAlert(dialog, button);
  // R35: the Changed alert that waited behind this one shows now.
  ReleaseChanged(doc, effects);
  return effects;
}

Effects DocumentState::PressedAlert(DialogId dialog, AlertButton button) {
  const ShownDialog *shown = FindDialog(dialog);
  const DocId doc = shown->doc;
  const AlertKind alert = shown->alert;
  const std::string folder = shown->folder;
  const std::string name = shown->name;
  Effects effects{CloseDialog(dialog)};
  if (alert == AlertKind::kSaveChanges) {
    return Decided(doc, button, std::move(effects));
  }
  if (alert == AlertKind::kChanged) {
    if (button == AlertButton::kReload) {
      // R15: the edit settles first.
      effects.push_back(BeginWait(doc, Wait::Action::kReload));
    } else {
      Append(effects, KeepAsIs(doc));
    }
    return effects;
  }
  OpenDocument *document = FindDocument(doc);
  if (alert != AlertKind::kReplace || document == nullptr) {
    return effects;
  }
  if (button == AlertButton::kReplace) {
    effects.push_back(WriteTo(*document, JoinedPath(folder, name), true));
  } else {
    effects.push_back(ShowSave(*document, folder, name));
  }
  return effects;
}

// What Save changes' button asks for, after its alert closed: Save writes (or
// shows the Save window) and closes the window once it is written, Don't Save
// closes the window, and Cancel keeps it and ends a quit.
Effects DocumentState::Decided(DocId doc, AlertButton button, Effects effects) {
  if (button == AlertButton::kDontSave) {
    for (Effect &effect : Finish(doc)) {
      effects.push_back(std::move(effect));
    }
    return effects;
  }
  if (button != AlertButton::kSave) {
    quitting_ = false;
    return effects;
  }
  if (std::ranges::find(after_save_, doc) == after_save_.end()) {
    after_save_.push_back(doc);
  }
  for (Effect &effect : SaveNow(doc)) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects DocumentState::Escaped(DialogId dialog) {
  const ShownDialog *shown = FindDialog(dialog);
  if (shown == nullptr) {
    return {};
  }
  if (shown->kind == ShownDialog::Kind::kAlert) {
    return Pressed(dialog, EscapeButton(shown->alert));
  }
  // A Save window closed any way ends the save that waits for it, and a quit.
  const DocId doc = shown->doc;
  if (std::erase(after_save_, doc) > 0) {
    quitting_ = false;
  }
  Effects effects{CloseDialog(dialog)};
  ReleaseChanged(doc, effects);
  return effects;
}

}  // namespace solibre::appframework::detail
