// Covers: image-editor R20, R21, Definitions, New Image window
//
// The zoom's pixel under a place, the checkerboard, the canvas's pieces and
// the New Image window's sides.
#include "core/canvas.h"
#include "core/checker.h"
#include "core/new_size.h"
#include "core/zoom.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "tests/core/fakes.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::imageeditor::Canvas;
using solibre::imageeditor::Composite;
using solibre::imageeditor::ParseSide;
using solibre::imageeditor::PixelPoint;
using solibre::imageeditor::PixelRect;
using solibre::imageeditor::PointerPixel;
using solibre::imageeditor::Rgba;
using solibre::imageeditor::UnitsPerPixel;
using solibre::imageeditor::Zoom;
using solibre::imageeditor::testing::LimitedPixels;
using solibre::testing::Expect;

void TestThePointerPixelIsTheFloorOfThePlaceOverTheZoom() {
  Expect(PointerPixel(7, 9, Zoom::k100) == PixelPoint{7, 9});
  Expect(PointerPixel(7, 9, Zoom::k200) == PixelPoint{3, 4});
  Expect(PointerPixel(7, 9, Zoom::k400) == PixelPoint{1, 2});
  Expect(PointerPixel(7, 17, Zoom::k800) == PixelPoint{0, 2});
  Expect(PointerPixel(-1, -8, Zoom::k800) == PixelPoint{-1, -1});
  Expect(PointerPixel(-9, 0, Zoom::k800) == PixelPoint{-2, 0});
  Expect(UnitsPerPixel(Zoom::k800) == 8);
}

void TestAnOpaquePixelShowsItsColorAndAClearOneTheCheckerboard() {
  const Rgba red{255, 0, 0, 255};
  const Rgba clear{0, 0, 0, 0};
  Expect(Composite(3, 3, red, Zoom::k100) == 0xff0000);
  Expect(Composite(0, 0, clear, Zoom::k100) == 0xffffff);
  Expect(Composite(8, 0, clear, Zoom::k100) == 0xd0d0d0);
  Expect(Composite(0, 8, clear, Zoom::k100) == 0xd0d0d0);
  Expect(Composite(8, 8, clear, Zoom::k100) == 0xffffff);
  // At 200% a square is four pixels; at 800% one pixel.
  Expect(Composite(3, 0, clear, Zoom::k200) == 0xffffff);
  Expect(Composite(4, 0, clear, Zoom::k200) == 0xd0d0d0);
  Expect(Composite(1, 0, clear, Zoom::k800) == 0xd0d0d0);
}

void TestAHalfClearPixelBlendsOverItsSquare() {
  const Rgba half{0, 0, 0, 128};
  Expect(Composite(0, 0, half, Zoom::k100) == 0x7f7f7f);
}

void TestACanvasIsPiecesOf256AndCopiesAcrossThem() {
  LimitedPixels pixels;
  auto canvas = Canvas::Make(600, 300, Rgba{255, 255, 255, 255}, pixels);
  Expect(canvas.has_value());
  Expect(canvas->PieceColumns() == 3 && canvas->PieceRows() == 2);
  Expect(canvas->PieceRect(2) == PixelRect(512, 0, 88, 256));
  Expect(canvas->PieceRect(5) == PixelRect(512, 256, 88, 44));
  canvas->Set(300, 260, Rgba{1, 2, 3, 4});
  auto block = canvas->Copy(PixelRect{250, 250, 100, 20}, pixels);
  Expect(block.has_value());
  Expect((*block)[10 * 100 + 50] == Rgba(1, 2, 3, 4));
  canvas->Set(300, 260, Rgba{9, 9, 9, 9});
  canvas->Put(PixelRect{250, 250, 100, 20}, *block);
  Expect(canvas->At(300, 260) == Rgba(1, 2, 3, 4));
}

void TestASideIsWholeDigitsWithNoLeadingZeroWithinTheLimit() {
  Expect(ParseSide("800") == 800);
  Expect(ParseSide("1") == 1);
  Expect(ParseSide("4096") == 4096);
  Expect(!ParseSide("4097").has_value());
  Expect(!ParseSide("0").has_value());
  Expect(!ParseSide("0800").has_value());
  Expect(!ParseSide("").has_value());
  Expect(!ParseSide("8 0").has_value());
  Expect(!ParseSide("-8").has_value());
  Expect(!ParseSide("8.5").has_value());
  Expect(!ParseSide("99999").has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestThePointerPixelIsTheFloorOfThePlaceOverTheZoom();
  TestAnOpaquePixelShowsItsColorAndAClearOneTheCheckerboard();
  TestAHalfClearPixelBlendsOverItsSquare();
  TestACanvasIsPiecesOf256AndCopiesAcrossThem();
  TestASideIsWholeDigitsWithNoLeadingZeroWithinTheLimit();
  return check_status();
}
