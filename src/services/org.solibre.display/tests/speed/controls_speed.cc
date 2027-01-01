// The audit's measurement of the controls whose state the app holds
// (controls-state-in-app-part-1 Q1, Q2): an app's window over the `app`
// interface held in memory, the worker's core answering it in one process,
// every frame rasterized. Each of 200 inputs is timed from its arrival at the
// worker to the first frame drawn that looks different because of the state the
// app sent: the time the fake clock goes on by for that frame, which the worker
// paces, added to the real time. After each, untimed, the app's state and the
// frame are checked to be where the input put them.
//
// Q1 clicks a window's one switch, each timed from the release, until the knob
// is drawn moved. Q2 drags the divider of a split view, each drag timed until
// the divider is drawn at the place of the width the app sent.
//
// Each run is a fresh session and its figure the p95 of its inputs; the figure
// reported is the fastest of five runs after a warm-up, printed with its
// target and limit, and one over its limit fails the run.
#include <algorithm>
// jscpd:ignore-start (each timed program of the joined app names what it uses
// and the shared helpers' names)
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../libraries/org.solibre.toolkit/tests/app_rig.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../render/reference.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "protocol/worker.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/switch.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
#include "speed_support.h"

// The sizes and the targets are the spec's Q1 and Q2.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace speed = solibre::display::testing::speed;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::testing::Image;
using solibre::toolkit::Column;
using solibre::toolkit::Label;
using solibre::toolkit::SidebarEntry;
using solibre::toolkit::SidebarList;
using solibre::toolkit::SidebarRow;
using solibre::toolkit::SplitView;
using solibre::toolkit::Switch;
using solibre::toolkit::Window;
using solibre::toolkit::Wrap;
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
constexpr SizeD kSwitchWindowSize{.width = 700, .height = 500};
constexpr SizeD kSplitWindowSize{.width = 900, .height = 640};
constexpr std::size_t kInputs = 200;
// Longer than the worker paces its frames by, in microseconds, so that an
// input's own frame waits for nothing.
constexpr std::int64_t kPause = 20000;

// More of the worker's frames than any fade or move lasts.
constexpr int kRestFrames = 16;

// The sidebar's rows and the page's labels.
constexpr int kRows = 20;

// The sidebar pane's width at first, the widths it is dragged between and how
// far each drag goes.
constexpr int kPaneWidth = 200;
constexpr int kLeastPaneWidth = 180;
constexpr int kMostPaneWidth = 300;
constexpr int kDragStep = 4;

// The height the pointer drags the divider at.
constexpr double kDragY = 320;

// The targets, from Q1 and Q2.
constexpr double kSwitchClickTargetMs = 16.7;
constexpr double kDividerDragTargetMs = 16.7;

// What one input took, in milliseconds: the fake clock's wait for the frame,
// and the real time.
struct Taken {
  double wait_ms = 0;
  double real_ms = 0;
};

// An app over a worker, and the timing of its inputs, one a turn of the loop.
class TimedSession : public JoinedRig {
 public:
  TimedSession() : JoinedRig(AppStage("", kScale)) {
    // While an input is timed, a paced frame that draws nothing doesn't end
    // the wait for the one that does.
    Loop().WhenIdle([this] {
      const bool did = Worker().Settle();
      return did || (timing_ && ++waited_ < kRestFrames);
    });
    Worker().KeepFrames([this](const Image &frame) { Drawn(frame); });
  }

 protected:
  // The app's window, of `size` and empty.
  Window &Open(SizeD size) {
    auto window = joined.application.CreateWindow(
        "Controls speed", {.width = static_cast<int>(size.width),
                           .height = static_cast<int>(size.height)});
    Check(window.has_value());
    return window->get();
  }

  // Gives the worker a pointer event, as its core does.
  void Send(const worker_if::Pointer &pointer) {
    Check(Worker().Core().OnCore(pointer).has_value());
  }

  // Runs the worker's frames until every fade and move has ended.
  void Rest() {
    for (int frame = 0; frame < kRestFrames; ++frame) {
      Worker().Settle();
    }
  }

  // Lets the looks settle, and the worker's pacing pass.
  void Pause() {
    Rest();
    Worker().Output().Advance(kPause);
  }

  // Starts the clock, which the first frame drawn that `changed` holds of
  // stops.
  void Start(std::function<bool(const Image &)> changed) {
    changed_ = std::move(changed);
    timing_ = true;
    waited_ = 0;
    started_ = Worker().Output().Now();
    began_ = Clock::now();
  }

