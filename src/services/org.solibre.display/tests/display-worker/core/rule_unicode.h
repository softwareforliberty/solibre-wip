// A text port of simple rules for the layouter's tests, which need breaks,
// bidirectional levels and scripts they can predict from the text alone: line
// breaks after a space and a hyphen, mandatory ones after a line feed (a
// carriage return and a line feed are one grapheme), a combining acute accent
// (U+0301) joining its letter, Hebrew letters (U+05D0 to U+05EA) reading
// right to left and ASCII letters and digits left to right.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_RULE_UNICODE_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_RULE_UNICODE_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../drawing/fixtures.h"
#include "fake_unicode.h"
#include "scene/unicode.h"

// The code points are the rules'.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

class RuleUnicode final : public UnicodeText {
 public:
  static constexpr char32_t kHebrewFirst = 0x05D0;
  static constexpr char32_t kHebrewLast = 0x05EA;
  static constexpr ScriptTag kLatin = 0x4C61746E;   // "Latn"
  static constexpr ScriptTag kHebrew = 0x48656272;  // "Hebr"

  [[nodiscard]] std::vector<LineBreak> LineBreaks(
      std::string_view text) override {
    std::vector<LineBreak> breaks(text.size(), LineBreak::kNone);
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (!EndsCodePoint(text, i)) {
        continue;
      }
      const bool before_line_feed = i + 1 < text.size() && text[i + 1] == '\n';
      const bool lone_return = text[i] == '\r' && !before_line_feed;
      if (text[i] == '\n' || lone_return) {
        breaks.at(i) = LineBreak::kMandatory;
      } else if (text[i] == ' ' || text[i] == '-') {
        breaks.at(i) = LineBreak::kAllowed;
      }
    }
    EndWithAMandatoryBreak(breaks);
    return breaks;
  }

  [[nodiscard]] std::vector<bool> Graphemes(std::string_view text) override {
    std::vector<bool> starts(text.size() + 1, false);
    for (std::size_t i = 0; i < text.size(); ++i) {
      starts[i] = IsStart(text, i) && !JoinsPrevious(text, i);
    }
    starts[text.size()] = true;
    return starts;
  }

  [[nodiscard]] std::vector<Segment> Words(std::string_view text) override {
    std::vector<Segment> words;
    for (std::size_t i = 0; i < text.size();) {
      const bool letter = IsAsciiWordByte(text[i]);
      std::size_t end = i + 1;
      while (letter && end < text.size() && IsAsciiWordByte(text[end])) {
        ++end;
      }
      words.push_back({.begin = i, .end = end, .word = letter});
      i = end;
    }
    return words;
  }

  [[nodiscard]] BidiParagraph Bidi(std::string_view paragraph,
                                   BaseDirection direction) override {
    BidiParagraph result;
    const std::vector<int> strong = StrongOfEachByte(paragraph);
    result.base_level = BaseOf(strong, direction);
    result.levels = LevelsOf(paragraph, strong, result.base_level);
    result.state = std::make_shared<const Kept>(Kept{std::string(paragraph)});
    return result;
  }

  [[nodiscard]] std::vector<VisualRun> Reorder(const BidiParagraph &paragraph,
                                               std::size_t begin,
                                               std::size_t end) override {
    const auto kept = std::static_pointer_cast<const Kept>(paragraph.state);
    if (kept == nullptr || end <= begin || end > paragraph.levels.size()) {
      return {};
    }
    std::vector<std::uint8_t> levels(
        paragraph.levels.begin() + static_cast<std::ptrdiff_t>(begin),
        paragraph.levels.begin() + static_cast<std::ptrdiff_t>(end));
    // L1: the line's trailing spaces take the paragraph's level.
    for (std::size_t i = levels.size();
         i > 0 && (kept->text[begin + i - 1] == ' ' ||
                   kept->text[begin + i - 1] == '\t');
         --i) {
      levels[i - 1] = paragraph.base_level;
    }
    return Ordered(levels, begin);
  }

  [[nodiscard]] std::vector<ScriptTag> Scripts(std::string_view text) override {
    std::vector<ScriptTag> tags(text.size(), 0);
    ScriptTag current = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (IsStart(text, i)) {
        const char32_t c = Decode(text, i);
        const int strong = StrongOf(c);
        if (strong != 0) {
          current = strong == 2 ? kHebrew : kLatin;
        }
      }
      tags.at(i) = current;
    }
    return tags;
  }

 private:
  struct Kept {
    std::string text;
  };

  static bool IsStart(std::string_view text, std::size_t at) {
    return StartsCodePoint(text, at);
  }
  static bool EndsCodePoint(std::string_view text, std::size_t at) {
    return at + 1 >= text.size() || StartsCodePoint(text, at + 1);
  }
  static char32_t Decode(std::string_view text, std::size_t at) {
    return DecodeCodePoint(text, at);
  }
  static bool IsAsciiWordByte(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9');
  }
  static bool JoinsPrevious(std::string_view text, std::size_t at) {
    return at > 0 && (Decode(text, at) == 0x0301 ||
                      (text[at] == '\n' && text[at - 1] == '\r'));
  }
  // 1 for a left-to-right letter, 2 for a Hebrew one, 0 for the rest.
  static int StrongOf(char32_t c) {
    if (c >= kHebrewFirst && c <= kHebrewLast) {
      return 2;
    }
    return c < 0x80 && IsAsciiWordByte(static_cast<char>(c)) ? 1 : 0;
  }
  // One code point of a paragraph: where it starts, its class, and whether it
  // is a mark that takes its letter's level.
  struct Point {
    std::size_t start = 0;
    std::size_t length = 1;
    int strong = 0;
    bool mark = false;
  };

  static std::vector<Point> PointsOf(std::string_view text) {
    std::vector<Point> points;
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (IsStart(text, i)) {
        points.push_back({.start = i,
                          .length = 1,
                          .strong = StrongOf(Decode(text, i)),
                          .mark = JoinsPrevious(text, i)});
      } else {
        points.back().length += 1;
      }
    }
    return points;
  }

  // The class of each byte: that of its code point, set on every byte of it.
  static std::vector<int> StrongOfEachByte(std::string_view text) {
    std::vector<int> strong;
    for (const Point &point : PointsOf(text)) {
      strong.insert(strong.end(), point.length, point.strong);
    }
    return strong;
  }

  static std::uint8_t BaseOf(const std::vector<int> &strong,
                             BaseDirection direction) {
    if (direction != BaseDirection::kAuto) {
      return direction == BaseDirection::kRightToLeft ? 1 : 0;
    }
    const auto first =
        std::ranges::find_if(strong, [](int s) { return s != 0; });
    return first != strong.end() && *first == 2 ? 1 : 0;
  }

  static std::uint8_t LevelOfStrong(int strong, std::uint8_t base) {
    if (strong == 2) {
      return 1;
    }
    return base == 0 ? 0 : 2;
  }

  // The class of the nearest strong code point before or after `at`, as far as
  // `step` goes; 0 for none.
  static int NearestStrong(const std::vector<Point> &points, std::size_t at,
                           int step) {
    auto i = static_cast<std::ptrdiff_t>(at) + step;
    while (i >= 0 && std::cmp_less(i, points.size())) {
      if (points.at(static_cast<std::size_t>(i)).strong != 0) {
        return points.at(static_cast<std::size_t>(i)).strong;
      }
      i += step;
    }
    return 0;
  }

  // A strong character takes its own direction's level; a neutral between two
  // of one direction takes it, else the paragraph's; a mark its letter's.
  static std::vector<std::uint8_t> LevelsOf(std::string_view text,
                                            const std::vector<int> & /*strong*/,
                                            std::uint8_t base) {
    const std::vector<Point> points = PointsOf(text);
    std::vector<std::uint8_t> levels;
    std::uint8_t previous = base;
    for (std::size_t i = 0; i < points.size(); ++i) {
      std::uint8_t level = base;
      const int before = NearestStrong(points, i, -1);
      const int after = NearestStrong(points, i, 1);
      if (points[i].strong != 0) {
        level = LevelOfStrong(points[i].strong, base);
      } else if (points[i].mark) {
        level = previous;
      } else if (before != 0 && before == after) {
        level = LevelOfStrong(before, base);
      }
      previous = level;
      levels.insert(levels.end(), points[i].length, level);
    }
    return levels;
  }
  // The runs of equal level in visual order (UAX #9's L2).
  static std::vector<VisualRun> Ordered(const std::vector<std::uint8_t> &levels,
                                        std::size_t offset) {
    std::vector<VisualRun> runs;
    for (std::size_t i = 0; i < levels.size();) {
      std::size_t j = i + 1;
      while (j < levels.size() && levels[j] == levels[i]) {
        ++j;
      }
      runs.push_back(
          {.begin = offset + i, .end = offset + j, .level = levels[i]});
      i = j;
    }
    std::uint8_t highest = 0;
    std::uint8_t lowest_odd = 255;
    for (const VisualRun &run : runs) {
      highest = std::max(highest, run.level);
      if (run.level % 2 == 1) {
        lowest_odd = std::min(lowest_odd, run.level);
      }
    }
    for (std::uint8_t level = highest; level >= lowest_odd && level > 0;
         --level) {
      for (std::size_t i = 0; i < runs.size();) {
        if (runs[i].level < level) {
          ++i;
          continue;
        }
        std::size_t j = i;
        while (j < runs.size() && runs[j].level >= level) {
          ++j;
        }
        std::reverse(runs.begin() + static_cast<std::ptrdiff_t>(i),
                     runs.begin() + static_cast<std::ptrdiff_t>(j));
        i = j;
      }
    }
    return runs;
  }
};

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_RULE_UNICODE_H_
