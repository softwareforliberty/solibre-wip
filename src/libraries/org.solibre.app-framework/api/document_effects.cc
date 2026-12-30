// Carrying out what the document state asks for: reading and writing files,
// showing windows, alerts and choosers, and settling the documents.
// jscpd:ignore-start (each file names the headers it uses)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/undo_stack.h>

#include "core/alert_texts.h"
#include "core/document_state.h"
#include "document_impl.h"
// jscpd:ignore-end

namespace solibre::appframework {

namespace {

using toolkit::ButtonRole;
using toolkit::Dialog;
using toolkit::DialogButton;
using toolkit::Error;
using toolkit::Ignore;
using toolkit::MessageDialog;
using toolkit::PromptDialog;
using toolkit::Window;

using detail::AlertButton;
using detail::AlertKind;
using detail::DialogId;
using detail::DocId;
using detail::Effect;
using detail::Effects;
using detail::OpenResult;

// The error that ends the run: the first refusal of the untitled window of a
// start that opens nothing.
std::optional<Error> FailedStart(std::optional<Error> failed,
                                 const std::string &path, Error refusal) {
  if (path.empty() && !failed) {
    return refusal;
  }
  return failed;
}

}  // namespace

// Carries out each effect, in order. What a carried effect makes the state say
// comes after the effects already waiting, so none is carried out within
// another.
void DocumentController::Impl::Apply(const Effects &effects) {
  pending_.insert(pending_.end(), effects.begin(), effects.end());
  if (draining_) {
    return;
  }
  draining_ = true;
  while (!pending_.empty()) {
    const Effect effect = std::move(pending_.front());
    pending_.pop_front();
    const Effects more = Carry(effect);
    pending_.insert(pending_.end(), more.begin(), more.end());
  }
  draining_ = false;
  // A document the state no longer holds, whose window ended of itself or
  // never was, goes as well.
  for (auto each = entries_.begin(); each != entries_.end();) {
    if (state_.Find(each->first) == nullptr) {
      each->second.closing = true;
      dropped_.push_back(std::move(each->second));
      each = entries_.erase(each);
    } else {
      ++each;
    }
  }
  // What was read for a document that is not shown, and the documents closed.
  staged_.reset();
  dropped_.clear();
  dropped_chooser_links_.clear();
  UpdateMenus();
  KeepRecent();
}

Effects DocumentController::Impl::Carry(const Effect &effect) {
  switch (effect.kind) {
    case Effect::Kind::kRead:
      return Read(effect.path);
    case Effect::Kind::kShowDocument:
      return ShowDocument(effect);
    case Effect::Kind::kSettle:
      return Settle(effect.doc);
    case Effect::Kind::kShowSave:
    case Effect::Kind::kShowOpen:
      return ShowChooser(effect);
    case Effect::Kind::kShowAlert:
      return ShowAlert(effect);
    case Effect::Kind::kWrite:
      return Write(effect);
    default:
      return Track(effect);
  }
}

void DocumentController::Impl::Act(const Effect &effect) {
  const auto found = entries_.find(effect.doc);
  Window *window = found == entries_.end() ? nullptr : found->second.window;
  switch (effect.kind) {
    case Effect::Kind::kRaiseDocument:
      if (window != nullptr) {
        Ignore(window->Raise());
      }
      break;
    case Effect::Kind::kRetitle:
      if (window != nullptr) {
        Ignore(window->SetTitle(effect.name));
      }
      break;
    case Effect::Kind::kCloseDocument:
      CloseDocument(effect.doc);
      break;
    case Effect::Kind::kCloseDialog:
      CloseDialog(effect.dialog);
      break;
    case Effect::Kind::kRaiseDialog:
      RaiseDialog(effect.dialog);
      break;
    case Effect::Kind::kQuit:
      application_->Quit(0);
      break;
    default:
      break;
  }
}

// Reads `path` and has a document of the app take the bytes, which keeps them
// for the window the state may ask for.
Effects DocumentController::Impl::Read(const std::string &path) {
  auto bytes = files_->Read(path);
  if (!bytes) {
    return state_.ReadDone(path, OpenResult(bytes.error()));
  }
  const FileId file = bytes->file;
  auto document = make_();
  const auto taken = document->Read(std::move(*bytes));
  if (!taken) {
    return state_.ReadDone(path, OpenResult(taken.error()));
  }
  staged_ = std::move(document);
  staged_path_ = path;
  return state_.ReadDone(path, OpenResult(file));
}

// Makes the document's window, holding what was just read, or empty for an
// untitled document.
Effects DocumentController::Impl::ShowDocument(const Effect &effect) {
  const DocId doc = effect.doc;
  Entry entry;
  if (staged_ && staged_path_ == effect.path && !effect.path.empty()) {
    entry.document = std::move(staged_);
  } else {
    entry.document = make_();
  }
  staged_.reset();
  Bind(doc, entry);
  auto window = entry.document->Show(effect.name);
  if (!window) {
    entries_.emplace(doc, std::move(entry));
    // The document can't hold its content: No memory shows. Any other refusal
    // is the display's, and the document goes; only the untitled window of a
    // start that opens nothing ends the run (R22).
    if (window.error() == Error::kNoMemory) {
      return state_.ContentRefused(doc);
    }
    failed_ = FailedStart(failed_, effect.path, window.error());
    return state_.Gone(doc);
  }
  Window &shown = window->get();
  shown.SetUndoStack(entry.document->UndoStack());
  entry.window = &shown;
  entries_.emplace(doc, std::move(entry));
  shown.OnClose([this, doc, life = std::weak_ptr<int>(life_)] {
    if (!life.expired()) {
      Apply(state_.Close(doc));
    }
    // The state closes the window, if it is to close.
    return false;
  });
  shown.OnFocused([this, doc, life = std::weak_ptr<int>(life_)](bool focused) {
    if (focused && !life.expired()) {
      Focused(doc);
    }
  });
  shown.OnClosed(Guarded([this, doc] { Gone(doc); }));
  return {};
}

// Has the document end any edit open, and tells the state when it has: from
// the loop, never inside the call (R27).
Effects DocumentController::Impl::Settle(DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end()) {
    return state_.Settled(doc, true);
  }
  // Shared by the call and what it was given: whether the call is still
  // running, and whether it was answered.
  struct Call {
    bool inside = true;
    bool answered = false;
  };
  const auto call = std::make_shared<Call>();
  found->second.document->Settle(
      [this, doc, call, life = std::weak_ptr<int>(life_)](bool done) {
        if (call->answered || life.expired()) {
          return;
        }
        call->answered = true;
        if (call->inside) {
          application_->Post(
              Guarded([this, doc, done] { Apply(state_.Settled(doc, done)); }));
          return;
        }
        Apply(state_.Settled(doc, done));
      });
  call->inside = false;
  return {};
}

