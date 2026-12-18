// Covers: toolkit-demo R30, R34, R35, R48, R53, R56, R58, R70
//
// The demo over the whole scene worker: the toolkit's sends go to a `Worker`
// over the real Unicode edge and the shipped fonts, and what the worker sends
// the app comes back from `Wait`. The first transaction is accepted at both
// scales, the rows the worker wants are the rows the list shows, a click on
// the freeze button marks the app not responding and then responding, and the
// demo's boxes are those the smoke test clicks.
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/display-worker/core/fake_output.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "core/layout.h"
#include "core/ports.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/scroller.h"
#include "core/tokens.h"
#include "demo_window.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/values.h"

// The numbers are scales, sizes and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
namespace detail = solibre::toolkit::detail;
using solibre::demo::DemoWindow;
using solibre::display::DeviceBounds;
using solibre::display::Layout;
using solibre::display::ResolveSpacing;
using solibre::display::SizeD;
using solibre::display::Thumb;
// jscpd:ignore-start (each test names the headers and symbols it uses)
using solibre::display::Variant;
using solibre::display::testing::FakeWorkerOutput;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::testing::Expect;
// jscpd:ignore-end
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::FocusAndClick;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
using solibre::toolkit::testing::Stage;
using solibre::toolkit::testing::TextNode;
using std::chrono::seconds;

constexpr std::uint32_t kWindow = 1;
constexpr int kRowHeight = 28;

// The demo over a worker at a scale, run until the worker and the toolkit have
// nothing more to say.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct DemoJoined : Joined {
  explicit DemoJoined(double scale) : Joined(scale) {
    auto made = DemoWindow::Make(application, [this](seconds time) {
      slept.push_back(time);
      if (on_sleep) {
        on_sleep(time);
      }
    });
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  std::unique_ptr<DemoWindow> window;
  std::vector<seconds> slept;
  std::function<void(seconds)> on_sleep;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

std::uint32_t FieldNode(const Loopback &loop, const std::string &placeholder) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetField>(&message)) {
      if (set->placeholder == placeholder) {
        return set->node;
      }
    }
  }
  return 0;
}

std::uint32_t ListNode(const Loopback &loop) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetList>(&message)) {
      return set->node;
    }
  }
  return 0;
}

// The progress bar is the track, the box of fill progress.track.
std::uint32_t ProgressNode(const Loopback &loop) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetBox>(&message)) {
      if (set->container.fill == "progress.track") {
        return set->node;
      }
    }
  }
  return 0;
}

// The demo's window laid out in a content box of `size` units.
Layout DemoLayout(DemoJoined &joined, SizeD size) {
  return joined.stage.Laid(joined.loop->Mirror().Committed(kWindow)->tree,
                           size);
}

void TestTheFirstTransactionIsAcceptedAtBothScales() {
  for (const double scale : {1.0, 2.0}) {
    DemoJoined joined(scale);
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty());
    const FakeWorkerOutput &output = joined.stage.Output();
    Expect(output.Count("core window 1 \"Toolkit Demo\"") == 1);
    Expect(output.Count("core frame 1") >= 1);
  }
}

void TestTheWorkerWantsTheRowsTheListShowsAndTheDemoBuildsThem() {
  DemoJoined joined(1);
  Expect(joined.Run() == 1);

  const std::uint32_t list = ListNode(*joined.loop);
  const Layout layout = DemoLayout(joined, {560, 640});
  const auto shown = static_cast<std::uint32_t>(
      std::ceil(BoxOf(layout, list).height / kRowHeight));
  Expect(shown >= 5);
  const FakeWorkerOutput &output = joined.stage.Output();
  // One request, from the first row, which reaches past the shown rows.
  Expect(output.Count("app rows-wanted") == 1);
  const std::string wanted = output.Log().at(output.Index("app rows-wanted"));
  Expect(
      wanted.starts_with("app rows-wanted 1 " + std::to_string(list) + " 0-"));
  const auto last = static_cast<std::uint32_t>(
      std::stoul(wanted.substr(wanted.rfind('-') + 1)));
  Expect(last >= shown);
  // The demo built each of those rows as a child of the list.
  std::set<std::uint32_t> built;
  for (const detail::Message &message : joined.loop->Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message)) {
      if (add->parent == list) {
        built.insert(add->row);
      }
    }
  }
  for (std::uint32_t row = 0; row <= last; ++row) {
    Expect(built.contains(row));
  }
  Expect(built.size() == last + 1);
}

