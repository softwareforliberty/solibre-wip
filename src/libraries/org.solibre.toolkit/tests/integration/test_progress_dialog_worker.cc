// Covers: basic-widgets R3, R35, R37, R38, R45
//
// `ProgressDialog` with the real worker: its title bar and the close it then
// ignores, a press of its button, what is drawn in each of its four shapes,
// and a replaced worker.
#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "../replaced_worker.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "solibre/toolkit/dialog.h"
#include "solibre/toolkit/progress_dialog.h"

// The numbers are ids and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::toolkit::DialogHandle;
using solibre::toolkit::ProgressDialog;
using solibre::toolkit::ProgressDialogOptions;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::PressCloseButton;
// jscpd:ignore-end

// The bar's track and its bar, after the card's column, its text and the
// bar's root.
constexpr std::uint32_t kBarRoot = 3;
constexpr std::uint32_t kTrack = 4;
constexpr std::uint32_t kBar = 5;

// Has the rig's app show a progress dialog of `options`.
ProgressDialog &ShowOn(JoinedRig &rig, const ProgressDialogOptions &options) {
  const auto shown =
      ProgressDialog::Show(rig.joined.application, std::nullopt, "Copying",
                           "Copying 3 files", options);
  Expect(shown.has_value());
  return shown->get();
}

// The scene of the dialog's window as the worker was last given it.
const solibre::display::Tree &SceneOf(JoinedRig &rig) {
  return rig.Loop().Mirror().Committed(1)->tree;
}

void TestOnlyACloseableOneHasACloseButtonAndHeedsAClose() {
  for (const bool closeable : {false, true}) {
    JoinedRig rig(AppStage(""));
    const DialogHandle handle = ShowOn(rig, {.closeable = closeable}).Handle();
    // Super+W is the display core's, which sends this for neither here.
    rig.Loop().Then([&rig] { PressCloseButton(rig, 1); });

    rig.RunWithNothingRejected();

    const auto created =
        solibre::toolkit::testing::Sent<app::CreateWindow>(rig);
    Expect(created.size() == 1);
    for (const auto &made : created) {
      Expect(made.buttons == (closeable ? 1 : 0));
    }
    Expect(handle.IsOpen() != closeable);
  }
}

void TestAPressAsksOnceAndDisablesTheButton() {
  JoinedRig rig(AppStage(""));
  int canceled = 0;
  ShowOn(rig, {.cancel_title = "Stop", .value = 0.5}).OnCanceled([&canceled] {
    ++canceled;
  });
  const auto press = [&rig] {
    solibre::toolkit::testing::ClickButton(
        rig, 1, {.width = 420, .height = 178}, "Stop");
  };
  rig.Loop().Then(press);
  rig.Loop().Then(press);

  rig.RunWithNothingRejected();

  Expect(canceled == 1);
  const auto last = solibre::toolkit::testing::LastSent<app::SetButton>(rig);
  Expect(last && !last->item.enabled);
}

// One of the dialog's shapes, and where its button is then, or 0 without one.
struct Shape {
  ProgressDialogOptions options;
  double height = 0;
  double button_y = 0;
};

// The pixel of `image` halfway down `box`, `across` of the way along it.
std::uint32_t PixelAt(const solibre::display::testing::Image &image,
                      const RectF &box, double across) {
  return image.At(static_cast<int>(box.x + (box.width * across)),
                  static_cast<int>(box.y + (box.height / 2))) &
         0xFFFFFFU;
}

std::uint32_t PixelOf(const solibre::display::Colour &colour) {
  return solibre::display::testing::Rgb(colour.red, colour.green, colour.blue);
}

// Expects the track of `rig`, laid out at `size` and half filled, drawn in
// the theme's colors in both variants.
void ExpectHalfFilled(JoinedRig &rig, const SizeD &size) {
  const auto layout = rig.Worker().Laid(SceneOf(rig), size);
  const RectF track = BoxOf(layout, kTrack);
  Expect(track.height == 6);
  Expect(BoxOf(layout, kBar).width == track.width / 2);
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const auto image = rig.Worker().Drawn(SceneOf(rig), size, variant);
    const auto colour = [&rig, variant](const char *role) {
      return PixelOf(solibre::display::ResolveColour(rig.Worker().ThemeOf(),
                                                     variant, role));
    };
    Expect(PixelAt(image, track, 0.25) == colour("progress.bar"));
    Expect(PixelAt(image, track, 0.75) == colour("progress.track"));
  }
}

void TestEachShapeIsDrawnInItsPlaceInBothVariants() {
  const std::array<Shape, 4> shapes{
      {{.options = {.value = 0.5}, .height = 130},
       {.options = {.cancel_title = "Stop", .value = 0.5},
        .height = 178,
        .button_y = 118},
       {.options = {.value = 0.5, .percentage_places = 0}, .height = 144},
       {.options = {.cancel_title = "Stop",
                    .value = 0.5,
                    .percentage_places = 0},
        .height = 192,
        .button_y = 132}}};
  for (const Shape &shape : shapes) {
    JoinedRig rig(AppStage(""));
    ShowOn(rig, shape.options);

    rig.RunWithNothingRejected();

    const SizeD size{.width = 420, .height = shape.height};
    const auto window = solibre::toolkit::testing::TheCreatedWindow(rig);
    Expect(window.width == 420 && window.height == shape.height);
    const auto layout = rig.Worker().Laid(SceneOf(rig), size);
    Expect(BoxOf(layout, kBarRoot).y == 100);
    const std::uint32_t button =
        solibre::toolkit::testing::ButtonWith(rig.Loop(), "Stop");
    Expect((button != 0) == (shape.button_y != 0));
    Expect(button == 0 || BoxOf(layout, button).y == shape.button_y);
    ExpectHalfFilled(rig, size);
  }
}

void TestAReplacedWorkerShowsTheSameProgress() {
  solibre::toolkit::testing::Harness harness;
  Expect(ProgressDialog::Show(harness.App(), std::nullopt, "Copying", "x",
                              {.cancel_title = "Stop", .value = 0.25})
             .has_value());
  // jscpd:ignore-start (each dialog's replay is one script, with its own
  // checks after it)
  const auto replayed = solibre::toolkit::testing::SentToANewWorker(harness);
  solibre::toolkit::testing::Joined fresh(AppStage(""));

  solibre::toolkit::testing::GiveTheWorker(replayed, fresh);

  const auto &tree = fresh.loop->Mirror().Committed(1)->tree;
  // jscpd:ignore-end
  const auto layout = fresh.stage.Laid(tree, {.width = 420, .height = 178});
  Expect(BoxOf(layout, kBar).width == BoxOf(layout, kTrack).width / 4);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyACloseableOneHasACloseButtonAndHeedsAClose();
  TestAPressAsksOnceAndDisablesTheButton();
  TestEachShapeIsDrawnInItsPlaceInBothVariants();
  TestAReplacedWorkerShowsTheSameProgress();
  return check_status();
}
