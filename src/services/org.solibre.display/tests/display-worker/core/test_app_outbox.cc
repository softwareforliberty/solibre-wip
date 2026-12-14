// Covers: toolkit-demo R34, R42, R47, R48, scene-workers R6; desktop R28,
// R33, R34; system-settings R8, R12, R28
//
// What the worker sends its app when the app's connection is full: the
// newest `edited` of each field, `rows-wanted` of each list and `resized` of
// each window are kept, and one due `ping`, which goes first; every other
// message is dropped, and nothing is sent out of order.
#include "core/app_outbox.h"

#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/area_editor.h"
#include "fake_output.h"
#include "protocol/app.h"
#include "scene/text_rope.h"
#include "shown_text.h"

// The numbers are the cases' ids, serials and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppOutbox;
using solibre::display::AreaChange;
using solibre::display::scene::TextRope;
using solibre::display::testing::EditOf;
using solibre::display::testing::FakeWorkerOutput;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

using Log = std::vector<std::string>;

// An outbox over a connection that takes nothing until a case gives it room.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FullConnection {
  FullConnection() { output.SetAppRoom(0); }

  // The connection takes everything now, and the outbox writes what it holds.
  void GiveRoomAndWrite() {
    output.SetAppRoom(-1);
    Expect(!outbox.OnWritable().has_value());
  }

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
  full.outbox.Send(app::Resized{1, 320, 240});
  Expect(full.outbox.WantsWritable());

  full.GiveRoomAndWrite();

  Expect(full.output.Log() ==
         (Log{"app edited 1 6 serial 1 x", "app edited 1 5 serial 2 ab",
              "app rows-wanted 1 7 10-19", "app resized 2 100x100",
              "app resized 1 320x240"}));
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
  full.GiveRoomAndWrite();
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

  full.GiveRoomAndWrite();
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
  full.GiveRoomAndWrite();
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
  full.GiveRoomAndWrite();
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
  full.GiveRoomAndWrite();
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
  full.GiveRoomAndWrite();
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
  full.GiveRoomAndWrite();
  Expect(
      full.output.Log() ==
      (Log{"app focused-app 1", "app focused-app 2 settings",
           "app focused-menu 0 Edit", "app focused-menus-end", "app dismiss"}));
}

// ----- A text area's edits and answers (text-editor R9, R15, R24).

// The text an area holds as the cases edit it, which an edit replaces.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Area {
  TextRope text;

  // The edit that puts `put` over `[start, end)` of the text.
  AreaChange Edit(std::size_t start, std::size_t end, std::string_view put) {
    return EditOf(text, start, end, put);
  }
  // The edit that puts `put` at the end.
  AreaChange Append(std::string_view put) {
    return Edit(text.Size(), text.Size(), put);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The line the fake logs for an inline `area-edited` of area 5 of window 1.
std::string Edited(std::uint32_t serial, std::size_t start, std::size_t end,
                   const std::string &text) {
  return "app area-edited 1 5 serial " + std::to_string(serial) + " [" +
         std::to_string(start) + "," + std::to_string(end) + ") \"" + text +
         "\"";
}

void TestAnAreaEditGoesAtOnceWhenTheConnectionTakesIt() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Area area;
  outbox.SendAreaEdit(1, 5, 1, area.Append("ab"));
  Expect(output.Log() == Log{Edited(1, 0, 0, "ab")});
  Expect(!outbox.WantsWritable());
  Expect(output.Seals() == 0);
}

void TestAnAreaEditIsKeptForAFullConnectionAndSentInOrder() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{Edited(1, 0, 0, "a"), Edited(2, 1, 1, "b")}));
  Expect(!full.outbox.WantsWritable());
}

// Covers: text-editor R24: a `picked` kept after edits is sent after them,
// and the edits made after it are sent after it.
void TestAPickedKeptAfterEditsIsSentAfterThemAndBeforeLaterOnes() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  full.outbox.Send(app::Picked{7});
  full.outbox.SendAreaEdit(1, 5, 3, area.Append("c"));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{Edited(1, 0, 0, "a"), Edited(2, 1, 1, "b"),
                                   "app picked 7", Edited(3, 2, 2, "c")}));
}

