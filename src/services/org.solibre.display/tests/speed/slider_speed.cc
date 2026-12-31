// The audit's measurement of a slider drag (canvas-slider Q1): an app's window
// with one slider over the `app` interface held in memory, the worker's core
// answering it in one process, every frame rasterized. A press takes the knob,
// and each of 200 drags is timed from its arrival at the worker to the next
// time the worker has nothing more to say, the toolkit's handling of it
// included. After each, untimed, the app's value and the frame's knob are
// checked to be where the drag put them.
//
// Each run is a fresh session and its figure the p95 of its drags; the figure
// reported is the fastest of five runs after a warm-up, printed with its
// target and limit, and one over its limit fails the run.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../libraries/org.solibre.toolkit/tests/app_rig.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "core/slider_model.h"
#include "drawing/geometry.h"
#include "protocol/worker.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"
#include "speed_support.h"

// The sizes and the target are the spec's Q1.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace speed = solibre::display::testing::speed;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::toolkit::Align;
using solibre::toolkit::Column;
using solibre::toolkit::Slider;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::detail::SliderModel;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using speed::Check;
using speed::Clock;
using speed::Milliseconds;

constexpr std::uint32_t kWindow = 1;
constexpr double kScale = 2;
constexpr SizeD kWindowSize{.width = 700, .height = 500};
constexpr std::size_t kDrags = 200;

// Half the knob's width, which its center stays from each end of the track.
constexpr double kKnobRadius = SliderModel::kKnobLength / 2;
// The units each drag moves the knob on by, round the track: a step longer
// than the knob either way.
constexpr std::size_t kStride = 97;

// The target, from Q1.
constexpr double kSliderDragTargetMs = 16.7;

// An app of one window with a horizontal slider of 0 to 100 as wide as it,
// over a worker, and the script of the drags of its knob.
class Session : public JoinedRig {
 public:
  Session() : JoinedRig(AppStage("", kScale)) {
    KeepFrames(*this);
    auto window = joined.application.CreateWindow(
        "Slider speed", {.width = static_cast<int>(kWindowSize.width),
                         .height = static_cast<int>(kWindowSize.height)});
    Check(window.has_value());
    auto content = window->get().SetContent(std::make_unique<Column>());
    Check(content.has_value());
    Check(content->get().SetAlign(Align::kStretch).has_value());
    auto made = Slider::Make(0, 100, 0);
    Check(made.has_value());
    auto added = content->get().Add(std::move(*made));
    Check(added.has_value());
    slider_ = &added->get();
  }

  // Presses the knob at the minimum and drags it `kDrags` times; gives what
  // each drag took.
  std::vector<double> Drag() {
    Loop().Then([this] { Press(); });
    for (std::size_t i = 0; i < kDrags; ++i) {
      Loop().Then([this, i] {
        Finish(i);
        MoveTo(Place(i + 1));
      });
    }
    Loop().Then([this] { Finish(kDrags); });
    Check(Run() == 1);
    Check(Loop().Rejected().empty());
    Check(frame_ms_.size() == kDrags);
    return frame_ms_;
  }

 private:
  // Where the knob's center is after `drags`, in units from the slider's left.
  [[nodiscard]] double Place(std::size_t drags) const {
    const auto travel =
        static_cast<std::size_t>(box_.width - (2 * kKnobRadius));
    return kKnobRadius + static_cast<double>((drags * kStride) % travel);
  }

  // The frame's color on the track's line at `place`: the knob's where its
  // center is there, and the track's where the knob is elsewhere.
  [[nodiscard]] std::uint32_t ColorAt(double place) {
    return Worker().Frame(kWindow).At(
        static_cast<int>((box_.x + place) * kScale),
        static_cast<int>((box_.y + (box_.height / 2)) * kScale));
  }

  // Sends the worker's `kind` of the pointer at `place` along the slider.
  void Send(worker_if::PointerKind kind, worker_if::Button button,
            double place) {
    worker_if::Pointer pointer = At(kind,
                                    {.x = box_.x + place,
                                     .y = box_.y + (box_.height / 2),
                                     .width = 0,
                                     .height = 0},
                                    kWindow);
    pointer.button = button;
    Check(Worker().Core().OnCore(pointer).has_value());
  }

  // Takes the knob where it is, so the drags carry it by its center.
  void Press() {
    box_ = BoxOf(
        Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kWindowSize),
        CoreAccess::StateOf(*slider_).Id());
    Check(box_.width > 2 * kKnobRadius);
    Send(worker_if::PointerKind::kPress, worker_if::Button::kLeft, Place(0));
  }

  void MoveTo(double place) {
    began_ = Clock::now();
    Send(worker_if::PointerKind::kMotion, worker_if::Button::kNone, place);
  }

  // The step after `drags` of them: the last is timed, and the app's value and
  // the frame's knob are where it went.
  void Finish(std::size_t drags) {
    if (drags == 0) {
      // The pressed knob's color, which each later frame is to show.
      knob_ = ColorAt(Place(0));
      return;
    }
    frame_ms_.push_back(Milliseconds(Clock::now() - began_));
    const double value =
        (Place(drags) - kKnobRadius) / (box_.width - (2 * kKnobRadius)) * 100;
    Check(std::abs(slider_->Value() - value) < 0.5);
    Check(ColorAt(Place(drags)) == knob_);
    Check(ColorAt(Place(drags - 1)) != knob_);
  }

  Slider *slider_ = nullptr;
  RectF box_;
  std::uint32_t knob_ = 0;
  Clock::time_point began_;
  std::vector<double> frame_ms_;
};

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  const speed::RepeatedTiming timing = speed::Repeat([] {
    Session session;
    return speed::P95(session.Drag());
  });
  constexpr std::string_view kFigure = "drag to frame p95";
  speed::ReportRuns("slider-speed", kFigure, timing);
  return speed::ReportFigure("slider-speed", kFigure, timing.Value(),
                             kSliderDragTargetMs)
             ? 1
             : 0;
}
