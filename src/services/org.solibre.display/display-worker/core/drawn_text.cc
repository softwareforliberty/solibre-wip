#include "drawn_text.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include "drawing/geometry.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"

namespace solibre::display {
namespace {

// The first byte of a continuation of a UTF-8 character is 10xxxxxx.
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

}  // namespace

bool DrawnText::OnBoundary(const scene::TextRope &text, std::uint64_t at) {
  if (at > text.Size()) {
    return false;
  }
  return at == text.Size() || (text.ByteAt(static_cast<std::size_t>(at)) &
                               kContinuationMask) != kContinuation;
}

DrawnText::Result DrawnText::SetFieldText(std::string_view text,
                                          std::uint64_t caret,
                                          std::uint64_t anchor) {
  if (text.size() > kMaxFieldBytes) {
    return std::unexpected(Problem{"a field's text is over 1,024 bytes"});
  }
  if (!scene::IsText(text)) {
    return std::unexpected(Problem{"a field's text is not text"});
  }
  auto made = scene::TextRope::FromBytes(text);
  if (!made) {
    return Outcome::kNoMemory;
  }
  if (!OnBoundary(*made, caret) || !OnBoundary(*made, anchor)) {
    return std::unexpected(Problem{"the caret is not in the field's text"});
  }
  text_ = *std::move(made);
  caret_ = static_cast<std::size_t>(caret);
  anchor_ = static_cast<std::size_t>(anchor);
  return Outcome::kApplied;
}

DrawnText::Result DrawnText::SetAreaText(scene::TextRope text,
                                         std::uint32_t serial) {
  text_ = std::move(text);
  serial_ = serial;
  // The caret and the anchor stay where they can; the app sends them again.
  caret_ = text_.Size();
  anchor_ = text_.Size();
  return Outcome::kApplied;
}

DrawnText::Result DrawnText::ChangeAreaText(
    std::uint32_t serial, std::uint32_t after, std::uint64_t start,
    std::uint64_t end, std::string_view inserted, std::uint64_t caret,
    std::uint64_t anchor, scene::RopeAllocator &allocator) {
  if (after != serial_) {
    return Outcome::kIgnored;
  }
  if (start > end || end > text_.Size()) {
    return std::unexpected(Problem{"a change's range is outside the text"});
  }
  auto changed =
      text_.Replace(static_cast<std::size_t>(start),
                    static_cast<std::size_t>(end), inserted, allocator);
  if (!changed) {
    return Outcome::kNoMemory;
  }
  if (!OnBoundary(*changed, caret) || !OnBoundary(*changed, anchor)) {
    return std::unexpected(Problem{"the caret is not in the changed text"});
  }
  text_ = *std::move(changed);
  caret_ = static_cast<std::size_t>(caret);
  anchor_ = static_cast<std::size_t>(anchor);
  serial_ = serial;
  return Outcome::kApplied;
}

DrawnText::Result DrawnText::SetCaret(std::uint64_t caret,
                                      std::uint64_t anchor) {
  if (!OnBoundary(text_, caret) || !OnBoundary(text_, anchor)) {
    return std::unexpected(Problem{"the caret is not in the text"});
  }
  caret_ = static_cast<std::size_t>(caret);
  anchor_ = static_cast<std::size_t>(anchor);
  return Outcome::kApplied;
}

double DrawnText::RevealedTop(AreaLines &lines, std::size_t caret, double top,
                              double height) {
  const LinePlace place = lines.PlaceOf(caret);
  if (place.top < top) {
    return place.top;
  }
  const double bottom = place.top + place.height;
  return bottom > top + height ? std::max(0.0, bottom - height) : top;
}

DrawnText::PressPlace DrawnText::PlaceOfPress(AreaLayout &layout,
                                              const scene::TextRope &text,
                                              const PointF &point) {
  const auto span = layout.LaidSpanAt(text, point.y);
  return {span.start, point.x, point.y - span.top};
}

}  // namespace solibre::display
