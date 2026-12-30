// A libFuzzer harness over the text layouter (toolkit-demo Q2), with the real
// libunibreak and SheenBidi: the first three bytes choose a width, the wrap,
// alignment, overflow and `max-lines`, and the rest, up to 4,096 bytes of
// valid UTF-8, is the text. Whatever it is, `Lay` gives lines that tile the
// text, finite sizes and positions, one caret stop for each grapheme boundary
// in order, a hit test inside the text, and the same layout again from the
// cache.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "drawing/glyphs.h"
#include "protocol/app.h"
#include "scene/text_layout.h"
#include "text/unicode.h"

namespace {

using solibre::display::Direction;
using solibre::display::FaceRef;
using solibre::display::FontMetrics;
using solibre::display::GlyphMask;
using solibre::display::Script;
using solibre::display::ShapedRun;
using solibre::display::TextLayout;
using solibre::display::TextLayouter;
using solibre::display::TextShaper;
using solibre::display::TextSpec;
using solibre::display::protocol::app::Overflow;
using solibre::display::protocol::app::TextAlign;
using solibre::display::protocol::app::TextWrap;

constexpr std::size_t kMaxText = 4096;
constexpr std::size_t kHeaderBytes = 3;
// The harness's own font: a line of 12 above the baseline and 4 below.
constexpr double kAscender = 12;
constexpr double kDescender = -4;
constexpr double kLineHeight = kAscender - kDescender;
// Width: a byte of at least this is unbounded, otherwise twice the byte.
constexpr std::uint8_t kUnboundedWidth = 250;
constexpr double kWidthStep = 2;
// What the flags byte says: the wrap, the alignment (a value of three), and the
// overflow.
constexpr std::uint8_t kWrapBit = 1;
constexpr unsigned kAlignShift = 1;
constexpr unsigned kAligns = 3;
constexpr std::uint8_t kOverflowBit = 8;
constexpr std::uint8_t kMostMaxLines = 5;
// A hit test far past the text's end.
constexpr double kFarRight = 1e9;
constexpr std::size_t kCacheEntries = 8;
// The shaper's two fallbacks map the code space in bands, and its advances
// run from 4 to 16.
constexpr char32_t kOwnEnd = 0x800;
constexpr char32_t kFirstFallbackEnd = 0x10000;
constexpr double kLeastAdvance = 4;
constexpr char32_t kAdvanceSpread = 13;
// The extra advance of the ligature of "fi".
constexpr double kLigatureExtra = 5;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

// UTF-8: the first byte of a sequence says how long it is, and the rest are
// 10xxxxxx with six bits each.
constexpr unsigned char kAsciiEnd = 0x80;
constexpr unsigned char kLeastLead = 0xC2;
constexpr unsigned char kMostLead = 0xF4;
constexpr unsigned char kThreeBytes = 0xE0;
constexpr unsigned char kFourBytes = 0xF0;
constexpr unsigned char kPayloadMask = 0x7F;
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;
constexpr unsigned kBitsPerByte = 6;
constexpr unsigned char kBitsOfAByte = 0x3F;
constexpr char32_t kLeastThreeByte = 0x800;
constexpr char32_t kLeastFourByte = 0x10000;
constexpr char32_t kFirstSurrogate = 0xD800;
constexpr char32_t kLastSurrogate = 0xDFFF;
constexpr char32_t kLastCodePoint = 0x10FFFF;

// The code point at `at` of well-formed UTF-8, and its length.
struct Decoded {
  char32_t value = 0;
  std::size_t length = 1;
};

std::size_t SequenceLength(unsigned char lead) {
  if (lead >= kFourBytes) {
    return 4;
  }
  return lead >= kThreeBytes ? 3 : 2;
}

bool IsShortest(const Decoded &point) {
  return (point.length != 3 || point.value >= kLeastThreeByte) &&
         (point.length != 4 || point.value >= kLeastFourByte);
}

std::optional<Decoded> Decode(std::string_view text, std::size_t at) {
  const auto lead = static_cast<unsigned char>(text[at]);
  if (lead < kAsciiEnd) {
    return Decoded{.value = lead, .length = 1};
  }
  const std::size_t length = SequenceLength(lead);
  if (lead < kLeastLead || lead > kMostLead || at + length > text.size()) {
    return std::nullopt;
  }
  Decoded point{.value = static_cast<char32_t>(lead & (kPayloadMask >> length)),
                .length = length};
  for (std::size_t i = 1; i < length; ++i) {
    const auto next = static_cast<unsigned char>(text[at + i]);
    if ((next & kContinuationMask) != kContinuation) {
      return std::nullopt;
    }
    point.value = (point.value << kBitsPerByte) | (next & kBitsOfAByte);
  }
  const bool surrogate =
      point.value >= kFirstSurrogate && point.value <= kLastSurrogate;
  if (!IsShortest(point) || surrogate || point.value > kLastCodePoint) {
    return std::nullopt;
  }
  return point;
}

bool IsUtf8(std::string_view text) {
  for (std::size_t at = 0; at < text.size();) {
    const auto point = Decode(text, at);
    if (!point) {
      return false;
    }
    at += point->length;
  }
  return true;
}

// A shaper with two fallbacks that between them map different parts of the
// code space, glyphs of widths that depend on the code point, and a ligature
// of "fi" that spans two graphemes.
class FuzzShaper final : public TextShaper {
 public:
  solibre::display::GlyphRun Shape(solibre::display::FontId /*font*/,
                                   std::string_view /*text*/) override {
    return {};
  }
  [[nodiscard]] std::size_t FallbackCount() const override { return 2; }
  bool Covers(FaceRef face, char32_t code_point) override {
    if (!face.fallback) {
      return code_point < kOwnEnd;
    }
    return *face.fallback != 0 || code_point < kFirstFallbackEnd;
  }
  FontMetrics Metrics(solibre::display::FontId /*font*/) override {
    return {.ascender = kAscender, .descender = kDescender};
  }
  ShapedRun ShapeRun(FaceRef /*face*/, std::string_view text,
                     Direction direction, Script /*script*/) override {
    ShapedRun run;
    for (std::size_t at = 0; at < text.size();) {
      const Decoded point = Decode(text, at).value_or(Decoded{});
      double advance =
          kLeastAdvance + static_cast<double>(point.value % kAdvanceSpread);
      std::size_t length = point.length;
      if (point.value == U'f' && at + 1 < text.size() && text[at + 1] == 'i') {
        advance += kLigatureExtra;
        length += 1;
      }
      run.glyphs.push_back({.mask = std::make_shared<GlyphMask>(),
                            .x_offset = 0,
                            .y_offset = 0,
                            .advance = advance,
                            .cluster = at});
      run.advance += advance;
      at += length;
    }
    if (direction == Direction::kRightToLeft) {
      std::ranges::reverse(run.glyphs);
    }
    return run;
  }
};

void CheckLine(const solibre::display::TextLine &line, double top) {
  Require(std::isfinite(line.width) && line.width >= 0);
  Require(std::isfinite(line.x));
  Require(line.top == top);
  Require(line.height == kLineHeight);
  for (const auto &run : line.runs) {
    Require(std::isfinite(run.x));
    Require(run.run != nullptr && std::isfinite(run.run->advance));
    for (const auto &glyph : run.run->glyphs) {
      Require(std::isfinite(glyph.x) && std::isfinite(glyph.y));
    }
  }
}

void CheckLines(const TextLayout &layout, const TextSpec &spec) {
  const std::size_t size = spec.text.size();
  Require(!layout.lines.empty());
  Require(layout.lines.front().begin == 0);
  Require(layout.lines.size() <= size + 1);
  if (spec.max_lines > 0) {
    Require(layout.lines.size() <= static_cast<std::size_t>(spec.max_lines));
  }
  for (std::size_t i = 0; i < layout.lines.size(); ++i) {
    CheckLine(layout.lines.at(i), static_cast<double>(i) * kLineHeight);
    if (i + 1 < layout.lines.size()) {
      Require(layout.lines.at(i).end == layout.lines.at(i + 1).begin);
    }
  }
  Require(layout.lines.back().end <= size);
  if (spec.max_lines == 0) {
    Require(layout.lines.back().end == size);
  }
  Require(layout.height ==
          static_cast<double>(layout.lines.size()) * kLineHeight);
}

void CheckStops(const TextLayout &layout, std::size_t size) {
  Require(!layout.stops.empty() && layout.stops.front().byte == 0);
  Require(layout.stops.back().byte == size);
  for (std::size_t i = 0; i < layout.stops.size(); ++i) {
    const auto &stop = layout.stops.at(i);
    Require(stop.line < layout.lines.size() && std::isfinite(stop.x));
    Require(i == 0 || stop.byte > layout.stops.at(i - 1).byte);
  }
  Require(layout.HitTest(0) <= size);
  Require(layout.HitTest(kFarRight) <= size);
  Require(std::isfinite(layout.CaretX(size / 2)));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  if (size < kHeaderBytes || size > kHeaderBytes + kMaxText) {
    return 0;
  }
  const std::span<const std::uint8_t> input(data, size);
  const std::span<const std::uint8_t> bytes = input.subspan(kHeaderBytes);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view text(reinterpret_cast<const char *>(bytes.data()),
                              bytes.size());
  if (!IsUtf8(text)) {
    return 0;
  }
  static solibre::display::Unicode unicode;
  static FuzzShaper shaper;
  static TextLayouter layouter(shaper, unicode, 1, kCacheEntries);
  const std::uint8_t flags = input[1];
  TextSpec spec;
  spec.text = std::string(text);
  spec.wrap = (flags & kWrapBit) != 0 ? TextWrap::kWords : TextWrap::kNone;
  spec.align = static_cast<TextAlign>((flags >> kAlignShift) % kAligns);
  spec.overflow =
      (flags & kOverflowBit) != 0 ? Overflow::kEllipsis : Overflow::kClip;
  spec.max_lines = input[2] % kMostMaxLines;
  const double width = input[0] >= kUnboundedWidth
                           ? std::numeric_limits<double>::infinity()
                           : input[0] * kWidthStep;
  const auto layout = layouter.Lay(spec, width);
  CheckLines(*layout, spec);
  CheckStops(*layout, spec.text.size());
  Require(layouter.Lay(spec, width) == layout);
  const auto extent = layouter.MaxContent(spec);
  Require(std::isfinite(extent.width) && extent.height >= kLineHeight);
  return 0;
}
