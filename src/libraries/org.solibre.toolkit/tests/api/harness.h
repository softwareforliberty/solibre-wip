// What the toolkit's public API tests share: an application connected to a fake
// platform, whose waits the test scripts, and readers of what it sent.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "../menu_lists.h"
#include "api/testing.h"
#include "core/ports.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

namespace solibre::toolkit::testing {

/// The messages of a type that were sent, as they were, in order.
template <typename Type>
[[nodiscard]] std::vector<Type> SentRaw(const FakePlatform &platform) {
  std::vector<Type> found;
  for (const detail::Message &message : platform.Sent()) {
    if (const auto *one = std::get_if<Type>(&message)) {
      found.push_back(*one);
    }
  }
  return found;
}

/// The messages of a type that were sent, in order. A `set-menu` and an
/// `open-pop-up` come with their lists gathered from the batches after them
/// (file-tracking R42), so a test reads a menu as one thing.
template <typename Type>
[[nodiscard]] auto SentOf(const FakePlatform &platform) {
  namespace app = display::protocol::app;
  if constexpr (std::is_same_v<Type, app::SetMenu>) {
    return GatheredMenus(platform.Sent());
  } else if constexpr (std::is_same_v<Type, app::OpenPopUp>) {
    return GatheredPopUps(platform.Sent());
  } else if constexpr (std::is_same_v<Type, app::CreateWindow>) {
    return GatheredWindows(platform.Sent());
  } else {
    return SentRaw<Type>(platform);
  }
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
inline constexpr Size kSize{.width = 560, .height = 640};
inline constexpr Size kMinimum{.width = 360, .height = 480};

/// One wait's messages, written in a braced list: a copy shares them, which a
/// list needs, and the wait that is scripted takes them.
class Batch {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
  Batch(detail::Received received)
      : received_(std::make_shared<detail::Received>(std::move(received))) {}
  [[nodiscard]] detail::Received Take() const { return std::move(*received_); }

 private:
  std::shared_ptr<detail::Received> received_;
};

/// An application over a fake platform, which the test drives by scripting
/// what each wait gives.
class Harness {
 public:
  /// An application whose worker's `environment` says it is the desktop's
  /// connection when `desktop` is true.
  explicit Harness(bool desktop = false) : desktop_(desktop) {
    auto fake = std::make_unique<FakePlatform>();
    platform_ = fake.get();
    solibre::testing::Expect(
        detail::Connector::Connect(app_, std::move(fake)).has_value());
  }

  [[nodiscard]] Application &App() { return app_; }
  [[nodiscard]] FakePlatform &Platform() { return *platform_; }

  /// A window, from the application, that is resizable, 560 by 640 with a
  /// minimum of 360 by 480 unless it is given other sizes. The test stops if
  /// the application refuses it.
  [[nodiscard]] Window &MakeWindow(Size size = kSize, Size minimum = kMinimum) {
    auto window = app_.CreateWindow("Demo", size, {.minimum = minimum});
    if (!window.has_value()) {
      // A refusal would be dereferenced next, which the hardened library ends
      // with a trap that names nothing: say it, and stop the test.
      std::fputs("Harness::MakeWindow: the application refused the window\n",
                 stderr);
      std::abort();
    }
    return window->get();
  }

  /// Scripts what the waits give: the worker's handshake with `session`, then
  /// each batch of `later` messages, one to a wait.
  void Script(const std::vector<Batch> &later = {}, std::uint32_t session = 0) {
    platform_->script.push_back(Handshake(session, desktop_));
    for (const Batch &batch : later) {
      platform_->script.push_back(batch.Take());
    }
  }

  /// Runs the loop over `Script`, and then the connection ends. The status
  /// `Run` gave.
  int Run(const std::vector<Batch> &later = {}, std::uint32_t session = 0) {
    Script(later, session);
    return app_.Run();
  }

 private:
  Application app_;
  FakePlatform *platform_ = nullptr;
  bool desktop_;
};

/// The parent the app added `node` under; the test fails for a node it never
/// added.
[[nodiscard]] inline std::uint32_t ParentOf(Harness &harness,
                                            std::uint32_t node) {
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.node == node) {
      return add.parent;
    }
  }
  solibre::testing::Expect(false);
  return 0;
}

/// The nodes the app added under `parent`, in order.
[[nodiscard]] inline std::vector<std::uint32_t> ChildrenOf(
    Harness &harness, std::uint32_t parent) {
  std::vector<std::uint32_t> children;
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.parent == parent) {
      children.push_back(add.node);
    }
  }
  return children;
}

/// The node whose text is `text`, or 0 when no node shows it.
[[nodiscard]] inline std::uint32_t NodeWithText(Harness &harness,
                                                const std::string &text) {
  using display::protocol::app::SetText;
  const auto shown = SentOf<SetText>(harness.Platform());
  const auto found = std::ranges::find(shown, text, &SetText::text);
  return found == shown.end() ? 0 : found->node;
}

/// A wait that gives a connection that ended, with `cause` as its failure.
[[nodiscard]] inline detail::Received Failed(const std::string &cause) {
  detail::Received failed;
  failed.ended = true;
  failed.failure = cause;
  return failed;
}

/// The worker's report of a pressed key `keysym` with `text`, while `node` has
/// the focus.
[[nodiscard]] inline app::Key KeyOn(std::uint32_t node, std::uint32_t keysym,
                                    std::string text) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = std::move(text),
                  .pressed = true,
                  .repeat = false,
                  .modifiers = 0,
                  .focus = static_cast<std::int32_t>(node),
                  .time = 0};
}

/// The worker's report of a press of count 1 on the cell at row 0, column 0 of
/// the grid `node`, at `time` milliseconds; the toolkit counts presses from
/// their times.
[[nodiscard]] inline app::GridPointer PressOnTheFirstCell(std::uint32_t node,
                                                          std::uint64_t time) {
  return app::GridPointer{.window = 1,
                          .node = node,
                          .row = 0,
                          .column = 0,
                          .header = false,
                          .count = 1,
                          .modifiers = 0,
                          .time = time};
}

/// The worker's report of a press of count 1 on the linked field `field`,
/// which it makes as a grid pointer on that node, at `time` milliseconds.
[[nodiscard]] inline app::GridPointer PressOnTheLinkedField(
    std::uint32_t field, std::uint64_t time) {
  return PressOnTheFirstCell(field, time);
}

/// Whether `result` is a failure, and with `error`.
[[nodiscard]] inline bool Is(const auto &result, Error error) {
  return !result.has_value() && result.error() == error;
}

/// The sweep of a node's offset from 0% to 70%, over the progress duration, in
/// and out and alternating, that `animate` is, repeated `repeat` times.
inline void ExpectOffsetSweep(const app::Animate &animate,
                              std::uint16_t repeat) {
  using solibre::testing::Expect;
  Expect(animate.property == app::Property::kOffset);
  Expect(animate.from == "0% 0" && animate.to == "70% 0");
  Expect(animate.duration == "motion.progress");
  Expect(animate.easing == app::Easing::kEaseInOut);
  Expect(animate.repeat == repeat && animate.alternate);
}

/// A `W` made of `args` and set as the content of a new window, node 1.
template <typename W, typename... Args>
[[nodiscard]] W &ContentOf(Harness &harness, Args &&...args) {
  auto content = harness.MakeWindow().SetContent(
      std::make_unique<W>(std::forward<Args>(args)...));
  solibre::testing::Expect(content.has_value());
  return content->get();
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_HARNESS_H_
