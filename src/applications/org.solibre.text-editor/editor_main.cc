#include "editor_main.h"

#include <cstddef>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>

#include "alert_window.h"
#include "browse/core/files_ports.h"
#include "core/document_text.h"
#include "core/editor_ports.h"
#include "core/editor_state.h"
#include "document_window.h"
#include "editor_menu.h"
#include "file_dialog.h"

namespace solibre::texteditor {

EditorMain::EditorMain(toolkit::Application &application, DocumentFiles &files,
                       files::FolderSource &folders, files::Clock &clock,
                       files::PinStore &pins, Pump pump, std::string home,
                       std::string icons)
    : application_(&application),
      files_(&files),
      folders_(&folders),
      clock_(&clock),
      pins_(&pins),
      pump_(std::move(pump)),
      home_(std::move(home)),
      icons_(std::move(icons)),
      menu_(application, {.on_new = [this] { Apply(state_.New()); },
                          .on_open = [this] { Apply(state_.OpenWindow()); },
                          .on_close_window =
                              [this] {
                                if (const auto doc = state_.FocusedDocument()) {
                                  Apply(state_.Close(*doc));
                                }
                              },
                          .on_save =
                              [this] {
                                if (const auto doc = state_.FocusedDocument()) {
                                  Apply(state_.Save(*doc));
                                }
                              },
                          .on_save_as =
                              [this] {
                                if (const auto doc = state_.FocusedDocument()) {
                                  Apply(state_.SaveAs(*doc));
                                }
                              }}) {}

bool EditorMain::Start(bool opening) {
  static_cast<void>(menu_.Build());
  application_->OnReopen([this] { Apply(state_.Reopen()); });
  application_->OnOpen(
      [this](const std::string &path) { Apply(EditorState::Open(path)); });
  application_->OnQuit([this] {
    if (state_.CanQuit()) {
      return true;
    }
    Apply(state_.Quit());
    return false;
  });
  Apply(state_.Start(opening));
  return !failed_;
}

// Carries out each effect, in order, and brings the menu up to date. What a
// carried effect makes the state say comes after the effects already waiting,
// so none is carried out within another.
void EditorMain::Apply(const Effects &effects) {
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
  read_.reset();
  UpdateMenu();
}

Effects EditorMain::Carry(const Effect &effect) {
  switch (effect.kind) {
    case Effect::Kind::kRead:
      return Read(effect.path);
    case Effect::Kind::kShowDocument:
      return ShowDocument(effect);
    case Effect::Kind::kShowSave:
      return ShowSave(effect);
    case Effect::Kind::kShowOpen:
      return ShowOpen(effect);
    case Effect::Kind::kShowAlert:
      return ShowAlert(effect);
    case Effect::Kind::kWrite:
      return Write(effect);
    default:
      Act(effect);
      return {};
  }
}

// Carries out an effect the state hears nothing of: raising, closing or
// retitling a window, or quitting.
void EditorMain::Act(const Effect &effect) {
  switch (effect.kind) {
    case Effect::Kind::kRaiseDocument:
    case Effect::Kind::kCloseDocument:
    case Effect::Kind::kRetitle:
      ActOnDocument(effect);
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

void EditorMain::ActOnDocument(const Effect &effect) {
  const auto found = documents_.find(effect.doc);
  if (found == documents_.end()) {
    return;
  }
  switch (effect.kind) {
    case Effect::Kind::kRaiseDocument:
      found->second->Raise();
      break;
    case Effect::Kind::kCloseDocument:
      found->second->Close();
      break;
    case Effect::Kind::kRetitle:
      found->second->SetTitle(effect.name);
      break;
    default:
      break;
  }
}

// Reads and decodes `path`, and tells the state what that gave; the text waits
// for the document window the state may ask for.
Effects EditorMain::Read(const std::string &path) {
  auto bytes = files_->Read(path);
  if (!bytes) {
    return state_.ReadDone(path, OpenResult(bytes.error()));
  }
  const auto decoded = Decode(bytes->Bytes());
  if (!decoded) {
    return state_.ReadDone(path, OpenResult(decoded.error()));
  }
  const ReadText text{bytes->file, decoded->ending};
  read_ = ReadBytes{std::move(*bytes), decoded->size};
  return state_.ReadDone(path, OpenResult(text));
}

// Makes the document's window, holding the text just read, or none for an
// untitled document.
Effects EditorMain::ShowDocument(const Effect &effect) {
  const DocId doc = effect.doc;
  DocumentWindow::Handlers handlers;
  handlers.on_close_asked = [this, doc] { Apply(state_.Close(doc)); };
  handlers.on_focused = [this, doc] {
    state_.Focused(doc);
    UpdateMenu();
  };
  handlers.on_edited = [this, doc](bool edited) {
    Apply(state_.Edited(doc, edited));
  };
  handlers.on_refused = [this, doc] { Apply(state_.TextRefused(doc)); };
  handlers.on_closed = [this, doc] { documents_.erase(doc); };
  auto window =
      std::make_unique<DocumentWindow>(*application_, std::move(handlers));
  std::string_view text;
  if (read_) {
    text = std::string_view(read_->bytes.data.get(), read_->size);
  }
  const DocumentWindow::Opened opened = window->Open(effect.name, text);
  if (opened == DocumentWindow::Opened::kOpened) {
    documents_[doc] = std::move(window);
    return {};
  }
  // No window: the document goes, and the text that was too much says so.
  window.reset();
  if (opened == DocumentWindow::Opened::kNoMemory) {
    return state_.TextRefused(doc);
  }
  // Only the untitled window of a start that opens nothing ends the run
  // (R22): a document's refused window, which has a file, leaves Text Editor
  // going.
  failed_ = failed_ || effect.path.empty();
  return state_.Gone(doc);
}

FileDialog::Handlers EditorMain::DialogHandlers(DialogId dialog) {
  FileDialog::Handlers handlers;
  handlers.on_save = [this, dialog](const std::string &folder,
                                    const std::string &name) {
    const bool taken = files_->Exists(folder, name);
    Apply(state_.SaveChosen(dialog, folder, name, taken));
  };
  handlers.on_open = [this, dialog](const std::string &path) {
    Apply(state_.OpenChosen(dialog, path));
  };
  handlers.on_escaped = [this, dialog] { Apply(state_.Escaped(dialog)); };
  handlers.on_closed = [this, dialog] { dialogs_.erase(dialog); };
  return handlers;
}

std::vector<std::string> EditorMain::CurrentPins() {
  if (pump_) {
    pump_();
  }
  return pins_->Pinned();
}

Effects EditorMain::ShowSave(const Effect &effect) {
  auto dialog =
      std::make_unique<FileDialog>(*application_, *folders_, *clock_, home_,
                                   icons_, DialogHandlers(effect.dialog));
  if (!dialog->OpenSave(effect.name, effect.folder, effect.path,
                        CurrentPins())) {
    return state_.Escaped(effect.dialog);
  }
  dialogs_[effect.dialog] = std::move(dialog);
  return {};
}

Effects EditorMain::ShowOpen(const Effect &effect) {
  auto dialog =
      std::make_unique<FileDialog>(*application_, *folders_, *clock_, home_,
                                   icons_, DialogHandlers(effect.dialog));
  if (!dialog->OpenOpen(effect.folder, effect.path, CurrentPins())) {
    return state_.Escaped(effect.dialog);
  }
  dialogs_[effect.dialog] = std::move(dialog);
  return {};
}

Effects EditorMain::ShowAlert(const Effect &effect) {
  const DialogId dialog = effect.dialog;
  AlertWindow::Handlers handlers;
  handlers.on_pressed = [this, dialog](Button button) {
    Apply(state_.Pressed(dialog, button));
  };
  handlers.on_escaped = [this, dialog] { Apply(state_.Escaped(dialog)); };
  handlers.on_closed = [this, dialog] { alerts_.erase(dialog); };
  auto alert =
      std::make_unique<AlertWindow>(*application_, std::move(handlers));
  if (!alert->Open(effect.alert, effect.name, effect.error)) {
    return state_.Escaped(dialog);
  }
  alerts_[dialog] = std::move(alert);
  return {};
}

// Writes the document's text as it stands, with its file's ending, and tells
// the state how that ended.
Effects EditorMain::Write(const Effect &effect) {
  const auto found = documents_.find(effect.doc);
  const Document *document = state_.Find(effect.doc);
  if (found == documents_.end() || document == nullptr) {
    return {};
  }
  const toolkit::AreaText text = found->second->Text();
  const Encoder encoder(document->ending);
  const TextChunks chunks = [&text, &encoder](const ChunkSink &sink) {
    text.ForEachChunk([&sink, &encoder](std::string_view chunk) {
      sink(encoder.Encode(chunk));
    });
  };
  const std::expected<FileId, int> saved =
      files_->Save(effect.path, chunks, effect.replace);
  if (saved) {
    // The text written is what later edits differ from.
    found->second->Saved(text);
  }
  return state_.Written(effect.doc, saved);
}

void EditorMain::CloseDialog(DialogId dialog) {
  if (const auto found = dialogs_.find(dialog); found != dialogs_.end()) {
    found->second->Close();
  } else if (const auto alert = alerts_.find(dialog); alert != alerts_.end()) {
    alert->second->Close();
  }
}

void EditorMain::RaiseDialog(DialogId dialog) {
  if (const auto found = dialogs_.find(dialog); found != dialogs_.end()) {
    found->second->Raise();
  } else if (const auto alert = alerts_.find(dialog); alert != alerts_.end()) {
    alert->second->Raise();
  }
}

void EditorMain::UpdateMenu() { menu_.Update(state_.Menu()); }

}  // namespace solibre::texteditor
