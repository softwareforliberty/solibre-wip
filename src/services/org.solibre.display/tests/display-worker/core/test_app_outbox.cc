// Covers: spreadsheet R34; toolkit-demo R34, R42, R47, R48, scene-workers R6;
// desktop R28, R33, R34; system-settings R8, R12, R28; files-app R44;
// toolkit-parts R32, R52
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
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "fake_output.h"
#include "protocol/app.h"
#include "scene/area_editor.h"
#include "scene/limits.h"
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

// Covers: toolkit-parts R32: one `about` is kept for an app whose connection
// is full.
void TestOneAboutIsKeptForAConnectionThatIsFull() {
  FullConnection full;
  full.outbox.Send(app::About{});
  full.outbox.Send(app::About{});
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == Log{"app about"});
}

// Covers: toolkit-parts R52: an `undo-asked` is kept with the `picked`, in
// order, and counted with them.
void TestAnUndoAskedIsKeptInOrderWithThePicked() {
  FullConnection full;
  full.outbox.Send(app::Picked{7});
  full.outbox.Send(app::UndoAsked{2, false});
  full.outbox.Send(app::UndoAsked{2, true});
  full.GiveRoomAndWrite();
  Expect((full.output.Log() == Log{"app picked 7", "app undo-asked 2 undo",
                                   "app undo-asked 2 redo"}));
}

// Covers: toolkit-parts R25: a pop-up's answer is kept for an app whose
// connection is full, with the picked, in order.
void TestAPopUpAnswerIsKeptForAConnectionThatIsFull() {
  FullConnection full;
  full.outbox.Send(app::PopUpAnswer{5, 7});
  full.outbox.Send(app::Picked{3});
  full.outbox.Send(app::PopUpAnswer{6, 0});
  full.GiveRoomAndWrite();
  Expect((full.output.Log() == Log{"app pop-up-answer 5 7", "app picked 3",
                                   "app pop-up-answer 6 0"}));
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
  Expect(full.output.Log() == (Log{Edited(1, 0, 0, "a"), Edited(2, 1, 1, "b"),
                                   "app area-refused 1 5 stale serial 0",
                                   "app area-set 1 6 serial 0"}));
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

// Covers: toolkit-showcase R22: a `chosen` goes at once, and while the
// connection is full only the newest of each choice is kept, in the order
// kept.
void TestAFullConnectionKeepsTheNewestChosenOfEachChoice() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Chosen{1, 5, 1, app::ChoiceState::kOn});
  Expect(output.Log() == Log{"app chosen 1 5 serial 1 on"});
  FullConnection full;
  full.outbox.Send(app::Chosen{1, 5, 1, app::ChoiceState::kOn});
  full.outbox.Send(app::Chosen{1, 6, 1, app::ChoiceState::kOn});
  full.outbox.Send(app::Chosen{1, 5, 2, app::ChoiceState::kOff});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app chosen 1 6 serial 1 on", "app chosen 1 5 serial 2 off"}));
}

// Covers: toolkit-showcase R9: a `divided` goes at once, and while the
// connection is full only the newest of each divider is kept.
void TestAFullConnectionKeepsTheNewestDividedOfEachDivider() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Divided{1, 5, 1, 60});
  Expect(output.Log() == Log{"app divided 1 5 serial 1 width 60"});
  FullConnection full;
  full.outbox.Send(app::Divided{1, 5, 1, 60});
  full.outbox.Send(app::Divided{1, 6, 1, 70});
  full.outbox.Send(app::Divided{1, 5, 2, 80});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app divided 1 6 serial 1 width 70",
                                   "app divided 1 5 serial 2 width 80"}));
}

// Covers: toolkit-showcase R21: while the connection is full only the newest
// `box-sized` of each box is kept.
void TestAFullConnectionKeepsTheNewestBoxSizedOfEachBox() {
  FullConnection full;
  full.outbox.Send(app::BoxSized{1, 5, 10, 10});
  full.outbox.Send(app::BoxSized{1, 6, 10, 10});
  full.outbox.Send(app::BoxSized{1, 5, 20, 30});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app box-sized 1 6 10x10", "app box-sized 1 5 20x30"}));
}

// Covers: files-app R44: a `field-focus` goes at once, and while the
// connection is full only the newest of each field is kept, in the order kept.
void TestAFullConnectionKeepsTheNewestFieldFocusOfEachField() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::FieldFocus{1, 5, true});
  Expect(output.Log() == Log{"app field-focus 1 5 on"});
  FullConnection full;
  full.outbox.Send(app::FieldFocus{1, 5, true});
  full.outbox.Send(app::FieldFocus{1, 6, true});
  full.outbox.Send(app::FieldFocus{1, 5, false});
  full.outbox.Send(app::FieldFocus{2, 5, true});
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app field-focus 1 6 on", "app field-focus 1 5 off",
              "app field-focus 2 5 on"}));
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