// Writes the document as it gives itself, and tells the state how that ended.
Effects DocumentController::Impl::Write(const Effect &effect) {
  const auto found = entries_.find(effect.doc);
  if (state_.Find(effect.doc) == nullptr || found == entries_.end()) {
    return {};
  }
  Document &document = *found->second.document;
  const std::expected<FileId, int> saved =
      files_->Save(effect.path, document.Write(), effect.replace);
  if (saved) {
    document.Saved();
    std::ignore = document.UndoStack().SetClean();
  }
  return state_.Written(effect.doc, saved);
}

namespace {

// The buttons an alert shows. Cancel, and the Changed alert's Keep As-Is, is
// the cancel button, which carries no value, and the last other button is the
// default; with `destructive` (R34: a Reload that discards the edits and can't
// be undone) it is destructive, and Enter presses nothing.
std::vector<DialogButton<AlertButton>> ShownButtons(
    const std::vector<AlertButton> &buttons, bool destructive) {
  std::vector<DialogButton<AlertButton>> shown;
  shown.reserve(buttons.size());
  for (std::size_t each = 0; each < buttons.size(); ++each) {
    const AlertButton button = buttons.at(each);
    if (button == AlertButton::kCancel || button == AlertButton::kKeepAsIs) {
      shown.push_back({.title = std::string(detail::ButtonText(button)),
                       .role = ButtonRole::kCancel,
                       .value = {}});
    } else {
      const bool last = each + 1 == buttons.size();
      shown.push_back({.title = std::string(detail::ButtonText(button)),
                       .role = last ? ButtonRole::kDefault : ButtonRole::kPlain,
                       .value = button});
    }
  }
  if (destructive) {
    shown.back().role = ButtonRole::kDestructive;
  }
  return shown;
}

}  // namespace

Effects DocumentController::Impl::ShowAlert(const Effect &effect) {
  const DialogId dialog = effect.dialog;
  const AlertKind kind = effect.alert;
  const std::vector<AlertButton> buttons = detail::AlertButtons(kind);
  // R34: the state says whether the document is edited; whether the reload
  // can be undone is whether its snapshot's room can be had, which is asked
  // as the alert shows.
  const bool changed = kind == AlertKind::kChanged;
  const int flags =
      effect.changed_flags |
      (changed && ReserveSnapshot(effect.doc) ? detail::kChangedUndoable : 0);
  const std::string text =
      detail::AlertText(kind, effect.name, effect.error,
                        detail::AlertWords{.unreadable = options_.unreadable,
                                           .too_big = options_.too_big},
                        flags);
  const auto answered = [this, dialog](AlertButton button) {
    alerts_.erase(dialog);
    Apply(state_.Pressed(dialog, button));
  };
  if (buttons.size() == 1) {
    auto made = MessageDialog::Show(
        *application_, std::nullopt, options_.alert_title, text,
        std::string(detail::ButtonText(buttons.front())));
    if (!made) {
      return state_.Escaped(dialog);
    }
    made->get().OnDismissed(
        Guarded([answered, button = buttons.front()] { answered(button); }));
    alerts_[dialog] = &made->get();
    return {};
  }
  auto made = PromptDialog<AlertButton>::Show(
      *application_, std::nullopt, options_.alert_title, text,
      ShownButtons(buttons, changed && flags == detail::kChangedEdited));
  if (!made) {
    return state_.Escaped(dialog);
  }
  // Nothing chosen is the cancel button, which every prompt of the layer has.
  made->get().OnAnswer([answered, life = std::weak_ptr<int>(life_)](
                           std::optional<AlertButton> button) {
    if (!life.expired()) {
      answered(button.value_or(AlertButton::kCancel));
    }
  });
  alerts_[dialog] = &made->get();
  return {};
}

