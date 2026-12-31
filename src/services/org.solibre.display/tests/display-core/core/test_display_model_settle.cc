// Covers: steadier-speed-checks R19, R20
//
// The model's input count and settle: the counted events each window's
// worker was sent, the settle sent each worker after the messages before it,
// and the windows a `settled` raises.
#include "core/display_model.h"

// jscpd:ignore-start (each file names the standard headers it uses)
#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "../../../../../../tests/support/check.h"
#include "core/input_events.h"
#include "core/windows.h"
#include "model_rig.h"
#include "protocol/worker.h"

// The ids, sizes and times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace worker = solibre::display::protocol::worker;

using solibre::display::InputEvent;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::WindowKey;
using solibre::display::WorkerId;
using solibre::display::testing::Rig;
using solibre::display::testing::TheWindow;

// Whether the one line printed is the protocol error of a `settled` with no
// settle outstanding.
bool PrintedTheSettledError(const Rig &rig) {
  return rig.output.printed.size() == 1 &&
         rig.output.printed.front().contains(
             "settled with no settle outstanding");
}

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

// The index of the first message of type T the fake output was sent, or the
// number of messages when none was.
template <typename T>
std::size_t FirstIndexOf(const Rig &rig) {
  std::size_t index = 0;
  for (const auto &item : rig.output.sent) {
    if (std::holds_alternative<T>(item.message)) {
      return index;
    }
    ++index;
  }
  return index;
}

void TestTheEventsOfASettleRequestAreSentBeforeAnySettle() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  const std::vector<InputEvent> events{
      KeyPress{.text = "a", .keysym = 0x61, .keycode = 30},
      KeyRelease{.keysym = 0x61, .keycode = 30}};
  rig.model.OnSettleRequest(events, 10);
  CHECK(rig.output.To<worker::Key>(id).size() == 2);
  CHECK(rig.output.To<worker::Settle>(id).size() == 1);
  CHECK(FirstIndexOf<worker::Key>(rig) < FirstIndexOf<worker::Settle>(rig));
  CHECK(TheWindow(rig)->input_count == 2);
}

void TestOneSettleGoesToEachWorkerWithAWindowAfterTheMessagesBefore() {
  Rig rig;
  const auto [first, second] = rig.ConnectTwoWithWindows();
  const std::size_t before = rig.output.sent.size();
  rig.model.OnSettleRequest({}, 10);
  CHECK(rig.output.To<worker::Settle>(first).size() == 1);
  CHECK(rig.output.To<worker::Settle>(second).size() == 1);
  // The request sent nothing before its first settle.
  CHECK(FirstIndexOf<worker::Settle>(rig) == before);
}

void TestNoSettleGoesToAWorkerWithNoPidOrNoWindow() {
  Rig rig;
  rig.Adopt();
  const WorkerId no_pid = rig.output.starts.back().second;
  const WorkerId no_window = rig.Connect(6);
  rig.model.OnSettleRequest({}, 10);
  CHECK(rig.output.To<worker::Settle>(no_pid).empty());
  CHECK(rig.output.To<worker::Settle>(no_window).empty());
  CHECK(rig.output.Of<worker::Settle>().empty());
}

void TestASettleTheConnectionRefusesIsNotCountedAsSent() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.output.accepting = false;
  rig.model.OnSettleRequest({}, 10);
  CHECK(!rig.output.refused.empty());
  rig.output.accepting = true;
  // The settle was dropped, so a `settled` answers none.
  rig.model.OnWorker(id, worker::Settled{}, 20);
  CHECK(PrintedTheSettledError(rig));
}

const solibre::display::Window *WindowOf(const Rig &rig, std::uint32_t id) {
  return rig.model.Windows().Find(WindowKey{.app = 1, .id = id});
}

void TestASettledRaisesEachWindowOfTheWorkerByOne() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.Open(id, 2, 5);
  rig.model.OnSettleRequest({}, 10);
  rig.Settle(id, 10);
  rig.model.OnWorker(id, worker::Settled{}, 20);
  CHECK(WindowOf(rig, 1)->settled_count == 1);
  CHECK(WindowOf(rig, 2)->settled_count == 1);
}

void TestASettledDoesNotRaiseAWindowMadeAfterItsSettle() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnSettleRequest({}, 10);
  rig.Open(id, 2, 15);
  rig.model.OnWorker(id, worker::Settled{}, 20);
  CHECK(WindowOf(rig, 1)->settled_count == 1);
  CHECK(WindowOf(rig, 2)->settled_count == 0);
}

void TestARiseInTheSettledCountMarksTheRecordChanged() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnTime(20);
  CHECK(rig.output.records.back() == "101 1 40 72 200 100 1 ok 0 0 w\n");
  rig.model.OnSettleRequest({}, 30);
  rig.Settle(id, 30);
  rig.model.OnWorker(id, worker::Settled{}, 40);
  rig.model.OnTime(1100);
  CHECK(rig.output.records.back() == "101 1 40 72 200 100 1 ok 0 1 w\n");
}

void TestASettledWithNoSettleOutstandingIsAProtocolError() {
  Rig rig;
  const WorkerId id = rig.ConnectWithWindow();
  rig.model.OnWorker(id, worker::Settled{}, 20);
  CHECK(PrintedTheSettledError(rig));
  CHECK(WindowOf(rig, 1)->settled_count == 0);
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
  TestTheEventsOfASettleRequestAreSentBeforeAnySettle();
  TestOneSettleGoesToEachWorkerWithAWindowAfterTheMessagesBefore();
  TestNoSettleGoesToAWorkerWithNoPidOrNoWindow();
  TestASettleTheConnectionRefusesIsNotCountedAsSent();
  TestASettledRaisesEachWindowOfTheWorkerByOne();
  TestASettledDoesNotRaiseAWindowMadeAfterItsSettle();
  TestARiseInTheSettledCountMarksTheRecordChanged();
  TestASettledWithNoSettleOutstandingIsAProtocolError();
  return check_status();
}
