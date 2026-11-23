// Covers: toolkit-demo R7, R16, R18, R19, R69
//
// The worker's Unicode edge over the native libunibreak and SheenBidi: the four
// conformance files of R69 (UAX #14, #29 twice and #9) with only libunibreak's
// own skips left out and each named, the line-break tailoring, the base
// direction, a line's reordering, and the scripts, which HarfBuzz must accept
// for each byte.
#include "sys/unicode.h"

#include <hb.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/unicode.h"

// The code points, offsets and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BaseDirection;
using solibre::display::BidiParagraph;
using solibre::display::LineBreak;
using solibre::display::ScriptTag;
using solibre::display::Segment;
using solibre::display::Unicode;
using solibre::display::VisualRun;
using solibre::testing::Expect;

constexpr std::string_view kFolder = "tests/org.solibre.display/unicode/";
constexpr std::string_view kSkipsFile =
    "vendor/libraries/io.github.adah1972.libunibreak/src/src/test_skips.h";

// A line of LineBreakTest.txt that libunibreak's own test skips, and why.
struct Skip {
  unsigned line;
  std::string_view reason;
};

constexpr std::string_view kLb25 =
    "LB25 as the file's Example 7 tailors it with a regular expression, which "
    "libunibreak does not have";
constexpr std::string_view kXx =
    "a character of class XX, which libunibreak treats as AL";

// libunibreak 6.1's `testSkipsLine`: 34 of LB25 and 1 of XX. It names none for
// the grapheme and word files.
constexpr auto kLineSkips = std::to_array<Skip>({
    {1161, kLb25}, {1163, kLb25}, {1165, kLb25}, {1167, kLb25}, {2873, kLb25},
    {2875, kLb25}, {4425, kLb25}, {4427, kLb25}, {4473, kLb25}, {4475, kLb25},
    {4597, kLb25}, {4599, kLb25}, {4645, kLb25}, {4647, kLb25}, {5109, kLb25},
    {5111, kLb25}, {6149, kLb25}, {6151, kLb25}, {6153, kLb25}, {6155, kLb25},
    {7477, kLb25}, {7486, kLb25}, {7491, kLb25}, {7576, kLb25}, {7577, kLb25},
    {7578, kLb25}, {7579, kLb25}, {7580, kLb25}, {7581, kLb25}, {7583, kLb25},
    {7584, kLb25}, {7585, kLb25}, {7586, kLb25}, {7587, kLb25}, {7681, kXx},
});
// The fewest cases each file may run, so a file that went missing or empty
// cannot pass for one that agrees.
constexpr std::size_t kLineCases = 7000;
constexpr std::size_t kGraphemeCases = 600;
constexpr std::size_t kWordCases = 1000;
constexpr std::size_t kBidiCases = 90000;

// The UTF-8 of a code point.
std::string Utf8(std::uint32_t code_point) {
  std::string out;
  if (code_point < 0x80) {
    out += static_cast<char>(code_point);
  } else if (code_point < 0x800) {
    out += static_cast<char>(0xC0 | (code_point >> 6));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  } else if (code_point < 0x10000) {
    out += static_cast<char>(0xE0 | (code_point >> 12));
    out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (code_point >> 18));
    out += static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (code_point & 0x3F));
  }
  return out;
}

std::vector<std::string> Split(const std::string &text, char separator) {
  std::vector<std::string> parts;
  std::string part;
  std::istringstream stream(text);
  while (std::getline(stream, part, separator)) {
    parts.push_back(part);
  }
  return parts;
}

std::uint32_t Hex(const std::string &digits) {
  return static_cast<std::uint32_t>(std::stoul(digits, nullptr, 16));
}

// A case of the break files: the text, the byte offset each code point starts
// at, and for each of the gaps between code points whether Unicode breaks
// there (the gap before the first and after the last always do).
struct BreakCase {
  std::string text;
  std::vector<std::size_t> starts;
  std::vector<bool> breaks;
};

// "÷ 0023 × 0020 ÷" up to the comment: none for a comment or a blank line.
std::optional<BreakCase> ParseBreakCase(const std::string &line) {
  const std::string body = line.substr(0, line.find('#'));
  std::istringstream words(body);
  BreakCase parsed;
  std::string token;
  bool pending = false;
  while (words >> token) {
    if (token == "\xC3\xB7") {
      pending = true;
    } else if (token == "\xC3\x97") {
      pending = false;
    } else {
      if (!parsed.starts.empty()) {
        parsed.breaks.push_back(pending);
      }
      parsed.starts.push_back(parsed.text.size());
      parsed.text += Utf8(Hex(token));
    }
  }
  if (parsed.text.empty()) {
    return std::nullopt;
  }
  return parsed;
}

