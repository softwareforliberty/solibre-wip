// The audit's measurement of the controls whose state the app holds
// (controls-state-in-app-part-1 Q1): an app's window with one switch over the
// `app` interface held in memory, the worker's core answering it in one
// process, every frame rasterized. Each of 200 clicks is timed from the
// release's arrival at the worker to the first frame drawn with the knob moved
// towards the state the app sent: the time the fake clock goes on by for that
// frame, which the worker paces, added to the real time. After each, untimed,
// the app's state and the frame's knob are checked to be where the click put
// them.
//
// Each run is a fresh session and its figure the p95 of its clicks; the figure
// reported is the fastest of five runs after a warm-up, printed with its
// target and limit, and one over its limit fails the run.
#include <algorithm>
// jscpd:ignore-start (each timed program of the joined app names what it uses
// and the shared helpers' names)
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../libraries/org.solibre.toolkit/tests/app_rig.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../render/reference.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "protocol/worker.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/switch.h"
#include "speed_support.h"

// The sizes and the target are the spec's Q1.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace speed = solibre::display::testing::speed;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::testing::Image;
using solibre::toolkit::Column;
using solibre::toolkit::Switch;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::JoinedRig;
using speed::Check;
using speed::Clock;
using speed::Milliseconds;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr double kScale = 2;
constexpr SizeD kWindowSize{.width = 700, .height = 500};
constexpr std::size_t kClicks = 200;
// Longer than the worker paces its frames by, in microseconds, so that a
// click's own frame waits for nothing.
constexpr std::int64_t kPause = 20000;

// More of the worker's frames than any fade or move lasts.
constexpr int kRestFrames = 16;

// The target, from Q1.
constexpr double kSwitchClickTargetMs = 16.7;

// What one click took, in milliseconds: the fake clock's wait for the frame,
// and the real time.
struct Taken {
  double wait_ms = 0;
  double real_ms = 0;
};

// An app of one window with one switch, over a worker, and the script of the
// clicks on it.
class Session : public JoinedRig {
 public:
  Session() : JoinedRig(AppStage("", kScale)) {
    // While a click is timed, a paced frame that draws nothing doesn't end
    // the wait for the one that does.
    Loop().WhenIdle([this] {
      const bool did = Worker().Settle();
      return did || (timing_ && ++waited_ < kRestFrames);
    });
    Worker().KeepFrames([this](const Image &frame) { Drawn(frame); });
    // jscpd:ignore-start (each session joins a window of its own)
    auto window = joined.application.CreateWindow(
        "Controls speed", {.width = static_cast<int>(kWindowSize.width),
                           .height = static_cast<int>(kWindowSize.height)});
    Check(window.has_value());
    auto content = window->get().SetContent(std::make_unique<Column>());
    Check(content.has_value());
    // jscpd:ignore-end
    auto added = content->get().Add(std::make_unique<Switch>("Wi-Fi"));
    Check(added.has_value());
    switch_ = &added->get();
  }

  // Clicks the switch `kClicks` times; gives what each click took.
  std::vector<Taken> Click() {
    for (std::size_t i = 0; i < kClicks; ++i) {
      Loop().Then([this, i] {
        Finish(i);
        Begin();
      });
    }
    Loop().Then([this] { Finish(kClicks); });
    Check(Run() == 1);
    Check(Loop().Rejected().empty());
    Check(taken_.size() == kClicks);
    return taken_;
  }

 private:
  // The pixel of the knob's outer edge on the side it rests at while the
  // switch is `on`, which it leaves as it moves off.
  [[nodiscard]] std::uint32_t Edge(const Image &frame, bool on) const {
    return frame.At(static_cast<int>((box_.x + (on ? 37 : 3)) * kScale),
                    static_cast<int>((box_.y + (box_.height / 2)) * kScale));
  }

