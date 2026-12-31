// Covers: basic-widgets R3, R4, R5, R6, R7, R9, R10
//
// What the worker lays out and draws of a progress bar with a value and its
// percentage.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../loopback_platform.h"
#include "../replaced_worker.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/progress_bar.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are the spec's: a track of 200 units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::Layout;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Length;
using solibre::toolkit::ProgressBar;
using solibre::toolkit::Widget;
using solibre::toolkit::Window;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::GiveTheWorker;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
using solibre::toolkit::testing::SentToANewWorker;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 640, .height = 400};
constexpr int kTrack = 200;
constexpr std::int64_t kSecond = 1000000;

StageOptions Options() {
  return {.scale = 1,
          .desktop = false,
          .bundle = "",
          .screen_width = 1280,
          .screen_height = 720};
}

// The nodes the app added under `parent`, in order.
std::vector<std::uint32_t> ChildrenOf(const Loopback &loop,
                                      std::uint32_t parent) {
  std::vector<std::uint32_t> children;
  for (const auto &message : loop.Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message);
        add && add->parent == parent) {
      children.push_back(add->node);
    }
  }
  return children;
}

// The nodes of a progress bar: its root, its track and the bar in it.
struct Nodes {
  std::uint32_t root;
  std::uint32_t track;
  std::uint32_t bar;
};

// A window of one column, and the worker's layout of it.
class Rig {
 public:
  Rig() : joined_(Options()) {
    // The core gives back each frame's buffer, for as long as a step lets the
    // time run: a running bar never stops.
    joined_.loop->WhenIdle([this] {
      return joined_.stage.Output().Now() < until_ && joined_.stage.Settle();
    });
    constexpr solibre::toolkit::Size kSize{.width = 640, .height = 400};
    Window &window = joined_.application.CreateWindow("Progress", kSize)->get();
    root_ = &window.SetContent(std::make_unique<Column>())->get();
  }

  [[nodiscard]] Column &Root() { return *root_; }
  [[nodiscard]] Joined &Join() { return joined_; }

  // Adds a progress bar 200 wide and 6 high.
  ProgressBar &AddBar() {
    ProgressBar &bar = AddLabeledBar();
    Expect(bar.SetHeight(Length::Units(6)).has_value());
    Expect(bar.SetPercentageShown(false).has_value());
    return bar;
  }

  // Adds a progress bar 200 wide whose percentage is shown.
  ProgressBar &AddLabeledBar() {
    auto added = root_->Add(std::make_unique<ProgressBar>());
    Expect(added.has_value());
    ProgressBar &bar = added->get();
    Expect(bar.SetWidth(Length::Units(kTrack)).has_value());
    Expect(bar.SetPercentageShown(true).has_value());
    return bar;
  }

  [[nodiscard]] Nodes NodesOf(const Widget &progress) const {
    const std::uint32_t root = CoreAccess::StateOf(progress).Id();
    const std::uint32_t track = ChildrenOf(*joined_.loop, root).at(0);
    return {.root = root,
            .track = track,
            .bar = ChildrenOf(*joined_.loop, track).at(0)};
  }

  // The worker's layout of the window as the app last sent it.
  [[nodiscard]] Layout Laid() {
    return joined_.stage.Laid(joined_.loop->Mirror().Committed(kWindow)->tree,
                              kWindowSize);
  }

  // Lets the worker go on for up to `microseconds` after the next step.
  void LetRun(std::int64_t microseconds) {
    until_ = joined_.stage.Output().Now() + microseconds;
  }

  void Finish() {
    Expect(joined_.Run() == 1);
    Expect(joined_.loop->Rejected().empty());
  }

 private:
  Joined joined_;
  Column *root_ = nullptr;
  std::int64_t until_ = 0;
};

// R6: the bar fills from the leading edge by the value.
void TestTheBarFillsTheTrackFromTheLeadingEdgeByItsValue() {
  Rig rig;
  const std::vector<std::pair<double, double>> widths{
      {0, 0}, {0.5, 100}, {1, 200}, {0.001, 0.2}};
  std::vector<const ProgressBar *> bars;
  for (const auto &[value, width] : widths) {
    ProgressBar &progress = rig.AddBar();
    Expect(progress.SetValue(value).has_value());
    bars.push_back(&progress);
  }
  rig.Finish();

  const Layout layout = rig.Laid();
  for (std::size_t i = 0; i < bars.size(); ++i) {
    const Nodes nodes = rig.NodesOf(*bars.at(i));
    const RectF track = BoxOf(layout, nodes.track);
    const RectF bar = BoxOf(layout, nodes.bar);
    Expect(track.width == kTrack);
    Expect(bar.x == track.x);
    Expect(std::abs(bar.width - widths.at(i).second) < 0.01);
  }
}

