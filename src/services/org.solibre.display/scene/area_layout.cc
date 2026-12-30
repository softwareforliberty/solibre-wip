#include "area_layout.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "text_layout.h"
#include "text_rope.h"
#include "unicode.h"

namespace solibre::display {
namespace {

// The spec's Anchor: a paragraph over 16 KiB is laid out in spans from one
// anchor to the next, an anchor being the first opportunity at or after each
// multiple of 8 KiB, found by a scan begun 64 bytes before it.
constexpr std::size_t kSpanLimit = 16384;
constexpr std::size_t kGrid = 8192;
constexpr std::size_t kScanBack = 64;
// A scan reads this many bytes at first, and twice as many each time it finds
// no opportunity; an opportunity this close to its end isn't trusted, as what
// follows it may change it.
constexpr std::size_t kFirstWindow = 16384;
constexpr std::size_t kLookAhead = 1024;
// The most bytes of a paragraph its base direction is read from.
constexpr std::size_t kDirectionBytes = 8192;
// The most anchors kept before they are forgotten.
constexpr std::size_t kMostAnchors = 4096;

// How many code points of a space's width a line of `width` holds, at least 1.
double CharsPerLine(double space, double width) {
  return space > 0 ? std::max(1.0, width / space) : 1.0;
}

// The bytes `[start, end)` of the text.
std::string Copy(const scene::TextRope &text, std::size_t start,
                 std::size_t end) {
  std::string bytes;
  bytes.reserve(end - start);
  text.ForEachChunk(start, end,
                    [&bytes](std::string_view piece) { bytes.append(piece); });
  return bytes;
}

// UTF-8: a byte 10xxxxxx continues a character, and one from 0xC0 starts a
// sequence of several.
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuationBits = 0x80;
constexpr unsigned char kSequenceLead = 0xC0;

bool IsContinuation(unsigned char byte) {
  return (byte & kContinuationMask) == kContinuationBits;
}

// The first character start at or after `from` in the paragraph of `length`
// bytes at `start`.
std::size_t FirstCharacterStart(const scene::TextRope &text, std::size_t start,
                                std::size_t length, std::size_t from) {
  while (from < length && IsContinuation(text.ByteAt(start + from))) {
    ++from;
  }
  return from;
}

// The paragraph offset after the first line break opportunity at or after
// `grid` in `bytes`, which are the paragraph's from `from` on. The paragraph's
// end is no opportunity; one near the end of a window that isn't the
// paragraph's last may not stand.
std::optional<std::size_t> AnchorInWindow(UnicodeText &unicode,
                                          const std::string &bytes,
                                          std::size_t from, std::size_t grid,
                                          bool whole) {
  std::vector<LineBreak> breaks = unicode.LineBreaks(bytes);
  breaks.resize(bytes.size(), LineBreak::kNone);
  std::size_t limit = bytes.size() - 1;
  if (!whole) {
    limit = bytes.size() > kLookAhead ? bytes.size() - kLookAhead : 0;
  }
  for (std::size_t i = grid - from - 1; i < limit; ++i) {
    if (breaks.at(i) != LineBreak::kNone &&
        !IsAreaControlByte(static_cast<unsigned char>(bytes.at(i)))) {
      return from + i + 1;
    }
  }
  return std::nullopt;
}

}  // namespace

AreaLayout::AreaLayout(TextLayouter &layouter, UnicodeText &unicode,
                       FontId font, double width)
    : layouter_(&layouter),
      unicode_(&unicode),
      font_(font),
      width_(width),
      line_height_(layouter.LineHeight(font)),
      chars_per_line_(CharsPerLine(layouter.SpaceAdvance(font), width)) {}

void AreaLayout::Note(const scene::TextRope &text) {
  size_ = text.Size();
  breaks_ = text.Breaks();
}

void AreaLayout::SetText(const scene::TextRope &text) {
  items_.clear();
  anchors_.clear();
  Note(text);
}

void AreaLayout::SetWidth(double width) {
  width_ = width;
  chars_per_line_ = CharsPerLine(layouter_->SpaceAdvance(font_), width);
  items_.clear();
}

double AreaLayout::Estimate(std::size_t breaks, std::size_t bytes) const {
  const auto lines = static_cast<double>(breaks + 1);
  const auto others = static_cast<double>(bytes - breaks);
  return line_height_ * (lines + others / chars_per_line_);
}

double AreaLayout::Estimate(const scene::TextRope &text, std::size_t at) const {
  const std::size_t paragraphs = text.ParagraphOf(at);
  return line_height_ *
         (static_cast<double>(paragraphs) +
          static_cast<double>(at - paragraphs) / chars_per_line_);
}

double AreaLayout::TopOf(const scene::TextRope &text, std::size_t at) const {
  double top = Estimate(text, at);
  for (auto item = items_.begin(); item != items_.end() && item->first < at;
       ++item) {
    top += item->second.correction;
  }
  return top;
}

std::size_t AreaLayout::ParagraphAt(const scene::TextRope &text,
                                    double y) const {
  std::size_t low = 0;
  std::size_t high = text.Breaks();
  while (low < high) {
    const std::size_t middle = low + (high - low + 1) / 2;
    if (TopOf(text, text.ParagraphStart(middle)) <= y) {
      low = middle;
    } else {
      high = middle - 1;
    }
  }
  return low;
}

double AreaLayout::ContentHeight(const scene::TextRope &text) {
  Note(text);
  double height = Estimate(text.Breaks(), text.Size());
  for (const auto &[start, item] : items_) {
    height += item.correction;
  }
  return height;
}

BaseDirection AreaLayout::BaseOf(const scene::TextRope &text, std::size_t start,
                                 std::size_t length) {
  std::string bytes =
      Copy(text, start, start + std::min(length, kDirectionBytes));
  if (bytes.size() < length) {
    // A character the cut may have divided goes.
    while (!bytes.empty() &&
           IsContinuation(static_cast<unsigned char>(bytes.back()))) {
      bytes.pop_back();
    }
    if (!bytes.empty() &&
        static_cast<unsigned char>(bytes.back()) >= kSequenceLead) {
      bytes.pop_back();
    }
  }
  return unicode_->Bidi(bytes, BaseDirection::kAuto).base_level % 2 == 1
             ? BaseDirection::kRightToLeft
             : BaseDirection::kLeftToRight;
}

std::optional<std::size_t> AreaLayout::AnchorOf(const scene::TextRope &text,
                                                std::size_t start,
                                                std::size_t length,
                                                std::size_t multiple) {
  const auto key = std::pair{start, multiple};
  if (const auto found = anchors_.find(key); found != anchors_.end()) {
    return found->second;
  }
  const std::size_t grid = multiple * kGrid;
  // The first character start at or after 64 bytes before the multiple.
  const std::size_t from =
      FirstCharacterStart(text, start, length, grid - kScanBack);
  std::optional<std::size_t> anchor;
  for (std::size_t window = kFirstWindow;; window *= 2) {
    const std::size_t to = std::min(length, from + window);
    const bool whole = to == length;
    anchor = AnchorInWindow(*unicode_, Copy(text, start + from, start + to),
                            from, grid, whole);
    if (anchor || whole) {
      break;
    }
  }
  if (anchors_.size() >= kMostAnchors) {
    anchors_.clear();
  }
  anchors_.emplace(key, anchor);
  return anchor;
}

std::pair<std::size_t, std::size_t> AreaLayout::SpanOf(
    const scene::TextRope &text, std::size_t byte) {
  const std::size_t paragraph = text.ParagraphOf(std::min(byte, text.Size()));
  const std::size_t start = text.ParagraphStart(paragraph);
  const std::size_t end = text.ParagraphEnd(paragraph);
  const std::size_t length = end - start;
  if (length <= kSpanLimit) {
    return {start, end};
  }
  const std::size_t at = std::min(byte, end) - start;
  // The multiples of 8 KiB inside the paragraph.
  const std::size_t most = (length - 1) / kGrid;
  std::size_t multiple = std::min(at / kGrid, most);
  std::size_t from = 0;
  for (; multiple > 0; --multiple) {
    const std::optional<std::size_t> anchor =
        AnchorOf(text, start, length, multiple);
    if (anchor && *anchor <= at) {
      from = *anchor;
      break;
    }
  }
  std::size_t to = length;
  for (std::size_t next = multiple + 1; next <= most; ++next) {
    const std::optional<std::size_t> anchor =
        AnchorOf(text, start, length, next);
    if (anchor && *anchor > from) {
      to = *anchor;
      break;
    }
  }
  return {start + from, start + to};
}

AreaLayout::Item &AreaLayout::Laid(const scene::TextRope &text,
                                   std::size_t start, std::size_t end) {
  auto found = items_.find(start);
  if (found != items_.end() && found->second.end != end) {
    items_.erase(found);
    found = items_.end();
  }
  if (found == items_.end()) {
    const std::size_t paragraph = text.ParagraphOf(start);
    const std::size_t first = text.ParagraphStart(paragraph);
    const std::size_t last = text.ParagraphEnd(paragraph);
    const BaseDirection base = last - first > kSpanLimit
                                   ? BaseOf(text, first, last - first)
                                   : BaseDirection::kAuto;
    Item item;
    item.end = end;
    item.layout = layouter_->LayParagraph(Copy(text, start, end), font_, width_,
                                          base, TextMode::kArea);
    item.height = item.layout->height;
    // A paragraph's line is counted with its last span.
    const double estimate =
        line_height_ * ((end == last ? 1.0 : 0.0) +
                        static_cast<double>(end - start) / chars_per_line_);
    item.correction = item.height - estimate;
    found = items_.emplace(start, std::move(item)).first;
  }
  found->second.used = ++clock_;
  return found->second;
}

std::pair<std::size_t, std::size_t> AreaLayout::SpanAt(
    const scene::TextRope &text, std::size_t paragraph, double y) {
  const std::size_t start = text.ParagraphStart(paragraph);
  const std::size_t end = text.ParagraphEnd(paragraph);
  if (end - start <= kSpanLimit) {
    return {start, end};
  }
  std::size_t at = start;
  double top = TopOf(text, start);
  for (auto item = items_.lower_bound(start);
       item != items_.end() && item->first < end; ++item) {
    const double gap =
        line_height_ * static_cast<double>(item->first - at) / chars_per_line_;
    if (y < top + gap) {
      break;
    }
    top += gap;
    if (y < top + item->second.height) {
      return {item->first, item->second.end};
    }
    top += item->second.height;
    at = item->second.end;
  }
  const double bytes = std::max(0.0, y - top) * chars_per_line_ / line_height_;
  const std::size_t byte = std::min(end, at + static_cast<std::size_t>(bytes));
  return SpanOf(text, byte);
}

AreaLayout::LaidSpan AreaLayout::LaidSpanOf(const scene::TextRope &text,
                                            std::size_t byte) {
  const auto [start, end] = SpanOf(text, std::min(byte, text.Size()));
  const Item &item = Laid(text, start, end);
  return {.start = start,
          .end = end,
          .layout = item.layout,
          .top = TopOf(text, start)};
}

AreaLayout::LaidSpan AreaLayout::LaidSpanAt(const scene::TextRope &text,
                                            double y) {
  const auto [start, end] = SpanAt(text, ParagraphAt(text, y), y);
  const Item &item = Laid(text, start, end);
  return {.start = start,
          .end = end,
          .layout = item.layout,
          .top = TopOf(text, start)};
}

double AreaLayout::Trim(const std::vector<std::size_t> &keep, std::size_t top) {
  std::vector<std::pair<std::uint64_t, std::size_t>> others;
  for (const auto &[start, item] : items_) {
    if (!std::ranges::binary_search(keep, start)) {
      others.emplace_back(item.used, start);
    }
  }
  if (others.size() <= kExtraKept) {
    return 0;
  }
  std::ranges::sort(others, std::greater<>());
  double shift = 0;
  for (std::size_t i = kExtraKept; i < others.size(); ++i) {
    const auto item = items_.find(others.at(i).second);
    if (item->first < top) {
      shift -= item->second.correction;
    }
    items_.erase(item);
  }
  return shift;
}

AreaShown AreaLayout::LinesIn(const scene::TextRope &text, double offset,
                              double height, std::optional<std::size_t> caret) {
  AreaShown shown;
  std::vector<std::size_t> keep;
  const double bottom = offset + height;
  std::size_t paragraph = ParagraphAt(text, offset);
  auto [start, end] = SpanAt(text, paragraph, offset);
  double top = TopOf(text, start);
  while (top < bottom) {
    const Item &item = Laid(text, start, end);
    keep.push_back(start);
    for (std::size_t i = 0; i < item.layout->lines.size(); ++i) {
      const TextLine &line = item.layout->lines.at(i);
      const double line_top = top + line.top;
      if (line_top + line.height > offset && line_top < bottom) {
        shown.lines.push_back({.top = line_top,
                               .begin = start + line.begin,
                               .end = start + line.end,
                               .layout = item.layout,
                               .index = i,
                               .base = start});
      }
    }
    top += item.height;
    if (end < text.ParagraphEnd(paragraph)) {
      start = end;
      end = SpanOf(text, start).second;
    } else if (paragraph < text.Breaks()) {
      start = text.ParagraphStart(++paragraph);
      end = SpanOf(text, start).second;
    } else {
      break;
    }
  }
  const std::size_t first = keep.empty() ? 0 : keep.front();
  if (caret) {
    const auto [caret_start, caret_end] =
        SpanOf(text, std::min(*caret, text.Size()));
    (void)Laid(text, caret_start, caret_end);
    keep.push_back(caret_start);
  }
  std::ranges::sort(keep);
  shown.shift = Trim(keep, first);
  // The lines are in the coordinates the scroll offset has once it follows the
  // shift.
  for (AreaLine &line : shown.lines) {
    line.top += shown.shift;
  }
  Note(text);
  return shown;
}

double AreaLayout::Edited(const scene::TextRope &after, std::size_t start,
                          std::size_t end, std::size_t inserted,
                          double offset) {
  // The span the edit touches is dropped, and every span after it in its
  // paragraph, as anchors after it may move, and those of paragraphs it joins.
  // The anchors found were of the text before.
  anchors_.clear();
  const std::size_t edit = std::min(start, after.Size());
  std::size_t from = SpanOf(after, edit).first;
  if (from == edit && from > after.ParagraphStart(after.ParagraphOf(edit))) {
    from = SpanOf(after, from - 1).first;
  }
  const std::size_t last = std::min(start + inserted, after.Size());
  const std::size_t new_end = after.ParagraphEnd(after.ParagraphOf(last));
  const std::size_t old_end = new_end + (end - start) - inserted;
  const double top = TopOf(after, from);
  double removed = 0;
  std::vector<std::map<std::size_t, Item>::node_type> moved;
  for (auto item = items_.lower_bound(from); item != items_.end();) {
    if (item->first <= old_end) {
      removed += item->second.correction;
      item = items_.erase(item);
    } else {
      const auto next = std::next(item);
      moved.push_back(items_.extract(item));
      item = next;
    }
  }
  for (auto &node : moved) {
    node.key() = node.key() + inserted - (end - start);
    node.mapped().end = node.mapped().end + inserted - (end - start);
    items_.insert(std::move(node));
  }
  const double change = Estimate(after.Breaks(), after.Size()) -
                        Estimate(breaks_, size_) - removed;
  // What the dropped span was in the text before: its estimate, which is the
  // whole text's less what is before it and after it, and its corrections.
  // `Estimate` leaves out the line the span's last paragraph ends in, which
  // is a line of the span too.
  const double was_bottom =
      top + Estimate(breaks_, size_) - Estimate(after, from) -
      (Estimate(after.Breaks(), after.Size()) - Estimate(after, new_end)) +
      removed + line_height_;
  Note(after);
  // A span that reaches down past the offset moves the text there only by
  // what the edit itself adds, which shows below the offset.
  return top < offset && was_bottom <= offset ? change : 0;
}

}  // namespace solibre::display
