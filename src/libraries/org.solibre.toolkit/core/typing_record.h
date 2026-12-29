// The record of one Typing step (file-tracking R40, R47): what an edit of a
// field or area replaced and put there, with the carets before and after, held
// in memory the undo stack counts. A run of typed text grows one record when
// each key is a printable insertion at the caret and within one second of the
// last. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TYPING_RECORD_H_
#define SOLIBRE_TOOLKIT_CORE_TYPING_RECORD_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include <solibre/memory/memory.h>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// An edit: the bytes `[start, start + removed.size())` of the text before it
/// became `inserted`, the caret and the selection's anchor before and after.
struct TextChange {
  std::size_t start = 0;
  std::string_view removed;
  std::string_view inserted;
  std::size_t caret_before = 0;
  std::size_t anchor_before = 0;
  std::size_t caret_after = 0;
  std::size_t anchor_after = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// How long after the last key a typed key still joins the run.
inline constexpr std::int64_t kRunMilliseconds = 1000;

/// What `TypingRecord::Merge` did.
enum class MergeResult : std::uint8_t {
  /// The change joined the record.
  kMerged,
  /// It is not part of the run: the record is unchanged.
  kSeparate,
  /// It is part of the run but cannot be held: the record is unchanged.
  kNoMemory,
};

class TypingRecord {
 public:
  /// A record of `change`, made at `time` milliseconds, whose text is taken
  /// from `memory`, which outlives it; null when it cannot be held.
  [[nodiscard]] static std::shared_ptr<TypingRecord> Make(
      memory::MemoryPort &memory, const TextChange &change, std::int64_t time);

  TypingRecord(const TypingRecord &) = delete;
  TypingRecord &operator=(const TypingRecord &) = delete;
  TypingRecord(TypingRecord &&) = delete;
  TypingRecord &operator=(TypingRecord &&) = delete;
  ~TypingRecord();

  /// The record's change as one edit, whose views last until the record
  /// changes.
  [[nodiscard]] TextChange Change() const;

  /// The bytes more the record's text would take from the memory port to
  /// hold `added` bytes more, room that doubles included: what `Merge`'s
  /// `fits` must be asked about.
  [[nodiscard]] std::size_t GrowthBytes(std::size_t added) const;

  /// Joins `change`, made at `time`, to the record when it continues the
  /// run: a printable insertion where the record's caret is, no more than
  /// `kRunMilliseconds` after the record's last time, and `fits`: the stack
  /// can hold the growth of `GrowthBytes` within its byte limit, so that no
  /// one step outgrows the limit (R40).
  [[nodiscard]] MergeResult Merge(const TextChange &change, std::int64_t time,
                                  bool fits);

 private:
  struct Body;
  explicit TypingRecord(std::unique_ptr<Body> body);

  std::unique_ptr<Body> body_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TYPING_RECORD_H_
