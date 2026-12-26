// Reload (file-tracking R15, R33, R34): the document's content is replaced by
// the file's, as one undo step named `Reload` that gives back the content it
// replaced, and what happens to that step when the window refuses the content
// later.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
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

namespace detail {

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
  /// Whether the last Undo or Redo's `Read` failed at the call: its twin is
  /// registered and the step goes back once `Undo` or `Redo` returns.
  bool failed_at_call = false;
  /// Tells the controller a `Read` of the step's reversal ran, and whether it
  /// took the content.
  std::function<void(const ReloadRecord &, bool read)> on_read;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace detail

namespace {

constexpr const char *kReloadName = "Reload";

// The reload's count is the low half of its step's key, the document's id the
// high half.
constexpr unsigned kKeyIdShift = 32U;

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

// The reversal of Reload: gives the document the other content, then
// registers its twin under the same key, so the step goes across the stack as
// any other. A `Read` that fails registers a twin that does what this did
// itself, not the opposite, and returns `kChanged`: the stack moves the step
// across, and the controller puts it back once `Undo` or `Redo` returns,
// which the stack refuses to do while a reversal runs (R15).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ReloadReversal {
  std::shared_ptr<detail::ReloadRecord> record;

  undo::UndoResult operator()() const {
    const std::string_view content =
        record->applied ? record->before.view() : record->after.view();
    std::optional<FileBytes> block = BytesOf(content, record->file);
    const bool read =
        block && record->document->Read(std::move(*block)).has_value();
    if (read) {
      record->applied = !record->applied;
    }
    record->failed_at_call = !read;
    if (record->on_read) {
      record->on_read(*record, read);
    }
    // The twin, in the room the stack holds for it; a refusal of memory here
    // would have been given by the stack before this ran.
    std::ignore = record->document->UndoStack().StandIns().Register(
        kReloadName, ReloadReversal{record}, record->key);
    return undo::UndoResult::kChanged;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Drops the step of `record` wherever it is on the stack, unrun.
void DropReloadStep(const detail::ReloadRecord &record) {
  const undo::StepKey key = record.key;
  record.document->UndoStack().StandIns().DropIf(
      [key](const undo::StepKey &each) {
        return each.owner == key.owner && each.detail == key.detail;
      });
}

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

// The window holds none of what `Read` took yet, and a refusal before it does
// is the reload's (R15); the step goes on the stack, or, with no memory for
// it, the stack is emptied (R34).
void DocumentController::Impl::PushReloadStep(
    detail::DocId doc, Entry &entry,
    const std::shared_ptr<detail::ReloadRecord> &record, bool held) {
  undo::UndoStack &stack = entry.document->UndoStack();
  entry.unheld = Entry::Unheld::kReload;
  entry.last_read.reset();
  // One key for each reload, so a refusal drops or restores its own step
  // alone: the document's id above, the reload's count below.
  record->key = {.owner = undo::kAppFrameworkOwner,
                 .detail = (static_cast<std::uint64_t>(doc) << kKeyIdShift) |
                           ++entry.reloads};
  record->on_read = [this, doc, life = std::weak_ptr<int>(life_)](
                        const detail::ReloadRecord &read_by, bool took) {
    const auto still = entries_.find(doc);
    if (life.expired() || still == entries_.end()) {
      return;
    }
    still->second.last_read = read_by.key.detail;
    if (took) {
      still->second.unheld = Entry::Unheld::kReversal;
    }
  };
  const bool pushed =
      held && stack.StandIns()
                  .Register(kReloadName, ReloadReversal{record}, record->key)
                  .has_value();
  if (pushed) {
    for (auto each = entry.records.begin(); each != entry.records.end();) {
      each = each->second.expired() ? entry.records.erase(each) : ++each;
    }
    entry.records[record->key.detail] = record;
    entry.last_read = record->key.detail;
  } else {
    // R34: no step for want of memory; the reload goes ahead and the stack
    // is emptied.
    std::ignore = stack.RemoveAll();
  }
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
  auto record = std::make_shared<detail::ReloadRecord>(
      stack.StandIns().Memory(), document, file);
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
  PushReloadStep(doc, entry, record, held);
  std::ignore = stack.SetClean();
  return state_.Reloaded(doc, detail::OpenResult(file));
}

std::shared_ptr<detail::ReloadRecord> DocumentController::Impl::LatestReload(
    const Entry &entry) {
  if (!entry.last_read) {
    return nullptr;
  }
  const auto found = entry.records.find(*entry.last_read);
  return found == entry.records.end() ? nullptr : found->second.lock();
}

// R33: the window holds what `Read` last gave, so the time to be refused as a
// reload's is over.
void DocumentController::Impl::WindowAccepted(detail::DocId doc) {
  state_.Accepted(doc);
  if (const auto found = entries_.find(doc); found != entries_.end()) {
    found->second.unheld = Entry::Unheld::kNone;
  }
}

// R15: an Undo or Redo of Reload whose `Read` failed at the call has
// returned; its twin is registered, and the step goes back where it was.
void DocumentController::Impl::AskedDone(detail::DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end()) {
    return;
  }
  const auto record = LatestReload(found->second);
  if (!record || !record->failed_at_call) {
    return;
  }
  record->failed_at_call = false;
  if (!record->document->UndoStack().StandIns().Restore(record->key)) {
    DropReloadStep(*record);
  }
}

// R15, R33: what the window refused after `Read` returned. A reload's own,
// before `Accepted()`, is taken back: the step wherever it is, and the clean
// mark. A reversal's goes back where it was while it is still the latest
// undone or redone, else it is gone. Any refusal of a window that held its
// content shows No memory, the window staying, and loses the clean mark unless
// a step put back brings it back.
void DocumentController::Impl::WindowRefused(detail::DocId doc) {
  const auto found = entries_.find(doc);
  if (found == entries_.end()) {
    return;
  }
  Entry &entry = found->second;
  undo::StandIns &stand_ins = entry.document->UndoStack().StandIns();
  const auto record = LatestReload(entry);
  const Entry::Unheld unheld =
      std::exchange(entry.unheld, Entry::Unheld::kNone);
  bool restored = false;
  if (unheld == Entry::Unheld::kReload && record) {
    DropReloadStep(*record);
  } else if (unheld == Entry::Unheld::kReversal && record) {
    record->applied = !record->applied;
    restored = stand_ins.Restore(record->key);
    if (!restored) {
      DropReloadStep(*record);
    }
  }
  if (!restored) {
    stand_ins.LoseClean();
  }
  Apply(state_.Refused(doc, unheld == Entry::Unheld::kReload));
}

}  // namespace solibre::appframework
