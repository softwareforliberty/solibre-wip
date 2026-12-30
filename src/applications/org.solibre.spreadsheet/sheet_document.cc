#include "sheet_document.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>
// jscpd:ignore-end

#include "core/address.h"
#include "core/csv.h"
#include "core/sheet.h"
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

// R23, R54: the most steps a document keeps (Limits).
constexpr std::size_t kMostSteps = 100;

const char *NameOf(StepKind kind) {
  return kind == StepKind::kClear ? "Clear" : "Typing";
}

}  // namespace

/// A step's reversal: the change it swaps, held in port memory so it stays
/// where it is when the reversal moves, and what it names.
// The step's own data, which its reversal moves as one.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SheetReversal {
  SheetDocument *document;
  StepKind kind;
  Address cell;
  memory::FallibleArray<PreparedChange> change;

  undo::UndoResult operator()() { return document->Reverse(*this); }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

SheetDocument::SheetDocument(toolkit::Application &application,
                             memory::MemoryPort &memory)
    : Document(application, memory),
      application_(&application),
      memory_(&memory) {
  [[maybe_unused]] const auto limited = UndoStack().SetLimit(kMostSteps);
}

SheetDocument::~SheetDocument() = default;

// A new sheet for the session, unless there is one; false when its memory
// isn't there.
bool SheetDocument::EnsureSession() {
  if (session_) {
    return true;
  }
  auto sheet = Sheet::Create(*memory_);
  if (!sheet) {
    return false;
  }
  StepSink &steps = *this;
  session_ = std::make_unique<SheetSession>(std::move(*sheet), *memory_, steps);
  return true;
}

std::expected<void, appframework::Refusal> SheetDocument::Read(
    appframework::FileBytes bytes) {
  if (!appframework::IsText(bytes.Bytes())) {
    return std::unexpected(appframework::Refusal::kUnreadable);
  }
  const std::string_view text(bytes.data.get(), bytes.size);
  auto records = ReadCsv(text, *memory_);
  if (!records) {
    return std::unexpected(records.error() == CsvFailure::kTooBig
                               ? appframework::Refusal::kTooBig
                               : appframework::Refusal::kNoMemory);
  }
  if (!EnsureSession()) {
    return std::unexpected(appframework::Refusal::kNoMemory);
  }
  if (window_) {
    // A read of a shown document (file-tracking R33): the sheet is swapped
    // in only when it is built whole, the grid told of each cell that
    // changed, and no step is touched: they name cells by place.
    if (!session_->Replace(records->fields())) {
      return std::unexpected(appframework::Refusal::kNoMemory);
    }
    return {};
  }
  staged_ = std::move(*records);
  return {};
}

std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
SheetDocument::Show(const std::string &title) {
  if (!EnsureSession()) {
    return std::unexpected(toolkit::Error::kNoMemory);
  }
  if (staged_) {
    const bool loaded = ReplaceSheet(staged_->fields());
    staged_.reset();
    if (!loaded) {
      return std::unexpected(toolkit::Error::kNoMemory);
    }
  }
  SheetWindow::Handlers handlers;
  handlers.on_settled = [this](bool ok) { Settled(ok); };
  handlers.on_refused = [this] { Refused(); };
  handlers.on_held = [this] { Accepted(); };
  window_ = std::make_unique<SheetWindow>(*application_, *session_,
                                          std::move(handlers));
  auto shown = window_->Show(title);
  if (!shown) {
    window_.reset();
  }
  return shown;
}

appframework::Chunks SheetDocument::Write() {
  const auto text = std::make_shared<std::string>();
  if (session_) {
    Collected sink(*text);
    WriteCsv(session_->sheet(), sink);
  }
  return [text](const appframework::ChunkSink &sink) {
    if (!text->empty()) {
      sink(*text);
    }
  };
}

void SheetDocument::Settle(std::function<void(bool done)> done) {
  settling_ = std::move(done);
  if (!window_) {
    Settled(true);
    return;
  }
  session_->Settle();
}

std::expected<void, undo::Error> SheetDocument::Undo() {
  if (session_ && session_->Busy()) {
    return {};
  }
  return Document::Undo();
}

std::expected<void, undo::Error> SheetDocument::Redo() {
  if (session_ && session_->Busy()) {
    return {};
  }
  return Document::Redo();
}

bool SheetDocument::ReplaceSheet(std::span<InputRecord> records) {
  // Only a step in a group or a running reversal refuses, and neither is here.
  [[maybe_unused]] const auto removed = UndoStack().RemoveAll();
  const bool loaded = session_->Load(records).has_value();
  [[maybe_unused]] const auto marked = UndoStack().SetClean();
  return loaded;
}

PreparedChange *SheetDocument::Keep(PreparedChange &change, StepKind kind,
                                    Address cell) {
  memory::FallibleArray<PreparedChange> held;
  if (!held.Build(*memory_, 1,
                  [&change](std::size_t) { return std::move(change); })) {
    return nullptr;
  }
  // The change stays where it is while the array is moved, which is the
  // point of holding it in one.
  // NOLINTNEXTLINE(readability-container-data-pointer)
  PreparedChange *const kept = &held[0];
  if (!UndoStack()
           .Register(NameOf(kind), SheetReversal{.document = this,
                                                 .kind = kind,
                                                 .cell = cell,
                                                 .change = std::move(held)})
           .has_value()) {
    return nullptr;
  }
  return kept;
}

undo::UndoResult SheetDocument::Reverse(SheetReversal &step) {
  session_->Reverse(step.change[0], step.cell);
  // The registration is the same size as this reversal, so the room the stack
  // held for it takes it (R49).
  [[maybe_unused]] const auto again = UndoStack().Register(
      NameOf(step.kind), SheetReversal{.document = this,
                                       .kind = step.kind,
                                       .cell = step.cell,
                                       .change = std::move(step.change)});
  return undo::UndoResult::kChanged;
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
