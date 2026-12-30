#include "text/unicode.h"

#include <SheenBidi/SBAlgorithm.h>
#include <SheenBidi/SBBase.h>
#include <SheenBidi/SBCodepoint.h>
#include <SheenBidi/SBCodepointSequence.h>
#include <SheenBidi/SBGeneralCategory.h>
#include <SheenBidi/SBLine.h>
#include <SheenBidi/SBParagraph.h>
#include <SheenBidi/SBRun.h>
#include <SheenBidi/SBScript.h>
#include <SheenBidi/SBScriptLocator.h>
#include <graphemebreak.h>
#include <linebreak.h>
#include <wordbreak.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "scene/unicode.h"

namespace solibre::display {
namespace {

// The language libunibreak takes UAX #14's default tailoring for, where CJ is
// NS. Its own default, no language, is a loose tailoring that allows breaks
// before small kana and the long vowel mark.
constexpr const char *kStrictLineBreaking = "-strict";

// SheenBidi's reference-counted objects, each released by its own call.
using Algorithm = std::remove_pointer_t<SBAlgorithmRef>;
using Paragraph = std::remove_pointer_t<SBParagraphRef>;
using Line = std::remove_pointer_t<SBLineRef>;
using Locator = std::remove_pointer_t<SBScriptLocatorRef>;

struct AlgorithmReleaser {
  void operator()(Algorithm *algorithm) const { SBAlgorithmRelease(algorithm); }
};
struct ParagraphReleaser {
  void operator()(Paragraph *paragraph) const { SBParagraphRelease(paragraph); }
};
struct LineReleaser {
  void operator()(Line *line) const { SBLineRelease(line); }
};
struct LocatorReleaser {
  void operator()(Locator *locator) const { SBScriptLocatorRelease(locator); }
};

using UniqueAlgorithm = std::unique_ptr<Algorithm, AlgorithmReleaser>;
using UniqueLine = std::unique_ptr<Line, LineReleaser>;
using UniqueLocator = std::unique_ptr<Locator, LocatorReleaser>;

SBCodepointSequence Sequence(std::string_view text) {
  // SheenBidi takes its string as a pointer to non-const that it only reads.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
  const void *buffer = const_cast<char *>(text.data());
  return SBCodepointSequence{.stringEncoding = SBStringEncodingUTF8,
                             .stringBuffer = buffer,
                             .stringLength = text.size()};
}

// libunibreak takes the bytes of UTF-8 as unsigned.
const std::uint8_t *Bytes(std::string_view text) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<const std::uint8_t *>(text.data());
}

SBLevel BaseLevel(BaseDirection direction) {
  switch (direction) {
    case BaseDirection::kLeftToRight:
      return 0;
    case BaseDirection::kRightToLeft:
      return 1;
    case BaseDirection::kAuto:
      break;
  }
  return SBLevelDefaultLTR;
}

LineBreak LineBreakOf(char flag) {
  switch (flag) {
    case LINEBREAK_MUSTBREAK:
      return LineBreak::kMandatory;
    case LINEBREAK_ALLOWBREAK:
      return LineBreak::kAllowed;
    default:
      return LineBreak::kNone;
  }
}

// Whether the segment holds a letter or a digit.
bool HoldsAWord(const SBCodepointSequence &sequence, const Segment &segment) {
  SBUInteger at = segment.begin;
  while (at < segment.end) {
    const SBGeneralCategory category = SBCodepointGetGeneralCategory(
        SBCodepointSequenceGetCodepointAt(&sequence, &at));
    if (SBGeneralCategoryIsLetter(category) ||
        SBGeneralCategoryIsNumber(category)) {
      return true;
    }
  }
  return false;
}

}  // namespace

Unicode::Unicode() {
  init_linebreak();
  init_wordbreak();
  init_graphemebreak();
}

std::vector<LineBreak> Unicode::LineBreaks(std::string_view text) {
  std::vector<LineBreak> breaks(text.size(), LineBreak::kNone);
  if (text.empty()) {
    return breaks;
  }
  std::vector<char> flags(text.size(), static_cast<char>(LINEBREAK_NOBREAK));
  set_linebreaks_utf8(Bytes(text), text.size(), kStrictLineBreaking,
                      flags.data());
  std::ranges::transform(flags, breaks.begin(), LineBreakOf);
  breaks.back() = LineBreak::kMandatory;
  return breaks;
}

