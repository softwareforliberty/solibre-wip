// Covers: file-tracking R44
//
// The toolkit's layout and the worker's drawn one place a caret alike: for
// each press point and each Up and Down, the boundary the toolkit's layout
// finds is the one the worker's does, over the texts the layout tests use at
// scales 1 and 2, and over a text of more than 64 paragraphs scrolled past
// what either side laid out.
#include <fcntl.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "../../../../services/org.solibre.display/tests/text/font_files.h"
#include "core/text_layouts.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "sys/text_fonts.h"
#include "text/fonts.h"
#include "text/unicode.h"
#include "worker_fonts.h"

namespace {

using solibre::display::AreaLayout;
using solibre::display::AreaLayoutLines;
using solibre::display::FontFiles;
using solibre::display::FontId;
using solibre::display::FontRef;
using solibre::display::FontRole;
using solibre::display::Fonts;
using solibre::display::Resolve;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Unicode;
using solibre::display::Variant;
using solibre::display::scene::TextRope;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::ShippedTheme;
using solibre::display::testing::ShippedThemeText;
using solibre::display::testing::VendoredPath;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::toolkit::detail::SysTextFonts;
using solibre::toolkit::detail::TextLayouts;
using solibre::toolkit::testing::WorkerLayout;
using solibre::toolkit::testing::WorkerMaker;

constexpr double kWidth = 100;

// The toolkit's layout of a text and the worker's, at one scale.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct Both {
  Both(std::string_view text, double scale)
      : layouts(maker), rope(Make(text)), worker_layout(scale, kWidth * scale) {
    layouts.SetScale(scale);
    layouts.OnTheme("theme", 1);
    layouts.OnFont(UniqueFd());
    Expect(layouts.Ready());
    toolkit_area = std::make_unique<AreaLayout>(
        layouts.Layouter(), layouts.Unicode(), kSampleBodyId, kWidth * scale);
  }

  static TextRope Make(std::string_view text) {
    const auto made = TextRope::FromBytes(text);
    Expect(made.has_value());
    return made.value_or(TextRope());
  }