void TestAClickOnFreezeMarksTheAppNotRespondingAndThenResponding() {
  DemoJoined joined(1);
  Stage &stage = joined.stage;
  joined.on_sleep = [&stage](seconds time) {
    // The worker's loop wakes at the ping's deadline while the app sleeps.
    stage.Output().Advance(
        std::chrono::duration_cast<std::chrono::microseconds>(time).count());
    stage.Core().OnTime();
  };
  // Once the first transaction is done, a press and a release on the button.
  joined.loop->Then([&joined, &stage] {
    const std::uint32_t freeze =
        ButtonWith(*joined.loop, "Freeze for 10 seconds");
    Expect(freeze != 0);
    const solibre::display::RectF box =
        BoxOf(DemoLayout(joined, {560, 640}), freeze);
    Expect(box.width > 0);
    Click(stage, box);
  });
  Expect(joined.Run() == 1);

  Expect(joined.slept == std::vector<seconds>{seconds{10}});
  const FakeWorkerOutput &output = stage.Output();
  Expect(output.Count("core not-responding") == 1);
  Expect(output.Count("core responding") == 1);
  Expect(output.Index("core not-responding") < output.Index("core responding"));
  Expect(joined.loop->Rejected().empty());
}

// The smoke test's boxes: a line for each, `<name> <x> <y> <width> <height>`,
// in the pixels of a window at scale 2.
std::string BoxLines(DemoJoined &joined, SizeD size, const std::string &prefix,
                     bool with_freeze, bool with_thumb) {
  const Layout layout = DemoLayout(joined, size);
  const Loopback &loop = *joined.loop;
  std::ostringstream lines;
  const auto line = [&](const std::string &name, std::uint32_t node) {
    const auto box = DeviceBounds(BoxOf(layout, node), 2);
    Expect(node != 0 && box.width > 0 && box.height > 0);
    lines << prefix << name << " " << box.x << " " << box.y << " " << box.width
          << " " << box.height << "\n";
  };
  line("field", FieldNode(loop, "Type something"));
  line("digits", FieldNode(loop, "Digits only"));
  line("count", ButtonWith(loop, "Count"));
  if (with_freeze) {
    line("freeze", ButtonWith(loop, "Freeze for 10 seconds"));
  }
  line("progress", ProgressNode(loop));
  line("list", ListNode(loop));
  if (with_thumb) {
    // The list's thumb at offset 0: the bar's width less 4 units wide, 2 in
    // from the list's right edge, as long as the thumb says.
    const std::uint32_t list = ListNode(loop);
    const auto box = BoxOf(layout, list);
    const double bar = ResolveSpacing(
        joined.stage.ThemeOf(),
        solibre::display::scene::Quantity{"scroll.bar.width", 0});
    const auto thumb =
        Thumb(box.height, layout.ContentHeight(list).value_or(0), 0);
    const auto shown = DeviceBounds(
        {box.x + box.width - 2 - (bar - 4), box.y, bar - 4, thumb.length}, 2);
    Expect(shown.width > 0 && shown.height > 0);
    lines << prefix << "list-thumb " << shown.x << " " << shown.y << " "
          << shown.width << " " << shown.height << "\n";
  }
  return lines.str();
}

// The boxes of the `Parts` tab shown, which the smoke test clicks, as
// `BoxLines` gives them (toolkit-parts R65).
std::string PartsBoxLines();

// The two sets of boxes in one text, then the `Parts` tab's. The `resized-` set
// holds the freeze button too, as the spec lists it.
std::string AllBoxLines(DemoJoined &joined) {
  return BoxLines(joined, {560, 640}, "", false, true) +
         BoxLines(joined, {360, 540}, "resized-", true, false) +
         PartsBoxLines();
}

void TestTheDemosBoxesAreThoseTheSmokeTestClicks() {
  DemoJoined joined(2);
  Expect(joined.Run() == 1);
  // The list takes the rest of the card, which the smoke rows need.
  const Layout layout = DemoLayout(joined, {560, 640});
  Expect(BoxOf(layout, ListNode(*joined.loop)).height >= 150);

  const std::string wanted = AllBoxLines(joined);
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/demo-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/demo-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == wanted);
}

// The demo's window, once its first transaction is done, drawn in a content
// box of `size` units at `scale`.
Image DemoImage(double scale, SizeD size, Variant variant) {
  DemoJoined joined(scale);
  Expect(joined.Run() == 1);
  return joined.stage.Drawn(joined.loop->Mirror().Committed(kWindow)->tree,
                            size, variant);
}