app::GridEvent GridEventOf(std::uint32_t serial, app::GridEventKind kind,
                           std::uint32_t row = 0, std::string text = "") {
  app::GridEvent event;
  event.window = 1;
  event.node = 5;
  event.serial = serial;
  event.kind = kind;
  event.row = row;
  event.text = std::move(text);
  return event;
}

// Covers: spreadsheet R34: a grid's events go in order, and a selection move
// or a pending text replaces the one just before it for the grid.
void TestAFullConnectionKeepsGridEventsInOrderCoalescingMovesAndPendings() {
  FullConnection full;
  using Kind = app::GridEventKind;
  full.outbox.Send(GridEventOf(1, Kind::kSelected, 1));
  full.outbox.Send(GridEventOf(2, Kind::kSelected, 2));
  full.outbox.Send(GridEventOf(3, Kind::kStartEdit, 2));
  full.outbox.Send(GridEventOf(4, Kind::kPending, 2, "a"));
  full.outbox.Send(GridEventOf(5, Kind::kPending, 2, "ab"));
  full.outbox.Send(GridEventOf(6, Kind::kCommitted, 2, "ab"));
  full.outbox.Send(GridEventOf(7, Kind::kSelected, 3));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app grid-event 1 5 serial 2 kind 0 2,0 ",
                                   "app grid-event 1 5 serial 3 kind 1 2,0 ",
                                   "app grid-event 1 5 serial 5 kind 2 2,0 ab",
                                   "app grid-event 1 5 serial 6 kind 5 2,0 ab",
                                   "app grid-event 1 5 serial 7 kind 0 3,0 "}));
}

// Covers: spreadsheet R34: a move does not replace one with another message
// between them.
void TestAMoveDoesNotPassAMessageKeptBetween() {
  FullConnection full;
  using Kind = app::GridEventKind;
  full.outbox.Send(GridEventOf(1, Kind::kSelected, 1));
  full.outbox.Send(app::Resized{1, 300, 200});
  full.outbox.Send(GridEventOf(2, Kind::kSelected, 2));
  full.GiveRoomAndWrite();
  Expect(full.output.Log().size() == 3);
}

// Covers: spreadsheet R34: the newest cells-set or cells-refused of a grid.
void TestAFullConnectionKeepsTheNewestCellsAnswerOfEachGrid() {
  FullConnection full;
  full.outbox.Send(app::CellsSet{1, 5});
  full.outbox.Send(app::CellsRefused{1, 5});
  full.outbox.Send(app::CellsSet{1, 6});
  full.outbox.Send(app::CellsSet{1, 5});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app cells-set 1 6", "app cells-set 1 5"}));
}

// Covers: spreadsheet R34, Limits: 5,000 moves while stopped keep one event,
// and distinct events fill the 4,096 the grid has room for.
void TestFiveThousandMovesWhileStoppedKeepOneAndRoomIsCounted() {
  FullConnection full;
  using Kind = app::GridEventKind;
  for (std::uint32_t move = 0; move < 5000; ++move) {
    Expect(full.outbox.GridRoom(1));
    full.outbox.Send(GridEventOf(move, Kind::kSelected, move));
  }
  Expect(full.outbox.GridRoom(4095));
  Expect(!full.outbox.GridRoom(4096));
  for (std::uint32_t start = 0; start < 4095; ++start) {
    full.outbox.Send(GridEventOf(start, Kind::kStartEdit));
  }
  Expect(!full.outbox.GridRoom(1));
  Expect(full.outbox.GridRoom(0));
  full.GiveRoomAndWrite();
  Expect(full.output.Log().size() == 4096);
  Expect(full.outbox.GridRoom(4096));
}

// Covers: toolkit-parts R51, R52: a `text-step` is kept in order, and the
// `edited` of a field kept on either side of one stay on their sides.
void TestATextStepIsKeptInOrderAndIsABarrierToTheNewestEdited() {
  FullConnection full;
  using Change = app::UndoChange;
  full.outbox.Send(app::Edited{1, 5, 1, "a"});
  full.outbox.Send(app::TextStep{1, 5, 1, Change::kAdded});
  full.outbox.Send(app::Edited{1, 5, 2, "ab"});
  full.outbox.Send(app::TextStep{1, 5, 1, Change::kMerged});
  full.outbox.Send(app::Edited{1, 5, 3, "abc"});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app text-step 1 5 1 added",
              "app edited 1 5 serial 2 ab", "app text-step 1 5 1 merged",
              "app edited 1 5 serial 3 abc"}));
}

// Covers: toolkit-parts R51, Limits: past 4,096 kept `text-step`, the field's
// own are replaced by one `cleared`, so the stack drops its steps.
void TestPast4096TextStepsAFieldsAreReplacedByCleared() {
  FullConnection full;
  using Change = app::UndoChange;
  full.outbox.Send(app::TextStep{1, 6, 1, Change::kAdded});
  for (std::uint32_t step = 1; step < 4096; ++step) {
    full.outbox.Send(app::TextStep{1, 5, step, Change::kAdded});
  }
  full.outbox.Send(app::TextStep{1, 5, 4096, Change::kAdded});
  full.GiveRoomAndWrite();
  const Log &log = full.output.Log();
  Expect(log.size() == 2);
  Expect(log.at(0) == "app text-step 1 6 1 added");
  Expect(log.at(1) == "app text-step 1 5 0 cleared");
}

