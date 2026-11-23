// What the toolkit's public API tests share: an application connected to a fake
// platform, whose waits the test scripts, and readers of what it sent.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/testing.h"
#include "core/ports.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

namespace solibre::toolkit::testing {

/// The messages of a type that were sent, in order.
template <typename Type>
[[nodiscard]] std::vector<Type> SentOf(const FakePlatform &platform) {
  std::vector<Type> found;
  for (const detail::Message &message : platform.Sent()) {
    if (const auto *one = std::get_if<Type>(&message)) {
      found.push_back(*one);
    }
  }
  return found;
}

/// The one message of a type that was sent for the node, or none made.
template <typename Type>
[[nodiscard]] Type LastFor(const FakePlatform &platform, std::uint32_t node) {
  Type last;
  for (const Type &one : SentOf<Type>(platform)) {
    if (one.node == node) {
      last = one;
    }
  }
  return last;
}

/// The demo window's size and least size, which the tests' windows have.
inline constexpr Size kSize{560, 640};
inline constexpr Size kMinimum{360, 480};

/// An application over a fake platform, which the test drives by scripting
/// what each wait gives.
class Harness {
 public:
  Harness() {
    auto fake = std::make_unique<FakePlatform>();
    platform_ = fake.get();
    solibre::testing::Expect(
        detail::Connector::Connect(app_, std::move(fake)).has_value());
  }

  [[nodiscard]] Application &App() { return app_; }
  [[nodiscard]] FakePlatform &Platform() { return *platform_; }

  /// A window, from the application, that is resizable, 560 by 640 with a
  /// minimum of 360 by 480.
  [[nodiscard]] Window &MakeWindow() {
    auto window = app_.CreateWindow("Demo", kSize, kMinimum, true);
    solibre::testing::Expect(window.has_value());
    return window->get();
  }

  /// Runs the loop: the worker's handshake with `session`, then each batch of
  /// `later` messages, one to a wait, and then the connection ends. The
  /// status `Run` gave.
  int Run(std::vector<detail::Received> later = {}, std::uint32_t session = 0) {
    platform_->script.push_back(Handshake(session));
    for (auto &batch : later) {
      platform_->script.push_back(std::move(batch));
    }
    return app_.Run();
  }

 private:
  Application app_;
  FakePlatform *platform_ = nullptr;
};

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_