// Covers: text-editor R9: any kept message is a barrier, a field's `edited`
// among them.
void TestAFieldsEditedKeptBetweenAreaEditsIsAlsoABarrier() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.Send(app::Edited{1, 6, 1, "f"});
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{Edited(1, 0, 0, "a"), "app edited 1 6 serial 1 f",
              Edited(2, 1, 1, "b")}));
}

// Covers: text-editor R9: the answer kept for an area is the newest, in the
// place it was kept, and a barrier.
void TestTheNewestAnswerOfAnAreaIsKeptInPlaceAndIsABarrier() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.Send(app::AreaSet{1, 5});
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  full.outbox.Send(app::AreaRefused{1, 5, app::AreaRefusal::kStale});
  full.outbox.Send(app::AreaSet{1, 6});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{Edited(1, 0, 0, "a"), Edited(2, 1, 1, "b"),
              "app area-refused 1 5 stale", "app area-set 1 6"}));
}

void TestNothingGoesAheadOfAKeptAreaEdit() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.output.SetAppRoom(-1);
  full.outbox.Send(app::Edited{1, 6, 1, "f"});
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  Expect(full.output.Log().empty());
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().front() == Edited(1, 0, 0, "a"));
}

// Covers: text-editor R9, Limits: more than 256 edits are one `area-edited`
// covering what they changed.
void TestKeptEditsPast256AreSentAsOneCoveringChange() {
  FullConnection full;
  Area area;
  for (std::uint32_t serial = 1; serial <= 300; ++serial) {
    full.outbox.SendAreaEdit(1, 5, serial, area.Append("x"));
  }
  full.GiveRoomAndWrite();
  // The 257th covers the first 257; the 43 after it are as they were.
  Expect(full.output.Count("app area-edited") == 44U);
  Expect(full.output.Log().front() == Edited(257, 0, 0, std::string(257, 'x')));
  Expect(full.output.Log().back() == Edited(300, 299, 299, "x"));
}

// Covers: text-editor R9, Limits: a message that only replaces an older one
// is no barrier between the edits around it, so edits made while a list or
// field changes are still coalesced and the kept groups stay few.
void TestAMessageThatReplacesAnotherIsNoBarrierBetweenEdits() {
  FullConnection full;
  Area area;
  for (std::uint32_t serial = 1; serial <= 300; ++serial) {
    full.outbox.SendAreaEdit(1, 5, serial, area.Append("x"));
    full.outbox.Send(app::Edited{1, 6, serial, "f"});
  }
  full.GiveRoomAndWrite();
  Expect(full.output.Count("app area-edited") == 44U);
  Expect(full.output.Count("app edited") == 1U);
  Expect(full.output.Log().back() == "app edited 1 6 serial 300 f");
}

// Covers: text-editor R9, Limits: edits of two areas made in turn around a
// message that replaces another still join per area, so the kept groups stay
// few though the other area's edits sit between an area's two groups.
void TestTwoAreasEditingInTurnAroundAReplacedMessageStayCoalesced() {
  FullConnection full;
  Area first;
  Area second;
  for (std::uint32_t serial = 1; serial <= 300; ++serial) {
    full.outbox.SendAreaEdit(1, 5, serial, first.Append("x"));
    full.outbox.SendAreaEdit(1, 7, serial, second.Append("y"));
    full.outbox.Send(app::Edited{1, 6, serial, "f"});
  }
  full.GiveRoomAndWrite();
  Expect(full.output.Count("app area-edited") == 88U);
  Expect(full.output.Count("app edited") == 1U);
}

// Covers: text-editor R9: a message kept between two groups of an area's edits
// stays a barrier when a replaced message makes the outbox join its groups.
void TestAKeptMessageStaysABarrierWhenEditsAreJoined() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.Send(app::Picked{7});
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  full.outbox.Send(app::Edited{1, 6, 1, "f"});
  full.outbox.Send(app::Edited{1, 6, 2, "g"});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{Edited(1, 0, 0, "a"), "app picked 7", Edited(2, 1, 1, "b"),
              "app edited 1 6 serial 2 g"}));
}