// Covers: toolkit-demo R70, R58: the demo's window at 560 by 640 units, in the
// light and the dark theme, matches its reference.
void TestTheDemoLightAndDarkMatchTheirReferences() {
  const Image light = DemoImage(1, {560, 640}, Variant::kLight);
  Expect(light.width == 560 && light.height == 640);
  Expect(MatchesReference("demo-light", light));
  Expect(
      MatchesReference("demo-dark", DemoImage(1, {560, 640}, Variant::kDark)));
}

// Covers: toolkit-demo R70, R58: the demo's window at scale 2 matches its
// reference.
void TestTheDemoAtScaleTwoMatchesItsReference() {
  const Image image = DemoImage(2, {560, 640}, Variant::kLight);
  Expect(image.width == 1120 && image.height == 1280);
  Expect(MatchesReference("demo-scale-2", image));
}

// Whether a list or a scroll is above the entry: the rows of those are placed
// from their own frame.
bool InAFrame(const DemoJoined &joined, const Layout &layout,
              std::size_t entry) {
  const auto &entries = layout.Entries();
  const auto &tree = joined.loop->Mirror().Committed(kWindow)->tree;
  std::size_t at = entry;
  while (at != 0) {
    at = entries.at(at).parent;
    const auto *node = tree.Find(entries.at(at).id);
    if (node != nullptr &&
        (std::holds_alternative<solibre::display::ListProps>(node->props) ||
         std::holds_alternative<solibre::display::ScrollProps>(node->props))) {
      return true;
    }
  }
  return false;
}

// How many nodes of the layout reach past the box of their parent, by more
// than half a unit, but for the rows of a list or a scroll.
int NodesPastTheirParent(const DemoJoined &joined, const Layout &layout) {
  const auto &entries = layout.Entries();
  int past = 0;
  for (std::size_t i = 1; i < entries.size(); ++i) {
    if (InAFrame(joined, layout, i)) {
      continue;
    }
    const auto &box = entries.at(i).box;
    const auto &parent = entries.at(entries.at(i).parent).box;
    const bool inside = box.x >= parent.x - 0.5 && box.y >= parent.y - 0.5 &&
                        box.x + box.width <= parent.x + parent.width + 0.5 &&
                        box.y + box.height <= parent.y + parent.height + 0.5;
    past += inside ? 0 : 1;
  }
  return past;
}

// Covers: toolkit-demo R70, R57, R58: the demo's window resized to 360 by 480
// units matches its reference, and no part of it passes the box of the row or
// column that holds it.
void TestTheNarrowDemoMatchesItsReferenceAndKeepsEachPartInItsBox() {
  DemoJoined joined(1);
  Expect(joined.Run() == 1);
  const SizeD size{360, 480};
  const Layout layout = DemoLayout(joined, size);
  Expect(NodesPastTheirParent(joined, layout) == 0);
  const Image image = joined.stage.Drawn(
      joined.loop->Mirror().Committed(kWindow)->tree, size, Variant::kLight);
  Expect(image.width == 360 && image.height == 480);
  Expect(MatchesReference("demo-narrow", image));
}

void Type(Stage &stage, std::uint32_t keysym, const std::string &text) {
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, true})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, false})
             .has_value());
}

// The keys `a`, `b` and `1`.
void TypeAB1(Stage &stage) {
  Type(stage, 0x61, "a");
  Type(stage, 0x62, "b");
  Type(stage, 0x31, "1");
}

// Runs the loop to its one clean exit, with no message rejected.
void RunAccepted(DemoJoined &joined) {
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
}

// The text the worker's scene holds in the field.
std::string TextOf(const Loopback &loop, std::uint32_t field) {
  const auto *props = std::get_if<solibre::display::FieldProps>(
      &loop.Mirror().Committed(kWindow)->tree.Find(field)->props);
  Expect(props != nullptr);
  return props == nullptr ? std::string() : props->text;
}

// Covers: toolkit-demo R34, R35: the three edits reach the app, which answers
// each with the digits it holds; the answers to the first two are older than
// the field's latest edit and are ignored, so only the last, `1`, is left.
void TestTypingLettersAndADigitInTheDigitsFieldLeavesTheDigit() {
  DemoJoined joined(1);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const std::uint32_t digits = FieldNode(*joined.loop, "Digits only");
    const solibre::display::RectF box =
        BoxOf(DemoLayout(joined, {560, 640}), digits);
    FocusAndClick(stage, box);
    TypeAB1(stage);
  });
  RunAccepted(joined);
  const std::uint32_t digits = FieldNode(*joined.loop, "Digits only");
  Expect(TextOf(*joined.loop, digits) == "1");
}

