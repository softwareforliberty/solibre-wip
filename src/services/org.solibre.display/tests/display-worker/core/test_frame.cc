// Covers: toolkit-demo R11, R14, R15, R20, R24, R28, R29, R33, R43, R68, R38,
// R40, R42, R72; files-app R42
//
// A window resolved into the frame that is drawn and diffed: boxes in device
// pixels with each edge rounded to the nearest pixel, clips, opacity, offsets
// in both forms, text laid out once and shared, a node outside its clip not
// drawn, the frame's storage reused, the damage of one frame against the
// last, and the saturating conversion that keeps a very large layout from
// overflowing.
#include "core/frame.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/focus.h"
#include "core/layout.h"
#include "core/motion.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "rule_unicode.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"

// The numbers are the cases' boxes and scales.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::Diff;
using solibre::display::FrameInputs;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::Layout;
using solibre::display::PixelRect;
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::SceneTrees;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::FixedWindow;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
// jscpd:ignore-end

// A window 1 of 200 by 100, its tree, and the frame resolved from it at a
// scale.
class Scene {
 public:
  explicit Scene(double scale = 1)
      : trees_(scale),
        shaper_(scale),
        layouter_(shaper_, unicode_, scale),
        theme_(SampleTheme()) {
    Expect(trees_.Apply(FixedWindow(200, 100)).has_value());
  }

  // A box (node 0 is the root) at its place, with the fill and opacity.
  void Box(std::uint32_t node, std::uint32_t parent, int x, int y, int w, int h,
           const std::string &fill = "", std::uint8_t opacity = 255,
           bool clip = false, bool enabled = true) {
    if (node != 0 && !added_.contains(node)) {
      Add(node, parent, NodeKind::kBox);
    }
    auto box = Placed<app::SetBox>(node, x, y, w, h);
    box.item.opacity = opacity;
    box.item.enabled = enabled;
    box.container.fill = fill;
    box.container.clip = clip;
    Expect(trees_.Apply(box).has_value());
  }

  void Add(std::uint32_t node, std::uint32_t parent, NodeKind kind,
           std::uint32_t row = 0) {
    Expect(trees_
               .Apply(app::NodeAdd{.window = 1,
                                   .node = node,
                                   .parent = parent,
                                   .kind = kind,
                                   .row = row,
                                   .before = 0})
               .has_value());
    added_.insert(node);
  }

  void Text(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
            int h, const std::string &text) {
    Add(node, parent, NodeKind::kText);
    auto set = Placed<app::SetText>(node, x, y, w, h);
    set.text = text;
    set.colour = "button.text";
    Expect(trees_.Apply(set).has_value());
  }

  // A button of the fill role "button.fill", its text role "button.text".
  void Button(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
              int h, bool enabled = true) {
    if (!added_.contains(node)) {
      Add(node, parent, NodeKind::kButton);
    }
    auto button = Placed<app::SetButton>(node, x, y, w, h);
    button.container.fill = "button.fill";
    button.container.radius = "button.radius";
    button.item.enabled = enabled;
    Expect(trees_.Apply(button).has_value());
  }

  // A divider 1 by 100 at (x, 0) of the box `pane`, set to `width` within 20
  // and 120.
  void Divider(std::uint32_t node, std::uint32_t parent, int x,
               std::uint32_t pane, int width, bool enabled = true) {
    if (!added_.contains(node)) {
      Add(node, parent, NodeKind::kDivider);
    }
    auto divider = Placed<app::SetDivider>(node, x, 0, 1, 100);
    divider.pane = pane;
    divider.width = width;
    divider.min = 20;
    divider.max = 120;
    divider.item.enabled = enabled;
    Expect(trees_.Apply(divider).has_value());
  }

  // A checkbox or a radio option of 100 by 20 at (x, y), in the state.
  void Choice(std::uint32_t node, std::uint32_t parent, int y,
              app::ChoiceShape shape, app::ChoiceState state,
              bool enabled = true, bool focus_ring = true) {
    if (!added_.contains(node)) {
      Add(node, parent, NodeKind::kChoice);
    }
    auto choice = Placed<app::SetChoice>(node, 0, y, 100, 20);
    choice.shape = shape;
    choice.state = state;
    choice.item.enabled = enabled;
    choice.item.focus_ring = focus_ring;
    Expect(trees_.Apply(choice).has_value());
  }

  // A field of the fill role "field.fill" and the border "field.border".
  void Field(std::uint32_t node, std::uint32_t parent, int x, int y, int w,
             int h, bool enabled = true, bool first_focus = true) {
    if (!added_.contains(node)) {
      Add(node, parent, NodeKind::kField);
    }
    auto field = Placed<app::SetField>(node, x, y, w, h);
    field.container.fill = "field.fill";
    field.container.border = "field.border";
    field.container.border_width = 1;
    field.max_length = 10;
    field.item.enabled = enabled;
    field.first_focus = first_focus;
    Expect(trees_.Apply(field).has_value());
  }

  // A field of text, 100 by 30 at (20, 10), and what its editor shows from now
  // on, which is none until it is told.
  void TextField(const std::string &text, bool enabled = true) {
    if (!added_.contains(1)) {
      Add(1, 0, NodeKind::kField);
    }
    auto field = Placed<app::SetField>(1, 20, 10, 100, 30);
    field.container.fill = "field.fill";
    field.colour = "text.body";
    field.text = text;
    field.max_length = 50;
    field.item.enabled = enabled;
    Expect(trees_.Apply(field).has_value());
  }

  void Shows(solibre::display::FieldsOf f) { fields_ = std::move(f); }

  // Where the scrolls and lists show their content from now on.
  void Scrolls(solibre::display::ScrollsOf f) { scrolls_ = std::move(f); }

  // The states the controls are in from now on.
  void States(solibre::display::StatesOf f) { states_ = std::move(f); }

  // What the text areas show from now on.
  void ShowsAreas(solibre::display::AreasOf f) { areas_ = std::move(f); }

  // The layouter the scene lays its text with, which a case lays lines with.
  [[nodiscard]] TextLayouter &Layouter() { return layouter_; }

  // The committed tree resolved at `now`, its states' colours moved by the
  // animator this scene keeps.
  [[nodiscard]] ResolvedFrame ResolvedAt(std::int64_t now) {
    ResolvedFrame frame;
    ResolveInto(frame, Variant::kLight, &motion_, now);
    return frame;
  }

  [[nodiscard]] SceneTrees &Trees() { return trees_; }
  [[nodiscard]] FakeShaper &Shaper() { return shaper_; }

  // The committed tree laid out and resolved into `frame`.
  void Resolve(ResolvedFrame &frame, Variant variant = Variant::kLight) {
    ResolveInto(frame, variant, nullptr, 0);
  }

  [[nodiscard]] ResolvedFrame Resolved(Variant variant = Variant::kLight) {
    ResolvedFrame frame;
    Resolve(frame, variant);
    return frame;
  }

 private:
  // The committed tree laid out and resolved into `frame`, with `motion`'s
  // animations at `now` when there is one.
  void ResolveInto(ResolvedFrame &frame, Variant variant,
                   solibre::display::Animator *motion, std::int64_t now) {
    (void)trees_.Commit();
    const auto &tree = trees_.Committed(1)->tree;
    layout_ =
        solibre::display::LayOut(tree,
                                 {.width = static_cast<double>(tree.Width()),
                                  .height = static_cast<double>(tree.Height())},
                                 theme_, layouter_);
    solibre::display::ResolveFrame(FrameInputs{.tree = &tree,
                                               .layout = &layout_,
                                               .theme = &theme_,
                                               .variant = variant,
                                               .text = &layouter_,
                                               .motion = motion,
                                               .now = now,
                                               .states = &states_,
                                               .fields = &fields_,
                                               .scrolls = &scrolls_,
                                               .areas = &areas_},
                                   frame);
  }

  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Layout layout_;
  solibre::display::Animator motion_;
  solibre::display::StatesOf states_;
  solibre::display::FieldsOf fields_;
  solibre::display::ScrollsOf scrolls_;
  solibre::display::AreasOf areas_;
  std::set<std::uint32_t> added_;
};

const ResolvedNode &Node(const ResolvedFrame &frame, std::uint32_t id) {
  static const ResolvedNode kNone{};
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == id) {
      return node;
    }
  }
  return kNone;
}

bool Is(const PixelRect &rect, PixelRect want) { return rect == want; }

void TestEveryNodeIsInTreeOrderWithItsBufferAndBackground() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 10, 10);
  scene.Box(3, 1, 0, 0, 5, 5);
  scene.Box(2, 0, 0, 0, 10, 10);
  const ResolvedFrame frame = scene.Resolved();
  Expect(frame.content ==
         (PixelRect{.x = 0, .y = 0, .width = 200, .height = 100}));
  Expect(frame.background.alpha == 255);
  Expect(frame.nodes.size() == 4);
  Expect(frame.nodes.at(0).id == 0);
  Expect(frame.nodes.at(1).id == 1);
  Expect(frame.nodes.at(2).id == 3);
  Expect(frame.nodes.at(2).parent == 1);
  Expect(frame.nodes.at(3).id == 2);
  Expect(frame.nodes.at(3).parent == 0);
}

// Covers: toolkit-showcase R4
void TestEveryNodeBelowABoxWithAFocusStopNamesTheStop() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 50);
  scene.Button(2, 1, 0, 0, 20, 20);
  scene.Box(3, 1, 30, 0, 50, 20);
  scene.Button(4, 3, 0, 0, 20, 20);
  scene.Button(5, 0, 0, 60, 20, 20);
  auto box = Placed<app::SetBox>(1, 0, 0, 100, 50);
  box.focus_stop = 4;
  Expect(scene.Trees().Apply(box).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).tab_stop == 4);
  Expect(Node(frame, 3).tab_stop == 4);
  Expect(Node(frame, 4).tab_stop == 4);
  Expect(Node(frame, 5).tab_stop == -1);
}

// Covers: toolkit-showcase R22, R23: a choice names its shape and state, and a
// radio group has one Tab stop, its option that is on, or the first enabled
// one when none is; a checkbox is its own.
void TestARadioGroupHasOneTabStopItsOptionThatIsOn() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100);
  scene.Choice(2, 1, 0, app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  scene.Choice(3, 1, 20, app::ChoiceShape::kRadio, app::ChoiceState::kOn);
  scene.Choice(4, 1, 40, app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  scene.Choice(5, 1, 60, app::ChoiceShape::kBox, app::ChoiceState::kMixed);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 3).choice_state == app::ChoiceState::kOn);
  Expect(Node(frame, 3).choice_shape == app::ChoiceShape::kRadio);
  Expect(Node(frame, 5).choice_state == app::ChoiceState::kMixed);
  Expect(Node(frame, 5).choice_shape == app::ChoiceShape::kBox);
  Expect(Node(frame, 2).tab_stop == 3);
  Expect(Node(frame, 3).tab_stop == 3);
  Expect(Node(frame, 4).tab_stop == 3);
  Expect(Node(frame, 5).tab_stop == -1);
}

// Covers: toolkit-showcase R23: with no option on, the group's stop is its
// first enabled option.
void TestARadioGroupWithNoOptionOnStopsAtTheFirstEnabledOne() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100);
  scene.Choice(2, 1, 0, app::ChoiceShape::kRadio, app::ChoiceState::kOff,
               false);
  scene.Choice(3, 1, 20, app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  scene.Choice(4, 1, 40, app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).tab_stop == 3);
  Expect(Node(frame, 3).tab_stop == 3);
  Expect(Node(frame, 4).tab_stop == 3);
}

using solibre::display::ColourRole;
using solibre::display::ControlStates;
using solibre::display::testing::SampleColour;

Colour Light(ColourRole role) { return SampleColour(role, Variant::kLight); }

// The states of controls that are each focused, and in no other state.
ControlStates EachIsFocused(std::uint32_t /*id*/) {
  return ControlStates{
      .disabled = false, .pressed = false, .hover = false, .focus = true};
}

// The frame's node 2, a choice in the state at (0, 0) of 100 by 20 under a box,
// resolved with the control states the case gives it.
ResolvedFrame OneChoice(app::ChoiceShape shape, app::ChoiceState state,
                        bool enabled = true,
                        solibre::display::StatesOf states = {},
                        double scale = 1, bool focus_ring = true) {
  Scene scene(scale);
  scene.Box(1, 0, 0, 0, 100, 100);
  scene.Choice(2, 1, 0, shape, state, enabled, focus_ring);
  scene.States(std::move(states));
  return scene.Resolved();
}

