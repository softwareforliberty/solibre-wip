// Covers: spreadsheet R34; toolkit-demo R34, R42, R47, R48, scene-workers R6;
// desktop R28, R33, R34; system-settings R8, R12, R28; files-app R44;
// toolkit-parts R32, R52; steadier-speed-checks R19
//
// What the worker sends its app when the app's connection is full: the
// newest `flipped` of each switch, `rows-wanted` of each list and `resized` of
// each window are kept, each input and each flip control's click, and one due
// `ping`, which goes first; every other message is dropped, and nothing is
// sent out of order.
#include "core/app_outbox.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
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

  // The connection takes everything now, and the outbox writes what it holds.
  void GiveRoomAndWrite() {
    output.SetAppRoom(-1);
    Expect(outbox.OnWritable().empty());
  }

  FakeWorkerOutput output;
  AppOutbox outbox{output};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The viewport of node 5 of window 1, 100 wide and `height` high, at its top.
app::TextViewport ViewportOfNode5(std::int32_t height, std::uint32_t serial) {
  return {.window = 1,
          .node = 5,
          .width = 100,
          .height = height,
          .top_paragraph = 0,
          .top_y = 0,
          .serial = serial};
}

// A drag in node 5 of window 1 to (`at`, `at`) of its first paragraph, at
// `time`.
app::TextPointer DragInNode5(std::int32_t at, std::uint64_t time) {
  return {.window = 1,
          .node = 5,
          .kind = app::TextPointerKind::kDrag,
          .paragraph = 0,
          .x = at,
          .y = at,
          .serial = 0,
          .count = 1,
          .modifiers = 0,
          .time = time};
}

// An event of the left button's press on box 5 of window 1, at `x`.
app::BoxPointer OnBox(app::BoxPointerKind kind, std::int32_t x = 0) {
  return {.window = 1,
          .node = 5,
          .kind = kind,
          .button = app::BoxButton::kLeft,
          .x = x,
          .y = 0,
          .width = 0,
          .height = 0,
          .modifiers = 0,
          .time = 0};
}

// The line the output logs for `OnBox(kind, x)`.
std::string BoxLine(const std::string &kind, std::int32_t x = 0) {
  return "app box-pointer 1 5 " + kind + " left " + std::to_string(x) +
         ",0 of 0x0 at 0";
}

void SendKeys(FullConnection &full, int count) {
  for (int sent = 0; sent < count; ++sent) {
    full.outbox.Send(
        app::Key{.window = 1, .keysym = 66, .text = "b", .pressed = true});
  }
}

// What the app gets of a press, a drag and a release on a box, sent once
// `keys` keys are kept, after those keys.
Log BoxPressAfter(int keys) {
  FullConnection full;
  SendKeys(full, keys);
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, 1));
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, 2));
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  return log.size() < static_cast<std::size_t>(keys)
             ? Log{"keys lost"}
             : Log(log.begin() + keys, log.end());
}

// Covers: canvas-slider R3: a box's press counts in the 1,024 inputs, its
// release is kept past them, and a press that is dropped takes its drags and
// its release with it.
void TestABoxPressCountsInTheInputsAndItsReleaseIsKeptPastThem() {
  Expect(BoxPressAfter(1022) ==
         (Log{BoxLine("press"), BoxLine("drag", 1), BoxLine("release", 2)}));
  Expect(BoxPressAfter(1023) == (Log{BoxLine("press"), BoxLine("release", 2)}));
  Expect(BoxPressAfter(1024).empty());
}

// Covers: canvas-slider R3: a press the connection took has its release or
// `cancel` kept past 1,024 inputs.
void TestTheEndOfASentPressIsKeptPast1024Inputs() {
  for (const auto &[kind, name] :
       {std::pair{app::BoxPointerKind::kRelease, "release"},
        std::pair{app::BoxPointerKind::kCancel, "cancel"}}) {
    FullConnection full;
    full.output.SetAppRoom(1);
    full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
    SendKeys(full, 1025);
    full.outbox.Send(OnBox(kind, 3));
    full.GiveRoomAndWrite();
    const Log log = full.output.Log();
    Expect(log.size() == 1026 && log.back() == BoxLine(name, 3));
  }
}

// Covers: canvas-slider R3: the drags and release of a dropped press are
// dropped even once the connection takes messages again, and the next press
// is not.
void TestADroppedPressDropsWhatFollowsUntilTheNextPress() {
  FullConnection full;
  SendKeys(full, 1024);
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  full.GiveRoomAndWrite();
  full.output.ForgetLog();
  full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, 1));
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, 2));
  Expect(full.output.Log().empty());
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress, 4));
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, 5));
  Expect(full.output.Log() ==
         (Log{BoxLine("press", 4), BoxLine("release", 5)}));
}

