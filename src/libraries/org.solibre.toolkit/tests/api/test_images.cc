// Covers: desktop R37, R41, R42, R51, toolkit-demo R51, R54; file-libraries
// R31, R32
//
// An image with pixels of an alpha mode, and an image of an icon of the app's
// bundle, shown from the raster the scale needs and again at each change of
// scale, over a fake worker.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/app_icon.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/image.h"
#include "solibre/toolkit/stock_icon.h"
#include "solibre/toolkit/types.h"

// The numbers are the icon sizes and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Alpha;
using solibre::toolkit::AppIcon;
using solibre::toolkit::Box;
using solibre::toolkit::Error;
using solibre::toolkit::Length;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::Image;
using solibre::toolkit::StockIcon;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The pixels of a raster `side` across.
constexpr std::size_t Square(std::size_t side) { return side * side; }

// The worker's environment at `scale` in 256ths.
app::Environment At(std::uint32_t scale) {
  return app::Environment{.scale = scale,
                          .width = 1280,
                          .height = 720,
                          .desktop = false,
                          .bundle = ""};
}

// An image of the harness's app, whose pixels the platform can seal.
Image &PixelImage(Harness &harness) {
  harness.Platform().SealPixels(true);
  return ContentOf<Image>(harness, std::ref(harness.App()));
}

// The same, with the icon "app" of "/b.app" 16 units across to show.
Image &IconImage(Harness &harness) {
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  return PixelImage(harness);
}

constexpr std::uint32_t kStraightPixel = 0x80FF0000U;
constexpr std::uint32_t kPremultipliedPixel = 0x80800000U;

// Covers: desktop R41, R51: opaque pixels go with `alpha` false as they are.
void TestOpaquePixelsAreSentWithAlphaFalse() {
  Harness harness;
  Image &image = PixelImage(harness);
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};

  Expect(image.SetPixels(pixels, 1, 1).has_value());
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1 && !surfaces.at(0).alpha);
  Expect(harness.Platform().Sealed().at(0).at(0) == kStraightPixel);
}

// Sets one pixel in `mode`, runs a turn, and expects one surface sent with
// `alpha` true, whose pixel sealed is `sealed`.
void ExpectAnAlphaPixelSealedAs(Alpha mode, std::uint32_t pixel,
                                std::uint32_t sealed) {
  Harness harness;
  Image &image = PixelImage(harness);
  const std::array<std::uint32_t, 1> pixels{pixel};

  Expect(image.SetPixels(pixels, 1, 1, mode).has_value());
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1 && surfaces.at(0).alpha);
  Expect(harness.Platform().Sealed().at(0).at(0) == sealed);
}

// Covers: desktop R41, R51: straight pixels are premultiplied before they are
// sealed, and sent with `alpha` true.
void TestStraightPixelsAreSentPremultipliedWithAlphaTrue() {
  ExpectAnAlphaPixelSealedAs(Alpha::kStraight, kStraightPixel,
                             kPremultipliedPixel);
}

// Covers: desktop R41, R51: premultiplied pixels are sent as they are, with
// `alpha` true.
void TestPremultipliedPixelsAreSentAsTheyAreWithAlphaTrue() {
  ExpectAnAlphaPixelSealedAs(Alpha::kPremultiplied, kPremultipliedPixel,
                             kPremultipliedPixel);
}

// Runs a turn and a replay, and gives the surfaces sent.
std::vector<app::SetSurfaceOut> RunWithAReplay(Harness &harness) {
  Expect(harness.Run({Messages(), Messages(app::Session{2})}) == 1);
  return SentOf<app::SetSurfaceOut>(harness.Platform());
}

// Covers: desktop R41, toolkit-demo R54: a replay sends the same alpha again.
void TestAReplayKeepsTheAlpha() {
  Harness harness;
  Image &image = PixelImage(harness);
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};
  Expect(image.SetPixels(pixels, 1, 1, Alpha::kStraight).has_value());

  const auto surfaces = RunWithAReplay(harness);

  Expect(surfaces.size() == 2 && surfaces.at(1).alpha);
}

