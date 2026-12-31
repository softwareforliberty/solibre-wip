// Covers: toolkit-showcase R44
//
// The demo's boxes are those the smoke test's rows click: each box of the
// pages and the sidebar, with the page that holds it, in the pixels of a
// window at scale 2, for the window at its size and at its size after the
// resize row. With WRITE_REFERENCES named, a run writes `demo-boxes.txt`.
// jscpd:ignore-start (each test names the headers it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <variant>
// jscpd:ignore-end

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "core/layout.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/scroller.h"
#include "core/tokens.h"
#include "demo_joined.h"
#include "demo_shot.h"
#include "drawing/geometry.h"
#include "protocol/app.h"
#include "scene/values.h"

// The numbers are scales, sizes in units and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::demo::testing::ButtonLabelled;
using solibre::demo::testing::Case;
using solibre::demo::testing::kBehavior;
using solibre::demo::testing::kCollections;
using solibre::demo::testing::kControls;
using solibre::demo::testing::kText;
using solibre::demo::testing::kWindow;
using solibre::demo::testing::kWindowsPage;
using solibre::demo::testing::LastField;
using solibre::demo::testing::PressButton;
using solibre::display::DeviceBounds;
using solibre::display::RectF;
using solibre::display::ResolveSpacing;
using solibre::display::SizeD;
// jscpd:ignore-end
using solibre::display::Thumb;
using solibre::display::testing::FolderToWrite;
using solibre::testing::Expect;

constexpr double kScale = 2;
// The window before the smoke test's resize, and after it: its drag takes
// 20 pixels off each side, ten times.
constexpr SizeD kFull{.width = 900, .height = 640};
constexpr SizeD kResized{.width = 800, .height = 540};
constexpr SizeD kLeast{.width = 360, .height = 480};
constexpr std::int64_t kScrolled = 2000000;
// The Icons & images page's place among the demo's pages.
constexpr std::size_t kIcons = 3;

// The lines of one box: `<name> <x> <y> <width> <height>`, in device pixels.
void Line(std::ostringstream &lines, const std::string &prefix,
          const std::string &name, const RectF &box) {
  const auto device = DeviceBounds(box, kScale);
  Expect(device.width > 0 && device.height > 0, name);
  lines << prefix << name << " " << device.x << " " << device.y << " "
        << device.width << " " << device.height << "\n";
}

// Whether the node scrolls what is in it, its children's boxes being from its
// own top-left.
bool Scrolls(Case &shot, std::uint32_t node) {
  const auto kind =
      shot.Joined().loop->Mirror().Committed(kWindow)->tree.Find(node)->kind;
  return kind == app::NodeKind::kScroll || kind == app::NodeKind::kList;
}

// The box of the node in the window: the layout gives it from the top-left of
// the scroll view or list it is in, whose own box is in turn from its own.
RectF Placed(Case &shot, std::uint32_t node) {
  RectF box = shot.Box(node);
  const auto &tree = shot.Joined().loop->Mirror().Committed(kWindow)->tree;
  // Each scroll view above is placed by its own box, from the next one above.
  for (std::uint32_t id = tree.Find(node)->parent; id != 0;
       id = tree.Find(id)->parent) {
    if (Scrolls(shot, id)) {
      const RectF origin = shot.Box(id);
      box.x += origin.x;
      box.y += origin.y;
    }
  }
  return box;
}

// The box of a button, which the app set with the label.
RectF ButtonBox(Case &shot, const std::string &label) {
  const std::uint32_t node = ButtonLabelled(shot.Loop(), label);
  Expect(node != 0, label);
  return Placed(shot, node);
}

// The box of a field, which the app set with the placeholder.
RectF FieldBox(Case &shot, const std::string &placeholder) {
  const std::uint32_t node = LastField(shot.Loop(), placeholder);
  Expect(node != 0, placeholder);
  return Placed(shot, node);
}

// The last node of the kind the app set, 0 when none: the pages' list is the
// only one in the demo, and the progress bar's track the only box of its fill.
std::uint32_t ListNode(const solibre::toolkit::testing::Loopback &loop) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetList>(&message)) {
      node = set->node;
    }
  }
  return node;
}

std::uint32_t ProgressNode(const solibre::toolkit::testing::Loopback &loop) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetBox>(&message);
        set && (set->container.fill == "progress.track")) {
      node = set->node;
    }
  }
  return node;
}

// The section's heading, a text of `font.heading`: the node a child row of the
// sidebar scrolls its page to.
std::uint32_t HeadingNode(const solibre::toolkit::testing::Loopback &loop,
                          const std::string &text) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetText>(&message);
        set && (set->font == "font.heading" && set->text == text)) {
      node = set->node;
    }
  }
  return node;
}

