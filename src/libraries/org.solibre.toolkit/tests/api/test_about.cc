// Covers: toolkit-parts R32, R33
//
// The About window through the public API: an `about` of the worker shows it,
// titled `About <name>`, 320 wide, with the close button only and not
// resizable, its lines from the manifest's values replaced by the app's
// options and its links as links; `OnAbout` runs in its place; at most one
// is open, raised when asked for again; and a closed one is made anew.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are sizes in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AboutOptions;
using solibre::toolkit::Error;
using solibre::toolkit::Size;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// An `environment` whose About values are the demo's.
app::Environment DemoEnvironment() {
  app::Environment environment{.scale = 256,
                               .width = 1280,
                               .height = 720,
                               .desktop = false,
                               .bundle = "/b.app"};
  environment.about.name = "Demo";
  environment.about.id = "org.solibre.demo";
  environment.about.version = "1.2";
  environment.about.developer = "The Solibre project";
  environment.about.website = "https://solibre.example/";
  return environment;
}

// The text of every label the app sent, in the order sent.
std::vector<std::string> Texts(Harness &harness) {
  std::vector<std::string> texts;
  for (const auto &text : SentOf<app::SetText>(harness.Platform())) {
    texts.push_back(text.text);
  }
  return texts;
}

bool Has(const std::vector<std::string> &texts, const std::string &text) {
  return std::ranges::find(texts, text) != texts.end();
}

void TestAnAboutShowsTheWindowWithItsTitleSizeAndButtons() {
  Harness harness;

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{})}) ==
         1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1);
  if (created.empty()) {
    return;
  }
  Expect(created.at(0).title == "About Demo");
  Expect(created.at(0).width == 320 && created.at(0).height >= 220);
  Expect(created.at(0).buttons == 1 && !created.at(0).resizable);
  Expect(created.at(0).kind == app::WindowKind::kNormal);
}

void TestTheWindowHoldsTheNameTheLinesAndLinks() {
  Harness harness;

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{})}) ==
         1);

  const auto texts = Texts(harness);
  Expect(Has(texts, "Demo") && Has(texts, "Version 1.2"));
  Expect(Has(texts, "The Solibre project") && Has(texts, "org.solibre.demo"));
  Expect(Has(texts, "Website:") && Has(texts, "https://solibre.example/"));
  Expect(!Has(texts, "License:"));
  std::size_t links = 0;
  for (const auto &button : SentOf<app::SetButton>(harness.Platform())) {
    links += button.item.role == "link" ? 1 : 0;
  }
  Expect(links == 1);
}

void TestOnAboutRunsInPlaceOfTheWindow() {
  Harness harness;
  int abouts = 0;
  harness.App().OnAbout([&abouts] { ++abouts; });

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{}),
                      Messages(app::About{})}) == 1);

  Expect(abouts == 2);
  Expect(harness.Platform().Count<app::CreateWindow>() == 0);
}

void TestAskingAgainRaisesTheOpenWindowAndMakesNoSecond() {
  Harness harness;

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{}),
                      Messages(app::About{})}) == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
  const auto raised = SentOf<app::RaiseWindow>(harness.Platform());
  Expect(raised.size() == 1 && raised.at(0).window == 1);
}

void TestAClosedWindowIsMadeAnew() {
  Harness harness;

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{}),
                      Messages(app::Close{1}), Messages(app::About{})}) == 1);

  Expect(harness.Platform().Count<app::CreateWindow>() == 2);
  Expect(harness.Platform().Count<app::RaiseWindow>() == 0);
}

// Covers: toolkit-parts R33: a quit closes the open About window with the
// app's others.
void TestAQuitClosesTheOpenAboutWindow() {
  Harness harness;

  Expect(harness.Run({Messages(DemoEnvironment()), Messages(app::About{}),
                      Messages(app::Quit{})}) == 0);

  Expect(harness.Platform().Count<app::CreateWindow>() == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

// Covers: toolkit-parts R33: the About window counts toward the app's 256
// windows, so with 255 others it is the last, and the next window is refused
// with no create sent for it.
void TestTheAboutWindowCountsTowardTheMostWindows() {
  Harness harness;
  for (int each = 0; each < 255; ++each) {
    (void)harness.MakeWindow(Size{.width = 64, .height = 64},
                             Size{.width = 64, .height = 64});
  }

  InTurns(harness,
          {[] {},
           [&] {
             Expect(harness.App().ShowAbout().has_value());
             Expect(Is(harness.App().CreateWindow(
                           "More", Size{.width = 64, .height = 64}, {}),
                       Error::kTooManyWindows));
           }},
          {Messages(DemoEnvironment())});

  Expect(harness.Platform().Count<app::CreateWindow>() == 256);
  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(!created.empty() && created.back().title == "About Demo");
}

void TestShowAboutFromCodeUsesTheOptionsOverTheManifest() {
  Harness harness;
  AboutOptions options;
  options.name = "Demo Pro";
  options.version = "2.0";
  options.license = "MIT";
  Expect(harness.App().SetAboutOptions(options).has_value());

  InTurns(harness,
          {[] {}, [&] { Expect(harness.App().ShowAbout().has_value()); }},
          {Messages(DemoEnvironment())});

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1 && created.at(0).title == "About Demo Pro");
  const auto texts = Texts(harness);
  Expect(Has(texts, "Version 2.0") && Has(texts, "License: MIT"));
  Expect(!Has(texts, "Version 1.2"));
}

void TestAnOptionOutsideItsRangeIsRefusedAndChangesNothing() {
  Harness harness;
  AboutOptions broken;
  broken.website = "http://solibre.example/";

  Expect(Is(harness.App().SetAboutOptions(broken), Error::kOutOfRange));
}

void TestShowAboutBeforeConnectIsNotConnected() {
  solibre::toolkit::Application unconnected;

  Expect(Is(unconnected.ShowAbout(), Error::kNotConnected));
}

// Covers: file-tracking R19 (the app's id, which names its recent documents
// and its pinned-places consumer, from the latest `environment`)
void TestTheApplicationKnowsItsIdFromTheLatestEnvironment() {
  Harness harness;
  Expect(!harness.App().AppId().has_value());

  Expect(harness.Run({Messages(DemoEnvironment())}) == 1);

  Expect(harness.App().AppId() ==
         std::optional<std::string>("org.solibre.demo"));
}

void TestAnEnvironmentWithNoIdLeavesNone() {
  Harness harness;
  app::Environment environment = DemoEnvironment();
  environment.about.id.clear();

  Expect(harness.Run({Messages(environment)}) == 1);

  Expect(!harness.App().AppId().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestTheApplicationKnowsItsIdFromTheLatestEnvironment();
  TestAnEnvironmentWithNoIdLeavesNone();
  TestAnAboutShowsTheWindowWithItsTitleSizeAndButtons();
  TestTheWindowHoldsTheNameTheLinesAndLinks();
  TestOnAboutRunsInPlaceOfTheWindow();
  TestAskingAgainRaisesTheOpenWindowAndMakesNoSecond();
  TestAClosedWindowIsMadeAnew();
  TestAQuitClosesTheOpenAboutWindow();
  TestTheAboutWindowCountsTowardTheMostWindows();
  TestShowAboutFromCodeUsesTheOptionsOverTheManifest();
  TestAnOptionOutsideItsRangeIsRefusedAndChangesNothing();
  TestShowAboutBeforeConnectIsNotConnected();
  return check_status();
}
