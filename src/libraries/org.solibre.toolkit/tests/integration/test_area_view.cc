// Covers: file-tracking R40, R44
//
// What the toolkit keeps of an area's view: the shown size and the top
// paragraph as the worker's viewport says, and a press, named by a paragraph's
// start and a point within it, placed on the text by the layout the worker's
// theme makes: none before that layout is made, and again after a new theme.
#include "core/area_view.h"

#include <cstddef>
#include <optional>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "core/text_layouts.h"
#include "kit/unique_fd.h"
#include "scene/area_layout_lines.h"
#include "scene/text_rope.h"
#include "worker_fonts.h"

namespace {

using solibre::display::AreaLayoutLines;
using solibre::display::scene::TextRope;
using solibre::display::testing::kSampleBodyId;
using solibre::testing::Expect;
using solibre::toolkit::detail::AreaView;
using solibre::toolkit::detail::TextLayouts;
using solibre::toolkit::testing::WorkerLayout;
using Maker = solibre::toolkit::testing::WorkerMaker;

TextRope Rope(std::string_view text) {
  const auto made = TextRope::FromBytes(text);
  Expect(made.has_value());
  return made.value_or(TextRope());
}

void MakeLayout(TextLayouts &layouts, double scale) {
  layouts.SetScale(scale);
  layouts.OnTheme("theme", 1);
  layouts.OnFont(solibre::kit::UniqueFd());
}

void TestTheViewportIsWhatTheWorkerSaid() {
  Maker maker;
  TextLayouts layouts(maker);
  AreaView view(layouts, kSampleBodyId);
  view.SetViewport(300, 200, 15, 4);
  Expect(view.Width() == 300 && view.Height() == 200);
  Expect(view.TopParagraph() == 15 && view.TopY() == 4);
}

void TestNothingIsPlacedBeforeTheLayoutIsMade() {
  Maker maker;
  TextLayouts layouts(maker);
  AreaView view(layouts, kSampleBodyId);
  view.SetViewport(100, 100, 0, 0);
  const TextRope text = Rope("abc");
  Expect(!view.Top(text).has_value());
  Expect(!view.HasLayout());
}

void TestTheTopIsTheTopParagraphsTopAndTheYWithinIt() {
  Maker maker;
  TextLayouts layouts(maker);
  MakeLayout(layouts, 1.0);
  AreaView view(layouts, kSampleBodyId);
  const TextRope text = Rope("aaaa bbbb cccc\nxy");
  view.SetViewport(100, 100, 15, 3);

  WorkerLayout worker(1.0, 100);
  AreaLayoutLines lines(worker.area, text);
  Expect(view.Top(text) == lines.PlaceOf(15).top + 3);
  Expect(view.HasLayout());
}

void TestANewThemeMakesTheLayoutAnew() {
  Maker maker;
  TextLayouts layouts(maker);
  MakeLayout(layouts, 1.0);
  AreaView view(layouts, kSampleBodyId);
  view.SetViewport(100, 100, 0, 0);
  const TextRope text = Rope("aaaa bbbb cccc");
  const auto before = view.Lines(text);
  Expect(before != nullptr);
  const std::size_t before_at = before->BoundaryAt({.x = 95, .y = 1});
  MakeLayout(layouts, 2.0);
  const auto after = view.Lines(text);
  Expect(after != nullptr);
  // At twice the size the same point is over half the text.
  Expect(before_at > after->BoundaryAt({.x = 95, .y = 1}));
}

void TestTheEditorReadsTheLinesTheScaleAndTheShownHeight() {
  Maker maker;
  TextLayouts layouts(maker);
  AreaView view(layouts, kSampleBodyId);
  view.SetViewport(100, 80, 15, 3);
  const TextRope text = Rope("aaaa bbbb cccc\nxy");
  Expect(view.Lines(text) == nullptr);
  MakeLayout(layouts, 2.0);
  const auto lines = view.Lines(text);
  Expect(lines != nullptr);

  WorkerLayout worker(2.0, 100);
  AreaLayoutLines expected(worker.area, text);
  Expect(lines != nullptr && lines->BoundaryAt({.x = 12, .y = 5}) ==
                                 expected.BoundaryAt({.x = 12, .y = 5}));
  Expect(view.Scale() == 2.0 && view.ViewHeight() == 80);
  Expect(view.ViewTop(text) == expected.PlaceOf(15).top + 3);
}

}  // namespace

int main() {
  TestTheViewportIsWhatTheWorkerSaid();
  TestNothingIsPlacedBeforeTheLayoutIsMade();
  TestTheTopIsTheTopParagraphsTopAndTheYWithinIt();
  TestANewThemeMakesTheLayoutAnew();
  TestTheEditorReadsTheLinesTheScaleAndTheShownHeight();
  return check_status();
}
