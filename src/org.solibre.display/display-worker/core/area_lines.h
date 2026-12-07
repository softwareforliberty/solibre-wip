// What a text area's editor reads of the area's lines (text-editor R5, R6,
// Text keys, Area keys): where the caret stands and which line it is on, the
// boundary nearest a point, the line above and below, the ends of a visual
// line, and the word segments and paragraph around a byte. All places are
// device pixels in the area's content: `x` from the text's left edge and `y`
// from its top. A port, so the editor is tested over fakes. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LINES_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LINES_H_

#include <cstddef>
#include <optional>
#include <utility>

#include "drawing/geometry.h"

namespace solibre::display {

/// Where the caret stands at a byte, and its visual line: the caret's `x`,
/// the line's top and height, and the first and last boundary on the line.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the editor reads.
struct LinePlace {
  double x = 0;
  double top = 0;
  double height = 0;
  std::size_t begin = 0;
  std::size_t end = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaLines {
 public:
  AreaLines() = default;
  AreaLines(const AreaLines &) = delete;
  AreaLines &operator=(const AreaLines &) = delete;
  AreaLines(AreaLines &&) = delete;
  AreaLines &operator=(AreaLines &&) = delete;
  virtual ~AreaLines() = default;

  /// The grapheme boundary nearest `at`; a point above the text is the first
  /// line's and one below it the last's.
  [[nodiscard]] virtual std::size_t BoundaryAt(const PointF &at) = 0;
  /// The start of the grapheme `at` is over; the nearest boundary before the
  /// end of its paragraph when it is past it.
  [[nodiscard]] virtual std::size_t GraphemeAt(const PointF &at) = 0;
  /// The place of the caret at a boundary `byte`.
  [[nodiscard]] virtual LinePlace PlaceOf(std::size_t byte) = 0;
  /// The boundary of the visual line above (below) that of `byte` nearest to
  /// `x`; nothing on the first (last) line.
  [[nodiscard]] virtual std::optional<std::size_t> Above(std::size_t byte,
                                                         double x) = 0;
  [[nodiscard]] virtual std::optional<std::size_t> Below(std::size_t byte,
                                                         double x) = 0;
  /// The grapheme boundary before and after `byte`, across line breaks; none
  /// moves at the text's ends.
  [[nodiscard]] virtual std::size_t Before(std::size_t byte) = 0;
  [[nodiscard]] virtual std::size_t After(std::size_t byte) = 0;
  /// The start of the word before `byte` and the end of the one after it,
  /// passing over the segments that aren't words.
  [[nodiscard]] virtual std::size_t WordBefore(std::size_t byte) = 0;
  [[nodiscard]] virtual std::size_t WordAfter(std::size_t byte) = 0;
  /// The word segment, or other segment, that holds `byte`; empty at a
  /// paragraph's end.
  [[nodiscard]] virtual std::pair<std::size_t, std::size_t> SegmentAt(
      std::size_t byte) = 0;
  /// The paragraph that holds `byte`, its line break included.
  [[nodiscard]] virtual std::pair<std::size_t, std::size_t> ParagraphAround(
      std::size_t byte) = 0;
  /// The text's size in bytes and the content's height.
  [[nodiscard]] virtual std::size_t Size() = 0;
  [[nodiscard]] virtual double ContentHeight() = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_LINES_H_
