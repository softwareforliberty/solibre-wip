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
#include "scene/text_rope.h"
#include "text_layout.h"
#include "unicode.h"

namespace solibre::display {
namespace {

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

AreaLayout::Item &AreaLayout::Laid(const scene::TextRope &text,
                                   std::size_t paragraph) {
  const std::size_t start = text.ParagraphStart(paragraph);
  const std::size_t end = text.ParagraphEnd(paragraph);
  auto found = items_.find(start);
  if (found != items_.end() && found->second.end != end) {
    items_.erase(found);
    found = items_.end();
  }
  if (found == items_.end()) {
    Item item;
    item.end = end;
    item.layout =
        layouter_->LayParagraph(Copy(text, start, end), font_, width_,
                                BaseDirection::kAuto, TextMode::kArea);
    item.height = item.layout->height;
    const double estimate =
        line_height_ * (1 + static_cast<double>(end - start) / chars_per_line_);
    item.correction = item.height - estimate;
    found = items_.emplace(start, std::move(item)).first;
  }
  found->second.used = ++clock_;
  return found->second;
}

double AreaLayout::Trim(const std::vector<std::size_t> &keep, std::size_t top) {
  std::vector<std::pair<std::uint64_t, std::size_t>> others;
  for (const auto &[start, item] : items_) {
    if (!std::binary_search(keep.begin(), keep.end(), start)) {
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
  double top = TopOf(text, text.ParagraphStart(paragraph));
  for (; paragraph <= text.Breaks() && top < bottom; ++paragraph) {
    const std::size_t start = text.ParagraphStart(paragraph);
    const Item &item = Laid(text, paragraph);
    keep.push_back(start);
    for (std::size_t i = 0; i < item.layout->lines.size(); ++i) {
      const TextLine &line = item.layout->lines.at(i);
      const double line_top = top + line.top;
      if (line_top + line.height > offset && line_top < bottom) {
        shown.lines.push_back({line_top, start + line.begin, start + line.end,
                               item.layout, i, start});
      }
    }
    top += item.height;
  }
  const std::size_t first = keep.empty() ? 0 : keep.front();
  if (caret) {
    const std::size_t at = text.ParagraphOf(std::min(*caret, text.Size()));
    (void)Laid(text, at);
    keep.push_back(text.ParagraphStart(at));
  }
  std::ranges::sort(keep);
  shown.shift = Trim(keep, first);
  Note(text);
  return shown;
}

double AreaLayout::Edited(const scene::TextRope &after, std::size_t start,
                          std::size_t end, std::size_t inserted,
                          double offset) {
  const std::size_t from =
      after.ParagraphStart(after.ParagraphOf(std::min(start, after.Size())));
  const double top = TopOf(after, from);
  double removed = 0;
  std::vector<std::map<std::size_t, Item>::node_type> moved;
  for (auto item = items_.lower_bound(from); item != items_.end();) {
    if (item->first <= end) {
      removed += item->second.correction;
      item = items_.erase(item);
    } else {
      auto next = std::next(item);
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
  Note(after);
  return top < offset ? change : 0;
}

}  // namespace solibre::display
