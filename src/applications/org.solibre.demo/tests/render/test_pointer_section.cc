// Covers: canvas-slider R28, R29
//
// The Icons & images page's `Pointer area` section through the toolkit's
// public API over a fake platform: a two-way view of a pointer area over four
// image pieces, what a left drag draws on them, what the caption says, and
// the zoom.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "protocol/app.h"

// The numbers are ids, the spec's sizes and places in units and pixels.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::DemoWindow;
using solibre::demo::testing::DemoHarness;
using solibre::demo::testing::FakeChoosers;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::uint32_t kWindow = 1;
constexpr std::size_t kIcons = 3;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// The demo's window on its Icons & images page.
struct Section {
  Section() {
    auto made =
        DemoWindow::Make(harness.App(), choosers, [](std::chrono::seconds) {});
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
      Expect(window->ShowPage(kIcons).has_value());
    }
  }

  DemoHarness harness;
  FakeChoosers choosers;
  std::unique_ptr<DemoWindow> window;
};

// The nodes of the section, which each run of the demo gives the same ids.
struct Nodes {
  std::vector<std::uint32_t> pieces;
  std::uint32_t box = 0;
  std::uint32_t area = 0;
  std::uint32_t view = 0;
  std::uint32_t caption = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

Nodes NodesOfTheSection() {
  Section probe;
  Expect(probe.harness.Run() == 1);
  const FakePlatform &seen = probe.harness.Platform();
  Nodes nodes;
  for (const auto &set : SentOf<app::SetSurfaceOut>(seen)) {
    if (set.pixel_width == 160 && set.pixel_height == 100) {
      nodes.pieces.push_back(set.node);
    }
  }
  Expect(nodes.pieces.size() == 4);
  if (nodes.pieces.size() != 4) {
    nodes.pieces.resize(4);
    return nodes;
  }
  nodes.box = ParentOf(seen, nodes.pieces.front(), kWindow);
  nodes.area = ParentOf(seen, nodes.box, kWindow);
  nodes.view = ParentOf(seen, nodes.area, kWindow);
  nodes.caption = TextNode(seen, "Pointer: none");
  Expect(nodes.box != 0 && nodes.area != 0 && nodes.view != 0 &&
         nodes.caption != 0);
  return nodes;
}

// Where the piece was last placed, and how large.
bool IsAt(const FakePlatform &seen, std::uint32_t piece, int x, int y,
          int width, int height) {
  const auto item = LastFor<app::SetSurfaceOut>(seen, piece).item;
  return item.x == x && item.y == y && item.width == width &&
         item.height == height;
}

// Covers: canvas-slider R28: the picture is four pieces of 160 x 100 in a
// pointer area, in a view 200 high and at most 320 wide that scrolls both
// ways and keeps its center.
void TestThePictureIsFourPiecesInATwoWayView() {
  const Nodes nodes = NodesOfTheSection();
  Section section;
  Expect(section.harness.Run() == 1);
  const FakePlatform &seen = section.harness.Platform();

  Expect(IsAt(seen, nodes.pieces.at(0), 0, 0, 160, 100));
  Expect(IsAt(seen, nodes.pieces.at(1), 160, 0, 160, 100));
  Expect(IsAt(seen, nodes.pieces.at(2), 0, 100, 160, 100));
  Expect(IsAt(seen, nodes.pieces.at(3), 160, 100, 160, 100));
  const auto box = LastFor<app::SetBox>(seen, nodes.box).item;
  Expect(box.width == 320 && box.height == 200);
  const auto view = LastFor<app::SetScroll>(seen, nodes.view);
  Expect(view.axes == app::ScrollAxes::kBoth && view.keep_center);
  Expect(view.item.height == 200 && view.item.max_width == 320 &&
         view.item.shrink == 0);
}

// The worker's event of `button` on the area at (`x`, `y`) units from its top
// left, on a picture at 100%.
Batch Pointer(const Nodes &nodes, app::BoxPointerKind kind, double x, double y,
              app::BoxButton button = app::BoxButton::kLeft) {
  return Messages(app::BoxPointer{.window = kWindow,
                                  .node = nodes.area,
                                  .kind = kind,
                                  .button = button,
                                  .x = static_cast<std::int32_t>(x * 256),
                                  .y = static_cast<std::int32_t>(y * 256),
                                  .width = 320 * 256,
                                  .height = 200 * 256,
                                  .modifiers = 0,
                                  .time = 0});
}

// The pixels one run sent after the section was made: whose each were, and
// where its black pixels are, as `y * 160 + x` of the piece.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Sent {
  std::uint32_t node = 0;
  std::vector<std::size_t> black;