// Covers: toolkit-showcase R22, R23: a choice's mark box is its leading 16 by
// 16 units, centered on its height, with corners of 4 units for a box and 8
// for a radio option, a unit being a device pixel at scale 1.
void TestAChoicesMarkBoxIsItsLeading16UnitsCenteredOnItsHeight() {
  const ResolvedFrame box =
      OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff);
  Expect(
      Is(Node(box, 2).choice_box, {.x = 0, .y = 2, .width = 16, .height = 16}));
  Expect(Node(box, 2).choice_radius == 4);
  Expect(Node(box, 2).choice_unit == 1);
  const ResolvedFrame radio =
      OneChoice(app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  Expect(Node(radio, 2).choice_radius == 8);
  const ResolvedFrame twice =
      OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff, true, {}, 2);
  Expect(Is(Node(twice, 2).choice_box,
            {.x = 0, .y = 4, .width = 32, .height = 32}));
  Expect(Node(twice, 2).choice_radius == 8);
  Expect(Node(twice, 2).choice_unit == 2);
}

// Covers: toolkit-showcase R22: an unchecked box is the control's white with a
// border; a checked one fills and borders in the accent with a check in
// `on-accent`; a mixed one shows a dash; its own box has no fill.
void TestACheckboxFillsAndBordersByItsState() {
  const ResolvedNode off =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff), 2);
  Expect(off.choice_fill == Light(ColourRole::kChoiceFill));
  Expect(off.choice_border == Light(ColourRole::kChoiceBorder));
  Expect(off.choice_mark == ResolvedNode::ChoiceMark::kNone);
  Expect(off.fill.alpha == 0);
  const ResolvedNode on =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOn), 2);
  Expect(on.choice_fill == Light(ColourRole::kChoiceFillOn));
  Expect(on.choice_border == Light(ColourRole::kChoiceFillOn));
  Expect(on.choice_mark_colour == Light(ColourRole::kChoiceMark));
  Expect(on.choice_mark == ResolvedNode::ChoiceMark::kCheck);
  Expect(on.fill.alpha == 0);
  const ResolvedNode mixed =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kMixed), 2);
  Expect(mixed.choice_mark == ResolvedNode::ChoiceMark::kDash);
}

// Covers: toolkit-showcase R23: a selected radio option keeps its white and
// shows an accent dot and an accent border; an unselected one shows none.
void TestARadioOptionKeepsItsWhiteAndShowsAnAccentDot() {
  const ResolvedNode on =
      Node(OneChoice(app::ChoiceShape::kRadio, app::ChoiceState::kOn), 2);
  Expect(on.choice_fill == Light(ColourRole::kChoiceFill));
  Expect(on.choice_border == Light(ColourRole::kChoiceFillOn));
  Expect(on.choice_mark_colour == Light(ColourRole::kChoiceFillOn));
  Expect(on.choice_mark == ResolvedNode::ChoiceMark::kDot);
  const ResolvedNode off =
      Node(OneChoice(app::ChoiceShape::kRadio, app::ChoiceState::kOff), 2);
  Expect(off.choice_border == Light(ColourRole::kChoiceBorder));
  Expect(off.choice_mark == ResolvedNode::ChoiceMark::kNone);
}

// Covers: toolkit-showcase R22, R23: hovered and pressed, a checked box takes
// the accent's hover and pressed colors.
void TestACheckedBoxFollowsItsHoverAndPressedStates() {
  const auto fill = [](ControlStates states) {
    return Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOn, true,
                          [states](std::uint32_t) { return states; }),
                2)
        .choice_fill;
  };
  Expect(fill({.disabled = false,
               .pressed = false,
               .hover = true,
               .focus = false}) == Light(ColourRole::kChoiceFillOnHover));
  Expect(fill({.disabled = false,
               .pressed = true,
               .hover = true,
               .focus = false}) == Light(ColourRole::kChoiceFillOnPressed));
}

// Covers: toolkit-polish R12, toolkit-showcase R22, R23, Stock widgets: a
// disabled choice has no fill but keeps its border; a disabled checked box
// fills `disabled` with its check in `panel`; a disabled selected radio option
// shows its dot and border in `disabled`.
void TestDisabledChoicesDrawNoFillAndKeepTheirBorder() {
  const ResolvedNode off =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff, false), 2);
  Expect(off.choice_fill == Light(ColourRole::kChoiceFillDisabled));
  // Toolkit-polish R12: the border of a disabled choice has a role of its own.
  Expect(off.choice_border == Light(ColourRole::kChoiceBorderDisabled));
  const ResolvedNode on =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOn, false), 2);
  Expect(on.choice_fill == Light(ColourRole::kChoiceFillOnDisabled));
  Expect(on.choice_mark_colour == Light(ColourRole::kChoiceMarkDisabled));
  const ResolvedNode radio = Node(
      OneChoice(app::ChoiceShape::kRadio, app::ChoiceState::kOn, false), 2);
  Expect(radio.choice_fill == Light(ColourRole::kChoiceFillDisabled));
  Expect(radio.choice_border == Light(ColourRole::kChoiceFillOnDisabled));
  Expect(radio.choice_mark_colour == Light(ColourRole::kChoiceFillOnDisabled));
  Expect(radio.choice_mark == ResolvedNode::ChoiceMark::kDot);
}

// Covers: toolkit-showcase R22, R23, Stock widgets: a focused choice's ring
// goes round its mark box, 2 units out, in the mark's corners and the focus
// color, not round its text.
void TestAFocusedChoicesRingGoesRoundItsMarkBox() {
  const ResolvedNode node =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff, true,
                     [](std::uint32_t) {
                       return ControlStates{.disabled = false,
                                            .pressed = false,
                                            .hover = false,
                                            .focus = true};
                     }),
           2);
  // The ring is cut to the window's left edge, the clip.
  Expect(Is(node.ring, {.x = 0, .y = 0, .width = 18, .height = 20}));
  Expect(node.ring_radius == 6);
  Expect(node.ring_colour == Light(ColourRole::kFocusRing));
}

// Covers: toolkit-polish R2, R4: a node is enabled in the window when it and
// every node above it are, so a control in a disabled container is disabled
// whatever its own setting, and enabling the container gives back its own.
void TestANodeIsEnabledInTheWindowWhenItAndEveryNodeAboveItAre() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, false);
  scene.Box(2, 1, 0, 0, 100, 100);
  scene.Button(3, 2, 0, 0, 30, 20);
  scene.Button(4, 2, 40, 0, 30, 20, false);
  scene.Box(5, 0, 100, 0, 50, 50);
  scene.Button(6, 5, 0, 0, 30, 20);
  const ResolvedFrame disabled = scene.Resolved();
  Expect(!Node(disabled, 1).enabled && !Node(disabled, 2).enabled);
  Expect(!Node(disabled, 3).enabled && !Node(disabled, 4).enabled);
  Expect(Node(disabled, 5).enabled && Node(disabled, 6).enabled);

  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, true);
  const ResolvedFrame enabled = scene.Resolved();
  Expect(Node(enabled, 3).enabled);
  // The button the app disabled itself stays disabled.
  Expect(!Node(enabled, 4).enabled);
}

// Covers: toolkit-polish R2: a control in a disabled container draws its
// disabled look.
void TestAControlInADisabledContainerDrawsItsDisabledLook() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, false);
  scene.Button(2, 1, 0, 0, 30, 20);
  scene.Box(3, 0, 100, 0, 100, 100);
  scene.Button(4, 3, 0, 0, 30, 20);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).fill != Node(frame, 4).fill);
  Expect(Node(frame, 2).fill == Light(ColourRole::kButtonFillDisabled));
}

// Covers: toolkit-polish R2: a button in a disabled box, hovered and pressed,
// draws the plain disabled fill, as it does with no state held.
void TestADisabledContainersControlDrawsNoHoverOrPressedLook() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, false);
  scene.Button(2, 1, 0, 0, 30, 20);
  scene.States([](solibre::display::NodeId) {
    return ControlStates{
        .disabled = false, .pressed = true, .hover = true, .focus = false};
  });
  Expect(Node(scene.Resolved(), 2).fill ==
         Light(ColourRole::kButtonFillDisabled));
}

// Covers: toolkit-polish R2, spreadsheet R34: a grid in a disabled box takes
// no first focus, so a field outside it does, and an enabled grid still does.
void TestAGridInADisabledBoxTakesNoFirstFocus() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, false);
  scene.Field(3, 0, 100, 0, 80, 30);
  scene.Add(2, 1, NodeKind::kGrid);
  auto grid = Placed<app::SetGrid>(2, 0, 0, 80, 80);
  grid.rows = 10;
  grid.columns = 3;
  grid.linked_field = 3;
  Expect(scene.Trees().Apply(grid).has_value());
  Expect(solibre::display::FirstField(scene.Resolved()) == 3);

  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, true);
  Expect(solibre::display::FirstField(scene.Resolved()) == 2);
}

// jscpd:ignore-start (a test names what it sets up)
// Covers: grid-cell-editor R3: a grid's field child, its cell editor, is hidden
// while the worker has no place for the grid, as it is while no edit is open.
void TestAGridWithNoPlaceHidesItsCellEditor() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, true);
  scene.Field(4, 0, 100, 0, 80, 30);
  scene.Add(2, 1, NodeKind::kGrid);
  auto grid = Placed<app::SetGrid>(2, 0, 0, 80, 80);
  grid.rows = 10;
  grid.columns = 3;
  grid.linked_field = 4;
  Expect(scene.Trees().Apply(grid).has_value());
  scene.Add(3, 2, NodeKind::kField);
  Expect(
      scene.Trees().Apply(Placed<app::SetField>(3, 0, 0, 40, 20)).has_value());

  const ResolvedFrame frame = scene.Resolved();

  Expect(Node(frame, 3).hidden && Node(frame, 3).visible.Empty());
}

// jscpd:ignore-end

// The colour of a text of `colour` in a box that is enabled or not.
Colour TextColourIn(const std::string &colour, bool enabled) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, enabled);
  scene.Text(2, 1, 0, 0, 30, 10, "x");
  auto set = Placed<app::SetText>(2, 0, 0, 30, 10);
  set.text = "x";
  set.colour = colour;
  Expect(scene.Trees().Apply(set).has_value());
  const ResolvedFrame frame = scene.Resolved();
  return Node(frame, 2).colour;
}

// Covers: toolkit-polish R6, R11: a text disabled through its box draws in the
// disabled variant of its role, and in the body text's when the role, a token
// or `#rrggbb` has none.
void TestADisabledTextDrawsInTheSharedDisabledColour() {
  Expect(TextColourIn("text.body", false) ==
         Light(ColourRole::kTextBodyDisabled));
  Expect(TextColourIn("text.secondary", false) ==
         Light(ColourRole::kTextSecondaryDisabled));
  Expect(TextColourIn("text.title", false) ==
         Light(ColourRole::kTextTitleDisabled));
  Expect(TextColourIn("accent", false) == Light(ColourRole::kTextBodyDisabled));
  Expect(TextColourIn("#336699", false) ==
         Light(ColourRole::kTextBodyDisabled));
}

// Links the text 3 to `control`.
void LinkText(Scene &scene, std::uint32_t control) {
  auto set = Placed<app::SetText>(3, 40, 0, 30, 10);
  set.text = "Name";
  set.colour = "text.body";
  set.label_for = static_cast<std::int32_t>(control);
  Expect(scene.Trees().Apply(set).has_value());
}

// Covers: toolkit-polish R16, R17: a linked text names its control while both
// are enabled in the window, and any other text names none.
void TestALinkedTextNamesItsControlWhileBothAreEnabled() {
  Scene scene;
  scene.Button(2, 0, 0, 0, 30, 20);
  scene.Text(3, 0, 40, 0, 30, 10, "Name");
  Expect(Node(scene.Resolved(), 3).label_for == -1);
  LinkText(scene, 2);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 3).label_for == 2);
  Expect(Node(frame, 2).label_for == -1);
}

// Covers: toolkit-polish R16: a linked text is disabled while its control is
// disabled, itself or through an ancestor, and names none then.
void TestALinkedTextIsDisabledWithItsControl() {
  Scene scene;
  scene.Button(2, 0, 0, 0, 30, 20);
  scene.Text(3, 0, 40, 0, 30, 10, "Name");
  LinkText(scene, 2);
  Expect(Node(scene.Resolved(), 3).colour == Light(ColourRole::kTextBody));

  scene.Button(2, 0, 0, 0, 30, 20, false);
  const ResolvedFrame own = scene.Resolved();
  Expect(Node(own, 3).colour == Light(ColourRole::kTextBodyDisabled));
  Expect(Node(own, 3).label_for == -1);

  Scene nested;
  nested.Box(4, 0, 0, 0, 100, 20, "", 255, false, false);
  nested.Button(2, 4, 0, 0, 30, 20);
  nested.Text(3, 0, 40, 30, 30, 10, "Name");
  LinkText(nested, 2);
  const ResolvedFrame through = nested.Resolved();
  Expect(Node(through, 3).colour == Light(ColourRole::kTextBodyDisabled));
  Expect(Node(through, 3).label_for == -1);
}

