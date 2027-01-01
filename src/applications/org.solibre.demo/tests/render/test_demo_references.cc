// Covers: toolkit-showcase R43, Q3
//
// The demo's reference cases over the whole scene worker: each page at the
// window's size, the dark theme, the compact strip with a tooltip and its
// pop-up, the narrow window and its overlay, the sidebar's search, a child row
// chosen, the Controls page's pop-up menu, the dialog and the window at scale
// 2, each drawn as the worker draws it and matched with its reference. With
// WRITE_REFERENCES named, a run writes them.
// jscpd:ignore-start (each test names the headers it uses)
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "demo_joined.h"
#include "demo_shot.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are scales, sizes in units and the spec's pages.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::demo::testing::Case;
using solibre::demo::testing::ClickRow;
using solibre::demo::testing::ClickStrip;
using solibre::demo::testing::DemoJoined;
using solibre::demo::testing::kControls;
using solibre::demo::testing::kText;
using solibre::demo::testing::kWindow;
using solibre::demo::testing::kWindowsPage;
using solibre::demo::testing::LastField;
using solibre::demo::testing::PressButton;
using solibre::demo::testing::StripButton;
using solibre::display::RectF;
using solibre::display::Variant;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
using solibre::toolkit::testing::FocusAndClick;

// The references of the eight pages, in the sidebar's order.
constexpr std::array<const char *, 8> kPageReferences = {"demo-text",
                                                         "demo-controls",
                                                         "demo-collections",
                                                         "demo-icons-images",
                                                         "demo-layout",
                                                         "demo-window-parts",
                                                         "demo-windows-dialogs",
                                                         "demo-behavior"};

// The pointer over the middle of the box.
void HoverOver(Case &shot, const RectF &box) {
  Expect(shot.Joined()
             .stage.Core()
             .OnCore(solibre::toolkit::testing::At(
                 worker_if::PointerKind::kMotion, box))
             .has_value());
}

// The 500 ms of a tooltip's delay, and a little over, in microseconds.
constexpr std::int64_t kTooltipDelay = 600000;

// The pop-up the app asked the worker to open: its id.
std::uint32_t OpenedPopUp(const solibre::toolkit::testing::Loopback &loop) {
  for (const auto &message : loop.Sent()) {
    if (const auto *open = std::get_if<app::OpenPopUp>(&message)) {
      return open->pop_up;
    }
  }
  return 0;
}

// The pop-up the app opened, which must be open: its id. The pointer is then
// over the pop-up at `y`, in 1/256 units, as the core's first event for its
// window, which the worker draws it for.
std::uint32_t HoverOpenedPopUp(Case &shot, std::int32_t y) {
  const std::uint32_t pop_up = OpenedPopUp(shot.Loop());
  Expect(pop_up != 0);
  Expect(shot.Joined()
             .stage.Core()
             .OnCore(worker_if::Pointer{.window = pop_up,
                                        .kind = worker_if::PointerKind::kMotion,
                                        .button = worker_if::Button::kLeft,
                                        .x = 24 * 256,
                                        .y = y,
                                        .time = 0})
             .has_value());
  return pop_up;
}

// Covers: toolkit-showcase R43: each of the eight pages at the window's size,
// light.
void TestEachPageMatchesItsReference() {
  for (std::size_t page = 0; page < kPageReferences.size(); ++page) {
    Case shot(1, page);
    shot.Finish();
    const Image image = shot.Tree(Variant::kLight);
    Expect(image.width == 900 && image.height == 640);
    Expect(MatchesReference(kPageReferences.at(page), image),
           kPageReferences.at(page));
  }
}

// Covers: toolkit-showcase R43: the Text page, dark.
void TestTheDarkTextPageMatchesItsReference() {
  Case shot;
  shot.Finish();
  Expect(MatchesReference("demo-dark", shot.Tree(Variant::kDark)));
}

// Covers: toolkit-showcase R43: the window at 640 by 640 units is compact, and
// a tooltip is shown beside the strip row the pointer rests on.
void TestTheCompactWindowWithATooltipMatchesItsReference() {
  Case shot(1, kControls, {.width = 640, .height = 640});
  shot.Step([&shot] {
    HoverOver(shot, shot.Box(StripButton(shot.Loop(), "Controls")));
  });
  shot.Wait(kTooltipDelay);
  shot.Finish();
  Expect(MatchesReference("demo-compact", shot.Frame(kWindow)));
}

// Covers: toolkit-showcase R43, R17: a click on the Controls row of the
// compact strip opens the pop-up menu of its children, beside the strip.
void TestTheCompactPopUpMatchesItsReference() {
  Case shot(1, kControls, {.width = 640, .height = 640});
  shot.Focus();
  std::uint32_t pop_up = 0;
  shot.Step([&shot] { ClickStrip(shot, "Controls"); });
  // The pointer over the pop-up's second row.
  shot.Step([&shot, &pop_up] { pop_up = HoverOpenedPopUp(shot, 40 * 256); });
  shot.Finish();
  Expect(MatchesReference("demo-compact-pop-up", shot.Frame(pop_up)));
}

