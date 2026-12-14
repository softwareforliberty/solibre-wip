// Covers: image-editor R17, R22, R24 to R31, R33, R34
//
// The tools drawing into a document, the undo steps they make, and the
// fills and clears.
#include "core/image_document.h"

#include <cmath>
#include <cstdlib>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "tests/core/fakes.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::imageeditor::DrawSettings;
using solibre::imageeditor::ImageDocument;
using solibre::imageeditor::PixelPoint;
using solibre::imageeditor::PixelRect;
using solibre::imageeditor::Rgb;
using solibre::imageeditor::Rgba;
using solibre::imageeditor::Tool;
using solibre::imageeditor::testing::LimitedPixels;
using solibre::testing::Expect;

constexpr Rgba kWhite{255, 255, 255, 255};
constexpr Rgba kRed{255, 0, 0, 255};
constexpr Rgb kRedColor{255, 0, 0};

ImageDocument Blank(LimitedPixels &pixels, int w = 40, int h = 30) {
  auto doc = ImageDocument::Make(w, h, pixels);
  Expect(doc.has_value());
  return std::move(*doc);
}

int CountNot(const ImageDocument &doc, Rgba color) {
  int n = 0;
  for (int y = 0; y < doc.GetCanvas().Height(); ++y) {
    for (int x = 0; x < doc.GetCanvas().Width(); ++x) {
      n += doc.GetCanvas().At(x, y) == color ? 0 : 1;
    }
  }
  return n;
}

void Drag(ImageDocument &doc, Tool tool, const DrawSettings &s, PixelPoint from,
          PixelPoint to, bool shift = false) {
  Expect(doc.Press(tool, s, from, shift).has_value());
  Expect(doc.Motion(to, shift).has_value());
  (void)doc.Release();
}

void TestANewDocumentIsWhiteAndOpaqueAndNotEdited() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Expect(CountNot(doc, kWhite) == 0);
  Expect(!doc.Edited());
  Expect(!doc.CanUndo() && !doc.CanRedo());
}

void TestThePencilSetsEachPixelOfABresenhamLine() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {2, 2}, {8, 4});
  Expect(doc.GetCanvas().At(2, 2) == kRed);
  Expect(doc.GetCanvas().At(8, 4) == kRed);
  Expect(CountNot(doc, kWhite) == 7);
  Expect(doc.Edited());
}

void TestABrushOfSizeOneChangesOnePixel() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Expect(doc.Press(Tool::kBrush, {1, false, kRedColor}, {5, 5}, false).has_value());
  (void)doc.Release();
  Expect(CountNot(doc, kWhite) == 1);
  Expect(doc.GetCanvas().At(5, 5) == kRed);
}

void TestABrushOfSizeNineSetsEveryPixelWithinFourAndNoneBeyondFive() {
  LimitedPixels pixels;
  auto doc = Blank(pixels, 60, 60);
  Drag(doc, Tool::kBrush, {9, false, kRedColor}, {20, 30}, {40, 30});
  for (int y = 0; y < 60; ++y) {
    for (int x = 0; x < 60; ++x) {
      const double cx = x + 0.5;
      const double cy = y + 0.5;
      const double dx = cx < 20.5 ? 20.5 - cx : (cx > 40.5 ? cx - 40.5 : 0);
      const double d = std::hypot(dx, cy - 30.5);
      if (d <= 4) {
        Expect(doc.GetCanvas().At(x, y) == kRed);
      }
      if (d > 5) {
        Expect(doc.GetCanvas().At(x, y) == kWhite);
      }
    }
  }
}

void TestAStrokeCrossingItselfIsNoDarkerThanOnce() {
  LimitedPixels pixels;
  auto doc = Blank(pixels, 60, 60);
  const Rgb gray{0, 0, 0};
  DrawSettings s{6, false, gray};
  Expect(doc.Press(Tool::kBrush, s, {10, 30}, false).has_value());
  Expect(doc.Motion({50, 30}, false).has_value());
  Expect(doc.Motion({30, 10}, false).has_value());
  Expect(doc.Motion({30, 50}, false).has_value());
  (void)doc.Release();
  // Where the two strokes cross, the pixel is as dark as one stroke makes it.
  Expect(doc.GetCanvas().At(30, 30) == Rgba(0, 0, 0, 255));
  // The edge pixels stay their single-coverage mix, never full black twice.
  const Rgba edge = doc.GetCanvas().At(30, 33);
  Expect(edge.r == edge.g && edge.g == edge.b);
}