// Covers: toolkit-polish R16, R17: a linked text disabled through its own
// ancestors draws disabled and takes no click.
void TestALinkedTextInADisabledBoxIsDisabled() {
  Scene scene;
  scene.Button(2, 0, 0, 0, 30, 20);
  scene.Box(4, 0, 40, 0, 50, 20, "", 255, false, false);
  scene.Text(3, 4, 0, 0, 30, 10, "Name");
  LinkText(scene, 2);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 3).colour == Light(ColourRole::kTextBodyDisabled));
  Expect(Node(frame, 3).label_for == -1);
}

// Covers: toolkit-polish R19, R20: a link to a node that is missing, or to a
// text, names none and is no error.
void TestALinkToNothingOrToATextNamesNone() {
  Scene scene;
  scene.Text(3, 0, 40, 0, 30, 10, "Name");
  scene.Text(5, 0, 40, 20, 30, 10, "Other");
  LinkText(scene, 9);
  Expect(Node(scene.Resolved(), 3).label_for == -1);
  LinkText(scene, 5);
  Expect(Node(scene.Resolved(), 3).label_for == -1);
}

// Covers: toolkit-polish R14: a disabled button whose fill is the destructive
// fill, and its text, draw their disabled roles, which the theme maps as the
// plain button's.
void TestADisabledDestructiveButtonDrawsItsDisabledLook() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20, false);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  auto button = Placed<app::SetButton>(1, 10, 10, 40, 20);
  button.container.fill = "button.destructive.fill";
  button.item.enabled = false;
  Expect(scene.Trees().Apply(button).has_value());
  auto text = Placed<app::SetText>(2, 0, 0, 30, 10);
  text.text = "ok";
  text.colour = "button.destructive.text";
  Expect(scene.Trees().Apply(text).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).fill ==
         Light(ColourRole::kButtonDestructiveFillDisabled));
  Expect(Node(frame, 2).colour ==
         Light(ColourRole::kButtonDestructiveTextDisabled));
}

// Covers: toolkit-polish R9: the text of a choice disabled through its group
// draws in the shared disabled color, as the text of one disabled itself.
void TestTheTextOfAChoiceInADisabledGroupIsDisabled() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, false);
  scene.Choice(2, 1, 0, app::ChoiceShape::kBox, app::ChoiceState::kOff);
  scene.Text(3, 2, 20, 0, 30, 10, "tick");
  auto text = Placed<app::SetText>(3, 20, 0, 30, 10);
  text.text = "tick";
  text.colour = "text.body";
  Expect(scene.Trees().Apply(text).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 3).colour == Light(ColourRole::kTextBodyDisabled));
}

// A Switch-shaped row, a track and its text, in a row that is `own` enabled,
// inside an outer box that is `outer` enabled: the text's color.
Colour SwitchTextColour(bool own, bool outer) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, outer);
  scene.Box(2, 1, 0, 0, 150, 20, "", 255, false, own);
  scene.Box(3, 2, 0, 0, 30, 20, "field.fill");
  scene.Text(4, 2, 40, 0, 30, 10, "Wi-Fi");
  auto text = Placed<app::SetText>(4, 40, 0, 30, 10);
  text.text = "Wi-Fi";
  text.colour = "text.body";
  Expect(scene.Trees().Apply(text).has_value());
  return Node(scene.Resolved(), 4).colour;
}

// Covers: toolkit-polish R8: a Switch's text draws in the shared disabled color
// when the Switch is disabled itself or through a box, and as before else.
void TestASwitchsTextDimsWhenItIsDisabled() {
  Expect(SwitchTextColour(false, true) == Light(ColourRole::kTextBodyDisabled));
  Expect(SwitchTextColour(true, false) == Light(ColourRole::kTextBodyDisabled));
  Expect(SwitchTextColour(true, true) == Light(ColourRole::kTextBody));
}

// The fill of a box of `field.fill`, enabled or not.
Colour BoxFill(bool enabled) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, enabled);
  scene.Box(2, 1, 0, 0, 50, 50, "field.fill");
  return Node(scene.Resolved(), 2).fill;
}

// Covers: toolkit-polish R10: a box's fill draws unchanged when it is disabled
// through an ancestor.
void TestABoxsFillDrawsUnchangedWhenDisabled() {
  Expect(BoxFill(false) == BoxFill(true));
  Expect(BoxFill(true) == Light(ColourRole::kFieldFill));
}

// The border of a box of `field.border`, 1 wide, enabled or not.
Colour BoxBorder(bool enabled) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, enabled);
  scene.Box(2, 1, 0, 0, 50, 50);
  auto box = Placed<app::SetBox>(2, 0, 0, 50, 50);
  box.container.border = "field.border";
  box.container.border_width = 1;
  Expect(scene.Trees().Apply(box).has_value());
  return Node(scene.Resolved(), 2).border;
}

// Covers: toolkit-polish R10: a container's border draws unchanged when it is
// disabled through an ancestor.
void TestAContainersBorderDrawsUnchangedWhenDisabled() {
  Expect(BoxBorder(false) == BoxBorder(true));
  Expect(BoxBorder(true) == Light(ColourRole::kFieldBorder));
}

// A separator's line and a progress bar's bar are boxes of a color: the
// separator's `separator` and the bar's `accent`.
Colour LineFill(const std::string &fill, bool enabled) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, enabled);
  scene.Box(2, 1, 0, 0, 50, 1, fill);
  return Node(scene.Resolved(), 2).fill;
}

// Covers: toolkit-polish R10: a separator's line and a progress bar's bar draw
// unchanged when disabled through an ancestor.
void TestASeparatorAndAProgressBarDrawUnchangedWhenDisabled() {
  Expect(LineFill("separator", false) == LineFill("separator", true));
  Expect(LineFill("separator", true) == Light(ColourRole::kSeparator));
  Expect(LineFill("accent", false) == LineFill("accent", true));
}

// The image node 2, in a box that is `enabled`, as the frame resolves it.
ResolvedNode ImageIn(bool enabled) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 100, 100, "", 255, false, enabled);
  scene.Add(2, 1, NodeKind::kSurface);
  auto surface = Placed<app::SetSurface>(2, 0, 0, 4, 4);
  surface.pixels.bytes = 16;
  surface.pixel_width = 2;
  surface.pixel_height = 2;
  surface.stride = 8;
  Expect(scene.Trees()
             .Apply(std::move(surface),
                    std::make_shared<const std::vector<std::uint32_t>>(4, 7))
             .has_value());
  return Node(scene.Resolved(), 2);
}

// Covers: toolkit-polish R10: an image draws unchanged when disabled through
// an ancestor: its pixels and its opacity are those of an enabled one.
void TestAnImageDrawsUnchangedWhenDisabled() {
  const ResolvedNode off = ImageIn(false);
  const ResolvedNode on = ImageIn(true);
  Expect(off.pixels != nullptr && on.pixels != nullptr);
  Expect(*off.pixels == *on.pixels);
  Expect(off.opacity == on.opacity);
  Expect(off.fill == on.fill);
}

// A field of "abcd" that is `own` enabled, in a box that is `outer` enabled:
// its text's color.
Colour FieldTextColour(bool own, bool outer) {
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, outer);
  scene.Add(2, 1, NodeKind::kField);
  auto field = Placed<app::SetField>(2, 20, 10, 100, 30);
  field.container.fill = "field.fill";
  field.colour = "text.body";
  field.text = "abcd";
  field.max_length = 50;
  field.item.enabled = own;
  Expect(scene.Trees().Apply(field).has_value());
  return Node(scene.Resolved(), 2).colour;
}

// Covers: toolkit-polish R10: a disabled field, which has a disabled fill,
// dims its text too, whether it is disabled itself or through a box.
void TestADisabledFieldDimsItsText() {
  Expect(FieldTextColour(false, true) == Light(ColourRole::kTextBodyDisabled));
  Expect(FieldTextColour(true, false) == Light(ColourRole::kTextBodyDisabled));
  Expect(FieldTextColour(true, true) == Light(ColourRole::kTextBody));
}

// Covers: toolkit-polish R7: a text enabled in its window draws as before.
void TestAnEnabledTextNeverDims() {
  Expect(TextColourIn("text.secondary", true) ==
         Light(ColourRole::kTextSecondary));
  Expect(TextColourIn("#336699", true) ==
         (Colour{.red = 0x33, .green = 0x66, .blue = 0x99, .alpha = 255}));
}

// Covers: toolkit-polish R2: a radio group in a disabled container is no Tab
// stop, as a group of disabled options is none.
void TestARadioGroupInADisabledContainerIsNoTabStop() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100, "", 255, false, false);
  scene.Choice(2, 1, 0, app::ChoiceShape::kRadio, app::ChoiceState::kOn);
  scene.Choice(3, 1, 20, app::ChoiceShape::kRadio, app::ChoiceState::kOff);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).tab_stop == -1);
  Expect(Node(frame, 3).tab_stop == -1);
}

// Covers: toolkit-polish R55: a focused node whose focus ring setting is off
// has no ring, and one whose setting is on has it as before.
void TestAFocusedNodeWithItsRingOffHasNoRing() {
  const auto focused = [](std::uint32_t) {
    return ControlStates{
        .disabled = false, .pressed = false, .hover = false, .focus = true};
  };
  const ResolvedNode off =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff, true,
                     focused, 1, false),
           2);
  Expect(off.ring.Empty());
  const ResolvedNode on =
      Node(OneChoice(app::ChoiceShape::kBox, app::ChoiceState::kOff, true,
                     focused, 1, true),
           2);
  Expect(!on.ring.Empty());
}

// A frame of a box 1 holding a pane 2 and an enabled divider 3 of it, at the
// scale.
ResolvedFrame WithADivider(double scale = 1, bool enabled = true) {
  Scene scene(scale);
  scene.Box(1, 0, 0, 0, 200, 100);
  scene.Box(2, 1, 0, 0, 50, 100);
  scene.Divider(3, 1, 50, 2, 50, enabled);
  return scene.Resolved();
}

// Covers: toolkit-showcase R9, Stock widgets, controls-state-in-app-part-1
// R14: a divider is a 1-unit line in the `separator` color, which takes the
// left button while it is enabled.
void TestADividerIsASeparatorLineThatTakesTheLeftButton() {
  const ResolvedNode divider = Node(WithADivider(), 3);
  Expect(divider.kind == NodeKind::kDivider);
  Expect(Is(divider.device, {.x = 50, .y = 0, .width = 1, .height = 100}));
  Expect(divider.fill == Light(ColourRole::kSeparator));
  Expect(divider.enabled && divider.pointer_buttons == 1);
  const ResolvedNode off = Node(WithADivider(1, false), 3);
  Expect(!off.enabled && off.pointer_buttons == 0);
}

// Covers: toolkit-showcase R9: a divider takes the pointer within 3 units of
// it each side, a unit being a device pixel at scale 1, two at scale 2.
void TestADividersGrabZoneIsThreeUnitsEachSide() {
  Expect(Is(Node(WithADivider(), 3).grab,
            {.x = 47, .y = 0, .width = 7, .height = 100}));
  Expect(Is(Node(WithADivider(2), 3).grab,
            {.x = 94, .y = 0, .width = 14, .height = 200}));
}

// Covers: toolkit-showcase R9: only a frame with a divider says it has one,
// so the pointer scans for none otherwise.
void TestAFrameSaysWhetherItHasADivider() {
  Expect(WithADivider().has_dividers);
  Scene scene;
  scene.Box(1, 0, 0, 0, 200, 100);
  Expect(!scene.Resolved().has_dividers);
}

