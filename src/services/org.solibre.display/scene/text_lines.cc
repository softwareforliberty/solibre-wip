#include "text_lines.h"

#include <cstddef>
#include <string_view>

namespace solibre::display::scene {

namespace {

constexpr std::string_view kSingleBreaks = "\n\v\f\r";
constexpr std::string_view kCrLf = "\r\n";
constexpr std::string_view kNel = "\xC2\x85";
constexpr std::string_view kLineSeparator = "\xE2\x80\xA8";
constexpr std::string_view kParagraphSeparator = "\xE2\x80\xA9";

}  // namespace

std::size_t TerminatorLength(std::string_view text) {
  if (text.ends_with(kCrLf) || text.ends_with(kNel)) {
    return 2;
  }
  if (text.ends_with(kLineSeparator) || text.ends_with(kParagraphSeparator)) {
    return 3;
  }
  return !text.empty() && kSingleBreaks.contains(text.back()) ? 1 : 0;
}

std::size_t BreakLengthAt(std::string_view text) {
  if (text.starts_with(kCrLf) || text.starts_with(kNel)) {
    return 2;
  }
  if (text.starts_with(kLineSeparator) ||
      text.starts_with(kParagraphSeparator)) {
    return 3;
  }
  return !text.empty() && kSingleBreaks.contains(text.front()) ? 1 : 0;
}

}  // namespace solibre::display::scene
