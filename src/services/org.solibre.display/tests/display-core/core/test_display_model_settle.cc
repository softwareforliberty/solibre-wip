// Covers: steadier-speed-checks R19, R20
//
// The model's input count and settle: the counted events each window's
// worker was sent, the settle sent each worker after the messages before it,
// and the windows a `settled` raises.
#include "core/display_model.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <string>
// jscpd:ignore-end

#include "../../../../../../tests/support/check.h"
#include "core/input_events.h"
#include "core/windows.h"
#include "model_rig.h"

// The ids, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::WindowKey;
using solibre::display::WorkerId;
using solibre::display::testing::Rig;
using solibre::display::testing::TheWindow;

void TestAPressAndReleaseOnAWindowRaiseItsInputCountByTwo() {
  Rig rig;
  static_cast<void>(rig.ConnectWithWindow());
  rig.MoveTo(100, 120, 10);
  CHECK(TheWindow(rig)->input_count == 0);
  rig.PressLeft(20);
  CHECK(TheWindow(rig)->input_count == 1);
  rig.ReleaseLeft(30);
  CHECK(TheWindow(rig)->input_count == 2);
}

void TestAKeyPressAndReleaseRaiseTheInputCountByTwo() {
  Rig rig;
  static_cast<void>(rig.ConnectWithWindow());
  rig.model.OnInput(KeyPress{.text = "a", .keysym = 0x61, .keycode = 30}, 10);
  rig.model.OnInput(KeyRelease{.keysym = 0x61, .keycode = 30}, 20);
  CHECK(TheWindow(rig)->input_count == 2);
}

void TestAKeyRepeatTheModelMakesRaisesTheInputCountByOne() {
  Rig rig;
  static_cast<void>(rig.ConnectAndRepeatA());
  CHECK(TheWindow(rig)->input_count == 2);
  rig.model.OnTime(1550);
  CHECK(TheWindow(rig)->input_count == 3);
}

void TestInputToOneWindowLeavesAnotherWindowsCountAsItWas() {
  Rig rig;
  static_cast<void>(rig.ConnectTwoWithWindows());
  rig.model.OnInput(KeyPress{.text = "a", .keysym = 0x61, .keycode = 30}, 10);
  const auto *other = rig.model.Windows().Find(WindowKey{.app = 1, .id = 1});
  const auto *focused = rig.model.Windows().Find(WindowKey{.app = 2, .id = 1});
  CHECK(other != nullptr);
  CHECK(focused != nullptr);
  CHECK(other->input_count == 0);
  CHECK(focused->input_count == 1);
}

void TestAnEventTheConnectionRefusesIsNotCounted() {
  Rig rig;
  static_cast<void>(rig.ConnectWithWindow());
  rig.output.accepting = false;
  rig.model.OnInput(KeyPress{.text = "a", .keysym = 0x61, .keycode = 30}, 10);
  CHECK(!rig.output.refused.empty());
  CHECK(TheWindow(rig)->input_count == 0);
}

void TestARiseInTheInputCountMarksTheRecordChanged() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnTime(20);
  CHECK(rig.output.records.back() == "101 1 40 72 200 100 1 ok 0 0 w\n");
  rig.model.OnInput(KeyPress{.text = "a", .keysym = 0x61, .keycode = 30}, 30);
  // The sync the key is followed by is answered, so the worker stays ok.
  rig.Settle(id, 30);
  rig.model.OnTime(1100);
  CHECK(rig.output.records.back() == "101 1 40 72 200 100 1 ok 1 0 w\n");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressAndReleaseOnAWindowRaiseItsInputCountByTwo();
  TestAKeyPressAndReleaseRaiseTheInputCountByTwo();
  TestAKeyRepeatTheModelMakesRaisesTheInputCountByOne();
  TestInputToOneWindowLeavesAnotherWindowsCountAsItWas();
  TestAnEventTheConnectionRefusesIsNotCounted();
  TestARiseInTheInputCountMarksTheRecordChanged();
  return check_status();
}