// Covers: toolkit-demo R51, R54: an image is sealed, sent with its pixels and
// sent again by a replay.
void TestAnImageIsSealedSentWithItsPixelsAndSentAgainByAReplay() {
  Harness harness;
  Image &image = PixelImage(harness);
  const std::array<std::uint32_t, 6> pixels{1, 2, 3, 4, 5, 6};
  Expect(image.SetPixels(pixels, 3, 2).has_value());

  const auto surfaces = RunWithAReplay(harness);

  Expect(surfaces.size() == 2);
  Expect(surfaces.at(0).pixel_width == 3 && surfaces.at(0).pixel_height == 2);
  Expect(surfaces.at(0).item.role == "image");
  Expect(harness.Platform().SentWithPixels() == 2);
}

// Covers: canvas-slider R26: resizing image pieces sends none of their pixels,
// and changing one piece's sends no other's.
void TestOnlyAChangedImagePiecesPixelsAreSentAgain() {
  Harness harness;
  harness.Platform().SealPixels(true);
  Box &box = ContentOf<Box>(harness);
  Image &first = box.Add(std::make_unique<Image>(harness.App())).value();
  Image &second = box.Add(std::make_unique<Image>(harness.App())).value();
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};
  Expect(first.SetPixels(pixels, 1, 1).has_value());
  Expect(second.SetPixels(pixels, 1, 1).has_value());
  harness.App().OnEnvironment(
      [&](const solibre::toolkit::Environment &environment) {
        if (environment.scale == 2.0) {
          Expect(first.SetWidth(Length::Units(8)).has_value());
          Expect(second.SetWidth(Length::Units(8)).has_value());
        }
        if (environment.scale == 3.0) {
          Expect(second.SetPixels(pixels, 1, 1).has_value());
        }
      });

  Expect(harness.Run({Messages(At(512)), Messages(At(768))}) == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 5);
  Expect(surfaces.at(2).pixels.bytes == 0 && surfaces.at(3).pixels.bytes == 0);
  Expect(surfaces.at(4).pixels.bytes == 4);
  Expect(harness.Platform().SentWithPixels() == 3);
}

// Covers: toolkit-demo R51: an image whose pixels cannot be sealed, or whose
// app is not connected, is refused.
void TestAnImageThatCannotBeSealedOrIsNotConnectedIsRefused() {
  Harness harness;
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  const std::array<std::uint32_t, 6> pixels{};

  // The fake platform's sealer is told to refuse.
  Expect(Is(image.SetPixels(pixels, 3, 2), Error::kOutOfRange));

  solibre::toolkit::Application unconnected;
  Image lonely(unconnected);
  Expect(Is(lonely.SetPixels(pixels, 3, 2), Error::kNotConnected));

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::SetSurfaceOut>() == 0);
}

// Covers: desktop R37, R42: an icon shows its raster for the scale, `size`
// units across.
void TestAnIconShowsTheRasterForTheScaleAtItsSize() {
  Harness harness;
  Image &image = IconImage(harness);

  Expect(image.SetIcon("/b.app", "app", 16).has_value());
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1);
  Expect(surfaces.at(0).pixel_width == 16 && surfaces.at(0).pixel_height == 16);
  Expect(surfaces.at(0).alpha);
  Expect(surfaces.at(0).item.width == 16 && surfaces.at(0).item.height == 16);
  Expect(harness.Platform().Sealed().at(0).size() == Square(16));
  Expect(harness.Platform().Sealed().at(0).at(0) == kPremultipliedPixel);
}

// Covers: desktop R42, R51: the icon is shown again at each `environment`, from
// the 1x raster up to a scale of 1 and the 2x one above it.
void TestAnIconIsShownAgainAtEachChangeOfScale() {
  Harness harness;
  Image &image = IconImage(harness);
  Expect(image.SetIcon("/b.app", "app", 16).has_value());

  Expect(harness.Run(
             {Messages(At(384)), Messages(At(512)), Messages(At(256))}) == 1);

  // The 2x raster at 1.5 and again at 2 is shown once.
  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 3);
  Expect(surfaces.at(0).pixel_width == 16);
  Expect(surfaces.at(1).pixel_width == 32);
  Expect(surfaces.at(2).pixel_width == 16);
  // The rasters were read once, at the call.
  Expect(harness.Platform().icons.reads.size() == 2);
}