// Covers: canvas-slider R3: a box's drags in a row are kept as the newest
// alone, and one after a key leaves the drag before the key.
void TestABoxsDragsInARowAreKeptAsTheNewest() {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, 1));
  full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, 2));
  SendKeys(full, 1);
  full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, 3));
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, 4));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{BoxLine("press"), BoxLine("drag", 2), "app key 1 b down",
              BoxLine("drag", 3), BoxLine("release", 4)}));
}

// Sends drags of a box that keeps `every` drag, at x `first` to `last`.
void SendEveryDrags(FullConnection &full, std::int32_t first,
                    std::int32_t last) {
  for (std::int32_t x = first; x <= last; ++x) {
    full.outbox.Send(OnBox(app::BoxPointerKind::kDrag, x),
                     app::KeepDrags::kEvery);
  }
}

// What the app gets of a press, `drags` drags and a release, all kept.
Log KeptStroke(std::int32_t drags) {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  SendEveryDrags(full, 1, drags);
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, -1));
  full.GiveRoomAndWrite();
  return full.output.Log();
}

// Covers: canvas-slider R10: up to 1,024 of a box's `every` drags are kept in
// order, and a further one replaces the newest kept of its press.
void TestABoxsEveryDragIsKeptUpTo1024() {
  for (const std::int32_t drags : {1023, 1024, 1025}) {
    const Log log = KeptStroke(drags);
    const std::size_t kept = drags < 1024 ? 1023 : 1024;
    Expect(log.size() == kept + 2);
    if (log.size() != kept + 2) {
      continue;
    }
    Expect(log.at(1) == BoxLine("drag", 1));
    Expect(log.at(kept - 1) ==
           BoxLine("drag", static_cast<std::int32_t>(kept) - 1));
    Expect(log.at(kept) == BoxLine("drag", drags));
    Expect(log.back() == BoxLine("release", -1));
  }
}

// Covers: canvas-slider R10: kept `every` drags are counted apart, so they
// never cost a key or a release its place.
void TestKeptEveryDragsCostNoKeyOrReleaseItsPlace() {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  SendEveryDrags(full, 1, 1030);
  SendKeys(full, 1023);
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease));
  full.GiveRoomAndWrite();
  Expect(full.output.Log().size() == 1 + 1024 + 1023 + 1);
}

// Covers: canvas-slider R10: the drag that replaces the newest kept stays
// after what came between the two.
void TestAReplacingEveryDragStaysInOrder() {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  SendEveryDrags(full, 1, 1024);
  SendKeys(full, 1);
  SendEveryDrags(full, 2000, 2000);
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  Expect(log.size() == 1026 && log.at(1024) == "app key 1 b down" &&
         log.back() == BoxLine("drag", 2000));
}

// Covers: canvas-slider R10: with 1,024 drags kept, a drag of a press that has
// none kept is dropped, and replaces no other press's.
void TestAnEveryDragWithNoneOfItsPressKeptIsDropped() {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  SendEveryDrags(full, 1, 1024);
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, -1));
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress, -2));
  SendEveryDrags(full, 2000, 2000);
  full.outbox.Send(OnBox(app::BoxPointerKind::kRelease, -3));
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  Expect(log.size() == 1028 && log.at(1024) == BoxLine("drag", 1024) &&
         log.at(1026) == BoxLine("press", -2) &&
         log.back() == BoxLine("release", -3));
}

// Covers: canvas-slider R10: what is kept for a window that has closed is
// dropped, and what is kept for another stays.
void TestDropWindowDropsThatWindowsBoxEventsAlone() {
  FullConnection full;
  full.outbox.Send(OnBox(app::BoxPointerKind::kPress));
  SendEveryDrags(full, 1, 2);
  app::BoxPointer other = OnBox(app::BoxPointerKind::kPress, 7);
  other.window = 2;
  full.outbox.Send(other);
  SendKeys(full, 1);

  full.outbox.DropWindow(1);
  full.GiveRoomAndWrite();

  Expect(full.output.Log() ==
         (Log{"app box-pointer 2 5 press left 7,0 of 0x0 at 0",
              "app key 1 b down"}));
}

void TestMessagesTheConnectionTakesGoAtOnceInOrder() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kPressed, .count = 0});
  outbox.Send(app::Flipped{.window = 1, .node = 5, .serial = 2, .on = true});
  outbox.Send(app::Resized{.window = 1, .width = 300, .height = 200});

  Expect(output.Log() ==
         (Log{"app region 4 pressed", "app flipped 1 5 serial 2 on",
              "app resized 1 300x200"}));
  Expect(!outbox.WantsWritable());
}