// A key as the core sends it with Shift held: Shift's own press, the key and
// then Shift's release.
void TypeShifted(Stage &stage, std::uint32_t keysym, const std::string &text) {
  constexpr std::uint32_t kShift = 0xffe1;
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", true})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", true, true})
             .has_value());
  Type(stage, keysym, text);
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", false})
             .has_value());
}

// Covers: toolkit-demo R34, R35, R71: what the smoke test's typing row does:
// a click in the field, `Hello`, Left twice and `X`, then a click in the
// digits field and `ab1`; the field holds `HelXlo`, the echo says so and the
// digits field holds `1`.
void TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(double scale) {
  constexpr std::uint32_t kLeftKey = 0xff51;
  DemoJoined joined(scale);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const auto click = [&](const std::string &placeholder) {
      const solibre::display::RectF box = BoxOf(
          DemoLayout(joined, {560, 640}), FieldNode(*joined.loop, placeholder));
      FocusAndClick(stage, box);
    };
    click("Type something");
    TypeShifted(stage, 0x48, "H");
    Type(stage, 0x65, "e");
    Type(stage, 0x6c, "l");
    Type(stage, 0x6c, "l");
    Type(stage, 0x6f, "o");
    Type(stage, kLeftKey, "");
    Type(stage, kLeftKey, "");
    TypeShifted(stage, 0x58, "X");
    click("Digits only");
    TypeAB1(stage);
  });
  RunAccepted(joined);
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Type something")) ==
         "HelXlo");
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Digits only")) == "1");
  Expect(TextNode(*joined.loop, "You typed: HelXlo") != 0);
}

// Covers: toolkit-demo R30, R31, R34: keys that reach the worker within one
// frame interval of the demo's moving window edit the text the key before
// left, not the placeholder's layout, which is the field's only one before a
// frame: twenty letters, Left twice and `X` leave the text in order.
void TestTwentyLettersAndTwoLeftsWithinOneFrameIntervalKeepTheirOrder() {
  constexpr std::uint32_t kLeftKey = 0xff51;
  DemoJoined joined(1);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const solibre::display::RectF box =
        BoxOf(DemoLayout(joined, {560, 640}),
              FieldNode(*joined.loop, "Type something"));
    FocusAndClick(stage, box);
    for (char letter = 'a'; letter < 'a' + 20; ++letter) {
      Type(stage, static_cast<std::uint32_t>(letter), std::string(1, letter));
    }
    Type(stage, kLeftKey, "");
    Type(stage, kLeftKey, "");
    Type(stage, 0x78, "x");
  });
  RunAccepted(joined);
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Type something")) ==
         "abcdefghijklmnopqrxst");
}

// A frame's time, in microseconds, and a little over.
constexpr std::int64_t kFrameGap = 40000;

// The `Parts` tab selected by a click on its tab, in a first turn; `then` runs
// in the turn after, when the tab is shown.
void SelectParts(DemoJoined &joined, std::function<void()> then) {
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage, then = std::move(then)] {
    const std::uint32_t tab = ButtonWith(*joined.loop, "Parts");
    Expect(tab != 0);
    Expect(stage.Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
    Click(stage, BoxOf(DemoLayout(joined, {560, 640}), tab));
    joined.loop->Then([&joined, &stage, then] {
      // The worker shows the page at its next frame.
      stage.Output().Advance(kFrameGap);
      stage.Core().OnTime();
      joined.loop->Then(then);
    });
  });
}

std::string PartsBoxLines() {
  DemoJoined joined(2);
  std::ostringstream lines;
  SelectParts(joined, [&joined, &lines] {
    const Layout layout = DemoLayout(joined, {560, 640});
    const auto line = [&](const std::string &name, std::uint32_t node) {
      const auto box = DeviceBounds(BoxOf(layout, node), 2);
      Expect(node != 0 && box.width > 0 && box.height > 0);
      lines << name << " " << box.x << " " << box.y << " " << box.width << " "
            << box.height << "\n";
    };
    line("tab-basics", ButtonWith(*joined.loop, "Basics"));
    line("tab-parts", ButtonWith(*joined.loop, "Parts"));
    line("show-dialog", ButtonWith(*joined.loop, "Show Dialog"));
    line("show-inspector", ButtonWith(*joined.loop, "Show Inspector"));
    // The toolbar holding the pop-up button: a click on it opens no window.
    line("toolbar", ParentOf(*joined.loop, ButtonWith(*joined.loop, "Pop-up")));
  });
  RunAccepted(joined);
  return lines.str();
}

