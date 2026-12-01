// Covers: desktop R37, R41, R42, R51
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

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/image.h"
#include "solibre/toolkit/types.h"

// The numbers are the icon sizes and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Alpha;
using solibre::toolkit::Error;
using solibre::toolkit::Image;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

// The pixels of a raster `side` across.
constexpr std::size_t Square(std::size_t side) { return side * side; }

// The worker's environment at `scale` in 256ths.
app::Environment At(std::uint32_t scale) {
  return app::Environment{scale, 1280, 720, false, ""};
}

constexpr std::uint32_t kStraightPixel = 0x80FF0000U;
constexpr std::uint32_t kPremultipliedPixel = 0x80800000U;

// Covers: desktop R41, R51: opaque pixels go with `alpha` false as they are.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestOpaquePixelsAreSentWithAlphaFalse() {
  Harness harness;
  harness.Platform().SealPixels(true);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};

  Expect(image.SetPixels(pixels, 1, 1).has_value());
  // jscpd:ignore-end
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1 && !surfaces.at(0).alpha);
  Expect(harness.Platform().Sealed().at(0).at(0) == kStraightPixel);
}

// Covers: desktop R41, R51: straight pixels are premultiplied before they are
// sealed, and sent with `alpha` true.
void TestStraightPixelsAreSentPremultipliedWithAlphaTrue() {
  Harness harness;
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  harness.Platform().SealPixels(true);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};

  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  Expect(image.SetPixels(pixels, 1, 1, Alpha::kStraight).has_value());
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1 && surfaces.at(0).alpha);
  Expect(harness.Platform().Sealed().at(0).at(0) == kPremultipliedPixel);
}
// jscpd:ignore-end

// Covers: desktop R41, R51: premultiplied pixels are sent as they are, with
// `alpha` true.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestPremultipliedPixelsAreSentAsTheyAreWithAlphaTrue() {
  // jscpd:ignore-end
  Harness harness;
  harness.Platform().SealPixels(true);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  const std::array<std::uint32_t, 1> pixels{kPremultipliedPixel};
  // jscpd:ignore-end

  Expect(image.SetPixels(pixels, 1, 1, Alpha::kPremultiplied).has_value());
  Expect(harness.Run() == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1 && surfaces.at(0).alpha);
  Expect(harness.Platform().Sealed().at(0).at(0) == kPremultipliedPixel);
}

// Covers: desktop R41, toolkit-demo R54: a replay sends the same alpha again.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestAReplayKeepsTheAlpha() {
  Harness harness;
  harness.Platform().SealPixels(true);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  const std::array<std::uint32_t, 1> pixels{kStraightPixel};
  // jscpd:ignore-end
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  Expect(image.SetPixels(pixels, 1, 1, Alpha::kStraight).has_value());

  Expect(harness.Run({Messages({}), Messages({app::Session{2}})}) == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 2 && surfaces.at(1).alpha);
  // jscpd:ignore-end
}

// Covers: desktop R37, R42: an icon shows its raster for the scale, `size`
// units across.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestAnIconShowsTheRasterForTheScaleAtItsSize() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));

  Expect(image.SetIcon("/b.app", "app", 16).has_value());
  Expect(harness.Run() == 1);
  // jscpd:ignore-end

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
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestAnIconIsShownAgainAtEachChangeOfScale() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  Expect(image.SetIcon("/b.app", "app", 16).has_value());

  Expect(harness.Run({Messages({At(384)}), Messages({At(512)}),
                      Messages({At(256)})}) == 1);
  // jscpd:ignore-end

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
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestAnIconIsShownFromTheScaleTheApplicationAlreadyHas() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  Expect(harness.Run({Messages({At(512)})}) == 1);
  // jscpd:ignore-end
  harness.Platform().ClearSent();
  Expect(harness.App().Scale() == 2.0);

  Expect(image.SetIcon("/b.app", "app", 16).has_value());

  Expect(harness.Platform().Sealed().back().size() == Square(32));
}

// Covers: desktop R37: an icon that cannot be read changes nothing: the image
// keeps what it showed.
// jscpd:ignore-start (each case sets itself up, so that it reads alone)
void TestAnIconThatCannotBeReadChangesNothing() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "app", 16);
  Image &image = ContentOf<Image>(harness, std::ref(harness.App()));
  Expect(image.SetIcon("/b.app", "app", 16).has_value());
  // jscpd:ignore-end
  const std::size_t sealed = harness.Platform().Sealed().size();

  Expect(Is(image.SetIcon("/b.app", "missing", 16), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 0), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 49), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "app", 8), Error::kIconUnreadable));
  Expect(Is(image.SetIcon("/b.app", "../app", 16), Error::kIconUnreadable));
  Expect(harness.Platform().Sealed().size() == sealed);

  // The first icon is still the one shown again at a new scale.
  Expect(harness.Run({Messages({At(512)})}) == 1);
  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.back().pixel_width == 32);
}

// Covers: desktop R37: an icon needs a connected application.
void TestAnIconOfAnApplicationNotConnectedIsNotConnected() {
  solibre::toolkit::Application unconnected;
  Image lonely(unconnected);

  Expect(Is(lonely.SetIcon("/b.app", "app", 16), Error::kNotConnected));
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

  Expect(harness.Run({Messages({At(512)})}) == 1);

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

  Expect(harness.Run({Messages({At(512)})}) == 1);

  Expect(made != nullptr);
  // The image the handler made is sealed at the scale it found.
  Expect(harness.Platform().Sealed().back().size() == Square(32));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestOpaquePixelsAreSentWithAlphaFalse();
  TestStraightPixelsAreSentPremultipliedWithAlphaTrue();
  TestPremultipliedPixelsAreSentAsTheyAreWithAlphaTrue();
  TestAReplayKeepsTheAlpha();
  TestAnIconShowsTheRasterForTheScaleAtItsSize();
  TestAnIconIsShownAgainAtEachChangeOfScale();
  TestAnIconIsShownFromTheScaleTheApplicationAlreadyHas();
  TestAnIconThatCannotBeReadChangesNothing();
  TestAnIconOfAnApplicationNotConnectedIsNotConnected();
  TestTwoImagesOfOneIconReadItsFilesOnce();
  TestAnImageThatHasGoneIsNotShownAgain();
  TestAnEnvironmentHandlerMayMakeAnImageAtTheNewScale();
  return check_status();
}
