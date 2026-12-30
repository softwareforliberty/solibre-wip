// Covers: toolkit-parts R10, R11, R14, R26, R33, R53; desktop R49
//
// The options a window is made with, and the panel window: each option sent as
// the window's `create-window` says, Escape and the owner closing a panel
// window, and each refusal that comes before anything is sent.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "application_cases.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are the interface's values and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {
// jscpd:ignore-start (each case sets up a harness as the others do)

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Key;
using solibre::toolkit::Window;
using solibre::toolkit::WindowOptions;
using solibre::toolkit::testing::ExpectAnAboutWithNoHandlerShowsTheAboutWindow;
using solibre::toolkit::testing::
    ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother;
using solibre::toolkit::testing::ExpectOnlyAShownNormalWindowOwnsAPopUpMenu;
using solibre::toolkit::testing::ExpectRemovingOneOfTwoMenusLeavesTheOtherValid;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kLetterA = 0x61;

// The window is a plain one, in the first turn; the later turns act on it.
void TestEachOptionIsSentAsTheWindowsCreateWindowSays() {
  Harness harness;
  Expect(harness.App()
             .CreateWindow("Plain", {.width = 300, .height = 200})
             .has_value());
  WindowOptions options;
  options.buttons = {.close = false, .minimize = true, .zoom = true};
  options.resizable = false;
  options.minimum = {.width = 100, .height = 80};
  Expect(harness.App()
             .CreateWindow("Odd", {.width = 300, .height = 200}, options)
             .has_value());

  Expect(harness.Run() == 1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 2);
  Expect(created.at(0).buttons == 1);
  Expect(created.at(0).resizable);
  Expect(created.at(0).min_width == 64 && created.at(0).min_height == 64);
  Expect(created.at(0).kind == app::WindowKind::kNormal);
  Expect(created.at(0).owner == -1);
  Expect(created.at(1).buttons == 6);
  Expect(!created.at(1).resizable);
  Expect(created.at(1).min_width == 100 && created.at(1).min_height == 80);
}

void TestAPanelWindowIsSentAsAPanelWithNoOwnerField() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  InTurns(harness,
          {[] {},
           [&] {
             Expect(harness.App()
                        .CreatePanelWindow(owner, "Inspector",
                                           {.width = 200, .height = 300})
                        .has_value());
           }});

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 2);
  Expect(created.at(1).kind == app::WindowKind::kPanel);
  Expect(created.at(1).title == "Inspector");
  Expect(created.at(1).owner == -1);
}

