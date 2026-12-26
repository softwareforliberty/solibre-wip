// Covers: file-tracking R44
//
// The fonts of the text layout made from the worker's theme: the shipped
// theme's text and the descriptors of its font files give a shaper that
// shapes and Unicode analysis that breaks a line; a text that is no theme, a
// file too few and a file that is no font are each a problem that says so.
#include "sys/text_fonts.h"

#include <fcntl.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "../../../services/org.solibre.display/tests/text/font_files.h"
#include "core/text_layouts.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"

// `open` is a variadic function of the C library.
// NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,misc-include-cleaner)
namespace {

using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::detail::SysTextFonts;

// The vendored font files of the shipped theme, opened in the order of
// `FontFiles`.
std::vector<UniqueFd> ShippedFonts() {
  std::vector<UniqueFd> fonts;
  const auto theme = solibre::display::testing::ShippedTheme();
  for (const auto &ref : solibre::display::FontFiles(theme)) {
    fonts.emplace_back(
        ::open(solibre::display::testing::VendoredPath(ref).c_str(), O_RDONLY));
  }
  return fonts;
}

void TestTheShippedThemeMakesAShaperAndUnicodeAnalysis() {
  SysTextFonts maker;
  auto made = maker.Make(solibre::display::testing::ShippedThemeText(),
                         ShippedFonts(), 1.0);
  Expect(made.has_value());
  if (made) {
    Expect(!(*made)->Shaper().Shape(0, "Hi").glyphs.empty());
    Expect(!(*made)->Unicode().Graphemes("Hi").empty());
  }
}

void TestATextThatIsNoThemeIsAProblem() {
  SysTextFonts maker;
  const auto made = maker.Make("not a theme {", ShippedFonts(), 1.0);
  Expect(!made.has_value());
  Expect(!made && made.error().starts_with("theme: "));
}

void TestTooFewFontFilesAreAProblem() {
  SysTextFonts maker;
  std::vector<UniqueFd> fonts = ShippedFonts();
  fonts.pop_back();
  const auto made = maker.Make(solibre::display::testing::ShippedThemeText(),
                               std::move(fonts), 1.0);
  Expect(!made.has_value());
}

void TestAFileThatIsNoFontIsAProblemNamingIt() {
  SysTextFonts maker;
  std::vector<UniqueFd> fonts;
  for (std::size_t each = 0; each < ShippedFonts().size(); ++each) {
    fonts.emplace_back(::open("/dev/null", O_RDONLY));
  }
  const auto made = maker.Make(solibre::display::testing::ShippedThemeText(),
                               std::move(fonts), 1.0);
  Expect(!made.has_value());
  Expect(!made && made.error().starts_with("font "));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-pro-type-vararg,misc-include-cleaner)

int main() {
  TestTheShippedThemeMakesAShaperAndUnicodeAnalysis();
  TestATextThatIsNoThemeIsAProblem();
  TestTooFewFontFilesAreAProblem();
  TestAFileThatIsNoFontIsAProblemNamingIt();
  return check_status();
}
