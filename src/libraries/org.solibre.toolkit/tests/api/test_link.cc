// Covers: toolkit-parts R72, R73
//
// The link through the public API: a button node in the `link` role over its
// text in `link.text` and a 1-unit line, activation calling `OnClicked`
// (nothing without one), visited tracking in `link.visited`, the disabled
// look, and the ranges of its text and URL.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <optional>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/link.h"
// jscpd:ignore-end

// The numbers are node ids and the ranges of R72.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Link;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
// jscpd:ignore-end

// The link is node 1, its text node 2 and its line node 3.
constexpr std::uint32_t kLink = 1;
constexpr std::uint32_t kText = 2;
constexpr std::uint32_t kLine = 3;

app::Region Click() {
  return app::Region{.window = 1,
                     .region = kLink,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

void TestALinkIsAButtonInTheLinkRoleOverItsUnderlinedText() {
  Harness harness;
  (void)ContentOf<Link>(harness, "Website", std::optional<std::string>{});

  Expect(harness.Run() == 1);

  const auto button = LastFor<app::SetButton>(harness.Platform(), kLink);
  Expect(button.item.role == "link" && button.item.enabled);
  Expect(button.container.fill.empty());
  const auto text = LastFor<app::SetText>(harness.Platform(), kText);
  Expect(text.text == "Website" && text.font == "font.body");
  Expect(text.colour == "link.text" && text.max_lines == 1);
  Expect(text.overflow == app::Overflow::kEllipsis);
  const auto line = LastFor<app::SetBox>(harness.Platform(), kLine);
  Expect(line.item.height == 1 && line.container.fill == "link.text");
}

void TestActivationCallsOnClickedAndNothingWithoutIt() {
  Harness harness;
  const Link &link = ContentOf<Link>(harness, "Website", std::nullopt);
  Expect(harness.Run({Messages(Click())}) == 1);

  Harness second;
  Link &heard = ContentOf<Link>(second, "Website", std::nullopt);
  int clicks = 0;
  heard.OnClicked([&clicks] { ++clicks; });
  Expect(second.Run({Messages(Click(), Click())}) == 1);

  Expect(clicks == 2);
  Expect(!link.Visited() && !heard.Visited());
}

void TestVisitedIsOffUnlessTheAppTracksIt() {
  Harness harness;
  Link &link = ContentOf<Link>(harness, "Website", std::nullopt);
  link.OnClicked([] {});
  Expect(harness.Run({Messages(Click())}) == 1);
  Expect(!link.Visited());
}

void TestATrackingLinkIsVisitedOnceActivatedUntilCleared() {
  Harness harness;
  Link &link = ContentOf<Link>(harness, "Website", std::nullopt);
  link.SetTracksVisited(true);

  Expect(harness.Run({Messages(Click())}) == 1);

  Expect(link.Visited());
  Expect(LastFor<app::SetText>(harness.Platform(), kText).colour ==
         "link.visited");
  Expect(LastFor<app::SetBox>(harness.Platform(), kLine).container.fill ==
         "link.visited");
  link.SetVisited(false);
  Expect(!link.Visited());
}

void TestSetVisitedWorksWhetherOrNotTheLinkTracks() {
  Harness harness;
  Link &link = ContentOf<Link>(harness, "Website", std::nullopt);
  link.SetVisited(true);

  Expect(harness.Run() == 1);

  Expect(link.Visited());
  Expect(LastFor<app::SetText>(harness.Platform(), kText).colour ==
         "link.visited");
}

void TestADisabledLinkTakesNoActivation() {
  Harness harness;
  Link &link = ContentOf<Link>(harness, "Website", std::nullopt);
  Expect(link.SetEnabled(false).has_value());

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetButton>(harness.Platform(), kLink).item.enabled);
  Expect(!link.IsEnabledInWindow());
  // The worker dims a disabled link's text and line (toolkit-polish R11); the
  // toolkit keeps their colors and swaps none.
  Expect(LastFor<app::SetText>(harness.Platform(), kText).colour ==
         "link.text");
  Expect(LastFor<app::SetBox>(harness.Platform(), kLine).container.fill ==
         "link.text");
}

void TestTheTextAndTheUrlAreRanged() {
  Harness harness;
  Link &link = ContentOf<Link>(harness, "Website",
                               std::optional<std::string>("https://a.example"));
  Expect(link.Url() == std::optional<std::string>("https://a.example"));
  Expect(Is(link.SetText(""), Error::kOutOfRange));
  Expect(Is(link.SetText(std::string(256, 'a')), Error::kOutOfRange));
  Expect(Is(link.SetText("\xff"), Error::kOutOfRange));
  Expect(link.SetText(std::string(255, 'a')).has_value());
  Expect(Is(link.SetUrl("http://a.example"), Error::kOutOfRange));
  Expect(Is(link.SetUrl("https://"), Error::kOutOfRange));
  Expect(
      Is(link.SetUrl("https://" + std::string(248, 'a')), Error::kOutOfRange));
  Expect(link.Url() == std::optional<std::string>("https://a.example"));
  // The shortest URL is a scheme and a character, the longest 255 bytes.
  Expect(link.SetUrl("https://a").has_value());
  Expect(link.SetUrl("https://" + std::string(247, 'a')).has_value());
  Expect(link.SetUrl("https://b.example").has_value());
  Expect(link.SetUrl(std::nullopt).has_value());
  Expect(!link.Url().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestALinkIsAButtonInTheLinkRoleOverItsUnderlinedText();
  TestActivationCallsOnClickedAndNothingWithoutIt();
  TestVisitedIsOffUnlessTheAppTracksIt();
  TestATrackingLinkIsVisitedOnceActivatedUntilCleared();
  TestSetVisitedWorksWhetherOrNotTheLinkTracks();
  TestADisabledLinkTakesNoActivation();
  TestTheTextAndTheUrlAreRanged();
  return check_status();
}
