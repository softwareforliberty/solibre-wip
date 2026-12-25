// Covers: system-settings R18, R28, Settings window, Messages
//
// The Settings window over the toolkit and a fake platform: its title, size
// and content, its switch following the variant the screen is in, each flip
// asking for the variant it means, the line and the switch put back when the
// right is missing, and a window the display refuses.
#include "settings_window.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are ids and sizes: the column is node 1, the switch's row 2, its
// text 3 and its track 4.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::systemsettings::SettingsWindow;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Environment;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::uint32_t kColumn = 1;
constexpr std::uint32_t kText = 3;
constexpr std::uint32_t kTrack = 4;
// The most windows one connection holds.
constexpr int kMostWindows = 256;
const char *const kNotPermitted =
    "system-settings: not permitted to change the variant";

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// An application connected to a fake display that tells it the variant first,
// as a display does a connection with the theme right, and whether it has it.
class Rig {
 public:
  explicit Rig(app::ThemeVariant variant = app::ThemeVariant::kLight,
               bool theme_right = true) {
    auto fake = std::make_unique<FakePlatform>();
    fake->script.push_back(Messages(
        app::Hello{app::kMinVersion, app::kMaxVersion}, app::Session{0}));
    fake->script.push_back(Messages(
        app::Variant{variant},
        app::Environment{256, 1280, 720, false, "", false, theme_right}));
    platform_ = fake.get();
    Expect(solibre::toolkit::detail::Connector::ConnectAwaiting(application_,
                                                                std::move(fake))
               .has_value());
  }

  [[nodiscard]] Application &App() { return application_; }
  [[nodiscard]] FakePlatform &Platform() { return *platform_; }

  // Runs the loop over what the display sends next, a batch to a wait, until
  // the connection ends.
  int Run(const std::vector<Batch> &later = {}) {
    for (const Batch &batch : later) {
      platform_->script.push_back(batch.Take());
    }
    return application_.Run();
  }

  // The lines System Settings said.
  std::vector<std::string> said;

 private:
  Application application_;
  FakePlatform *platform_ = nullptr;
};