// R5: without a label the track has the box the bar had before it held one.
void TestAnUnlabeledBarsTrackFillsTheBar() {
  Rig rig;
  const ProgressBar &progress = rig.AddBar();
  rig.Finish();

  const Layout layout = rig.Laid();
  const Nodes nodes = rig.NodesOf(progress);
  const RectF root = BoxOf(layout, nodes.root);
  Expect(root.width == kTrack && root.height == 6);
  Expect(BoxOf(layout, nodes.track) == root);
}

// R7: a value ends the running bar, and the window then draws no frame.
void TestAWindowWhoseBarTookAValueDrawsNoFrame() {
  Rig rig;
  ProgressBar &progress = rig.AddBar();
  std::size_t frames = 0;
  const auto count = [&rig] {
    return rig.Join().stage.Output().Count("core frame ");
  };
  const auto pass_a_second = [&rig] {
    rig.Join().stage.Output().Advance(kSecond);
    rig.Join().stage.Core().OnTime();
  };
  Loopback &loop = *rig.Join().loop;
  rig.LetRun(kSecond);
  loop.Then([&] {
    frames = count();
    pass_a_second();
    // The running bar is drawn again as time passes.
    Expect(count() > frames);
    rig.Join().application.Post(
        [&progress] { Expect(progress.SetValue(0.5).has_value()); });
    rig.LetRun(kSecond);
  });
  loop.Then([&] {
    frames = count();
    pass_a_second();
  });
  loop.Then([&] { Expect(count() == frames); });
  rig.Finish();
}

// The window of a bar at a quarter, disabled through its column or not.
solibre::display::testing::Image Drawn(Variant variant, bool enabled) {
  Rig rig;
  ProgressBar &progress = rig.AddBar();
  Expect(progress.SetValue(0.25).has_value());
  Expect(rig.Root().SetEnabled(enabled).has_value());
  rig.Finish();
  return rig.Join().stage.Drawn(
      rig.Join().loop->Mirror().Committed(kWindow)->tree, kWindowSize, variant);
}

// R4: a disabled bar draws its track and bar as an enabled one does.
void TestADisabledBarDrawsUnchanged() {
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    Expect(Drawn(variant, false).pixels == Drawn(variant, true).pixels);
  }
}

// The boxes of a labeled bar: the root, its track, the cell after it and the
// percentage in the cell.
struct Labeled {
  RectF root;
  RectF track;
  RectF cell;
  RectF percentage;
};

Labeled LabeledBoxes(Rig &rig, const Layout &layout, const Widget &progress) {
  const Loopback &loop = *rig.Join().loop;
  const std::uint32_t root = CoreAccess::StateOf(progress).Id();
  const std::vector<std::uint32_t> parts = ChildrenOf(loop, root);
  const std::uint32_t cell = parts.at(1);
  return {.root = BoxOf(layout, root),
          .track = BoxOf(layout, parts.at(0)),
          .cell = BoxOf(layout, cell),
          .percentage = BoxOf(layout, ChildrenOf(loop, cell).at(1))};
}

// R10 and the spec's Looks: a track 6 high, a gap of 8, then the percentage at
// its cell's trailing end, both centered on the label's line.
void TestAShownPercentageSitsAfterTheTrackInTheSpecsPlaces() {
  Rig rig;
  const ProgressBar &progress = rig.AddLabeledBar();
  rig.Finish();

  const Labeled boxes = LabeledBoxes(rig, rig.Laid(), progress);
  Expect(boxes.track.height == 6);
  Expect(boxes.cell.x == boxes.track.x + boxes.track.width + 8);
  Expect(std::abs((boxes.cell.x + boxes.cell.width) -
                  (boxes.root.x + boxes.root.width)) < 0.01);
  Expect(boxes.root.height == boxes.cell.height);
  Expect(std::abs((boxes.track.y + 3) -
                  (boxes.root.y + (boxes.root.height / 2))) < 0.5);
  Expect(boxes.percentage.x + boxes.percentage.width ==
         boxes.cell.x + boxes.cell.width);
}

