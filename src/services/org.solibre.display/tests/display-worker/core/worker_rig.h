// The worker's tests' rig: the core's and the app's side of the handshake, the
// messages the cases send, and `Rig`, a worker with its first handshake done
// and the app joined.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_RIG_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_RIG_H_

#include <unistd.h>

// jscpd:ignore-start (each test names the headers it uses)
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
// jscpd:ignore-end

#include "../../../../../../tests/support/cxx/expect.h"
#include "core/worker.h"
#include "fake_output.h"
#include "fake_unicode.h"
#include "kit/unique_fd.h"
#include "menu_batches.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are the cases' ids, sizes and scales.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

/// The core's handshake on a channel: `hello`, `start` when it is the first
/// channel, the theme at `scale` (in 256ths) and its three fonts.
inline void Handshake(Worker &worker, bool first, std::uint32_t scale = 256,
                      std::uint32_t session = 3, int fonts = 3,
                      bool hello = true, int screen_width = 1920,
                      int screen_height = 1080, bool desktop = false,
                      const std::string &bundle = "", bool opening = false,
                      bool theme_right = false,
                      protocol::worker::ThemeVariant variant =
                          protocol::worker::ThemeVariant::kLight,
                      const protocol::worker::AboutValues &about = {}) {
  if (hello) {
    solibre::testing::Expect(worker
                                 .OnCore(protocol::worker::Hello{
                                     .min_version = 13, .max_version = 13})
                                 .has_value());
  }
  if (first) {
    solibre::testing::Expect(
        worker
            .OnCore(protocol::worker::Start{.session = session,
                                            .desktop = desktop,
                                            .bundle = bundle,
                                            .opening = opening,
                                            .theme = theme_right,
                                            .about = about})
            .has_value());
  }
  if (screen_width > 0) {
    solibre::testing::Expect(
        worker
            .OnCore(protocol::worker::Screen{.width = screen_width,
                                             .height = screen_height})
            .has_value());
  }
  protocol::worker::Theme theme;
  theme.text.bytes = 1;
  theme.variant = variant;
  theme.scale = scale;
  theme.fonts = 3;
  solibre::testing::Expect(worker.OnCore(std::move(theme)).has_value());
  for (int i = 0; i < fonts; ++i) {
    protocol::worker::Font font;
    font.font = kit::UniqueFd(::dup(1));
    solibre::testing::Expect(worker.OnCore(std::move(font)).has_value());
  }
}

/// The app's side: it answers `session 3`, then makes window 1, 100 by 80.
inline void Join(Worker &worker, std::uint32_t session = 3) {
  solibre::testing::Expect(
      worker.OnApp(protocol::app::Hello{.min_version = 14, .max_version = 14})
          .has_value());
  solibre::testing::Expect(
      worker.OnApp(protocol::app::Join{session}).has_value());
}

inline void Apply(Worker &worker, protocol::app::FromApp message) {
  solibre::testing::Expect(worker.OnApp(std::move(message)).has_value());
}

/// A menu's list goes in batches.
inline void Apply(Worker &worker, const Listed &listed) {
  for (protocol::app::FromApp &one : InBatches(listed)) {
    solibre::testing::Expect(worker.OnApp(std::move(one)).has_value());
  }
}

/// Whether the worker took every message of a menu's list.
inline bool TakesAll(Worker &worker, const Listed &listed) {
  bool all = true;
  for (protocol::app::FromApp &one : InBatches(listed)) {
    all = worker.OnApp(std::move(one)).has_value() && all;
  }
  return all;
}

/// The core's pointer event of `kind` with `button` at (x, y) of `window`, in
/// units, at `time`, which the worker takes.
inline void CorePointer(Worker &worker, std::uint32_t window,
                        protocol::worker::PointerKind kind,
                        protocol::worker::Button button, int x, int y,
                        std::uint64_t time = 0) {
  solibre::testing::Expect(
      worker
          .OnCore(protocol::worker::Pointer{.window = window,
                                            .kind = kind,
                                            .button = button,
                                            .x = x * 256,
                                            .y = y * 256,
                                            .time = time})
          .has_value());
}

/// The core's key `keysym`, typing `text`, pressed or released in `window`,
/// which the worker takes.
inline void CoreKey(Worker &worker, std::uint32_t window, std::uint32_t keysym,
                    const std::string &text, bool pressed) {
  solibre::testing::Expect(
      worker
          .OnCore(protocol::worker::Key{.window = window,
                                        .keysym = keysym,
                                        .text = text,
                                        .pressed = pressed})
          .has_value());
}

/// The core's vertical scroll of `dy` from `source` over `window`, which the
/// worker takes.
inline void CoreScroll(Worker &worker, std::uint32_t window,
                       protocol::worker::ScrollSource source, int dy) {
  solibre::testing::Expect(
      worker
          .OnCore(protocol::worker::Scroll{.window = window,
                                           .source = source,
                                           .dx = 0,
                                           .dy = dy,
                                           .stop = false})
          .has_value());
}

/// The creation of a fixed normal window `id` titled `title`.
inline protocol::app::CreateWindow NormalWindow(std::uint32_t id = 1,
                                                int width = 100,
                                                int height = 80,
                                                std::string title = "t") {
  return {.window = id,
          .title = std::move(title),
          .width = width,
          .height = height,
          .min_width = 64,
          .min_height = 64,
          .resizable = false};
}

inline void MakeWindow(Worker &worker, std::uint32_t id = 1, int width = 100,
                       int height = 80) {
  Apply(worker, NormalWindow(id, width, height));
  Apply(worker, protocol::app::Commit{});
}

/// A box at (1, 1) of 10 by 10 on the card's fill, a real change to draw.
inline void AddBox(Worker &worker, std::uint32_t node) {
  Apply(worker, Added(node, protocol::app::NodeKind::kBox));
  auto box = Placed<protocol::app::SetBox>(node, 1, 1, 10, 10);
  box.container.fill = "card.fill";
  Apply(worker, box);
  Apply(worker, protocol::app::Commit{});
}

/// A text of 50 by 20 on the button's colour, which the worker lays out.
inline void SetText(Worker &worker, std::uint32_t node,
                    const std::string &text) {
  auto set = Placed<protocol::app::SetText>(node, 0, 0, 50, 20);
  set.text = text;
  set.colour = "button.text";
  Apply(worker, set);
  Apply(worker, protocol::app::Commit{});
}

inline void AddText(Worker &worker, std::uint32_t node,
                    const std::string &text) {
  Apply(worker, Added(node, protocol::app::NodeKind::kText));
  SetText(worker, node, text);
}

// A worker with its first handshake done and the app joined.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that the cases read.
struct Rig {
  Rig() : worker(output, unicode) {
    Handshake(worker, true);
    Join(worker);
    output.ForgetLog();
  }

  /// The frames made so far once the clock has moved `by` microseconds and
  /// the worker's timer has fired.
  std::size_t FramesAfter(std::int64_t by) {
    output.Advance(by);
    worker.OnTime();
    return output.Count("core frame");
  }

  FakeWorkerOutput output;
  FakeUnicode unicode;
  Worker worker;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_RIG_H_