// The result of running a conformance file: the cases run and skipped, and the
// lines that differ.
struct Tally {
  std::size_t run = 0;
  std::size_t skipped = 0;
  std::vector<unsigned> differ;
};

bool IsSkipped(unsigned line, const std::vector<Skip> &skips) {
  return std::any_of(skips.begin(), skips.end(),
                     [line](const Skip &skip) { return skip.line == line; });
}

// Runs `agrees` over each case of a break file that is not skipped.
template <typename Agrees>
Tally RunBreakFile(std::string_view name, const std::vector<Skip> &skips,
                   Agrees agrees) {
  std::ifstream file(std::string(kFolder) + std::string(name));
  Expect(file.is_open());
  Tally tally;
  std::string line;
  unsigned number = 0;
  while (std::getline(file, line)) {
    ++number;
    const auto parsed = ParseBreakCase(line);
    if (!parsed) {
      continue;
    }
    if (IsSkipped(number, skips)) {
      ++tally.skipped;
      continue;
    }
    ++tally.run;
    if (!agrees(*parsed)) {
      tally.differ.push_back(number);
    }
  }
  return tally;
}

// The lines that differ, as a message, which is empty when none does.
std::string Differing(const Tally &tally) {
  std::string text;
  for (const unsigned line : tally.differ) {
    text += " " + std::to_string(line);
  }
  return text;
}

void ExpectAgreement(const Tally &tally, std::size_t at_least,
                     std::size_t skipped) {
  Expect(tally.differ.empty(), "lines differ:" + Differing(tally));
  Expect(tally.run >= at_least);
  Expect(tally.skipped == skipped);
}

std::vector<Skip> LineSkips() {
  return {std::begin(kLineSkips), std::end(kLineSkips)};
}

void TestLineBreaksAgreeWithUnicodeButLibunibreaksSkips() {
  Unicode unicode;
  const Tally tally =
      RunBreakFile("LineBreakTest.txt", LineSkips(), [&](const BreakCase &c) {
        const auto breaks = unicode.LineBreaks(c.text);
        bool agree = breaks.size() == c.text.size();
        for (std::size_t i = 0; agree && i < c.breaks.size(); ++i) {
          const bool allowed = breaks[c.starts[i + 1] - 1] != LineBreak::kNone;
          agree = allowed == c.breaks[i];
        }
        return agree;
      });
  ExpectAgreement(tally, kLineCases, kLineSkips.size());
}

void TestGraphemesAgreeWithUnicode() {
  Unicode unicode;
  const Tally tally =
      RunBreakFile("GraphemeBreakTest.txt", {}, [&](const BreakCase &c) {
        std::vector<bool> wanted(c.text.size() + 1, false);
        wanted[0] = true;
        wanted[c.text.size()] = true;
        for (std::size_t i = 0; i < c.breaks.size(); ++i) {
          wanted[c.starts[i + 1]] = c.breaks[i];
        }
        return unicode.Graphemes(c.text) == wanted;
      });
  ExpectAgreement(tally, kGraphemeCases, 0);
}

// The offsets at which the words of a text end, but for the text's end.
std::vector<std::size_t> InnerWordEnds(const std::vector<Segment> &words) {
  std::vector<std::size_t> ends;
  for (std::size_t i = 0; i + 1 < words.size(); ++i) {
    ends.push_back(words[i].end);
  }
  return ends;
}

// Whether the segments follow one another and cover the text.
bool Covers(const std::vector<Segment> &words, std::size_t size) {
  std::size_t at = 0;
  for (const Segment &segment : words) {
    if (segment.begin != at || segment.end <= segment.begin) {
      return false;
    }
    at = segment.end;
  }
  return at == size;
}

void TestWordsAgreeWithUnicode() {
  Unicode unicode;
  const Tally tally =
      RunBreakFile("WordBreakTest.txt", {}, [&](const BreakCase &c) {
        const std::vector<Segment> words = unicode.Words(c.text);
        std::vector<std::size_t> wanted;
        for (std::size_t i = 0; i < c.breaks.size(); ++i) {
          if (c.breaks[i]) {
            wanted.push_back(c.starts[i + 1]);
          }
        }
        return Covers(words, c.text.size()) && InnerWordEnds(words) == wanted;
      });
  ExpectAgreement(tally, kWordCases, 0);
}

