#include "area_copy.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_text_body.h"
#include "ports.h"
#include "scene/area_caret.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"
#include "typing_record.h"

namespace solibre::toolkit::detail {
namespace {

namespace scene = display::scene;
using Rope = std::expected<scene::TextRope, scene::NoMemory>;

}  // namespace

AreaCopy::AreaCopy(scene::RopeAllocator &allocator)
    : allocator_(&allocator),
      body_(std::make_shared<const AreaTextBody>(scene::TextRope())) {}

TextAreaCaret AreaCopy::Report() const {
  const display::CaretReport report =
      display::CaretOf(body_->Rope(), caret_, anchor_);
  return {.line = report.line,
          .column = report.column,
          .selected = report.selected,
          .lines = report.lines};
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

void AreaCopy::PutBack(const scene::TextRope &text, std::uint32_t serial) {
  body_ = std::make_shared<const AreaTextBody>(text);
  text_serial_ = serial;
  // The editor's place and the texts kept for presses were of the old text.
  epoch_ += 1;
  caret_ = std::min(caret_, body_->Size());
  anchor_ = std::min(anchor_, body_->Size());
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
  waiting_ = KeptSet{
      .memory = std::move(sealed->memory), .bytes = text.size(), .text = body};
  return body;
}

std::optional<OutgoingSet> AreaCopy::TakeToSend() {
  if (outstanding_ || !waiting_) {
    return std::nullopt;
  }
  KeptSet kept = std::move(*waiting_);
  waiting_.reset();
  OutgoingSet outgoing{.memory = kept.memory, .bytes = kept.bytes, .serial = 0};
  outgoing.serial = NextSerial();
  kept.serial = outgoing.serial;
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
    replayed = KeptSet{.memory = std::move(sealed->memory),
                       .bytes = text->size(),
                       .text = body_};
  }
  if (outstanding_ && !waiting_) {
    waiting_ = std::move(outstanding_);
  }
  outstanding_.reset();
  serial_ = 0;
  text_serial_ = 0;
  // The worker knows none of the changes made or kept for presses.
  epoch_ += 1;
  if (!replayed) {
    return std::optional<OutgoingSet>();
  }
  // The new session's text is the one of serial 0, which the worker's area
  // starts at.
  OutgoingSet outgoing{
      .memory = replayed->memory, .bytes = replayed->bytes, .serial = 0};
  outstanding_ = std::move(replayed);
  return outgoing;
}

bool AreaCopy::Answered(std::optional<AreaRefusal> refusal,
                        std::uint32_t serial) {
  if (!outstanding_) {
    return false;
  }
  if (serial != 0 && (refusal ? serial != outstanding_->serial
                              : serial < outstanding_->serial)) {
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