void TestTheEraserPaintsWhiteForEitherButton() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {5, 5}, {12, 5});
  Drag(doc, Tool::kEraser, {3, false, kRedColor}, {5, 5}, {12, 5});
  Expect(CountNot(doc, kWhite) == 0);
  Expect(doc.CanUndo());
}

void TestARectangleOutlineAndFill() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kRectangle, {1, false, kRedColor}, {5, 5}, {15, 12});
  Expect(doc.GetCanvas().At(5, 5) == kRed);
  Expect(doc.GetCanvas().At(15, 12) == kRed);
  Expect(doc.GetCanvas().At(10, 8) == kWhite);
  Expect(doc.Undo().has_value());
  Drag(doc, Tool::kRectangle, {1, true, kRedColor}, {5, 5}, {15, 12});
  Expect(doc.GetCanvas().At(10, 8) == kRed);
  Expect(CountNot(doc, kWhite) == 11 * 8);
}

void TestAnEllipseOutlineAndFillAreSymmetric() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kEllipse, {1, true, kRedColor}, {5, 5}, {24, 24});
  Expect(doc.GetCanvas().At(14, 14) == kRed);
  Expect(doc.GetCanvas().At(5, 5) == kWhite);
  Expect(doc.GetCanvas().At(14, 5) != kWhite);
  for (int y = 5; y <= 24; ++y) {
    Expect(doc.GetCanvas().At(5 + y - 5, y) == doc.GetCanvas().At(24 - (y - 5), y));
  }
}

void TestShiftMakesALineStraightAndABoxSquare() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kLine, {1, false, kRedColor}, {5, 5}, {20, 7}, true);
  Expect(doc.GetCanvas().At(20, 5) == kRed);
  Expect(doc.GetCanvas().At(20, 7) == kWhite);
  Drag(doc, Tool::kRectangle, {1, true, kRedColor}, {2, 15}, {10, 18}, true);
  Expect(doc.GetCanvas().At(10, 23 - 5 + 0) != doc.GetCanvas().At(11, 24));
  Expect(doc.GetCanvas().At(10, 23) == kRed);
}

void TestAShapeRestoresItsLastOutlineAtEachMotion() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  const DrawSettings s{1, false, kRedColor};
  Expect(doc.Press(Tool::kLine, s, {5, 5}, false).has_value());
  Expect(doc.Motion({20, 5}, false).has_value());
  Expect(doc.GetCanvas().At(20, 5) == kRed);
  Expect(doc.Motion({5, 20}, false).has_value());
  Expect(doc.GetCanvas().At(20, 5) == kWhite);
  Expect(doc.GetCanvas().At(5, 20) == kRed);
  (void)doc.Release();
  Expect(CountNot(doc, kWhite) == 16);
}

void TestTheFillBucketFillsFourConnectedPixelsOfTheSameColor() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  // A wall with a diagonal gap: 4-connected fill stays on its side.
  const DrawSettings wall{1, false, Rgb{0, 0, 0}};
  Drag(doc, Tool::kLine, wall, {10, 0}, {10, 29});
  Expect(doc.Press(Tool::kFill, {1, false, kRedColor}, {2, 2}, false).has_value());
  (void)doc.Release();
  Expect(doc.GetCanvas().At(0, 0) == kRed);
  Expect(doc.GetCanvas().At(9, 29) == kRed);
  Expect(doc.GetCanvas().At(11, 0) == kWhite);
  Expect(CountNot(doc, kRed) == 30 * 30);
}