// The demo's window with the `Parts` tab shown, drawn from its tree in a
// content box of `size` units at scale 1.
Image PartsImage(SizeD size) {
  DemoJoined joined(1);
  SelectParts(joined, [] {});
  RunAccepted(joined);
  return joined.stage.Drawn(joined.loop->Mirror().Committed(kWindow)->tree,
                            size, Variant::kLight);
}

// Covers: toolkit-parts R62, R64: the `Parts` tab at 560 by 640 units, and at
// the window's least size, 360 by 480.
void TestThePartsTabMatchesItsReferences() {
  const Image wide = PartsImage({560, 640});
  Expect(wide.width == 560 && wide.height == 640);
  Expect(MatchesReference("parts", wide));
  const Image narrow = PartsImage({360, 480});
  Expect(narrow.width == 360 && narrow.height == 480);
  Expect(MatchesReference("parts-narrow", narrow));
}

// The window the dialog is.
constexpr std::uint32_t kDialog = 2;

// The window `window` of the demo as the worker drew it, after `act` ran on
// the `Parts` tab.
Image WindowAfter(std::uint32_t window,
                  const std::function<void(DemoJoined &)> &act) {
  DemoJoined joined(1);
  joined.stage.KeepFrames();
  SelectParts(joined, [&joined, &act] { act(joined); });
  RunAccepted(joined);
  return joined.stage.Frame(window);
}

// The pop-up the app asked the worker to open: its id.
std::uint32_t OpenedPopUp(const Loopback &loop) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *open = std::get_if<app::OpenPopUp>(&message)) {
      return open->pop_up;
    }
  }
  return 0;
}

// Covers: toolkit-parts R62, R64: the pop-up menu the `Pop-up` button opens,
// with the pointer over its second item, and the dialog `Show Dialog` opens,
// as the worker drew them.
void TestThePopUpMenuAndTheDialogMatchTheirReferences() {
  constexpr std::int32_t kOverSecond = 40 * 256;
  const Image menu = [] {
    DemoJoined joined(1);
    joined.stage.KeepFrames();
    std::uint32_t popup = 0;
    SelectParts(joined, [&joined, &popup] {
      Click(joined.stage, BoxOf(DemoLayout(joined, {560, 640}),
                                ButtonWith(*joined.loop, "Pop-up")));
      joined.loop->Then([&joined, &popup] {
        popup = OpenedPopUp(*joined.loop);
        Expect(popup != 0);
        Expect(joined.stage.Core()
                   .OnCore(worker_if::Pointer{
                       popup, worker_if::PointerKind::kMotion,
                       worker_if::Button::kLeft, 24 * 256, kOverSecond, 0})
                   .has_value());
      });
    });
    RunAccepted(joined);
    return joined.stage.Frame(popup);
  }();
  Expect(MatchesReference("pop-up-menu", menu));
  const Image dialog = WindowAfter(kDialog, [](DemoJoined &joined) {
    Click(joined.stage, BoxOf(DemoLayout(joined, {560, 640}),
                              ButtonWith(*joined.loop, "Show Dialog")));
  });
  Expect(MatchesReference("destructive-dialog", dialog));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstTransactionIsAcceptedAtBothScales();
  TestTheWorkerWantsTheRowsTheListShowsAndTheDemoBuildsThem();
  TestAClickOnFreezeMarksTheAppNotRespondingAndThenResponding();
  TestTheDemosBoxesAreThoseTheSmokeTestClicks();
  TestTypingLettersAndADigitInTheDigitsFieldLeavesTheDigit();
  TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(1);
  TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(2);
  TestTwentyLettersAndTwoLeftsWithinOneFrameIntervalKeepTheirOrder();
  TestTheDemoLightAndDarkMatchTheirReferences();
  TestTheDemoAtScaleTwoMatchesItsReference();
  TestTheNarrowDemoMatchesItsReferenceAndKeepsEachPartInItsBox();
  TestThePartsTabMatchesItsReferences();
  TestThePopUpMenuAndTheDialogMatchTheirReferences();
  return check_status();
}
