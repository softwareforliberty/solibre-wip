// Covers: system-settings R28, R29, Reference cases (`settings window`)
//
// The Settings window over the whole scene worker: the toolkit's sends go to a
// `Worker` over the real Unicode edge and the shipped fonts, and the window,
// drawn in the light and the dark theme, matches its references.
#include "settings_window.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
// jscpd:ignore-end

// The numbers are the window's size in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::Variant;
using solibre::display::testing::BoxFileLine;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::systemsettings::SettingsWindow;
// jscpd:ignore-end
using solibre::testing::Expect;
namespace app = solibre::toolkit::testing::app;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr const char *kBundle =
    "/system/current/applications/system-settings.app";

// The stage of the Settings app, started from its bundle on a 1280 by 720
// units screen at `scale`.
StageOptions SettingsStage(double scale) {
  return {.scale = scale,
          .desktop = false,
          .bundle = kBundle,
          .screen_width = 1280,
          .screen_height = 720};
}

// The Settings window, once its first transaction is done, drawn in its 400 by
// 72 units in `variant`.
Image SettingsImage(Variant variant) {
  Joined joined(SettingsStage(1));
  SettingsWindow window(joined.application, [](const std::string &) {});
  Expect(window.Show());
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  return joined.stage.Drawn(joined.loop->Mirror().Committed(kWindow)->tree,
                            {.width = 400, .height = 72}, variant);
}

// Covers: system-settings R29, Reference cases: the Settings window in the
// light theme matches its reference.
void TestTheSettingsWindowInTheLightThemeMatchesItsReference() {
  const Image image = SettingsImage(Variant::kLight);
  Expect(image.width == 400 && image.height == 72);

  Expect(MatchesReference("settings-window-light", image));
}

// Covers: system-settings R29, Reference cases: the Settings window in the
// dark theme matches its reference.
void TestTheSettingsWindowInTheDarkThemeMatchesItsReference() {
  Expect(
      MatchesReference("settings-window-dark", SettingsImage(Variant::kDark)));
}

// Covers: system-settings R30, Smoke test (settings-boxes.txt): the switch's
// box in the Settings window, in screen pixels at scale 2 from the window's
// content box, as the smoke test clicks it, is written by name and has a size.
void TestTheSmokeTestsSettingsBoxIsTheSwitch() {
  Joined joined(SettingsStage(2));
  SettingsWindow window(joined.application, [](const std::string &) {});
  Expect(window.Show());
  Expect(joined.Run() == 1);
  std::uint32_t node = 0;
  for (const auto &message : joined.loop->Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message);
        add != nullptr && add->kind == app::NodeKind::kSwitch) {
      node = add->node;
    }
  }
  Expect(node != 0);
  const auto box =
      BoxOf(joined.stage.Laid(joined.loop->Mirror().Committed(kWindow)->tree,
                              {.width = 400, .height = 72}),
            node);
  const auto placed =
      solibre::display::RoundOut(solibre::display::ToDevice(box, 2));
  Expect(placed.width > 0 && placed.height > 0);
  const std::string wanted =
      BoxFileLine("switch", placed.x, placed.y, placed.width, placed.height);
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/settings-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/settings-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == wanted);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSettingsWindowInTheLightThemeMatchesItsReference();
  TestTheSettingsWindowInTheDarkThemeMatchesItsReference();
  TestTheSmokeTestsSettingsBoxIsTheSwitch();
  return check_status();
}
