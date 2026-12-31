// Covers: basic-widgets R28
//
// The stepper over the whole app and worker.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "solibre/toolkit/stepper.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"
// jscpd:ignore-end

// The numbers are sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Stepper;
using solibre::toolkit::Window;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::TypeInto;

constexpr std::uint32_t kWindow = 1;

// The window of a rig.
Window &MadeWindow(JoinedRig &rig) {
  auto made = rig.joined.application.CreateWindow(
      "Stepper", {.width = 320, .height = 200});
  Expect(made.has_value());
  return made->get();
}

// A window of a stepper, whose field has the focus once the window does, and
// which has an undo stack.
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(AppStage("")),
        window(MadeWindow(*this)),
        stack(window.UndoStack()) {
    KeepFrames(*this);
    auto content = window.SetContent(std::make_unique<Stepper>());
    Expect(content.has_value());
    stepper = &content->get();
  }

  Window &window;
  solibre::undo::UndoStack &stack;
  Stepper *stepper = nullptr;
};

void TestTypedTextJoinsNoStepOfTheWindowsUndoStack() {
  Rig rig;
  rig.Loop().Then([&rig] { TypeInto(rig, kWindow, "5"); });

  rig.RunWithNothingRejected();

  // The field took the key, and the window's stack holds no step of it.
  Expect(rig.stepper->Value() != 0);
  Expect(!rig.stack.CanUndo());
}

}  // namespace

int main() {
  TestTypedTextJoinsNoStepOfTheWindowsUndoStack();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
