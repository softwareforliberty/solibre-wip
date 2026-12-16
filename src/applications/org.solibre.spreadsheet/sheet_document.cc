#include "sheet_document.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/csv.h"
#include "core/document_sheet.h"
#include "core/sheet_session.h"
#include "sheet_window.h"

namespace solibre::spreadsheet {

namespace {

// The CSV of a sheet, collected as `WriteCsv` gives it.
class Collected final : public CsvSink {
 public:
  explicit Collected(std::string &text) : text_(&text) {}
  void Write(std::string_view bytes) override { text_->append(bytes); }

 private:
  std::string *text_;
};

}  // namespace

SheetDocument::SheetDocument(toolkit::Application &application,
                             toolkit::MemoryPort &memory)
    : application_(&application), memory_(&memory) {}

SheetDocument::~SheetDocument() = default;

// A new sheet for the session, unless there is one; false when its memory
// isn't there.
bool SheetDocument::EnsureSession() {
  if (session_) {
    return true;
  }
  auto doc = DocumentSheet::Create(*memory_);
  if (!doc) {
    return false;
  }
  session_ = std::make_unique<SheetSession>(std::move(*doc), *memory_);
  return true;
}

std::expected<void, toolkit::Refusal> SheetDocument::Read(
    toolkit::FileBytes bytes) {
  if (!toolkit::IsText(bytes.Bytes())) {
    return std::unexpected(toolkit::Refusal::kNotText);
  }
  const std::string_view text(bytes.data.get(), bytes.size);
  auto records = ReadCsv(text, *memory_);
  if (!records) {
    return std::unexpected(records.error() == CsvFailure::kTooBig
                               ? toolkit::Refusal::kTooBig
                               : toolkit::Refusal::kNoMemory);
  }
  if (!EnsureSession()) {
    return std::unexpected(toolkit::Refusal::kNoMemory);
  }
  staged_ = std::move(*records);
  untitled_ = false;
  return {};
}

std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
SheetDocument::Show(const std::string &title) {
  if (!EnsureSession()) {
    return std::unexpected(toolkit::Error::kNoMemory);
  }
  if (staged_) {
    const auto loaded = session_->Load(staged_->fields());
    staged_.reset();
    if (!loaded) {
      return std::unexpected(toolkit::Error::kNoMemory);
    }
  }
  SheetWindow::Handlers handlers;
  handlers.on_changed = [this] { Changed(); };
  handlers.on_settled = [this](bool ok) { Settled(ok); };
  handlers.on_refused = [this] { Refused(); };
  window_ = std::make_unique<SheetWindow>(*application_, *session_,
                                          std::move(handlers));
  auto shown = window_->Show(title);
  if (!shown) {
    window_.reset();
  }
  return shown;
}

toolkit::TextChunks SheetDocument::Write() {
  auto text = std::make_shared<std::string>();
  if (session_) {
    Collected sink(*text);
    WriteCsv(session_->sheet(), sink);
  }
  return [text](const toolkit::ChunkSink &sink) {
    if (!text->empty()) {
      sink(*text);
    }
  };
}

void SheetDocument::Saved() {
  if (session_) {
    session_->MarkSaved();
  }
  untitled_ = false;
  Changed();
}

void SheetDocument::Settle(std::function<void(bool done)> done) {
  settling_ = std::move(done);
  if (!window_) {
    Settled(true);
    return;
  }
  session_->Settle();
}

bool SheetDocument::CanUndo() const { return session_ && session_->CanUndo(); }

bool SheetDocument::CanRedo() const { return session_ && session_->CanRedo(); }

void SheetDocument::Undo() {
  if (session_) {
    static_cast<void>(session_->Undo());
  }
}

void SheetDocument::Redo() {
  if (session_) {
    static_cast<void>(session_->Redo());
  }
}

// The sheet's inputs, the undo steps or edited may have changed.
void SheetDocument::Changed() {
  if (session_) {
    SetEdited(session_->Edited(untitled_));
  }
  UndoChanged();
}

// Answers the settle that waited, once, in the turn after the call that
// settled it (the layer's rule: never inside `Settle`).
void SheetDocument::Settled(bool ok) {
  if (!settling_) {
    return;
  }
  application_->Post(
      [done = std::exchange(settling_, nullptr), ok] { done(ok); });
}

}  // namespace solibre::spreadsheet