  // Runs `begin`, which times one input, `kInputs` times, and `check` after
  // each; gives what each input took.
  std::vector<Taken> TimeEach(const std::function<void()> &begin,
                              const std::function<void()> &check) {
    for (std::size_t i = 0; i < kInputs; ++i) {
      Loop().Then([this, i, &begin, &check] {
        if (i > 0) {
          Finish(i, check);
        }
        begin();
      });
    }
    Loop().Then([this, &check] { Finish(kInputs, check); });
    Check(Run() == 1);
    Check(Loop().Rejected().empty());
    Check(taken_.size() == kInputs);
    return taken_;
  }

 private:
  // A frame the worker drew: the input's is the first that looks changed.
  void Drawn(const Image &frame) {
    const Clock::time_point now = Clock::now();
    if (!timing_ || !changed_(frame)) {
      return;
    }
    timing_ = false;
    taken_.push_back(
        {.wait_ms =
             static_cast<double>(Worker().Output().Now() - started_) / 1000,
         .real_ms = Milliseconds(now - began_)});
  }

  // The step after `inputs` of them: the last was timed, and passes `check`.
  void Finish(std::size_t inputs, const std::function<void()> &check) {
    Check(taken_.size() == inputs);
    check();
  }

  std::function<bool(const Image &)> changed_;
  bool timing_ = false;
  int waited_ = 0;
  std::int64_t started_ = 0;
  Clock::time_point began_;
  std::vector<Taken> taken_;
};

// An app of one window with one switch, and the clicks on it.
class SwitchSession : public TimedSession {
 public:
  SwitchSession() {
    // jscpd:ignore-start (each session fills a window of its own)
    auto content =
        Open(kSwitchWindowSize).SetContent(std::make_unique<Column>());
    Check(content.has_value());
    // jscpd:ignore-end
    auto added = content->get().Add(std::make_unique<Switch>("Wi-Fi"));
    Check(added.has_value());
    switch_ = &added->get();
  }

  // Clicks the switch `kInputs` times; gives what each click took.
  std::vector<Taken> Click() {
    return TimeEach([this] { Begin(); },
                    [this] {
                      // The app's state is the other one, and the frame's knob
                      // rests there.
                      Check(switch_->IsOn() != was_on_);
                      Rest();
                      Check(Edge(Worker().Frame(kWindow), !was_on_) == knob_);
                    });
  }

 private:
  // The pixel of the knob's outer edge on the side it rests at while the
  // switch is `on`, which it leaves as it moves off.
  [[nodiscard]] std::uint32_t Edge(const Image &frame, bool on) const {
    return frame.At(static_cast<int>((box_.x + (on ? 37 : 3)) * kScale),
                    static_cast<int>((box_.y + (box_.height / 2)) * kScale));
  }

  // Sends the worker's `kind` of the left button on the switch's track.
  void Point(worker_if::PointerKind kind) {
    worker_if::Pointer pointer = At(kind, box_, kWindow);
    if (kind == worker_if::PointerKind::kMotion) {
      pointer.button = worker_if::Button::kNone;
    }
    Send(pointer);
  }

  // Brings the pointer onto the switch and presses it, lets its looks settle,
  // and releases it, which the clock starts at.
  void Begin() {
    box_ = BoxOf(Worker().Laid(Loop().Mirror().Committed(kWindow)->tree,
                               kSwitchWindowSize),
                 CoreAccess::StateOf(*switch_).Children().at(1)->Id());
    Point(worker_if::PointerKind::kMotion);
    Point(worker_if::PointerKind::kPress);
    Pause();
    was_on_ = switch_->IsOn();
    knob_ = Edge(Worker().Frame(kWindow), was_on_);
    Start([this](const Image &frame) { return Edge(frame, was_on_) != knob_; });
    Point(worker_if::PointerKind::kRelease);
  }

  Switch *switch_ = nullptr;
  RectF box_;
  bool was_on_ = false;
  std::uint32_t knob_ = 0;
};

// An app of one window with a split view, its sidebar a list of `kRows` rows
// and its page as many wrapped labels, and the drags of its divider under one
// press.
class DividerSession : public TimedSession {
 public:
  DividerSession() {
    auto split =
        Open(kSplitWindowSize).SetContent(std::make_unique<SplitView>());
    Check(split.has_value());
    split_ = &split->get();
    AddSidebar();
    AddPage();
  }

  // Drags the divider `kInputs` times; gives what each drag took.
  std::vector<Taken> Drag() {
    return TimeEach([this] { Begin(); },
                    [this] {
                      // The app's width is the dragged one, and the divider
                      // rests there.
                      Check(split_->SidebarWidth() == width_);
                      Rest();
                      Check(LineAt(Worker().Frame(kWindow), width_) == line_);
                    });
  }

