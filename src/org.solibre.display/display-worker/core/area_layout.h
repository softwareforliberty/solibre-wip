// A text area's layout by paragraph (text-editor R2, R45, design: Layout by
// paragraph): only the paragraphs it shows and edits are laid out, each
// through `TextLayouter::LayParagraph` and kept in a bounded set; the height
// of the text not laid out is estimated from the text's size and line breaks,
// and a laid paragraph keeps its measured height as a correction to that
// estimate. It holds no text: each call that reads it takes the current rope.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "drawing/glyphs.h"
#include "scene/text_rope.h"
#include "text_layout.h"
#include "unicode.h"

namespace solibre::display {

/// One visual line of the area, in device pixels.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct AreaLine {
  /// The line's top from the content's top.
  double top = 0;
  /// The line's bytes in the whole text: `[begin, end)`. The last line of a
  /// paragraph ends at the paragraph's end, before its line break.
  std::size_t begin = 0;
  std::size_t end = 0;
  /// The layout the line is in, its index there, and where that layout's text
  /// starts in the whole text.
  std::shared_ptr<const TextLayout> layout;
  std::size_t index = 0;
  std::size_t base = 0;

  [[nodiscard]] const TextLine &Line() const { return layout->lines.at(index); }
};

/// The lines a call shows, and the height change, above the first of them,
/// of the paragraphs it dropped from the set (which the scroll offset follows
/// so the shown text stays put).
struct AreaShown {
  std::vector<AreaLine> lines;
  double shift = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaLayout {
 public:
  /// R45: besides the paragraphs shown and the caret's, at most this many are
  /// kept.
  static constexpr std::size_t kExtraKept = 64;

  /// A layout of text in `width` device pixels in `font`.
  AreaLayout(TextLayouter &layouter, UnicodeText &unicode, FontId font,
             double width);

  /// The text is another one, or is now wrapped at another width: nothing
  /// laid out stays.
  void SetText(const scene::TextRope &text);
  void SetWidth(double width);

  /// The height of the whole text: its estimate, and the corrections of the
  /// paragraphs laid out.
  [[nodiscard]] double ContentHeight(const scene::TextRope &text);

  /// The visual lines that meet the content's `[offset, offset + height)`,
  /// laying out the paragraphs they are in, and the caret's paragraph if
  /// `caret` is given. Other paragraphs beyond the 64 most recently used are
  /// dropped.
  [[nodiscard]] AreaShown LinesIn(const scene::TextRope &text, double offset,
                                  double height,
                                  std::optional<std::size_t> caret = {});

  /// `[start, end)` of the text before was replaced by `inserted` bytes, which
  /// `after` has: forgets the paragraphs it touches and moves those after it.
  /// Gives the change of the content's height above `offset`, which is that
  /// of the whole text when the edit starts above it, and none otherwise.
  [[nodiscard]] double Edited(const scene::TextRope &after, std::size_t start,
                              std::size_t end, std::size_t inserted,
                              double offset);

  /// The span that holds `byte`: `[start, end)` of the text laid out as one,
  /// which is the paragraph, its line break left out, or for a paragraph over
  /// 16 KiB the text from one anchor to the next (the spec's Anchor). It
  /// depends only on the text.
  [[nodiscard]] std::pair<std::size_t, std::size_t> SpanOf(
      const scene::TextRope &text, std::size_t byte);

  /// A span laid out: its bytes, its layout and the top of the layout in the
  /// content.
  struct LaidSpan {
    std::size_t start = 0;
    std::size_t end = 0;
    std::shared_ptr<const TextLayout> layout;
    double top = 0;
  };

  /// The span that holds `byte`, or content height `y`, laid out if need be.
  /// The set is trimmed only by `LinesIn`.
  [[nodiscard]] LaidSpan LaidSpanOf(const scene::TextRope &text,
                                    std::size_t byte);
  [[nodiscard]] LaidSpan LaidSpanAt(const scene::TextRope &text, double y);

  /// How many paragraphs are laid out.
  [[nodiscard]] std::size_t LaidCount() const { return items_.size(); }

 private:
  /// A paragraph laid out, by its first byte.
  struct Item {
    std::size_t end = 0;
    std::shared_ptr<const TextLayout> layout;
    double height = 0;
    double correction = 0;
    std::uint64_t used = 0;
  };

  /// The estimate of the text's height up to byte `at`: each paragraph a line
  /// and the other bytes `chars_per_line_` to a line.
  [[nodiscard]] double Estimate(std::size_t breaks, std::size_t bytes) const;
  [[nodiscard]] double Estimate(const scene::TextRope &text,
                                std::size_t at) const;
  /// The top of the content of the paragraph starting at `at`.
  [[nodiscard]] double TopOf(const scene::TextRope &text, std::size_t at) const;
  /// The paragraph that holds content height `y`.
  [[nodiscard]] std::size_t ParagraphAt(const scene::TextRope &text,
                                        double y) const;
  /// The span `[start, end)` laid out, laying it if need be.
  Item &Laid(const scene::TextRope &text, std::size_t start, std::size_t end);
  /// The span that holds content height `y` in paragraph `paragraph`: the
  /// whole paragraph, or in a long one the laid spans' own heights and the
  /// others' estimates walked from its start.
  [[nodiscard]] std::pair<std::size_t, std::size_t> SpanAt(
      const scene::TextRope &text, std::size_t paragraph, double y);
  /// The anchor of the `multiple`th 8 KiB of the paragraph of `length` bytes
  /// from `start`, as bytes from its start.
  [[nodiscard]] std::optional<std::size_t> AnchorOf(const scene::TextRope &text,
                                                    std::size_t start,
                                                    std::size_t length,
                                                    std::size_t multiple);
  /// The base direction a long paragraph's spans take: that of its first
  /// strong character in its first 8 KiB.
  [[nodiscard]] BaseDirection BaseOf(const scene::TextRope &text,
                                     std::size_t start, std::size_t length);
  /// Drops the paragraphs past the limit, the least recently used first, but
  /// those starting in `keep`; the correction of those above `top` is the
  /// result.
  double Trim(const std::vector<std::size_t> &keep, std::size_t top);
  void Note(const scene::TextRope &text);

  TextLayouter *layouter_;
  UnicodeText *unicode_;
  FontId font_;
  double width_;
  double line_height_;
  double chars_per_line_;
  std::map<std::size_t, Item> items_;
  /// Anchors found, by paragraph start and multiple, which an edit or a new
  /// text forgets.
  std::map<std::pair<std::size_t, std::size_t>, std::optional<std::size_t>>
      anchors_;
  std::uint64_t clock_ = 0;
  /// The size and line breaks of the text as last read, for what an edit
  /// changes of the estimate.
  std::size_t size_ = 0;
  std::size_t breaks_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LAYOUT_H_
