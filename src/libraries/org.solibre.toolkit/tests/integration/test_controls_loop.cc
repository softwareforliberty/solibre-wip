// Covers: controls-state-in-app-part-1 R1, R2, R3, R5, R8, R9, R10, R11, R12,
// R13, R14, R15, R16, R17
//
// A switch, a checkbox, a radio group and a split view's divider over the
// loopback: the worker tells the app of a click, a key or a drag and draws
// each control as the app last sent it. A
// step of the test runs before the app hears anything, which is how the app's
// turn is held back. jscpd:ignore-start (each loopback test includes the same
// rigs and headers)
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
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/switch.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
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
using solibre::toolkit::AlignSelf;
using solibre::toolkit::Checkbox;
using solibre::toolkit::CheckState;
using solibre::toolkit::Column;
using solibre::toolkit::RadioGroup;
using solibre::toolkit::SplitView;
using solibre::toolkit::Switch;
using solibre::toolkit::TextField;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::ReleaseKey;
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

  // The worker's `kind` of the left button at (x, y).
  void SendAt(worker_if::PointerKind kind, double x, double y) {
    Send(kind, {.x = x, .y = y, .width = 0, .height = 0});
  }

  // Whether a divider's line shows at (x, y).
  [[nodiscard]] bool LineShows(double x, double y) {
    return ColorAt(x, y) == ThemeColor(ColourRole::kSeparator);
  }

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

  // Whether a focus ring goes round `box`, looked at 1 unit above its middle.
  [[nodiscard]] bool RingAbove(const RectF &box) {
    return ColorAt(box.x + (box.width / 2), box.y - 1) ==
           ThemeColor(ColourRole::kFocusRing);
  }

  // Whether a focus ring goes round the mark box of a radio option in `box`.
  [[nodiscard]] bool RingShows(const RectF &box) {
    return RingAbove({.x = box.x,
                      .y = box.y + ((box.height - 16) / 2),
                      .width = 16,
                      .height = 16});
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

constexpr std::uint32_t kTabKey = 0xff09;
constexpr std::uint32_t kDownKey = 0xff54;
constexpr std::uint32_t kSpaceKey = 0x20;

// A key of the window, down and up.
void Type(Rig &rig, std::uint32_t keysym) {
  PressKey(rig, kWindow, keysym);
  ReleaseKey(rig, kWindow, keysym);
}

// The window takes the keyboard focus, and Tab goes to a control.
void TabIn(Rig &rig) {
  FocusWindow(rig, kWindow);
  Type(rig, kTabKey);
}

// A radio group of four in the rig's column, whose handler's calls go to
// `heard`.
RadioGroup &HeardGroup(Rig &rig, std::vector<std::size_t> &heard) {
  RadioGroup &group = rig.Add(FourOptions());
  group.OnSelected([&heard](std::size_t index) { heard.push_back(index); });
  return group;
}

// Tab goes to a control, and then the keys are typed while the app takes
// nothing.
void TypeAtAStoppedApp(Rig &rig, std::uint32_t first, std::uint32_t second) {
  rig.Loop().Then([&rig] { TabIn(rig); });
  rig.Loop().Then([&rig, first, second] {
    rig.Worker().Output().SetAppRoom(0);
    Type(rig, first);
    Type(rig, second);
  });
}

// Covers: controls-state-in-app-part-1 R2, R3, R11, R12
void TestAnArrowReachesTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  std::vector<std::size_t> heard;
  RadioGroup &group = HeardGroup(rig, heard);

  rig.Loop().Then([&] { TabIn(rig); });
  rig.Loop().Then([&] {
    const RectF first = rig.BoxOfNode(OptionOf(group, 0));
    const RectF second = rig.BoxOfNode(OptionOf(group, 1));
    Type(rig, kDownKey);
    Expect(rig.DotShows(first, ColourRole::kChoiceFillOn) &&
           rig.RingShows(first));
    Expect(rig.DotShows(second, ColourRole::kChoiceFill) &&
           !rig.RingShows(second));
    Expect(heard.empty());
  });
  rig.Loop().Then([&] {
    const RectF first = rig.BoxOfNode(OptionOf(group, 0));
    const RectF second = rig.BoxOfNode(OptionOf(group, 1));
    Expect(heard == std::vector<std::size_t>{1});
    Expect(rig.DotShows(first, ColourRole::kChoiceFill) &&
           !rig.RingShows(first));
    Expect(rig.DotShows(second, ColourRole::kChoiceFillOn) &&
           rig.RingShows(second));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R12
void TestAClickMovesTheRingToo() {
  Rig rig;
  RadioGroup &group = rig.Add(FourOptions());

  rig.Loop().Then([&] { TabIn(rig); });
  rig.Loop().Then([&] {
    rig.Click(rig.BoxOfNode(OptionOf(group, 2)));
    rig.Leave();
    Expect(rig.RingShows(rig.BoxOfNode(OptionOf(group, 0))));
  });
  rig.Loop().Then([&] {
    Expect(!rig.RingShows(rig.BoxOfNode(OptionOf(group, 0))));
    Expect(rig.RingShows(rig.BoxOfNode(OptionOf(group, 2))));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R3, R11, R13
void TestKeysTypedAtAStoppedAppActOnceItAnswers() {
  // Down twice ends at C; Down then Space, which selects nothing, at B.
  const std::vector<std::pair<std::uint32_t, std::size_t>> cases{
      {kDownKey, 2}, {kSpaceKey, 1}};
  for (const auto &[second, end] : cases) {
    Rig rig;
    std::vector<std::size_t> heard;
    RadioGroup &group = HeardGroup(rig, heard);

    TypeAtAStoppedApp(rig, kDownKey, second);
    rig.Loop().Then([&] {
      Expect(heard.empty());
      rig.HearAgain();
    });
    rig.Loop().Then([&] {
      Expect(heard == std::vector<std::size_t>{end} && group.Selected() == end);
      Expect(rig.RingShows(rig.BoxOfNode(OptionOf(group, end))));
    });

    rig.RunWithNothingRejected();
  }
}

// Covers: controls-state-in-app-part-1 R12
void TestATabMadeMeanwhileKeepsTheFocus() {
  Rig rig;
  RadioGroup &group = rig.Add(FourOptions());
  const Switch &next = rig.Add(std::make_unique<Switch>("Next"));

  TypeAtAStoppedApp(rig, kDownKey, kTabKey);
  rig.Loop().Then([&] { rig.HearAgain(); });
  rig.Loop().Then([&] {
    Expect(group.Selected() == 1);
    Expect(!rig.RingShows(rig.BoxOfNode(OptionOf(group, 1))));
    Expect(rig.RingAbove(rig.BoxOfNode(TrackOf(next))));
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R12
void TestAFocusAskedForByTheHandlerDecidesWhereItEnds() {
  for (const bool by_key : {false, true}) {
    Rig rig;
    TextField &field = rig.Add(std::make_unique<TextField>());
    RadioGroup &group = rig.Add(FourOptions());

    group.OnSelected([&field](std::size_t) { field.Focus(); });

    // The field takes the first focus, and Tab goes on to the group.
    rig.Loop().Then([&] { TabIn(rig); });
    rig.Loop().Then([&] {
      Expect(!field.HasFocus());
      if (by_key) {
        Type(rig, kDownKey);
        Type(rig, kDownKey);
      } else {
        rig.Click(rig.BoxOfNode(OptionOf(group, 2)));
        rig.Leave();
      }
    });
    rig.Loop().Then([&] {
      Expect(group.Selected() == 2 && field.HasFocus());
      Expect(!rig.RingShows(rig.BoxOfNode(OptionOf(group, 2))));
    });

    rig.RunWithNothingRejected();
  }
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
  std::vector<std::size_t> heard;
  RadioGroup &group = HeardGroup(rig, heard);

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

// Replaces the rig's worker with `second`, whose frames are kept.
void ReplaceWorker(const Rig &rig, solibre::toolkit::testing::Stage &second) {
  second.KeepFrames();
  rig.Loop().Replace(second);
  rig.Loop().WhenIdle([&second] { return second.Settle(); });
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
    ReplaceWorker(rig, second);
  });
  rig.Loop().Then([&] {
    while (second.Settle()) {
    }
    Expect(second.Frame(kWindow).pixels == before);
    Expect(heard == std::vector<bool>{true} && flipper.IsOn());
  });

  rig.RunWithNothingRejected();
}

// A split view in the rig's column that takes the room left, its pane 200 of
// 160 to 320 units, whose drags' widths go to `heard`.
SplitView &HeardSplit(Rig &rig, std::vector<int> &heard) {
  SplitView &split = rig.Add(std::make_unique<SplitView>());
  Expect(split.SetGrow(1).has_value());
  Expect(split.SetAlignSelf(AlignSelf::kStretch).has_value());
  split.OnSidebarWidth([&heard](int width) { heard.push_back(width); });
  return split;
}

// A press on the divider of a pane 200 wide, at `y`, 1 unit right of its
// line.
void PressTheDivider(Rig &rig, double y = 300) {
  rig.SendAt(worker_if::PointerKind::kMotion, 201, y);
  rig.SendAt(worker_if::PointerKind::kPress, 201, y);
}

// A press on that divider, and a drag of it 50 units to the right.
void DragTheDivider(Rig &rig) {
  PressTheDivider(rig);
  rig.SendAt(worker_if::PointerKind::kMotion, 251, 300);
}

// Covers: controls-state-in-app-part-1 R1, R2, R3, R16
void TestADividersDragReachesTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  std::vector<int> heard;
  const SplitView &split = HeardSplit(rig, heard);

  rig.Loop().Then([&] {
    DragTheDivider(rig);
    Expect(rig.LineShows(200, 300) && !rig.LineShows(250, 300));
    Expect(heard.empty() && split.SidebarWidth() == 200);
  });
  rig.Loop().Then([&] {
    Expect(heard == std::vector<int>{250} && split.SidebarWidth() == 250);
    Expect(rig.LineShows(250, 300) && !rig.LineShows(200, 300));
    rig.SendAt(worker_if::PointerKind::kRelease, 251, 300);
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R3, R14, R16, R17
void TestTheSameDragsEndAtTheSameWidthOnAPromptAndAStoppedApp() {
  for (const bool stopped : {false, true}) {
    Rig rig;
    std::vector<int> heard;
    const SplitView &split = HeardSplit(rig, heard);

    rig.Loop().Then([&] {
      if (stopped) {
        rig.Worker().Output().SetAppRoom(0);
      }
      PressTheDivider(rig);
    });
    for (const double x : {251.0, 500.0, 211.0}) {
      rig.Loop().Then(
          [&rig, x] { rig.SendAt(worker_if::PointerKind::kMotion, x, 300); });
    }
    rig.Loop().Then(
        [&] { rig.SendAt(worker_if::PointerKind::kRelease, 211, 300); });
    rig.Loop().Then([&] {
      if (stopped) {
        Expect(heard.empty());
        rig.HearAgain();
      }
    });
    rig.Loop().Then([&] {
      // A stopped app is kept the press, the newest drag and the release.
      Expect(rig.Worker().Output().Count("app box-pointer ") ==
             (stopped ? 3 : 5));
      Expect(heard == (stopped ? std::vector<int>{210}
                               : std::vector<int>{250, 320, 210}));
      Expect(split.SidebarWidth() == 210 && rig.LineShows(210, 300));
    });

    rig.RunWithNothingRejected();
  }
}

// Covers: controls-state-in-app-part-1 R17
void TestADroppedPressOnADividerStartsNothing() {
  Rig rig;
  std::vector<bool> flips;
  std::vector<int> heard;
  const Switch &flipper = HeardSwitch(rig, flips);
  const SplitView &split = HeardSplit(rig, heard);

  rig.Loop().Then([&] {
    rig.Worker().Output().SetAppRoom(0);
    const RectF track = rig.BoxOfNode(TrackOf(flipper));
    // As many as are kept, so that no press is kept after them.
    for (int click = 0; click < 1024; ++click) {
      rig.Click(track);
    }
    DragTheDivider(rig);
    rig.SendAt(worker_if::PointerKind::kRelease, 251, 300);
  });
  rig.Loop().Then([&] { rig.HearAgain(); });
  rig.Loop().Then([&] {
    Expect(rig.Worker().Output().Count("app box-pointer ") == 0);
    Expect(heard.empty() && split.SidebarWidth() == 200);
  });

  rig.RunWithNothingRejected();
}

// Covers: controls-state-in-app-part-1 R5, R15
void TestAReplacedWorkerEndsADividersDrag() {
  // Outlives the rig, whose loop it serves from the replacement on.
  solibre::toolkit::testing::Stage second(Screen());
  Rig rig;
  std::vector<int> heard;
  const SplitView &split = HeardSplit(rig, heard);

  rig.Loop().Then([&] { DragTheDivider(rig); });
  rig.Loop().Then([&] { ReplaceWorker(rig, second); });
  rig.Loop().Then([&] {
    for (const auto kind :
         {worker_if::PointerKind::kMotion, worker_if::PointerKind::kRelease}) {
      Expect(second.Core()
                 .OnCore(At(kind, {.x = 301, .y = 300}, kWindow))
                 .has_value());
    }
  });
  rig.Loop().Then([&] {
    while (second.Settle()) {
    }
    Expect(heard == std::vector<int>{250} && split.SidebarWidth() == 250);
    Expect((second.Frame(kWindow).At(250, 300) & 0xffffffU) ==
           rig.ThemeColor(ColourRole::kSeparator));
  });

  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

int main() {
  TestAnArrowReachesTheAppAndTheFrameWaitsForIt();
  TestAClickMovesTheRingToo();
  TestKeysTypedAtAStoppedAppActOnceItAnswers();
  TestATabMadeMeanwhileKeepsTheFocus();
  TestAFocusAskedForByTheHandlerDecidesWhereItEnds();
  TestASwitchClickReachesTheAppAndTheFrameWaitsForIt();
  TestACheckboxClickReachesTheAppAndTheFrameWaitsForIt();
  TestARadioClickReachesTheAppAndTheFrameWaitsForIt();
  TestABusyAppHearsEveryClickOnceItAnswers();
  TestClicksPastTheKeptInputsAreAsIfNeverMade();
  TestAReplacedWorkerDrawsTheAppsState();
  TestADividersDragReachesTheAppAndTheFrameWaitsForIt();
  TestTheSameDragsEndAtTheSameWidthOnAPromptAndAStoppedApp();
  TestADroppedPressOnADividerStartsNothing();
  TestAReplacedWorkerEndsADividersDrag();
  return check_status();
}