void TestAFullConnectionKeepsTheNewestOfEachFieldListAndWindow() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = false});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 6, .serial = 1, .on = false});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 2, .on = true});
  full.outbox.Send(
      app::RowsWanted{.window = 1, .node = 7, .first = 0, .last = 9});
  full.outbox.Send(
      app::RowsWanted{.window = 1, .node = 7, .first = 10, .last = 19});
  full.outbox.Send(app::Resized{.window = 1, .width = 300, .height = 200});
  full.outbox.Send(app::Resized{.window = 2, .width = 100, .height = 100});
  full.outbox.Send(app::Resized{.window = 1, .width = 320, .height = 240});
  Expect(full.outbox.WantsWritable());

  full.GiveRoomAndWrite();

  Expect(full.output.Log() ==
         (Log{"app flipped 1 6 serial 1 off", "app flipped 1 5 serial 2 on",
              "app rows-wanted 1 7 10-19", "app resized 2 100x100",
              "app resized 1 320x240"}));
  Expect(!full.outbox.WantsWritable());
}

void TestAFullConnectionDropsEveryOtherMessage() {
  FullConnection full;
  full.outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kClicked, .count = 1});
  full.outbox.Send(app::Focus{.window = 1, .focused = true});
  full.outbox.Send(app::Close{1});

  Expect(!full.outbox.WantsWritable());
  full.GiveRoomAndWrite();
  Expect(full.output.Log().empty());
}

// A click on the flip control `node` of `window`, sent to be kept.
void SendClick(FullConnection &full, std::uint32_t node,
               std::uint32_t window = 1) {
  full.outbox.Send(app::Region{.window = window,
                               .region = node,
                               .kind = app::RegionKind::kClicked,
                               .count = 1},
                   app::KeepDrags::kNewest, AppOutbox::RegionKeeping::kKept);
}

// Covers: controls-state-in-app-part-1 R8: a flip control's click the
// connection can't take is kept in order with the keys.
void TestAKeptRegionGoesInOrderAmongTheKeys() {
  FullConnection full;
  SendKeys(full, 1);
  SendClick(full, 4);
  SendKeys(full, 1);

  full.GiveRoomAndWrite();

  Expect(full.output.Log() ==
         (Log{"app key 1 b down", "app region 4 clicked", "app key 1 b down"}));
}

// Covers: controls-state-in-app-part-1 R8: no kept click is merged with
// another, though both are on one control.
void TestKeptRegionsAreNeverMerged() {
  FullConnection full;
  SendClick(full, 4);
  SendClick(full, 4);

  full.GiveRoomAndWrite();

  Expect(full.output.Log() ==
         (Log{"app region 4 clicked", "app region 4 clicked"}));
}

// Covers: controls-state-in-app-part-1 R8: kept clicks count in the 1,024
// inputs, and one past them is dropped as a key is.
void TestAKeptRegionPastTheKeptInputsIsDropped() {
  FullConnection full;
  SendClick(full, 4);
  SendKeys(full, 1022);
  SendClick(full, 5);
  SendClick(full, 6);

  full.GiveRoomAndWrite();

  const Log log = full.output.Log();
  Expect(log.size() == 1024);
  Expect(!log.empty() && log.back() == "app region 5 clicked");
}

// Covers: controls-state-in-app-part-1 R8: clicks kept for a window that has
// closed are dropped, and another window's stay.
void TestDropWindowDropsThatWindowsKeptRegionsAlone() {
  FullConnection full;
  SendClick(full, 4);
  SendClick(full, 7, 2);

  full.outbox.DropWindow(1);
  full.GiveRoomAndWrite();

  Expect(full.output.Log() == (Log{"app region 7 clicked"}));
}

// Covers: file-tracking R46: the input to a field, area or grid is kept in
// order, up to 1,024, and the 1,025th is dropped.
void TestInputToTextIsKeptInOrderUpTo1024() {
  FullConnection full;
  full.outbox.Send(
      app::Key{.window = 1, .keysym = 65, .text = "a", .pressed = true});
  full.outbox.Send(app::TextPointer{
      .window = 1, .node = 5, .kind = app::TextPointerKind::kPress});
  full.outbox.Send(app::TextFocus{.window = 1, .node = 5, .focused = true});
  full.outbox.Send(app::GridPointer{.window = 1,
                                    .node = 6,
                                    .row = 0,
                                    .column = 0,
                                    .header = false,
                                    .count = 1});
  for (int more = 4; more < 1030; ++more) {
    full.outbox.Send(
        app::Key{.window = 1, .keysym = 66, .text = "b", .pressed = true});
  }
  full.GiveRoomAndWrite();

  const Log log = full.output.Log();
  Expect(log.size() == 1024);
  if (log.size() != 1024) {
    return;
  }
  Expect(log.at(0) == "app key 1 a down");
  Expect(log.at(1) == "app text-pointer 1 5 press x 0");
  Expect(log.at(2) == "app text-focus 1 5 on");
  Expect(log.at(3) == "app grid-pointer 1 6 0:0 cell 1");
  Expect(log.back() == "app key 1 b down");
}

void TestAMessageNeverGoesAheadOfOneKept() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  // The connection drains, but the kept message goes first.
  full.output.SetAppRoom(-1);
  full.outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kClicked, .count = 1});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 6, .serial = 1, .on = false});
  Expect(full.output.Log().empty());

  Expect(full.outbox.OnWritable().empty());
  Expect(full.output.Log() ==
         (Log{"app flipped 1 5 serial 1 on", "app flipped 1 6 serial 1 off"}));
}

