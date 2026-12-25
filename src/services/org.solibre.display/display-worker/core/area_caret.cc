#include "area_caret.h"

#include <algorithm>
#include <cstddef>

#include "scene/text_rope.h"

namespace solibre::display {

CaretReport CaretOf(const scene::TextRope &text, std::size_t caret,
                    std::size_t anchor) {
  caret = std::min(caret, text.Size());
  anchor = std::min(anchor, text.Size());
  const std::size_t line = text.LineOf(caret);
  CaretReport report;
  report.line = line + 1;
  report.column = 1 + text.CodePoints(text.LineStart(line), caret);
  report.selected =
      text.CodePoints(std::min(caret, anchor), std::max(caret, anchor));
  report.lines = text.Lines();
  return report;
}

}  // namespace solibre::display