 private:
  void AddSidebar() {
    auto list = split_->SetSidebar(
        std::make_unique<SidebarList<int>>(joined.application));
    Check(list.has_value());
    std::vector<SidebarEntry<int>> rows;
    rows.reserve(kRows);
    for (int row = 0; row < kRows; ++row) {
      rows.emplace_back(SidebarRow<int>{.title = std::format("Row {}", row),
                                        .icon = std::nullopt,
                                        .value = row,
                                        .keywords = {},
                                        .children = {}});
    }
    Check(list->get().SetRows(std::move(rows)).has_value());
  }

  void AddPage() {
    auto page = split_->SetContent(std::make_unique<Column>());
    Check(page.has_value());
    for (int row = 0; row < kRows; ++row) {
      auto label = page->get().Add(std::make_unique<Label>(std::format(
          "Setting {} of this page, whose words run on long enough that its "
          "label wraps them onto a second line in a pane as wide as this one "
          "is",
          row)));
      Check(label.has_value());
      Check(label->get().SetWrap(Wrap::kWords).has_value());
    }
  }

  // The pixel of the divider's line while the pane is `width` wide.
  [[nodiscard]] static std::uint32_t LineAt(const Image &frame, int width) {
    return frame.At(static_cast<int>(width * kScale),
                    static_cast<int>(kDragY * kScale));
  }

  // Sends the worker's `kind` of `button` 1 unit right of the divider's line
  // while the pane is `width` wide.
  void Point(worker_if::PointerKind kind, int width,
             worker_if::Button button = worker_if::Button::kLeft) {
    worker_if::Pointer pointer =
        At(kind, {.x = static_cast<double>(width + 1), .y = kDragY}, kWindow);
    pointer.button = button;
    Send(pointer);
  }

  // Presses the divider before the first drag, lets its looks settle, and
  // drags it on to the next width, which the clock starts at.
  void Begin() {
    if (!pressed_) {
      Point(worker_if::PointerKind::kMotion, width_, worker_if::Button::kNone);
      Point(worker_if::PointerKind::kPress, width_);
      pressed_ = true;
    }
    Pause();
    if (width_ + step_ > kMostPaneWidth || width_ + step_ < kLeastPaneWidth) {
      step_ = -step_;
    }
    line_ = LineAt(Worker().Frame(kWindow), width_);
    width_ += step_;
    Check(LineAt(Worker().Frame(kWindow), width_) != line_);
    Start(
        [this](const Image &frame) { return LineAt(frame, width_) == line_; });
    Point(worker_if::PointerKind::kMotion, width_);
  }

  SplitView *split_ = nullptr;
  bool pressed_ = false;
  int width_ = kPaneWidth;
  int step_ = kDragStep;
  std::uint32_t line_ = 0;
};

// The 95th percentile of one part of the inputs' times, or of the parts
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

// Prints the figure `name` of the runs `run` makes, and the two parts of the
// fastest run's; true when it is over its limit.
bool Over(std::string_view name, double target,
          const std::function<std::vector<Taken>()> &run) {
  // The warm-up's times, then each run's.
  std::vector<std::vector<Taken>> runs;
  const auto figure = [](const std::vector<Taken> &taken) {
    return P95Of(taken,
                 [](const Taken &one) { return one.wait_ms + one.real_ms; });
  };
  const speed::RepeatedTiming timing = speed::Repeat([&runs, &figure, &run] {
    runs.push_back(run());
    return figure(runs.back());
  });
  speed::ReportRuns("controls-speed", name, timing);
  const auto fastest =
      std::ranges::min_element(runs.begin() + 1, runs.end(), {}, figure);
  std::puts(
      std::format("controls-speed: {}: of the fastest run, the fake clock's "
                  "wait p95 {:.2f} ms, the real time p95 {:.2f} ms",
                  name,
                  P95Of(*fastest, [](const Taken &one) { return one.wait_ms; }),
                  P95Of(*fastest, [](const Taken &one) { return one.real_ms; }))
          .c_str());
  return speed::ReportFigure("controls-speed", name, timing.Value(), target);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  bool failed = Over("switch click to frame p95", kSwitchClickTargetMs, [] {
    SwitchSession session;
    return session.Click();
  });
  failed |= Over("divider drag to frame p95", kDividerDragTargetMs, [] {
    DividerSession session;
    return session.Drag();
  });
  return failed ? 1 : 0;
}
