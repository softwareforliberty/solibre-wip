#include "field_editor.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "selection.h"
#include "text_keys.h"
#include "text_layout.h"
#include "undo_history.h"
#include "unicode.h"

namespace solibre::display {
namespace {

// jscpd:ignore-start (display-core and the worker are programs that share only
// the protocol, so each holds its own UTF-8 decoder)
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;
constexpr char32_t kFirstPrintable = 0x20;
constexpr char32_t kDelete = 0x7F;
constexpr char32_t kLastControl = 0x9F;

// The byte length of the sequence a lead byte starts, or 0 for a byte that
// cannot start one.
std::size_t SequenceLength(unsigned char lead) {
  constexpr unsigned char kTwoMask = 0xE0;
  constexpr unsigned char kTwo = 0xC0;
  constexpr unsigned char kThreeMask = 0xF0;
  constexpr unsigned char kThree = 0xE0;
  constexpr unsigned char kFourMask = 0xF8;
  constexpr unsigned char kFour = 0xF0;
  if (lead < kContinuation) {
    return 1;
  }
  if ((lead & kTwoMask) == kTwo) {
    return 2;
  }
  if ((lead & kThreeMask) == kThree) {
    return 3;
  }
  if ((lead & kFourMask) == kFour) {
    return 4;
  }
  return 0;
}

// The value of the `length` bytes at the start of `text`, or nothing when a
// continuation byte is wrong, the form is overlong, or the value is a
// surrogate or above U+10FFFF.
std::optional<char32_t> Decode(std::string_view text, std::size_t length) {
  constexpr std::array<char32_t, 5> kMinimum = {0, 0, 0x80, 0x800, 0x10000};
  constexpr std::array<unsigned, 5> kLeadBits = {0, 0x7F, 0x1F, 0x0F, 0x07};
  constexpr char32_t kSurrogateFirst = 0xD800;
  constexpr char32_t kSurrogateLast = 0xDFFF;
  constexpr char32_t kLast = 0x10FFFF;
  constexpr unsigned kPayloadBits = 6;
  char32_t value =
      static_cast<unsigned char>(text.front()) & kLeadBits.at(length);
  for (std::size_t i = 1; i < length; ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if ((byte & kContinuationMask) != kContinuation) {
      return std::nullopt;
    }
    value = (value << kPayloadBits) | (byte & ~kContinuationMask);
  }
  if (value < kMinimum.at(length) || value > kLast ||
      (value >= kSurrogateFirst && value <= kSurrogateLast)) {
    return std::nullopt;
  }
  return value;
}

// The number of code points of well-formed UTF-8, counting each only when
// `all_printable` is false or it is printable; nothing when the text is not
// well formed, or when one is not printable and `all_printable` says all must
// be.
std::optional<std::size_t> Count(std::string_view text, bool all_printable) {
  std::size_t count = 0;
  while (!text.empty()) {
    const std::size_t length =
        SequenceLength(static_cast<unsigned char>(text.front()));
    if (length == 0 || length > text.size()) {
      return std::nullopt;
    }
    const std::optional<char32_t> value = Decode(text, length);
    if (!value) {
      return std::nullopt;
    }
    if (all_printable && (*value < kFirstPrintable ||
                          (*value >= kDelete && *value <= kLastControl))) {
      return std::nullopt;
    }
    ++count;
    text.remove_prefix(length);
  }
  return count;
}
// jscpd:ignore-end

// Whether `byte` starts a code point of the text, or is its end.
bool StartsCodePoint(std::string_view text, std::size_t byte) {
  return byte >= text.size() || (static_cast<unsigned char>(text[byte]) &
                                 kContinuationMask) != kContinuation;
}

// The last grapheme boundary at or before `byte`, or 0.
std::size_t BoundaryAtOrBefore(const TextLayout &layout, std::size_t byte) {
  const auto after = std::upper_bound(
      layout.stops.begin(), layout.stops.end(), byte,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return after == layout.stops.begin() ? 0 : std::prev(after)->byte;
}

// The grapheme boundary before `byte`, or 0.
std::size_t BoundaryBefore(const TextLayout &layout, std::size_t byte) {
  return byte == 0 ? 0 : BoundaryAtOrBefore(layout, byte - 1);
}

// The grapheme boundary after `byte`, or the end of the text.
std::size_t BoundaryAfter(const TextLayout &layout, std::size_t byte,
                          std::size_t end) {
  const auto after = std::upper_bound(
      layout.stops.begin(), layout.stops.end(), byte,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return after == layout.stops.end() ? end : after->byte;
}

// The start of the word at or before `byte`'s left: the start of the last
// word that begins before it, passing over the segments that are not words.
std::size_t WordStartBefore(const TextLayout &layout, std::size_t byte) {
  std::size_t start = 0;
  for (const Segment &segment : layout.words) {
    if (segment.word && segment.begin < byte) {
      start = segment.begin;
    }
  }
  return start;
}

// The end of the word that ends after `byte`, or the end of the text.
std::size_t WordEndAfter(const TextLayout &layout, std::size_t byte,
                         std::size_t end) {
  for (const Segment &segment : layout.words) {
    if (segment.word && segment.end > byte) {
      return segment.end;
    }
  }
  return end;
}

// Where the keys of the Text keys table that move the caret, move it to; in a
// field, the visual line is the whole text.
std::size_t MoveTarget(TextCommand key, std::size_t caret,
                       const FieldView &view) {
  switch (key) {
    case TextCommand::kLeft:
      return BoundaryBefore(*view.layout, caret);
    case TextCommand::kRight:
      return BoundaryAfter(*view.layout, caret, view.text.size());
    case TextCommand::kWordLeft:
      return WordStartBefore(*view.layout, caret);
    case TextCommand::kWordRight:
      return WordEndAfter(*view.layout, caret, view.text.size());
    case TextCommand::kLineStart:
    case TextCommand::kTextStart:
      return 0;
    case TextCommand::kLineEnd:
    case TextCommand::kTextEnd:
      return view.text.size();
    default:
      break;
  }
  return caret;
}

// Whether a key moves the caret backwards, so that with a selection it
// collapses to the selection's start.
bool MovesBack(TextCommand key) {
  return key == TextCommand::kLeft || key == TextCommand::kWordLeft ||
         key == TextCommand::kLineStart || key == TextCommand::kTextStart;
}

// The bytes a deleting key deletes from the caret, when nothing is selected.
std::pair<std::size_t, std::size_t> DeletedFrom(TextCommand key,
                                                std::size_t caret,
                                                const FieldView &view) {
  switch (key) {
    case TextCommand::kBackspace:
      return {BoundaryBefore(*view.layout, caret), caret};
    case TextCommand::kDelete:
      return {caret, BoundaryAfter(*view.layout, caret, view.text.size())};
    case TextCommand::kWordBackspace:
      return {WordStartBefore(*view.layout, caret), caret};
    default:
      return {caret, WordEndAfter(*view.layout, caret, view.text.size())};
  }
}

bool Deletes(TextCommand key) {
  return key == TextCommand::kBackspace || key == TextCommand::kDelete ||
         key == TextCommand::kWordBackspace || key == TextCommand::kWordDelete;
}

// Whether a key is one of the Area keys, which a field doesn't take.
bool IsAreaKey(TextCommand key) {
  return key == TextCommand::kUp || key == TextCommand::kDown ||
         key == TextCommand::kPageUp || key == TextCommand::kPageDown;
}

// The byte of the grapheme on the first line whose extent between its two
// caret stops holds `x`, else where a hit test of `x` lands.
std::size_t GraphemeAt(const TextLayout &layout, double x) {
  for (std::size_t i = 0; i + 1 < layout.stops.size(); ++i) {
    const CaretStop &from = layout.stops.at(i);
    const CaretStop &to = layout.stops.at(i + 1);
    if (from.line == 0 && to.line == 0 && x >= std::min(from.x, to.x) &&
        x < std::max(from.x, to.x)) {
      return from.byte;
    }
  }
  return layout.HitTest(x);
}

// The word segment, or other segment, that holds the grapheme `x` is over: the
// grapheme whose extent between its two caret stops holds `x`, else the first
// or the last for an `x` before or past the text.
std::pair<std::size_t, std::size_t> SegmentAt(const FieldView &view, double x) {
  const TextLayout &layout = *view.layout;
  std::size_t byte = GraphemeAt(layout, x);
  if (byte >= view.text.size() && byte > 0) {
    byte = BoundaryBefore(layout, byte);
  }
  for (const Segment &segment : layout.words) {
    if (byte >= segment.begin && byte < segment.end) {
      return {segment.begin, segment.end};
    }
  }
  return {byte, byte};
}

}  // namespace

bool IsPrintable(std::string_view text) {
  return !text.empty() && Count(text, true).has_value();
}

std::size_t CodePoints(std::string_view text) {
  return Count(text, false).value_or(0);
}

void FieldEditor::TakeFocus(std::int64_t now) { blink_.TakeFocus(now); }

void FieldEditor::Touch(std::int64_t now) { blink_.Touch(now); }

bool FieldEditor::CaretShown(std::int64_t now, bool focused) const {
  return blink_.Shown(now, focused);
}

std::optional<std::int64_t> FieldEditor::NextBlink(std::int64_t now,
                                                   bool focused) const {
  return blink_.NextChange(now, focused);
}

std::optional<std::pair<std::size_t, std::size_t>> FieldEditor::Selection()
    const {
  return SelectionBetween(caret_, anchor_);
}

void FieldEditor::Snap(const FieldView &view) {
  for (std::size_t *byte : {&caret_, &anchor_}) {
    *byte = std::min(*byte, view.text.size());
    *byte = BoundaryAtOrBefore(*view.layout, *byte);
    while (!StartsCodePoint(view.text, *byte)) {
      --*byte;
    }
  }
}

void FieldEditor::Settle(const FieldView &view) { Snap(view); }

void FieldEditor::TextChanged(const FieldView &view) {
  caret_ = view.text.size();
  anchor_ = caret_;
  presses_.Reset();
  ClearHistory();
  Snap(view);
}

void FieldEditor::Select(std::size_t caret, std::size_t anchor,
                         const FieldView &view) {
  caret_ = caret;
  anchor_ = anchor;
  Snap(view);
}

// A deleting key: the selection goes, else what the key deletes from the
// caret; the text without it, or nothing when no whole code points are cut.
std::optional<std::string> FieldEditor::Delete(TextCommand key,
                                               const FieldView &view,
                                               std::int64_t now) {
  const auto selection = Selection();
  const auto [first, last] =
      selection ? *selection : DeletedFrom(key, caret_, view);
  if (first == last || !StartsCodePoint(view.text, first) ||
      !StartsCodePoint(view.text, last)) {
    return std::nullopt;
  }
  std::string text(view.text);
  UndoStep<std::string> step{
      first, text.substr(first, last - first), "", caret_, anchor_, first,
      first};
  text.erase(first, last - first);
  reports_.Report(history_.Record(std::move(step), false, now));
  caret_ = first;
  anchor_ = first;
  return text;
}

// R44: the next undo or redo step as a new text, the caret and selection as
// the step says. A step that doesn't fit the text, which the field's own
// edits never make, empties the history.
std::optional<std::string> FieldEditor::Step(bool undo, const FieldView &view) {
  const auto step = undo ? history_.Undo() : history_.Redo();
  if (!step) {
    return std::nullopt;
  }
  return Apply(*step, undo, view);
}

// R51: the toolkit's undo or redo of the step `serial`, when that is the top
// step; otherwise the step is stale, which the report tells it.
std::optional<std::string> FieldEditor::UndoSerial(std::uint32_t serial,
                                                   bool redo,
                                                   const FieldView &view) {
  Snap(view);
  const auto step = redo ? history_.RedoIf(serial) : history_.UndoIf(serial);
  if (!step) {
    reports_.Report(TextStepKind::kStale, serial);
    return std::nullopt;
  }
  std::optional<std::string> text = Apply(*step, !redo, view);
  if (text) {
    reports_.Report(redo ? TextStepKind::kRedone : TextStepKind::kUndone,
                    serial);
  } else {
    reports_.Report(TextStepKind::kStale, serial);
  }
  return text;
}

std::optional<std::string> FieldEditor::Apply(const UndoStep<std::string> &step,
                                              bool undo,
                                              const FieldView &view) {
  const std::string &gone = undo ? step.inserted : step.removed;
  const std::string &back = undo ? step.removed : step.inserted;
  if (step.start + gone.size() > view.text.size() ||
      view.text.substr(step.start, gone.size()) != gone) {
    ClearHistory();
    return std::nullopt;
  }
  std::string text(view.text);
  text.replace(step.start, gone.size(), back);
  caret_ = undo ? step.caret_before : step.caret_after;
  anchor_ = undo ? step.anchor_before : step.anchor_after;
  return text;
}

std::optional<std::string> FieldEditor::Key(TextCommand key, bool shift,
                                            const FieldView &view,
                                            std::int64_t now) {
  Snap(view);
  if (IsAreaKey(key)) {
    return std::nullopt;
  }
  if (key == TextCommand::kUndo || key == TextCommand::kRedo) {
    return Step(key == TextCommand::kUndo, view);
  }
  if (Deletes(key)) {
    return Delete(key, view, now);
  }
  history_.Break();
  if (key == TextCommand::kSelectAll) {
    anchor_ = 0;
    caret_ = view.text.size();
    return std::nullopt;
  }
  if (const auto selection = Selection(); selection && !shift) {
    caret_ = MovesBack(key) ? selection->first : selection->second;
  } else {
    caret_ = MoveTarget(key, caret_, view);
  }
  if (!shift) {
    anchor_ = caret_;
  }
  return std::nullopt;
}

std::optional<std::string> FieldEditor::Insert(std::string_view typed,
                                               std::uint16_t max_length,
                                               const FieldView &view,
                                               std::int64_t now) {
  Snap(view);
  if (!IsPrintable(typed)) {
    return std::nullopt;
  }
  const auto [first, last] = Selection().value_or(std::pair{caret_, caret_});
  const std::string_view before = view.text.substr(0, first);
  const std::string_view after = view.text.substr(last);
  const std::size_t bytes = before.size() + typed.size() + after.size();
  const std::size_t points =
      CodePoints(before) + CodePoints(typed) + CodePoints(after);
  if (bytes > kFieldMaxBytes || points > max_length ||
      !StartsCodePoint(view.text, first) || !StartsCodePoint(view.text, last)) {
    return std::nullopt;
  }
  std::string text;
  text.reserve(bytes);
  text.append(before).append(typed).append(after);
  reports_.Report(history_.Record(
      {first, std::string(view.text.substr(first, last - first)),
       std::string(typed), caret_, anchor_, first + typed.size(),
       first + typed.size()},
      true, now));
  caret_ = first + typed.size();
  anchor_ = caret_;
  return text;
}

void FieldEditor::PressAt(double x, bool shift, std::int64_t now,
                          const FieldView &view) {
  Snap(view);
  history_.Break();
  const std::uint8_t count = presses_.Press({x, 0}, now, view.scale);
  if (!shift && count >= 2) {
    const auto [first, last] = SegmentAt(view, x);
    anchor_ = first;
    caret_ = last;
    presses_.Reset();
    return;
  }
  caret_ = view.layout->HitTest(x);
  if (!shift) {
    anchor_ = caret_;
  }
}

void FieldEditor::DragTo(double x, const FieldView &view) {
  Snap(view);
  caret_ = view.layout->HitTest(x);
}

double FieldEditor::Scroll(const FieldView &view, double inner_width) {
  const double x = view.layout->CaretX(caret_);
  if (x < scroll_) {
    scroll_ = x;
  } else if (x > scroll_ + inner_width) {
    scroll_ = x - inner_width;
  }
  const double most = std::max(0.0, view.layout->width - inner_width);
  scroll_ = std::clamp(scroll_, 0.0, most);
  return scroll_;
}

}  // namespace solibre::display