void TestTouchingBoxesNeitherOverlapNorLeaveAGapAtScaleTwo() {
  Scene scene(2);
  // Three growing boxes of 200/3 units: 133.33, 266.67 and 400 pixels.
  app::SetBox row;
  row.window = 1;
  row.node = 0;
  row.direction = app::Direction::kRow;
  row.align = app::Align::kStretch;
  Expect(scene.Trees().Apply(row).has_value());
  for (std::uint32_t i = 1; i <= 3; ++i) {
    scene.Add(i, 0, NodeKind::kBox);
    app::SetBox box;
    box.window = 1;
    box.node = i;
    box.item.grow = 1;
    box.item.width = 0;
    Expect(scene.Trees().Apply(box).has_value());
  }
  const ResolvedFrame frame = scene.Resolved();
  Expect(
      Is(Node(frame, 1).device, {.x = 0, .y = 0, .width = 133, .height = 200}));
  Expect(Is(Node(frame, 2).device,
            {.x = 133, .y = 0, .width = 134, .height = 200}));
  Expect(Is(Node(frame, 3).device,
            {.x = 267, .y = 0, .width = 133, .height = 200}));
}

void TestEdgesRoundHalvesUp() {
  Scene scene(1.5);
  scene.Box(1, 0, 1, 1, 1, 1);
  scene.Box(2, 0, 3, 3, 1, 1);
  const ResolvedFrame frame = scene.Resolved();
  // 1.5 to 3 rounds to 2 to 3; 4.5 to 6 rounds to 5 to 6.
  Expect(Is(Node(frame, 1).device, {.x = 2, .y = 2, .width = 1, .height = 1}));
  Expect(Is(Node(frame, 2).device, {.x = 5, .y = 5, .width = 1, .height = 1}));
  Expect(frame.content ==
         (PixelRect{.x = 0, .y = 0, .width = 300, .height = 150}));
}

void TestAnOffsetMovesANodeAndItsChildrenAfterLayout() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 50, 50);
  scene.Box(2, 1, 5, 5, 10, 10);
  scene.Box(3, 0, 10, 10, 50, 50);
  auto moved = Placed<app::SetBox>(1, 10, 10, 50, 50);
  moved.item.offset_x = "20";
  moved.item.offset_y = "-5";
  Expect(scene.Trees().Apply(moved).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(
      Is(Node(frame, 1).device, {.x = 30, .y = 5, .width = 50, .height = 50}));
  Expect(
      Is(Node(frame, 2).device, {.x = 35, .y = 10, .width = 10, .height = 10}));
  Expect(
      Is(Node(frame, 3).device, {.x = 10, .y = 10, .width = 50, .height = 50}));
  Expect(Node(frame, 1).box.x == 30);
}

void TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding() {
  Scene scene;
  auto parent = Placed<app::SetBox>(1, 0, 0, 100, 60);
  parent.container.padding_left = "10";
  parent.container.padding_right = "10";
  parent.container.padding_top = "10";
  parent.container.padding_bottom = "10";
  scene.Add(1, 0, NodeKind::kBox);
  Expect(scene.Trees().Apply(parent).has_value());
  scene.Add(2, 1, NodeKind::kBox);
  auto child = Placed<app::SetBox>(2, 0, 0, 10, 10);
  child.item.offset_x = "50%";
  child.item.offset_y = "25%";
  Expect(scene.Trees().Apply(child).has_value());
  const ResolvedFrame frame = scene.Resolved();
  // The inside is 80 by 40: 40 across and 10 down.
  Expect(Node(frame, 2).box.x == 50);
  Expect(Node(frame, 2).box.y == 20);
}

void TestOpacityMultipliesDownAndScalesTheColours() {
  Scene scene;
  scene.Box(1, 0, 0, 0, 50, 50, "#ff0000", 128);
  scene.Box(2, 1, 0, 0, 10, 10, "#00ff00", 128);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).opacity == 128);
  Expect(Node(frame, 1).fill ==
         (Colour{.red = 255, .green = 0, .blue = 0, .alpha = 128}));
  Expect(Node(frame, 2).opacity == 64);
  Expect(Node(frame, 2).fill ==
         (Colour{.red = 0, .green = 255, .blue = 0, .alpha = 64}));
}

void TestAClipCutsTheChildrenToTheBoxAndNotTheBox() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "", 255, true);
  scene.Box(2, 1, 10, 10, 50, 50);
  scene.Box(3, 1, 100, 0, 5, 5);
  const ResolvedFrame frame = scene.Resolved();
  Expect(
      Is(Node(frame, 1).clip, {.x = 0, .y = 0, .width = 200, .height = 100}));
  Expect(
      Is(Node(frame, 2).clip, {.x = 10, .y = 10, .width = 20, .height = 20}));
  Expect(Is(Node(frame, 2).visible,
            {.x = 20, .y = 20, .width = 10, .height = 10}));
  // Wholly outside the box that clips it: not drawn.
  Expect(Node(frame, 3).visible.Empty());
}

void TestAScrollAListAndAFieldAlwaysClipTheirChildren() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kScroll);
  auto scroll = Placed<app::SetScroll>(1, 0, 0, 50, 50);
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Add(2, 1, NodeKind::kBox);
  app::SetBox content;
  content.window = 1;
  content.node = 2;
  content.item.height = 400;
  Expect(scene.Trees().Apply(content).has_value());
  scene.Add(3, 2, NodeKind::kBox);
  auto far = Placed<app::SetBox>(3, 0, 300, 5, 5);
  Expect(scene.Trees().Apply(far).has_value());
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).child_clip,
            {.x = 0, .y = 0, .width = 50, .height = 50}));
  Expect(Node(frame, 3).visible.Empty());
}

void TestANodeWhollyOutsideTheContentBoxIsNotDrawnAndItsTextIsNotLaidOut() {
  Scene scene;
  scene.Text(1, 0, 500, 500, 50, 20, "outside");
  scene.Text(2, 0, 10, 10, 50, 20, "inside");
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).visible.Empty());
  Expect(Node(frame, 1).text == nullptr);
  Expect(Node(frame, 2).text != nullptr);
  Expect(!Node(frame, 2).visible.Empty());
  // Only the text drawn is shaped: the fake's run calls name it.
  Expect(scene.Shaper().RunCalls().size() == 1);
}

void TestATextIsLaidOutAtItsBoxAndCentredOnItsHeight() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 40, "abc");
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &text = Node(frame, 1);
  Expect(text.text != nullptr);
  Expect(text.text->lines.size() == 1);
  Expect(text.text_origin.x == 10);
  // A 16-high line centred in 40.
  Expect(text.text_origin.y == 10 + 12);
}

void TestATextHigherThanItsBoxStartsAtItsTop() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "a\nb");
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).text_origin.y == 10);
}

void TestAnEmptyFieldShowsItsPlaceholderInThePlaceholderColour() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kField);
  auto field = Placed<app::SetField>(1, 0, 0, 100, 30);
  field.placeholder = "name";
  field.colour = "button.text";
  field.max_length = 10;
  field.item.enabled = true;
  Expect(scene.Trees().Apply(field).has_value());
  const ResolvedFrame empty = scene.Resolved();
  Expect(Node(empty, 1).text != nullptr);
  Expect(Node(empty, 1).text->width == 40);
  Expect(Node(empty, 1).colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kFieldPlaceholder, Variant::kLight));
  field.text = "ab";
  Expect(scene.Trees().Apply(field).has_value());
  const ResolvedFrame filled = scene.Resolved();
  Expect(Node(filled, 1).text->width == 20);
  Expect(Node(filled, 1).colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kButtonText, Variant::kLight));
}

// A list, node 1, of `rows` rows of 20 units in a box of 100 by 60, with the
// rows `held` built as texts.
void AddList(Scene &scene, std::uint32_t rows,
             const std::set<std::uint32_t> &held) {
  scene.Add(1, 0, NodeKind::kList);
  auto list = Placed<app::SetList>(1, 0, 0, 100, 60);
  list.rows = rows;
  list.row_height = 20;
  Expect(scene.Trees().Apply(list).has_value());
  for (const std::uint32_t row : held) {
    scene.Add(10 + row, 1, NodeKind::kText, row);
  }
}

// The two placeholders a list of 100 by 60 shows at rows of 20 units: the
// second and the third row.
void ExpectTwoPlaceholders(const ResolvedFrame &frame) {
  const ResolvedNode &list = Node(frame, 1);
  Expect(list.placeholders.size() == 2);
  Expect(Is(list.placeholders.at(0),
            {.x = 0, .y = 20, .width = 100, .height = 20}));
  Expect(Is(list.placeholders.at(1),
            {.x = 0, .y = 40, .width = 100, .height = 20}));
}

// Covers: toolkit-demo R42: a row the worker does not hold is a box in the
// placeholder colour, for the rows the list shows only.
void TestAListShowsEachRowItDoesNotHoldAsAPlaceholderBox() {
  Scene scene;
  AddList(scene, 10, {0});
  const ResolvedFrame frame = scene.Resolved();
  ExpectTwoPlaceholders(frame);
  Expect(
      Node(frame, 1).placeholder ==
      solibre::display::testing::SampleColour(
          solibre::display::ColourRole::kListRowPlaceholder, Variant::kLight));
}

void TestPlaceholdersAreInDevicePixelsAndEndWithTheRows() {
  Scene scene(2);
  AddList(scene, 2, {});
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &list = Node(frame, 1);
  Expect(list.placeholders.size() == 2);
  Expect(Is(list.placeholders.at(1),
            {.x = 0, .y = 40, .width = 200, .height = 40}));
}

void TestAListThatHoldsItsShownRowsHasNoPlaceholders() {
  Scene scene;
  AddList(scene, 10, {0, 1, 2});
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).placeholders.empty());
}

void TestARowTheAppBuildsTakesItsPlaceholderAway() {
  Scene scene;
  AddList(scene, 10, {});
  ResolvedFrame before;
  scene.Resolve(before);
  scene.Add(11, 1, NodeKind::kText, 1);
  ResolvedFrame after;
  scene.Resolve(after);
  Expect(Node(before, 1).placeholders.size() == 3);
  Expect(Node(after, 1).placeholders.size() == 2);
  Expect(!Diff(before, after).Empty());
}

// A scroll, node 1, of 100 by 50 at (10, 10), over a box, node 2, of
// `content` units, and a small box, node 3, 300 units down in it.
void AddScroll(Scene &scene, int content) {
  scene.Add(1, 0, NodeKind::kScroll);
  auto scroll = Placed<app::SetScroll>(1, 10, 10, 100, 50);
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Box(2, 1, 0, 0, 100, content);
  scene.Box(3, 2, 0, 300, 5, 5);
}

// What a scroller shows: node 1 is moved by `offset` and shows `indicator`.
solibre::display::ScrollsOf ScrollOne(double offset, double indicator = 0) {
  return [offset, indicator](std::uint32_t node) {
    return node == 1 ? std::optional(solibre::display::ScrollShown{
                           .y = {.offset = offset, .indicator = indicator}})
                     : std::nullopt;
  };
}

// Covers: toolkit-demo R38, R40: the content of a scroll is moved up by its
// offset, and the scroll's own box stays.
void TestAScrollsContentIsMovedUpByItsOffsetAndItsBoxStays() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Scrolls(ScrollOne(280));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).box.y == 10);
  Expect(Is(Node(frame, 1).visible,
            {.x = 10, .y = 10, .width = 100, .height = 50}));
  Expect(Node(frame, 2).box.y == -270);
  Expect(Node(frame, 3).box.y == 30);
  Expect(
      Is(Node(frame, 3).device, {.x = 10, .y = 30, .width = 5, .height = 5}));
  Expect(
      Is(Node(frame, 3).visible, {.x = 10, .y = 30, .width = 5, .height = 5}));
  // The content is cut to the scroll's box wherever it is moved.
  Expect(Is(Node(frame, 2).visible,
            {.x = 10, .y = 10, .width = 100, .height = 50}));
}

// Covers: canvas-slider R20, R21: a two-way view's content is moved left by
// its offset across as it is up by its offset down.
void TestAViewsContentIsMovedByBothItsOffsets() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Scrolls([](std::uint32_t node) {
    return node == 1 ? std::optional(solibre::display::ScrollShown{
                           .x = {.offset = 4}, .y = {.offset = 280}})
                     : std::nullopt;
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).box.x == 10);
  Expect(Node(frame, 2).box.x == 6 && Node(frame, 2).box.y == -270);
  Expect(Node(frame, 3).box.x == 6 && Node(frame, 3).box.y == 30);
}

void TestAScrollShowsItsContentFromTheTopWhenNoOffsetIsGiven() {
  Scene scene;
  AddScroll(scene, 400);
  Expect(Node(scene.Resolved(), 3).visible.Empty());
  scene.Scrolls([](std::uint32_t) { return std::nullopt; });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).box.y == 10);
  Expect(Node(frame, 3).visible.Empty());
}

