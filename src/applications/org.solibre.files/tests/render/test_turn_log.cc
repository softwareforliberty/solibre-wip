// Covers: files-app Q2
//
// The turn log: a turn of the event loop that takes 100 ms or more, from the
// first Files handler of the turn to the end of its messages, says
// `files: turn <n> ms`; a quicker one says nothing, and many marks in a turn
// are one turn.
#include "turn_log.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "fakes.h"

// The numbers are milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::TurnLog;
using solibre::files::testing::FakeClock;
using solibre::testing::Expect;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

// A turn log over a worker, which says its lines into `lines`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = "",
                               .screen_width = 1280,
                               .screen_height = 720}),
        log(joined.application, clock,
            [this](const std::string &line) { lines.push_back(line); }) {}

  FakeClock clock;
  std::vector<std::string> lines;
  TurnLog log;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: files-app Q2: a turn of 100 ms or more says how long it took, once,
// however many handlers marked it.
void TestATurnOfAHundredMillisecondsIsSaid() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.log.Mark();
    rig.clock.steady += 60;
    rig.log.Mark();
    rig.clock.steady += 40;
  });
  Expect(rig.Run() == 1);

  Expect(rig.lines == std::vector<std::string>{"files: turn 100 ms"});
}

// Covers: files-app Q2: a turn of less than 100 ms says nothing.
void TestAQuickTurnSaysNothing() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.log.Mark();
    rig.clock.steady += 99;
  });
  Expect(rig.Run() == 1);

  Expect(rig.lines.empty());
}

// Covers: files-app Q2: each turn is measured from its own first mark.
void TestEachTurnIsMeasuredFromItsOwnFirstMark() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.log.Mark();
    rig.clock.steady += 120;
  });
  rig.Loop().Then([&rig] {
    rig.log.Mark();
    rig.clock.steady += 130;
  });
  Expect(rig.Run() == 1);

  Expect(rig.lines == (std::vector<std::string>{"files: turn 120 ms",
                                                "files: turn 130 ms"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATurnOfAHundredMillisecondsIsSaid();
  TestAQuickTurnSaysNothing();
  TestEachTurnIsMeasuredFromItsOwnFirstMark();
  return check_status();
}
