// Covers: controls-state-in-app-part-1 R1, R2, R3, R5, R8, R9, R10
//
// A switch, a checkbox and a radio group over the loopback: the worker tells
// the app of a click and draws each control as the app last sent it. A step of
// the test runs before the app hears anything, which is how the app's turn is
// held back.
// jscpd:ignore-start (each loopback test includes the same rigs and headers)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/worker.h"
#include "solibre/toolkit/checkbox.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/radio_group.h"
#include "solibre/toolkit/switch.h"
#include "solibre/toolkit/widget.h"
// jscpd:ignore-end

// The numbers are sizes and places, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::ColourRole;
using solibre::display::RectF;
using solibre::display::Resolve;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::display::testing::Rgb;
using solibre::testing::Expect;
using solibre::toolkit::Checkbox;
using solibre::toolkit::CheckState;
using solibre::toolkit::Column;
using solibre::toolkit::RadioGroup;
using solibre::toolkit::Switch;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 400, .height = 400};

StageOptions Screen() {
  return {.scale = 1,
          .desktop = false,
          .bundle = "",
          .screen_width = 1280,
          .screen_height = 720};
}

// A column in a window of the worker's.
struct Rig : JoinedRig {
  Rig() : JoinedRig(Screen()) {
    KeepFrames(*this);
    // jscpd:ignore-start (each case's rig joins a window of its own to a
    // worker's screen)
    auto window = joined.application.CreateWindow(
        "Controls", {.width = static_cast<int>(kWindowSize.width),
                     .height = static_cast<int>(kWindowSize.height)});
    Expect(window.has_value());
    // jscpd:ignore-end
    auto content = window->get().SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    root = &content->get();
  }

  template <typename Control>
  Control &Add(std::unique_ptr<Control> control) {
    auto added = root->Add(std::move(control));
    Expect(added.has_value());
    return added->get();
  }

  // The box of `node` in the worker's layout of what the app last sent.
  [[nodiscard]] RectF BoxOfNode(std::uint32_t node) {
    return BoxOf(
        Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kWindowSize),
        node);
  }

  // jscpd:ignore-start (each loopback test sends its own pointer messages)
  // The worker's `kind` of the left button at the middle of `box`.
  void Send(worker_if::PointerKind kind, const RectF &box) {
    worker_if::Pointer pointer = At(kind, box, kWindow);
    if (kind == worker_if::PointerKind::kMotion) {
      pointer.button = worker_if::Button::kNone;
    }
    Expect(Worker().Core().OnCore(pointer).has_value());
  }
  // jscpd:ignore-end

  // The app's connection takes messages again.
  void HearAgain() {
    Worker().Output().SetAppRoom(-1);
    Worker().Core().OnAppWritable();
  }

  // The pointer comes to the middle of `box` and clicks there.
  void Click(const RectF &box) {
    Send(worker_if::PointerKind::kMotion, box);
    Send(worker_if::PointerKind::kPress, box);
    Send(worker_if::PointerKind::kRelease, box);
  }

  // Moves the pointer off every control.
  void Leave() {
    Send(worker_if::PointerKind::kMotion,
         {.x = 380, .y = 380, .width = 2, .height = 2});
  }

  // The frame's color at (x, y), once the worker has drawn all it has to,
  // without its alpha.
  [[nodiscard]] std::uint32_t ColorAt(double x, double y) {
    while (Worker().Settle()) {
    }
    return Worker().Frame(kWindow).At(static_cast<int>(x),
                                      static_cast<int>(y)) &
           0xffffffU;
  }

  [[nodiscard]] std::uint32_t ThemeColor(ColourRole role) {
    const auto color = Resolve(Worker().ThemeOf(), Variant::kLight).At(role);
    return Rgb(color.red, color.green, color.blue);
  }

  // Whether the switch whose track is in `box` is drawn with its knob at the
  // start of a track of `track`'s color, or at its end when `on`.
  [[nodiscard]] bool SwitchShows(const RectF &box, bool on, ColourRole track) {
    const double middle = box.y + (box.height / 2);
    const std::uint32_t knob = ThemeColor(ColourRole::kSwitchKnob);
    return ColorAt(box.x + (on ? 28 : 12), middle) == knob &&
           ColorAt(box.x + (on ? 8 : 32), middle) == ThemeColor(track);
  }

  // Whether the 16 by 16 mark box of a checkbox or radio option in `box` is
  // `role`'s color at (`at`, `at`) of it.
  [[nodiscard]] bool MarkShows(const RectF &box, double at, ColourRole role) {
    const double top = box.y + ((box.height - 16) / 2);
    return ColorAt(box.x + at, top + at) == ThemeColor(role);
  }

  // Inside a checkbox's corner, clear of its check.
  [[nodiscard]] bool BoxShows(const RectF &box, ColourRole role) {
    return MarkShows(box, 3, role);
  }

  // At a radio option's dot.
  [[nodiscard]] bool DotShows(const RectF &box, ColourRole role) {
    return MarkShows(box, 8, role);
  }

  Column *root = nullptr;
};