// The line numbers that one of libunibreak's own `testSkips` arrays names, from
// the header the vendored archive holds.
std::vector<unsigned> VendoredSkips(const std::string &array) {
  std::ifstream file{std::string(kSkipsFile)};
  Expect(file.is_open());
  std::vector<unsigned> numbers;
  std::string line;
  bool inside = false;
  while (std::getline(file, line)) {
    if (line.find(array) != std::string::npos) {
      inside = true;
    } else if (inside && line.find("};") != std::string::npos) {
      break;
    } else if (inside) {
      const auto number =
          static_cast<unsigned>(std::strtoul(line.c_str(), nullptr, 10));
      if (number != 0) {
        numbers.push_back(number);
      }
    }
  }
  return numbers;
}

void TestTheSkipsAreExactlyLibunibreaksOwn() {
  std::vector<unsigned> ours;
  ours.reserve(kLineSkips.size());
  for (const Skip &skip : kLineSkips) {
    ours.push_back(skip.line);
  }
  Expect(VendoredSkips("testSkipsLine") == ours);
  Expect(VendoredSkips("testSkipsGrapheme").empty());
  Expect(VendoredSkips("testSkipsWord").empty());
}

// The base direction a field of BidiCharacterTest.txt asks for.
BaseDirection DirectionOf(const std::string &field) {
  if (field == "0") {
    return BaseDirection::kLeftToRight;
  }
  return field == "1" ? BaseDirection::kRightToLeft : BaseDirection::kAuto;
}

// A case of BidiCharacterTest.txt.
struct BidiCase {
  std::string text;
  std::vector<std::size_t> starts;
  BaseDirection direction = BaseDirection::kAuto;
  int base_level = 0;
  std::vector<std::string> levels;
  std::vector<std::size_t> order;
};

std::optional<BidiCase> ParseBidiCase(const std::string &line) {
  const auto fields = Split(line, ';');
  if (line.empty() || line[0] == '#' || fields.size() < 5) {
    return std::nullopt;
  }
  BidiCase parsed;
  for (const std::string &digits : Split(fields[0], ' ')) {
    parsed.starts.push_back(parsed.text.size());
    parsed.text += Utf8(Hex(digits));
  }
  parsed.direction = DirectionOf(fields[1]);
  parsed.base_level = std::stoi(fields[2]);
  parsed.levels = Split(fields[3], ' ');
  for (const std::string &index : Split(fields[4], ' ')) {
    parsed.order.push_back(std::stoul(index));
  }
  return parsed;
}

// The level of each byte of a line, after UAX #9's L1.
std::vector<int> LineLevels(const std::vector<VisualRun> &runs,
                            std::size_t size) {
  std::vector<int> levels(size, 0);
  for (const VisualRun &run : runs) {
    std::fill(levels.begin() + static_cast<std::ptrdiff_t>(run.begin),
              levels.begin() + static_cast<std::ptrdiff_t>(run.end), run.level);
  }
  return levels;
}

// Whether the levels of the code points that X9 kept are the ones wanted.
bool LevelsAgree(const BidiCase &c, const std::vector<int> &line_levels) {
  for (std::size_t i = 0; i < c.levels.size(); ++i) {
    if (c.levels[i] != "x" &&
        line_levels[c.starts[i]] != std::stoi(c.levels[i])) {
      return false;
    }
  }
  return true;
}

// The code points in the order a line shows them, those X9 removed left out:
// each run in its place, reversed when its level is odd.
std::vector<std::size_t> VisualOrder(const BidiCase &c,
                                     const std::vector<VisualRun> &runs) {
  std::vector<std::size_t> order;
  for (const VisualRun &run : runs) {
    std::vector<std::size_t> in_run;
    for (std::size_t i = 0; i < c.starts.size(); ++i) {
      if (c.starts[i] >= run.begin && c.starts[i] < run.end &&
          c.levels[i] != "x") {
        in_run.push_back(i);
      }
    }
    if ((run.level & 1U) != 0) {
      std::reverse(in_run.begin(), in_run.end());
    }
    order.insert(order.end(), in_run.begin(), in_run.end());
  }
  return order;
}