void TestNestedScrollsAddTheirOffsets() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Add(4, 2, NodeKind::kScroll);
  auto inner = Placed<app::SetScroll>(4, 0, 30, 50, 20);
  Expect(scene.Trees().Apply(inner).has_value());
  scene.Box(5, 4, 0, 0, 5, 5);
  scene.Scrolls(
      [](std::uint32_t node) -> std::optional<solibre::display::ScrollShown> {
        if (node == 1) {
          return solibre::display::ScrollShown{
              .y = {.offset = 10, .indicator = 0}};
        }
        return node == 4 ? std::optional(solibre::display::ScrollShown{
                               .y = {.offset = 20, .indicator = 0}})
                         : std::nullopt;
      });
  const ResolvedFrame frame = scene.Resolved();
  // The inner scroll is moved by the outer one; its content by its own.
  Expect(Node(frame, 4).box.y == 10 + 30 - 10);
  Expect(Node(frame, 5).box.y == 30 - 20);
}

// Covers: toolkit-demo R38, R42: the rows a list shows follow its offset, and
// so do the placeholders of the ones its app has not built.
void TestAListsRowsAndPlaceholdersFollowItsOffset() {
  Scene scene;
  AddList(scene, 10, {2});
  scene.Scrolls(ScrollOne(40));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 12).box.y == 0);
  ExpectTwoPlaceholders(frame);
  Expect(
      Is(Node(frame, 1).visible, {.x = 0, .y = 0, .width = 100, .height = 60}));
}

// Covers: toolkit-demo R40: the indicator's thumb is 4 units wide and 2 units
// in from the node's right edge, in `scroll.indicator`.
void TestTheIndicatorIsTheThumbOfTheOffsetInTheNodesColourFaded() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(ScrollOne(30, 1));
  const ResolvedFrame shown = scene.Resolved();
  const ResolvedNode &node = Node(shown, 1);
  // 24 units long (the least), 5.2 below the top: (50 - 24) * 30 / 150.
  Expect(Is(node.scroll_y.indicator,
            {.x = 104, .y = 15, .width = 4, .height = 24}));
  Expect(node.scroll_y.indicator_colour ==
         solibre::display::testing::SampleColour(
             solibre::display::ColourRole::kScrollIndicator, Variant::kLight));
  Scene half;
  AddScroll(half, 200);
  half.Scrolls(ScrollOne(30, 0.5));
  const ResolvedFrame faded = half.Resolved();
  const ResolvedNode &fading = Node(faded, 1);
  Expect(Is(fading.scroll_y.indicator,
            {.x = 104, .y = 15, .width = 4, .height = 24}));
  Expect(fading.scroll_y.indicator_colour.alpha == 128);
  Expect(fading.scroll_y.indicator_colour.red ==
         node.scroll_y.indicator_colour.red);
}

void TestTheIndicatorIsInDevicePixelsAtScaleTwo() {
  Scene scene(2);
  AddScroll(scene, 200);
  scene.Scrolls(ScrollOne(30, 1));
  Expect(Is(Node(scene.Resolved(), 1).scroll_y.indicator,
            {.x = 208, .y = 30, .width = 8, .height = 48}));
}

void TestNoIndicatorShowsFadedOutOrOverContentThatFits() {
  Scene gone;
  AddScroll(gone, 200);
  gone.Scrolls(ScrollOne(30, 0));
  Expect(Node(gone.Resolved(), 1).scroll_y.indicator.Empty());
  Scene fits;
  AddScroll(fits, 50);
  fits.Scrolls(ScrollOne(0, 1));
  Expect(Node(fits.Resolved(), 1).scroll_y.indicator.Empty());
  Scene none;
  AddScroll(none, 200);
  Expect(Node(none.Resolved(), 1).scroll_y.indicator.Empty());
}

void TestAMovedScrollDamagesItsBoxAndAFadedIndicatorDoesToo() {
  Scene scene;
  AddScroll(scene, 400);
  scene.Scrolls(ScrollOne(0));
  const ResolvedFrame before = scene.Resolved();
  scene.Scrolls(ScrollOne(100));
  const ResolvedFrame after = scene.Resolved();
  const Region moved = Diff(before, after);
  Expect(moved.Covers({.x = 10, .y = 10, .width = 100, .height = 50}));
  scene.Scrolls(ScrollOne(100, 1));
  const Region shown = Diff(after, scene.Resolved());
  Expect(!shown.Empty());
  Expect(shown.Covers({.x = 104, .y = 10, .width = 4, .height = 24}));
}

// What a scroller shows with its scroll bar: node 1 moved by `offset`, the bar
// `bar` shown, and its thumb in the given state.
solibre::display::ScrollsOf BarOne(double offset, double bar,
                                   bool hover = false, bool pressed = false) {
  return [=](std::uint32_t node) {
    return node == 1 ? std::optional(solibre::display::ScrollShown{
                           .y = {.offset = offset,
                                 .indicator = 0.7,
                                 .bar = bar,
                                 .thumb_hover = hover,
                                 .thumb_pressed = pressed}})
                     : std::nullopt;
  };
}

// A two-way view, node 1, of 100 by 50 at (10, 10) over a box of `width` by
// `height`.
void AddTwoWayView(Scene &scene, int width, int height) {
  scene.Add(1, 0, NodeKind::kScroll);
  auto scroll = Placed<app::SetScroll>(1, 10, 10, 100, 50);
  scroll.axes = app::ScrollAxes::kBoth;
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Box(2, 1, 0, 0, width, height);
}

// What the view's scroller shows on each axis: at the start, with its bar or
// its indicator shown, and the thumb across hovered or not.
solibre::display::ScrollsOf BothShown(double bar, double indicator,
                                      bool hover_across = false) {
  return [=](std::uint32_t node) {
    const solibre::display::ScrollAxisShown shown{.indicator = indicator,
                                                  .bar = bar};
    solibre::display::ScrollShown both{.x = shown, .y = shown};
    both.x.thumb_hover = hover_across;
    return node == 1 ? std::optional(both) : std::nullopt;
  };
}

// Covers: canvas-slider R21: a two-way view has a bar along its bottom too,
// and each stops short of the corner where they would meet.
void TestATwoWayViewsBarsStopShortOfTheCornerSquare() {
  Scene scene;
  AddTwoWayView(scene, 300, 400);
  scene.Scrolls(BothShown(1, 0));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(Is(node.scroll_y.band, {.x = 98, .y = 10, .width = 12, .height = 38}));
  Expect(
      Is(node.scroll_y.thumb, {.x = 100, .y = 10, .width = 8, .height = 24}));
  Expect(Is(node.scroll_x.band, {.x = 10, .y = 48, .width = 88, .height = 12}));
  Expect(Is(node.scroll_x.thumb, {.x = 10, .y = 50, .width = 29, .height = 8}));
  Expect(node.scroll_x.thumb_radius == 4);
  Expect(node.scroll_x.track_colour == node.scroll_y.track_colour);
}

// Covers: canvas-slider R21: an axis whose content fits has no bar, and the
// other's runs the view's whole length.
void TestAnAxisThatFitsHasNoBarAndLeavesNoCorner() {
  Scene across;
  AddTwoWayView(across, 300, 20);
  across.Scrolls(BothShown(1, 0));
  const ResolvedFrame wide = across.Resolved();
  Expect(Node(wide, 1).scroll_y.band.Empty());
  Expect(Is(Node(wide, 1).scroll_x.band,
            {.x = 10, .y = 48, .width = 100, .height = 12}));
  Scene down;
  AddTwoWayView(down, 20, 400);
  down.Scrolls(BothShown(1, 0));
  const ResolvedFrame tall = down.Resolved();
  Expect(Node(tall, 1).scroll_x.band.Empty());
  Expect(Is(Node(tall, 1).scroll_y.band,
            {.x = 98, .y = 10, .width = 12, .height = 50}));
}

// Covers: canvas-slider R21: the indicator across is along the bottom edge,
// and both stop short of the corner as the bars do.
void TestATwoWayViewsIndicatorsStopShortOfTheCornerSquare() {
  Scene scene;
  AddTwoWayView(scene, 300, 400);
  scene.Scrolls(BothShown(0, 1));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(Is(node.scroll_y.indicator,
            {.x = 104, .y = 10, .width = 4, .height = 24}));
  Expect(Is(node.scroll_x.indicator,
            {.x = 10, .y = 54, .width = 29, .height = 4}));
  Expect(node.scroll_x.indicator_colour == node.scroll_y.indicator_colour);
}

// Covers: canvas-slider R21: hovering one axis's thumb lights only that one.
void TestOnlyTheHoveredAxissThumbHasTheHoverColor() {
  Scene scene;
  AddTwoWayView(scene, 300, 400);
  scene.Scrolls(BothShown(1, 0, true));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).scroll_x.thumb_colour ==
         Light(ColourRole::kScrollBarThumbHover));
  Expect(Node(frame, 1).scroll_y.thumb_colour ==
         Light(ColourRole::kScrollBarThumb));
}

// Covers: toolkit-demo R72, R73: the band is the node's full height and the
// bar's width at its right edge, and the thumb is 4 less than it and 2 in.
void TestTheBandAndThumbAreTheBarsWidthAtTheRightEdgeWhetherTheBarShowsOrNot() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 0));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(Is(node.scroll_y.band, {.x = 98, .y = 10, .width = 12, .height = 50}));
  Expect(
      Is(node.scroll_y.thumb, {.x = 100, .y = 15, .width = 8, .height = 24}));
  // Hidden: no track and no colours, and the indicator waits for the bar.
  Expect(node.scroll_y.thumb_radius == 0);
  Expect(!node.scroll_y.indicator.Empty());
}

void TestTheBandAndThumbAreInDevicePixelsAndHaveRoundedEnds() {
  Scene scene(2);
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &node = Node(frame, 1);
  Expect(
      Is(node.scroll_y.band, {.x = 196, .y = 20, .width = 24, .height = 100}));
  Expect(
      Is(node.scroll_y.thumb, {.x = 200, .y = 30, .width = 16, .height = 48}));
  // Half its width, 8 units, as device pixels.
  Expect(node.scroll_y.thumb_radius == 8);
}

void TestAShownBarHasTheColoursOfItsTrackAndItsThumbInItsState() {
  using solibre::display::ColourRole;
  using solibre::display::testing::SampleColour;
  const auto thumb_in = [](bool hover, bool pressed) {
    Scene scene;
    AddScroll(scene, 200);
    scene.Scrolls(BarOne(30, 1, hover, pressed));
    const ResolvedFrame frame = scene.Resolved();
    return Node(frame, 1).scroll_y.thumb_colour;
  };
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).scroll_y.track_colour ==
         SampleColour(ColourRole::kScrollBarTrack, Variant::kLight));
  Expect(thumb_in(false, false) ==
         SampleColour(ColourRole::kScrollBarThumb, Variant::kLight));
  Expect(thumb_in(true, false) ==
         SampleColour(ColourRole::kScrollBarThumbHover, Variant::kLight));
  Expect(thumb_in(false, true) ==
         SampleColour(ColourRole::kScrollBarThumbPressed, Variant::kLight));
  Expect(thumb_in(true, true) ==
         SampleColour(ColourRole::kScrollBarThumbPressed, Variant::kLight));
}

void TestAFadingBarFadesItsTrackAndThumbAndTheBarReplacesTheIndicator() {
  Scene scene;
  AddScroll(scene, 200);
  scene.Scrolls(BarOne(30, 0.5));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).scroll_y.track_colour.alpha == 128);
  Expect(Node(frame, 1).scroll_y.thumb_colour.alpha == 128);
  // The indicator was given as shown, and is not drawn while the bar is.
  Expect(Node(frame, 1).scroll_y.indicator.Empty());
  Scene gone;
  AddScroll(gone, 200);
  gone.Scrolls(BarOne(30, 0));
  const ResolvedFrame hidden = gone.Resolved();
  Expect(Node(hidden, 1).scroll_y.track_colour.alpha == 0);
  Expect(Node(hidden, 1).scroll_y.thumb_colour.alpha == 0);
  Expect(!Node(hidden, 1).scroll_y.indicator.Empty());
}

void TestContentThatFitsHasNoBandNoThumbAndNoBar() {
  Scene scene;
  AddScroll(scene, 50);
  scene.Scrolls(BarOne(0, 1));
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).scroll_y.band.Empty());
  Expect(Node(frame, 1).scroll_y.thumb.Empty());
  Expect(Node(frame, 1).scroll_y.track_colour.alpha == 0);
}