std::vector<bool> Unicode::Graphemes(std::string_view text) {
  std::vector<bool> starts(text.size() + 1, false);
  starts[0] = true;
  starts[text.size()] = true;
  if (text.empty()) {
    return starts;
  }
  std::vector<char> flags(text.size(),
                          static_cast<char>(GRAPHEMEBREAK_NOBREAK));
  set_graphemebreaks_utf8(Bytes(text), text.size(), "", flags.data());
  for (std::size_t i = 0; i + 1 < text.size(); ++i) {
    starts[i + 1] = flags[i] == GRAPHEMEBREAK_BREAK;
  }
  return starts;
}

std::vector<Segment> Unicode::Words(std::string_view text) {
  std::vector<Segment> segments;
  if (text.empty()) {
    return segments;
  }
  std::vector<char> flags(text.size(), static_cast<char>(WORDBREAK_NOBREAK));
  set_wordbreaks_utf8(Bytes(text), text.size(), "", flags.data());
  std::size_t begin = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (i + 1 == text.size() || flags[i] == WORDBREAK_BREAK) {
      segments.push_back({.begin = begin, .end = i + 1, .word = false});
      begin = i + 1;
    }
  }
  const SBCodepointSequence sequence = Sequence(text);
  for (Segment &segment : segments) {
    segment.word = HoldsAWord(sequence, segment);
  }
  return segments;
}

BidiParagraph Unicode::Bidi(std::string_view paragraph,
                            BaseDirection direction) {
  BidiParagraph result;
  result.levels.assign(paragraph.size(), 0);
  if (paragraph.empty()) {
    return result;
  }
  const SBCodepointSequence sequence = Sequence(paragraph);
  const UniqueAlgorithm algorithm(SBAlgorithmCreate(&sequence));
  if (!algorithm) {
    return result;
  }
  // The paragraph keeps the algorithm it came from, and a pointer to the text,
  // which a line reads only to find mirrors, as this edge never does.
  std::shared_ptr<Paragraph> resolved(
      SBAlgorithmCreateParagraph(algorithm.get(), 0, paragraph.size(),
                                 BaseLevel(direction)),
      ParagraphReleaser());
  if (!resolved) {
    return result;
  }
  result.base_level = SBParagraphGetBaseLevel(resolved.get());
  const SBLevel *levels = SBParagraphGetLevelsPtr(resolved.get());
  const std::size_t length = std::min<std::size_t>(
      SBParagraphGetLength(resolved.get()), paragraph.size());
  std::copy_n(levels, length, result.levels.begin());
  result.state = std::move(resolved);
  return result;
}

std::vector<VisualRun> Unicode::Reorder(const BidiParagraph &paragraph,
                                        std::size_t begin, std::size_t end) {
  std::vector<VisualRun> runs;
  if (!paragraph.state || end <= begin) {
    return runs;
  }
  // The line applies UAX #9's L1 (trailing white space) and L2 (the order).
  // Its state is the paragraph `Bidi` made, which this edge alone reads.
  const UniqueLine line(SBParagraphCreateLine(
      static_cast<Paragraph *>(paragraph.state.get()), begin, end - begin));
  if (!line) {
    return runs;
  }
  const std::span<const SBRun> found(SBLineGetRunsPtr(line.get()),
                                     SBLineGetRunCount(line.get()));
  for (const SBRun &run : found) {
    runs.push_back({.begin = run.offset,
                    .end = run.offset + run.length,
                    .level = run.level});
  }
  return runs;
}

std::vector<ScriptTag> Unicode::Scripts(std::string_view text) {
  std::vector<ScriptTag> tags(text.size(), 0);
  if (text.empty()) {
    return tags;
  }
  const SBCodepointSequence sequence = Sequence(text);
  const UniqueLocator locator(SBScriptLocatorCreate());
  if (!locator) {
    return tags;
  }
  SBScriptLocatorLoadCodepoints(locator.get(), &sequence);
  while (SBScriptLocatorMoveNext(locator.get()) != 0) {
    const SBScriptAgent *agent = SBScriptLocatorGetAgent(locator.get());
    // SheenBidi's tag has the first letter in the high byte, as HarfBuzz's.
    const ScriptTag tag = SBScriptGetUnicodeTag(agent->script);
    std::fill_n(tags.begin() + static_cast<std::ptrdiff_t>(agent->offset),
                agent->length, tag);
  }
  return tags;
}

}  // namespace solibre::display
