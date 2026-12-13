// Text laid out as lines of shaped runs (toolkit-demo R13, R16 to R19):
// paragraphs ordered by UAX #9, lines filled at UAX #14's opportunities and,
// for a run wider than its line, cut between graphemes, each grapheme in the
// first face that maps it. Each run is shaped once and kept in clusters, and
// everything after that (filling, the cut between graphemes, each boundary's
// caret x and the hit test) reads the sums of the clusters' advances. Over the
// shaper and `UnicodeText` ports. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_LAYOUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_LAYOUT_H_

#include <compare>
#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "protocol/app.h"
#include "unicode.h"

namespace solibre::display {

/// What a text's layout depends on besides its width.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value and the key of the cache.
struct TextSpec {
  std::string text;
  FontId font = 0;
  protocol::app::TextAlign align = protocol::app::TextAlign::kStart;
  protocol::app::TextWrap wrap = protocol::app::TextWrap::kNone;
  /// 0 shows every line.
  int max_lines = 0;
  protocol::app::Overflow overflow = protocol::app::Overflow::kClip;

  friend auto operator<=>(const TextSpec &, const TextSpec &) = default;
};

/// How a text is read: as `text` nodes are (toolkit-demo R13), or as a text
/// area's paragraph (text-editor R2, R3).
enum class TextMode : std::uint8_t { kText, kArea };

/// Whether a byte is a control a text area draws as U+FFFD (R3): a C0 control
/// but the tab, or U+007F.
[[nodiscard]] constexpr bool IsAreaControlByte(unsigned char byte) {
  constexpr unsigned char kFirstPrintableByte = 0x20;
  constexpr unsigned char kDeleteControl = 0x7F;
  return byte != '\t' && (byte < kFirstPrintableByte || byte == kDeleteControl);
}

/// A shaped run placed on a line, `x` device pixels from the line's left.
struct PlacedRun {
  double x = 0;
  std::shared_ptr<const GlyphRun> run;
};

/// One line, in device pixels. The lines tile the text: a line holds the bytes
/// `[begin, end)`, its hanging spaces and its paragraph's end included.
struct TextLine {
  std::size_t begin = 0;
  std::size_t end = 0;
  double top = 0;
  double height = 0;
  /// The baseline's distance below `top`.
  double ascender = 0;
  /// What the line shows: its trailing spaces hang, but the last line of a
  /// paragraph keeps them.
  double width = 0;
  /// The line's left from the layout's left, by `align`.
  double x = 0;
  /// In visual order, left to right.
  std::vector<PlacedRun> runs;
};

/// Where the caret stands at a grapheme boundary: the trailing edge of the
/// grapheme before it, or at the start of a line the leading edge of the
/// grapheme that starts it, `x` from the layout's left.
struct CaretStop {
  std::size_t byte = 0;
  std::size_t line = 0;
  double x = 0;
};

/// A laid out text, in device pixels.
struct TextLayout {
  std::vector<TextLine> lines;
  /// The widest line, and the lines' total height.
  double width = 0;
  double height = 0;
  /// One for each grapheme boundary of the text, the end included, by byte.
  std::vector<CaretStop> stops;
  /// The text's word segments (UAX #29).
  std::vector<Segment> words;

  /// The caret's x at `byte`: that of its boundary, else of the last boundary
  /// before it.
  [[nodiscard]] double CaretX(std::size_t byte) const;

  /// The byte of the boundary on the first line whose stop is nearest `x`.
  [[nodiscard]] std::size_t HitTest(double x) const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A text's size in device pixels.
struct TextExtent {
  double width = 0;
  double height = 0;
};

/// Lays text out at one scale, caching by spec and width.
class TextLayouter {
 public:
  /// How many layouts the cache holds before it drops the least recently used.
  static constexpr std::size_t kDefaultCapacity = 512;

  TextLayouter(TextShaper &shaper, UnicodeText &unicode, double scale,
               std::size_t capacity = kDefaultCapacity);
  TextLayouter(const TextLayouter &) = delete;
  TextLayouter &operator=(const TextLayouter &) = delete;
  TextLayouter(TextLayouter &&) = delete;
  TextLayouter &operator=(TextLayouter &&) = delete;
  ~TextLayouter() = default;

  /// The layout of `spec` in `width` device pixels; an unbounded width is
  /// infinity.
  [[nodiscard]] std::shared_ptr<const TextLayout> Lay(const TextSpec &spec,
                                                      double width);

  /// One paragraph, or one span of one, of a text area (text-editor R2, R3),
  /// `text` being just its bytes with no line break: laid out in `width`
  /// device pixels wrapped at words, in `base` direction (kAuto: that of its
  /// first strong character), uncached since the caller keeps what it lays.
  /// `TextMode::kArea` draws each tab as a gap to the next stop, every 4
  /// advances of a space from its visual line's start, resolved as the line
  /// fills, and each other C0 control and U+007F as one grapheme drawn as
  /// U+FFFD, a carriage return, vertical tab and form feed breaking no line.
  [[nodiscard]] std::shared_ptr<const TextLayout> LayParagraph(
      std::string_view text, FontId font, double width, BaseDirection base,
      TextMode mode);

  /// The height of a line of `font` and the advance of a space in it, in
  /// device pixels, which a text area's estimates of text not laid out use.
  [[nodiscard]] double LineHeight(FontId font);
  [[nodiscard]] double SpaceAdvance(FontId font);

  /// R13's content size of a text: its widest line unwrapped by the lines it
  /// shows, and their total height.
  [[nodiscard]] TextExtent MaxContent(const TextSpec &spec);

  /// The scale the shaper's faces are sized at, which the layout's users
  /// convert from and to logical units by.
  [[nodiscard]] double Scale() const { return scale_; }

  [[nodiscard]] std::size_t CachedCount() const { return recent_.size(); }

 private:
  struct Key {
    TextSpec spec;
    double width = 0;

    friend auto operator<=>(const Key &, const Key &) = default;
  };
  using Entry = std::pair<Key, std::shared_ptr<const TextLayout>>;

  TextShaper *shaper_;
  UnicodeText *unicode_;
  double scale_;
  std::size_t capacity_;
  /// Most recently used first.
  std::list<Entry> recent_;
  std::map<Key, std::list<Entry>::iterator> index_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_LAYOUT_H_
