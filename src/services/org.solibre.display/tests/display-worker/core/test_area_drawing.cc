// Covers: file-tracking R45
//
// What the worker draws a text area with when the app is gone: the caret and
// selection it was given, its blink, the scroll that shows the caret, and the
// held press that scrolls a line every 50 ms while the pointer is outside the
// shown lines.
#include "core/area_drawing.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16, so that 100 pixels hold 10 code points, and the cases' texts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::AreaDrawing;
using solibre::display::AreaLayout;
using solibre::display::AreaLayoutLines;
using solibre::display::TextLayouter;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
// jscpd:ignore-end

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kSecond = 1000 * kMs;

// Ten one line paragraphs, three of them shown (y 48 to 96).
constexpr std::string_view kTen = "l0\nl1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9";
constexpr double kViewTop = 48;
constexpr double kViewHeight = 48;

// An area's text laid out over the fakes (100 pixels wide) and a drawing state
// over it.
class Rig {
 public:
  Rig()
      : layouter_(shaper_, unicode_, 1),
        area_(layouter_, unicode_, kSampleBodyId, 100) {
    const auto made = TextRope::FromBytes(kTen);
    Expect(made.has_value());
    rope_ = made.value_or(TextRope());
    // Every line is laid out, as the shown ones are, so that the places are
    // measured, not estimated.
    (void)area_.LinesIn(rope_, 0, 1e9);
  }

  [[nodiscard]] AreaDrawing &Drawing() { return drawing_; }

  std::optional<double> AutoScroll(std::int64_t now, double top = kViewTop) {
    AreaLayoutLines lines(area_, rope_);
    return drawing_.AutoScroll(now, top, kViewHeight, lines);
  }

  std::optional<double> Reveal(double offset, double view_height) {
    AreaLayoutLines lines(area_, rope_);
    return drawing_.Reveal(offset, view_height, lines);
  }

  // The pointer goes down at `y` and moves to `to`, at `now`.
  void PressAndMove(double y, double to, std::int64_t now) {
    drawing_.Hold({.x = 0, .y = y});
    drawing_.Track({.x = 0, .y = to}, kViewTop, kViewHeight, now);
  }

 private:
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  AreaLayout area_;
  TextRope rope_;
  AreaDrawing drawing_;
};

// Whether a scroll is `expected`, give or take what estimates add up to.
bool Scrolls(const std::optional<double> &scroll, double expected) {
  return scroll.has_value() && std::abs(*scroll - expected) < 1e-6;
}

void TestTheCaretAndSelectionAreThoseTheAppGave() {
  Rig rig;
  Expect(rig.Drawing().Caret() == 0);
  Expect(!rig.Drawing().Selection().has_value());
  rig.Drawing().Select(11, 2);
  Expect(rig.Drawing().Caret() == 11);
  Expect((rig.Drawing().Selection() ==
          std::pair<std::size_t, std::size_t>{2, 11}));
  rig.Drawing().Select(2, 11);
  Expect(rig.Drawing().Caret() == 2);
  Expect((rig.Drawing().Selection() ==
          std::pair<std::size_t, std::size_t>{2, 11}));
  rig.Drawing().Select(4, 4);
  Expect(!rig.Drawing().Selection().has_value());
}

void TestHoldingAboveTheShownLinesScrollsALineEvery50Milliseconds() {
  Rig rig;
  rig.Drawing().Select(12, 12);
  rig.PressAndMove(72, 10, 1000 * kMs);
  Expect(rig.Drawing().NextDeadline() == 1050 * kMs);
  Expect(!rig.AutoScroll(1049 * kMs).has_value());
  Expect(rig.AutoScroll(1050 * kMs) == -16);
  Expect(rig.Drawing().Caret() == 6);
  Expect(rig.Drawing().NextDeadline() == 1100 * kMs);
  Expect(!rig.AutoScroll(1099 * kMs, 32).has_value());
  // The area has scrolled a line, so its first shown line is one higher.
  Expect(rig.AutoScroll(1100 * kMs, 32) == -16);
  Expect(rig.Drawing().Caret() == 3);
}

