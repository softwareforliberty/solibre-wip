// A replaced worker, for the integration tests: what an app sends a new
// session, given to a worker that was told nothing before.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_REPLACED_WORKER_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_REPLACED_WORKER_H_

#include <algorithm>
#include <string>
#include <variant>
#include <vector>

#include "../../../../tests/support/cxx/expect.h"
#include "api/harness.h"
#include "core/ports.h"
#include "loopback_platform.h"
#include "protocol/app.h"

namespace solibre::toolkit::testing {

/// Runs the app of `harness`, then replaces its worker, and gives what the
/// app sent the new one. The app is to make all its changes before the run,
/// so that they go in one transaction.
[[nodiscard]] inline std::vector<detail::Message> SentToANewWorker(
    Harness &harness) {
  namespace app = display::protocol::app;
  solibre::testing::Expect(
      harness.Run({Messages(), Messages(app::Session{4})}) == 1);
  const std::vector<detail::Message> &sent = harness.Platform().Sent();
  const auto commit = std::ranges::find_if(sent, [](const auto &message) {
    return std::holds_alternative<app::Commit>(message);
  });
  solibre::testing::Expect(commit != sent.end());
  if (commit == sent.end()) {
    return {};
  }
  return {commit + 1, sent.end()};
}

/// Gives `messages`, none of them a surface, to the worker of `fresh` and its
/// mirror; the worker is to refuse none.
inline void GiveTheWorker(const std::vector<detail::Message> &messages,
                          const Joined &fresh) {
  for (const detail::Message &message : messages) {
    // The greeting is the core's to take, not the worker's.
    if (!std::holds_alternative<display::protocol::app::Hello>(message) &&
        !std::holds_alternative<display::protocol::app::Join>(message)) {
      solibre::testing::Expect(fresh.loop->Out().Send(message, nullptr));
    }
  }
  for (const std::string &problem : fresh.loop->Rejected()) {
    solibre::testing::Expect(false, problem);
  }
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_REPLACED_WORKER_H_
