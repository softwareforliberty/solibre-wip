// Covers: basic-widgets R3, R4, R11, R14
//
// What the worker lays out and draws of a group box: its title, its bordered
// box and its content.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../loopback_platform.h"
#include "../replaced_worker.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/group_box.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are the spec's Looks.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::Colour;
using solibre::display::Layout;
using solibre::display::RectF;
using solibre::display::ResolveColour;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::display::testing::Image;
using solibre::display::testing::Rgb;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::GroupBox;
using solibre::toolkit::Label;
using solibre::toolkit::Window;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::GiveTheWorker;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
using solibre::toolkit::testing::ParentOf;
using solibre::toolkit::testing::SentToANewWorker;
using solibre::toolkit::testing::StageOptions;
using solibre::toolkit::testing::TextNode;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 320, .height = 240};

StageOptions Options() {
  return {.scale = 1,
          .desktop = false,
          .bundle = "",
          .screen_width = 1280,
          .screen_height = 720};
}

// A window of one column, holding a group box titled `title` that takes the
// column's height, with a label of "Inside" in it.
class Rig {
 public:
  explicit Rig(const std::string &title = "Sound") : joined_(Options()) {
    constexpr solibre::toolkit::Size kSize{.width = 320, .height = 240};
    Window &window = joined_.application.CreateWindow("Groups", kSize)->get();
    auto column = std::make_unique<Column>();
    Expect(column->SetAlign(solibre::toolkit::Align::kStretch).has_value());
    root_ = &window.SetContent(std::move(column))->get();
    auto made = GroupBox::Make(title);
    Expect(made.has_value());
    group_ = &root_->Add(std::move(*made))->get();
    Expect(group_->SetGrow(1).has_value());
    content_ = &group_->SetContent(std::make_unique<Label>("Inside"))->get();
  }

  [[nodiscard]] Column &Root() { return *root_; }
  [[nodiscard]] GroupBox &Group() { return *group_; }
  [[nodiscard]] Joined &Join() { return joined_; }

  void Finish() {
    Expect(joined_.Run() == 1);
    Expect(joined_.loop->Rejected().empty());
  }

  // The worker's layout of the window as the app last sent it.
  [[nodiscard]] Layout Laid() {
    return joined_.stage.Laid(joined_.loop->Mirror().Committed(kWindow)->tree,
                              kWindowSize);
  }

 private:
  Joined joined_;
  Column *root_ = nullptr;
  GroupBox *group_ = nullptr;
  Label *content_ = nullptr;
};

// The boxes of the group: the whole, its title's text, its bordered box and
// the content in it.
struct Boxes {
  RectF group;
  RectF title;
  RectF frame;
  RectF content;
};

Boxes BoxesOf(Rig &rig, const std::string &title = "Sound") {
  const Loopback &loop = *rig.Join().loop;
  const Layout layout = rig.Laid();
  const std::uint32_t text = TextNode(loop, title);
  const std::uint32_t content = TextNode(loop, "Inside");
  return {.group = BoxOf(layout, CoreAccess::StateOf(rig.Group()).Id()),
          .title = BoxOf(layout, text),
          .frame = BoxOf(layout, ParentOf(loop, content)),
          .content = BoxOf(layout, content)};
}

// Looks: the title, and 8 below it the box, which takes the height left.
void TestTheBoxSitsEightBelowTheTitleAndTakesTheHeightLeft() {
  Rig rig;
  rig.Finish();

  const Boxes boxes = BoxesOf(rig);
  Expect(boxes.group.height == kWindowSize.height);
  Expect(boxes.title.y == boxes.group.y);
  Expect(boxes.frame.y == boxes.title.y + boxes.title.height + 8);
  Expect(boxes.frame.y + boxes.frame.height ==
         boxes.group.y + boxes.group.height);
}

// Looks: a padding of 12, and the content as wide as the room inside it.
void TestTheContentSitsTwelveInsideTheBoxAndTakesItsWidth() {
  Rig rig;
  rig.Finish();

  const Boxes boxes = BoxesOf(rig);
  Expect(boxes.content.x == boxes.frame.x + 12);
  Expect(boxes.content.y == boxes.frame.y + 12);
  Expect(boxes.frame.width == boxes.group.width);
  Expect(boxes.content.width == boxes.frame.width - 24);
}

// The group as the worker draws it, with what it takes to read the pixels.
struct Drawing {
  Image image;
  Boxes boxes;
  // The window's color, and the theme's border.
  std::uint32_t background = 0;
  std::uint32_t border = 0;
};

// Whether the two images differ at any pixel in `box`.
bool DiffersIn(const Image &one, const Image &other, const RectF &box) {
  const int right = static_cast<int>(box.x + box.width);
  const int bottom = static_cast<int>(box.y + box.height);
  for (int y = static_cast<int>(box.y); y < bottom; ++y) {
    for (int x = static_cast<int>(box.x); x < right; ++x) {
      if (one.At(x, y) != other.At(x, y)) {
        return true;
      }
    }
  }
  return false;
}

