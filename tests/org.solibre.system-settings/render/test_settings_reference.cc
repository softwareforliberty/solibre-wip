// Covers: system-settings R28, R29, Reference cases (`settings window`)
//
// The Settings window over the whole scene worker: the toolkit's sends go to a
// `Worker` over the real Unicode edge and the shipped fonts, and the window,
// drawn in the light and the dark theme, matches its references.
#include "settings_window.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <string>

#include "../../org.solibre.display/render/reference.h"
#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "drawing/theme.h"
// jscpd:ignore-end

// The numbers are the window's size in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Variant;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::systemsettings::SettingsWindow;
using solibre::testing::Expect;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr const char *kBundle =
    "/system/current/applications/system-settings.app";

// The Settings window, once its first transaction is done, drawn in its 400 by
// 72 units in `variant`.
Image SettingsImage(Variant variant) {
  Joined joined(StageOptions{1, false, kBundle, 1280, 720});
  SettingsWindow window(joined.application, [](const std::string &) {});
  Expect(window.Show());
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  return joined.stage.Drawn(joined.loop->Mirror().Committed(kWindow)->tree,
                            {400, 72}, variant);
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSettingsWindowInTheLightThemeMatchesItsReference();
  TestTheSettingsWindowInTheDarkThemeMatchesItsReference();
  return check_status();
}
