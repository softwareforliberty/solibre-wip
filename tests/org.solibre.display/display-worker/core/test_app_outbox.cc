// Covers: toolkit-demo R34, R42, R47, R48, scene-workers R6; desktop R28,
// R33, R34
//
// What the worker sends its app when the app's connection is full: the
// newest `edited` of each field, `rows-wanted` of each list and `resized` of
// each window are kept, and one due `ping`, which goes first; every other
// message is dropped, and nothing is sent out of order.
#include "core/app_outbox.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "fake_output.h"
#include "protocol/app.h"

// The numbers are the cases' ids, serials and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppOutbox;
using solibre::display::testing::FakeWorkerOutput;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

using Log = std::vector<std::string>;

// An outbox over a connection that takes nothing until a case gives it room.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FullConnection {
  FullConnection() { output.SetAppRoom(0); }

  FakeWorkerOutput output;
  AppOutbox outbox{output};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestMessagesTheConnectionTakesGoAtOnceInOrder() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{1, 4, app::RegionKind::kPressed, 0});
  outbox.Send(app::Edited{1, 5, 2, "ab"});
  outbox.Send(app::Resized{1, 300, 200});

  Expect(output.Log() ==
         (Log{"app region 4 pressed", "app edited 1 5 serial 2 ab",
              "app resized 1 300x200"}));
  Expect(!outbox.WantsWritable());
}

void TestAFullConnectionKeepsTheNewestOfEachFieldListAndWindow() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(app::Edited{1, 6, 1, "x"});
  full.outbox.Send(app::Edited{1, 5, 2, "ab"});
  full.outbox.Send(app::RowsWanted{1, 7, 0, 9});
  full.outbox.Send(app::RowsWanted{1, 7, 10, 19});
  full.outbox.Send(app::Resized{1, 300, 200});
  full.outbox.Send(app::Resized{2, 100, 100});
  // jscpd:ignore-start (each case sets itself up, so that it reads alone)
  full.outbox.Send(app::Resized{1, 320, 240});
  Expect(full.outbox.WantsWritable());

  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());

  Expect(full.output.Log() ==
         (Log{"app edited 1 6 serial 1 x", "app edited 1 5 serial 2 ab",
              "app rows-wanted 1 7 10-19", "app resized 2 100x100",
              "app resized 1 320x240"}));
  // jscpd:ignore-end
  Expect(!full.outbox.WantsWritable());
}

void TestAFullConnectionDropsEveryOtherMessage() {
  FullConnection full;
  full.outbox.Send(app::Region{1, 4, app::RegionKind::kClicked, 1});
  full.outbox.Send(app::Key{1, 65, "a", true});
  full.outbox.Send(app::Focus{1, true});
  full.outbox.Send(app::Close{1});
  full.outbox.Send(app::Submitted{1, 5});

  Expect(!full.outbox.WantsWritable());
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().empty());
}

void TestAMessageNeverGoesAheadOfOneKept() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  // The connection drains, but the kept message goes first.
  full.output.SetAppRoom(-1);
  full.outbox.Send(app::Region{1, 4, app::RegionKind::kClicked, 1});
  full.outbox.Send(app::Edited{1, 6, 1, "b"});
  Expect(full.output.Log().empty());

  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app edited 1 6 serial 1 b"}));
}

void TestAConnectionThatTakesSomeKeepsTheRest() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(app::Edited{1, 6, 1, "b"});
  full.outbox.Send(app::Edited{1, 7, 1, "c"});

  full.output.SetAppRoom(2);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app edited 1 6 serial 1 b"}));
  Expect(full.outbox.WantsWritable());

  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().back() == "app edited 1 7 serial 1 c");
  Expect(!full.outbox.WantsWritable());
}

void TestAPingTheConnectionTakesIsReportedAtOnce() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{1, 4, app::RegionKind::kClicked, 1});

  Expect(outbox.SendPing(3) == std::optional<std::uint32_t>(3));
  Expect(output.Log() == (Log{"app region 4 clicked", "app ping 3"}));
  Expect(!outbox.WantsWritable());
}

void TestAPingTheConnectionCannotTakeIsKeptAndSentFirst() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  Expect(!full.outbox.SendPing(4).has_value());
  Expect(full.outbox.WantsWritable());

  full.output.SetAppRoom(-1);
  Expect(full.outbox.OnWritable() == std::optional<std::uint32_t>(4));
  Expect(full.output.Log() == (Log{"app ping 4", "app edited 1 5 serial 1 a"}));
  Expect(!full.outbox.WantsWritable());
}

void TestAKeptPingStaysKeptUntilTheConnectionTakesIt() {
  FullConnection full;
  Expect(!full.outbox.SendPing(4).has_value());

  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.outbox.WantsWritable());
  full.output.SetAppRoom(1);
  Expect(full.outbox.OnWritable() == std::optional<std::uint32_t>(4));
  Expect(full.output.Log() == (Log{"app ping 4"}));
}

void TestAPingWaitsBehindMessagesKeptBeforeIt() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.output.SetAppRoom(-1);
  // The connection can take it now, but a kept message is waiting: the ping
  // is kept with it, and goes first, as the ping always does.
  Expect(!full.outbox.SendPing(9).has_value());
  Expect(full.output.Log().empty());
}

void TestTakeGaveSaysWhetherAnyMessageWasGivenSinceTheLastCall() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Expect(!outbox.TakeGave());
  output.SetAppRoom(0);
  outbox.Send(app::Region{1, 4, app::RegionKind::kPressed, 0});
  Expect(outbox.TakeGave());
  Expect(!outbox.TakeGave());
  Expect(!outbox.SendPing(1).has_value());
  Expect(!outbox.TakeGave());
}