  // Sends the worker's `kind` of the left button on the switch's track.
  void Send(worker_if::PointerKind kind) {
    worker_if::Pointer pointer = At(kind, box_, kWindow);
    if (kind == worker_if::PointerKind::kMotion) {
      pointer.button = worker_if::Button::kNone;
    }
    Check(Worker().Core().OnCore(pointer).has_value());
  }

  // Runs the worker's frames until every fade and move has ended.
  void Rest() {
    for (int frame = 0; frame < kRestFrames; ++frame) {
      Worker().Settle();
    }
  }

  // Brings the pointer onto the switch and presses it, lets its looks settle,
  // and releases it, which the clock starts at.
  void Begin() {
    box_ = BoxOf(
        Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kWindowSize),
        CoreAccess::StateOf(*switch_).Children().at(1)->Id());
    Send(worker_if::PointerKind::kMotion);
    Send(worker_if::PointerKind::kPress);
    Rest();
    Worker().Output().Advance(kPause);
    was_on_ = switch_->IsOn();
    knob_ = Edge(Worker().Frame(kWindow), was_on_);
    timing_ = true;
    waited_ = 0;
    released_ = Worker().Output().Now();
    began_ = Clock::now();
    Send(worker_if::PointerKind::kRelease);
  }

  // A frame the worker drew: the click's is the first with the knob moved.
  void Drawn(const Image &frame) {
    const Clock::time_point now = Clock::now();
    if (!timing_ || Edge(frame, was_on_) == knob_) {
      return;
    }
    timing_ = false;
    taken_.push_back(
        {.wait_ms =
             static_cast<double>(Worker().Output().Now() - released_) / 1000,
         .real_ms = Milliseconds(now - began_)});
  }

  // The step after `clicks` of them: the last was timed, the app's state is
  // the other one, and the frame's knob rests there.
  void Finish(std::size_t clicks) {
    if (clicks == 0) {
      return;
    }
    Check(taken_.size() == clicks);
    Check(switch_->IsOn() != was_on_);
    Rest();
    Check(Edge(Worker().Frame(kWindow), !was_on_) == knob_);
  }

  Switch *switch_ = nullptr;
  RectF box_;
  bool was_on_ = false;
  bool timing_ = false;
  int waited_ = 0;
  std::uint32_t knob_ = 0;
  std::int64_t released_ = 0;
  Clock::time_point began_;
  std::vector<Taken> taken_;
};

// The 95th percentile of one part of the clicks' times, or of the parts
// together.
template <typename Part>
double P95Of(const std::vector<Taken> &taken, Part part) {
  std::vector<double> samples;
  samples.reserve(taken.size());
  for (const Taken &one : taken) {
    samples.push_back(part(one));
  }
  return speed::P95(samples);
}

// Q1: prints the switch's figure, and the two parts of the fastest run's;
// true when it is over its limit.
bool SwitchOver() {
  // The warm-up's clicks, then each run's.
  std::vector<std::vector<Taken>> runs;
  const auto figure = [](const std::vector<Taken> &taken) {
    return P95Of(taken,
                 [](const Taken &one) { return one.wait_ms + one.real_ms; });
  };
  const speed::RepeatedTiming timing = speed::Repeat([&runs, &figure] {
    Session session;
    runs.push_back(session.Click());
    return figure(runs.back());
  });
  constexpr std::string_view kFigure = "switch click to frame p95";
  speed::ReportRuns("controls-speed", kFigure, timing);
  const auto fastest =
      std::ranges::min_element(runs.begin() + 1, runs.end(), {}, figure);
  std::puts(
      std::format("controls-speed: of the fastest run, the fake clock's "
                  "wait p95 {:.2f} ms, the real time p95 {:.2f} ms",
                  P95Of(*fastest, [](const Taken &one) { return one.wait_ms; }),
                  P95Of(*fastest, [](const Taken &one) { return one.real_ms; }))
          .c_str());
  return speed::ReportFigure("controls-speed", kFigure, timing.Value(),
                             kSwitchClickTargetMs);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() { return SwitchOver() ? 1 : 0; }