// Covers: text-editor R9: text over 8,192 bytes goes in a sealed memfd made as
// the message is sent, and closed after.
void TestAnInsertionOver8192BytesGoesInAMemfdClosedAfterTheSend() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Area area;
  outbox.SendAreaEdit(1, 5, 1, area.Append(std::string(8192, 'a')));
  Expect(output.Seals() == 0);
  Expect(output.Log().back().ends_with("\"" + std::string(8192, 'a') + "\""));
  outbox.SendAreaEdit(1, 5, 2, area.Append(std::string(8193, 'b')));
  Expect(output.Seals() == 1);
  Expect(output.Log().back() ==
         "app area-edited 1 5 serial 2 [8192,8192) memfd 8193");
  const auto &sent = output.TakenEdits().back();
  Expect(sent.text.empty());
  Expect(::lseek(sent.memfd, 0, SEEK_END) < 0);
}

// Covers: text-editor R9: a refused send keeps the change, never its memfd.
void TestARefusedSendKeepsTheChangeAndSealsAgainWhenSentAgain() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append(std::string(9000, 'a')));
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Count("app area-edited 1 5 serial 1 [0,0) memfd 9000") ==
         1U);
  // One seal for the send that was refused, one for the one taken.
  Expect(full.output.Seals() == 2);
}

// Covers: text-editor R9: a seal that fails stops the flush with its change
// first, asks for no room, and tries again at 100 ms, doubling to 1 s.
void TestAFailedSealWaitsForADeadlineThatDoublesToOneSecond() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.FailSeals(12);
  Area area;
  outbox.SendAreaEdit(1, 5, 1, area.Append(std::string(9000, 'a')));
  outbox.Send(app::Picked{3});
  Expect(output.Log().empty());
  Expect(!outbox.WantsWritable());
  const std::int64_t start = output.Now();
  Expect(outbox.RetryDue() == std::optional<std::int64_t>(start + 100'000));
  // Writable events do nothing before the deadline.
  Expect(!outbox.OnWritable().has_value());
  Expect(output.Seals() == 1);
  const std::vector<std::int64_t> delays{200'000, 400'000, 800'000, 1'000'000,
                                         1'000'000};
  std::int64_t due = start + 100'000;
  for (const std::int64_t delay : delays) {
    output.Advance(due - output.Now());
    outbox.OnTime();
    due = output.Now() + delay;
    Expect(outbox.RetryDue() == std::optional<std::int64_t>(due));
    Expect(output.Log().empty());
  }
  output.FailSeals(0);
  output.Advance(due - output.Now());
  outbox.OnTime();
  Expect(!outbox.RetryDue().has_value());
  Expect(output.Log().size() == 2U);
  Expect(output.Log().at(1) == "app picked 3");
  Expect(!outbox.WantsWritable());
}

// Covers: text-editor R9: a seal that fails after other things are kept does
// not pass them.
void TestAFailedSealOfADirectSendKeepsTheChangeAndRetriesLater() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.FailSeals(12);
  Area area;
  outbox.SendAreaEdit(1, 5, 1, area.Append(std::string(9000, 'a')));
  output.FailSeals(0);
  outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  Expect(output.Log().empty());
  output.Advance(100'000);
  outbox.OnTime();
  Expect(output.Log().size() == 2U);
  Expect(output.Log().at(0).ends_with("memfd 9000"));
  Expect(output.Log().at(1) == Edited(2, 9000, 9000, "b"));
}

void TestAClosedOutboxDropsItsAreaEdits() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.Close();
  full.outbox.SendAreaEdit(1, 5, 2, area.Append("b"));
  full.output.SetAppRoom(-1);
  Expect(!full.outbox.OnWritable().has_value());
  Expect(full.output.Log().empty());
  Expect(!full.outbox.WantsWritable());
}

// Covers: text-editor R15: `open`s are kept in order with the rest and sent
// after edits kept before them.
void TestAnOpenKeptAfterEditsIsSentAfterThem() {
  FullConnection full;
  Area area;
  full.outbox.SendAreaEdit(1, 5, 1, area.Append("a"));
  full.outbox.Send(app::Open{"/one"});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{Edited(1, 0, 0, "a"), "app open /one"}));
}

