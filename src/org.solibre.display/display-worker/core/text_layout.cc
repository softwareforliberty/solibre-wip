#include "text_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "protocol/app.h"
#include "text_paragraph.h"
#include "unicode.h"

namespace solibre::display {
namespace {

using protocol::app::Overflow;
using protocol::app::TextAlign;
using protocol::app::TextWrap;

constexpr char32_t kEllipsis = 0x2026;
constexpr std::string_view kEllipsisText = "\xE2\x80\xA6";
constexpr double kEpsilon = 1e-9;
// The C0 controls end before the first printable byte; U+007F follows ASCII.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDeleteByte = 0x7F;
// R3: a tab stop is this many advances of a space from its line's start.
constexpr double kTabStopSpaces = 4;

// Graphemes `[first, last)` of paragraph `paragraph` make a line; `ends` says
// the line ends its paragraph.
struct LineSpan {
  std::size_t paragraph = 0;
  std::size_t first = 0;
  std::size_t last = 0;
  bool ends_paragraph = false;
};

// Whether the bytes end in the end of a line: a line feed, a vertical tab, a
// form feed, a carriage return, NEL, a line or a paragraph separator.
std::size_t TerminatorLength(std::string_view text) {
  const auto ends_with = [&](std::string_view tail) {
    return text.ends_with(tail);
  };
  if (ends_with("\r\n")) {
    return 2;
  }
  if (ends_with("\xE2\x80\xA8") || ends_with("\xE2\x80\xA9")) {
    return 3;
  }
  if (ends_with("\xC2\x85")) {
    return 2;
  }
  return !text.empty() && std::string_view("\n\v\f\r").contains(text.back())
             ? 1
             : 0;
}

// Splits the text after each mandatory break.
std::vector<ParagraphRange> SplitParagraphs(const TextContext &context) {
  std::vector<ParagraphRange> paragraphs;
  std::size_t begin = 0;
  for (std::size_t i = 0; i < context.breaks.size(); ++i) {
    if (context.breaks[i] == LineBreak::kMandatory) {
      const std::string_view whole = context.text.substr(begin, i + 1 - begin);
      paragraphs.push_back({begin, i + 1 - TerminatorLength(whole), i + 1});
      begin = i + 1;
    }
  }
  if (paragraphs.empty() || begin < context.text.size()) {
    paragraphs.push_back({begin, context.text.size(), context.text.size()});
  }
  return paragraphs;
}

// The text's analyses by byte, each the size the port promises, so a port
// that could not analyse the text gives a neutral one.
void Analyse(TextContext &context) {
  const std::size_t size = context.text.size();
  context.breaks = context.unicode->LineBreaks(context.text);
  context.breaks.resize(size, LineBreak::kNone);
  if (context.mode == TextMode::kArea) {
    // A text area's controls but the tab are graphemes drawn as U+FFFD, which
    // end no line: only the text's own end does.
    for (std::size_t i = 0; i < size; ++i) {
      const auto byte = static_cast<unsigned char>(context.text[i]);
      if (byte != '\t' && (byte < kFirstPrintable || byte == kDeleteByte)) {
        context.breaks[i] = LineBreak::kNone;
      }
    }
  }
  if (size > 0) {
    context.breaks.back() = LineBreak::kMandatory;
  }
  context.graphemes = context.unicode->Graphemes(context.text);
  context.graphemes.resize(size + 1, false);
  context.graphemes.at(0) = true;
  context.graphemes.at(size) = true;
  context.scripts = context.unicode->Scripts(context.text);
  context.scripts.resize(size, 0);
}

// Where a grapheme sits in the layout: its line, and its leading and trailing
// edges from the layout's left.
struct Slot {
  bool placed = false;
  std::size_t line = 0;
  double lead = 0;
  double trail = 0;
};

// The advance of a space in the font's own face, in device pixels.
double SpaceAdvanceOf(TextShaper &shaper, FontId font) {
  const ShapedRun space = shaper.ShapeRun(FaceRef{font, std::nullopt}, " ",
                                          Direction::kLeftToRight, 0);
  double advance = 0;
  for (const ShapedGlyph &glyph : space.glyphs) {
    advance += glyph.advance;
  }
  return advance;
}

// What the layout of one text and width is built from.
class Builder {
 public:
  Builder(TextShaper &shaper, UnicodeText &unicode, const TextSpec &spec,
          double width, TextMode mode = TextMode::kText,
          BaseDirection base = BaseDirection::kAuto)
      : spec_(&spec), width_(width) {
    context_.shaper = &shaper;
    context_.unicode = &unicode;
    context_.font = spec.font;
    context_.metrics = shaper.Metrics(spec.font);
    context_.mode = mode;
    context_.base = base;
    if (mode == TextMode::kArea) {
      context_.tab_stop = kTabStopSpaces * SpaceAdvanceOf(shaper, spec.font);
    }
    context_.text = spec.text;
  }