// Covers: toolkit-showcase R43, R19, R20: the window at its least size has
// its sidebar hidden behind the menu button, and the button opens the
// overlay.
void TestTheNarrowWindowAndItsOverlayMatchTheirReferences() {
  Case shot(1, kText, {.width = 360, .height = 480});
  shot.Finish();
  Expect(MatchesReference("demo-narrow", shot.Tree(Variant::kLight)));

  Case opened(1, kText, {.width = 360, .height = 480});
  opened.Step([&opened] { ClickRow(opened, "Menu"); });
  opened.Finish();
  Expect(MatchesReference("demo-narrow-overlay", opened.Tree(Variant::kLight)));
}

// A key as the core sends it: the press and the release.
void Type(DemoJoined &joined, std::uint32_t keysym, const std::string &text,
          bool shifted = false) {
  constexpr std::uint32_t kShift = 0xffe1;
  auto &core = joined.stage.Core();
  if (shifted) {
    Expect(core.OnCore(worker_if::Key{.window = kWindow,
                                      .keysym = kShift,
                                      .text = "",
                                      .pressed = true})
               .has_value());
  }
  Expect(core.OnCore(worker_if::Key{.window = kWindow,
                                    .keysym = keysym,
                                    .text = text,
                                    .pressed = true})
             .has_value());
  Expect(core.OnCore(worker_if::Key{.window = kWindow,
                                    .keysym = keysym,
                                    .text = text,
                                    .pressed = false})
             .has_value());
  if (shifted) {
    Expect(core.OnCore(worker_if::Key{.window = kWindow,
                                      .keysym = kShift,
                                      .text = "",
                                      .pressed = false})
               .has_value());
  }
}

// Covers: toolkit-showcase R43, R7, R16: `Switch` typed into the sidebar's
// search field leaves the rows that match.
void TestTheSearchMatchesItsReference() {
  Case shot;
  shot.Step([&shot] {
    const std::uint32_t field = LastField(shot.Loop(), "Search");
    Expect(field != 0);
    FocusAndClick(shot.Joined().stage, shot.Box(field));
    Type(shot.Joined(), 0x53, "S", true);
    for (const char letter : std::string("witch")) {
      Type(shot.Joined(), static_cast<std::uint32_t>(letter),
           std::string(1, letter));
    }
  });
  shot.Finish();
  Expect(MatchesReference("demo-search", shot.Tree(Variant::kLight)));
}

// Covers: toolkit-showcase R43, R13: the Controls row expanded and its child
// row `Switch` chosen: the page is scrolled to the section, as the worker
// draws it.
// Covers: basic-widgets R43
void TestTheNestedRowMatchesItsReference() {
  Case shot;
  shot.Step([&shot] { PressButton(shot, "Expand Controls"); });
  shot.Step([&shot] { PressButton(shot, "Switch"); });
  shot.Finish();
  Expect(MatchesReference("demo-nested", shot.Frame(kWindow)));
}

// The pop-up of the Controls page's `Pop-up` button, open, with the pointer
// over its second item.
Image PopUpMenuImage() {
  constexpr std::int32_t kOverSecond = 40 * 256;
  constexpr std::int64_t kScrolled = 2000000;
  Case shot(1, kControls);
  shot.Focus();
  std::uint32_t pop_up = 0;
  // The button is far down the page: its child row scrolls the page to it.
  shot.Step([&shot] { PressButton(shot, "Expand Controls"); });
  shot.Step([&shot] { PressButton(shot, "Pop-up menu"); });
  shot.Wait(kScrolled);
  shot.Step([&shot] { PressButton(shot, "Pop-up"); });
  shot.Step([&shot, &pop_up] { pop_up = HoverOpenedPopUp(shot, kOverSecond); });
  shot.Finish();
  return shot.Frame(pop_up);
}

// The dialog `Show Dialog` opens, as the worker drew it.
Image DialogImage() {
  constexpr std::uint32_t kDialog = 2;
  Case shot(1, kWindowsPage);
  shot.Step([&shot] { PressButton(shot, "Show Dialog"); });
  // The core gives the dialog the size it asked for.
  shot.Step([&shot] {
    Expect(shot.Joined()
               .stage.Core()
               .OnCore(worker_if::Resize{
                   .window = kDialog, .width = 420, .height = 160})
               .has_value());
  });
  shot.Finish();
  return shot.Frame(kDialog);
}

// Covers: toolkit-showcase R43: the Controls page's pop-up menu and the
// Windows & dialogs page's destructive dialog, retaken from the new pages.
void TestThePopUpMenuAndTheDialogMatchTheirReferences() {
  Expect(MatchesReference("pop-up-menu", PopUpMenuImage()));
  Expect(MatchesReference("destructive-dialog", DialogImage()));
}

// Covers: toolkit-showcase R43: the Text page at scale 2.
void TestTheDemoAtScaleTwoMatchesItsReference() {
  Case shot(2);
  shot.Finish();
  const Image image = shot.Tree(Variant::kLight);
  Expect(image.width == 1800 && image.height == 1280);
  Expect(MatchesReference("demo-scale-2", image));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachPageMatchesItsReference();
  TestTheDarkTextPageMatchesItsReference();
  TestTheCompactWindowWithATooltipMatchesItsReference();
  TestTheCompactPopUpMatchesItsReference();
  TestTheNarrowWindowAndItsOverlayMatchTheirReferences();
  TestTheSearchMatchesItsReference();
  TestTheNestedRowMatchesItsReference();
  TestThePopUpMenuAndTheDialogMatchTheirReferences();
  TestTheDemoAtScaleTwoMatchesItsReference();
  return check_status();
}
