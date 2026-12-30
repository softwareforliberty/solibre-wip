// Covers: toolkit-parts R29, R30
//
// An app icon and an icon tile through the public API: the icon of a bundle
// drawn at its size from the raster the scale needs, the generic icon when
// there is none or it cannot be read, the size's range, and the tile's button,
// label, fill and click.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/app_icon.h"
#include "solibre/toolkit/error.h"
// jscpd:ignore-end

// The numbers are node ids, icon sizes and colours.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AppIcon;
using solibre::toolkit::Error;
using solibre::toolkit::IconTile;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The icon is node 2 under the icon box, node 1; in a tile, which is node 1,
// the icon box is node 2 and the icon node 3.
constexpr std::uint32_t kIconBox = 1;
constexpr std::uint32_t kIconNode = 2;
constexpr std::uint32_t kTile = 1;
constexpr std::uint32_t kTileIconBox = 2;
constexpr std::uint32_t kTileIconNode = 3;

constexpr std::uint32_t kAppColour = 0xFF3080E0;
constexpr std::uint32_t kGenericColour = 0xFF808080;

// The worker's environment at `scale` in 256ths.
app::Environment At(std::uint32_t scale) {
  return app::Environment{.scale = scale,
                          .width = 1280,
                          .height = 720,
                          .desktop = false,
                          .bundle = ""};
}

// A harness whose platform has the icon `demo` of "/b.app" and the generic
// icon, each 48 units across, and seals pixels.
void Prepare(Harness &harness) {
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddIcon("/b.app", "demo", 48, kAppColour);
  harness.Platform().icons.AddIcon("/toolkit", "app", 48, kGenericColour);
}

// The first pixel of the first raster sealed, which is the icon's colour as its
// alpha is 0xFF; 0 when none was sealed.
std::uint32_t FirstSealed(Harness &harness) {
  const auto &sealed = harness.Platform().Sealed();
  return sealed.empty() ? 0 : sealed.front().front();
}

// The one surface the icon's image set, none when it set another count.
std::optional<app::SetSurfaceOut> OnlySurface(Harness &harness) {
  auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 1);
  if (surfaces.size() != 1) {
    return std::nullopt;
  }
  return surfaces.front();
}

void TestAnAppIconShowsItsIconAtItsSize() {
  Harness harness;
  Prepare(harness);
  (void)ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app", "demo",
                           64);

  Expect(harness.Run() == 1);

  const auto box = LastFor<app::SetBox>(harness.Platform(), kIconBox);
  Expect(box.item.width == 64 && box.item.height == 64);
  const auto surface = OnlySurface(harness);
  if (!surface) {
    return;
  }
  Expect(surface->node == kIconNode);
  Expect(surface->pixel_width == 48 && surface->pixel_height == 48);
  Expect(surface->item.width == 64 && surface->item.height == 64);
  Expect(FirstSealed(harness) == kAppColour);
}

void TestAnEmptyIconNameShowsTheGenericIcon() {
  Harness harness;
  Prepare(harness);
  (void)ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app", "", 48);

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetSurfaceOut>(harness.Platform()).size() == 1);
  Expect(FirstSealed(harness) == kGenericColour);
}

void TestAnIconThatCannotBeReadShowsTheGenericIcon() {
  Harness harness;
  Prepare(harness);
  (void)ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app",
                           "missing", 32);

  Expect(harness.Run() == 1);

  const auto surface = OnlySurface(harness);
  Expect(surface && surface->item.width == 32);
  Expect(FirstSealed(harness) == kGenericColour);
}

void TestTheRasterFollowsTheScaleAndTheSizeStays() {
  Harness harness;
  Prepare(harness);
  (void)ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app", "demo",
                           64);

  Expect(harness.Run({Messages(At(512))}) == 1);

  const auto surfaces = SentOf<app::SetSurfaceOut>(harness.Platform());
  Expect(surfaces.size() == 2);
  if (surfaces.size() < 2) {
    return;
  }
  Expect(surfaces.at(1).pixel_width == 96);
  Expect(surfaces.at(1).item.width == 64 && surfaces.at(1).item.height == 64);
}

void TestTheSizeIsRangedFrom16To256() {
  Harness harness;
  Prepare(harness);
  AppIcon &icon = ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app",
                                     "demo", 48);

  Expect(Is(icon.SetSize(15), Error::kOutOfRange));
  Expect(Is(icon.SetSize(257), Error::kOutOfRange));
  Expect(icon.Size() == 48);
  Expect(icon.SetSize(16).has_value() && icon.Size() == 16);
  Expect(icon.SetSize(256).has_value() && icon.Size() == 256);

  Expect(harness.Run() == 1);

  const auto box = LastFor<app::SetBox>(harness.Platform(), kIconBox);
  Expect(box.item.width == 256);
  Expect(
      LastFor<app::SetSurfaceOut>(harness.Platform(), kIconNode).item.width ==
      256);
}

void TestASizeOutsideTheRangeAtMakingShowsTheIcon48Across() {
  Harness harness;
  Prepare(harness);
  const AppIcon &icon =
      ContentOf<AppIcon>(harness, std::ref(harness.App()), "/b.app", "demo", 8);

  Expect(icon.Size() == 48);
  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetBox>(harness.Platform(), kIconBox).item.width == 48);
}

void TestATileIsAButtonLabelledWithTheAppsNameOverItsIcon() {
  Harness harness;
  Prepare(harness);
  (void)ContentOf<IconTile>(harness, std::ref(harness.App()), "/b.app", "demo",
                            "Demo");

  Expect(harness.Run() == 1);

  const auto button = LastFor<app::SetButton>(harness.Platform(), kTile);
  Expect(button.item.role == "button" && button.item.label == "Demo");
  Expect(button.item.width == 56 && button.item.height == 56);
  Expect(button.container.fill == "dock.tile");
  Expect(button.container.radius == "12");
  Expect(button.container.padding_top == "4" &&
         button.container.padding_left == "4");
  const auto surface =
      LastFor<app::SetSurfaceOut>(harness.Platform(), kTileIconNode);
  Expect(surface.item.width == 48);
  Expect(LastFor<app::SetBox>(harness.Platform(), kTileIconBox).item.width ==
         48);
}

void TestATileTakesAFillAndHearsClicks() {
  Harness harness;
  Prepare(harness);
  IconTile &tile = ContentOf<IconTile>(harness, std::ref(harness.App()),
                                       "/b.app", "demo", "Demo", 32);
  int clicks = 0;
  tile.OnClicked([&clicks] { ++clicks; });
  Expect(tile.SetFill("dock.running").has_value());

  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = kTile,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1})}) == 1);

  Expect(clicks == 1);
  const auto button = LastFor<app::SetButton>(harness.Platform(), kTile);
  Expect(button.container.fill == "dock.running");
  Expect(button.item.width == 40 && button.item.height == 40);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAnAppIconShowsItsIconAtItsSize();
  TestAnEmptyIconNameShowsTheGenericIcon();
  TestAnIconThatCannotBeReadShowsTheGenericIcon();
  TestTheRasterFollowsTheScaleAndTheSizeStays();
  TestTheSizeIsRangedFrom16To256();
  TestASizeOutsideTheRangeAtMakingShowsTheIcon48Across();
  TestATileIsAButtonLabelledWithTheAppsNameOverItsIcon();
  TestATileTakesAFillAndHearsClicks();
  return check_status();
}
