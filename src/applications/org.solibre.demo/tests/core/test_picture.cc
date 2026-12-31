// Covers: canvas-slider R28
//
// The picture the Pointer area section draws on: its pieces, its lines and the
// pixel at a place of it at each zoom.
#include "core/picture.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::demo::Picture;
using solibre::demo::PicturePixel;
using solibre::testing::Expect;

void TestANewPictureIsFourWhitePieces() {
  const Picture picture;

  for (std::size_t index = 0; index < Picture::kPieces; ++index) {
    const auto piece = picture.Piece(index);
    Expect(piece.size() == 16000 &&
           std::ranges::count(piece, Picture::kWhite) == 16000);
  }
}

void TestAPlaceIsInThePixelItRoundsDownTo() {
  Expect(Picture::PixelAt(0, 0, 1) == PicturePixel{.x = 0, .y = 0});
  Expect(Picture::PixelAt(10.75, 3.99, 1) == PicturePixel{.x = 10, .y = 3});
}

void TestAZoomedPlaceIsInThePixelShownThere() {
  Expect(Picture::PixelAt(21, 15.5, 2) == PicturePixel{.x = 10, .y = 7});
  Expect(Picture::PixelAt(43.9, 4, 4) == PicturePixel{.x = 10, .y = 1});
  Expect(Picture::PixelAt(2559.5, 1599.5, 8) ==
         PicturePixel{.x = 319, .y = 199});
}

void TestAPlaceBeforeThePictureRoundsDownToo() {
  Expect(Picture::PixelAt(-0.5, -1, 1) == PicturePixel{.x = -1, .y = -1});
  Expect(Picture::PixelAt(-1.5, -16.25, 8) == PicturePixel{.x = -1, .y = -3});
}

/// Whether the pixel (`x`, `y`) of the whole picture is black.
bool Black(const Picture &picture, int x, int y) {
  const int piece = (y / Picture::kPieceHeight * Picture::kColumns) +
                    (x / Picture::kPieceWidth);
  const int at = (y % Picture::kPieceHeight * Picture::kPieceWidth) +
                 (x % Picture::kPieceWidth);
  return picture.Piece(static_cast<std::size_t>(
             piece))[static_cast<std::size_t>(at)] == Picture::kBlack;
}

/// How many pixels of the picture are black.
std::ptrdiff_t Blacks(const Picture &picture) {
  std::ptrdiff_t count = 0;
  for (std::size_t index = 0; index < Picture::kPieces; ++index) {
    count += std::ranges::count(picture.Piece(index), Picture::kBlack);
  }
  return count;
}

void TestALineFromAPlaceToItselfIsOnePixel() {
  Picture picture;

  const auto changed = picture.Line({.x = 10, .y = 20}, {.x = 10, .y = 20});

  Expect(changed == std::vector<std::size_t>{0});
  Expect(Black(picture, 10, 20));
  Expect(Blacks(picture) == 1);
}

void TestALineJoinsItsEndsOnePixelWide() {
  Picture picture;

  picture.Line({.x = 6, .y = 4}, {.x = 0, .y = 1});

  Expect(Black(picture, 0, 1));
  Expect(Black(picture, 6, 4));
  // One pixel in each of the columns from one end to the other.
  Expect(Blacks(picture) == 7);
}

void TestALineAcrossPieceEdgesGivesEachPieceItChangedOnce() {
  Picture picture;

  Expect(picture.Line({.x = 150, .y = 50}, {.x = 170, .y = 50}) ==
         (std::vector<std::size_t>{0, 1}));
  Expect(picture.Line({.x = 10, .y = 190}, {.x = 10, .y = 90}) ==
         (std::vector<std::size_t>{0, 2}));
  Expect(Black(picture, 159, 50));
  Expect(Black(picture, 160, 50));
  Expect(Black(picture, 10, 99));
  Expect(Black(picture, 10, 100));
}

void TestALineWithAnEndOutsideDrawsOnlyWhatIsInside() {
  Picture picture;

  Expect(picture.Line({.x = 317, .y = 199}, {.x = 400, .y = 199}) ==
         std::vector<std::size_t>{3});
  Expect(Blacks(picture) == 3);
  Expect(picture.Line({.x = -5, .y = 0}, {.x = 1, .y = 0}) ==
         std::vector<std::size_t>{0});
  Expect(Blacks(picture) == 5);
}

void TestALineWithBothEndsOutsideDrawsWhereItCrosses() {
  Picture picture;

  Expect(picture.Line({.x = -10, .y = 10}, {.x = 330, .y = 10}) ==
         (std::vector<std::size_t>{0, 1}));
  Expect(Blacks(picture) == 320);
  Expect(picture.Line({.x = -3, .y = -8}, {.x = 50, .y = -1}).empty());
  Expect(Blacks(picture) == 320);
}

}  // namespace

int main() {
  TestALineFromAPlaceToItselfIsOnePixel();
  TestALineJoinsItsEndsOnePixelWide();
  TestALineAcrossPieceEdgesGivesEachPieceItChangedOnce();
  TestALineWithAnEndOutsideDrawsOnlyWhatIsInside();
  TestALineWithBothEndsOutsideDrawsWhereItCrosses();
  TestAPlaceIsInThePixelItRoundsDownTo();
  TestAZoomedPlaceIsInThePixelShownThere();
  TestAPlaceBeforeThePictureRoundsDownToo();
  TestANewPictureIsFourWhitePieces();
  return check_status();
}
