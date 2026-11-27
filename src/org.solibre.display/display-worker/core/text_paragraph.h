// One paragraph of a text, analysed and shaped once for `TextLayouter`: its
// graphemes, the face, script and level of each, its runs shaped as items
// with each grapheme's advance summed from its clusters, and the places its
// lines can end. It then builds any line of it, in visual order, from slices of
// the shaped runs. Pure; internal to the layouter.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_PARAGRAPH_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_PARAGRAPH_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "drawing/glyphs.h"
#include "text_layout.h"
#include "unicode.h"

namespace solibre::display {

/// What every paragraph of one text shares: the ports, the node's font, the
/// text and its analyses by byte.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the layouter fills and the paragraphs read.
struct TextContext {
  TextShaper *shaper = nullptr;
  UnicodeText *unicode = nullptr;
  FontId font = 0;
  FontMetrics metrics;
  std::string_view text;
  std::vector<LineBreak> breaks;
  std::vector<bool> graphemes;
  std::vector<ScriptTag> scripts;
};

/// Where a paragraph lies in the text: its bytes, its content (its terminator
/// left out) and its end.
struct ParagraphRange {
  std::size_t begin = 0;
  std::size_t content_end = 0;
  std::size_t end = 0;
};

/// Text that ends a line the way an ellipsis does, shaped once and placed
/// after a line's last grapheme.
struct EndMark {
  std::shared_ptr<const GlyphRun> run;
  double advance = 0;
};

/// Where a grapheme sits on a line, from the line's left.
struct GraphemeEdge {
  double left = 0;
  double right = 0;
  bool placed = false;
  /// The grapheme reads right to left, so its leading edge is its right.
  bool right_to_left = false;
};

/// A line built from graphemes `[first, last)` of a paragraph.
struct PlacedLine {
  std::vector<PlacedRun> runs;
  double width = 0;
  /// For each grapheme of the line, in logical order, with the line's left at
  /// 0; a grapheme a line leaves out is not `placed`.
  std::vector<GraphemeEdge> edges;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class TextParagraph {
 public:
  TextParagraph(const TextContext &context, const ParagraphRange &range);

  /// How many graphemes the paragraph's content holds.
  [[nodiscard]] std::size_t Count() const { return starts_.size() - 1; }

  /// The byte of grapheme `g`'s start in the text; the content's end for
  /// `Count()`.
  [[nodiscard]] std::size_t ByteOf(std::size_t g) const {
    return range_.begin + starts_.at(g);
  }

  /// The byte the paragraph ends at, its terminator included.
  [[nodiscard]] std::size_t End() const { return range_.end; }

  /// The sum of the advances of graphemes before `g`, in logical order.
  [[nodiscard]] double Pos(std::size_t g) const { return positions_.at(g); }

  /// The largest `g` in `(first, Count()]` with `Pos(g) <= limit`, else
  /// `first + 1`: where a run wider than its line is cut.
  [[nodiscard]] std::size_t CutAt(std::size_t first, double limit) const;

  /// `g` less the spaces and tabs just before it.
  [[nodiscard]] std::size_t TrimmedEnd(std::size_t g) const {
    return trimmed_.at(g);
  }

  /// The boundaries a line may end at (UAX #14), the paragraph's end last.
  [[nodiscard]] const std::vector<std::size_t> &Opportunities() const {
    return opportunities_;
  }

  /// Whether the paragraph's base direction is right to left (UAX #9).
  [[nodiscard]] bool RightToLeft() const { return base_level_ % 2 == 1; }

  /// The line of graphemes `[first, last)` in visual order, with `mark`, if
  /// any, after the last of them in logical order.
  [[nodiscard]] PlacedLine Place(std::size_t first, std::size_t last,
                                 const EndMark *mark) const;

 private:
  /// A run of graphemes of one face, script and level, shaped once.
  struct Item {
    std::size_t first = 0;
    std::size_t last = 0;
    FaceRef face;
    ScriptTag script = 0;
    std::uint8_t level = 0;
    ShapedRun shaped;
    /// The advance of the item's graphemes before each, in logical order.
    std::vector<double> bound;
  };
  /// A slice of an item: graphemes `[first, last)` of it.
  struct Piece {
    const Item *item = nullptr;
    std::size_t first = 0;
    std::size_t last = 0;
  };

  void ReadGraphemes(const TextContext &context);
  void MakeItems(const TextContext &context);
  void ShapeItem(Item &item) const;
  [[nodiscard]] std::vector<double> ClusterWidths(const Item &item) const;
  void SumPositions();
  [[nodiscard]] FaceRef FaceOf(const TextContext &context, std::size_t g) const;
  [[nodiscard]] std::size_t GraphemeAt(std::size_t byte) const;
  [[nodiscard]] std::vector<Piece> PiecesOf(const VisualRun &run,
                                            std::size_t first,
                                            std::size_t last) const;
  [[nodiscard]] std::vector<VisualRun> Runs(std::size_t first,
                                            std::size_t last) const;
  [[nodiscard]] std::shared_ptr<const GlyphRun> Slice(const Piece &piece) const;
  /// The pieces of graphemes `[first, last)`, in visual order.
  [[nodiscard]] std::vector<Piece> PiecesIn(std::size_t first,
                                            std::size_t last) const;
  static void PlaceEdges(PlacedLine &line, const Item &item, std::size_t a,
                         std::size_t b, double x, std::size_t first);
  [[nodiscard]] static bool RightToLeftItem(const Item &item) {
    return item.level % 2 == 1;
  }

  const TextContext *context_;
  ParagraphRange range_;
  std::uint8_t base_level_ = 0;
  BidiParagraph bidi_;
  /// Each grapheme's start from the paragraph's begin, then the content's end.
  std::vector<std::size_t> starts_;
  std::vector<std::size_t> opportunities_;
  std::vector<std::size_t> trimmed_;
  std::vector<double> positions_;
  std::vector<Item> items_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TEXT_PARAGRAPH_H_