void TestEscapeClosesAPanelWindowAndReachesNoKeyHandler() {
  Harness harness;
  Window &panel = [&] -> Window & {
    auto made = harness.App().CreatePanelWindow(std::nullopt, "Tools",
                                                {.width = 200, .height = 300});
    Expect(made.has_value());
    return made->get();
  }();
  std::vector<Key> keys;
  panel.OnKey([&keys](const Key &key) { keys.push_back(key); });

  // Window 1 is the panel window: the first made.
  Expect(harness.Run({Messages(app::Key{.window = 1,
                                        .keysym = kLetterA,
                                        .text = "a",
                                        .pressed = true,
                                        .repeat = false}),
                      Messages(app::Key{.window = 1,
                                        .keysym = kEscape,
                                        .text = "",
                                        .pressed = false,
                                        .repeat = false}),
                      Messages(app::Key{.window = 1,
                                        .keysym = kEscape,
                                        .text = "",
                                        .pressed = true,
                                        .repeat = false})}) == 1);

  Expect(keys.size() == 2);
  Expect(keys.at(0).keysym == kLetterA);
  Expect(!keys.at(1).pressed && keys.at(1).keysym == kEscape);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

void TestEscapeInANormalWindowIsAKeyLikeAnyOther() {
  Harness harness;
  Window &window = harness.MakeWindow();
  int escapes = 0;
  window.OnKey([&escapes](const Key &key) {
    if (key.keysym == kEscape) {
      ++escapes;
    }
  });

  Expect(harness.Run({Messages(app::Key{.window = 1,
                                        .keysym = kEscape,
                                        .text = "",
                                        .pressed = true,
                                        .repeat = false})}) == 1);

  Expect(escapes == 1);
  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

void TestAPanelWindowsCloseHandlerCanKeepItOpenOnEscape() {
  Harness harness;
  auto made = harness.App().CreatePanelWindow(std::nullopt, "Tools",
                                              {.width = 200, .height = 300});
  Expect(made.has_value());
  made->get().OnClose([] { return false; });

  Expect(harness.Run({Messages(app::Key{.window = 1,
                                        .keysym = kEscape,
                                        .text = "",
                                        .pressed = true,
                                        .repeat = false})}) == 1);

  Expect(harness.Platform().Count<app::DestroyWindow>() == 0);
}

void TestAPanelWindowClosesWhenItsOwnerCloses() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  InTurns(harness,
          {[] {},
           [&] {
             Expect(harness.App()
                        .CreatePanelWindow(owner, "Inspector",
                                           {.width = 200, .height = 300})
                        .has_value());
           },
           [&] { owner.Close(); }});

  // The panel window and its owner, both.
  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

void TestAPanelWindowsOwnerClosingByItsButtonClosesIt() {
  Harness harness;
  Window &owner = harness.MakeWindow();
  InTurns(harness,
          {[] {},
           [&] {
             Expect(harness.App()
                        .CreatePanelWindow(owner, "Inspector",
                                           {.width = 200, .height = 300})
                        .has_value());
           },
           [] {}},
          {Messages(), Messages(app::Close{1})});

  Expect(harness.Platform().Count<app::DestroyWindow>() == 2);
}

// R14: each refusal comes before anything is sent.
void TestAnOwnerThatIsNotAShownNormalWindowIsRefused() {
  Harness harness;
  std::optional<std::reference_wrapper<Window>> panel;
  InTurns(
      harness,
      {[&] {
         // Made in this turn: the display doesn't hold it yet.
         auto fresh =
             harness.App().CreateWindow("Fresh", {.width = 300, .height = 200});
         Expect(fresh.has_value());
         Expect(Is(harness.App().CreatePanelWindow(
                       fresh->get(), "Early", {.width = 200, .height = 300}),
                   Error::kOutOfRange));
         auto first = harness.App().CreatePanelWindow(
             std::nullopt, "Tools", {.width = 200, .height = 300});
         Expect(first.has_value());
         panel = first->get();
       },
       [&] {
         // A panel window is no owner.
         Expect(Is(harness.App().CreatePanelWindow(
                       panel, "Nested", {.width = 200, .height = 300}),
                   Error::kOutOfRange));
       }});

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  // The fresh window and the panel window, but not the refused ones.
  Expect(created.size() == 2);
  Expect(created.at(1).title == "Tools");
}

// A window of the other kinds has nothing to raise to: only a normal window
// is raised.
void TestOnlyANormalWindowIsRaised() {
  Harness harness;
  Window &normal = harness.MakeWindow();
  Window *panel = nullptr;
  InTurns(harness, {[&] {
                      auto made = harness.App().CreatePanelWindow(
                          std::nullopt, "Tools", {.width = 200, .height = 300});
                      Expect(made.has_value());
                      panel = &made->get();
                    },
                    [&] {
                      Expect(panel != nullptr);
                      Expect(Is(panel->Raise(), Error::kOutOfRange));
                      Expect(normal.Raise().has_value());
                    }});
  Expect(SentOf<app::RaiseWindow>(harness.Platform()).size() == 1);
}

void TestAPanelWindowOnTheDesktopsConnectionIsRefused() {
  Harness harness(true);
  // The first turn is after the handshake, whose environment says so.
  InTurns(harness, {[&] {
            Expect(Is(harness.App().CreatePanelWindow(
                          std::nullopt, "Tools", {.width = 200, .height = 300}),
                      Error::kOutOfRange));
          }});
  Expect(SentOf<app::CreateWindow>(harness.Platform()).empty());
}

// jscpd:ignore-end

// Covers: app-framework R32: a handler runs once when the window is closed
// with `Close`, and not again when the application goes.
void TestAnOnClosedHandlerRunsOnceWhenTheWindowIsClosed() {
  int ran = 0;
  {
    Harness harness;
    Window &window = harness.MakeWindow();
    window.OnClosed([&ran] { ++ran; });
    InTurns(harness,
            {[] {}, [&] { window.Close(); }, [&] { Expect(ran == 1); }});
    Expect(ran == 1);
  }
  Expect(ran == 1);
}

// Covers: app-framework R32: a handler runs once when the close button is
// pressed.
void TestAnOnClosedHandlerRunsOnceWhenTheCloseButtonIsPressed() {
  int ran = 0;
  {
    Harness harness;
    Window &window = harness.MakeWindow();
    window.OnClosed([&ran] { ++ran; });
    InTurns(harness, {[] {}, [] {}}, {Messages(), Messages(app::Close{1})});
    Expect(ran == 1);
  }
  Expect(ran == 1);
}

// Covers: app-framework R32: a handler runs once when the window is
// destroyed with no close.
void TestAnOnClosedHandlerRunsOnceWhenTheWindowIsDestroyed() {
  int ran = 0;
  {
    Harness harness;
    Window &window = harness.MakeWindow();
    window.OnClosed([&ran] { ++ran; });
    Expect(ran == 0);
  }
  Expect(ran == 1);
}

// Covers: app-framework R32: each call adds a handler and replaces none; all
// run, in the order they were added.
void TestTwoOnClosedHandlersBothRunInTheOrderAdded() {
  std::vector<int> order;
  {
    Harness harness;
    Window &window = harness.MakeWindow();
    window.OnClosed([&order] { order.push_back(1); });
    window.OnClosed([&order] { order.push_back(2); });
    InTurns(harness, {[] {}, [&] { window.Close(); }, [] {}});
  }
  Expect((order == std::vector<int>{1, 2}));
}

}  // namespace

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnOnClosedHandlerRunsOnceWhenTheWindowIsClosed();
  TestAnOnClosedHandlerRunsOnceWhenTheCloseButtonIsPressed();
  TestAnOnClosedHandlerRunsOnceWhenTheWindowIsDestroyed();
  TestTwoOnClosedHandlersBothRunInTheOrderAdded();
  TestEachOptionIsSentAsTheWindowsCreateWindowSays();
  TestAPanelWindowIsSentAsAPanelWithNoOwnerField();
  TestEscapeClosesAPanelWindowAndReachesNoKeyHandler();
  TestEscapeInANormalWindowIsAKeyLikeAnyOther();
  TestAPanelWindowsCloseHandlerCanKeepItOpenOnEscape();
  TestAPanelWindowClosesWhenItsOwnerCloses();
  TestAPanelWindowsOwnerClosingByItsButtonClosesIt();
  TestAnOwnerThatIsNotAShownNormalWindowIsRefused();
  TestOnlyANormalWindowIsRaised();
  TestAPanelWindowOnTheDesktopsConnectionIsRefused();
  ExpectAnAboutWithNoHandlerShowsTheAboutWindow();
  ExpectRemovingOneOfTwoMenusLeavesTheOtherValid();
  ExpectOnlyAShownNormalWindowOwnsAPopUpMenu();
  ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother();
  return check_status();
}
