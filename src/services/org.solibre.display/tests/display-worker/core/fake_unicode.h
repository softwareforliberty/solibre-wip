// A fake text port for the worker's tests: no libunibreak or SheenBidi, and the
// simplest answers that satisfy the port's contract, which the cases that need
// others replace.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_UNICODE_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_UNICODE_H_

#include <cstddef>
#include <string_view>
#include <vector>

#include "scene/unicode.h"

namespace solibre::display::testing {

/// Makes the last break of `breaks`, if there is one, mandatory: a text always
/// ends a line.
inline void EndWithAMandatoryBreak(std::vector<LineBreak> &breaks) {
  if (!breaks.empty()) {
    breaks.back() = LineBreak::kMandatory;
  }
}

/// A text port that finds no break inside a text, one grapheme per byte, one
/// word, one level and no script.
class FakeUnicode final : public UnicodeText {
 public:
  [[nodiscard]] std::vector<LineBreak> LineBreaks(
      std::string_view text) override {
    std::vector<LineBreak> breaks(text.size(), LineBreak::kNone);
    EndWithAMandatoryBreak(breaks);
    return breaks;
  }

  [[nodiscard]] std::vector<bool> Graphemes(std::string_view text) override {
    std::vector<bool> starts(text.size() + 1, true);
    return starts;
  }

  [[nodiscard]] std::vector<Segment> Words(std::string_view text) override {
    if (text.empty()) {
      return {};
    }
    return {Segment{.begin = 0, .end = text.size(), .word = true}};
  }

  [[nodiscard]] BidiParagraph Bidi(std::string_view paragraph,
                                   BaseDirection /*direction*/) override {
    BidiParagraph result;
    result.levels.assign(paragraph.size(), 0);
    return result;
  }

  [[nodiscard]] std::vector<VisualRun> Reorder(
      const BidiParagraph & /*paragraph*/, std::size_t begin,
      std::size_t end) override {
    if (end <= begin) {
      return {};
    }
    return {VisualRun{.begin = begin, .end = end, .level = 0}};
  }

  [[nodiscard]] std::vector<ScriptTag> Scripts(std::string_view text) override {
    std::vector<ScriptTag> tags(text.size(), 0);
    return tags;
  }
};

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_UNICODE_H_