  std::shared_ptr<const TextLayout> Build();

 private:
  [[nodiscard]] const TextSpec &Spec() const { return *spec_; }
  [[nodiscard]] bool Bounded() const { return std::isfinite(width_); }
  [[nodiscard]] double LineHeight() const {
    return context_.metrics.ascender - context_.metrics.descender;
  }
  [[nodiscard]] bool Truncates() const {
    return Spec().overflow == Overflow::kEllipsis;
  }

  void FillParagraphs();
  [[nodiscard]] std::vector<LineSpan> FillLines(const TextParagraph &paragraph,
                                                std::size_t index) const;
  [[nodiscard]] std::size_t LineEnd(const TextParagraph &paragraph,
                                    std::size_t first) const;
  [[nodiscard]] std::size_t ShownEnd(const LineSpan &span) const;
  [[nodiscard]] std::vector<Slot> PlacedSlots() const;
  [[nodiscard]] double VisibleWidth(const LineSpan &span) const;
  [[nodiscard]] bool NeedsMark(std::size_t line) const;
  [[nodiscard]] std::size_t MarkedEnd(const LineSpan &span,
                                      const EndMark &mark) const;
  [[nodiscard]] const EndMark &Mark();
  [[nodiscard]] double AlignedX(const TextParagraph &paragraph, double width,
                                double box) const;
  void PlaceLines();
  void MakeStops();
  [[nodiscard]] CaretStop LineStartStop(std::size_t line,
                                        const std::vector<Slot> &slots) const;