void TestAConnectionThatTakesSomeKeepsTheRest() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 6, .serial = 1, .on = false});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 7, .serial = 1, .on = true});

  full.output.SetAppRoom(2);
  Expect(full.outbox.OnWritable().empty());
  Expect(full.output.Log() ==
         (Log{"app flipped 1 5 serial 1 on", "app flipped 1 6 serial 1 off"}));
  Expect(full.outbox.WantsWritable());

  full.GiveRoomAndWrite();
  Expect(full.output.Log().back() == "app flipped 1 7 serial 1 on");
  Expect(!full.outbox.WantsWritable());
}

void TestAPingTheConnectionTakesIsReportedAtOnce() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kClicked, .count = 1});

  Expect(outbox.SendPing(3) == std::optional<std::uint32_t>(3));
  Expect(output.Log() == (Log{"app region 4 clicked", "app ping 3"}));
  Expect(!outbox.WantsWritable());
}

void TestAPingTheConnectionCannotTakeIsKeptAndSentFirst() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  Expect(!full.outbox.SendPing(4).has_value());
  Expect(full.outbox.WantsWritable());

  full.output.SetAppRoom(-1);
  Expect(full.outbox.OnWritable() == std::vector<std::uint32_t>{4});
  Expect(full.output.Log() ==
         (Log{"app ping 4", "app flipped 1 5 serial 1 on"}));
  Expect(!full.outbox.WantsWritable());
}

void TestAKeptPingStaysKeptUntilTheConnectionTakesIt() {
  FullConnection full;
  Expect(!full.outbox.SendPing(4).has_value());

  Expect(full.outbox.OnWritable().empty());
  Expect(full.outbox.WantsWritable());
  full.output.SetAppRoom(1);
  Expect(full.outbox.OnWritable() == std::vector<std::uint32_t>{4});
  Expect(full.output.Log() == (Log{"app ping 4"}));
}

void TestAPingWaitsBehindMessagesKeptBeforeIt() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  full.output.SetAppRoom(-1);
  // The connection can take it now, but a kept message is waiting: the ping
  // is kept with it, and goes first, as the ping always does.
  Expect(!full.outbox.SendPing(9).has_value());
  Expect(full.output.Log().empty());
}

void TestASettlePingGoesAtOnceWhenNothingIsKept() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Expect(outbox.SendSettlePing(7) == AppOutbox::SettleSend::kSent);
  Expect(output.Log() == (Log{"app ping 7"}));
  Expect(!outbox.WantsWritable());
}

void TestASettlePingGoesAfterTheKeptMessages() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  full.output.SetAppRoom(-1);
  Expect(full.outbox.SendSettlePing(7) == AppOutbox::SettleSend::kKept);
  Expect(full.output.Log().empty());
  Expect(full.outbox.WantsWritable());

  Expect(full.outbox.OnWritable() == std::vector<std::uint32_t>{7});
  Expect(full.output.Log() ==
         (Log{"app flipped 1 5 serial 1 on", "app ping 7"}));
  Expect(!full.outbox.WantsWritable());
}

void TestTheDueWatchPingStillGoesBeforeASettlePing() {
  FullConnection full;
  Expect(!full.outbox.SendPing(4).has_value());
  Expect(full.outbox.SendSettlePing(5) == AppOutbox::SettleSend::kKept);

  full.output.SetAppRoom(-1);
  Expect(full.outbox.OnWritable() == (std::vector<std::uint32_t>{4, 5}));
  Expect(full.output.Log() == (Log{"app ping 4", "app ping 5"}));
}

void TestSixteenSettlePingsAreKeptAndASeventeenthIsDropped() {
  FullConnection full;
  for (std::uint32_t serial = 0; serial < 16; ++serial) {
    Expect(full.outbox.SendSettlePing(serial) == AppOutbox::SettleSend::kKept);
  }
  Expect(full.outbox.SendSettlePing(16) == AppOutbox::SettleSend::kDropped);

  full.output.SetAppRoom(-1);
  const std::vector<std::uint32_t> taken = full.outbox.OnWritable();
  Expect(taken.size() == 16);
  const Log log = full.output.Log();
  Expect(log.size() == 16);
  if (log.size() != 16) {
    return;
  }
  Expect(log.back() == "app ping 15");
}

void TestASettlePingIsNotAMessageGiven() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  Expect(outbox.SendSettlePing(1) == AppOutbox::SettleSend::kKept);
  Expect(!outbox.TakeGave());
  output.SetAppRoom(-1);
  Expect(outbox.OnWritable() == std::vector<std::uint32_t>{1});
  Expect(!outbox.TakeGave());
}

