#include "area_layout_lines.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <utility>

#include "area_layout.h"
#include "area_lines.h"
#include "drawing/geometry.h"
#include "scene/text_rope.h"
#include "text_layout.h"
#include "unicode.h"

namespace solibre::display {
namespace {

using LaidSpan = AreaLayout::LaidSpan;

// The most spans a word move or deletion passes over before it stops, at the
// edge of the last one passed: the cost of a key never grows with a run of
// blank lines, as R45 says.
constexpr std::size_t kMostSpansPassed = 256;

// The stop of the last boundary at or before `rel` in the layout's text.
const CaretStop &StopAt(const TextLayout &layout, std::size_t rel) {
  const auto after = std::upper_bound(
      layout.stops.begin(), layout.stops.end(), rel,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return after == layout.stops.begin() ? layout.stops.front()
                                       : *std::prev(after);
}

// The stops on `line`, as indexes `[first, last)`; the lines' stops follow
// each other in byte order.
std::pair<std::size_t, std::size_t> StopsOf(const TextLayout &layout,
                                            std::size_t line) {
  const auto first = std::partition_point(
      layout.stops.begin(), layout.stops.end(),
      [line](const CaretStop &stop) { return stop.line < line; });
  const auto last = std::partition_point(
      first, layout.stops.end(),
      [line](const CaretStop &stop) { return stop.line <= line; });
  return {static_cast<std::size_t>(first - layout.stops.begin()),
          static_cast<std::size_t>(last - layout.stops.begin())};
}

// The line of the layout that holds `y` from its top; the first or last for
// a `y` beyond them.
std::size_t LineAt(const TextLayout &layout, double y) {
  const auto after =
      std::partition_point(layout.lines.begin(), layout.lines.end(),
                           [y](const TextLine &line) { return line.top <= y; });
  return after == layout.lines.begin()
             ? 0
             : static_cast<std::size_t>(after - layout.lines.begin()) - 1;
}

// The byte of the boundary on `line` whose stop is nearest `x`, the first of
// two equally near.
std::size_t NearestOn(const TextLayout &layout, std::size_t line, double x) {
  const auto [first, last] = StopsOf(layout, line);
  std::size_t best = layout.stops.at(first).byte;
  double nearest = std::abs(layout.stops.at(first).x - x);
  for (std::size_t i = first + 1; i < last; ++i) {
    const double distance = std::abs(layout.stops.at(i).x - x);
    if (distance < nearest) {
      nearest = distance;
      best = layout.stops.at(i).byte;
    }
  }
  return best;
}

// The largest boundary of the layout before `rel`, or 0.
std::size_t BoundaryBefore(const TextLayout &layout, std::size_t rel) {
  const auto at = std::lower_bound(
      layout.stops.begin(), layout.stops.end(), rel,
      [](const CaretStop &stop, std::size_t byte) { return stop.byte < byte; });
  return at == layout.stops.begin() ? 0 : std::prev(at)->byte;
}

}  // namespace

std::size_t AreaLayoutLines::BoundaryAt(const PointF &at) {
  const LaidSpan span = layout_->LaidSpanAt(*text_, at.y);
  const std::size_t line = LineAt(*span.layout, at.y - span.top);
  return span.start + NearestOn(*span.layout, line, at.x);
}

std::size_t AreaLayoutLines::GraphemeAt(const PointF &at) {
  const LaidSpan span = layout_->LaidSpanAt(*text_, at.y);
  const TextLayout &layout = *span.layout;
  const std::size_t line = LineAt(layout, at.y - span.top);
  const auto [first, last] = StopsOf(layout, line);
  for (std::size_t i = first; i + 1 < last; ++i) {
    const CaretStop &from = layout.stops.at(i);
    const CaretStop &to = layout.stops.at(i + 1);
    if (at.x >= std::min(from.x, to.x) && at.x < std::max(from.x, to.x)) {
      return span.start + from.byte;
    }
  }
  const std::size_t nearest = span.start + NearestOn(layout, line, at.x);
  const bool paragraph_end =
      nearest == text_->ParagraphEnd(text_->ParagraphOf(nearest));
  const bool paragraph_start =
      nearest == text_->ParagraphStart(text_->ParagraphOf(nearest));
  return paragraph_end && !paragraph_start ? Before(nearest) : nearest;
}

LinePlace AreaLayoutLines::PlaceOf(std::size_t byte) {
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const TextLayout &layout = *span.layout;
  const CaretStop &stop =
      StopAt(layout, std::min(byte, text_->Size()) - span.start);
  const TextLine &line = layout.lines.at(stop.line);
  const auto [first, last] = StopsOf(layout, stop.line);
  return {stop.x, span.top + line.top, line.height,
          span.start + layout.stops.at(first).byte,
          span.start + layout.stops.at(last - 1).byte};
}

std::optional<std::size_t> AreaLayoutLines::Above(std::size_t byte, double x) {
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const std::size_t line =
      StopAt(*span.layout, std::min(byte, text_->Size()) - span.start).line;
  if (line > 0) {
    return span.start + NearestOn(*span.layout, line - 1, x);
  }
  if (span.start == 0) {
    return std::nullopt;
  }
  const LaidSpan before = layout_->LaidSpanOf(*text_, span.start - 1);
  return before.start +
         NearestOn(*before.layout, before.layout->lines.size() - 1, x);
}

std::optional<std::size_t> AreaLayoutLines::Below(std::size_t byte, double x) {
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const std::size_t line =
      StopAt(*span.layout, std::min(byte, text_->Size()) - span.start).line;
  if (line + 1 < span.layout->lines.size()) {
    return span.start + NearestOn(*span.layout, line + 1, x);
  }
  if (span.end >= text_->Size()) {
    return std::nullopt;
  }
  // A paragraph's line break lies between it and the next.
  const bool paragraph_end =
      span.end == text_->ParagraphEnd(text_->ParagraphOf(span.end));
  const LaidSpan after =
      layout_->LaidSpanOf(*text_, paragraph_end ? span.end + 1 : span.end);
  return after.start + NearestOn(*after.layout, 0, x);
}

std::size_t AreaLayoutLines::Before(std::size_t byte) {
  if (byte == 0) {
    return 0;
  }
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const std::size_t rel = std::min(byte, text_->Size()) - span.start;
  if (rel > 0) {
    return span.start + BoundaryBefore(*span.layout, rel);
  }
  if (span.start == text_->ParagraphStart(text_->ParagraphOf(span.start))) {
    return span.start - 1;
  }
  const LaidSpan before = layout_->LaidSpanOf(*text_, span.start - 1);
  return before.start +
         BoundaryBefore(*before.layout, before.end - before.start);
}

std::size_t AreaLayoutLines::After(std::size_t byte) {
  if (byte >= text_->Size()) {
    return text_->Size();
  }
  if (byte == text_->ParagraphEnd(text_->ParagraphOf(byte))) {
    return byte + 1;
  }
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const std::size_t rel = byte - span.start;
  const auto next = std::upper_bound(
      span.layout->stops.begin(), span.layout->stops.end(), rel,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return next == span.layout->stops.end() ? span.end : span.start + next->byte;
}

std::size_t AreaLayoutLines::WordBefore(std::size_t byte) {
  std::size_t limit = std::min(byte, text_->Size());
  for (std::size_t spans = 0; limit > 0 && spans < kMostSpansPassed; ++spans) {
    const LaidSpan span = layout_->LaidSpanOf(*text_, limit - 1);
    const std::size_t rel = limit - span.start;
    for (const Segment &word : std::views::reverse(span.layout->words)) {
      if (word.word && word.begin < rel) {
        return span.start + word.begin;
      }
    }
    limit = span.start;
  }
  return limit;
}

std::size_t AreaLayoutLines::WordAfter(std::size_t byte) {
  std::size_t from = std::min(byte, text_->Size());
  for (std::size_t spans = 0; from < text_->Size() && spans < kMostSpansPassed;
       ++spans) {
    const LaidSpan span = layout_->LaidSpanOf(*text_, from);
    const std::size_t rel = from - span.start;
    for (const Segment &word : span.layout->words) {
      if (word.word && word.end > rel) {
        return span.start + word.end;
      }
    }
    from = std::max(span.end, from + 1);
  }
  return std::min(from, text_->Size());
}

std::pair<std::size_t, std::size_t> AreaLayoutLines::SegmentAt(
    std::size_t byte) {
  const LaidSpan span = layout_->LaidSpanOf(*text_, byte);
  const std::size_t rel = std::min(byte, text_->Size()) - span.start;
  for (const Segment &segment : span.layout->words) {
    if (rel >= segment.begin && rel < segment.end) {
      return {span.start + segment.begin, span.start + segment.end};
    }
  }
  return {byte, byte};
}

std::pair<std::size_t, std::size_t> AreaLayoutLines::ParagraphAround(
    std::size_t byte) {
  const std::size_t paragraph =
      text_->ParagraphOf(std::min(byte, text_->Size()));
  return {text_->ParagraphStart(paragraph),
          std::min(text_->ParagraphEnd(paragraph) + 1, text_->Size())};
}

}  // namespace solibre::display
