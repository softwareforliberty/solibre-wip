#include "text_paragraph.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "text_layout.h"
#include "unicode.h"

namespace solibre::display {
namespace {

constexpr char32_t kReplacement = 0xFFFD;
constexpr std::string_view kReplacementText = "\xEF\xBF\xBD";
// The C0 controls end before the first printable byte; U+007F follows ASCII.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDeleteByte = 0x7F;
// UTF-8: a byte below 0x80 is a code point of its own; 0xC0 and over lead a
// sequence of 2 (from 0xC0), 3 (0xE0) or 4 (0xF0) bytes, and 0xF8 and over
// lead none; every later byte is 10xxxxxx and takes 6 bits.
constexpr unsigned char kAsciiEnd = 0x80;
constexpr unsigned char kThreeBytes = 0xE0;
constexpr unsigned char kFourBytes = 0xF0;
constexpr unsigned char kLeadEnd = 0xF8;
constexpr unsigned char kTwoBytes = 0xC0;
constexpr unsigned char kPayloadMask = 0x7F;
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;
constexpr unsigned kBitsPerByte = 6;
constexpr unsigned char kBitsOfAByte = 0x3F;

// A code point and the bytes it takes; a byte that starts no well-formed
// sequence is U+FFFD of one byte.
struct CodePoint {
  char32_t value = kReplacement;
  std::size_t length = 1;
};

// How many bytes the sequence that `lead` starts has; none for a byte that
// starts none.
std::size_t SequenceLength(unsigned char lead) {
  if (lead < kTwoBytes || lead >= kLeadEnd) {
    return 0;
  }
  if (lead >= kFourBytes) {
    return 4;
  }
  return lead >= kThreeBytes ? 3 : 2;
}

CodePoint DecodeAt(std::string_view text, std::size_t at) {
  const auto lead = static_cast<unsigned char>(text[at]);
  if (lead < kAsciiEnd) {
    return {.value = lead, .length = 1};
  }
  const std::size_t length = SequenceLength(lead);
  if (length == 0 || at + length > text.size()) {
    return {};
  }
  char32_t value = lead & (kPayloadMask >> length);
  for (std::size_t i = 1; i < length; ++i) {
    const auto next = static_cast<unsigned char>(text[at + i]);
    if ((next & kContinuationMask) != kContinuation) {
      return {};
    }
    value = (value << kBitsPerByte) | (next & kBitsOfAByte);
  }
  return {.value = value, .length = length};
}

// The ranges of code points no face needs to map: they join, select or mark
// direction, or are controls, so they have no glyph of their own.
struct CodePointRange {
  char32_t first;
  char32_t last;
};
constexpr std::array<CodePointRange, 9> kNeedNoGlyph = {{
    {.first = 0x0000, .last = 0x001F},  // C0 controls
    {.first = 0x007F, .last = 0x009F},  // delete and C1 controls
    {.first = 0x200B,
     .last = 0x200F},  // zero width space, joiners, direction marks
    {.first = 0x202A, .last = 0x202E},    // embeddings and overrides
    {.first = 0x2060, .last = 0x2064},    // word joiner and invisible operators
    {.first = 0x2066, .last = 0x2069},    // isolates
    {.first = 0xFE00, .last = 0xFE0F},    // variation selectors
    {.first = 0xFEFF, .last = 0xFEFF},    // zero width no-break space
    {.first = 0xE0000, .last = 0xE0FFF},  // tags and more variation selectors
}};

bool NeedsNoGlyph(char32_t c) {
  return std::ranges::any_of(kNeedNoGlyph, [c](const CodePointRange &range) {
    return c >= range.first && c <= range.last;
  });
}

}  // namespace

TextParagraph::TextParagraph(const TextContext &context,
                             const ParagraphRange &range)
    : context_(&context), range_(range), tab_stop_(context.tab_stop) {
  const std::string_view content =
      context.text.substr(range.begin, range.content_end - range.begin);
  if (!content.empty()) {
    bidi_ = context.unicode->Bidi(content, context.base);
    base_level_ = bidi_.base_level;
    bidi_.levels.resize(content.size(), base_level_);
  }
  ReadGraphemes(context);
  MakeItems(context);
  SumPositions();
}

void TextParagraph::ReadGraphemes(const TextContext &context) {
  const std::size_t length = range_.content_end - range_.begin;
  for (std::size_t i = 0; i < length; ++i) {
    if (context.graphemes[range_.begin + i] || i == 0) {
      starts_.push_back(i);
    }
  }
  starts_.push_back(length);
  const std::size_t count = Count();
  trimmed_.assign(count + 1, 0);
  for (std::size_t g = 1; g <= count; ++g) {
    const std::size_t width = starts_.at(g) - starts_.at(g - 1);
    const char only = context.text[ByteOf(g - 1)];
    const bool space = width == 1 && (only == ' ' || only == '\t');
    trimmed_.at(g) = space ? trimmed_.at(g - 1) : g;
    const std::size_t after = ByteOf(g);
    if (g == count || context.breaks[after - 1] != LineBreak::kNone) {
      opportunities_.push_back(g);
    }
  }
}

FaceRef TextParagraph::FaceOf(const TextContext &context, std::size_t g) const {
  std::vector<char32_t> needed;
  const std::size_t end = ByteOf(g + 1);
  for (std::size_t at = ByteOf(g); at < end;) {
    const CodePoint point = DecodeAt(context.text, at);
    if (!NeedsNoGlyph(point.value)) {
      needed.push_back(point.value);
    }
    at += point.length;
  }
  return FaceMapping(context, needed);
}

FaceRef TextParagraph::FaceMapping(const TextContext &context,
                                   const std::vector<char32_t> &needed) {
  const FaceRef own{.token = context.font, .fallback = std::nullopt};
  const auto maps_all = [&](const FaceRef &face) {
    return std::ranges::all_of(
        needed, [&](char32_t c) { return context.shaper->Covers(face, c); });
  };
  if (needed.empty() || maps_all(own)) {
    return own;
  }
  for (std::size_t i = 0; i < context.shaper->FallbackCount(); ++i) {
    const FaceRef face{.token = context.font, .fallback = i};
    if (maps_all(face)) {
      return face;
    }
  }
  return own;
}

// What a grapheme is in a text area (R3): a tab, a control drawn as U+FFFD, or
// text. Each control is a grapheme of its own, one byte long.
TextParagraph::Kind TextParagraph::KindOf(const TextContext &context,
                                          std::size_t g) const {
  if (context.mode != TextMode::kArea) {
    return Kind::kText;
  }
  const auto first = static_cast<unsigned char>(context.text[ByteOf(g)]);
  if (first == '\t') {
    return Kind::kTab;
  }
  return first < kFirstPrintable || first == kDeleteByte ? Kind::kReplaced
                                                         : Kind::kText;
}

// Whether the grapheme of `next` joins the last item: both are text of one
// face, script and level. Anything else is an item of its own.
bool TextParagraph::Extends(const Item &next) const {
  if (items_.empty() || next.kind != Kind::kText) {
    return false;
  }
  const Item &last = items_.back();
  return last.kind == Kind::kText && last.face == next.face &&
         last.script == next.script && last.level == next.level;
}

void TextParagraph::MakeItems(const TextContext &context) {
  for (std::size_t g = 0; g < Count(); ++g) {
    const Kind kind = KindOf(context, g);
    const FaceRef face = kind == Kind::kReplaced
                             ? FaceMapping(context, {kReplacement})
                             : FaceOf(context, g);
    const ScriptTag script = context.scripts[ByteOf(g)];
    const std::uint8_t level = bidi_.levels.at(starts_.at(g));
    Item next{.first = g,
              .last = g,
              .kind = kind,
              .face = face,
              .script = script,
              .level = level,
              .shaped = {},
              .bound = {}};
    if (!Extends(next)) {
      items_.push_back(std::move(next));
    }
    items_.back().last = g + 1;
    if (kind == Kind::kTab) {
      tabs_.push_back(g);
    }
  }
  for (Item &item : items_) {
    ShapeItem(item);
  }
}

void TextParagraph::ShapeItem(Item &item) const {
  if (item.kind == Kind::kTab) {
    item.bound.assign(2, 0);
    return;
  }
  const std::size_t begin = ByteOf(item.first);
  // A control is shaped as the replacement, which the grapheme's one byte
  // stands for.
  const std::string_view text =
      item.kind == Kind::kReplaced
          ? std::string_view(kReplacementText)
          : context_->text.substr(begin, ByteOf(item.last) - begin);
  item.shaped = context_->shaper->ShapeRun(
      item.face, text,
      RightToLeftItem(item) ? Direction::kRightToLeft : Direction::kLeftToRight,
      item.script);
  const std::vector<double> widths = ClusterWidths(item);
  item.bound.assign(widths.size() + 1, 0);
  for (std::size_t k = 0; k < widths.size(); ++k) {
    item.bound.at(k + 1) = item.bound.at(k) + widths.at(k);
  }
}

// The advance of each grapheme of the item: its clusters' advances, a cluster
// that covers several graphemes shared between them equally, and one that
// starts inside a grapheme added to it.
std::vector<double> TextParagraph::ClusterWidths(const Item &item) const {
  std::vector<std::pair<std::size_t, double>> clusters;
  clusters.reserve(item.shaped.glyphs.size());
  for (const ShapedGlyph &glyph : item.shaped.glyphs) {
    clusters.emplace_back(glyph.cluster, glyph.advance);
  }
  std::ranges::stable_sort(clusters, {},
                           &std::pair<std::size_t, double>::first);
  std::vector<std::size_t> starts;
  for (std::size_t g = item.first; g < item.last; ++g) {
    starts.push_back(starts_.at(g) - starts_.at(item.first));
  }
  const std::size_t length = starts_.at(item.last) - starts_.at(item.first);
  std::vector<double> widths(starts.size(), 0);
  for (std::size_t i = 0; i < clusters.size();) {
    std::size_t next = i;
    double advance = 0;
    while (next < clusters.size() &&
           clusters.at(next).first == clusters.at(i).first) {
      advance += clusters.at(next).second;
      ++next;
    }
    const std::size_t low = clusters.at(i).first;
    const std::size_t high =
        next < clusters.size() ? clusters.at(next).first : length;
    const auto from = std::ranges::lower_bound(starts, low) - starts.begin();
    const auto to = std::ranges::lower_bound(starts, high) - starts.begin();
    if (to > from) {
      for (auto k = from; k < to; ++k) {
        widths.at(static_cast<std::size_t>(k)) +=
            advance / static_cast<double>(to - from);
      }
    } else {
      widths.at(static_cast<std::size_t>(
          std::max<std::ptrdiff_t>(from - 1, 0))) += advance;
    }
    i = next;
  }
  return widths;
}

void TextParagraph::SumPositions() {
  positions_.assign(Count() + 1, 0);
  double base = 0;
  for (const Item &item : items_) {
    for (std::size_t k = 1; k < item.bound.size(); ++k) {
      positions_.at(item.first + k) = base + item.bound.at(k);
    }
    base += item.bound.back();
  }
}

// The gap a tab makes when it falls `x` from its line's start: to the next
// stop, a whole stop when it falls on one.
double TextParagraph::TabGap(double x) const {
  constexpr double kOnAStop = 1e-6;
  if (tab_stop_ <= 0) {
    return 0;
  }
  const double gap = tab_stop_ - std::fmod(x, tab_stop_);
  return gap < kOnAStop ? gap + tab_stop_ : gap;
}

// Lays out graphemes `[first, last)` as a line that starts at `first`, calls
// `on_gap(tab, gap)` for each tab's gap, and gives the width of them all.
template <typename OnGap>
double TextParagraph::WalkTabs(std::size_t first, std::size_t last,
                               const OnGap &on_gap) const {
  const auto from = std::ranges::lower_bound(tabs_, first);
  const auto to = std::ranges::lower_bound(tabs_, last);
  double x = 0;
  std::size_t at = first;
  for (auto tab = from; tab != to; ++tab) {
    x += Pos(*tab) - Pos(at);
    const double gap = TabGap(x);
    on_gap(*tab, gap);
    x += gap;
    at = *tab + 1;
  }
  return x + Pos(last) - Pos(at);
}

double TextParagraph::Extent(std::size_t first, std::size_t last) const {
  return WalkTabs(first, last, [](std::size_t /*tab*/, double /*gap*/) {});
}

std::vector<double> TextParagraph::TabGaps(std::size_t first,
                                           std::size_t last) const {
  std::vector<double> gaps(last - first, 0);
  WalkTabs(first, last,
           [&](std::size_t tab, double gap) { gaps.at(tab - first) = gap; });
  return gaps;
}

std::size_t TextParagraph::CutAt(std::size_t first, double room) const {
  if (tabs_.empty()) {
    const auto from =
        positions_.begin() + static_cast<std::ptrdiff_t>(first + 1);
    const auto past =
        std::upper_bound(from, positions_.end(), Pos(first) + room);
    const auto cut = static_cast<std::size_t>(past - positions_.begin()) - 1;
    return std::max(cut, first + 1);
  }
  // A tab's gap depends on the line's start, so measure each candidate.
  std::size_t low = first + 1;
  std::size_t high = Count();
  while (low < high) {
    const std::size_t middle = low + (high - low + 1) / 2;
    if (Extent(first, middle) <= room) {
      low = middle;
    } else {
      high = middle - 1;
    }
  }
  return low;
}

std::size_t TextParagraph::GraphemeAt(std::size_t byte) const {
  return static_cast<std::size_t>(std::ranges::lower_bound(starts_, byte) -
                                  starts_.begin());
}

std::vector<VisualRun> TextParagraph::Runs(std::size_t first,
                                           std::size_t last) const {
  const std::size_t begin = starts_.at(first);
  const std::size_t end = starts_.at(last);
  std::vector<VisualRun> runs = context_->unicode->Reorder(bidi_, begin, end);
  if (runs.empty()) {
    runs.push_back({.begin = begin, .end = end, .level = base_level_});
  }
  return runs;
}

std::vector<TextParagraph::Piece> TextParagraph::PiecesOf(
    const VisualRun &run, std::size_t first, std::size_t last) const {
  const std::size_t low = std::max(first, GraphemeAt(run.begin));
  const std::size_t high = std::min(last, GraphemeAt(run.end));
  std::vector<Piece> pieces;
  if (low >= high) {
    return pieces;
  }
  const auto ends_before = [low](const Item &item) { return item.last <= low; };
  for (auto item = std::ranges::partition_point(items_, ends_before);
       item != items_.end() && item->first < high; ++item) {
    pieces.push_back({.item = &*item,
                      .first = std::max(low, item->first),
                      .last = std::min(high, item->last)});
  }
  if (run.level % 2 == 1) {
    std::ranges::reverse(pieces);
  }
  return pieces;
}

std::shared_ptr<const GlyphRun> TextParagraph::Slice(const Piece &piece) const {
  const Item &item = *piece.item;
  const std::size_t low = starts_.at(piece.first) - starts_.at(item.first);
  const std::size_t high = starts_.at(piece.last) - starts_.at(item.first);
  const auto &glyphs = item.shaped.glyphs;
  const auto before = [](std::size_t limit) {
    return [limit](const ShapedGlyph &glyph) { return glyph.cluster < limit; };
  };
  const auto from_or_after = [](std::size_t limit) {
    return [limit](const ShapedGlyph &glyph) { return glyph.cluster >= limit; };
  };
  const bool rtl = RightToLeftItem(item);
  const auto first = glyphs.begin();
  const auto last = glyphs.end();
  const auto begin =
      rtl ? std::partition_point(first, last, from_or_after(high))
          : std::partition_point(first, last, before(low));
  const auto end = rtl ? std::partition_point(first, last, from_or_after(low))
                       : std::partition_point(first, last, before(high));
  auto run = std::make_shared<GlyphRun>();
  run->ascender = context_->metrics.ascender;
  run->descender = context_->metrics.descender;
  double pen = 0;
  for (auto glyph = begin; glyph < end; ++glyph) {
    run->glyphs.push_back({.mask = glyph->mask,
                           .x = pen + glyph->x_offset,
                           .y = glyph->y_offset});
    pen += glyph->advance;
  }
  run->advance = pen;
  return run;
}

std::vector<TextParagraph::Piece> TextParagraph::PiecesIn(
    std::size_t first, std::size_t last) const {
  std::vector<Piece> parts;
  if (first < last) {
    for (const VisualRun &run : Runs(first, last)) {
      for (const Piece &piece : PiecesOf(run, first, last)) {
        parts.push_back(piece);
      }
    }
  }
  return parts;
}

// Records where each grapheme of a piece, `item`'s from `a` to `b`, is on its
// line, which the piece starts at `x` and is `width` wide.
void TextParagraph::PlaceEdges(PlacedLine &line, const Item &item,
                               std::size_t a, std::size_t b, double x,
                               std::size_t first) {
  const double width = item.bound.at(b) - item.bound.at(a);
  const bool reversed = RightToLeftItem(item);
  for (std::size_t k = a; k < b; ++k) {
    const double start = item.bound.at(k) - item.bound.at(a);
    const double stop = item.bound.at(k + 1) - item.bound.at(a);
    GraphemeEdge &edge = line.edges.at(item.first + k - first);
    edge.placed = true;
    edge.right_to_left = reversed;
    edge.left = reversed ? x + width - stop : x + start;
    edge.right = reversed ? x + width - start : x + stop;
  }
}

PlacedLine TextParagraph::Place(std::size_t first, std::size_t last,
                                const EndMark *mark) const {
  PlacedLine line;
  line.edges.assign(last - first, {});
  const std::vector<Piece> parts = PiecesIn(first, last);
  const std::vector<double> gaps = TabGaps(first, last);
  double x = mark != nullptr && RightToLeft() ? mark->advance : 0;
  if (mark != nullptr && RightToLeft()) {
    line.runs.push_back({.x = 0, .run = mark->run});
  }
  for (const Piece &piece : parts) {
    const Item &item = *piece.item;
    if (item.kind == Kind::kTab) {
      const double gap = gaps.at(piece.first - first);
      line.edges.at(piece.first - first) = {
          .left = x,
          .right = x + gap,
          .placed = true,
          .right_to_left = RightToLeftItem(item)};
      x += gap;
      continue;
    }
    const std::size_t a = piece.first - item.first;
    const std::size_t b = piece.last - item.first;
    if (std::shared_ptr<const GlyphRun> run = Slice(piece);
        !run->glyphs.empty()) {
      line.runs.push_back({.x = x, .run = std::move(run)});
    }
    PlaceEdges(line, item, a, b, x, first);
    x += item.bound.at(b) - item.bound.at(a);
  }
  if (mark != nullptr && !RightToLeft()) {
    line.runs.push_back({.x = x, .run = mark->run});
    x += mark->advance;
  }
  line.width = x;
  return line;
}

}  // namespace solibre::display