void TestOnWritableReturnsTheSerialsInTheOrderTheyWereSent() {
  FullConnection full;
  Expect(!full.outbox.SendPing(2).has_value());
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  Expect(full.outbox.SendSettlePing(3) == AppOutbox::SettleSend::kKept);
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 6, .serial = 2, .on = true});
  Expect(full.outbox.SendSettlePing(4) == AppOutbox::SettleSend::kKept);

  full.output.SetAppRoom(-1);
  Expect(full.outbox.OnWritable() == (std::vector<std::uint32_t>{2, 3, 4}));
  Expect(full.output.Log() ==
         (Log{"app ping 2", "app flipped 1 5 serial 1 on", "app ping 3",
              "app flipped 1 6 serial 2 on", "app ping 4"}));
}

void TestTakeGaveSaysWhetherAnyMessageWasGivenSinceTheLastCall() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Expect(!outbox.TakeGave());
  output.SetAppRoom(0);
  outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kPressed, .count = 0});
  Expect(outbox.TakeGave());
  Expect(!outbox.TakeGave());
  Expect(!outbox.SendPing(1).has_value());
  Expect(!outbox.TakeGave());
}

void TestAClosedOutboxKeepsAndSendsNothing() {
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  Expect(!full.outbox.SendPing(2).has_value());
  full.outbox.Close();

  Expect(!full.outbox.WantsWritable());
  full.output.SetAppRoom(-1);
  full.outbox.Send(app::Region{
      .window = 1, .region = 4, .kind = app::RegionKind::kPressed, .count = 0});
  Expect(!full.outbox.SendPing(3).has_value());
  Expect(full.outbox.OnWritable().empty());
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

// Covers: toolkit-parts R25: a pop-up's answer is kept for an app whose
// connection is full, with the picked, in order.
void TestAPopUpAnswerIsKeptForAConnectionThatIsFull() {
  FullConnection full;
  full.outbox.Send(app::PopUpAnswer{.pop_up = 5, .item = 7});
  full.outbox.Send(app::Picked{3});
  full.outbox.Send(app::PopUpAnswer{.pop_up = 6, .item = 0});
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
  Expect(full.outbox.OnWritable().empty());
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
  full.outbox.Send(app::FoundApp{
      .app = 1, .count = 3, .id = "a", .name = "A", .bundle = "", .icon = ""});
  full.outbox.Send(app::FoundApp{
      .app = 2, .count = 3, .id = "b", .name = "B", .bundle = "", .icon = ""});
  full.outbox.Send(app::FoundApp{
      .app = 1, .count = 3, .id = "c", .name = "C", .bundle = "", .icon = ""});
  full.outbox.Send(
      app::AppState{.app = 1, .state = app::RunState::kStarting, .windows = 0});
  full.outbox.Send(
      app::AppState{.app = 1, .state = app::RunState::kRunning, .windows = 1});
  full.outbox.Send(
      app::AppState{.app = 2, .state = app::RunState::kStopped, .windows = 0});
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
  full.outbox.Send(app::FocusedApp{.app = 1, .settings = false});
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "File", .count = 0});
  full.outbox.Send(app::Dismiss{});
  full.outbox.Send(app::FocusedApp{.app = 2, .settings = true});
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "Edit", .count = 0});
  full.outbox.Send(app::FocusedMenusEnd{});
  full.outbox.Send(app::Dismiss{});
  full.GiveRoomAndWrite();
  Expect(
      full.output.Log() ==
      (Log{"app focused-app 1", "app focused-app 2 settings",
           "app focused-menu 0 Edit", "app focused-menus-end", "app dismiss"}));
}

// Covers: file-tracking R42: a focused set's batches are kept with it, and a
// `focused-app` drops the last set's.
void TestAFocusedSetsBatchesAreKeptWithItAndDroppedByTheNext() {
  FullConnection full;
  full.output.SetAppRoom(1);
  full.outbox.Send(app::FocusedApp{.app = 1, .settings = false});
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "File", .count = 1});
  full.outbox.Send(
      app::FocusedMenuItems{.target = 0, .list = 0, .count = 1, .items = {}});
  full.outbox.Send(app::FocusedMenuItemsEnd{.target = 0, .list = 0});
  full.outbox.Send(app::FocusedApp{.app = 2, .settings = false});
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "Edit", .count = 1});
  full.outbox.Send(
      app::FocusedMenuItems{.target = 0, .list = 0, .count = 1, .items = {}});
  full.outbox.Send(app::FocusedMenuItemsEnd{.target = 0, .list = 0});
  full.GiveRoomAndWrite();
  Expect(
      full.output.Log() ==
      (Log{"app focused-app 1", "app focused-app 2", "app focused-menu 0 Edit",
           "app focused-menu-items 0 0 0", "app focused-menu-items-end 0 0"}));
}

void SendAHugeFocusedSet(FullConnection &full) {
  full.outbox.Send(app::FocusedApp{.app = 1, .settings = false});
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "File", .count = 5000});
  for (int batch = 0; batch < 5000; ++batch) {
    full.outbox.Send(
        app::FocusedMenuItems{.target = 0, .list = 0, .count = 1, .items = {}});
  }
  full.outbox.Send(app::FocusedMenuItemsEnd{.target = 0, .list = 0});
}

