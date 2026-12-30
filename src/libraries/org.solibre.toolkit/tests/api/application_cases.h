// The cases of the application and its windows that more than one test
// program runs: each program mutates the whole of `application.cc` and
// `window.cc`, so each must show what of them it is to kill.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_APPLICATION_CASES_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_APPLICATION_CASES_H_

#include <cstdint>

#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/menu.h"
#include "solibre/toolkit/pop_up_menu.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"

namespace solibre::toolkit::testing {

using ::solibre::testing::Expect;

// The numbers are ids, sizes and points of the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

/// Covers: toolkit-parts R33: an About of the worker with no handler of the
/// app's shows the toolkit's About window.
inline void ExpectAnAboutWithNoHandlerShowsTheAboutWindow() {
  namespace app = solibre::display::protocol::app;
  Harness harness;
  app::Environment environment{.scale = 256,
                               .width = 1280,
                               .height = 720,
                               .desktop = false,
                               .bundle = "/b.app"};
  environment.about.name = "Demo";

  Expect(harness.Run({Messages(environment), Messages(app::About{})}) == 1);

  const auto created = SentOf<app::CreateWindow>(harness.Platform());
  Expect(created.size() == 1 && created.at(0).title == "About Demo");
}

/// Covers: desktop R49 (S24): a menu removed goes alone, and the app's other
/// menu is still its own.
inline void ExpectRemovingOneOfTwoMenusLeavesTheOtherValid() {
  namespace app = solibre::display::protocol::app;
  Harness harness;
  auto first = harness.App().AddMenu("First");
  auto second = harness.App().AddMenu("Second");
  Expect(first.has_value() && second.has_value());
  harness.App().Post([&] {
    harness.App().Post([&] {
      second->get().Remove();
      Expect(first->get().SetTitle("Same").has_value());
    });
  });

  Expect(harness.Run({Messages(), Messages()}) == 1);

  const auto removes = SentOf<app::RemoveMenu>(harness.Platform());
  Expect(removes.size() == 1 && removes.at(0).menu == 1);
}

/// Covers: toolkit-parts R26: a pop-up menu shows over a normal window of the
/// app that the display holds, and over no other kind.
inline void ExpectOnlyAShownNormalWindowOwnsAPopUpMenu() {
  Harness harness;
  Window &normal = harness.MakeWindow();
  PopUpMenu<int> menu(harness.App());
  Expect(menu.AddItem("First", "", 10).has_value());
  Window *panel = nullptr;
  InTurns(harness,
          {[&] {
             auto made = harness.App().CreatePanelWindow(
                 std::nullopt, "Tools", {.width = 200, .height = 300});
             Expect(made.has_value());
             panel = &made->get();
           },
           [&] {
             Expect(panel != nullptr);
             Expect(Is(menu.Show(*panel, Point{.x = 1, .y = 1}),
                       Error::kOutOfRange));
             Expect(menu.Show(normal, Point{.x = 1, .y = 1}).has_value());
           }});
}

/// Covers: toolkit-parts R53: a window makes its own undo stack on first use,
/// keeps it, and takes another stack in its place.
inline void ExpectAWindowsUndoStackIsItsOwnUntilItIsGivenAnother() {
  Harness harness;
  Window &window = harness.MakeWindow();
  Window &fresh = harness.MakeWindow();
  // A stack that outlives the windows using it: the app's.
  undo::UndoStack &shared = harness.App().UndoStack();

  fresh.SetUndoStack(shared);
  Expect(&fresh.UndoStack() == &shared);
  undo::UndoStack &own = window.UndoStack();
  Expect(&window.UndoStack() == &own && &own != &shared);
  window.SetUndoStack(shared);
  Expect(&window.UndoStack() == &shared);
  window.SetUndoStack(shared);
  Expect(&window.UndoStack() == &shared);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_APPLICATION_CASES_H_
