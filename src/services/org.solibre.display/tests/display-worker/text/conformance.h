// What the conformance tests of the Unicode edge and of the text layouter
// share: the four files of toolkit-demo R69, their cases parsed, libunibreak's
// own skips with their reasons, and the run of a file with a case's check.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_TEXT_CONFORMANCE_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_TEXT_CONFORMANCE_H_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../../tests/support/cxx/expect.h"
#include "scene/unicode.h"

// The code points, offsets and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

using solibre::testing::Expect;

constexpr std::string_view kFolder =
    "src/services/org.solibre.display/tests/unicode/";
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
// The UTF-8 of a code point.
inline std::string Utf8(std::uint32_t code_point) {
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

inline std::vector<std::string> Split(const std::string &text, char separator) {
  std::vector<std::string> parts;
  std::string part;
  std::istringstream stream(text);
  while (std::getline(stream, part, separator)) {
    parts.push_back(part);
  }
  return parts;
}

inline std::uint32_t Hex(const std::string &digits) {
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

// The byte offsets of the code points that a break case breaks before, apart
// from the first.
inline std::vector<std::size_t> BreakOffsets(const BreakCase &c) {
  std::vector<std::size_t> offsets;
  for (std::size_t i = 0; i < c.breaks.size(); ++i) {
    if (c.breaks[i]) {
      offsets.push_back(c.starts[i + 1]);
    }
  }
  return offsets;
}

// "÷ 0023 × 0020 ÷" up to the comment: none for a comment or a blank line.
inline std::optional<BreakCase> ParseBreakCase(const std::string &line) {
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

// Whether the code point at `at` ends a line or a paragraph (UAX #14's BK, CR,
// LF and NL, which a carriage return before a line feed doesn't).
inline bool IsLineEnd(const std::string &text, std::size_t at) {
  const char c = text[at];
  if (c == '\r') {
    return at + 1 >= text.size() || text[at + 1] != '\n';
  }
  return c == '\n' || c == '\v' || c == '\f' ||
         text.compare(at, 2, "\xC2\x85") == 0 ||
         text.compare(at, 3, "\xE2\x80\xA8") == 0 ||
         text.compare(at, 3, "\xE2\x80\xA9") == 0;
}

// The result of running a conformance file: the cases run and skipped, and the
// lines that differ.
struct Tally {
  std::size_t run = 0;
  std::size_t skipped = 0;
  std::vector<unsigned> differ;
};

inline bool IsSkipped(unsigned line, const std::vector<Skip> &skips) {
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
inline std::string Differing(const Tally &tally) {
  std::string text;
  for (const unsigned line : tally.differ) {
    text += " " + std::to_string(line);
  }
  return text;
}

inline void ExpectAgreement(const Tally &tally, std::size_t at_least,
                            std::size_t skipped) {
  Expect(tally.differ.empty(), "lines differ:" + Differing(tally));
  Expect(tally.run >= at_least);
  Expect(tally.skipped == skipped);
}

// The base direction a field of BidiCharacterTest.txt asks for.
inline BaseDirection DirectionOf(const std::string &field) {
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

inline std::optional<BidiCase> ParseBidiCase(const std::string &line) {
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

// Calls `each(number, parsed)` for each case of BidiCharacterTest.txt, `number`
// being the case's line in the file.
template <typename Each>
void ForEachBidiCase(Each each) {
  std::ifstream file(std::string(kFolder) + "BidiCharacterTest.txt");
  Expect(file.is_open());
  std::size_t number = 0;
  std::string line;
  while (std::getline(file, line)) {
    ++number;
    if (const auto parsed = ParseBidiCase(line)) {
      each(number, *parsed);
    }
  }
}

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_TEXT_CONFORMANCE_H_