// Sends an `Edit` menu after the `focused-app 2` a case sent, gives the
// connection room, and expects the two of that new set written.
void SendEditMenuThenExpectTheNewSet(FullConnection &full) {
  full.outbox.Send(app::FocusedMenu{.menu = 0, .title = "Edit", .count = 1});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app focused-app 2", "app focused-menu 0 Edit"}));
}

// Covers: file-tracking R42: a focused set that grows past 1,024 kept messages
// is dropped whole, with the rest of its messages.
void TestAFocusedSetPastTheBoundIsDropped() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.GiveRoomAndWrite();
  Expect(full.output.Log().empty());
}

// Covers: file-tracking R42: a dropped set is to be asked for again, so the
// outbox waits for the connection to be writable, and says so once the queue
// is empty.
void TestADroppedFocusedSetIsToBeAskedForAgain() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  Expect(full.outbox.WantsWritable());
  Expect(full.outbox.WantsMenus());
}

// Covers: file-tracking R42: once asked for, the set is not asked for again.
void TestAskingForTheSetAgainIsDoneOnce() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.outbox.AskedMenus();
  Expect(!full.outbox.WantsMenus());
  Expect(!full.outbox.WantsWritable());
}

// Covers: file-tracking R42: a new `focused-app` after the drop is a set the
// core sends whole, so nothing is to be asked for.
void TestAFocusedAppAfterTheDropNeedsNoAsking() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.outbox.Send(app::FocusedApp{.app = 2, .settings = false});
  full.GiveRoomAndWrite();
  Expect(!full.outbox.WantsMenus());
  Expect(!full.outbox.WantsWritable());
}

// Covers: file-tracking R42: the set after a dropped one is kept.
void TestTheSetAfterADroppedOneIsKept() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.outbox.Send(app::FocusedApp{.app = 2, .settings = false});
  SendEditMenuThenExpectTheNewSet(full);
}

// Covers: file-tracking R42: the core is asked for a dropped set again only
// once the connection has taken everything kept.
void TestTheCoreIsAskedOnlyOnceEverythingKeptIsSent() {
  FullConnection full;
  full.outbox.Send(ViewportOfNode5(50, 1));
  SendAHugeFocusedSet(full);
  Expect(!full.outbox.WantsMenus());
  full.GiveRoomAndWrite();
  Expect(full.outbox.WantsMenus());
}

// Covers: file-tracking R42: once a set is dropped, the connection having
// room again, a `focused-app` sent at once starts a new set, whose messages
// are kept when the connection fills again.
void TestAFocusedAppSentAtOnceEndsTheDropForTheSetItStarts() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.GiveRoomAndWrite();
  full.outbox.AskedMenus();
  full.outbox.Send(app::FocusedApp{.app = 2, .settings = false});
  full.output.SetAppRoom(0);
  SendEditMenuThenExpectTheNewSet(full);
}

// Covers: file-tracking R42: the rest of a dropped set is dropped even when
// the connection could take it at once.
void TestTheRestOfADroppedSetIsDroppedEvenWhenTheConnectionHasRoom() {
  FullConnection full;
  SendAHugeFocusedSet(full);
  full.GiveRoomAndWrite();
  full.outbox.Send(
      app::FocusedMenuItems{.target = 0, .list = 0, .count = 1, .items = {}});
  full.outbox.Send(app::FocusedMenuItemsEnd{.target = 0, .list = 0});
  full.outbox.Send(app::FocusedMenusEnd{});
  Expect(full.output.Log().empty());
}

// Covers: text-editor R9, file-tracking R46: the newest `area-set` and the
// newest `area-refused` kept for an area are kept apart, each in the place it
// was kept.
void TestTheNewestAnswerOfAnAreaIsKeptApartFromARefusal() {
  FullConnection full;
  full.outbox.Send(app::AreaSet{.window = 1, .node = 5, .serial = 1});
  full.outbox.Send(app::Open{"/one"});
  full.outbox.Send(app::AreaRefused{.window = 1,
                                    .node = 5,
                                    .reason = app::AreaRefusal::kMemory,
                                    .serial = 2});
  full.outbox.Send(app::AreaSet{.window = 1, .node = 5, .serial = 3});
  full.outbox.Send(app::AreaRefused{.window = 1,
                                    .node = 5,
                                    .reason = app::AreaRefusal::kMemory,
                                    .serial = 4});
  full.outbox.Send(app::AreaSet{.window = 1, .node = 6});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app open /one", "app area-set 1 5 serial 3",
                                   "app area-refused 1 5 memory serial 4",
                                   "app area-set 1 6 serial 0"}));
}