// Covers: desktop R37: an icon of a scale already known is shown at the call.
void TestAnIconIsShownFromTheScaleTheApplicationAlreadyHas() {
  Harness harness;
  Image &image = IconImage(harness);
  Expect(harness.Run({Messages(At(512))}) == 1);
  harness.Platform().ClearSent();
  Expect(harness.App().Scale() == 2.0);

  Expect(image.SetIcon("/b.app", "app", 16).has_value());

  Expect(harness.Platform().Sealed().back().size() == Square(32));
}

// Covers: desktop R37: an icon that cannot be read changes nothing: the image
// keeps what it showed.
void TestAnIconThatCannotBeReadChangesNothing() {
  Harness harness;
  Image &image = IconImage(harness);
  Expect(image.SetIcon("/b.app", "app", 16).has_value());
  const std::size_t sealed = harness.Platform().Sealed().size();

  Expect(Is(image.SetIcon("/b.app", "missing", 16), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 0), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 49), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 8), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "../app", 16), Error::kIconUnreadable));
  Expect(harness.Platform().Sealed().size() == sealed);

  // The first icon is still the one shown again at a new scale.
  Expect(harness.Run({Messages(At(512))}) == 1);
  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.back().pixel_width == 32);
}

// Covers: desktop R37: an icon needs a connected application.
void TestAnIconOfAnApplicationNotConnectedIsNotConnected() {
  solibre::toolkit::Application unconnected;
  Image lonely(unconnected);

  Expect(Is(lonely.SetIcon("/b.app", "app", 16), Error::kNotConnected));
}

// Covers: desktop R37: an app icon shows the bundle's own icon, and the
// toolkit's generic one when its name is empty or the bundle has no such icon.
void TestAnAppIconFallsBackToTheGenericOneWhenItsOwnIsNotThere() {
  constexpr std::uint32_t kOwn = 0xFF112233;
  constexpr std::uint32_t kGeneric = 0xFF445566;
  const auto shown = [](const std::string &icon) {
    Harness harness;
    harness.Platform().SealPixels(true);
    harness.Platform().icons.AddIcon("/b.app", "own", 48, kOwn);
    harness.Platform().icons.AddIcon("/toolkit", "app", 48, kGeneric);
    (void)ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app", icon,
                             16);
    Expect(harness.Run() == 1);
    const auto &sealed = harness.Platform().Sealed();
    return sealed.empty() ? 0U : sealed.back().at(0);
  };

  Expect(shown("own") == kOwn);
  Expect(shown("missing") == kGeneric);
  Expect(shown("") == kGeneric);
}

// Covers: desktop R37: an app icon of an application not connected shows
// nothing, as an image does.
void TestAnAppIconOfAnApplicationNotConnectedShowsNothing() {
  solibre::toolkit::Application unconnected;
  const AppIcon lonely(unconnected, "/b.app", "", 16);
  const AppIcon named(unconnected, "/b.app", "app", 16);

  Expect(lonely.Size() == 16 && named.Size() == 16);
}

// Covers: desktop R37 (D24): two images of one icon read its files once.
void TestTwoImagesOfOneIconReadItsFilesOnce() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image first(harness.App());
  Image second(harness.App());

  Expect(first.SetIcon("/b.app", "app", 16).has_value());
  Expect(second.SetIcon("/b.app", "app", 16).has_value());

  Expect(harness.Platform().icons.reads.size() == 2);
}

// Covers: desktop R37: an image that has gone is not shown again.
void TestAnImageThatHasGoneIsNotShownAgain() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  auto image = std::make_unique<Image>(harness.App());
  Expect(image->SetIcon("/b.app", "app", 16).has_value());
  const std::size_t sealed = harness.Platform().Sealed().size();
  image.reset();

  Expect(harness.Run({Messages(At(512))}) == 1);

  Expect(harness.Platform().Sealed().size() == sealed);
}