// The scroll view the node is in.
std::uint32_t ScrollOf(Case &shot, std::uint32_t node) {
  const auto &tree = shot.Joined().loop->Mirror().Committed(kWindow)->tree;
  for (std::uint32_t id = node; id != 0; id = tree.Find(id)->parent) {
    if (tree.Find(id)->kind == app::NodeKind::kScroll) {
      return id;
    }
  }
  return 0;
}

// The boxes of the sidebar, which every page shows: its rows and its search.
void SidebarLines(Case &shot, std::ostringstream &lines,
                  const std::string &prefix) {
  Line(lines, prefix, "row-text", ButtonBox(shot, "Text"));
  Line(lines, prefix, "row-controls", ButtonBox(shot, "Controls"));
  Line(lines, prefix, "row-collections", ButtonBox(shot, "Collections"));
  Line(lines, prefix, "row-windows", ButtonBox(shot, "Windows & dialogs"));
  Line(lines, prefix, "row-behavior", ButtonBox(shot, "Behavior"));
  Line(lines, prefix, "row-icons", ButtonBox(shot, "Icons & images"));
  Line(lines, prefix, "row-expand-controls",
       ButtonBox(shot, "Expand Controls"));
  Line(lines, prefix, "row-expand-icons",
       ButtonBox(shot, "Expand Icons & images"));
  Line(lines, prefix, "search", FieldBox(shot, "Search"));
}

// The list's thumb at offset 0: the bar's width less 4 units wide, 2 in from
// the list's right edge, as long as the thumb says.
RectF ListThumb(Case &shot) {
  const std::uint32_t list = ListNode(shot.Loop());
  const RectF box = Placed(shot, list);
  const double bar =
      ResolveSpacing(shot.Joined().stage.ThemeOf(),
                     solibre::display::scene::Quantity{
                         .name = "scroll.bar.width", .number = 0});
  const auto thumb =
      Thumb(box.height, shot.Laid().ContentHeight(list).value_or(0), 0);
  return {.x = box.x + box.width - 2 - (bar - 4),
          .y = box.y,
          .width = bar - 4,
          .height = thumb.length};
}

// The node as the sidebar's row of `section` leaves it: its page scrolled so
// that the section's heading is at the top, as far as the content allows.
RectF Scrolled(Case &shot, const std::string &section, std::uint32_t node) {
  const std::uint32_t heading = HeadingNode(shot.Loop(), section);
  const std::uint32_t scroll = ScrollOf(shot, node);
  Expect(node != 0 && heading != 0 && scroll != 0, section);
  const auto laid = shot.Laid();
  const RectF view = Placed(shot, scroll);
  const double most =
      std::max(laid.ContentHeight(scroll).value_or(0) - view.height, 0.0);
  const double offset = std::clamp(shot.Box(heading).y, 0.0, most);
  RectF box = Placed(shot, node);
  box.y -= offset;
  return box;
}

// `Scrolled`, for a node that then shows whole.
RectF Shown(Case &shot, const std::string &section, std::uint32_t node) {
  const RectF box = Scrolled(shot, section, node);
  const RectF view = Placed(shot, ScrollOf(shot, node));
  Expect(box.y >= view.y && box.y + box.height <= view.y + view.height,
         section);
  return box;
}

// The smallest box that holds both.
RectF Around(const RectF &first, const RectF &second) {
  const double x = std::min(first.x, second.x);
  const double y = std::min(first.y, second.y);
  return {
      .x = x,
      .y = y,
      .width = std::max(first.x + first.width, second.x + second.width) - x,
      .height = std::max(first.y + first.height, second.y + second.height) - y};
}

std::uint32_t ParentOfNode(Case &shot, std::uint32_t node) {
  Expect(node != 0);
  return shot.Joined()
      .loop->Mirror()
      .Committed(kWindow)
      ->tree.Find(node)
      ->parent;
}

// The first slider, `Volume`: the node two above its filled part.
std::uint32_t SliderNode(Case &shot) {
  for (const auto &message : shot.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetBox>(&message);
        set && (set->container.fill == "slider.fill")) {
      return ParentOfNode(shot, ParentOfNode(shot, set->node));
    }
  }
  return 0;
}

// The pointer area's border: the parent of the page's last two-way view.
std::uint32_t PointerFrameNode(Case &shot) {
  std::uint32_t view = 0;
  for (const auto &message : shot.Loop().Sent()) {
    if (const auto *set = std::get_if<app::SetScroll>(&message);
        set && (set->axes == app::ScrollAxes::kBoth)) {
      view = set->node;
    }
  }
  return ParentOfNode(shot, view);
}