// Covers: file-tracking R46: a drag replaces the drag kept last for the same
// node, and the newest `text-viewport` of each node is kept.
void TestADragAndAViewportReplaceTheOnesKeptForTheirNode() {
  FullConnection full;
  full.outbox.Send(ViewportOfNode5(50, 1));
  full.outbox.Send(DragInNode5(1, 10));
  full.outbox.Send(DragInNode5(2, 20));
  full.outbox.Send(ViewportOfNode5(60, 2));
  full.GiveRoomAndWrite();
  const Log log = full.output.Log();
  Expect(log.size() == 2);
  if (log.size() != 2) {
    return;
  }
  Expect(log.at(0) == "app text-pointer 1 5 drag x 2");
  Expect(log.at(1) == "app text-viewport 1 5 100x60 top 0+0 serial 2");
}

// Covers: file-tracking R46: drags coalesce only in a row: a drag after a key
// is kept as its own message, and all three go in order.
void TestADragAfterAKeyIsNotCoalescedWithTheDragBeforeIt() {
  FullConnection full;
  full.outbox.Send(DragInNode5(1, 10));
  full.outbox.Send(
      app::Key{.window = 1, .keysym = 65, .text = "a", .pressed = true});
  full.outbox.Send(DragInNode5(2, 20));
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app text-pointer 1 5 drag x 1", "app key 1 a down",
              "app text-pointer 1 5 drag x 2"}));
}

// Covers: system-settings R12, R28: a `flipped` goes at once, and while the
// connection is full only the newest of each switch is kept, in the order
// kept.
void TestAFullConnectionKeepsTheNewestFlippedOfEachSwitch() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  Expect(output.Log() == Log{"app flipped 1 5 serial 1 on"});
  FullConnection full;
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 6, .serial = 1, .on = true});
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 2, .on = false});
  full.outbox.Send(
      app::Flipped{.window = 2, .node = 5, .serial = 1, .on = true});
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
  taken.Send(app::Chosen{
      .window = 1, .node = 5, .serial = 1, .state = app::ChoiceState::kOn});
  Expect(output.Log() == Log{"app chosen 1 5 serial 1 on"});
  FullConnection full;
  full.outbox.Send(app::Chosen{
      .window = 1, .node = 5, .serial = 1, .state = app::ChoiceState::kOn});
  full.outbox.Send(app::Chosen{
      .window = 1, .node = 6, .serial = 1, .state = app::ChoiceState::kOn});
  full.outbox.Send(app::Chosen{
      .window = 1, .node = 5, .serial = 2, .state = app::ChoiceState::kOff});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app chosen 1 6 serial 1 on", "app chosen 1 5 serial 2 off"}));
}

// Covers: toolkit-showcase R9: a `divided` goes at once, and while the
// connection is full only the newest of each divider is kept.
void TestAFullConnectionKeepsTheNewestDividedOfEachDivider() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::Divided{.window = 1, .node = 5, .serial = 1, .width = 60});
  Expect(output.Log() == Log{"app divided 1 5 serial 1 width 60"});
  FullConnection full;
  full.outbox.Send(
      app::Divided{.window = 1, .node = 5, .serial = 1, .width = 60});
  full.outbox.Send(
      app::Divided{.window = 1, .node = 6, .serial = 1, .width = 70});
  full.outbox.Send(
      app::Divided{.window = 1, .node = 5, .serial = 2, .width = 80});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app divided 1 6 serial 1 width 70",
                                   "app divided 1 5 serial 2 width 80"}));
}

// Covers: toolkit-showcase R21: while the connection is full only the newest
// `box-sized` of each box is kept.
void TestAFullConnectionKeepsTheNewestBoxSizedOfEachBox() {
  FullConnection full;
  full.outbox.Send(
      app::BoxSized{.window = 1, .node = 5, .width = 10, .height = 10});
  full.outbox.Send(
      app::BoxSized{.window = 1, .node = 6, .width = 10, .height = 10});
  full.outbox.Send(
      app::BoxSized{.window = 1, .node = 5, .width = 20, .height = 30});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app box-sized 1 6 10x10", "app box-sized 1 5 20x30"}));
}

// Covers: files-app R44: a `field-focus` goes at once, and while the
// connection is full only the newest of each field is kept, in the order kept.
void TestAFullConnectionKeepsTheNewestFieldFocusOfEachField() {
  FakeWorkerOutput output;
  AppOutbox taken(output);
  taken.Send(app::FieldFocus{.window = 1, .node = 5, .focused = true});
  Expect(output.Log() == Log{"app field-focus 1 5 on"});
  FullConnection full;
  full.outbox.Send(app::FieldFocus{.window = 1, .node = 5, .focused = true});
  full.outbox.Send(app::FieldFocus{.window = 1, .node = 6, .focused = true});
  full.outbox.Send(app::FieldFocus{.window = 1, .node = 5, .focused = false});
  full.outbox.Send(app::FieldFocus{.window = 2, .node = 5, .focused = true});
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
  full.outbox.Send(
      app::Flipped{.window = 1, .node = 5, .serial = 1, .on = true});
  full.outbox.Send(app::Variant{app::ThemeVariant::kLight});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() ==
         (Log{"app flipped 1 5 serial 1 on", "app variant light"}));
}