// Each test shows the window of a rig, whose lines it keeps.
struct Shown {
  explicit Shown(Rig &rig)
      : window(rig.App(),
               [&rig](const std::string &line) { rig.said.push_back(line); }),
        shown(window.Show()) {}
  SettingsWindow window;
  bool shown;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: system-settings R18, Settings window: the window is titled
// `System Settings`, 400 by 72 units and not resizable.
void TestTheWindowIsTitledSizedAndNotResizable() {
  Rig rig;
  const Shown shown(rig);
  Expect(shown.shown);

  Expect(rig.Run() == 1);

  const auto creates = SentOf<app::CreateWindow>(rig.Platform());
  Expect(creates.size() == 1);
  Expect(creates.at(0).title == "System Settings");
  Expect(creates.at(0).width == 400 && creates.at(0).height == 72);
  Expect(creates.at(0).min_width == 400 && creates.at(0).min_height == 72);
  Expect(!creates.at(0).resizable);
}

// Covers: system-settings R18, Settings window: a column padded
// `card.padding` holds the one switch, `Dark mode`, off while the variant is
// light.
void TestTheColumnHoldsTheOffSwitchWhileTheVariantIsLight() {
  Rig rig;
  const Shown shown(rig);

  Expect(rig.Run() == 1);

  const auto column = LastFor<app::SetBox>(rig.Platform(), kColumn);
  Expect(column.direction == app::Direction::kColumn);
  Expect(column.container.padding_top == "card.padding");
  Expect(column.container.padding_left == "card.padding");
  Expect(column.align == app::Align::kStretch);
  Expect(LastFor<app::SetText>(rig.Platform(), kText).text == "Dark mode");
  const auto track = LastFor<app::SetSwitch>(rig.Platform(), kTrack);
  Expect(!track.on && track.item.enabled && track.item.label == "Dark mode");
  Expect(SentOf<app::SetSwitch>(rig.Platform()).size() == 1);
  Expect(rig.said.empty());
}

// Covers: system-settings R18: the switch is on when the window is made while
// the variant is dark.
void TestTheSwitchIsOnWhenTheWindowIsMadeWhileTheVariantIsDark() {
  Rig rig(app::ThemeVariant::kDark);
  const Shown shown(rig);

  Expect(rig.Run() == 1);

  Expect(LastFor<app::SetSwitch>(rig.Platform(), kTrack).on);
}

// Covers: system-settings R18: the switch follows each `variant` by `SetOn`.
void TestTheSwitchFollowsEachVariant() {
  Rig rig;
  const Shown shown(rig);

  Expect(rig.Run({Messages(app::Variant{app::ThemeVariant::kDark}),
                  Messages(app::Variant{app::ThemeVariant::kLight})}) == 1);

  const auto sets = SentOf<app::SetSwitch>(rig.Platform());
  Expect(sets.size() == 3);
  Expect(!sets.at(0).on && sets.at(1).on && !sets.at(2).on);
}

// Covers: system-settings R18: each flip asks for the variant it means, dark
// when on and light when off, at once.
void TestEachFlipAsksForTheVariantItMeans() {
  Rig rig;
  const Shown shown(rig);

  Expect(rig.Run({Messages(app::Flipped{1, kTrack, 1, true}),
                  Messages(app::Flipped{1, kTrack, 2, false})}) == 1);

  const auto asked = SentOf<app::SetVariant>(rig.Platform());
  Expect(asked.size() == 2);
  Expect(asked.at(0).variant == app::ThemeVariant::kDark);
  Expect(asked.at(1).variant == app::ThemeVariant::kLight);
  Expect(rig.said.empty());
}

// Covers: system-settings R18, Messages: without the theme right a flip says
// the line, asks for nothing, and sets the switch back to the variant the
// screen is in.
void TestAFlipWithoutTheRightSaysTheLineAndSetsTheSwitchBack() {
  Rig rig(app::ThemeVariant::kLight, false);
  const Shown shown(rig);

  Expect(rig.Run({Messages(app::Flipped{1, kTrack, 1, true})}) == 1);

  Expect(rig.said == std::vector<std::string>{kNotPermitted});
  Expect(SentOf<app::SetVariant>(rig.Platform()).empty());
  const auto sets = SentOf<app::SetSwitch>(rig.Platform());
  Expect(sets.size() == 2);
  Expect(!sets.at(1).on && sets.at(1).seen == 1);
}

// Covers: system-settings R18, Messages: System Settings carries on after the
// line, so a second flip says it again.
void TestItCarriesOnAfterTheLine() {
  Rig rig(app::ThemeVariant::kLight, false);
  const Shown shown(rig);

  Expect(rig.Run({Messages(app::Flipped{1, kTrack, 1, true}),
                  Messages(app::Flipped{1, kTrack, 2, true})}) == 1);

  Expect(rig.said.size() == 2);
}

// Covers: system-settings R18: `Show` is false when the display refuses the
// window.
void TestShowIsFalseWhenTheDisplayRefusesTheWindow() {
  Rig rig;
  const solibre::toolkit::Size small{64, 64};
  for (int made = 0; made < kMostWindows; ++made) {
    Expect(rig.App().CreateWindow("w", small, {.minimum = small}).has_value());
  }

  const Shown shown(rig);

  Expect(!shown.shown);
}

// Covers: system-settings R18: a variant that comes after the window closed
// changes nothing.
void TestAVariantAfterTheWindowClosedChangesNothing() {
  Rig rig;
  const Shown shown(rig);

  Expect(rig.Run({Messages(app::Close{1}),
                  Messages(app::Variant{app::ThemeVariant::kDark})}) == 1);

  Expect(SentOf<app::SetSwitch>(rig.Platform()).size() == 1);
}

// Covers: system-settings R17: `Show` with the window open makes no second
// one.
void TestShowWhileTheWindowIsOpenMakesNoSecondWindow() {
  Rig rig;
  Shown shown(rig);

  Expect(shown.window.Show());

  Expect(rig.Run() == 1);
  Expect(SentOf<app::CreateWindow>(rig.Platform()).size() == 1);
}

// Covers: system-settings R17: `Show` after the window closed makes another,
// its switch following the variant from then on.
void TestShowAfterTheWindowClosedMakesAnother() {
  Rig rig;
  Shown shown(rig);
  bool shown_again = false;
  // The `environment` after the close is a later turn of the loop.
  rig.App().OnEnvironment([&shown, &shown_again](const Environment &) {
    shown_again = shown.window.Show();
  });

  Expect(rig.Run({Messages(app::Close{1}),
                  Messages(app::Environment{256, 1280, 720, false, "", false,
                                            true})}) == 1);

  Expect(shown_again);
  Expect(SentOf<app::CreateWindow>(rig.Platform()).size() == 2);
}

// Covers: system-settings R18: after the switch is turned on, the window
// closed and shown again, the new switch is on, for the display sends no
// `variant` back to the app that asked.
void TestTheSwitchIsOnWhenTheWindowIsReopenedAfterTurningDarkModeOn() {
  Rig rig;
  Shown shown(rig);
  rig.App().OnEnvironment(
      [&shown](const Environment &) { Expect(shown.window.Show()); });

  Expect(rig.Run({Messages(app::Flipped{1, kTrack, 1, true}),
                  Messages(app::Close{1}),
                  Messages(app::Environment{256, 1280, 720, false, "", false,
                                            true})}) == 1);

  Expect(SentOf<app::CreateWindow>(rig.Platform()).size() == 2);
  Expect(SentOf<app::SetSwitch>(rig.Platform()).back().on);
}

// Covers: system-settings R18: on any other error of `SetVariant`, here a
// turn whose changes are full, nothing is said and it carries on: a flip of a
// later turn asks again. (The set-back shares the full turn, so it is not seen
// on the wire.)
void TestAnotherErrorSaysNothingAndItCarriesOn() {
  Rig rig;
  const Shown shown(rig);
  // The `environment` and the flip come in one turn; the first fills it.
  rig.App().OnEnvironment([&rig](const Environment &) {
    while (rig.App().OpenDocument("/home/user/a.txt").has_value()) {
    }
  });

  Expect(rig.Run(
             {Messages(app::Environment{256, 1280, 720, false, "", false, true},
                       app::Flipped{1, kTrack, 1, true}),
              Messages(app::Flipped{1, kTrack, 2, false})}) == 1);

  Expect(rig.said.empty());
  const auto asked = SentOf<app::SetVariant>(rig.Platform());
  Expect(asked.size() == 1);
  Expect(asked.at(0).variant == app::ThemeVariant::kLight);
}

// Covers: system-settings R18: when the desktop quits the app with the window
// open, the window and its switch go before the `SettingsWindow` does, which
// then touches neither (checked by the sanitizers).
void TestQuitWithTheWindowOpenThenDestroyingTheWindowTouchesNothingFreed() {
  Rig rig;
  {
    const Shown shown(rig);

    Expect(rig.Run({Messages(app::Quit{})}) == 0);
  }
  Expect(rig.said.empty());
}

}  // namespace

int main() {
  TestTheWindowIsTitledSizedAndNotResizable();
  TestTheColumnHoldsTheOffSwitchWhileTheVariantIsLight();
  TestTheSwitchIsOnWhenTheWindowIsMadeWhileTheVariantIsDark();
  TestTheSwitchFollowsEachVariant();
  TestEachFlipAsksForTheVariantItMeans();
  TestAFlipWithoutTheRightSaysTheLineAndSetsTheSwitchBack();
  TestItCarriesOnAfterTheLine();
  TestShowIsFalseWhenTheDisplayRefusesTheWindow();
  TestAVariantAfterTheWindowClosedChangesNothing();
  TestShowWhileTheWindowIsOpenMakesNoSecondWindow();
  TestShowAfterTheWindowClosedMakesAnother();
  TestTheSwitchIsOnWhenTheWindowIsReopenedAfterTurningDarkModeOn();
  TestAnotherErrorSaysNothingAndItCarriesOn();
  TestQuitWithTheWindowOpenThenDestroyingTheWindowTouchesNothingFreed();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