// The lines the smoke test's slider row uses.
void SliderLines(Case &shot, std::ostringstream &lines,
                 const std::string &prefix) {
  const std::uint32_t slider = SliderNode(shot);
  const RectF box = Shown(shot, "Slider", slider);
  const RectF said = Shown(
      shot, "Slider",
      solibre::toolkit::testing::TextNode(shot.Loop(), "Volume: 40", kWindow));
  Line(lines, prefix, "row-slider", ButtonBox(shot, "Slider"));
  Line(lines, prefix, "controls-slider", box);
  Line(lines, prefix, "controls-volume", Around(box, said));
  // The progress bar, which never stops, where it is by then.
  Line(lines, prefix, "controls-slider-progress",
       Scrolled(shot, "Slider", ProgressNode(shot.Loop())));
}

// The lines the smoke test's pointer area row uses.
void PointerLines(Case &shot, std::ostringstream &lines,
                  const std::string &prefix) {
  const RectF frame = Shown(shot, "Pointer area", PointerFrameNode(shot));
  const RectF said = Shown(shot, "Pointer area",
                           solibre::toolkit::testing::TextNode(
                               shot.Loop(), "Pointer: none", kWindow));
  Line(lines, prefix, "row-pointer-area", ButtonBox(shot, "Pointer area"));
  Line(lines, prefix, "icons-pointer-area", frame);
  Line(lines, prefix, "icons-pointer-section", Around(frame, said));
}

// The boxes of the page, at the top of the page unless its line says.
std::string PageLines(std::size_t page, SizeD size, const std::string &prefix) {
  Case shot(kScale, page, size);
  std::ostringstream lines;
  if (page == kControls) {
    shot.Step([&shot] { PressButton(shot, "Expand Controls"); });
    shot.Step([&shot] { PressButton(shot, "Progress bar"); });
    shot.Wait(kScrolled);
  } else if (page == kIcons) {
    shot.Step([&shot] { PressButton(shot, "Expand Icons & images"); });
  }
  shot.Finish();
  if (page == kText) {
    SidebarLines(shot, lines, prefix);
    Line(lines, prefix, "text-field", FieldBox(shot, "Type something"));
    Line(lines, prefix, "text-digits", FieldBox(shot, "Digits only"));
  } else if (page == kControls) {
    // The child row, with the Controls row expanded, and the bar once it is
    // chosen.
    Line(lines, prefix, "row-progress-bar", ButtonBox(shot, "Progress bar"));
    Line(lines, prefix, "controls-progress",
         Shown(shot, "Progress bar", ProgressNode(shot.Loop())));
    SliderLines(shot, lines, prefix);
  } else if (page == kIcons) {
    PointerLines(shot, lines, prefix);
  } else if (page == kCollections) {
    Line(lines, prefix, "collections-list",
         Placed(shot, ListNode(shot.Loop())));
    Line(lines, prefix, "collections-list-thumb", ListThumb(shot));
  } else if (page == kWindowsPage) {
    Line(lines, prefix, "windows-show-dialog", ButtonBox(shot, "Show Dialog"));
    Line(lines, prefix, "windows-show-inspector",
         ButtonBox(shot, "Show Inspector"));
  } else if (page == kBehavior) {
    Line(lines, prefix, "behavior-count", ButtonBox(shot, "Count"));
    Line(lines, prefix, "behavior-freeze",
         ButtonBox(shot, "Freeze for 10 seconds"));
  }
  return lines.str();
}

// The boxes of the demo for a window of a size.
std::string AllLines(SizeD size, const std::string &prefix) {
  std::string all;
  for (const std::size_t page :
       {kText, kControls, kCollections, kIcons, kWindowsPage, kBehavior}) {
    all += PageLines(page, size, prefix);
  }
  return all;
}

// The menu button of the window at its least size, which hides the sidebar.
std::string NarrowLines() {
  Case shot(kScale, kText, kLeast);
  shot.Finish();
  std::ostringstream lines;
  Line(lines, "", "narrow-menu", ButtonBox(shot, "Menu"));
  return lines.str();
}

void TestTheDemosBoxesAreThoseTheSmokeTestClicks() {
  const std::string wanted =
      AllLines(kFull, "") + NarrowLines() + AllLines(kResized, "resized-");
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/demo-boxes.txt") << wanted;
    return;
  }
  // jscpd:ignore-start (the committed boxes are read as every boxes test does)
  std::ifstream file("tests/smoke/references/demo-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  // jscpd:ignore-end
  Expect(held == wanted);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheDemosBoxesAreThoseTheSmokeTestClicks();
  return check_status();
}
