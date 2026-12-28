#include "area_copy.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_text_body.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/area_caret.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"
#include "typing_record.h"

namespace solibre::toolkit::detail {
namespace {

namespace scene = display::scene;
using Rope = std::expected<scene::TextRope, scene::NoMemory>;

// The bytes an edit inserts as a rope: shared with the worker's memfd when it
// has one, else copied from the message.
Rope InsertedBy(const display::protocol::app::AreaEdited &edited,
                TextMemory &memory, scene::RopeAllocator &allocator) {
  if (edited.text_memfd.bytes == 0) {
    return scene::TextRope::FromBytes(edited.text, allocator);
  }
  const auto mapped = memory.Map(edited.text_memfd);
  if (!mapped) {
    return std::unexpected(scene::NoMemory{});
  }
  return scene::TextRope::FromMapping(mapped->keeper, mapped->bytes, allocator);
}

}  // namespace

AreaCopy::AreaCopy(scene::RopeAllocator &allocator)
    : allocator_(&allocator),
      body_(std::make_shared<const AreaTextBody>(scene::TextRope())) {}

std::expected<AppliedEdit, scene::NoMemory> AreaCopy::Apply(
    const display::protocol::app::AreaEdited &edited, TextMemory &memory) {
  const scene::TextRope &text = body_->Rope();
  const std::size_t size = text.Size();
  const std::size_t end = std::min<std::size_t>(edited.end, size);
  const std::size_t start = std::min<std::size_t>(edited.start, end);
  const Rope inserted = InsertedBy(edited, memory, *allocator_);
  if (!inserted) {
    return std::unexpected(scene::NoMemory{});
  }
  const Rope next = text.Replace(start, end, *inserted, *allocator_);
  if (!next) {
    return std::unexpected(scene::NoMemory{});
  }
  body_ = std::make_shared<const AreaTextBody>(*next);
  serial_ = edited.serial;
  return AppliedEdit{start, end,
                     std::make_shared<const AreaTextBody>(*inserted)};
}

TextAreaCaret AreaCopy::Report() const {
  const display::CaretReport report =
      display::CaretOf(body_->Rope(), caret_, anchor_);
  return {report.line, report.column, report.selected, report.lines};
}

std::expected<void, scene::NoMemory> AreaCopy::ApplyChange(
    const TextChange &change, bool reverse) {
  const std::string_view taken = reverse ? change.inserted : change.removed;
  const std::string_view put = reverse ? change.removed : change.inserted;
  const std::size_t size = body_->Size();
  const std::size_t start = std::min(change.start, size);
  const std::size_t end = std::min(start + taken.size(), size);
  const Rope next = body_->Rope().Replace(start, end, put, *allocator_);
  if (!next) {
    return std::unexpected(scene::NoMemory{});
  }
  body_ = std::make_shared<const AreaTextBody>(*next);
  caret_ = reverse ? change.caret_before : change.caret_after;
  anchor_ = reverse ? change.anchor_before : change.anchor_after;
  return {};
}

std::expected<std::shared_ptr<const AreaTextBody>, Error> AreaCopy::Set(
    std::string_view text, TextMemory &memory) {
  if (!scene::IsText(text)) {
    return std::unexpected(Error::kTextInvalid);
  }
  auto sealed = memory.Seal(text);
  if (!sealed) {
    return std::unexpected(sealed.error());
  }
  // The rope shares the sealed copy: the text is held once.
  const auto rope = scene::TextRope::FromMapping(
      sealed->mapped.keeper, sealed->mapped.bytes, *allocator_);
  if (!rope) {
    return std::unexpected(Error::kNoMemory);
  }
  auto body = std::make_shared<const AreaTextBody>(*rope);
  waiting_ = KeptSet{std::move(sealed->memory), text.size(), body};
  return body;
}

std::optional<OutgoingSet> AreaCopy::TakeToSend() {
  if (outstanding_ || !waiting_) {
    return std::nullopt;
  }
  KeptSet kept = std::move(*waiting_);
  waiting_.reset();
  OutgoingSet outgoing{kept.memory, serial_, kept.bytes, 0};
  outgoing.serial = NextSerial();
  outstanding_ = std::move(kept);
  return outgoing;
}

std::expected<std::optional<OutgoingSet>, Error> AreaCopy::Replay(
    TextMemory &memory) {
  std::optional<KeptSet> replayed;
  if (body_->Size() > 0) {
    // The copy is one text to the memory that seals it.
    const auto text = body_->Copy(0, body_->Size());
    if (!text) {
      return std::unexpected(text.error());
    }
    auto sealed = memory.Seal(*text);
    if (!sealed) {
      return std::unexpected(sealed.error());
    }
    replayed = KeptSet{std::move(sealed->memory), text->size(), body_};
  }
  if (outstanding_ && !waiting_) {
    waiting_ = std::move(outstanding_);
  }
  outstanding_.reset();
  serial_ = 0;
  // The worker knows none of the changes made or kept for presses.
  epoch_ += 1;
  if (!replayed) {
    return std::optional<OutgoingSet>();
  }
  // The new session's text is the one of serial 0, which the worker's area
  // starts at.
  OutgoingSet outgoing{replayed->memory, 0, replayed->bytes, 0};
  outstanding_ = std::move(replayed);
  return outgoing;
}

bool AreaCopy::Answered(std::optional<AreaRefusal> refusal) {
  if (!outstanding_) {
    return false;
  }
  if (!refusal) {
    body_ = outstanding_->text;
    // The editor's place and the texts kept for presses were of the old text.
    epoch_ += 1;
    // A set text has the caret at its start (text-editor R10).
    caret_ = 0;
    anchor_ = 0;
  }
  outstanding_.reset();
  return true;
}

}  // namespace solibre::toolkit::detail
