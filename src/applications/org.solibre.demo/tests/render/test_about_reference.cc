// Covers: toolkit-parts R33, Reference cases (`about window`);
// canvas-slider R30
// Covers: slider-follow-ups R15, R23
//
// The toolkit's About window over the whole scene worker: the demo's, with
// the values its manifest gives (R35), and one with every optional value, each
// drawn in the light theme, match their references. So do the `slider` and
// `slider ticks` cases of the toolkit's own widgets (slider_case.h and
// slider_ticks_case.h), here because this program is one that writes reference
// images.
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "slider_case.h"
#include "slider_ticks_case.h"
#include "solibre/toolkit/types.h"

// The numbers are the window's size in units and a colour.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
namespace app = solibre::toolkit::testing::app;
using solibre::display::Variant;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
using solibre::toolkit::AboutOptions;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr int kAboutWidth = 320;
constexpr std::uint32_t kGenericColour = 0xFF808080;

// What the demo's manifest gives (R35).
AboutOptions DemoOptions() {
  AboutOptions options;
  options.name = "Toolkit Demo";
  options.developer = "The Solibre project";
  options.credits = "The Solibre project";
  options.license = "GPL-3.0";
  options.website = "https://solibre.example/";
  options.support = "https://solibre.example/support";
  options.issues = "https://solibre.example/issues";
  return options;
}

// The About window of `options`, once its first transaction is done, drawn in
// its size in the light theme.
Image AboutImage(const AboutOptions &options) {
  Joined joined(StageOptions{.scale = 1,
                             .desktop = false,
                             .bundle = "",
                             .screen_width = 1280,
                             .screen_height = 720});
  joined.loop->IconFiles().AddIcon(joined.loop->IconFiles().generic, "app", 48,
                                   kGenericColour);
  Expect(joined.application.SetAboutOptions(options).has_value());
  Expect(joined.application.ShowAbout().has_value());
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  int height = 0;
  for (const auto &message : joined.loop->Sent()) {
    if (const auto *created = std::get_if<app::CreateWindow>(&message)) {
      height = created->height;
    }
  }
  Expect(height >= 220);
  return joined.stage.Drawn(
      joined.loop->Mirror().Committed(kWindow)->tree,
      {.width = double{kAboutWidth}, .height = static_cast<double>(height)},
      Variant::kLight);
}

void TestTheDemosAboutWindowMatchesItsReference() {
  Expect(MatchesReference("about-window", AboutImage(DemoOptions())));
}

void TestAnAboutWindowWithEveryOptionalValueMatchesItsReference() {
  AboutOptions options = DemoOptions();
  options.version = "1.2";
  options.build = "345";
  options.summary = "Shows each part of the toolkit.";
  options.copyright = "2026 The Solibre project";

  Expect(MatchesReference("about-window-full", AboutImage(options)));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheDemosAboutWindowMatchesItsReference();
  TestAnAboutWindowWithEveryOptionalValueMatchesItsReference();
  solibre::demo::testing::TestTheSliderCaseMatchesItsReferences();
  solibre::demo::testing::TestTheSliderTicksCaseMatchesItsReferences();
  return check_status();
}
