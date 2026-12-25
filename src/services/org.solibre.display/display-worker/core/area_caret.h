// A text area's caret report (toolkit-polish R44): the line and column of
// the caret, the length of the selection and the line count, in the units the
// spec gives, each from the rope's sums alone, so each costs the text's
// logarithm. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_CARET_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_CARET_H_

#include <cstddef>

#include "scene/text_rope.h"

namespace solibre::display {

/// What a text area reports of its caret.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the worker sends.
struct CaretReport {
  /// From 1.
  std::size_t line = 1;
  /// 1 plus the code points before the caret on its line.
  std::size_t column = 1;
  /// The code points selected, a CR LF counting one.
  std::size_t selected = 0;
  /// The line breaks plus 1.
  std::size_t lines = 1;
  friend bool operator==(const CaretReport &, const CaretReport &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The report for a caret and an anchor, byte offsets into `text`.
[[nodiscard]] CaretReport CaretOf(const scene::TextRope &text,
                                  std::size_t caret, std::size_t anchor);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_CARET_H_