// Covers: desktop R37, R42: an icon handler that makes an image is not
// disturbed by the images the new scale shows again.
void TestAnEnvironmentHandlerMayMakeAnImageAtTheNewScale() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image first(harness.App());
  Expect(first.SetIcon("/b.app", "app", 16).has_value());
  std::unique_ptr<Image> made;
  harness.App().OnEnvironment([&](const solibre::toolkit::Environment &) {
    made = std::make_unique<Image>(harness.App());
    Expect(made->SetIcon("/b.app", "app", 16).has_value());
  });

  Expect(harness.Run({Messages(At(512))}) == 1);

  Expect(made != nullptr);
  // The image the handler made is sealed at the scale it found.
  Expect(harness.Platform().Sealed().back().size() == Square(32));
}

// Covers: file-libraries R31: a stock icon shows the theme's raster for the
// scale, `size` units across, and again at each change of scale.
void TestAStockIconIsShownFromTheThemeAndAgainAtEachScale() {
  Harness harness;
  harness.Platform().icons.AddThemeIcon("/theme", "folder", 16);
  Image &image = PixelImage(harness);

  Expect(image.SetStockIcon(StockIcon::kFolder, 16).has_value());
  Expect(harness.Run({Messages(At(384))}) == 1);

  const auto drawn = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(drawn.size() == 2);
  if (drawn.size() == 2) {
    Expect(drawn.at(0).pixel_width == 16 && drawn.at(0).alpha);
    Expect(drawn.at(0).item.width == 16);
    Expect(drawn.at(1).pixel_width == 32);
  }
  Expect(harness.Platform().Sealed().at(0).at(0) == kPremultipliedPixel);
}

// Covers: file-libraries R31, R32: an icon the theme lacks comes from the
// default theme; one neither has is unreadable and changes nothing.
void TestAStockIconFallsBackToTheDefaultThemeAndMayBeUnreadable() {
  Harness harness;
  harness.Platform().icons.AddThemeIcon("/default-theme", "trash", 16);
  Image &image = PixelImage(harness);

  Expect(image.SetStockIcon(StockIcon::kTrash, 16).has_value());
  const std::size_t sealed = harness.Platform().Sealed().size();
  Expect(Is(image.SetStockIcon(StockIcon::kPdf, 16), Error::kIconUnreadable));
  Expect(Is(image.SetStockIcon(StockIcon::kTrash, 49), Error::kIconUnreadable));

  Expect(harness.Platform().Sealed().size() == sealed);
}

// Covers: file-libraries R31: a stock icon needs a connected application.
void TestAStockIconOfAnApplicationNotConnectedIsNotConnected() {
  solibre::toolkit::Application unconnected;
  Image lonely(unconnected);

  Expect(Is(lonely.SetStockIcon(StockIcon::kFolder, 16), Error::kNotConnected));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAnImageIsSealedSentWithItsPixelsAndSentAgainByAReplay();
  TestOnlyAChangedImagePiecesPixelsAreSentAgain();
  TestAnImageThatCannotBeSealedOrIsNotConnectedIsRefused();
  TestOpaquePixelsAreSentWithAlphaFalse();
  TestStraightPixelsAreSentPremultipliedWithAlphaTrue();
  TestPremultipliedPixelsAreSentAsTheyAreWithAlphaTrue();
  TestAReplayKeepsTheAlpha();
  TestAnIconShowsTheRasterForTheScaleAtItsSize();
  TestAnIconIsShownAgainAtEachChangeOfScale();
  TestAnIconIsShownFromTheScaleTheApplicationAlreadyHas();
  TestAnIconThatCannotBeReadChangesNothing();
  TestAnIconOfAnApplicationNotConnectedIsNotConnected();
  TestAnAppIconFallsBackToTheGenericOneWhenItsOwnIsNotThere();
  TestAnAppIconOfAnApplicationNotConnectedShowsNothing();
  TestTwoImagesOfOneIconReadItsFilesOnce();
  TestAnImageThatHasGoneIsNotShownAgain();
  TestAnEnvironmentHandlerMayMakeAnImageAtTheNewScale();
  TestAStockIconIsShownFromTheThemeAndAgainAtEachScale();
  TestAStockIconFallsBackToTheDefaultThemeAndMayBeUnreadable();
  TestAStockIconOfAnApplicationNotConnectedIsNotConnected();
  return check_status();
}