  const TextSpec *spec_;
  double width_;
  TextContext context_;
  std::vector<std::size_t> grapheme_starts_;
  std::vector<std::unique_ptr<TextParagraph>> paragraphs_;
  std::vector<std::size_t> first_grapheme_;
  std::vector<LineSpan> spans_;
  bool more_ = false;
  std::optional<EndMark> mark_;
  TextLayout layout_;
  std::vector<PlacedLine> placed_;
};

std::shared_ptr<const TextLayout> Builder::Build() {
  Analyse(context_);
  for (std::size_t i = 0; i < context_.graphemes.size(); ++i) {
    if (context_.graphemes[i]) {
      grapheme_starts_.push_back(i);
    }
  }
  layout_.words = context_.unicode->Words(context_.text);
  FillParagraphs();
  PlaceLines();
  MakeStops();
  return std::make_shared<const TextLayout>(std::move(layout_));
}

// The paragraphs one after another, as many lines of each as the text shows;
// it stops at the line past `max_lines`, which says more text follows.
void Builder::FillParagraphs() {
  const std::vector<ParagraphRange> ranges = SplitParagraphs(context_);
  for (const ParagraphRange &range : ranges) {
    paragraphs_.push_back(std::make_unique<TextParagraph>(context_, range));
    first_grapheme_.push_back(static_cast<std::size_t>(
        std::lower_bound(grapheme_starts_.begin(), grapheme_starts_.end(),
                         range.begin) -
        grapheme_starts_.begin()));
    const std::size_t index = paragraphs_.size() - 1;
    for (const LineSpan &span : FillLines(*paragraphs_.back(), index)) {
      if (Spec().max_lines > 0 &&
          spans_.size() == static_cast<std::size_t>(Spec().max_lines)) {
        more_ = true;
        return;
      }
      spans_.push_back(span);
    }
  }
}

std::vector<LineSpan> Builder::FillLines(const TextParagraph &paragraph,
                                         std::size_t index) const {
  const std::size_t count = paragraph.Count();
  if (count == 0 || Spec().wrap == TextWrap::kNone || !Bounded()) {
    return {{index, 0, count, true}};
  }
  std::vector<LineSpan> spans;
  for (std::size_t first = 0; first < count;) {
    const std::size_t last = LineEnd(paragraph, first);
    spans.push_back({index, first, last, last == count});
    first = last;
  }
  return spans;
}

// Where the line that starts at `first` ends: at the furthest opportunity at
// which what shows (its trailing spaces hanging) fits, else between graphemes.
std::size_t Builder::LineEnd(const TextParagraph &paragraph,
                             std::size_t first) const {
  const double room = width_ + kEpsilon;
  const std::vector<std::size_t> &opportunities = paragraph.Opportunities();
  auto next =
      std::upper_bound(opportunities.begin(), opportunities.end(), first);
  std::size_t best = 0;
  for (; next != opportunities.end(); ++next) {
    if (paragraph.Extent(first, paragraph.TrimmedEnd(*next)) > room) {
      break;
    }
    best = *next;
  }
  return best > first ? best : paragraph.CutAt(first, room);
}

// Where what a line shows ends: its end less the spaces and tabs before it,
// unless the line ends its paragraph; never before the line's start, which a
// line of spaces alone would give.
std::size_t Builder::ShownEnd(const LineSpan &span) const {
  const TextParagraph &paragraph = *paragraphs_.at(span.paragraph);
  return span.ends_paragraph
             ? span.last
             : std::max(span.first, paragraph.TrimmedEnd(span.last));
}

double Builder::VisibleWidth(const LineSpan &span) const {
  const TextParagraph &paragraph = *paragraphs_.at(span.paragraph);
  return paragraph.Extent(span.first, ShownEnd(span));
}

// Whether the line ends with the ellipsis: the last line shown of a text that
// goes on, or a line that is wider than the box when wrap is none.
bool Builder::NeedsMark(std::size_t line) const {
  if (!Truncates()) {
    return false;
  }
  if (more_ && line + 1 == spans_.size()) {
    return true;
  }
  return Spec().wrap == TextWrap::kNone && Bounded() &&
         VisibleWidth(spans_.at(line)) > width_ + kEpsilon;
}

// The end of what a line shows once the ellipsis is on it: the last grapheme
// that leaves room for it, or all that shows when that is less.
std::size_t Builder::MarkedEnd(const LineSpan &span,
                               const EndMark &mark) const {
  const TextParagraph &paragraph = *paragraphs_.at(span.paragraph);
  const std::size_t shown = ShownEnd(span);
  if (!Bounded()) {
    return shown;
  }
  const double room = width_ - mark.advance + kEpsilon;
  std::size_t end = span.first;
  while (end < shown && paragraph.Extent(span.first, end + 1) <= room) {
    ++end;
  }
  return end;
}

// The ellipsis, shaped once in the first face that maps it.
const EndMark &Builder::Mark() {
  if (!mark_) {
    TextShaper &shaper = *context_.shaper;
    FaceRef face{context_.font, std::nullopt};
    for (std::size_t i = 0;
         i < shaper.FallbackCount() && !shaper.Covers(face, kEllipsis); ++i) {
      face = {context_.font, i};
    }
    if (!shaper.Covers(face, kEllipsis)) {
      face = {context_.font, std::nullopt};
    }
    const ShapedRun shaped =
        shaper.ShapeRun(face, kEllipsisText, Direction::kLeftToRight, 0);
    auto run = std::make_shared<GlyphRun>();
    run->ascender = context_.metrics.ascender;
    run->descender = context_.metrics.descender;
    double pen = 0;
    for (const ShapedGlyph &glyph : shaped.glyphs) {
      run->glyphs.push_back({glyph.mask, pen + glyph.x_offset, glyph.y_offset});
      pen += glyph.advance;
    }
    run->advance = pen;
    mark_ = EndMark{run, pen};
  }
  return *mark_;
}

// Where a line of `width` starts in a box of `box`: its paragraph's start or
// end edge, or the middle; a line wider than the box starts at the start edge.
double Builder::AlignedX(const TextParagraph &paragraph, double width,
                         double box) const {
  const double free = box - width;
  if (free <= 0) {
    return paragraph.RightToLeft() ? free : 0;
  }
  switch (Spec().align) {
    case TextAlign::kCentre:
      return free / 2;
    case TextAlign::kEnd:
      return paragraph.RightToLeft() ? 0 : free;
    case TextAlign::kStart:
      break;
  }
  return paragraph.RightToLeft() ? free : 0;
}

void Builder::PlaceLines() {
  for (std::size_t i = 0; i < spans_.size(); ++i) {
    const LineSpan &span = spans_.at(i);
    const TextParagraph &paragraph = *paragraphs_.at(span.paragraph);
    const EndMark *mark = nullptr;
    std::size_t shown = ShownEnd(span);
    if (NeedsMark(i)) {
      mark = &Mark();
      shown = MarkedEnd(span, *mark);
    }
    placed_.push_back(paragraph.Place(span.first, shown, mark));
    TextLine line;
    line.begin = paragraph.ByteOf(span.first);
    line.end =
        span.ends_paragraph ? paragraph.End() : paragraph.ByteOf(span.last);
    line.top = static_cast<double>(i) * LineHeight();
    line.height = LineHeight();
    line.ascender = context_.metrics.ascender;
    line.width = placed_.back().width;
    layout_.width = std::max(layout_.width, line.width);
    layout_.lines.push_back(std::move(line));
  }
  layout_.height = static_cast<double>(spans_.size()) * LineHeight();
  const double box = Bounded() ? width_ : layout_.width;
  for (std::size_t i = 0; i < spans_.size(); ++i) {
    TextLine &line = layout_.lines.at(i);
    line.x = AlignedX(*paragraphs_.at(spans_.at(i).paragraph), line.width, box);
    line.runs = std::move(placed_.at(i).runs);
  }
}

// One stop for each grapheme boundary: the start of a line, where its first
// grapheme's leading edge is; else the trailing edge of the grapheme before it;
// else, after a grapheme the layout leaves out (a hanging space, a line's
// end, text cut off), where the stop before it was.
// Where each grapheme was placed, over all the lines.
std::vector<Slot> Builder::PlacedSlots() const {
  std::vector<Slot> slots(grapheme_starts_.size() - 1);
  for (std::size_t i = 0; i < spans_.size(); ++i) {
    const std::size_t first =
        first_grapheme_.at(spans_.at(i).paragraph) + spans_.at(i).first;
    const double x = layout_.lines.at(i).x;
    for (std::size_t k = 0; k < placed_.at(i).edges.size(); ++k) {
      const GraphemeEdge &edge = placed_.at(i).edges.at(k);
      if (edge.placed) {
        const double leading = edge.right_to_left ? edge.right : edge.left;
        const double trailing = edge.right_to_left ? edge.left : edge.right;
        slots.at(first + k) = {true, i, x + leading, x + trailing};
      }
    }
  }
  return slots;
}

void Builder::MakeStops() {
  const std::vector<Slot> slots = PlacedSlots();
  std::size_t next_line = 0;
  CaretStop stop;
  for (std::size_t g = 0; g < grapheme_starts_.size(); ++g) {
    const std::size_t byte = grapheme_starts_.at(g);
    const std::size_t before = next_line;
    while (next_line < spans_.size() &&
           layout_.lines.at(next_line).begin <= byte) {
      ++next_line;
    }
    if (next_line > before) {
      stop = LineStartStop(next_line - 1, slots);
    } else if (g > 0 && slots.at(g - 1).placed) {
      stop = {byte, slots.at(g - 1).line, slots.at(g - 1).trail};
    }
    stop.byte = byte;
    layout_.stops.push_back(stop);
  }
}

// The stop at the start of line `line`: its first grapheme's leading edge, or
// the line's own left when it shows none.
CaretStop Builder::LineStartStop(std::size_t line,
                                 const std::vector<Slot> &slots) const {
  const LineSpan &span = spans_.at(line);
  const std::size_t first = first_grapheme_.at(span.paragraph) + span.first;
  const bool shown = span.first < span.last && slots.at(first).placed;
  return {layout_.lines.at(line).begin, line,
          shown ? slots.at(first).lead : layout_.lines.at(line).x};
}

}  // namespace

double TextLayout::CaretX(std::size_t byte) const {
  const auto after = std::upper_bound(
      stops.begin(), stops.end(), byte,
      [](std::size_t at, const CaretStop &stop) { return at < stop.byte; });
  return after == stops.begin() ? 0 : std::prev(after)->x;
}

std::size_t TextLayout::HitTest(double x) const {
  std::size_t best = 0;
  double nearest = std::numeric_limits<double>::infinity();
  for (const CaretStop &stop : stops) {
    if (stop.line != 0) {
      break;
    }
    const double distance = std::abs(stop.x - x);
    if (distance < nearest) {
      nearest = distance;
      best = stop.byte;
    }
  }
  return best;
}

TextLayouter::TextLayouter(TextShaper &shaper, UnicodeText &unicode,
                           double scale, std::size_t capacity)
    : shaper_(&shaper),
      unicode_(&unicode),
      scale_(scale),
      capacity_(std::max<std::size_t>(capacity, 1)) {}

std::shared_ptr<const TextLayout> TextLayouter::Lay(const TextSpec &spec,
                                                    double width) {
  // A width that is no number is unbounded, and none is less than 0.
  const double bounded = std::isnan(width)
                             ? std::numeric_limits<double>::infinity()
                             : std::max(width, 0.0);
  const Key key{spec, bounded};
  if (const auto found = index_.find(key); found != index_.end()) {
    recent_.splice(recent_.begin(), recent_, found->second);
    return recent_.front().second;
  }
  recent_.emplace_front(key,
                        Builder(*shaper_, *unicode_, spec, bounded).Build());
  index_.emplace(key, recent_.begin());
  if (recent_.size() > capacity_) {
    index_.erase(recent_.back().first);
    recent_.pop_back();
  }
  return recent_.front().second;
}

std::shared_ptr<const TextLayout> TextLayouter::LayParagraph(
    std::string_view text, FontId font, double width, BaseDirection base,
    TextMode mode) {
  TextSpec spec;
  spec.text = std::string(text);
  spec.font = font;
  spec.wrap = TextWrap::kWords;
  const double bounded = std::isnan(width)
                             ? std::numeric_limits<double>::infinity()
                             : std::max(width, 0.0);
  return Builder(*shaper_, *unicode_, spec, bounded, mode, base).Build();
}

double TextLayouter::LineHeight(FontId font) {
  const FontMetrics metrics = shaper_->Metrics(font);
  return metrics.ascender - metrics.descender;
}

double TextLayouter::SpaceAdvance(FontId font) {
  return SpaceAdvanceOf(*shaper_, font);
}

TextExtent TextLayouter::MaxContent(const TextSpec &spec) {
  TextSpec unwrapped = spec;
  unwrapped.wrap = TextWrap::kNone;
  const auto layout = Lay(unwrapped, std::numeric_limits<double>::infinity());
  return {layout->width, layout->height};
}

}  // namespace solibre::display
