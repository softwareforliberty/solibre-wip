// Reload (file-tracking R15, R34): the document's content is replaced by the
// file's, as one undo step named `Reload` that gives back the content it
// replaced.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "core/document_state.h"
#include "document_impl.h"

namespace solibre::appframework {

namespace {

constexpr const char *kReloadName = "Reload";

// `text` as the bytes of a file, in the block a `Read` takes over, or nothing
// when the block can't be had: a `Read` is never given empty content for it.
std::optional<FileBytes> BytesOf(std::string_view text, FileId file) {
  // The block is `malloc`'d, as a read's are, for the document to grow.
  // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  auto *block = static_cast<char *>(std::malloc(text.size() + 1));
  if (block == nullptr) {
    return std::nullopt;
  }
  std::memcpy(block, text.data(), text.size());
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  block[text.size()] = '\0';
  FileBytes bytes;
  bytes.data.reset(block);
  bytes.size = text.size();
  bytes.file = file;
  return bytes;
}

// What one reload keeps: the content before and the bytes the reload read, in
// the stack's memory, which counts them (R34, R47), and what the step needs
// to give either to the document. A bundle both the controller and the step
// read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ReloadRecord {
  ReloadRecord(memory::MemoryPort &memory, Document &owner, FileId read)
      : before(memory), after(memory), document(&owner), file(read) {}

  memory::FallibleText before;
  memory::FallibleText after;
  Document *document;
  FileId file;
  /// Whether the content now is `after`.
  bool applied = true;
  /// The step's key: one per reload (the document's id, the reload's count).
  undo::StepKey key;
};

// The reversal of Reload: gives the document the other content, then
// registers its twin under the same key, so the step goes across the stack as
// any other.
struct ReloadReversal {
  std::shared_ptr<ReloadRecord> record;

  undo::UndoResult operator()() const {
    const std::string_view content =
        record->applied ? record->before.view() : record->after.view();
    std::optional<FileBytes> block = BytesOf(content, record->file);
    if (block && record->document->Read(std::move(*block)).has_value()) {
      record->applied = !record->applied;
    }
    // The twin, in the room the stack holds for it; a refusal of memory here
    // would have been given by the stack before this ran.
    std::ignore = record->document->UndoStack().StandIns().Register(
        kReloadName, ReloadReversal{record}, record->key);
    return undo::UndoResult::kChanged;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The reload's count is the low half of its step's key, the document's id the
// high half.
constexpr unsigned kKeyIdShift = 32U;

}  // namespace

// R34: the room for the snapshot of a reload of `doc`, which its content as
// the alert shows fills, or not; the room is kept for the press.
bool DocumentController::Impl::ReserveSnapshot(detail::DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end()) {
    return false;
  }
  Entry &entry = found->second;
  std::size_t size = 0;
  entry.document->Write()(
      [&size](std::string_view chunk) { size += chunk.size(); });
  auto room = std::make_unique<memory::FallibleText>(
      entry.document->UndoStack().StandIns().Memory());
  if (!room->Reserve(size)) {
    entry.reserved.reset();
    return false;
  }
  entry.reserved = std::move(room);
  return true;
}

detail::Effects DocumentController::Impl::Reload(detail::DocId doc) {
  const auto found = entries_.find(doc);
  const detail::OpenDocument *open = state_.Find(doc);
  if (found == entries_.end() || open == nullptr) {
    return {};
  }
  Entry &entry = found->second;
  Document &document = *entry.document;
  undo::UndoStack &stack = document.UndoStack();
  // The snapshot: the document's content as it is, in the room kept for it
  // when there is any. Both copies are in the stack's own memory, which counts
  // them (R34, R47); one that can't be had leaves the reload with no step.
  auto bytes = files_->Read(open->path);
  std::unique_ptr<memory::FallibleText> room = std::move(entry.reserved);
  if (!bytes) {
    return state_.Reloaded(doc, detail::OpenResult(bytes.error()));
  }
  const FileId file = bytes->file;
  auto record =
      std::make_shared<ReloadRecord>(stack.StandIns().Memory(), document, file);
  bool held = true;
  if (room) {
    record->before = std::move(*room);
    record->before.Clear();
  }
  document.Write()([&](std::string_view chunk) {
    held = record->before.Append(chunk) && held;
  });
  const std::span<char> read = bytes->Bytes();
  held = record->after.Assign({read.data(), read.size()}) && held;
  const auto taken = document.Read(std::move(*bytes));
  if (!taken) {
    return state_.Reloaded(doc, detail::OpenResult(taken.error()));
  }
  // One key for each reload, so a refusal drops or restores its own step
  // alone: the document's id above, the reload's count below.
  record->key = {.owner = undo::kAppFrameworkOwner,
                 .detail = (static_cast<std::uint64_t>(doc) << kKeyIdShift) |
                           ++entry.reloads};
  const bool pushed =
      held && stack.StandIns()
                  .Register(kReloadName, ReloadReversal{record}, record->key)
                  .has_value();
  if (!pushed) {
    // R34: no step for want of memory; the reload goes ahead and the stack
    // is emptied.
    std::ignore = stack.RemoveAll();
  }
  std::ignore = stack.SetClean();
  return state_.Reloaded(doc, detail::OpenResult(file));
}

}  // namespace solibre::appframework