// Covers: spreadsheet R34: the newest cells-set or cells-refused of a grid.
void TestAFullConnectionKeepsTheNewestCellsAnswerOfEachGrid() {
  FullConnection full;
  full.outbox.Send(app::CellsSet{.window = 1, .node = 5});
  full.outbox.Send(app::CellsRefused{.window = 1, .node = 5});
  full.outbox.Send(app::CellsSet{.window = 1, .node = 6});
  full.outbox.Send(app::CellsSet{.window = 1, .node = 5});
  full.GiveRoomAndWrite();
  Expect(full.output.Log() == (Log{"app cells-set 1 6", "app cells-set 1 5"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAKeptRegionGoesInOrderAmongTheKeys();
  TestKeptRegionsAreNeverMerged();
  TestAKeptRegionPastTheKeptInputsIsDropped();
  TestDropWindowDropsThatWindowsKeptRegionsAlone();
  TestABoxPressCountsInTheInputsAndItsReleaseIsKeptPastThem();
  TestTheEndOfASentPressIsKeptPast1024Inputs();
  TestADroppedPressDropsWhatFollowsUntilTheNextPress();
  TestABoxsDragsInARowAreKeptAsTheNewest();
  TestABoxsEveryDragIsKeptUpTo1024();
  TestKeptEveryDragsCostNoKeyOrReleaseItsPlace();
  TestAReplacingEveryDragStaysInOrder();
  TestAnEveryDragWithNoneOfItsPressKeptIsDropped();
  TestDropWindowDropsThatWindowsBoxEventsAlone();
  TestTheNewestAnswerOfAnAreaIsKeptApartFromARefusal();
  TestADragAndAViewportReplaceTheOnesKeptForTheirNode();
  TestADragAfterAKeyIsNotCoalescedWithTheDragBeforeIt();
  TestAPopUpAnswerIsKeptForAConnectionThatIsFull();
  TestOneAboutIsKeptForAConnectionThatIsFull();
  TestAFullConnectionKeepsTheNewestFlippedOfEachSwitch();
  TestAFullConnectionKeepsTheNewestChosenOfEachChoice();
  TestAFullConnectionKeepsTheNewestDividedOfEachDivider();
  TestAFullConnectionKeepsTheNewestBoxSizedOfEachBox();
  TestAFullConnectionKeepsTheNewestFieldFocusOfEachField();
  TestAFullConnectionKeepsTheNewestVariant();
  TestMessagesTheConnectionTakesGoAtOnceInOrder();
  TestAFullConnectionKeepsTheNewestOfEachFieldListAndWindow();
  TestAFullConnectionDropsEveryOtherMessage();
  TestAMessageNeverGoesAheadOfOneKept();
  TestInputToTextIsKeptInOrderUpTo1024();
  TestAConnectionThatTakesSomeKeepsTheRest();
  TestAPingTheConnectionTakesIsReportedAtOnce();
  TestAPingTheConnectionCannotTakeIsKeptAndSentFirst();
  TestAKeptPingStaysKeptUntilTheConnectionTakesIt();
  TestAPingWaitsBehindMessagesKeptBeforeIt();
  TestASettlePingGoesAtOnceWhenNothingIsKept();
  TestASettlePingGoesAfterTheKeptMessages();
  TestTheDueWatchPingStillGoesBeforeASettlePing();
  TestSixteenSettlePingsAreKeptAndASeventeenthIsDropped();
  TestASettlePingIsNotAMessageGiven();
  TestOnWritableReturnsTheSerialsInTheOrderTheyWereSent();
  TestTakeGaveSaysWhetherAnyMessageWasGivenSinceTheLastCall();
  TestAClosedOutboxKeepsAndSendsNothing();
  TestAPickedWaitsForAConnectionThatIsFull();
  TestTheKeptMessagesOfAnAppAreOneEachAndThirtyTwoPicked();
  TestKeptAppMessagesGoBeforeLaterOnesAndTheRestStayKept();
  TestTheNewestFoundAppAndStateOfEachAppAreKept();
  TestAFocusedAppStartsANewFocusedSetAndOneDismissIsKept();
  TestAFocusedSetsBatchesAreKeptWithItAndDroppedByTheNext();
  TestAFocusedSetPastTheBoundIsDropped();
  TestADroppedFocusedSetIsToBeAskedForAgain();
  TestAskingForTheSetAgainIsDoneOnce();
  TestAFocusedAppAfterTheDropNeedsNoAsking();
  TestTheSetAfterADroppedOneIsKept();
  TestAFocusedAppSentAtOnceEndsTheDropForTheSetItStarts();
  TestTheRestOfADroppedSetIsDroppedEvenWhenTheConnectionHasRoom();
  TestTheCoreIsAskedOnlyOnceEverythingKeptIsSent();
  TestAFullConnectionKeepsTheNewestCellsAnswerOfEachGrid();
  return check_status();
}