void TestHoldingBelowTheShownLinesScrollsDown() {
  Rig rig;
  rig.Drawing().Select(12, 12);
  rig.PressAndMove(72, 200, 1000 * kMs);
  Expect(rig.AutoScroll(1050 * kMs) == 16);
  Expect(rig.Drawing().Caret() == 18);
}

void TestTheScrollEndsWhereTheLastScrollPutTheCaret() {
  Rig rig;
  rig.Drawing().Select(12, 12);
  rig.PressAndMove(72, 10, 1000 * kMs);
  Expect(rig.AutoScroll(1050 * kMs).has_value());
  Expect(rig.Drawing().AutoScrolledTo().x == 0);
  Expect(rig.Drawing().AutoScrolledTo().y == 48 - 16 + 1);
}

void TestMovingBackInsideOrReleasingStopsTheScroll() {
  Rig rig;
  rig.PressAndMove(72, 10, 1000 * kMs);
  Expect(rig.Drawing().NextDeadline().has_value());
  rig.Drawing().Track({.x = 0, .y = 60}, kViewTop, kViewHeight, 1010 * kMs);
  Expect(!rig.Drawing().NextDeadline().has_value());
  Expect(!rig.AutoScroll(2000 * kMs).has_value());
  rig.Drawing().Track({.x = 0, .y = 10}, kViewTop, kViewHeight, 1020 * kMs);
  rig.Drawing().Release();
  Expect(!rig.Drawing().NextDeadline().has_value());
  Expect(!rig.AutoScroll(2000 * kMs).has_value());
  rig.Drawing().Track({.x = 0, .y = 200}, kViewTop, kViewHeight, 3000 * kMs);
  Expect(!rig.Drawing().NextDeadline().has_value());
}

void TestEnteringAndLeavingTheShownLinesTimesTheScrollFromTheMoveOut() {
  Rig rig;
  rig.PressAndMove(72, 10, 1000 * kMs);
  rig.Drawing().Track({.x = 0, .y = 5}, kViewTop, kViewHeight, 1030 * kMs);
  Expect(rig.Drawing().NextDeadline() == 1050 * kMs);
}

void TestRevealScrollsTheLeastToShowTheCaretsWholeLine() {
  Rig rig;
  rig.Drawing().Select(15, 15);
  Expect(Scrolls(rig.Reveal(0, 48), 48));
  Expect(rig.Reveal(48, 48) == std::nullopt);
  Expect(Scrolls(rig.Reveal(40, 48), 48));
  rig.Drawing().Select(3, 3);
  Expect(Scrolls(rig.Reveal(32, 48), 16));
  Expect(!rig.Reveal(0, 48).has_value());
  rig.Drawing().Select(27, 27);
  Expect(Scrolls(rig.Reveal(0, 100), 60));
}

void TestTheCaretBlinksAsAFieldsDoes() {
  Rig rig;
  rig.Drawing().TakeFocus(2 * kSecond);
  Expect(rig.Drawing().CaretShown(2 * kSecond, true));
  Expect(!rig.Drawing().CaretShown(2 * kSecond + 500 * kMs, true));
  Expect(!rig.Drawing().CaretShown(2 * kSecond, false));
  Expect(rig.Drawing().NextBlink(2 * kSecond, true) == 2 * kSecond + 500 * kMs);
  rig.Drawing().Touch(3 * kSecond);
  Expect(rig.Drawing().CaretShown(13 * kSecond, true));
  Expect(!rig.Drawing().NextBlink(13 * kSecond, true).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCaretAndSelectionAreThoseTheAppGave();
  TestHoldingAboveTheShownLinesScrollsALineEvery50Milliseconds();
  TestHoldingBelowTheShownLinesScrollsDown();
  TestTheScrollEndsWhereTheLastScrollPutTheCaret();
  TestMovingBackInsideOrReleasingStopsTheScroll();
  TestEnteringAndLeavingTheShownLinesTimesTheScrollFromTheMoveOut();
  TestRevealScrollsTheLeastToShowTheCaretsWholeLine();
  TestTheCaretBlinksAsAFieldsDoes();
  return check_status();
}