void TestTheBandIsCutToTheScrollsClip() {
  Scene scene;
  scene.Box(7, 0, 0, 0, 105, 100, "", 255, true);
  scene.Add(1, 7, NodeKind::kScroll);
  auto scroll = Placed<app::SetScroll>(1, 10, 10, 100, 50);
  Expect(scene.Trees().Apply(scroll).has_value());
  scene.Box(2, 1, 0, 0, 100, 200);
  scene.Scrolls(BarOne(30, 1));
  const ResolvedFrame frame = scene.Resolved();
  // The box that clips ends at 105: the band is 98 to 110, the thumb 100 to
  // 108.
  Expect(Is(Node(frame, 1).scroll_y.band,
            {.x = 98, .y = 10, .width = 7, .height = 50}));
  Expect(Is(Node(frame, 1).scroll_y.thumb,
            {.x = 100, .y = 15, .width = 5, .height = 24}));
}

void TestResolvingAgainKeepsTheFramesStorageAndSharesTheTexts() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "abc");
  scene.Box(2, 0, 0, 0, 5, 5);
  ResolvedFrame frame;
  scene.Resolve(frame);
  const auto *storage = frame.nodes.data();
  const auto first_text = Node(frame, 1).text;
  scene.Resolve(frame);
  Expect(frame.nodes.data() == storage);
  Expect(frame.nodes.size() == 3);
  Expect(Node(frame, 1).text == first_text);
}

void TestTwoFramesOfTheSameTreeHaveNoDamage() {
  Scene scene;
  scene.Text(1, 0, 10, 10, 100, 20, "abc");
  scene.Box(2, 0, 0, 0, 5, 5, "#123456");
  const ResolvedFrame first = scene.Resolved();
  const ResolvedFrame second = scene.Resolved();
  Expect(Diff(first, second).Empty());
}

// A red box and a blue one in `scene`, and the frame resolved from them.
ResolvedFrame ResolvedTwoBoxes(Scene &scene) {
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  scene.Box(2, 0, 100, 10, 20, 20, "#0000ff");
  return scene.Resolved();
}

void TestAChangedNodeIsDamagedWhereItWasAndWhereItIs() {
  Scene scene;
  const ResolvedFrame before = ResolvedTwoBoxes(scene);
  scene.Box(1, 0, 40, 10, 20, 20, "#ff0000");
  const ResolvedFrame after = scene.Resolved();
  const Region damage = Diff(before, after);
  Expect(damage.Covers({.x = 10, .y = 10, .width = 20, .height = 20}));
  Expect(damage.Covers({.x = 40, .y = 10, .width = 20, .height = 20}));
  Expect(!damage.Covers({.x = 100, .y = 10, .width = 20, .height = 20}));
  Expect(damage.Area() == std::int64_t{2} * 20 * 20);
}

void TestAColourChangeDamagesOnlyTheNodesBox() {
  Scene scene;
  const ResolvedFrame before = ResolvedTwoBoxes(scene);
  scene.Box(2, 0, 100, 10, 20, 20, "#00ff00");
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Area() == std::int64_t{20} * 20);
  Expect(damage.Covers({.x = 100, .y = 10, .width = 20, .height = 20}));
}

void TestAnAddedOrRemovedNodeIsDamagedAndSoIsWhatFollowsIt() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(2, 0, 100, 10, 20, 20, "#0000ff");
  const ResolvedFrame with = scene.Resolved();
  Expect(Diff(before, with)
             .Covers({.x = 100, .y = 10, .width = 20, .height = 20}));
  Expect(Diff(before, with).Area() == std::int64_t{20} * 20);
  Expect(Diff(with, before)
             .Covers({.x = 100, .y = 10, .width = 20, .height = 20}));
}

void TestANewVariantDamagesTheWholeBuffer() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "#ff0000");
  const ResolvedFrame light = scene.Resolved(Variant::kLight);
  const ResolvedFrame dark = scene.Resolved(Variant::kDark);
  Expect(
      Diff(light, dark).Covers({.x = 0, .y = 0, .width = 200, .height = 100}));
}

void TestAChangeUnderAClipIsDamagedOnlyWhereItShows() {
  Scene scene;
  scene.Box(1, 0, 10, 10, 20, 20, "", 255, true);
  scene.Box(2, 1, 0, 0, 100, 100, "#ff0000");
  const ResolvedFrame before = scene.Resolved();
  scene.Box(2, 1, 0, 0, 100, 100, "#00ff00");
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Area() == std::int64_t{20} * 20);
}

// Lists nested as deeply as the tree allows, each holding the next as its
// highest row, with the highest offsets, resolve to device pixels inside
// the conversion's clamp, which UBSan would catch a signed overflow in.
void TestListsNestedThirtyTwoDeepAtTheirHighestOffsetsResolveWithoutOverflow() {
  Scene scene(2);
  std::uint32_t parent = 0;
  for (std::uint32_t level = 1; level <= 32; ++level) {
    scene.Add(level, parent, NodeKind::kList, parent == 0 ? 0 : 999999);
    app::SetList list;
    list.window = 1;
    list.node = level;
    list.item.offset_x = "8192";
    list.item.offset_y = "8192";
    list.rows = 1000000;
    list.row_height = 1024;
    Expect(scene.Trees().Apply(list).has_value());
    parent = level;
  }
  const ResolvedFrame frame = scene.Resolved();
  Expect(frame.nodes.size() == 33);
  constexpr int kLimit = 1 << 24;
  for (const ResolvedNode &node : frame.nodes) {
    Expect(node.device.x >= -kLimit && node.device.x <= kLimit);
    Expect(node.device.y >= -kLimit && node.device.y <= kLimit);
    Expect(node.device.width >= 0 && node.device.width <= 2 * kLimit);
    Expect(node.device.height >= 0 && node.device.height <= 2 * kLimit);
  }
  Expect(Node(frame, 32).device.y == kLimit);
  Expect(Node(frame, 32).visible.Empty());
}

void TestAButtonsFillFollowsItsStatesInR20sOrder() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  const auto fill = [&](ControlStates states) {
    scene.States([states](std::uint32_t id) {
      return id == 1 ? states : ControlStates{};
    });
    return Node(scene.Resolved(), 1).fill;
  };
  Expect(fill({}) == Light(ColourRole::kButtonFill));
  Expect(fill({.disabled = false,
               .pressed = false,
               .hover = true,
               .focus = false}) == Light(ColourRole::kButtonFillHover));
  Expect(fill({.disabled = false,
               .pressed = true,
               .hover = true,
               .focus = false}) == Light(ColourRole::kButtonFillPressed));
  // The theme defines no `.focus` of this role, so the focus changes nothing.
  Expect(fill({.disabled = false,
               .pressed = false,
               .hover = false,
               .focus = true}) == Light(ColourRole::kButtonFill));
  Expect(
      fill({.disabled = true, .pressed = true, .hover = true, .focus = true}) ==
      Light(ColourRole::kButtonFillDisabled));
}

void TestADisabledButtonIsDisabledWithoutBeingToldSo() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20, false);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  scene.States([](std::uint32_t) { return ControlStates{}; });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).fill == Light(ColourRole::kButtonFillDisabled));
  Expect(Node(frame, 2).colour == Light(ColourRole::kButtonTextDisabled));
}

// The states of controls of which only node 1 is disabled.
ControlStates OnlyTheFirstIsDisabled(std::uint32_t id) {
  return id == 1 ? ControlStates{.disabled = true,
                                 .pressed = false,
                                 .hover = false,
                                 .focus = false}
                 : ControlStates{};
}

void TestANodeInsideAControlTakesTheControlsStates() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Text(2, 1, 0, 0, 30, 10, "ok");
  scene.Text(3, 0, 60, 10, 30, 10, "out");
  scene.States(OnlyTheFirstIsDisabled);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).colour == Light(ColourRole::kButtonTextDisabled));
  // Another text, outside the button, is none of its states.
  Expect(Node(frame, 3).colour == Light(ColourRole::kButtonText));
}

void TestARoleNestedInTwoControlsFollowsTheInnermost() {
  Scene scene;
  scene.Add(1, 0, NodeKind::kList);
  auto list = Placed<app::SetList>(1, 0, 0, 100, 80);
  list.rows = 2;
  list.row_height = 40;
  Expect(scene.Trees().Apply(list).has_value());
  scene.Add(2, 1, NodeKind::kButton, 0);
  scene.Button(2, 1, 0, 0, 100, 40);
  scene.Text(3, 2, 0, 0, 30, 10, "in");
  scene.Add(4, 1, NodeKind::kText, 1);
  auto text = Placed<app::SetText>(4, 0, 0, 30, 10);
  text.text = "row";
  text.colour = "button.text";
  Expect(scene.Trees().Apply(text).has_value());
  scene.States(OnlyTheFirstIsDisabled);
  const ResolvedFrame frame = scene.Resolved();
  // The text of the row follows the list; the text of the button inside the
  // list, the button.
  Expect(Node(frame, 4).colour == Light(ColourRole::kButtonTextDisabled));
  Expect(Node(frame, 3).colour == Light(ColourRole::kButtonText));
}

// The states of controls of which only node 1 is focused.
ControlStates OnlyTheFirstIsFocused(std::uint32_t id) {
  return id == 1 ? ControlStates{.disabled = false,
                                 .pressed = false,
                                 .hover = false,
                                 .focus = true}
                 : ControlStates{};
}

void TestAFocusedFieldTakesItsFocusBorderAndADisabledOneItsFill() {
  Scene scene;
  scene.Field(1, 0, 10, 10, 60, 20);
  scene.Field(2, 0, 10, 40, 60, 20, false);
  scene.States(OnlyTheFirstIsFocused);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).border == Light(ColourRole::kFieldBorderFocus));
  Expect(Node(frame, 2).fill == Light(ColourRole::kFieldFillDisabled));
}

void TestAFocusedControlHasARingTwoUnitsOutsideInTheRingColour() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  scene.Button(2, 0, 100, 10, 40, 20);
  scene.States(OnlyTheFirstIsFocused);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Is(Node(frame, 1).ring, {.x = 8, .y = 8, .width = 44, .height = 24}));
  Expect(Node(frame, 1).ring_colour == Light(ColourRole::kFocusRing));
  // The button's radius is 8, so the ring's is 10.
  Expect(Node(frame, 1).ring_radius == 10);
  Expect(Node(frame, 2).ring.Empty());
}

void TestTheRingIsTwoUnitsWideInDevicePixelsAtScaleTwoAndCutToTheClip() {
  Scene scene(2);
  scene.Button(1, 0, 0, 0, 40, 20);
  scene.States(EachIsFocused);
  const ResolvedFrame frame = scene.Resolved();
  // The window's content box cuts the ring where the button is at its edge.
  Expect(Is(Node(frame, 1).ring, {.x = 0, .y = 0, .width = 84, .height = 44}));
  Expect(Node(frame, 1).ring_radius == 20);
}

void TestARingChangeDamagesTheRingAndNotTheWholeButton() {
  Scene scene;
  scene.Button(1, 0, 20, 20, 40, 20);
  scene.States([](std::uint32_t) { return ControlStates{}; });
  const ResolvedFrame before = scene.Resolved();
  scene.States(EachIsFocused);
  const Region damage = Diff(before, scene.Resolved());
  Expect(damage.Covers({.x = 18, .y = 18, .width = 44, .height = 24}));
}

// The focusable box 1 at (10, 10) of 60 by 20, holding the box 2 at (5, 0) of
// 20 by 20, which takes its ring when `takes_ring` is set.
void AddFocusableBox(Scene &scene, bool takes_ring, bool focus_ring = true) {
  scene.Add(1, 0, NodeKind::kBox);
  scene.Add(2, 1, NodeKind::kBox);
  auto box = Placed<app::SetBox>(1, 10, 10, 60, 20);
  box.focusable = true;
  box.item.focus_ring = focus_ring;
  Expect(scene.Trees().Apply(box).has_value());
  auto child = Placed<app::SetBox>(2, 5, 0, 20, 20);
  child.takes_ring = takes_ring;
  child.container.fill = "button.fill";
  Expect(scene.Trees().Apply(child).has_value());
}

// Covers: canvas-slider R17, R19
void TestAFocusableBoxIsAControlWhoseStatesItsContentsShow() {
  Scene scene;
  AddFocusableBox(scene, false);
  scene.States([](std::uint32_t id) {
    return ControlStates{
        .disabled = false, .pressed = false, .hover = id == 1, .focus = false};
  });
  Expect(Node(scene.Resolved(), 2).fill == Light(ColourRole::kButtonFillHover));
}