// Covers: toolkit-polish R44: a caret the connection cannot take is kept.
void TestAnAreaCaretIsKeptForAConnectionThatIsFull() {
  FullConnection full;
  full.outbox.Send(app::AreaCaret{1, 5, 2, 3, 4, 9});
  Expect(full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == Log{"app area-caret 1 5 2:3 sel 4 of 9"});
}

// Covers: toolkit-polish R44: a caret replacing the area's kept one holds one
// place in the queue, after the text-steps kept before it.
void TestACaretReplacingOneKeepsOnePlaceAfterTheTextSteps() {
  FullConnection full;
  using Change = app::UndoChange;
  full.outbox.Send(app::TextStep{1, 5, 1, Change::kAdded});
  full.outbox.Send(app::AreaCaret{1, 5, 1, 2, 0, 3});
  full.outbox.Send(app::TextStep{1, 5, 2, Change::kAdded});
  full.outbox.Send(app::AreaCaret{1, 5, 2, 1, 0, 3});
  full.outbox.Send(app::AreaCaret{1, 6, 1, 1, 0, 1});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app text-step 1 5 1 added", "app text-step 1 5 2 added",
              "app area-caret 1 5 2:1 sel 0 of 3",
              "app area-caret 1 6 1:1 sel 0 of 1"}));
}

// Covers: toolkit-polish R44: a window's carets go with it, and an area's
// with its node, and the queue frees their places.
void TestDroppingCaretsFreesTheirPlacesAndKeepsTheRest() {
  FullConnection full;
  full.outbox.Send(app::AreaCaret{1, 5, 1, 1, 0, 1});
  full.outbox.Send(app::Quit{});
  full.outbox.Send(app::AreaCaret{2, 5, 1, 1, 0, 1});
  full.outbox.Send(app::AreaCaret{1, 6, 1, 1, 0, 1});
  full.outbox.Send(app::AreaCaret{2, 6, 1, 1, 0, 1});
  full.outbox.DropCarets(1);
  full.outbox.DropCaret(2, 6);
  full.outbox.DropCaret(2, 6);
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app quit", "app area-caret 2 5 1:1 sel 0 of 1"}));
}

// Covers: toolkit-polish R44: a stalled app holds one caret per live area,
// the oldest dropped past `kMaxKeptCarets`.
void TestAStalledAppHoldsAtMostTheCapOfCarets() {
  FullConnection full;
  const std::size_t cap = solibre::display::scene::kMaxKeptCarets;
  for (std::size_t area = 0; area < cap + 1; ++area) {
    full.outbox.Send(app::AreaCaret{static_cast<std::uint32_t>(1 + area / 4),
                                    static_cast<std::uint32_t>(area % 4), 1, 1,
                                    0, 1});
  }
  full.GiveRoomAndWrite();
  const Log &log = full.output.Log();
  Expect(log.size() == cap);
  Expect(!log.empty() && log.front() == "app area-caret 1 1 1:1 sel 0 of 1");
  Expect(!log.empty() && log.back() == "app area-caret 257 0 1:1 sel 0 of 1");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATextStepIsKeptInOrderAndIsABarrierToTheNewestEdited();
  TestPast4096TextStepsAFieldsAreReplacedByCleared();
  TestAPopUpAnswerIsKeptForAConnectionThatIsFull();
  TestOneAboutIsKeptForAConnectionThatIsFull();
  TestAnUndoAskedIsKeptInOrderWithThePicked();
  TestAFullConnectionKeepsTheNewestFlippedOfEachSwitch();
  TestAFullConnectionKeepsTheNewestChosenOfEachChoice();
  TestAFullConnectionKeepsTheNewestDividedOfEachDivider();
  TestAFullConnectionKeepsTheNewestBoxSizedOfEachBox();
  TestAFullConnectionKeepsTheNewestFieldFocusOfEachField();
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
  TestAFullConnectionKeepsGridEventsInOrderCoalescingMovesAndPendings();
  TestAMoveDoesNotPassAMessageKeptBetween();
  TestAFullConnectionKeepsTheNewestCellsAnswerOfEachGrid();
  TestFiveThousandMovesWhileStoppedKeepOneAndRoomIsCounted();
  TestAnAreaCaretIsKeptForAConnectionThatIsFull();
  TestACaretReplacingOneKeepsOnePlaceAfterTheTextSteps();
  TestDroppingCaretsFreesTheirPlacesAndKeepsTheRest();
  TestAStalledAppHoldsAtMostTheCapOfCarets();
  return check_status();
}