  bool operator==(const Sent &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The nodes of the surfaces sent with pixels, in order.
std::vector<std::uint32_t> WithPixels(const FakePlatform &seen) {
  std::vector<std::uint32_t> nodes;
  for (const auto &set : SentOf<app::SetSurfaceOut>(seen)) {
    if (set.pixels.bytes > 0) {
      nodes.push_back(set.node);
    }
  }
  return nodes;
}

std::vector<Sent> PixelsSent(const std::vector<Batch> &events,
                             std::string *said = nullptr) {
  const Nodes nodes = NodesOfTheSection();
  Section before;
  Expect(before.harness.Run() == 1);
  const std::size_t made = before.harness.Platform().Sealed().size();
  const std::size_t shown = WithPixels(before.harness.Platform()).size();
  Section section;
  Expect(section.harness.Run(events) == 1);
  const FakePlatform &seen = section.harness.Platform();
  if (said != nullptr) {
    for (const auto &set : SentOf<app::SetText>(seen)) {
      if (set.node == nodes.caption) {
        *said = set.text;
      }
    }
  }
  // Each seal after the section was made and the surface that carries it go in
  // the same order.
  const std::vector<std::uint32_t> carried = WithPixels(seen);
  const auto &sealed = seen.Sealed();
  Expect(sealed.size() - made == carried.size() - shown);
  std::vector<Sent> sent;
  for (std::size_t i = 0;
       made + i < sealed.size() && shown + i < carried.size(); ++i) {
    Sent one{.node = carried.at(shown + i), .black = {}};
    const std::vector<std::uint32_t> &pixels = sealed.at(made + i);
    for (std::size_t at = 0; at < pixels.size(); ++at) {
      if (pixels.at(at) == 0) {
        one.black.push_back(at);
      }
    }
    sent.push_back(one);
  }
  return sent;
}

// Covers: canvas-slider R28: a left press draws one pixel, and sends only its
// piece.
void TestALeftPressDrawsOnePixelAndSendsOnlyItsPiece() {
  const Nodes nodes = NodesOfTheSection();
  std::string said;

  const auto sent = PixelsSent(
      {Pointer(nodes, app::BoxPointerKind::kPress, 170.5, 20.25)}, &said);

  Expect(sent == std::vector<Sent>{
                     {.node = nodes.pieces.at(1), .black = {(20 * 160) + 10}}});
  Expect(said == "Pointer: left at 170, 20");
}

// Covers: canvas-slider R28: a left drag joins each place to the one before,
// and a new press does not join the last.
void TestALeftDragJoinsItsPlacesAndANewPressDoesNot() {
  const Nodes nodes = NodesOfTheSection();

  const auto sent =
      PixelsSent({Pointer(nodes, app::BoxPointerKind::kPress, 158, 10),
                  Pointer(nodes, app::BoxPointerKind::kDrag, 161, 10),
                  Pointer(nodes, app::BoxPointerKind::kRelease, 161, 12),
                  Pointer(nodes, app::BoxPointerKind::kPress, 3, 110)});

  const std::size_t row = std::size_t{10} * 160;
  const std::vector<Sent> expected{
      {.node = nodes.pieces.at(0), .black = {row + 158}},
      {.node = nodes.pieces.at(0), .black = {row + 158, row + 159}},
      {.node = nodes.pieces.at(1), .black = {row, row + 1}},
      {.node = nodes.pieces.at(1),
       .black = {row, row + 1, row + 160 + 1, row + 320 + 1}},
      {.node = nodes.pieces.at(2), .black = {(10 * 160) + 3}}};
  Expect(sent == expected);
}

// Covers: canvas-slider R28: other buttons change only the caption, each
// number rounded down, negative ones too.
void TestAnotherButtonChangesOnlyTheCaption() {
  const Nodes nodes = NodesOfTheSection();
  std::string said;

  const auto sent = PixelsSent({Pointer(nodes, app::BoxPointerKind::kPress,
                                        -3.5, 10.25, app::BoxButton::kRight)},
                               &said);

  Expect(sent.empty());
  Expect(said == "Pointer: right at -4, 10");
}

// A click on the zoom select, then a pick of its entry `item`, from 1.
std::vector<Batch> Zoom(std::uint32_t item) {
  Section probe;
  Expect(probe.harness.Run() == 1);
  std::uint32_t select = 0;
  for (const auto &set : SentOf<app::SetButton>(probe.harness.Platform())) {
    if (set.item.label == "100%") {
      select = set.node;
    }
  }
  Expect(select != 0);
  return {Messages(app::Region{.window = kWindow,
                               .region = select,
                               .kind = app::RegionKind::kClicked,
                               .count = 1}),
          Messages(app::PopUpAnswer{.pop_up = 2, .item = item})};
}

// Covers: canvas-slider R28, R29: the select zooms the picture, sending no
// pixels, and a place is then said and drawn as the picture pixel there.
void TestTheSelectZoomsThePicture() {
  const Nodes nodes = NodesOfTheSection();
  std::vector<Batch> events = Zoom(4);
  Section section;
  Expect(section.harness.Run(events) == 1);
  const FakePlatform &seen = section.harness.Platform();

  Expect(IsAt(seen, nodes.pieces.at(3), 1280, 800, 1280, 800));
  const auto box = LastFor<app::SetBox>(seen, nodes.box).item;
  Expect(box.width == 2560 && box.height == 1600);

  std::string said;
  events = Zoom(2);
  events.push_back(Pointer(nodes, app::BoxPointerKind::kPress, -7, 41,
                           app::BoxButton::kMiddle));
  events.push_back(Pointer(nodes, app::BoxPointerKind::kPress, 21, 41));
  const auto sent = PixelsSent(events, &said);
  Expect(sent == std::vector<Sent>{
                     {.node = nodes.pieces.at(0), .black = {(20 * 160) + 10}}});
  Expect(said == "Pointer: left at 10, 20");

  // A run uses up its events, so these are made again.
  events = Zoom(2);
  events.push_back(Pointer(nodes, app::BoxPointerKind::kPress, -7, 41,
                           app::BoxButton::kMiddle));
  Expect(PixelsSent(events, &said).empty());
  Expect(said == "Pointer: middle at -4, 20");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestThePictureIsFourPiecesInATwoWayView();
  TestALeftPressDrawsOnePixelAndSendsOnlyItsPiece();
  TestALeftDragJoinsItsPlacesAndANewPressDoesNot();
  TestAnotherButtonChangesOnlyTheCaption();
  TestTheSelectZoomsThePicture();
  return check_status();
}