// Covers: canvas-slider R17
void TestAFocusedBoxHasARingRoundItselfOrRoundTheChildThatTakesIt() {
  Scene own;
  AddFocusableBox(own, false);
  own.States(OnlyTheFirstIsFocused);
  const ResolvedFrame whole = own.Resolved();
  Expect(Is(Node(whole, 1).ring, {.x = 8, .y = 8, .width = 64, .height = 24}));
  Expect(Node(whole, 2).ring.Empty());
  Scene taken;
  AddFocusableBox(taken, true);
  taken.States(OnlyTheFirstIsFocused);
  const ResolvedFrame knob = taken.Resolved();
  Expect(Node(knob, 1).ring.Empty());
  Expect(Is(Node(knob, 2).ring, {.x = 13, .y = 8, .width = 24, .height = 24}));
}

// Covers: canvas-slider R17
void TestABoxWhoseRingTakerIsClippedAwayDrawsNoRingRoundItself() {
  Scene scene;
  AddFocusableBox(scene, true);
  auto away = Placed<app::SetBox>(2, 5000, 0, 20, 20);
  away.takes_ring = true;
  Expect(scene.Trees().Apply(away).has_value());
  scene.States(OnlyTheFirstIsFocused);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 2).visible.Empty());
  Expect(Node(frame, 1).ring.Empty());
}

// Covers: canvas-slider R17
void TestAChildTakesNoRingWhileTheBoxHasItOffOrIsNotFocused() {
  Scene off;
  AddFocusableBox(off, true, false);
  off.States(OnlyTheFirstIsFocused);
  const ResolvedFrame without = off.Resolved();
  Expect(Node(without, 1).ring.Empty());
  Expect(Node(without, 2).ring.Empty());
  Scene idle;
  AddFocusableBox(idle, true);
  Expect(Node(idle.Resolved(), 2).ring.Empty());
}

void TestAStateChangeMovesTheColourOverTheStateDurationEasedOut() {
  Scene scene;
  scene.Button(1, 0, 10, 10, 40, 20);
  const auto hover = [](bool on) {
    return [on](std::uint32_t) {
      return ControlStates{
          .disabled = false, .pressed = false, .hover = on, .focus = false};
    };
  };
  scene.States(hover(false));
  constexpr std::int64_t kStart = 1'000'000;
  constexpr std::int64_t kMs = 1000;
  Expect(Node(scene.ResolvedAt(kStart), 1).fill ==
         Light(ColourRole::kButtonFill));
  scene.States(hover(true));
  // The first frame after the change still shows where it was.
  Expect(Node(scene.ResolvedAt(kStart + kMs), 1).fill ==
         Light(ColourRole::kButtonFill));
  const Colour from = Light(ColourRole::kButtonFill);
  const Colour to = Light(ColourRole::kButtonFillHover);
  const Colour half = Node(scene.ResolvedAt(kStart + kMs + 60 * kMs), 1).fill;
  Expect(half ==
         solibre::display::Mix(
             from, to, solibre::display::Ease(app::Easing::kEaseOut, 0.5)));
  Expect(Node(scene.ResolvedAt(kStart + kMs + 120 * kMs), 1).fill == to);
}

using solibre::display::FieldShown;

// A field of "abcd" in the focus state, whose editor shows `shown`.
ResolvedFrame FieldFrame(Scene &scene, FieldShown shown, bool focus = true) {
  scene.TextField("abcd");
  scene.States([focus](std::uint32_t) {
    return ControlStates{
        .disabled = false, .pressed = false, .hover = false, .focus = focus};
  });
  scene.Shows([shown](std::uint32_t, const solibre::display::TextLayout &,
                      double) { return std::optional(shown); });
  return scene.Resolved();
}

void TestAFocusedFieldsCaretIsOneUnitWideAndALineHighAtTheBoundaryItFollows() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  const ResolvedNode &field = Node(frame, 1);
  // The text starts at the box's left, and each letter is 10 pixels wide.
  Expect(field.caret.x == 40);
  Expect(field.caret.width == 1);
  Expect(field.caret.height == field.text->height);
  Expect(field.caret.y == field.text_origin.y);
  Expect(field.caret_colour == Light(ColourRole::kFieldCaret));
}

void TestTheCaretIsTwoPixelsWideAtScaleTwo() {
  Scene scene(2);
  FieldShown shown;
  shown.caret = 1;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).caret.width == 2);
  Expect(Node(frame, 1).caret.x == 40 + 20);
}

void TestNoCaretWithoutTheFocusOrWithoutAnEditor() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  Expect(Node(FieldFrame(scene, shown, false), 1).caret.Empty());
  Scene none;
  none.TextField("abcd");
  none.States(EachIsFocused);
  Expect(Node(none.Resolved(), 1).caret.Empty());
}

// Covers: toolkit-demo R28: a caret in its hidden half is not in the frame,
// and the selection still is.
void TestACaretInItsHiddenHalfIsLeftOutOfTheFrame() {
  Scene scene;
  FieldShown shown;
  shown.caret = 2;
  shown.selection = std::pair<std::size_t, std::size_t>{1, 3};
  shown.caret_shown = false;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).caret.Empty());
  Expect(!Node(frame, 1).selection.empty());
}

void TestTheCaretOfAnEmptyFieldIsAtItsStartAndALineHigh() {
  Scene scene;
  scene.TextField("");
  scene.States(EachIsFocused);
  scene.Shows([](std::uint32_t, const solibre::display::TextLayout &, double) {
    return std::optional(FieldShown{});
  });
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).caret.x == 20);
  Expect(Node(frame, 1).caret.height > 0);
}

void TestASelectionIsDrawnBehindTheTextAsOneBoxAcrossItsGraphemes() {
  Scene scene;
  FieldShown shown;
  shown.caret = 3;
  shown.selection = std::pair<std::size_t, std::size_t>{1, 3};
  const ResolvedFrame frame = FieldFrame(scene, shown);
  const ResolvedNode &field = Node(frame, 1);
  Expect(field.selection.size() == 1);
  Expect(field.selection.at(0).x == 30);
  Expect(field.selection.at(0).width == 20);
  Expect(field.selection.at(0).y == field.text_origin.y);
  Expect(field.selection.at(0).height == field.text->height);
  Expect(field.selection_colour == Light(ColourRole::kFieldSelection));
}

void TestASelectionShowsWithoutTheFocusButIsCutToTheFieldsBox() {
  Scene scene;
  FieldShown shown;
  shown.caret = 4;
  shown.selection = std::pair<std::size_t, std::size_t>{0, 4};
  shown.scroll = 25;
  const ResolvedFrame frame = FieldFrame(scene, shown, false);
  const ResolvedNode &field = Node(frame, 1);
  Expect(field.caret.Empty());
  Expect(field.selection.size() == 1);
  // The text is scrolled 25 left, so its first 25 pixels are outside the box.
  Expect(field.selection.at(0).x == 20);
  Expect(field.selection.at(0).width == 15);
}

void TestTheScrollMovesTheTextLeftByItsPixels() {
  Scene scene;
  FieldShown shown;
  shown.scroll = 15;
  const ResolvedFrame frame = FieldFrame(scene, shown);
  Expect(Node(frame, 1).text_origin.x == 20 - 15);
}

void TestTheEditorIsToldTheLayoutAndTheWidthBetweenThePaddings() {
  Scene scene;
  scene.TextField("abcd");
  double width = 0;
  std::size_t stops = 0;
  scene.Shows([&](std::uint32_t id, const solibre::display::TextLayout &layout,
                  double inner) {
    Expect(id == 1);
    width = inner;
    stops = layout.stops.size();
    return std::optional<FieldShown>{};
  });
  (void)scene.Resolved();
  Expect(width == 100);
  Expect(stops == 5);
}

// ----- A text area (text-editor R2, R4, R7).

using solibre::display::AreaLine;
using solibre::display::AreaView;
using solibre::display::LinePlace;
using solibre::display::ScrollShown;

// An area 5 of the scene's tree, 100 by 40 at (20, 10) with a padding of 4
// on every side.
void AddArea(Scene &scene, bool enabled = true) {
  scene.Add(5, 0, NodeKind::kTextArea);
  auto area = Placed<app::SetTextArea>(5, 20, 10, 100, 40);
  area.container.fill = "field.fill";
  area.container.padding_top = "4";
  area.container.padding_right = "4";
  area.container.padding_bottom = "4";
  area.container.padding_left = "4";
  area.colour = "text.body";
  area.font = "text.body";
  area.item.enabled = enabled;
  Expect(scene.Trees().Apply(area).has_value());
}

// The line of `text` as a paragraph laid out, 16 high, 10 a letter, starting
// at content height `top`.
AreaLine LineOf(Scene &scene, const std::string &text, std::size_t base,
                double top) {
  AreaLine line;
  line.layout = scene.Layouter().LayParagraph(
      text, solibre::display::testing::kSampleBodyId, 1000,
      solibre::display::BaseDirection::kAuto,
      solibre::display::TextMode::kArea);
  line.top = top;
  line.begin = base;
  line.end = base + text.size();
  line.index = 0;
  line.base = base;
  return line;
}

// What an area shows: "abcd" and then "ef", scrolled by `offset` pixels.
AreaView TwoLines(Scene &scene, double offset = 0) {
  AreaView view;
  view.lines.push_back(LineOf(scene, "abcd", 0, 0));
  view.lines.push_back(LineOf(scene, "ef", 5, 16));
  view.offset = offset;
  return view;
}

// `TwoLines`, unscrolled, with the caret at the start of its first line.
AreaView CaretAtTheStart(Scene &scene) {
  AreaView view = TwoLines(scene);
  view.caret = LinePlace{.x = 0, .top = 0, .height = 16, .begin = 0, .end = 4};
  return view;
}

void TestATextAreaIsABoxAlwaysClippedAndAControl() {
  Scene scene;
  AddArea(scene);
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &area = Node(frame, 5);
  Expect(area.kind == NodeKind::kTextArea);
  Expect(area.device ==
         (PixelRect{.x = 20, .y = 10, .width = 100, .height = 40}));
  Expect(area.fill == Light(ColourRole::kFieldFill));
  Expect(area.child_clip ==
         (PixelRect{.x = 20, .y = 10, .width = 100, .height = 40}));
  Expect(area.enabled);
}

// Covers: files-app R42: a field's frame node says whether the field may
// take the first focus.
void TestAFieldsFrameNodeSaysWhetherItTakesTheFirstFocus() {
  Scene scene;
  scene.Field(1, 0, 0, 0, 50, 20);
  scene.Field(2, 0, 0, 30, 50, 20, true, false);
  const ResolvedFrame frame = scene.Resolved();
  Expect(Node(frame, 1).first_focus);
  Expect(!Node(frame, 2).first_focus);
}

void TestADisabledTextAreaIsDisabledInItsFrame() {
  Scene scene;
  AddArea(scene, false);
  Expect(!Node(scene.Resolved(), 5).enabled);
}

// Covers: toolkit-polish R10: a disabled text area, which has a disabled fill,
// dims its text too, and an enabled one does not.
void TestADisabledTextAreasTextIsDimmed() {
  Scene disabled;
  AddArea(disabled, false);
  Expect(Node(disabled.Resolved(), 5).colour ==
         Light(ColourRole::kTextBodyDisabled));
  Scene enabled;
  AddArea(enabled);
  Expect(Node(enabled.Resolved(), 5).colour == Light(ColourRole::kTextBody));
}

void TestAFocusedTextAreaHasTheFocusRing() {
  Scene scene;
  AddArea(scene);
  scene.States(EachIsFocused);
  Expect(!Node(scene.Resolved(), 5).ring.Empty());
}

void TestTheShownLinesAreAskedForTheWidthAndHeightBetweenThePaddings() {
  Scene scene;
  AddArea(scene);
  double width = 0;
  double height = 0;
  scene.ShowsAreas(
      [&](std::uint32_t id, double inner_width, double inner_height) {
        Expect(id == 5);
        width = inner_width;
        height = inner_height;
        return std::optional<AreaView>{};
      });
  (void)scene.Resolved();
  Expect(width == 92);
  Expect(height == 32);
}

void TestEachShownLineIsPlacedFromTheBoxLessItsPaddingAndMovedUpByTheOffset() {
  Scene scene;
  AddArea(scene);
  scene.ShowsAreas([&scene](std::uint32_t, double, double) {
    return std::optional(TwoLines(scene, 5));
  });
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &area = Node(frame, 5);
  Expect(area.area_lines.size() == 2);
  // Left 20 + 4, top 10 + 4 - 5 for the offset.
  Expect(area.area_lines.at(0).origin.x == 24);
  Expect(area.area_lines.at(0).origin.y == 9);
  Expect(area.area_lines.at(1).origin.y == 25);
  Expect(area.area_lines.at(0).layout != nullptr);
  Expect(area.colour == Light(ColourRole::kTextBody));
}