void TestAClosedOutboxKeepsAndSendsNothing() {
  FullConnection full;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  Expect(!full.outbox.SendPing(2).has_value());
  full.outbox.Close();

  Expect(!full.outbox.WantsWritable());
  full.output.SetAppRoom(-1);
  full.outbox.Send(app::Region{1, 4, app::RegionKind::kPressed, 0});
  Expect(!full.outbox.SendPing(3).has_value());
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().empty());
  Expect(!full.outbox.WantsWritable());
}

// Covers: desktop R28: a `picked` waits for an app whose connection is full,
// and goes when it can take it.
void TestAPickedWaitsForAConnectionThatIsFull() {
  FullConnection full;
  full.outbox.Send(app::Picked{7});
  Expect(full.outbox.WantsWritable());
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log() == Log{"app picked 7"});
  Expect(!full.outbox.WantsWritable());
}

// Covers: desktop R28: one each of `quit`, `reopen` and `settings` and 32
// `picked` are kept, in order, and a 33rd `picked` is dropped.
void TestTheKeptMessagesOfAnAppAreOneEachAndThirtyTwoPicked() {
  FullConnection full;
  full.outbox.Send(app::Quit{});
  full.outbox.Send(app::Quit{});
  full.outbox.Send(app::Reopen{});
  full.outbox.Send(app::Settings{});
  full.outbox.Send(app::Settings{});
  for (std::uint32_t item = 1; item <= 33; ++item) {
    full.outbox.Send(app::Picked{item});
  }
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Log expected{"app quit", "app reopen", "app settings"};
  for (std::uint32_t item = 1; item <= 32; ++item) {
    expected.push_back("app picked " + std::to_string(item));
  }
  Expect(full.output.Log() == expected);
}

// Covers: desktop R28: a message that goes ahead of none kept, and the rest
// of the kept ones after a refusal, stay in order.
void TestKeptAppMessagesGoBeforeLaterOnesAndTheRestStayKept() {
  FullConnection full;
  full.outbox.Send(app::Picked{1});
  full.outbox.Send(app::Picked{2});
  full.outbox.Send(app::Picked{3});
  full.output.SetAppRoom(2);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log() == (Log{"app picked 1", "app picked 2"}));
  Expect(full.outbox.WantsWritable());
  full.outbox.Send(app::Picked{4});
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().at(2) == "app picked 3");
  Expect(full.output.Log().at(3) == "app picked 4");
}

// Covers: desktop R33, R34: the desktop's newest `found-app` and `app-state`
// of each app are kept.
void TestTheNewestFoundAppAndStateOfEachAppAreKept() {
  FullConnection full;
  full.outbox.Send(app::FoundApp{1, 3, "a", "A", "", ""});
  full.outbox.Send(app::FoundApp{2, 3, "b", "B", "", ""});
  full.outbox.Send(app::FoundApp{1, 3, "c", "C", "", ""});
  full.outbox.Send(app::AppState{1, app::RunState::kStarting, 0});
  full.outbox.Send(app::AppState{1, app::RunState::kRunning, 1});
  full.outbox.Send(app::AppState{2, app::RunState::kStopped, 0});
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log() ==
         (Log{"app found-app 2 of 3 b", "app found-app 1 of 3 c",
              "app app-state 1 running 1", "app app-state 2 stopped 0"}));
}

// Covers: desktop R33, R34: the newest focused set is kept whole, a
// `focused-app` starting a new one that drops what was kept of the last, and
// one `dismiss`.
void TestAFocusedAppStartsANewFocusedSetAndOneDismissIsKept() {
  FullConnection full;
  full.output.SetAppRoom(1);
  full.outbox.Send(app::FocusedApp{1, false});
  full.outbox.Send(app::FocusedMenu{0, "File", {}});
  full.outbox.Send(app::Dismiss{});
  full.outbox.Send(app::FocusedApp{2, true});
  full.outbox.Send(app::FocusedMenu{0, "Edit", {}});
  full.outbox.Send(app::FocusedMenusEnd{});
  full.outbox.Send(app::Dismiss{});
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(
      full.output.Log() ==
      (Log{"app focused-app 1", "app focused-app 2 settings",
           "app focused-menu 0 Edit", "app focused-menus-end", "app dismiss"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestMessagesTheConnectionTakesGoAtOnceInOrder();
  TestAFullConnectionKeepsTheNewestOfEachFieldListAndWindow();
  TestAFullConnectionDropsEveryOtherMessage();
  TestAMessageNeverGoesAheadOfOneKept();
  TestAConnectionThatTakesSomeKeepsTheRest();
  TestAPingTheConnectionTakesIsReportedAtOnce();
  TestAPingTheConnectionCannotTakeIsKeptAndSentFirst();
  TestAKeptPingStaysKeptUntilTheConnectionTakesIt();
  TestAPingWaitsBehindMessagesKeptBeforeIt();
  TestTakeGaveSaysWhetherAnyMessageWasGivenSinceTheLastCall();
  TestAClosedOutboxKeepsAndSendsNothing();
  TestAPickedWaitsForAConnectionThatIsFull();
  TestTheKeptMessagesOfAnAppAreOneEachAndThirtyTwoPicked();
  TestKeptAppMessagesGoBeforeLaterOnesAndTheRestStayKept();
  TestTheNewestFoundAppAndStateOfEachAppAreKept();
  TestAFocusedAppStartsANewFocusedSetAndOneDismissIsKept();
  return check_status();
}