// R10: the track keeps its length, with the label empty and its room kept
// while the bar is indeterminate.
void TestTheTrackKeepsItsLengthAtEveryValue() {
  Rig rig;
  std::vector<const ProgressBar *> bars{&rig.AddLabeledBar()};
  for (const double value : {0.0, 0.08, 0.5, 1.0}) {
    ProgressBar &progress = rig.AddLabeledBar();
    Expect(progress.SetValue(value).has_value());
    bars.push_back(&progress);
  }
  rig.Finish();

  const Layout layout = rig.Laid();
  const Labeled first = LabeledBoxes(rig, layout, *bars.front());
  Expect(first.cell.width > 0 && first.root.height > 6);
  for (const ProgressBar *progress : bars) {
    const Labeled boxes = LabeledBoxes(rig, layout, *progress);
    Expect(boxes.track.width == first.track.width);
    Expect(boxes.root.height == first.root.height);
  }
}

// A labeled bar at a half as drawn, disabled through its column or not.
struct LabeledDrawing {
  solibre::display::testing::Image image;
  Labeled boxes;
};

LabeledDrawing DrawnLabeled(Variant variant, bool enabled) {
  Rig rig;
  ProgressBar &progress = rig.AddLabeledBar();
  Expect(progress.SetValue(0.5).has_value());
  Expect(rig.Root().SetEnabled(enabled).has_value());
  rig.Finish();
  const Labeled boxes = LabeledBoxes(rig, rig.Laid(), progress);
  return {.image = rig.Join().stage.Drawn(
              rig.Join().loop->Mirror().Committed(kWindow)->tree, kWindowSize,
              variant),
          .boxes = boxes};
}

// The pixels of `image` whose centers lie in `box`.
std::vector<std::uint32_t> PixelsIn(
    const solibre::display::testing::Image &image, const RectF &box) {
  std::vector<std::uint32_t> pixels;
  for (int y = static_cast<int>(box.y);
       y < static_cast<int>(box.y + box.height); ++y) {
    for (int x = static_cast<int>(box.x);
         x < static_cast<int>(box.x + box.width); ++x) {
      pixels.push_back(image.At(x, y));
    }
  }
  return pixels;
}

// R4: the label dims as a Label does, and the track and bar draw unchanged.
void TestADisabledBarDimsItsPercentageAlone() {
  std::vector<std::vector<std::uint32_t>> cells;
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const LabeledDrawing enabled = DrawnLabeled(variant, true);
    const LabeledDrawing disabled = DrawnLabeled(variant, false);
    Expect(PixelsIn(disabled.image, disabled.boxes.track) ==
           PixelsIn(enabled.image, enabled.boxes.track));
    Expect(PixelsIn(disabled.image, disabled.boxes.cell) !=
           PixelsIn(enabled.image, enabled.boxes.cell));
    cells.push_back(PixelsIn(enabled.image, enabled.boxes.cell));
  }
  Expect(cells.front() != cells.back());
}

// R3, R7: a new worker shows the value and its percentage, with nothing
// running.
void TestAReplacedWorkerShowsTheSameValue() {
  Harness harness;
  auto &progress = solibre::toolkit::testing::ContentOf<ProgressBar>(harness);
  Expect(progress.SetWidth(Length::Units(kTrack)).has_value());
  Expect(progress.SetValue(0.25).has_value());
  Expect(progress.SetPercentageShown(true).has_value());
  const auto replayed = SentToANewWorker(harness);
  Joined fresh(Options());

  GiveTheWorker(replayed, fresh);

  const auto &tree = fresh.loop->Mirror().Committed(kWindow)->tree;
  const Layout layout = fresh.stage.Laid(tree, kWindowSize);
  // The nodes of a content bar: the root 1, the track 2 and the bar 3.
  Expect(BoxOf(layout, 2).width < BoxOf(layout, 1).width);
  Expect(std::abs(BoxOf(layout, 3).width - (BoxOf(layout, 2).width / 4)) <
         0.25);
  bool shown = false;
  for (const auto &message : replayed) {
    Expect(!std::holds_alternative<app::Animate>(message));
    const auto *text = std::get_if<app::SetText>(&message);
    shown = shown || (text != nullptr && text->text == "25%");
  }
  Expect(shown);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheBarFillsTheTrackFromTheLeadingEdgeByItsValue();
  TestAnUnlabeledBarsTrackFillsTheBar();
  TestAWindowWhoseBarTookAValueDrawsNoFrame();
  TestADisabledBarDrawsUnchanged();
  TestAShownPercentageSitsAfterTheTrackInTheSpecsPlaces();
  TestTheTrackKeepsItsLengthAtEveryValue();
  TestADisabledBarDimsItsPercentageAlone();
  TestAReplacedWorkerShowsTheSameValue();
  return check_status();
}