std::uint32_t NodeOf(const Widget &widget) {
  return CoreAccess::StateOf(widget).Id();
}

// The node of a switch's track, which takes its clicks.
std::uint32_t TrackOf(const Switch &flipper) {
  return CoreAccess::StateOf(flipper).Children().at(1)->Id();
}

std::uint32_t OptionOf(const RadioGroup &group, std::size_t index) {
  return CoreAccess::StateOf(group).Children().at(index)->Id();
}

// A switch in the rig's column, whose handler's calls go to `heard`.
Switch &HeardSwitch(Rig &rig, std::vector<bool> &heard) {
  Switch &flipper = rig.Add(std::make_unique<Switch>("Wi-Fi"));
  flipper.OnFlipped([&heard](bool on) { heard.push_back(on); });
  return flipper;
}

std::unique_ptr<RadioGroup> FourOptions() {
  auto made = RadioGroup::Make({"A", "B", "C", "D"});
  Expect(made.has_value());
  return std::move(*made);
}

// Covers: controls-state-in-app-part-1 R2, R3
void TestASwitchClickReachesTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  std::vector<bool> heard;
  const Switch &flipper = HeardSwitch(rig, heard);

  rig.Loop().Then([&] {
    const RectF track = rig.BoxOfNode(TrackOf(flipper));
    rig.Send(worker_if::PointerKind::kMotion, track);
    rig.Send(worker_if::PointerKind::kPress, track);
    Expect(rig.SwitchShows(track, false, ColourRole::kSwitchTrackPressed));
    rig.Send(worker_if::PointerKind::kRelease, track);
    Expect(rig.SwitchShows(track, false, ColourRole::kSwitchTrackHover));
    Expect(heard.empty());
  });
  rig.Loop().Then([&] {
    Expect(heard == std::vector<bool>{true});
    Expect(rig.SwitchShows(rig.BoxOfNode(TrackOf(flipper)), true,
                           ColourRole::kSwitchTrackOnHover));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R2, R3
void TestACheckboxClickReachesTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  Checkbox &box = rig.Add(std::make_unique<Checkbox>("Apples"));
  Expect(box.SetState(CheckState::kOn).has_value());
  std::vector<CheckState> heard;
  box.OnToggled([&heard](CheckState state) { heard.push_back(state); });

  rig.Loop().Then([&] {
    const RectF at = rig.BoxOfNode(NodeOf(box));
    rig.Send(worker_if::PointerKind::kMotion, at);
    rig.Send(worker_if::PointerKind::kPress, at);
    Expect(rig.BoxShows(at, ColourRole::kChoiceFillOnPressed));
    rig.Send(worker_if::PointerKind::kRelease, at);
    Expect(rig.BoxShows(at, ColourRole::kChoiceFillOnHover));
    Expect(heard.empty());
  });
  rig.Loop().Then([&] {
    Expect(heard == std::vector<CheckState>{CheckState::kOff});
    Expect(rig.BoxShows(rig.BoxOfNode(NodeOf(box)), ColourRole::kChoiceFill));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R2, R3
void TestARadioClickReachesTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  RadioGroup &group = rig.Add(FourOptions());
  std::vector<std::size_t> heard;
  group.OnSelected([&heard](std::size_t index) { heard.push_back(index); });

  rig.Loop().Then([&] {
    const RectF first = rig.BoxOfNode(OptionOf(group, 0));
    const RectF second = rig.BoxOfNode(OptionOf(group, 1));
    // Only the selected option shows hover and pressed.
    rig.Send(worker_if::PointerKind::kMotion, first);
    rig.Send(worker_if::PointerKind::kPress, first);
    Expect(rig.DotShows(first, ColourRole::kChoiceFillOnPressed));
    rig.Send(worker_if::PointerKind::kRelease, first);
    Expect(rig.DotShows(first, ColourRole::kChoiceFillOnHover));
    rig.Click(second);
    Expect(rig.DotShows(first, ColourRole::kChoiceFillOn));
    Expect(rig.DotShows(second, ColourRole::kChoiceFill));
    Expect(group.Selected() == 0 && heard.empty());
  });
  rig.Loop().Then([&] {
    Expect(heard == std::vector<std::size_t>{1});
    Expect(rig.DotShows(rig.BoxOfNode(OptionOf(group, 0)),
                        ColourRole::kChoiceFill));
    Expect(rig.DotShows(rig.BoxOfNode(OptionOf(group, 1)),
                        ColourRole::kChoiceFillOnHover));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R3, R8, R9
void TestABusyAppHearsEveryClickOnceItAnswers() {
  Rig rig;
  Switch &twice = rig.Add(std::make_unique<Switch>("Twice"));
  Switch &thrice = rig.Add(std::make_unique<Switch>("Thrice"));
  RadioGroup &group = rig.Add(FourOptions());
  std::vector<bool> of_twice;
  std::vector<bool> of_thrice;
  std::vector<std::size_t> of_group;
  twice.OnFlipped([&of_twice](bool on) { of_twice.push_back(on); });
  thrice.OnFlipped([&of_thrice](bool on) { of_thrice.push_back(on); });
  group.OnSelected(
      [&of_group](std::size_t index) { of_group.push_back(index); });

  rig.Loop().Then([&] {
    rig.Worker().Output().SetAppRoom(0);
    const RectF two = rig.BoxOfNode(TrackOf(twice));
    const RectF three = rig.BoxOfNode(TrackOf(thrice));
    for (int click = 0; click < 2; ++click) {
      rig.Click(two);
    }
    for (int click = 0; click < 3; ++click) {
      rig.Click(three);
    }
    for (const std::size_t option : {1U, 2U, 3U}) {
      rig.Click(rig.BoxOfNode(OptionOf(group, option)));
    }
    rig.Leave();
    Expect(rig.SwitchShows(two, false, ColourRole::kSwitchTrack));
    Expect(rig.SwitchShows(three, false, ColourRole::kSwitchTrack));
    Expect(rig.DotShows(rig.BoxOfNode(OptionOf(group, 0)),
                        ColourRole::kChoiceFillOn));
  });
  rig.Loop().Then([&] {
    Expect(of_thrice.empty() && of_group.empty());
    rig.HearAgain();
  });
  rig.Loop().Then([&] {
    Expect(of_twice.empty() && !twice.IsOn());
    Expect(of_thrice == std::vector<bool>{true} && thrice.IsOn());
    Expect(of_group == std::vector<std::size_t>{3} && group.Selected() == 3);
    Expect(rig.SwitchShows(rig.BoxOfNode(TrackOf(thrice)), true,
                           ColourRole::kSwitchTrackOn));
    Expect(rig.DotShows(rig.BoxOfNode(OptionOf(group, 3)),
                        ColourRole::kChoiceFillOn));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R8
void TestClicksPastTheKeptInputsAreAsIfNeverMade() {
  Rig rig;
  std::vector<bool> heard;
  const Switch &flipper = HeardSwitch(rig, heard);

  rig.Loop().Then([&] {
    rig.Worker().Output().SetAppRoom(0);
    const RectF track = rig.BoxOfNode(TrackOf(flipper));
    // One more than the 1,024 kept: applied, it would leave the switch on.
    for (int click = 0; click < 1025; ++click) {
      rig.Click(track);
    }
    rig.Leave();
  });
  rig.Loop().Then([&] { rig.HearAgain(); });
  rig.Loop().Then([&] {
    Expect(rig.Worker().Output().Count("app region ") == 1024);
    Expect(heard.empty() && !flipper.IsOn());
    Expect(rig.SwitchShows(rig.BoxOfNode(TrackOf(flipper)), false,
                           ColourRole::kSwitchTrack));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R5
void TestAReplacedWorkerDrawsTheAppsState() {
  // Outlives the rig, whose loop it serves from the replacement on.
  solibre::toolkit::testing::Stage second(Screen());
  Rig rig;
  std::vector<bool> heard;
  const Switch &flipper = HeardSwitch(rig, heard);
  Checkbox &box = rig.Add(std::make_unique<Checkbox>("Apples"));
  RadioGroup &group = rig.Add(FourOptions());
  Expect(box.SetState(CheckState::kMixed).has_value());
  Expect(group.SetSelected(2).has_value());
  std::vector<std::uint32_t> before;

  rig.Loop().Then([&] {
    rig.Click(rig.BoxOfNode(TrackOf(flipper)));
    rig.Leave();
  });
  rig.Loop().Then([&] {
    while (rig.Worker().Settle()) {
    }
    before = rig.Worker().Frame(kWindow).pixels;
    // A click the old worker can't send before it goes.
    rig.Worker().Output().SetAppRoom(0);
    rig.Click(rig.BoxOfNode(TrackOf(flipper)));
    second.KeepFrames();
    rig.Loop().Replace(second);
    rig.Loop().WhenIdle([&second] { return second.Settle(); });
  });
  rig.Loop().Then([&] {
    while (second.Settle()) {
    }
    Expect(second.Frame(kWindow).pixels == before);
    Expect(heard == std::vector<bool>{true} && flipper.IsOn());
  });

  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

int main() {
  TestASwitchClickReachesTheAppAndTheFrameWaitsForIt();
  TestACheckboxClickReachesTheAppAndTheFrameWaitsForIt();
  TestARadioClickReachesTheAppAndTheFrameWaitsForIt();
  TestABusyAppHearsEveryClickOnceItAnswers();
  TestClicksPastTheKeptInputsAreAsIfNeverMade();
  TestAReplacedWorkerDrawsTheAppsState();
  return check_status();
}