Drawing Drawn(Variant variant, bool enabled = true) {
  Rig rig;
  Expect(rig.Root().SetEnabled(enabled).has_value());
  rig.Finish();
  Image image = rig.Join().stage.Drawn(
      rig.Join().loop->Mirror().Committed(kWindow)->tree, kWindowSize, variant);
  const std::uint32_t background = image.At(image.width - 1, 0);
  const Colour border =
      ResolveColour(rig.Join().stage.ThemeOf(), variant, "card.border");
  return {.image = std::move(image),
          .boxes = BoxesOf(rig),
          .background = background,
          .border = Rgb(border.red, border.green, border.blue)};
}

// Looks: a border of 1 unit in card.border, corners of card.radius and no
// fill.
void TestTheBoxHasABorderAndRoundedCornersAndNoFill() {
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const Drawing drawing = Drawn(variant);
    const RectF &frame = drawing.boxes.frame;
    const int left = static_cast<int>(frame.x);
    const int top = static_cast<int>(frame.y);
    const int middle = static_cast<int>(frame.y + (frame.height / 2));

    Expect(drawing.image.At(left, middle) == drawing.border);
    Expect(drawing.image.At(left + 1, middle) == drawing.background);
    Expect(drawing.image.At(left, top) == drawing.background);
  }
}

// R11: the title is one line, which ends in an ellipsis when the group is
// narrower than it.
void TestATitleTooLongForTheGroupIsOneLineEndingInAnEllipsis() {
  const std::string title(200, 'W');
  Rig shorter;
  shorter.Finish();
  Rig rig(title);
  rig.Finish();

  const Boxes boxes = BoxesOf(rig, title);
  Expect(boxes.title.width <= boxes.group.width);
  Expect(boxes.title.height == BoxesOf(shorter).title.height);
  bool ellipsis = false;
  for (const auto &message : rig.Join().loop->Sent()) {
    const auto *text = std::get_if<app::SetText>(&message);
    ellipsis = ellipsis || (text != nullptr && text->text == title &&
                            text->overflow == app::Overflow::kEllipsis);
  }
  Expect(ellipsis);
}

// R4, R14: disabled, the title and the content dim, and the border stays.
void TestADisabledGroupDimsItsTitleAndContentAndKeepsItsBorder() {
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const Drawing enabled = Drawn(variant);
    const Drawing disabled = Drawn(variant, false);
    const RectF &title = enabled.boxes.title;
    const RectF &content = enabled.boxes.content;
    const int left = static_cast<int>(enabled.boxes.frame.x);
    const int middle = static_cast<int>(enabled.boxes.frame.y +
                                        (enabled.boxes.frame.height / 2));

    Expect(DiffersIn(disabled.image, enabled.image, title));
    Expect(DiffersIn(disabled.image, enabled.image, content));
    Expect(disabled.image.At(left, middle) == disabled.border);
  }
}

// R3, R4: a new worker shows the same group, disabled as it was.
void TestAReplacedWorkerShowsTheSameGroup() {
  Harness harness;
  auto made = GroupBox::Make("Sound");
  Expect(made.has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(*made));
  Expect(placed.has_value());
  GroupBox &group = placed->get();
  Expect(group.SetContent(std::make_unique<Label>("Inside")).has_value());
  Expect(group.SetEnabled(false).has_value());
  const auto replayed = SentToANewWorker(harness);
  Joined fresh(Options());

  GiveTheWorker(replayed, fresh);

  const Layout layout = fresh.stage.Laid(
      fresh.loop->Mirror().Committed(kWindow)->tree, kWindowSize);
  std::uint32_t title = 0;
  std::uint32_t inside = 0;
  bool disabled = false;
  for (const auto &message : replayed) {
    if (const auto *text = std::get_if<app::SetText>(&message)) {
      title = text->text == "Sound" ? text->node : title;
      inside = text->text == "Inside" ? text->node : inside;
    }
    const auto *box = std::get_if<app::SetBox>(&message);
    disabled = disabled || (box != nullptr && box->node == 1 &&
                            box->item.label == "Sound" && !box->item.enabled);
  }
  Expect(BoxOf(layout, title).height > 0);
  Expect(BoxOf(layout, inside).y ==
         BoxOf(layout, title).y + BoxOf(layout, title).height + 8 + 12);
  Expect(disabled);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheBoxSitsEightBelowTheTitleAndTakesTheHeightLeft();
  TestTheContentSitsTwelveInsideTheBoxAndTakesItsWidth();
  TestTheBoxHasABorderAndRoundedCornersAndNoFill();
  TestATitleTooLongForTheGroupIsOneLineEndingInAnEllipsis();
  TestADisabledGroupDimsItsTitleAndContentAndKeepsItsBorder();
  TestAReplacedWorkerShowsTheSameGroup();
  return check_status();
}