// Covers: system-settings R12, R28: a `flipped` goes at once, and while the
// connection is full only the newest of each switch is kept, in the order
// kept.
void TestAFullConnectionKeepsTheNewestFlippedOfEachSwitch() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Flipped{1, 5, 1, true});
  Expect(output.Log() == Log{"app flipped 1 5 serial 1 on"});
  FullConnection full;
  full.outbox.Send(app::Flipped{1, 5, 1, true});
  full.outbox.Send(app::Flipped{1, 6, 1, true});
  full.outbox.Send(app::Flipped{1, 5, 2, false});
  full.outbox.Send(app::Flipped{2, 5, 1, true});
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app flipped 1 6 serial 1 on", "app flipped 1 5 serial 2 off",
              "app flipped 2 5 serial 1 on"}));
}

// Covers: image-editor R4: a `slid` goes at once, and while the connection is
// full only the newest of each slider is kept, in the order kept.
void TestAFullConnectionKeepsTheNewestSlidOfEachSlider() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Slid{1, 5, 1, 40});
  Expect(output.Log() == Log{"app slid 1 5 serial 1 40"});
  FullConnection full;
  full.outbox.Send(app::Slid{1, 5, 1, 40});
  full.outbox.Send(app::Slid{1, 6, 1, 7});
  full.outbox.Send(app::Slid{1, 5, 2, 41});
  full.outbox.Send(app::Slid{2, 5, 1, 9});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app slid 1 6 serial 1 7",
                                   "app slid 1 5 serial 2 41",
                                   "app slid 2 5 serial 1 9"}));
}

app::Pointer PointerOf(app::PointerKind kind, int x = 0,
                       std::uint32_t window = 1) {
  return app::Pointer{window, 3, kind, app::PointerButton::kLeft, x, 0, false};
}

// Covers: image-editor R2, R3: pointers go at once, in order.
void TestPointersTheConnectionTakesGoAtOnceInOrder() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(PointerOf(app::PointerKind::kPress, 1));
  outbox.Send(PointerOf(app::PointerKind::kMotion, 2));
  outbox.Send(PointerOf(app::PointerKind::kRelease, 3));
  Expect(output.Log() == (Log{"app pointer 1 3 press left 1,0",
                              "app pointer 1 3 motion left 2,0",
                              "app pointer 1 3 release left 3,0"}));
}

// Covers: image-editor R3: a full connection keeps a drag's pointers in order
// among the other messages kept.
void TestAFullConnectionKeepsADragsPointersInOrder() {
  FullConnection full;
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 1));
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(PointerOf(app::PointerKind::kMotion, 2));
  full.outbox.Send(PointerOf(app::PointerKind::kMotion, 3));
  full.outbox.Send(PointerOf(app::PointerKind::kRelease, 4));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app pointer 1 3 press left 1,0",
                                   "app edited 1 5 serial 1 a",
                                   "app pointer 1 3 motion left 2,0",
                                   "app pointer 1 3 motion left 3,0",
                                   "app pointer 1 3 release left 4,0"}));
}

// Covers: image-editor R3: at most 1,024 motions of a drag are kept, a
// further one replaces the newest kept, and the press and the release are
// never dropped.
void TestAFullConnectionKeepsAtMost1024MotionsAndNeverDropsPressOrRelease() {
  FullConnection full;
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 0));
  for (int motion = 1; motion <= 1030; ++motion) {
    full.outbox.Send(PointerOf(app::PointerKind::kMotion, motion));
  }
  full.outbox.Send(PointerOf(app::PointerKind::kRelease, 2000));
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  // The press, 1,024 motions and the release.
  Expect(log.size() == 1026);
  Expect(log.front() == "app pointer 1 3 press left 0,0");
  Expect(log.at(1) == "app pointer 1 3 motion left 1,0");
  Expect(log.at(1023) == "app pointer 1 3 motion left 1023,0");
  // The newest kept motion was replaced by each further one.
  Expect(log.at(1024) == "app pointer 1 3 motion left 1030,0");
  Expect(log.back() == "app pointer 1 3 release left 2000,0");
}

