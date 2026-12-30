// The cases that every app's whole run over a fake platform is held to: the
// line each failure says, the window it opens, and the status. An app's test
// gives each case the app's run as a function of the application, and what it
// says or opens.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_RUN_CASES_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_RUN_CASES_H_

#include <functional>
#include <string>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"

namespace solibre::toolkit::testing {

/// What an app's run did: its status and the lines it said.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct RunOutcome {
  int status = 0;
  std::vector<std::string> lines;

  /// Where the run says its lines: they are kept in `lines`.
  [[nodiscard]] std::function<void(const std::string &)> Sink() {
    return [this](const std::string &line) { lines.push_back(line); };
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

/// Checks that the run exited 1 and said just `line`.
inline void ExpectExitedSaying(const RunOutcome &outcome,
                               const std::string &line) {
  solibre::testing::Expect(outcome.status == 1);
  solibre::testing::Expect(outcome.lines == std::vector<std::string>{line});
}

/// With no display to connect to the app says `line` and exits 1.
template <typename Run>
void ExpectSaysWhenThereIsNoDisplay(const Run &run, const std::string &line) {
  // NOLINTNEXTLINE(misc-const-correctness): `run` takes it by reference.
  Application application;

  const RunOutcome outcome = run(application);

  ExpectExitedSaying(outcome, line);
}

/// A window the toolkit refuses is said as `line`, and the app exits 1.
template <typename Run>
void ExpectSaysWhenItCannotMakeTheWindow(const Run &run,
                                         const std::string &line) {
  // A window of the least size, so 256 of them are well within the display's
  // device pixels.
  constexpr Size kSmall{.width = 64, .height = 64};
  Harness harness;
  // A connection holds at most 256 windows, so the app's is the 257th.
  constexpr int kWindowsAlreadyMade = 256;
  for (int window = 0; window < kWindowsAlreadyMade; ++window) {
    (void)harness.MakeWindow(kSmall, kSmall);
  }

  const RunOutcome outcome = run(harness.App());

  ExpectExitedSaying(outcome, line);
}

/// A connection that failed has its cause said as `line` after `Run`, with the
/// status 1.
template <typename Run>
void ExpectSaysWhyTheConnectionFailed(const Run &run, const std::string &line) {
  Harness harness;
  harness.Script({Failed("cannot receive: errno 5")});

  const RunOutcome outcome = run(harness.App());

  ExpectExitedSaying(outcome, line);
}

/// A connection that ends in order exits 1 with no cause and says nothing,
/// after the app has opened its one window, titled `title`.
template <typename Run>
void ExpectOpensItsWindowAndSaysNothingWhenTheConnectionEndsInOrder(
    const Run &run, const std::string &title) {
  Harness ended;
  ended.Platform().script.push_back(Handshake());

  const RunOutcome outcome = run(ended.App());

  solibre::testing::Expect(outcome.status == 1);
  solibre::testing::Expect(outcome.lines.empty());
  const auto creates =
      SentOf<solibre::display::protocol::app::CreateWindow>(ended.Platform());
  solibre::testing::Expect(creates.size() == 1);
  solibre::testing::Expect(!creates.empty() && creates.front().title == title);
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_RUN_CASES_H_