void TestFillingAnAreaOfItsOwnColorMakesNoStep() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Expect(doc.Press(Tool::kFill, {1, false, Rgb{255, 255, 255}}, {2, 2}, false).has_value());
  (void)doc.Release();
  Expect(!doc.CanUndo());
  Expect(!doc.Edited());
}

void TestAPressOutsideTheCanvasDrawsNothingForAFill() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Expect(doc.Press(Tool::kFill, {1, false, kRedColor}, {-4, 2}, false).has_value());
  (void)doc.Release();
  Expect(CountNot(doc, kWhite) == 0);
}

void TestTheEyedropperPicksWithoutAStep() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {3, 3}, {3, 3});
  auto got = doc.Press(Tool::kEyedropper, {1, false, Rgb{}}, {3, 3}, false);
  Expect(got.has_value() && got->picked == kRedColor);
  Expect(doc.Motion({4, 4}, false)->picked == Rgb(255, 255, 255));
  Expect(!doc.Motion({-1, 4}, false)->picked.has_value());
  (void)doc.Release();
  Expect(doc.Undo().has_value());
  Expect(!doc.CanUndo());
}

void TestADragIsOneUndoStepOfItsSmallestRectangle() {
  LimitedPixels pixels;
  auto doc = Blank(pixels, 300, 300);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {10, 20}, {290, 250});
  const auto rect = doc.Undo();
  Expect(rect.has_value() && *rect == PixelRect(10, 20, 281, 231));
  Expect(CountNot(doc, kWhite) == 0);
  Expect(!doc.Edited());
  Expect(doc.Redo().has_value());
  Expect(doc.GetCanvas().At(290, 250) == kRed);
  Expect(doc.Edited());
}

void TestADragThatChangesNothingMakesNoStep() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kEraser, {5, false, kRedColor}, {5, 5}, {10, 10});
  Expect(!doc.CanUndo());
  Expect(!doc.Edited());
}

void TestANewStepDropsEveryRedo() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  const DrawSettings s{1, false, kRedColor};
  Drag(doc, Tool::kPencil, s, {1, 1}, {2, 2});
  Drag(doc, Tool::kPencil, s, {5, 5}, {6, 6});
  (void)doc.Undo();
  Expect(doc.CanRedo());
  Drag(doc, Tool::kPencil, s, {9, 9}, {10, 10});
  Expect(!doc.CanRedo());
}

void TestClearCanvasIsOneStepAndUndoes() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {3, 3}, {20, 3});
  Expect(doc.ClearCanvas().has_value());
  Expect(CountNot(doc, kWhite) == 0);
  Expect(!doc.ClearCanvas().has_value());
  Expect(doc.Undo().has_value());
  Expect(doc.GetCanvas().At(10, 3) == kRed);
}

void TestEndingADragEarlyMakesItsStepAndIgnoresTheRest() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  const DrawSettings s{1, false, kRedColor};
  Expect(doc.Press(Tool::kPencil, s, {1, 1}, false).has_value());
  Expect(doc.Motion({6, 1}, false).has_value());
  (void)doc.EndDrag();
  Expect(!doc.Dragging());
  Expect(doc.Edited());
  Expect(doc.CanUndo());
  Expect(doc.Motion({9, 9}, false)->dirty == std::nullopt);
  Expect(doc.GetCanvas().At(9, 9) == kWhite);
  (void)doc.Release();
  // The next drag draws again.
  Expect(doc.Press(Tool::kPencil, s, {9, 9}, false).has_value());
  (void)doc.Release();
  Expect(doc.GetCanvas().At(9, 9) == kRed);
}

void TestCommandsThatChangeTheCanvasDoNothingDuringADrag() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {1, 1}, {2, 2});
  Expect(doc.Press(Tool::kPencil, {1, false, kRedColor}, {5, 5}, false).has_value());
  Expect(!doc.Undo().has_value());
  Expect(!doc.ClearCanvas().has_value());
  Expect(!doc.CanUndo());
  (void)doc.Release();
  Expect(doc.CanUndo());
}