// Shows the Save or Open window the app makes.
Effects DocumentController::Impl::ShowChooser(const Effect &effect) {
  const DialogId dialog = effect.dialog;
  const bool saving = effect.kind == Effect::Kind::kShowSave;
  auto link = std::make_unique<ChooserLink>(*this, dialog);
  auto chooser = choosers_->Make(*link);
  const bool shown =
      chooser &&
      (saving ? chooser->ShowSave(effect.name, SaveFolder(effect), effect.path)
              : chooser->ShowOpen(effect.folder, effect.path));
  if (!shown) {
    return state_.Escaped(dialog);
  }
  choosers_open_[dialog] =
      Chooser{.link = std::move(link), .chooser = std::move(chooser)};
  return {};
}

// The name as the user typed it, with the app's extension when it holds no
// dot (spreadsheet R32), then whether that name is taken.
void DocumentController::Impl::ChosenToSave(DialogId dialog,
                                            const std::string &folder,
                                            const std::string &typed) {
  const std::string name = state_.SavedName(typed);
  const bool taken = files_->Exists(folder, name);
  Apply(state_.SaveChosen(dialog, folder, name, taken));
}

void DocumentController::Impl::ChooserClosed(DialogId dialog) {
  // The chooser that answered goes once this returns.
  const auto found = choosers_open_.find(dialog);
  if (found == choosers_open_.end()) {
    return;
  }
  Chooser gone = std::move(found->second);
  choosers_open_.erase(found);
  gone.chooser.reset();
  // `gone.link` is the object that called this: it is freed after the call.
  dropped_chooser_links_.push_back(std::move(gone.link));
}

void DocumentController::Impl::CloseDialog(DialogId dialog) {
  if (const auto found = choosers_open_.find(dialog);
      found != choosers_open_.end()) {
    found->second.link->LayerClosed();
    found->second.chooser->Close();
  } else if (const auto alert = alerts_.find(dialog); alert != alerts_.end()) {
    Dialog *shown = alert->second;
    alerts_.erase(alert);
    shown->Close();
  }
}

void DocumentController::Impl::RaiseDialog(DialogId dialog) {
  if (const auto found = choosers_open_.find(dialog);
      found != choosers_open_.end()) {
    found->second.chooser->Raise();
  } else if (const auto alert = alerts_.find(dialog); alert != alerts_.end()) {
    alert->second->Raise();
  }
}

// Closes the document's window and drops the document once the effects being
// carried are done.
void DocumentController::Impl::CloseDocument(DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end()) {
    return;
  }
  Entry entry = std::move(found->second);
  entries_.erase(found);
  entry.closing = true;
  if (entry.window != nullptr) {
    entry.window->Close();
  }
  dropped_.push_back(std::move(entry));
}

void DocumentController::Impl::ChooserLink::OpenAnswered(
    std::optional<std::string> path) {
  // The chooser that answered goes first: its window has gone already, so
  // what the state asks of this dialog next finds nothing to close.
  Impl *const owner = owner_;
  if (owner == nullptr) {
    return;
  }
  const detail::DialogId dialog = dialog_;
  const bool layer_closed = layer_closed_;
  owner->ChooserClosed(dialog);
  if (path) {
    owner->Apply(owner->state_.OpenChosen(dialog, *path));
  } else if (!layer_closed) {
    owner->Apply(owner->state_.Escaped(dialog));
  }
}

void DocumentController::Impl::ChooserLink::SaveAnswered(
    std::optional<SaveTarget> target) {
  Impl *const owner = owner_;
  if (owner == nullptr) {
    return;
  }
  const detail::DialogId dialog = dialog_;
  const bool layer_closed = layer_closed_;
  owner->ChooserClosed(dialog);
  if (target) {
    owner->ChosenToSave(dialog, target->folder, target->name);
  } else if (!layer_closed) {
    owner->Apply(owner->state_.Escaped(dialog));
  }
}

}  // namespace solibre::appframework
