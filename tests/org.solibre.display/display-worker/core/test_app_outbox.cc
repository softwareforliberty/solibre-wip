// Covers: toolkit-demo R34, R42, R47, R48, scene-workers R6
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

void TestMessagesTheConnectionTakesGoAtOnceInOrder() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{1, 4, app::RegionKind::kPressed});
  outbox.Send(app::Edited{1, 5, 2, "ab"});
  outbox.Send(app::Resized{1, 300, 200});

  Expect(output.Log() ==
         (Log{"app region 4 pressed", "app edited 1 5 serial 2 ab",
              "app resized 1 300x200"}));
  Expect(!outbox.WantsWritable());
}

// jscpd:ignore-start (cases repeat their setup so each reads alone)
void TestAFullConnectionKeepsTheNewestOfEachFieldListAndWindow() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  outbox.Send(app::Edited{1, 6, 1, "x"});
  // jscpd:ignore-end
  outbox.Send(app::Edited{1, 5, 2, "ab"});
  outbox.Send(app::RowsWanted{1, 7, 0, 9});
  outbox.Send(app::RowsWanted{1, 7, 10, 19});
  outbox.Send(app::Resized{1, 300, 200});
  outbox.Send(app::Resized{2, 100, 100});
  outbox.Send(app::Resized{1, 320, 240});
  Expect(outbox.WantsWritable());

  output.SetAppRoom(-1);
  Expect(!outbox.OnWritable().has_value());

  Expect(output.Log() ==
         (Log{"app edited 1 6 serial 1 x", "app edited 1 5 serial 2 ab",
              "app rows-wanted 1 7 10-19", "app resized 2 100x100",
              "app resized 1 320x240"}));
  Expect(!outbox.WantsWritable());
}

void TestAFullConnectionDropsEveryOtherMessage() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Region{1, 4, app::RegionKind::kClicked});
  outbox.Send(app::Key{1, 65, "a", true});
  outbox.Send(app::Focus{1, true});
  outbox.Send(app::Close{1});
  outbox.Send(app::Submitted{1, 5});

  Expect(!outbox.WantsWritable());
  output.SetAppRoom(-1);
  Expect(!outbox.OnWritable().has_value());
  Expect(output.Log().empty());
}

void TestAMessageNeverGoesAheadOfOneKept() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  // The connection drains, but the kept message goes first.
  output.SetAppRoom(-1);
  outbox.Send(app::Region{1, 4, app::RegionKind::kClicked});
  outbox.Send(app::Edited{1, 6, 1, "b"});
  Expect(output.Log().empty());

  Expect(!outbox.OnWritable().has_value());
  Expect(output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app edited 1 6 serial 1 b"}));
}

void TestAConnectionThatTakesSomeKeepsTheRest() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  outbox.Send(app::Edited{1, 6, 1, "b"});
  outbox.Send(app::Edited{1, 7, 1, "c"});

  output.SetAppRoom(2);
  Expect(!outbox.OnWritable().has_value());
  Expect(output.Log() ==
         (Log{"app edited 1 5 serial 1 a", "app edited 1 6 serial 1 b"}));
  Expect(outbox.WantsWritable());

  output.SetAppRoom(-1);
  Expect(!outbox.OnWritable().has_value());
  Expect(output.Log().back() == "app edited 1 7 serial 1 c");
  Expect(!outbox.WantsWritable());
}

void TestAPingTheConnectionTakesIsReportedAtOnce() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  outbox.Send(app::Region{1, 4, app::RegionKind::kClicked});

  Expect(outbox.SendPing(3) == std::optional<std::uint32_t>(3));
  Expect(output.Log() == (Log{"app region 4 clicked", "app ping 3"}));
  Expect(!outbox.WantsWritable());
}

void TestAPingTheConnectionCannotTakeIsKeptAndSentFirst() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  Expect(!outbox.SendPing(4).has_value());
  Expect(outbox.WantsWritable());

  output.SetAppRoom(-1);
  Expect(outbox.OnWritable() == std::optional<std::uint32_t>(4));
  Expect(output.Log() == (Log{"app ping 4", "app edited 1 5 serial 1 a"}));
  Expect(!outbox.WantsWritable());
}

void TestAKeptPingStaysKeptUntilTheConnectionTakesIt() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  Expect(!outbox.SendPing(4).has_value());

  Expect(!outbox.OnWritable().has_value());
  Expect(outbox.WantsWritable());
  output.SetAppRoom(1);
  Expect(outbox.OnWritable() == std::optional<std::uint32_t>(4));
  Expect(output.Log() == (Log{"app ping 4"}));
}

void TestAPingWaitsBehindMessagesKeptBeforeIt() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  output.SetAppRoom(-1);
  // The connection can take it now, but a kept message is waiting: the ping
  // is kept with it, and goes first, as the ping always does.
  Expect(!outbox.SendPing(9).has_value());
  Expect(output.Log().empty());
}

void TestTakeGaveSaysWhetherAnyMessageWasGivenSinceTheLastCall() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  Expect(!outbox.TakeGave());
  output.SetAppRoom(0);
  outbox.Send(app::Region{1, 4, app::RegionKind::kPressed});
  Expect(outbox.TakeGave());
  Expect(!outbox.TakeGave());
  Expect(!outbox.SendPing(1).has_value());
  Expect(!outbox.TakeGave());
}

void TestAClosedOutboxKeepsAndSendsNothing() {
  FakeWorkerOutput output;
  AppOutbox outbox(output);
  output.SetAppRoom(0);
  outbox.Send(app::Edited{1, 5, 1, "a"});
  Expect(!outbox.SendPing(2).has_value());
  outbox.Close();

  Expect(!outbox.WantsWritable());
  output.SetAppRoom(-1);
  outbox.Send(app::Region{1, 4, app::RegionKind::kPressed});
  Expect(!outbox.SendPing(3).has_value());
  Expect(!outbox.OnWritable().has_value());
  Expect(output.Log().empty());
  Expect(!outbox.WantsWritable());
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
  return check_status();
}