void TestAnAreaWithNoLinesOrNoShownViewDrawsNoText() {
  Scene scene;
  AddArea(scene);
  Expect(Node(scene.Resolved(), 5).area_lines.empty());
  scene.ShowsAreas(
      [](std::uint32_t, double, double) { return std::optional(AreaView{}); });
  Expect(Node(scene.Resolved(), 5).area_lines.empty());
}

void TestTheSelectionIsOneBoxOnEachLineItCoversAndIsCutToTheBox() {
  Scene scene;
  AddArea(scene);
  scene.ShowsAreas([&scene](std::uint32_t, double, double) {
    AreaView view = TwoLines(scene);
    // From the b of "abcd" to the e of "ef" (the line break between them is
    // byte 4).
    view.selection = std::pair<std::size_t, std::size_t>{1, 6};
    return std::optional(view);
  });
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &area = Node(frame, 5);
  Expect(area.selection.size() == 2);
  Expect(area.selection.at(0) ==
         (PixelRect{.x = 34, .y = 14, .width = 30, .height = 16}));
  Expect(area.selection.at(1) ==
         (PixelRect{.x = 24, .y = 30, .width = 10, .height = 16}));
  Expect(area.selection_colour == Light(ColourRole::kFieldSelection));
}

void TestTheCaretIsAtItsPlaceInTheContentMovedUpByTheOffset() {
  Scene scene;
  AddArea(scene);
  scene.States(EachIsFocused);
  scene.ShowsAreas([&scene](std::uint32_t, double, double) {
    AreaView view = TwoLines(scene, 4);
    view.caret =
        LinePlace{.x = 20, .top = 16, .height = 16, .begin = 5, .end = 7};
    return std::optional(view);
  });
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &area = Node(frame, 5);
  Expect(area.caret == (PixelRect{.x = 44, .y = 26, .width = 1, .height = 16}));
  Expect(area.caret_colour == Light(ColourRole::kFieldCaret));
}

void TestACaretInItsHiddenHalfOrWithoutTheFocusIsLeftOut() {
  Scene scene;
  AddArea(scene);
  scene.ShowsAreas([&scene](std::uint32_t, double, double) {
    AreaView view = CaretAtTheStart(scene);
    view.caret_shown = false;
    return std::optional(view);
  });
  scene.States(EachIsFocused);
  Expect(Node(scene.Resolved(), 5).caret.Empty());
  scene.ShowsAreas([&scene](std::uint32_t, double, double) {
    return std::optional(CaretAtTheStart(scene));
  });
  scene.States([](std::uint32_t) { return ControlStates{}; });
  Expect(Node(scene.Resolved(), 5).caret.Empty());
}

void TestAnAreasScrollBarComesFromTheContentTheScrollGives() {
  Scene scene;
  AddArea(scene);
  scene.Scrolls([](std::uint32_t) {
    ScrollShown shown;
    shown.content = 200;
    shown.y.offset = 20;
    shown.y.bar = 1;
    return std::optional(shown);
  });
  const ResolvedFrame frame = scene.Resolved();
  const ResolvedNode &area = Node(frame, 5);
  Expect(!area.scroll_y.band.Empty());
  Expect(!area.scroll_y.thumb.Empty());
  Expect(area.scroll_y.track_colour.alpha > 0);
  scene.Scrolls([](std::uint32_t) {
    ScrollShown shown;
    shown.content = 30;
    return std::optional(shown);
  });
  Expect(Node(scene.Resolved(), 5).scroll_y.band.Empty());
}

void TestAChangedLineDamagesTheAreaAndASameFrameDoesNot() {
  Scene scene;
  AddArea(scene);
  // The same layouts, as an area that keeps what it laid shows them.
  AreaView view = TwoLines(scene);
  scene.ShowsAreas(
      [&view](std::uint32_t, double, double) { return std::optional(view); });
  const ResolvedFrame first = scene.Resolved();
  Expect(Diff(first, scene.Resolved()).Empty());
  view.offset = 3;
  Expect(!Diff(first, scene.Resolved()).Empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANodeIsEnabledInTheWindowWhenItAndEveryNodeAboveItAre();
  TestAControlInADisabledContainerDrawsItsDisabledLook();
  TestADisabledTextDrawsInTheSharedDisabledColour();
  TestADisabledContainersControlDrawsNoHoverOrPressedLook();
  TestAGridInADisabledBoxTakesNoFirstFocus();
  TestAGridWithNoPlaceHidesItsCellEditor();
  TestASwitchsTextDimsWhenItIsDisabled();
  TestABoxsFillDrawsUnchangedWhenDisabled();
  TestAContainersBorderDrawsUnchangedWhenDisabled();
  TestASeparatorAndAProgressBarDrawUnchangedWhenDisabled();
  TestAnImageDrawsUnchangedWhenDisabled();
  TestADisabledFieldDimsItsText();
  TestALinkedTextNamesItsControlWhileBothAreEnabled();
  TestALinkedTextIsDisabledWithItsControl();
  TestALinkedTextInADisabledBoxIsDisabled();
  TestALinkToNothingOrToATextNamesNone();
  TestADisabledDestructiveButtonDrawsItsDisabledLook();
  TestTheTextOfAChoiceInADisabledGroupIsDisabled();
  TestAnEnabledTextNeverDims();
  TestARadioGroupInADisabledContainerIsNoTabStop();
  TestAFocusedNodeWithItsRingOffHasNoRing();
  TestEveryNodeBelowABoxWithAFocusStopNamesTheStop();
  TestARadioGroupHasOneTabStopItsOptionThatIsOn();
  TestARadioGroupWithNoOptionOnStopsAtTheFirstEnabledOne();
  TestAChoicesMarkBoxIsItsLeading16UnitsCenteredOnItsHeight();
  TestACheckboxFillsAndBordersByItsState();
  TestADividerIsASeparatorLineThatTakesTheLeftButton();
  TestADividersGrabZoneIsThreeUnitsEachSide();
  TestAFrameSaysWhetherItHasADivider();
  TestARadioOptionKeepsItsWhiteAndShowsAnAccentDot();
  TestACheckedBoxFollowsItsHoverAndPressedStates();
  TestDisabledChoicesDrawNoFillAndKeepTheirBorder();
  TestAFocusedChoicesRingGoesRoundItsMarkBox();
  TestAFieldsFrameNodeSaysWhetherItTakesTheFirstFocus();
  TestATextAreaIsABoxAlwaysClippedAndAControl();
  TestADisabledTextAreaIsDisabledInItsFrame();
  TestADisabledTextAreasTextIsDimmed();
  TestAFocusedTextAreaHasTheFocusRing();
  TestTheShownLinesAreAskedForTheWidthAndHeightBetweenThePaddings();
  TestEachShownLineIsPlacedFromTheBoxLessItsPaddingAndMovedUpByTheOffset();
  TestAnAreaWithNoLinesOrNoShownViewDrawsNoText();
  TestTheSelectionIsOneBoxOnEachLineItCoversAndIsCutToTheBox();
  TestTheCaretIsAtItsPlaceInTheContentMovedUpByTheOffset();
  TestACaretInItsHiddenHalfOrWithoutTheFocusIsLeftOut();
  TestAnAreasScrollBarComesFromTheContentTheScrollGives();
  TestAChangedLineDamagesTheAreaAndASameFrameDoesNot();
  TestEveryNodeIsInTreeOrderWithItsBufferAndBackground();
  TestTouchingBoxesNeitherOverlapNorLeaveAGapAtScaleTwo();
  TestEdgesRoundHalvesUp();
  TestAnOffsetMovesANodeAndItsChildrenAfterLayout();
  TestAPercentageOffsetIsAShareOfTheParentsBoxLessItsPadding();
  TestOpacityMultipliesDownAndScalesTheColours();
  TestAClipCutsTheChildrenToTheBoxAndNotTheBox();
  TestAScrollAListAndAFieldAlwaysClipTheirChildren();
  TestANodeWhollyOutsideTheContentBoxIsNotDrawnAndItsTextIsNotLaidOut();
  TestATextIsLaidOutAtItsBoxAndCentredOnItsHeight();
  TestATextHigherThanItsBoxStartsAtItsTop();
  TestAnEmptyFieldShowsItsPlaceholderInThePlaceholderColour();
  TestAListShowsEachRowItDoesNotHoldAsAPlaceholderBox();
  TestPlaceholdersAreInDevicePixelsAndEndWithTheRows();
  TestAListThatHoldsItsShownRowsHasNoPlaceholders();
  TestARowTheAppBuildsTakesItsPlaceholderAway();
  TestAScrollsContentIsMovedUpByItsOffsetAndItsBoxStays();
  TestAViewsContentIsMovedByBothItsOffsets();
  TestATwoWayViewsBarsStopShortOfTheCornerSquare();
  TestAnAxisThatFitsHasNoBarAndLeavesNoCorner();
  TestATwoWayViewsIndicatorsStopShortOfTheCornerSquare();
  TestOnlyTheHoveredAxissThumbHasTheHoverColor();
  TestAScrollShowsItsContentFromTheTopWhenNoOffsetIsGiven();
  TestNestedScrollsAddTheirOffsets();
  TestAListsRowsAndPlaceholdersFollowItsOffset();
  TestTheIndicatorIsTheThumbOfTheOffsetInTheNodesColourFaded();
  TestTheIndicatorIsInDevicePixelsAtScaleTwo();
  TestNoIndicatorShowsFadedOutOrOverContentThatFits();
  TestAMovedScrollDamagesItsBoxAndAFadedIndicatorDoesToo();
  TestTheBandAndThumbAreTheBarsWidthAtTheRightEdgeWhetherTheBarShowsOrNot();
  TestTheBandAndThumbAreInDevicePixelsAndHaveRoundedEnds();
  TestAShownBarHasTheColoursOfItsTrackAndItsThumbInItsState();
  TestAFadingBarFadesItsTrackAndThumbAndTheBarReplacesTheIndicator();
  TestContentThatFitsHasNoBandNoThumbAndNoBar();
  TestTheBandIsCutToTheScrollsClip();
  TestResolvingAgainKeepsTheFramesStorageAndSharesTheTexts();
  TestTwoFramesOfTheSameTreeHaveNoDamage();
  TestAChangedNodeIsDamagedWhereItWasAndWhereItIs();
  TestAColourChangeDamagesOnlyTheNodesBox();
  TestAnAddedOrRemovedNodeIsDamagedAndSoIsWhatFollowsIt();
  TestANewVariantDamagesTheWholeBuffer();
  TestAChangeUnderAClipIsDamagedOnlyWhereItShows();
  TestListsNestedThirtyTwoDeepAtTheirHighestOffsetsResolveWithoutOverflow();
  TestAButtonsFillFollowsItsStatesInR20sOrder();
  TestADisabledButtonIsDisabledWithoutBeingToldSo();
  TestANodeInsideAControlTakesTheControlsStates();
  TestARoleNestedInTwoControlsFollowsTheInnermost();
  TestAFocusedFieldTakesItsFocusBorderAndADisabledOneItsFill();
  TestAFocusedControlHasARingTwoUnitsOutsideInTheRingColour();
  TestTheRingIsTwoUnitsWideInDevicePixelsAtScaleTwoAndCutToTheClip();
  TestARingChangeDamagesTheRingAndNotTheWholeButton();
  TestAFocusableBoxIsAControlWhoseStatesItsContentsShow();
  TestAFocusedBoxHasARingRoundItselfOrRoundTheChildThatTakesIt();
  TestABoxWhoseRingTakerIsClippedAwayDrawsNoRingRoundItself();
  TestAChildTakesNoRingWhileTheBoxHasItOffOrIsNotFocused();
  TestAStateChangeMovesTheColourOverTheStateDurationEasedOut();
  TestAFocusedFieldsCaretIsOneUnitWideAndALineHighAtTheBoundaryItFollows();
  TestTheCaretIsTwoPixelsWideAtScaleTwo();
  TestNoCaretWithoutTheFocusOrWithoutAnEditor();
  TestACaretInItsHiddenHalfIsLeftOutOfTheFrame();
  TestTheCaretOfAnEmptyFieldIsAtItsStartAndALineHigh();
  TestASelectionIsDrawnBehindTheTextAsOneBoxAcrossItsGraphemes();
  TestASelectionShowsWithoutTheFocusButIsCutToTheFieldsBox();
  TestTheScrollMovesTheTextLeftByItsPixels();
  TestTheEditorIsToldTheLayoutAndTheWidthBetweenThePaddings();
  return check_status();
}
