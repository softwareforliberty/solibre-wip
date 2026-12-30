// A platform for the toolkit's tests: what is sent is kept, what a wait gives
// is scripted, and time moves only when a test moves it.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_FAKE_PLATFORM_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_FAKE_PLATFORM_H_

#include <poll.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/ports.h"
#include "protocol/app.h"
#include "silent_fonts.h"
#include "solibre/toolkit/error.h"
#include "support.h"

namespace solibre::toolkit::testing {

namespace app = display::protocol::app;
using detail::Message;
using detail::Received;
using detail::TimePoint;

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class FakePlatform final : public detail::Platform {
 public:
  [[nodiscard]] detail::Transport &Out() override { return transport_; }
  [[nodiscard]] detail::Clock &Time() override { return clock_; }
  [[nodiscard]] detail::Waker &Wakeup() override { return waker_; }
  [[nodiscard]] detail::PixelSealer &Sealer() override { return sealer_; }
  [[nodiscard]] detail::IconFiles &Icons() override { return icons; }
  [[nodiscard]] detail::TextMemory &Text() override { return text; }
  [[nodiscard]] detail::TextFontsMaker &Fonts() override { return fonts_maker; }

  // The scripted waits in order; once they are used up the connection ends.
  [[nodiscard]] Received Wait(std::optional<TimePoint> deadline,
                              const std::vector<int> &watched) override {
    deadlines.push_back(deadline);
    watched_lists.push_back(watched);
    if (script.empty()) {
      Received ended;
      ended.ended = true;
      return ended;
    }
    Received next = std::move(script.front());
    script.pop_front();
    PollWatched(watched, next);
    return next;
  }

  /// Names in `received` each of the `watched` descriptors that is ready now,
  /// as the system says, never waiting.
  static void PollWatched(const std::vector<int> &watched, Received &received) {
    std::vector<pollfd> polled;
    polled.reserve(watched.size());
    for (const int descriptor : watched) {
      polled.push_back(
          pollfd{.fd = descriptor, .events = POLLIN, .revents = 0});
    }
    if (polled.empty() || ::poll(polled.data(), polled.size(), 0) <= 0) {
      return;
    }
    for (const pollfd &each : polled) {
      if (each.revents != 0) {
        received.ready.push_back(each.fd);
      }
    }
  }

  /// Everything sent, in order.
  [[nodiscard]] const std::vector<Message> &Sent() const {
    return transport_.sent;
  }

  /// How many of the sent messages are a `Type`.
  template <typename Type>
  [[nodiscard]] std::size_t Count() const {
    std::size_t count = 0;
    for (const Message &message : transport_.sent) {
      count += std::holds_alternative<Type>(message) ? 1 : 0;
    }
    return count;
  }

  /// How many messages went with sealed pixels.
  [[nodiscard]] std::size_t SentWithPixels() const {
    return transport_.with_pixels;
  }

  /// Makes the sealer seal as told, or fail again.
  void SealPixels(bool seals) { sealer_.seals = seals; }

  /// The pixels each seal was given, in order.
  [[nodiscard]] const std::vector<std::vector<std::uint32_t>> &Sealed() const {
    return sealer_.given;
  }

  void ClearSent() { transport_.sent.clear(); }
  void FailSends() { transport_.fail = true; }
  void Advance(std::chrono::milliseconds time) { clock_.now += time; }
  [[nodiscard]] TimePoint Now() const { return clock_.now; }
  [[nodiscard]] int Wakes() const { return waker_.wakes; }

  std::deque<Received> script;
  std::vector<std::optional<TimePoint>> deadlines;
  /// The descriptors the loop asked each wait to watch.
  std::vector<std::vector<int>> watched_lists;
  FakeIconFiles icons;
  FakeTextMemory text;
  RecordingMaker fonts_maker;

 private:
  struct FakeTransport final : detail::Transport {
    bool Send(const Message &message,
              const detail::SealedPixels *pixels) override {
      if (fail) {
        return false;
      }
      sent.push_back(message);
      with_pixels += pixels != nullptr ? 1 : 0;
      return true;
    }
    [[nodiscard]] std::string Failure() const override {
      return fail ? "cannot send: fake" : "";
    }
    std::vector<Message> sent;
    std::size_t with_pixels = 0;
    bool fail = false;
  };
  struct FakeClock final : detail::Clock {
    TimePoint Now() override { return now; }
    TimePoint now;
  };
  struct FakeWaker final : detail::Waker {
    void Wake() override { ++wakes; }
    std::atomic<int> wakes = 0;
  };
  struct FakeSealer final : detail::PixelSealer {
    std::expected<std::shared_ptr<const detail::SealedPixels>, Error> Seal(
        std::span<const std::uint32_t> pixels, int /*width*/,
        int /*height*/) override {
      if (!seals) {
        return std::unexpected(Error::kOutOfRange);
      }
      given.emplace_back(pixels.begin(), pixels.end());
      return std::make_shared<const FakePixels>(++sealed);
    }
    bool seals = false;
    int sealed = 0;
    std::vector<std::vector<std::uint32_t>> given;
  };

  FakeTransport transport_;
  FakeClock clock_;
  FakeWaker waker_;
  FakeSealer sealer_;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

/// A received batch of messages, which are built in place: a message that
/// holds a descriptor is not copied.
template <typename... Message>
Received Messages(Message &&...messages) {
  Received received;
  (received.messages.emplace_back(std::forward<Message>(messages)), ...);
  return received;
}

/// A received batch of `count` `open`s of the paths `/0`, `/1` and on.
inline Received NumberedOpens(int count) {
  Received opens;
  for (int each = 0; each < count; ++each) {
    opens.messages.emplace_back(app::Open{"/" + std::to_string(each)});
  }
  return opens;
}

/// The worker's first `environment`: a screen of 1280 by 720 units at scale 1,
/// the desktop's connection when `desktop` is true, in no bundle folder.
inline app::Environment FirstEnvironment(bool desktop = false) {
  constexpr std::uint32_t kScaleOne = 256;
  constexpr std::int32_t kWidth = 1280;
  constexpr std::int32_t kHeight = 720;
  return app::Environment{.scale = kScaleOne,
                          .width = kWidth,
                          .height = kHeight,
                          .desktop = desktop,
                          .bundle = ""};
}

/// The first `environment` of an app's connection, that holds the theme
/// right (system-settings R15) when `theme` is true.
inline app::Environment EnvironmentWithTheme(bool theme = true) {
  app::Environment environment = FirstEnvironment();
  environment.theme = theme;
  return environment;
}

/// The worker's hello, of the versions the toolkit speaks.
inline app::Hello WorkerHello() {
  return app::Hello{.min_version = app::kMinVersion,
                    .max_version = app::kMaxVersion};
}

/// The worker's first messages: its hello, a session, and, for the first
/// session only, the first `environment` that `Connect` waits for, which is
/// the desktop's when `desktop` is true.
inline Received Handshake(std::uint32_t session = 0, bool desktop = false) {
  Received received = Messages(WorkerHello(), app::Session{session});
  if (session == 0) {
    received.messages.emplace_back(FirstEnvironment(desktop));
  }
  return received;
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_FAKE_PLATFORM_H_
