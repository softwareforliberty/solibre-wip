#include "typing_record.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include <solibre/memory/memory.h>

#include "scene/printable.h"

namespace solibre::toolkit::detail {

// A plain record: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct TypingRecord::Body {
  explicit Body(memory::MemoryPort &memory)
      : removed(memory), inserted(memory) {}

  std::size_t start = 0;
  memory::FallibleText removed;
  memory::FallibleText inserted;
  std::size_t caret_before = 0;
  std::size_t anchor_before = 0;
  std::size_t caret_after = 0;
  std::size_t anchor_after = 0;
  std::int64_t time = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

std::shared_ptr<TypingRecord> TypingRecord::Make(memory::MemoryPort &memory,
                                                 const TextChange &change,
                                                 std::int64_t time) {
  auto body = std::make_unique<Body>(memory);
  if (!body->removed.Assign(change.removed) ||
      !body->inserted.Assign(change.inserted)) {
    return nullptr;
  }
  body->start = change.start;
  body->caret_before = change.caret_before;
  body->anchor_before = change.anchor_before;
  body->caret_after = change.caret_after;
  body->anchor_after = change.anchor_after;
  body->time = time;
  // The constructor is private, so `make_shared` can't call it.
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  return std::shared_ptr<TypingRecord>(new TypingRecord(std::move(body)));
}

TypingRecord::TypingRecord(std::unique_ptr<Body> body)
    : body_(std::move(body)) {}

TypingRecord::~TypingRecord() = default;

TextChange TypingRecord::Change() const {
  return {.start = body_->start,
          .removed = body_->removed.view(),
          .inserted = body_->inserted.view(),
          .caret_before = body_->caret_before,
          .anchor_before = body_->anchor_before,
          .caret_after = body_->caret_after,
          .anchor_after = body_->anchor_after};
}

std::size_t TypingRecord::GrowthBytes(std::size_t added) const {
  return body_->inserted.GrowthBytes(added);
}

MergeResult TypingRecord::Merge(const TextChange &change, std::int64_t time,
                                bool fits) {
  const bool continues =
      fits && change.removed.empty() && !change.inserted.empty() &&
      change.start == body_->start + body_->inserted.view().size() &&
      change.caret_before == body_->caret_after && time >= body_->time &&
      time - body_->time <= kRunMilliseconds &&
      display::IsPrintable(change.inserted);
  if (!continues) {
    return MergeResult::kSeparate;
  }
  if (!body_->inserted.Append(change.inserted)) {
    return MergeResult::kNoMemory;
  }
  body_->caret_after = change.caret_after;
  body_->anchor_after = change.anchor_after;
  body_->time = time;
  return MergeResult::kMerged;
}

}  // namespace solibre::toolkit::detail