bool BidiAgrees(Unicode &unicode, const BidiCase &c) {
  const BidiParagraph paragraph = unicode.Bidi(c.text, c.direction);
  const auto runs = unicode.Reorder(paragraph, 0, c.text.size());
  return paragraph.base_level == c.base_level &&
         paragraph.levels.size() == c.text.size() &&
         LevelsAgree(c, LineLevels(runs, c.text.size())) &&
         VisualOrder(c, runs) == c.order;
}

void TestBidiAgreesWithUnicodeInEachBaseDirection() {
  Unicode unicode;
  std::ifstream file(std::string(kFolder) + "BidiCharacterTest.txt");
  Expect(file.is_open());
  std::size_t run = 0;
  std::size_t number = 0;
  std::vector<std::size_t> differ;
  std::string line;
  while (std::getline(file, line)) {
    ++number;
    const auto parsed = ParseBidiCase(line);
    if (!parsed) {
      continue;
    }
    ++run;
    if (!BidiAgrees(unicode, *parsed)) {
      differ.push_back(number);
    }
  }
  Expect(differ.empty(), "bidi cases differ: " + std::to_string(differ.size()));
  Expect(run >= kBidiCases);
}

void TestStrictLineBreakingKeepsASmallKanaWithItsPredecessor() {
  Unicode unicode;
  // Hiragana "a" then the small hiragana "a" (class CJ): UAX #14's default
  // treats CJ as NS, so no break lies between them. libunibreak's own default
  // is the loose tailoring, which allows one.
  const std::string text = Utf8(0x3042) + Utf8(0x3041);
  const auto breaks = unicode.LineBreaks(text);
  Expect(breaks.size() == text.size());
  Expect(breaks[2] == LineBreak::kNone);
  Expect(breaks[5] == LineBreak::kMandatory);
}

void TestEachByteGivesWhetherALineMayBreakAfterIt() {
  Unicode unicode;
  const std::string text = "ab cd\nx\xC3\xA9 ";
  const auto breaks = unicode.LineBreaks(text);
  Expect(breaks.size() == text.size());
  Expect(breaks[0] == LineBreak::kNone);
  Expect(breaks[2] == LineBreak::kAllowed);
  Expect(breaks[5] == LineBreak::kMandatory);
  // Inside the two bytes of "e acute", and after the last byte.
  Expect(breaks[7] == LineBreak::kNone);
  Expect(breaks.back() == LineBreak::kMandatory);
  Expect(unicode.LineBreaks("").empty());
}

void TestGraphemesAndWordsOfTextWithMarksAndEmoji() {
  Unicode unicode;
  // "e" with a combining acute, then a thumbs-up with a skin tone.
  const std::string text = "e\xCC\x81\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD";
  const std::vector<bool> starts = unicode.Graphemes(text);
  Expect(starts.size() == text.size() + 1);
  Expect(starts[0] && !starts[1] && !starts[2] && starts[3]);
  Expect(!starts[7] && starts[11]);
  Expect(unicode.Graphemes("") == std::vector<bool>{true});

  const auto words = unicode.Words("Hello, w\xC3\xB6rld 42");
  Expect(words.size() == 6);
  Expect(words[0].word && !words[1].word && !words[2].word && words[3].word &&
         !words[4].word && words[5].word);
  Expect(unicode.Words("").empty());
}

void TestTheBaseDirectionIsTheFirstStrongOneOrTheOneAskedFor() {
  Unicode unicode;
  const std::string hebrew_first = Utf8(0x5D0) + Utf8(0x5D1) + " ab";
  const std::string latin_first = "ab " + Utf8(0x5D0);
  Expect(unicode.Bidi(hebrew_first, BaseDirection::kAuto).base_level == 1);
  Expect(unicode.Bidi(latin_first, BaseDirection::kAuto).base_level == 0);
  Expect(unicode.Bidi(hebrew_first, BaseDirection::kLeftToRight).base_level ==
         0);
  Expect(unicode.Bidi(latin_first, BaseDirection::kRightToLeft).base_level ==
         1);
  const BidiParagraph none = unicode.Bidi("", BaseDirection::kAuto);
  Expect(none.levels.empty() && none.base_level == 0 && !none.state);
  const BidiParagraph some = unicode.Bidi(latin_first, BaseDirection::kAuto);
  Expect(some.levels.size() == latin_first.size() && some.state);
  Expect(some.levels[0] == 0 && some.levels[3] == 1);
}

