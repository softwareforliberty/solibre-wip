// The toolkit's copy of one text area's text (text-editor R12): each change
// applied to it, the serial of the last, and the sets of its text that wait
// for the worker's answer. Pure: the memory it seals comes through the
// `TextMemory` port.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_text_body.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/text_rope.h"
#include "typing_record.h"

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// An edit as it was applied to the copy.
struct AppliedEdit {
  /// The bytes the edit replaced, in the text before it.
  std::size_t start = 0;
  std::size_t end = 0;
  /// The bytes it put there.
  std::shared_ptr<const AreaTextBody> inserted;
};

/// A set of the text as it goes to the worker.
struct OutgoingSet {
  /// The sealed memory that holds the text; null for an empty text.
  std::shared_ptr<const SealedPixels> memory;
  /// The text's size in bytes.
  std::uint64_t bytes = 0;
  /// The serial of this text: the changes made on it name it as their
  /// `after`.
  std::uint32_t serial = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaCopy {
 public:
  /// An empty copy, whose ropes take their memory from `allocator`, which
  /// outlives it.
  explicit AreaCopy(display::scene::RopeAllocator &allocator =
                        display::scene::DefaultRopeAllocator());

  /// The text as it is now: never null.
  [[nodiscard]] const std::shared_ptr<const AreaTextBody> &Body() const {
    return body_;
  }
  /// The allocator the copy's ropes take their memory from.
  [[nodiscard]] display::scene::RopeAllocator &Allocator() const {
    return *allocator_;
  }
  /// The serial of the last change or set taken, or 0.
  [[nodiscard]] std::uint32_t Serial() const { return text_serial_; }
  /// Which text the copy holds, as a count: another when the text became one
  /// the editor and the kept texts knew nothing of (a set the worker took,
  /// a new session).
  [[nodiscard]] std::uint32_t Epoch() const { return epoch_; }
  /// The serial of the next change or set, which the copy has now taken.
  [[nodiscard]] std::uint32_t NextSerial() {
    text_serial_ = ++serial_;
    return text_serial_;
  }
  /// The worker refused the changes after the text of serial `serial`: the
  /// copy goes back to `text`, which is that text, and the next change is
  /// made on it, while its own serial is still a new one. The caret and the
  /// anchor stay within the text.
  void PutBack(const display::scene::TextRope &text, std::uint32_t serial);

  /// The caret and the anchor, in bytes, as the last `ApplyChange` left
  /// them; 0 before any.
  [[nodiscard]] std::size_t Caret() const { return caret_; }
  [[nodiscard]] std::size_t Anchor() const { return anchor_; }
  /// Moves the caret and the anchor, as a key or a press does.
  void SetSelection(std::size_t caret, std::size_t anchor) {
    caret_ = caret;
    anchor_ = anchor;
  }
  /// Where the caret is, in the units of `TextAreaCaret`: its 1-based line
  /// and column, the code points selected and the lines the text has.
  [[nodiscard]] TextAreaCaret Report() const;
  /// Puts `change` on the text, or takes it off when `reverse`, and sets the
  /// caret and the anchor to those after it, or before it when reversed.
  /// `NoMemory`, with nothing changed, when the text cannot be held.
  [[nodiscard]] std::expected<void, display::scene::NoMemory> ApplyChange(
      const TextChange &change, bool reverse);

  /// Checks `text` once, seals it through `memory` and keeps it as the set
  /// to send, in place of any set that waits: the text the copy becomes when
  /// the worker answers `area-set`. `kTextInvalid` for bytes that are not a
  /// text, `kNoMemory` for a text that cannot be sealed or held; nothing is
  /// kept then.
  [[nodiscard]] std::expected<std::shared_ptr<const AreaTextBody>, Error> Set(
      std::string_view text, TextMemory &memory);
  /// A new session: the worker knows nothing of the text. Seals the current
  /// copy, never the last set's text, to send and makes it the outstanding
  /// set, and resets the last serial to 0. A set that was
  /// outstanding is kept to be sent after the answer, unless a newer one
  /// waits; a set that waits keeps waiting. None to send for an empty copy.
  /// `kNoMemory`, with nothing changed, when the copy cannot be sealed.
  [[nodiscard]] std::expected<std::optional<OutgoingSet>, Error> Replay(
      TextMemory &memory);
  /// Whether a set has not been sent yet.
  [[nodiscard]] bool HasUnsent() const { return waiting_.has_value(); }
  /// The set that waits, to be sent now, when none is outstanding: it is
  /// then the outstanding one, until the worker answers.
  [[nodiscard]] std::optional<OutgoingSet> TakeToSend();
  /// The worker answered the outstanding set: `area-set` when `refusal` is
  /// none, which makes its text the copy's, else `area-refused`. False, and
  /// nothing changes, when no set was outstanding, or when `serial`, which
  /// is not 0, is not the outstanding set's: a refusal names it, an
  /// `area-set` names the newest serial applied, which is not before it.
  bool Answered(std::optional<AreaRefusal> refusal, std::uint32_t serial = 0);

 private:
  // A set kept until the worker has answered it.
  struct KeptSet {
    std::shared_ptr<const SealedPixels> memory;
    std::uint64_t bytes = 0;
    std::shared_ptr<const AreaTextBody> text;
    /// The serial the set was sent with, 0 for a replayed one.
    std::uint32_t serial = 0;
  };

  display::scene::RopeAllocator *allocator_;
  std::shared_ptr<const AreaTextBody> body_;
  // The newest serial taken, and the serial of the text the copy holds,
  // which a refusal sets back.
  std::uint32_t serial_ = 0;
  std::uint32_t text_serial_ = 0;
  std::uint32_t epoch_ = 0;
  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  // The set sent and not yet answered, and the newest one that waits.
  std::optional<KeptSet> outstanding_;
  std::optional<KeptSet> waiting_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_