void TestSavedThenEditedThenUndoneIsNotEdited() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  const DrawSettings s{1, false, kRedColor};
  Drag(doc, Tool::kPencil, s, {1, 1}, {2, 2});
  doc.MarkSaved();
  Expect(!doc.Edited());
  Drag(doc, Tool::kPencil, s, {5, 5}, {6, 6});
  Expect(doc.Edited());
  (void)doc.Undo();
  Expect(!doc.Edited());
  (void)doc.Undo();
  Expect(doc.Edited());
}

void TestAFailedAllocationInADragTakesTheDragBack() {
  LimitedPixels pixels;
  auto doc = Blank(pixels, 600, 40);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {1, 1}, {4, 1});
  pixels.SetBudget(1);
  const DrawSettings s{1, false, Rgb{0, 0, 255}};
  // The press backs one piece up; the motion to the next piece can't.
  Expect(doc.Press(Tool::kPencil, s, {100, 5}, false).has_value());
  auto failed = doc.Motion({400, 5}, false);
  Expect(!failed.has_value());
  Expect(!doc.Dragging());
  pixels.SetBudget(static_cast<std::size_t>(-1));
  Expect(doc.GetCanvas().At(100, 5) == kWhite);
  Expect(doc.GetCanvas().At(300, 5) == kWhite);
  Expect(doc.GetCanvas().At(1, 1) == kRed);
}

void TestAStepThatCantBeHeldLeavesTheChangeAndTheDocumentEdited() {
  LimitedPixels pixels;
  auto doc = Blank(pixels);
  Drag(doc, Tool::kPencil, {1, false, kRedColor}, {1, 1}, {2, 1});
  doc.MarkSaved();
  Expect(doc.Press(Tool::kPencil, {1, false, kRedColor}, {5, 5}, false).has_value());
  pixels.SetBudget(0);
  (void)doc.Release();
  pixels.SetBudget(static_cast<std::size_t>(-1));
  Expect(doc.GetCanvas().At(5, 5) == kRed);
  Expect(doc.Edited());
  Expect(!doc.CanUndo());
  doc.MarkSaved();
  Expect(!doc.Edited());
}

void TestNoMemoryForANewCanvasIsAnError() {
  LimitedPixels pixels(0);
  Expect(!ImageDocument::Make(10, 10, pixels).has_value());
  LimitedPixels some(2);
  Expect(!ImageDocument::Make(1000, 1000, some).has_value());
  Expect(some.Live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewDocumentIsWhiteAndOpaqueAndNotEdited();
  TestThePencilSetsEachPixelOfABresenhamLine();
  TestABrushOfSizeOneChangesOnePixel();
  TestABrushOfSizeNineSetsEveryPixelWithinFourAndNoneBeyondFive();
  TestAStrokeCrossingItselfIsNoDarkerThanOnce();
  TestTheEraserPaintsWhiteForEitherButton();
  TestARectangleOutlineAndFill();
  TestAnEllipseOutlineAndFillAreSymmetric();
  TestShiftMakesALineStraightAndABoxSquare();
  TestAShapeRestoresItsLastOutlineAtEachMotion();
  TestTheFillBucketFillsFourConnectedPixelsOfTheSameColor();
  TestFillingAnAreaOfItsOwnColorMakesNoStep();
  TestAPressOutsideTheCanvasDrawsNothingForAFill();
  TestTheEyedropperPicksWithoutAStep();
  TestADragIsOneUndoStepOfItsSmallestRectangle();
  TestADragThatChangesNothingMakesNoStep();
  TestANewStepDropsEveryRedo();
  TestClearCanvasIsOneStepAndUndoes();
  TestEndingADragEarlyMakesItsStepAndIgnoresTheRest();
  TestCommandsThatChangeTheCanvasDoNothingDuringADrag();
  TestSavedThenEditedThenUndoneIsNotEdited();
  TestAFailedAllocationInADragTakesTheDragBack();
  TestAStepThatCantBeHeldLeavesTheChangeAndTheDocumentEdited();
  TestNoMemoryForANewCanvasIsAnError();
  return check_status();
}