  WorkerMaker maker;
  TextLayouts layouts;
  TextRope rope;
  WorkerLayout worker_layout;
  std::unique_ptr<AreaLayout> toolkit_area;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A paragraph of many wrapped lines, longer than any one run of the layout.
std::string LongParagraph() {
  std::string text;
  for (int word = 0; word < 200; ++word) {
    text += "word" + std::to_string(word) + " ";
  }
  return text + "end\n";
}

// The texts the layout tests lay out: wrapped lines, a blank line and an
// empty paragraph, a text of several scripts' widths; then the hard ones: a
// right-to-left run among left-to-right ones, tabs, a control character,
// characters no sample face holds (CJK, an emoji) and a long paragraph.
const std::vector<std::string> &Texts() {
  static const std::vector<std::string> kTexts = {
      "aaaa bbbb cccc\nxy",
      "",
      "one\n\ntwo three four five six seven eight nine ten\n",
      "ab cd ef gh ij kl mn op qr st uv wx yz",
      "abc \xD7\x90\xD7\x91\xD7\x92 def \xD7\x93 gh ij",
      "\xD7\x90\xD7\x91\xD7\x92 \xD7\x93\xD7\x94 abc \xD7\x95\xD7\x96",
      "a\tb\t\tc\n\td",
      "a\x01 b\x7f c",
      "ab \xE4\xB8\xAD\xE6\x96\x87 cd \xF0\x9F\x98\x80 ef",
      LongParagraph(),
  };
  return kTexts;
}

// Whether the two layouts agree on the boundary of each press point of a
// grid over the text, and on each Up and Down from each boundary.
void ExpectAgreement(AreaLayout &toolkit_area, AreaLayout &worker_area,
                     const TextRope &rope, double scale) {
  AreaLayoutLines toolkit(toolkit_area, rope);
  AreaLayoutLines worker(worker_area, rope);
  Expect(toolkit.ContentHeight() == worker.ContentHeight());
  const double height = worker.ContentHeight();
  const double step = 7 * scale;
  for (int row = -1; row * step < height + step; ++row) {
    const double y = row * step;
    for (int column = -1; column * step < kWidth * scale + step; ++column) {
      const double x = column * step;
      Expect(toolkit.BoundaryAt({.x = x, .y = y}) ==
             worker.BoundaryAt({.x = x, .y = y}));
    }
  }
  for (std::size_t byte = 0; byte <= rope.Size(); ++byte) {
    for (const double x : {0.0, 25.0 * scale, 61.0 * scale}) {
      Expect(toolkit.Above(byte, x) == worker.Above(byte, x));
      Expect(toolkit.Below(byte, x) == worker.Below(byte, x));
    }
  }
}

void TestTheTextsAgreeAtScaleOneAndTwo() {
  for (const double scale : {1.0, 2.0}) {
    for (const std::string &text : Texts()) {
      Both both(text, scale);
      ExpectAgreement(*both.toolkit_area, both.worker_layout.area, both.rope,
                      scale);
    }
  }
}

// The shipped theme's fonts, opened for the toolkit's layout, and the same
// files read for the worker's: HarfBuzz and the Unicode tables on each side.
void TestTheTextsAgreeInTheShippedFonts() {
  const Theme theme = ShippedTheme();
  const FontId font = Resolve(theme, Variant::kLight).IdOf(FontRole::kMono);
  MemoryFonts files = MemoryFonts::Vendored(theme);
  auto fonts = Fonts::Load(theme, 1.0, files);
  Expect(fonts.has_value());
  if (!fonts) {
    return;
  }
  Unicode unicode;
  TextLayouter layouter(*fonts, unicode, 1.0);
  AreaLayout worker_area(layouter, unicode, font, kWidth);

  SysTextFonts maker;
  TextLayouts layouts(maker);
  layouts.SetScale(1.0);
  const auto refs = FontFiles(theme);
  layouts.OnTheme(ShippedThemeText(), static_cast<std::uint8_t>(refs.size()));
  for (const FontRef &ref : refs) {
    // `open` is a variadic function of the C library.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    layouts.OnFont(UniqueFd(::open(VendoredPath(ref).c_str(), O_RDONLY)));
  }
  Expect(layouts.Ready());
  if (!layouts.Ready()) {
    return;
  }
  AreaLayout toolkit_area(layouts.Layouter(), layouts.Unicode(), font, kWidth);
  for (const std::string &text : Texts()) {
    const TextRope rope = Both::Make(text);
    ExpectAgreement(toolkit_area, worker_area, rope, 1.0);
  }
}

// More than 64 paragraphs, one side scrolled to the top and the other to the
// bottom first, so what each holds laid out is not what the other holds.
void TestAScrolledPastTextAgrees() {
  std::string text;
  for (int paragraph = 0; paragraph < 150; ++paragraph) {
    text += "paragraph " + std::to_string(paragraph) + " has some words\n";
  }
  Both both(text, 1.0);
  const double height = both.worker_layout.area.ContentHeight(both.rope);
  (void)both.toolkit_area->LinesIn(both.rope, 0, 64);
  (void)both.worker_layout.area.LinesIn(both.rope, height - 64, 64);
  AreaLayoutLines toolkit(*both.toolkit_area, both.rope);
  AreaLayoutLines worker(both.worker_layout.area, both.rope);
  constexpr double kRowStep = 53;
  for (int row = 0; row * kRowStep < height; ++row) {
    const double y = row * kRowStep;
    for (const double x : {0.0, 33.0, 77.0, 500.0}) {
      Expect(toolkit.BoundaryAt({.x = x, .y = y}) ==
             worker.BoundaryAt({.x = x, .y = y}));
    }
  }
  for (std::size_t byte = 0; byte <= both.rope.Size(); byte += 17) {
    Expect(toolkit.Above(byte, 30) == worker.Above(byte, 30));
    Expect(toolkit.Below(byte, 30) == worker.Below(byte, 30));
  }
}

}  // namespace

int main() {
  TestTheTextsAgreeAtScaleOneAndTwo();
  TestTheTextsAgreeInTheShippedFonts();
  TestAScrolledPastTextAgrees();
  return check_status();
}