void TestALineOfAParagraphIsOrderedAtItsOwnOffsets() {
  Unicode unicode;
  // "ab " then two Hebrew letters (two bytes each), in a left-to-right
  // paragraph: the second line is the Hebrew alone, one right-to-left run.
  const std::string text = "ab " + Utf8(0x5D0) + Utf8(0x5D1);
  const BidiParagraph paragraph = unicode.Bidi(text, BaseDirection::kAuto);
  const auto second = unicode.Reorder(paragraph, 3, text.size());
  Expect(second.size() == 1);
  Expect(second[0].begin == 3 && second[0].end == text.size() &&
         second[0].level == 1);
  const auto whole = unicode.Reorder(paragraph, 0, text.size());
  Expect(whole.size() == 2 && whole[0].begin == 0 && whole[0].level == 0);
  Expect(unicode.Reorder(paragraph, 3, 3).empty());
  Expect(unicode.Reorder(BidiParagraph{}, 0, 1).empty());

  // In a right-to-left paragraph the Latin run is leftmost.
  const BidiParagraph rtl =
      unicode.Bidi(Utf8(0x5D0) + Utf8(0x5D1) + " ab", BaseDirection::kAuto);
  const auto runs = unicode.Reorder(rtl, 0, 7);
  Expect(runs.size() == 2 && runs[0].begin == 5);
}

// The script of the byte at `at`, as HarfBuzz reads its tag.
hb_script_t ScriptAt(const std::vector<ScriptTag> &tags, std::size_t at) {
  return hb_script_from_iso15924_tag(tags[at]);
}

void TestScriptsAreTagsHarfBuzzAcceptsAndCommonOnesJoinTheirNeighbours() {
  Unicode unicode;
  // Latin, a comma and a space (common), Arabic, a combining mark (inherited),
  // Hebrew, Devanagari, Thai, Han, an emoji (common) and a digit.
  const std::string text =
      "ab, \xD8\xA7\xD9\x84\xD8\xB9 e\xCC\x81 \xD7\x90\xD7\x91 "
      "\xE0\xA4\x95\xE0\xA4\xA4 \xE0\xB8\x81\xE0\xB8\xB2 \xE4\xB8\xAD "
      "\xF0\x9F\x98\x80 7";
  const std::vector<ScriptTag> tags = unicode.Scripts(text);
  Expect(tags.size() == text.size());
  for (std::size_t i = 0; i < tags.size(); ++i) {
    Expect(ScriptAt(tags, i) != HB_SCRIPT_INVALID);
    Expect(ScriptAt(tags, i) != HB_SCRIPT_UNKNOWN);
  }
  Expect(ScriptAt(tags, 0) == HB_SCRIPT_LATIN);
  Expect(ScriptAt(tags, 2) == HB_SCRIPT_LATIN);
  Expect(ScriptAt(tags, 4) == HB_SCRIPT_ARABIC);
  Expect(ScriptAt(tags, text.find("\xCC\x81")) == HB_SCRIPT_LATIN);
  Expect(ScriptAt(tags, text.find("\xD7\x90")) == HB_SCRIPT_HEBREW);
  Expect(ScriptAt(tags, text.find("\xE0\xA4\x95")) == HB_SCRIPT_DEVANAGARI);
  Expect(ScriptAt(tags, text.find("\xE0\xB8\x81")) == HB_SCRIPT_THAI);
  Expect(ScriptAt(tags, text.find("\xE4\xB8\xAD")) == HB_SCRIPT_HAN);
  Expect(unicode.Scripts("").empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestLineBreaksAgreeWithUnicodeButLibunibreaksSkips();
  TestGraphemesAgreeWithUnicode();
  TestWordsAgreeWithUnicode();
  TestTheSkipsAreExactlyLibunibreaksOwn();
  TestBidiAgreesWithUnicodeInEachBaseDirection();
  TestStrictLineBreakingKeepsASmallKanaWithItsPredecessor();
  TestEachByteGivesWhetherALineMayBreakAfterIt();
  TestGraphemesAndWordsOfTextWithMarksAndEmoji();
  TestTheBaseDirectionIsTheFirstStrongOneOrTheOneAskedFor();
  TestALineOfAParagraphIsOrderedAtItsOwnOffsets();
  TestScriptsAreTagsHarfBuzzAcceptsAndCommonOnesJoinTheirNeighbours();
  return check_status();
}