// Covers: image-editor R3: the cap is of one drag, so a second drag keeps its
// own motions.
void TestTheCapOfMotionsIsOfOneDrag() {
  FullConnection full;
  for (int drag = 0; drag < 2; ++drag) {
    full.outbox.Send(PointerOf(app::PointerKind::kPress, 0));
    for (int motion = 1; motion <= 1024; ++motion) {
      full.outbox.Send(PointerOf(app::PointerKind::kMotion, motion));
    }
    full.outbox.Send(PointerOf(app::PointerKind::kRelease, 0));
  }
  full.GiveRoomAndWrite();
  Expect(full.output.Log().size() == 2 * 1026);
}

// Covers: image-editor R3: another window's motions are not counted.
void TestTheCapOfMotionsIsOfOneWindow() {
  FullConnection full;
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 0, 1));
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 0, 2));
  for (int motion = 1; motion <= 1024; ++motion) {
    full.outbox.Send(PointerOf(app::PointerKind::kMotion, motion, 1));
  }
  full.outbox.Send(PointerOf(app::PointerKind::kMotion, 5000, 2));
  full.outbox.Send(PointerOf(app::PointerKind::kMotion, 1025, 1));
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  Expect(log.size() == 2 + 1024 + 1);
  Expect(log.at(1025) == "app pointer 1 3 motion left 1025,0");
  Expect(log.back() == "app pointer 2 3 motion left 5000,0");
}

// Covers: image-editor R3: when the window closes, the pointers kept for it
// are dropped, and another window's are not.
void TestAClosedWindowsKeptPointersAreDropped() {
  FullConnection full;
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 1, 1));
  full.outbox.Send(PointerOf(app::PointerKind::kPress, 1, 2));
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(PointerOf(app::PointerKind::kMotion, 2, 1));
  full.outbox.WindowClosed(1);
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app pointer 2 3 press left 1,0",
                                   "app edited 1 5 serial 1 a"}));
}

// Covers: system-settings R8, R28: while the connection is full, the outbox
// keeps the newest `variant`, in the place of the newest kept.
void TestAFullConnectionKeepsTheNewestVariant() {
  FullConnection full;
  full.outbox.Send(app::Variant{app::ThemeVariant::kDark});
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(app::Variant{app::ThemeVariant::kLight});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app variant light"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFullConnectionKeepsTheNewestFlippedOfEachSwitch();
  TestAFullConnectionKeepsTheNewestSlidOfEachSlider();
  TestPointersTheConnectionTakesGoAtOnceInOrder();
  TestAFullConnectionKeepsADragsPointersInOrder();
  TestAFullConnectionKeepsAtMost1024MotionsAndNeverDropsPressOrRelease();
  TestTheCapOfMotionsIsOfOneDrag();
  TestTheCapOfMotionsIsOfOneWindow();
  TestAClosedWindowsKeptPointersAreDropped();
  TestAFullConnectionKeepsTheNewestVariant();
  TestAnAreaEditGoesAtOnceWhenTheConnectionTakesIt();
  TestAnAreaEditIsKeptForAFullConnectionAndSentInOrder();
  TestAPickedKeptAfterEditsIsSentAfterThemAndBeforeLaterOnes();
  TestAFieldsEditedKeptBetweenAreaEditsIsAlsoABarrier();
  TestTheNewestAnswerOfAnAreaIsKeptInPlaceAndIsABarrier();
  TestNothingGoesAheadOfAKeptAreaEdit();
  TestKeptEditsPast256AreSentAsOneCoveringChange();
  TestAMessageThatReplacesAnotherIsNoBarrierBetweenEdits();
  TestTwoAreasEditingInTurnAroundAReplacedMessageStayCoalesced();
  TestAKeptMessageStaysABarrierWhenEditsAreJoined();
  TestAnInsertionOver8192BytesGoesInAMemfdClosedAfterTheSend();
  TestARefusedSendKeepsTheChangeAndSealsAgainWhenSentAgain();
  TestAFailedSealWaitsForADeadlineThatDoublesToOneSecond();
  TestAFailedSealOfADirectSendKeepsTheChangeAndRetriesLater();
  TestAClosedOutboxDropsItsAreaEdits();
  TestAnOpenKeptAfterEditsIsSentAfterThem();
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
