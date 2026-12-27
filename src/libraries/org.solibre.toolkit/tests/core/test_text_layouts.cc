// Covers: file-tracking R44
//
// The layout the toolkit places the caret by: made once the worker's theme and
// all its fonts have come, at the scale of the environment, and made again
// when a new theme comes; none before, and none when the maker can't make it.
#include "core/text_layouts.h"

#include <unistd.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../silent_fonts.h"
#include "kit/unique_fd.h"

namespace {

using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::detail::TextLayouts;
using solibre::toolkit::testing::RecordingMaker;

UniqueFd Font() { return UniqueFd(::dup(1)); }

void TestNothingIsMadeBeforeTheThemeAndAllItsFontsCome() {
  RecordingMaker maker;
  TextLayouts layouts(maker);
  Expect(!layouts.Ready());
  layouts.SetScale(2.0);
  layouts.OnTheme("theme", 2);
  Expect(!layouts.Ready());
  layouts.OnFont(Font());
  Expect(!layouts.Ready() && maker.made == 0);
  layouts.OnFont(Font());
  Expect(layouts.Ready() && maker.made == 1);
  Expect(maker.text == "theme" && maker.font_count == 2 && maker.scale == 2.0);
}

void TestTheLayouterIsAtTheScaleOfTheEnvironment() {
  RecordingMaker maker;
  TextLayouts layouts(maker);
  layouts.SetScale(2.0);
  layouts.OnTheme("theme", 1);
  layouts.OnFont(Font());
  Expect(layouts.Ready());
  Expect(layouts.Layouter().Scale() == 2.0);
}

void TestANewThemeMakesTheLayoutAgainAndCountsAsAnotherGeneration() {
  RecordingMaker maker;
  TextLayouts layouts(maker);
  layouts.SetScale(1.0);
  layouts.OnTheme("one", 1);
  layouts.OnFont(Font());
  const auto first = layouts.Generation();
  layouts.SetScale(3.0);
  layouts.OnTheme("two", 1);
  Expect(!layouts.Ready());
  layouts.OnFont(Font());
  Expect(layouts.Ready() && maker.made == 2 && maker.text == "two");
  Expect(maker.scale == 3.0 && layouts.Generation() != first);
}

void TestAMakerThatCannotMakeLeavesTheLayoutNotReady() {
  RecordingMaker maker;
  maker.problem = "no font";
  TextLayouts layouts(maker);
  layouts.OnTheme("theme", 1);
  layouts.OnFont(Font());
  Expect(!layouts.Ready());
  Expect(layouts.Problem() == "no font");
}

void TestTheLayoutHoldsTheParsedThemeItsFontsWereMadeFrom() {
  RecordingMaker maker;
  maker.theme.fonts["body"] = {};
  maker.theme.fonts["mono"] = {};
  TextLayouts layouts(maker);
  layouts.OnTheme("theme", 1);
  layouts.OnFont(Font());
  Expect(layouts.Ready());
  Expect(layouts.Theme().fonts.size() == 2);
}

void TestAFontWithNoThemeBeforeItIsLeftOut() {
  RecordingMaker maker;
  TextLayouts layouts(maker);
  layouts.OnFont(Font());
  Expect(!layouts.Ready() && maker.made == 0);
}

}  // namespace

int main() {
  TestNothingIsMadeBeforeTheThemeAndAllItsFontsCome();
  TestTheLayouterIsAtTheScaleOfTheEnvironment();
  TestANewThemeMakesTheLayoutAgainAndCountsAsAnotherGeneration();
  TestAMakerThatCannotMakeLeavesTheLayoutNotReady();
  TestAFontWithNoThemeBeforeItIsLeftOut();
  TestTheLayoutHoldsTheParsedThemeItsFontsWereMadeFrom();
  return check_status();
}
