// The text the worker draws for a field or an area (file-tracking R39, R45):
// its copy of the text the app sent, its caret and selection anchor, and the
// serial of the text it last applied. The app owns the editing; this applies
// what it sends (a whole field text, an area's whole text, an area's change
// by `after`, a caret move), refuses as protocol errors what can't be true of
// the text, and turns a press into a paragraph's start and the point within
// it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_DRAWN_TEXT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_DRAWN_TEXT_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "drawing/geometry.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/text_rope.h"

namespace solibre::display {

class DrawnText {
 public:
  /// What a change came to: put on the text, or left out because the text it
  /// was made on is not the one applied last, or not held for want of memory.
  enum class Outcome : std::uint8_t { kApplied, kIgnored, kNoMemory };

  /// Why a message can't be true of the text: the app is at fault.
  struct Problem {
    std::string reason;
  };
  using Result = std::expected<Outcome, Problem>;

  /// A field's text is at most this many bytes.
  static constexpr std::size_t kMaxFieldBytes = 1024;

  /// No text, at serial 0.
  DrawnText() = default;
  /// An area's text as the worker holds it: its `serial`, caret and anchor.
  DrawnText(scene::TextRope text, std::uint32_t serial, std::size_t caret,
            std::size_t anchor)
      : text_(std::move(text)),
        caret_(caret),
        anchor_(anchor),
        serial_(serial) {}

  /// The text, and the caret and the anchor of the selection, in bytes.
  [[nodiscard]] const scene::TextRope &Text() const { return text_; }
  [[nodiscard]] std::size_t Caret() const { return caret_; }
  [[nodiscard]] std::size_t Anchor() const { return anchor_; }
  /// The serial of the text applied last, 0 before any.
  [[nodiscard]] std::uint32_t Serial() const { return serial_; }

  /// A field's whole text: at most 1,024 bytes of text, the caret and the
  /// anchor on character boundaries of it.
  [[nodiscard]] Result SetFieldText(std::string_view text, std::uint64_t caret,
                                    std::uint64_t anchor);
  /// An area's whole text, of `serial`: held whenever memory allows, the
  /// caret and the anchor kept where they can be, else at the end.
  [[nodiscard]] Result SetAreaText(scene::TextRope text, std::uint32_t serial);
  /// An area's change, of serial `serial`, made on the text of `after`: the
  /// range `[start, end)` replaced by `inserted`. A change made on another
  /// text than the one applied last is ignored; a range outside the text, or
  /// a caret or anchor that is not on a character boundary of the text after
  /// the change, is a problem, and the text is as it was. The text it makes
  /// comes from `allocator`.
  [[nodiscard]] Result ChangeAreaText(
      std::uint32_t serial, std::uint32_t after, std::uint64_t start,
      std::uint64_t end, std::string_view inserted, std::uint64_t caret,
      std::uint64_t anchor,
      scene::RopeAllocator &allocator = scene::DefaultRopeAllocator());
  /// A move of the caret and the anchor alone.
  [[nodiscard]] Result SetCaret(std::uint64_t caret, std::uint64_t anchor);

  /// The top of the content that shows the caret's line by the least
  /// scroll from `top`, in a view `height` tall.
  [[nodiscard]] static double RevealedTop(AreaLines &lines, std::size_t caret,
                                          double top, double height);

  /// Where a press at `point` of the content lies: the start of the span it
  /// is in, and the point from that span's top and the text's left edge.
  struct PressPlace {
    std::size_t paragraph = 0;
    double x = 0;
    double y = 0;
  };
  [[nodiscard]] static PressPlace PlaceOfPress(AreaLayout &layout,
                                               const scene::TextRope &text,
                                               const PointF &point);

 private:
  /// Whether `at` is in `text` and starts a character, or is its end.
  [[nodiscard]] static bool OnBoundary(const scene::TextRope &text,
                                       std::uint64_t at);

  scene::TextRope text_;
  std::size_t caret_ = 0;
  std::size_t anchor_ = 0;
  std::uint32_t serial_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_DRAWN_TEXT_H_
