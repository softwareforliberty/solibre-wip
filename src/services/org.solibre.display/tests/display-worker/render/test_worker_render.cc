// Covers: scene-workers R25, R26, R27, R65; toolkit-demo R70, R20, R22, R24,
// R28, R29, R33, R40, R42, R72; canvas-slider R25, R30
//
// The worker's drawing against reference images: the test client's window as
// its worker draws it, light and dark and at scale 1.5, boxes whose values
// are a role, a token, a concrete value and an unknown name, and the check
// that a frame drawn from damage matches a full redraw (R27).
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "../../render/reference.h"
#include "../../text/font_files.h"
#include "../core/cell_editor_field.h"
#include "../core/placed.h"
#include "../core/rule_unicode.h"
#include "core/field_drawing.h"
#include "core/frame.h"
#include "core/grid_cells.h"
#include "core/grid_view.h"
#include "core/layout.h"
#include "core/number_fit.h"
#include "core/pop_up_menu.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "core/tooltip.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "render/cpu_renderer.h"
#include "scene/grid_keys.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "scene/theme_fonts.h"
#include "test-client/core/client.h"
#include "text/fonts.h"

// The numbers are the cases' sizes, boxes and counts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Client;
using solibre::display::ClientMessage;
using solibre::display::CpuRenderer;
using solibre::display::Diff;
using solibre::display::DrawList;
using solibre::display::Fonts;
using solibre::display::FrameInputs;
using solibre::display::OpenCellEditor;
using solibre::display::PixelRect;
using solibre::display::PixelTarget;
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::SceneTrees;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::testing::Added;
using solibre::display::testing::CellEditorField;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::ShippedTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// What the app's controls show beyond the tree: each is none when null.
struct Inputs {
  const solibre::display::StatesOf *states = nullptr;
  const solibre::display::FieldsOf *fields = nullptr;
  const solibre::display::ScrollsOf *scrolls = nullptr;
  const solibre::display::GridsOf *grids = nullptr;
};

// What the worker draws with: the shipped theme, Inter at the scale, and the
// files Inter is read from.
class Drawing {
 public:
  Drawing(Variant variant, double scale)
      : variant_(variant),
        scale_(scale),
        theme_(ShippedTheme()),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(Open(theme_, scale, files_)),
        layouter_(fonts_, unicode_, scale) {}

  // The tree laid out and resolved as the worker shows it.
  [[nodiscard]] ResolvedFrame Resolved(
      const solibre::display::Tree &tree, const Inputs &inputs = {},
      std::optional<solibre::display::NodeId> tooltip = std::nullopt) {
    const solibre::display::Layout layout =
        solibre::display::LayOut(tree,
                                 {.width = static_cast<double>(tree.Width()),
                                  .height = static_cast<double>(tree.Height())},
                                 theme_, layouter_);
    ResolvedFrame frame;
    solibre::display::ResolveFrame(FrameInputs{.tree = &tree,
                                               .layout = &layout,
                                               .theme = &theme_,
                                               .variant = variant_,
                                               .text = &layouter_,
                                               .motion = nullptr,
                                               .now = 0,
                                               .states = inputs.states,
                                               .fields = inputs.fields,
                                               .scrolls = inputs.scrolls,
                                               .areas = nullptr,
                                               .grids = inputs.grids},
                                   frame);
    if (tooltip) {
      frame.tooltip = solibre::display::ResolveTooltip(
          frame, tree, *tooltip, theme_, variant_, layouter_);
    }
    return frame;
  }

  /// The device pixels in a logical unit.
  [[nodiscard]] double Scale() const { return scale_; }

  /// The width in units of a text in the body font, as a grid fits a number.
  [[nodiscard]] double Width(std::string_view text) {
    solibre::display::TextSpec spec;
    spec.text = std::string(text);
    spec.font = solibre::display::ResolveFont(theme_, "");
    return layouter_.MaxContent(spec).width / scale_;
  }

  // The tree drawn whole into a new image of the window's buffer size.
  [[nodiscard]] Image Whole(
      const solibre::display::Tree &tree, const Inputs &inputs = {},
      std::optional<solibre::display::NodeId> tooltip = std::nullopt) {
    const PixelRect size = solibre::display::BufferSize(tree, scale_);
    Image image(size.width, size.height, 0);
    Render(Resolved(tree, inputs, tooltip), Region(size), image);
    return image;
  }

  // The frame drawn into `image` over `region` alone.
  static void Render(const ResolvedFrame &frame, const Region &region,
                     Image &image) {
    DrawList list;
    solibre::display::DrawFrame(list, frame, region);
    CpuRenderer renderer;
    PixelTarget target = image.Target();
    renderer.Render(list, region, target);
  }

 private:
  static Fonts Open(const Theme &theme, double scale, MemoryFonts &files) {
    auto fonts = Fonts::Load(theme, scale, files);
    Expect(fonts.has_value());
    return std::move(*fonts);
  }

  Variant variant_;
  double scale_;
  Theme theme_;
  MemoryFonts files_;
  Fonts fonts_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
};

// A message the client sent, as the worker's scene trees take it; the swatch's
// pixels are the client's.
void Take(SceneTrees &trees, const ClientMessage &message) {
  if (const auto *surface = std::get_if<app::SetSurfaceOut>(&message)) {
    app::SetSurface owned;
    owned.window = surface->window;
    owned.node = surface->node;
    owned.item = surface->item;
    owned.pixels.bytes = surface->pixels.bytes;
    owned.pixel_width = surface->pixel_width;
    owned.pixel_height = surface->pixel_height;
    owned.stride = surface->stride;
    Expect(trees
               .Apply(std::move(owned),
                      std::make_shared<const std::vector<std::uint32_t>>(
                          solibre::display::SwatchPixels()))
               .has_value());
  } else if (std::holds_alternative<app::Commit>(message)) {
    return;
  } else if (!std::holds_alternative<app::Hello>(message) &&
             !std::holds_alternative<app::Join>(message)) {
    std::visit(
        [&](const auto &one) {
          if constexpr (requires { app::FromApp(one); }) {
            Expect(trees.Apply(app::FromApp(one)).has_value());
          }
        },
        message);
  }
}

// Feeds a client's messages to the trees, committing at each `commit`, and
// gives what the last commit changed.
solibre::display::CommitResult Feed(SceneTrees &trees,
                                    const std::vector<ClientMessage> &sent) {
  solibre::display::CommitResult result;
  for (const ClientMessage &message : sent) {
    Take(trees, message);
    if (std::holds_alternative<app::Commit>(message)) {
      result = trees.Commit();
    }
  }
  return result;
}

// The test client's window as at the cases: count 1 and `Hi` typed.
class ClientScene {
 public:
  ClientScene() : trees_(1), client_("Notes", 3) {
    // The worker's `hello` comes first, as it does.
    static_cast<void>(
        client_.Handle(app::Hello{.min_version = 13, .max_version = 13}));
    Feed(trees_, client_.Handle(app::Session{0}).send);
    Feed(trees_,
         client_
             .Handle(app::Region{.window = 1,
                                 .region = solibre::display::kButtonRegion,
                                 .kind = app::RegionKind::kClicked})
             .send);
    Feed(trees_,
         client_
             .Handle(app::Key{
                 .window = 1, .keysym = 0x48, .text = "H", .pressed = true})
             .send);
    Feed(trees_,
         client_
             .Handle(app::Key{
                 .window = 1, .keysym = 0x69, .text = "i", .pressed = true})
             .send);
  }

  [[nodiscard]] const solibre::display::Tree &Tree() const {
    return trees_.Committed(1)->tree;
  }
  SceneTrees &Trees() { return trees_; }

 private:
  SceneTrees trees_;
  Client client_;
};

void TestTheClientsWindowMatchesItsLightReference() {
  const ClientScene scene;
  Drawing drawing(Variant::kLight, 1);
  Expect(MatchesReference("client-light", drawing.Whole(scene.Tree())));
}

void TestTheClientsWindowMatchesItsDarkReference() {
  const ClientScene scene;
  Drawing drawing(Variant::kDark, 1);
  Expect(MatchesReference("client-dark", drawing.Whole(scene.Tree())));
}

void TestTheClientsWindowMatchesItsReferenceAtScaleOneAndAHalf() {
  ClientScene scene;
  scene.Trees().SetScale(1.5);
  Drawing drawing(Variant::kLight, 1.5);
  const Image image = drawing.Whole(scene.Tree());
  Expect(image.width == 480);
  Expect(image.height == 300);
  Expect(MatchesReference("client-scale-1.5", image));
}

// A window of boxes whose fills and radii are named four ways: a role, a
// token, a concrete value and a name nothing has.
void TestTheTokensCaseMatchesItsReference() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "tokens",
                                      .width = 256,
                                      .height = 160,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  const std::vector<std::string> fills = {"button.fill", "accent", "#e04040",
                                          "mystery"};
  const std::vector<std::string> radii = {"button.radius", "card", "12",
                                          "mystery"};
  for (std::uint32_t i = 0; i < 4; ++i) {
    auto box = Placed<app::SetBox>(
        i + 1, 8 + (static_cast<std::int32_t>(i) * 62), 8, 56, 56);
    box.container.fill = fills.at(i);
    box.container.border = "line";
    box.container.border_width = 2;
    box.container.radius = radii.at(i);
    Expect(trees.Apply(Added(i + 1, app::NodeKind::kBox)).has_value());
    Expect(trees.Apply(box).has_value());
  }
  (void)trees.Commit();
  Drawing drawing(Variant::kLight, 1);
  Expect(MatchesReference("tokens", drawing.Whole(trees.Committed(1)->tree)));
}

// Covers: desktop R41: a surface with `alpha` is premultiplied ARGB8888 drawn
// over what lies below it: an icon whose alpha grows from the left, across two
// fills.
void TestTheAlphaSurfaceCaseMatchesItsReference() {
  constexpr std::uint32_t kIconWidth = 16;
  constexpr std::uint32_t kIconHeight = 8;
  constexpr std::uint32_t kFull = 255;
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "alpha",
                                      .width = 128,
                                      .height = 64,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  const std::vector<std::string> fills = {"button.fill", "accent"};
  for (std::uint32_t i = 0; i < 2; ++i) {
    auto box = Placed<app::SetBox>(i + 1, static_cast<std::int32_t>(i) * 64, 0,
                                   64, 64);
    box.container.fill = fills.at(i);
    Expect(trees.Apply(Added(i + 1, app::NodeKind::kBox)).has_value());
    Expect(trees.Apply(box).has_value());
  }
  std::vector<std::uint32_t> icon;
  for (std::uint32_t y = 0; y < kIconHeight; ++y) {
    for (std::uint32_t x = 0; x < kIconWidth; ++x) {
      const std::uint32_t alpha = x * kFull / (kIconWidth - 1);
      const auto premultiplied = [alpha](std::uint32_t channel) {
        return channel * alpha / kFull;
      };
      icon.push_back((alpha << 24U) | (premultiplied(kFull) << 16U) |
                     (premultiplied(64) << 8U) | premultiplied(64));
    }
  }
  Expect(trees.Apply(Added(3, app::NodeKind::kSurface)).has_value());
  auto surface = Placed<app::SetSurface>(3, 32, 16, 64, 32);
  surface.pixels.bytes = std::uint64_t{kIconWidth} * kIconHeight * 4;
  surface.pixel_width = kIconWidth;
  surface.pixel_height = kIconHeight;
  surface.stride = kIconWidth * 4;
  surface.alpha = true;
  Expect(trees
             .Apply(std::move(surface),
                    std::make_shared<const std::vector<std::uint32_t>>(
                        std::move(icon)))
             .has_value());
  (void)trees.Commit();
  Drawing drawing(Variant::kLight, 1);
  Expect(MatchesReference("alpha-surface",
                          drawing.Whole(trees.Committed(1)->tree)));
}

// Four pieces of 16 by 16 pixels in two rows of two, each shown `zoom` times
// its size, every pixel saying which piece and place it is.
void ApplyPieces(SceneTrees &trees, int zoom) {
  constexpr int kPixels = 16;
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "pieces",
                                      .width = 256,
                                      .height = 256,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  for (std::uint32_t piece = 0; piece < 4; ++piece) {
    std::vector<std::uint32_t> pixels;
    for (std::uint32_t y = 0; y < kPixels; ++y) {
      for (std::uint32_t x = 0; x < kPixels; ++x) {
        pixels.push_back((piece << 16U) | (y << 8U) | x);
      }
    }
    const int side = kPixels * zoom;
    Expect(trees.Apply(Added(piece + 1, app::NodeKind::kSurface)).has_value());
    auto surface = Placed<app::SetSurface>(
        piece + 1, static_cast<std::int32_t>(piece % 2) * side,
        static_cast<std::int32_t>(piece / 2) * side, side, side);
    surface.pixels.bytes = pixels.size() * sizeof(std::uint32_t);
    surface.pixel_width = kPixels;
    surface.pixel_height = kPixels;
    surface.stride = kPixels * 4;
    Expect(trees
               .Apply(std::move(surface),
                      std::make_shared<const std::vector<std::uint32_t>>(
                          std::move(pixels)))
               .has_value());
  }
  (void)trees.Commit();
}

// Covers: canvas-slider R25: pieces at 100, 200, 400 and 800% and scales 1
// and 2, each device pixel showing its source pixel.
void TestScaledPiecesShowEachSourcePixelExactly() {
  for (const int scale : {1, 2}) {
    for (const int zoom : {1, 2, 4, 8}) {
      SceneTrees trees(scale);
      ApplyPieces(trees, zoom);
      Drawing drawing(Variant::kLight, scale);
      const Image image = drawing.Whole(trees.Committed(1)->tree);
      const int grown = zoom * scale;
      const int side = 16 * grown;
      for (int y = 0; y < 2 * side; ++y) {
        for (int x = 0; x < 2 * side; ++x) {
          const auto piece =
              static_cast<std::uint32_t>((2 * (y / side)) + (x / side));
          const auto source_x = static_cast<std::uint32_t>((x % side) / grown);
          const auto source_y = static_cast<std::uint32_t>((y % side) / grown);
          Expect(image.At(x, y) ==
                 ((piece << 16U) | (source_y << 8U) | source_x));
        }
      }
    }
  }
}

// A text of one line in `colour` under `parent`, the child `parent + 100`.
void AddLabel(SceneTrees &trees, std::uint32_t parent, const std::string &label,
              const std::string &colour) {
  Expect(trees.Apply(Added(parent + 100, app::NodeKind::kText, parent))
             .has_value());
  app::SetText text;
  text.window = 1;
  text.node = parent + 100;
  text.text = label;
  text.font = "font.body";
  text.colour = colour;
  text.wrap = app::TextWrap::kNone;
  Expect(trees.Apply(text).has_value());
}

// The control states of a case: node `hover` hovered, `pressed` pressed, and
// `focus` and `also` focused.
solibre::display::StatesOf StatesOfCase(std::uint32_t hover,
                                        std::uint32_t pressed,
                                        std::uint32_t focus,
                                        std::uint32_t also) {
  return [hover, pressed, focus, also](solibre::display::NodeId node) {
    solibre::display::ControlStates states;
    states.hover = node == hover;
    states.pressed = node == pressed;
    states.focus = node == focus || node == also;
    return states;
  };
}

// A button of the toolkit's look at (x, y), 84 by 32, with its label.
void AddButton(SceneTrees &trees, std::uint32_t node, int x, int y,
               const std::string &label, bool enabled);

// A field message of the toolkit's look, with `text` and `placeholder`, as
// placed by `field`.
app::SetField WithFieldLook(app::SetField field, const std::string &text,
                            const std::string &placeholder) {
  field.container.fill = "field.fill";
  field.container.border = "field.border";
  field.container.border_width = 1;
  field.container.radius = "field.radius";
  field.container.padding_left = "8";
  field.container.padding_right = "8";
  field.text = text;
  field.placeholder = placeholder;
  field.font = "font.body";
  field.colour = "text.body";
  field.max_length = 200;
  return field;
}

// A field of the toolkit's look at (x, y), 220 by 32.
void AddField(SceneTrees &trees, std::uint32_t node, int x, int y,
              const std::string &text, const std::string &placeholder,
              bool enabled) {
  Expect(trees.Apply(Added(node, app::NodeKind::kField)).has_value());
  auto field = WithFieldLook(Placed<app::SetField>(node, x, y, 220, 32), text,
                             placeholder);
  field.item.enabled = enabled;
  Expect(trees.Apply(field).has_value());
}

// The controls in each state: five buttons (normal, hovered, pressed,
// disabled, focused) and five fields (empty, focused with its caret, with a
// selection, scrolled sideways, disabled).
void ControlsCase(Variant variant, const std::string &name) {
  using solibre::display::FieldDrawing;
  using solibre::display::FieldShown;
  using solibre::display::NodeId;
  using solibre::display::TextLayout;
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "controls",
                                      .width = 480,
                                      .height = 320,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  const std::array<const char *, 5> labels{"Normal", "Hovered", "Pressed",
                                           "Disabled", "Focused"};
  for (std::uint32_t i = 0; i < 5; ++i) {
    AddButton(trees, i + 1, 16 + (static_cast<int>(i) * 92), 16, labels.at(i),
              i != 3);
  }
  const std::string scrolled = "A long text that does not fit the field's box";
  AddField(trees, 11, 16, 80, "", "Empty", true);
  AddField(trees, 12, 16, 124, "Caret", "", true);
  AddField(trees, 13, 16, 168, "Selection", "", true);
  AddField(trees, 14, 16, 212, scrolled, "", true);
  AddField(trees, 15, 16, 256, "Disabled", "", false);
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(variant, 1);
  const solibre::display::StatesOf states = StatesOfCase(2, 3, 5, 12);
  const solibre::display::FieldsOf fields =
      [&](NodeId node, const TextLayout &layout,
          double inner) -> std::optional<FieldShown> {
    if (node < 12 || node > 14) {
      return std::nullopt;
    }
    const std::string &text =
        std::get<solibre::display::FieldProps>(tree.Find(node)->props).text;
    FieldDrawing field(text.size());
    FieldShown shown;
    if (node == 13) {
      field.Select(text.size(), 0);
    }
    shown.scroll = field.Scroll(layout, inner);
    shown.caret = field.Caret();
    shown.selection = field.Selection();
    return shown;
  };
  const Image image =
      drawing.Whole(tree, {.states = &states, .fields = &fields});
  Expect(image.width == 480 && image.height == 320);
  Expect(MatchesReference(name, image));
}

// Covers: toolkit-polish Q1: the controls case in both variants.
void TestTheControlsCaseMatchesItsReferences() {
  ControlsCase(Variant::kLight, "controls");
  ControlsCase(Variant::kDark, "controls-dark");
}

// A checkbox or a radio option at (x, y) under `parent`, 150 by 24, with its
// label; the label is the child `node + 100`.
void AddChoice(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
               int x, int y, app::ChoiceShape shape, app::ChoiceState state,
               const std::string &label, bool enabled = true) {
  Expect(trees.Apply(Added(node, app::NodeKind::kChoice, parent)).has_value());
  auto choice = Placed<app::SetChoice>(node, x, y, 150, 24);
  choice.container.padding_left = "24";
  choice.direction = app::Direction::kRow;
  choice.align = app::Align::kCentre;
  choice.shape = shape;
  choice.state = state;
  choice.item.enabled = enabled;
  Expect(trees.Apply(choice).has_value());
  AddLabel(trees, node, label, enabled ? "text.body" : "text.secondary");
}

// The pop-up menu of a select's options, `Blue` checked, drawn as the worker
// draws a menu window into `image` with its top left at (x, y).
void DrawSelectMenu(Drawing &drawing, Image &image, int x, int y) {
  constexpr int kMenuWidth = 160;
  constexpr int kMenuHeight = 115;
  auto menu = solibre::display::PopUpMenu::Make({{.item = 1,
                                                  .title = "Red",
                                                  .enabled = true,
                                                  .shortcut = "",
                                                  .checkable = true,
                                                  .checked = false},
                                                 {.item = 2,
                                                  .title = "Green",
                                                  .enabled = true,
                                                  .shortcut = "",
                                                  .checkable = true,
                                                  .checked = false},
                                                 {.item = 3,
                                                  .title = "Blue",
                                                  .enabled = true,
                                                  .shortcut = "",
                                                  .checkable = true,
                                                  .checked = true},
                                                 {.item = 0,
                                                  .title = "",
                                                  .enabled = true,
                                                  .shortcut = "",
                                                  .checkable = false,
                                                  .checked = false},
                                                 {.item = 4,
                                                  .title = "Purple",
                                                  .enabled = false,
                                                  .shortcut = "",
                                                  .checkable = true,
                                                  .checked = false}});
  Expect(menu.has_value());
  SceneTrees trees(2);
  Expect(trees
             .Apply(app::CreateWindow{.window = 2,
                                      .title = "menu",
                                      .width = kMenuWidth,
                                      .height = kMenuHeight,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false,
                                      .kind = app::WindowKind::kNormal,
                                      .x = 0,
                                      .y = 0,
                                      .anchor = -1})
             .has_value());
  for (const app::FromApp &message : menu->Build(2)) {
    Expect(trees.Apply(message).has_value());
  }
  (void)trees.Commit();
  const auto frame = drawing.Resolved(trees.Committed(2)->tree);
  const auto offset =
      (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width)) +
      static_cast<std::size_t>(x);
  solibre::display::DrawList list;
  const solibre::display::Region region(solibre::display::PixelRect{
      .x = 0, .y = 0, .width = kMenuWidth, .height = kMenuHeight});
  solibre::display::DrawFrame(list, frame, region);
  solibre::display::CpuRenderer renderer;
  solibre::display::PixelTarget target{
      .pixels = std::span(image.pixels).subspan(offset),
      .width = kMenuWidth,
      .height = kMenuHeight,
      .stride = image.width};
  renderer.Render(list, region, target);
}

// The choices in each state: checkboxes (off, on, mixed, hovered, focused,
// disabled off, on and mixed) and a radio group of four options (off, on,
// focused, disabled on), and a select closed with its menu open, `Blue`
// checked, beside a disabled select.
void ChoicesCase(Variant variant, const std::string &name) {
  using app::ChoiceShape;
  using app::ChoiceState;
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "controls 2",
                                      .width = 480,
                                      .height = 320,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  struct Row {
    ChoiceState state;
    const char *label;
    bool enabled;
  };
  const std::array<Row, 8> boxes{
      {{.state = ChoiceState::kOff, .label = "Off", .enabled = true},
       {.state = ChoiceState::kOn, .label = "On", .enabled = true},
       {.state = ChoiceState::kMixed, .label = "Mixed", .enabled = true},
       {.state = ChoiceState::kOn, .label = "Hovered", .enabled = true},
       {.state = ChoiceState::kOn, .label = "Focused", .enabled = true},
       {.state = ChoiceState::kOff, .label = "Disabled off", .enabled = false},
       {.state = ChoiceState::kOn, .label = "Disabled on", .enabled = false},
       {.state = ChoiceState::kMixed,
        .label = "Disabled mixed",
        .enabled = false}}};
  for (std::uint32_t i = 0; i < boxes.size(); ++i) {
    const Row &row = boxes.at(i);
    AddChoice(trees, i + 1, 0, 16, 16 + (static_cast<int>(i) * 32),
              ChoiceShape::kBox, row.state, row.label, row.enabled);
  }
  Expect(trees.Apply(Added(20, app::NodeKind::kBox)).has_value());
  Expect(trees.Apply(Placed<app::SetBox>(20, 240, 16, 200, 140)).has_value());
  const std::array<Row, 4> radios{
      {{.state = ChoiceState::kOff, .label = "First", .enabled = true},
       {.state = ChoiceState::kOn, .label = "Second", .enabled = true},
       {.state = ChoiceState::kOff, .label = "Third", .enabled = true},
       {.state = ChoiceState::kOn, .label = "Disabled on", .enabled = false}}};
  for (std::uint32_t i = 0; i < radios.size(); ++i) {
    const Row &row = radios.at(i);
    AddChoice(trees, 21 + i, 20, 0, static_cast<int>(i) * 32,
              ChoiceShape::kRadio, row.state, row.label, row.enabled);
  }
  AddButton(trees, 30, 240, 164, "Blue", true);
  AddButton(trees, 31, 336, 164, "Disabled", false);
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(variant, 1);
  const solibre::display::StatesOf states = StatesOfCase(4, 0, 5, 22);
  Image image = drawing.Whole(tree, {.states = &states});
  DrawSelectMenu(drawing, image, 240, 200);
  Expect(image.width == 480 && image.height == 320);
  Expect(MatchesReference(name, image));
}

// Covers: toolkit-polish R9, R12, R13, Q1: the choices case in both variants.
void TestTheChoicesCaseMatchesItsReferences() {
  ChoicesCase(Variant::kLight, "controls-2");
  ChoicesCase(Variant::kDark, "controls-2-dark");
}

// A split view (toolkit-showcase R9): a 200 wide pane, its divider hovered, and
// the content beside them with a button.
void TestTheSplitViewCaseMatchesItsReference() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "split view",
                                      .width = 480,
                                      .height = 200,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  Expect(trees.Apply(Added(2, app::NodeKind::kBox)).has_value());
  auto row = Placed<app::SetBox>(2, 0, 0, 480, 200);
  row.direction = app::Direction::kRow;
  Expect(trees.Apply(row).has_value());
  Expect(trees.Apply(Added(3, app::NodeKind::kBox, 2)).has_value());
  auto pane = Placed<app::SetBox>(3, 0, 0, 100, 200);
  pane.container.fill = "menu.fill";
  Expect(trees.Apply(pane).has_value());
  Expect(trees.Apply(Added(4, app::NodeKind::kDivider, 2)).has_value());
  auto divider = Placed<app::SetDivider>(4, 0, 0, 1, 200);
  divider.pane = 3;
  divider.width = 200;
  divider.min = 120;
  divider.max = 320;
  divider.item.enabled = true;
  Expect(trees.Apply(divider).has_value());
  Expect(trees.Apply(Added(5, app::NodeKind::kBox, 2)).has_value());
  auto content = Placed<app::SetBox>(5, 0, 0, 100, 200);
  content.item.grow = 1;
  Expect(trees.Apply(content).has_value());
  AddLabel(trees, 5, "Content", "text.body");
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(Variant::kLight, 1);
  const solibre::display::StatesOf states = StatesOfCase(4, 0, 0, 0);
  const Image image = drawing.Whole(tree, {.states = &states});
  Expect(image.width == 480 && image.height == 200);
  Expect(MatchesReference("split-view", image));
}

// A tooltip of a button (toolkit-showcase R47): below its button, and, for a
// button at the window's bottom edge, above it.
void TestTheTooltipCasesMatchTheirReferences() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "tooltip",
                                      .width = 320,
                                      .height = 160,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddButton(trees, 2, 20, 12, "Hover me", true);
  AddButton(trees, 3, 200, 124, "At the edge", true);
  Expect(
      trees
          .Apply(app::SetTooltip{
              .window = 1, .node = 2, .text = "A tooltip below", .beside = -1})
          .has_value());
  Expect(
      trees
          .Apply(app::SetTooltip{
              .window = 1,
              .node = 3,
              .text =
                  "A tooltip above the button at the window's edge, which is "
                  "too long to "
                  "fit the window's width and ends in an ellipsis",
              .beside = -1})
          .has_value());
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(Variant::kLight, 1);
  const solibre::display::StatesOf states = StatesOfCase(2, 0, 0, 0);
  const Image below = drawing.Whole(tree, {.states = &states}, 2);
  Expect(below.width == 320 && below.height == 160);
  Expect(MatchesReference("tooltip", below));
  const solibre::display::StatesOf other = StatesOfCase(3, 0, 0, 0);
  const Image above = drawing.Whole(tree, {.states = &other}, 3);
  Expect(MatchesReference("tooltip-edge", above));
}

// The switches of one panel at `x`, 120 by 160: five rows (normal, hovered,
// pressed, focused, disabled) of an off switch and an on one, node ids from
// `first`.
void AddSwitchPanel(SceneTrees &trees, std::uint32_t first, int x) {
  for (std::uint32_t row = 0; row < 5; ++row) {
    for (std::uint32_t column = 0; column < 2; ++column) {
      const std::uint32_t node = first + (row * 2) + column;
      Expect(trees.Apply(Added(node, app::NodeKind::kSwitch)).has_value());
      auto set =
          Placed<app::SetSwitch>(node, x + 10 + static_cast<int>(column * 60),
                                 8 + static_cast<int>(row * 30), 40, 24);
      set.on = column == 1;
      set.item.enabled = row != 4;
      Expect(trees.Apply(set).has_value());
    }
  }
}

// A copy of `image` whose columns from `from` on are those of `other`.
Image WithColumnsFrom(const Image &image, const Image &other, int from) {
  Image joined = image;
  for (int y = 0; y < image.height; ++y) {
    for (int x = from; x < image.width; ++x) {
      joined.pixels.at((static_cast<std::size_t>(y) *
                        static_cast<std::size_t>(image.width)) +
                       static_cast<std::size_t>(x)) = other.At(x, y);
    }
  }
  return joined;
}

// The switches in each state at a scale, light on the left and dark on the
// right: off and on, normal, hovered, pressed, focused and disabled.
Image SwitchCase(double scale) {
  using solibre::display::ControlStates;
  using solibre::display::NodeId;
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "switch",
                                      .width = 240,
                                      .height = 160,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddSwitchPanel(trees, 1, 0);
  AddSwitchPanel(trees, 11, 120);
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  const solibre::display::StatesOf states = [](NodeId node) {
    ControlStates held;
    const NodeId row = ((node - 1) % 10) / 2;
    held.hover = row == 1 || row == 2;
    held.pressed = row == 2;
    held.focus = row == 3;
    return held;
  };
  Drawing light(Variant::kLight, scale);
  Drawing dark(Variant::kDark, scale);
  const Image left = light.Whole(tree, {.states = &states});
  const Image right = dark.Whole(tree, {.states = &states});
  return WithColumnsFrom(left, right, left.width / 2);
}

// Covers: system-settings R20, R29
void TestTheSwitchCaseMatchesItsReferencesAtScalesOneAndTwo() {
  const Image one = SwitchCase(1);
  Expect(one.width == 240 && one.height == 160);
  Expect(MatchesReference("switch", one));
  const Image two = SwitchCase(2);
  Expect(two.width == 480 && two.height == 320);
  Expect(MatchesReference("switch-2", two));
}

// A row of a switch and its text at (8, y), 200 by 24, that is `enabled`: the
// row is node `node`, its switch `node + 1` and its text `node + 2`.
void AddSwitchRow(SceneTrees &trees, std::uint32_t node, int y,
                  const std::string &label, bool enabled) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox)).has_value());
  auto row = Placed<app::SetBox>(node, 8, y, 200, 24);
  row.item.enabled = enabled;
  Expect(trees.Apply(row).has_value());
  Expect(
      trees.Apply(Added(node + 1, app::NodeKind::kSwitch, node)).has_value());
  auto track = Placed<app::SetSwitch>(node + 1, 0, 0, 40, 24);
  track.on = true;
  Expect(trees.Apply(track).has_value());
  Expect(trees.Apply(Added(node + 2, app::NodeKind::kText, node)).has_value());
  auto text = Placed<app::SetText>(node + 2, 48, 4, 140, 16);
  text.text = label;
  text.font = "font.body";
  text.colour = "text.body";
  text.wrap = app::TextWrap::kNone;
  Expect(trees.Apply(text).has_value());
}

// An enabled switch with its text and one disabled through its row.
Image SwitchTextCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "switch text",
                                      .width = 216,
                                      .height = 80,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddSwitchRow(trees, 1, 8, "Wi-Fi", true);
  AddSwitchRow(trees, 11, 44, "Wi-Fi", false);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return drawing.Whole(trees.Committed(1)->tree);
}

// Covers: toolkit-polish R8, Q1: a switch's text draws in the shared disabled
// color when the switch is disabled, and as before when it is not, in both
// variants.
void TestTheSwitchTextCaseMatchesItsReferences() {
  Expect(MatchesReference("switch-text", SwitchTextCase(Variant::kLight)));
  Expect(MatchesReference("switch-text-dark", SwitchTextCase(Variant::kDark)));
}

// A box of `width` by 24 at (x, y), enabled or not, holding a text of
// `colour`; the text is the child `node + 100`.
void AddLabelBox(SceneTrees &trees, std::uint32_t node, int x, int y,
                 const std::string &label, const std::string &colour,
                 bool enabled) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox)).has_value());
  auto box = Placed<app::SetBox>(node, x, y, 100, 24);
  box.item.enabled = enabled;
  Expect(trees.Apply(box).has_value());
  AddLabel(trees, node, label, colour);
}

// A button of `fill`, with no fill when it is empty, at (x, y), 84 by 32,
// whose label is in `text`.
void AddRoleButton(SceneTrees &trees, std::uint32_t node, int x, int y,
                   const std::string &label, const std::string &fill,
                   const std::string &text, bool enabled) {
  Expect(trees.Apply(Added(node, app::NodeKind::kButton)).has_value());
  auto button = Placed<app::SetButton>(node, x, y, 84, 32);
  button.container.fill = fill;
  button.container.radius = "button.radius";
  button.direction = app::Direction::kRow;
  button.justify = app::Justify::kCentre;
  button.align = app::Align::kCentre;
  button.item.enabled = enabled;
  Expect(trees.Apply(button).has_value());
  AddLabel(trees, node, label, text);
}

void AddButton(SceneTrees &trees, std::uint32_t node, int x, int y,
               const std::string &label, bool enabled) {
  AddRoleButton(trees, node, x, y, label, "button.fill", "button.text",
                enabled);
}

// The shared disabled color in one variant: a text in each kind of color,
// disabled through its box and enabled; a destructive button and a link,
// disabled and enabled.
Image DisabledLooksCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "disabled",
                                      .width = 480,
                                      .height = 160,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  const std::array<std::pair<const char *, const char *>, 4> texts{
      {{"Body", "text.body"},
       {"Secondary", "text.secondary"},
       {"Token", "accent"},
       {"Hex", "#336699"}}};
  for (std::uint32_t i = 0; i < texts.size(); ++i) {
    const auto &[label, colour] = texts.at(i);
    const int x = 16 + (static_cast<int>(i) * 110);
    AddLabelBox(trees, i + 1, x, 16, label, colour, false);
    AddLabelBox(trees, i + 11, x, 56, label, colour, true);
  }
  AddRoleButton(trees, 21, 16, 104, "Delete", "button.destructive.fill",
                "button.destructive.text", true);
  AddRoleButton(trees, 22, 110, 104, "Delete", "button.destructive.fill",
                "button.destructive.text", false);
  AddRoleButton(trees, 23, 204, 104, "Link", "", "link.text", true);
  AddRoleButton(trees, 24, 298, 104, "Link", "", "link.text", false);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return drawing.Whole(trees.Committed(1)->tree);
}

// Covers: toolkit-polish R6, R7, R11, R14, Q1: a text disabled draws in the
// shared disabled color whatever color it was given, one enabled draws as
// before, a destructive button and a link have their disabled looks, in both
// variants.
void TestTheDisabledLooksCaseMatchesItsReferences() {
  const Image light = DisabledLooksCase(Variant::kLight);
  Expect(light.width == 480 && light.height == 160);
  Expect(MatchesReference("disabled-looks", light));
  Expect(MatchesReference("disabled-looks-dark",
                          DisabledLooksCase(Variant::kDark)));
}

// A text `node` of the body color at (16, y), 100 by 16, that names `control`
// when it is not -1.
void AddLinkedLabel(SceneTrees &trees, std::uint32_t node, int y,
                    const std::string &label, std::int32_t control) {
  Expect(trees.Apply(Added(node, app::NodeKind::kText)).has_value());
  auto text = Placed<app::SetText>(node, 16, y, 100, 16);
  text.text = label;
  text.font = "font.body";
  text.colour = "text.body";
  text.wrap = app::TextWrap::kNone;
  text.label_for = control;
  Expect(trees.Apply(text).has_value());
}

// A label dimmed by its control: three labels, the first linked to an enabled
// button, the second to a disabled one, the third to nothing.
Image LinkedLabelsCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "labels",
                                      .width = 240,
                                      .height = 136,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddRoleButton(trees, 2, 140, 8, "Open", "button.fill", "button.text", true);
  AddRoleButton(trees, 4, 140, 48, "Open", "button.fill", "button.text", false);
  AddLinkedLabel(trees, 1, 16, "Enabled", 2);
  AddLinkedLabel(trees, 3, 56, "Disabled", 4);
  AddLinkedLabel(trees, 5, 96, "Not linked", -1);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return drawing.Whole(trees.Committed(1)->tree);
}

// Covers: toolkit-polish R16, Q1: a label linked to a disabled control draws
// disabled, one linked to an enabled control and one linked to none as before,
// in both variants.
void TestTheLinkedLabelsCaseMatchesItsReferences() {
  Expect(MatchesReference("linked-labels", LinkedLabelsCase(Variant::kLight)));
  Expect(
      MatchesReference("linked-labels-dark", LinkedLabelsCase(Variant::kDark)));
}

// A list, node `node`, at (x, 16) of `width` by 288 with 100 rows of 32 units,
// and the rows in `held` built as boxes holding their numbers.
void AddList(SceneTrees &trees, std::uint32_t node, int x, int width,
             const std::set<std::uint32_t> &held) {
  Expect(trees.Apply(Added(node, app::NodeKind::kList)).has_value());
  auto list = Placed<app::SetList>(node, x, 16, width, 288);
  list.container.fill = "card.fill";
  list.container.border = "line";
  list.container.border_width = 1;
  list.container.radius = "card.radius";
  list.rows = 100;
  list.row_height = 32;
  Expect(trees.Apply(list).has_value());
  for (const std::uint32_t row : held) {
    const std::uint32_t id = (node * 1000) + row;
    Expect(trees.Apply(Added(id, app::NodeKind::kBox, node, row)).has_value());
    app::SetBox box;
    box.window = 1;
    box.node = id;
    box.container.fill = "list.row.fill";
    Expect(trees.Apply(box).has_value());
    Expect(trees.Apply(Added(id + 500, app::NodeKind::kText, id)).has_value());
    app::SetText text;
    text.window = 1;
    text.node = id + 500;
    text.item.x = 8;
    text.item.y = 6;
    text.text = "Row " + std::to_string(row);
    text.font = "font.body";
    text.colour = "text.body";
    text.wrap = app::TextWrap::kNone;
    Expect(trees.Apply(text).has_value());
  }
}

// Covers: toolkit-demo R40, R42: a list scrolled to row 40 of 100 with rows 45
// to 47 not built, which are drawn as placeholders, and its indicator.
void TestTheListCaseMatchesItsReference() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "list",
                                      .width = 320,
                                      .height = 320,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddList(trees, 1, 16, 288, {40, 41, 42, 43, 44, 48});
  (void)trees.Commit();
  Drawing drawing(Variant::kLight, 1);
  const solibre::display::ScrollsOf scrolls =
      [](std::uint32_t node) -> std::optional<solibre::display::ScrollShown> {
    if (node != 1) {
      return std::nullopt;
    }
    return solibre::display::ScrollShown{.y = {.offset = 40.0 * 32,
                                               .indicator = 1,
                                               .bar = 0,
                                               .thumb_hover = false,
                                               .thumb_pressed = false}};
  };
  const Image image = drawing.Whole(
      trees.Committed(1)->tree,
      {.states = nullptr, .fields = nullptr, .scrolls = &scrolls});
  Expect(image.width == 320 && image.height == 320);
  Expect(MatchesReference("list", image));
}

// Covers: toolkit-demo R72: three lists scrolled to row 40, each with its bar
// shown, the thumb normal, hovered and pressed.
void TestTheScrollBarCaseMatchesItsReference() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "bar",
                                      .width = 480,
                                      .height = 320,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  for (std::uint32_t i = 0; i < 3; ++i) {
    AddList(trees, i + 1, 16 + (static_cast<int>(i) * 154), 144,
            {40, 41, 42, 43, 44, 45, 46, 47, 48});
  }
  (void)trees.Commit();
  Drawing drawing(Variant::kLight, 1);
  const solibre::display::ScrollsOf scrolls =
      [](std::uint32_t node) -> std::optional<solibre::display::ScrollShown> {
    if (node < 1 || node > 3) {
      return std::nullopt;
    }
    return solibre::display::ScrollShown{.y = {.offset = 40.0 * 32,
                                               .indicator = 0,
                                               .bar = 1,
                                               .thumb_hover = node == 2,
                                               .thumb_pressed = node == 3}};
  };
  const Image image = drawing.Whole(
      trees.Committed(1)->tree,
      {.states = nullptr, .fields = nullptr, .scrolls = &scrolls});
  Expect(image.width == 480 && image.height == 320);
  Expect(MatchesReference("scroll-bar", image));
}

// The view of the two-way case, node 1, scrolled to (96, 72) with both its
// bars shown.
std::optional<solibre::display::ScrollShown> BothBarsShown(std::uint32_t node) {
  if (node != 1) {
    return std::nullopt;
  }
  solibre::display::ScrollShown shown;
  shown.x.offset = 96;
  shown.x.bar = 1;
  shown.y.offset = 72;
  shown.y.bar = 1;
  return shown;
}

// A two-way view of 208 by 168 whose content of 400 by 320 is scrolled to
// (96, 72), both its bars shown: four boxes of their own fills, two by two,
// so both offsets show.
Image ScrollBothCase(int scale, Variant variant) {
  SceneTrees trees(scale);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "scroll both",
                                      .width = 240,
                                      .height = 200,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  Expect(trees.Apply(Added(1, app::NodeKind::kScroll)).has_value());
  auto view = Placed<app::SetScroll>(1, 16, 16, 208, 168);
  view.container.fill = "card.fill";
  view.container.border = "line";
  view.container.border_width = 1;
  view.axes = app::ScrollAxes::kBoth;
  Expect(trees.Apply(view).has_value());
  Expect(trees.Apply(Added(2, app::NodeKind::kBox, 1)).has_value());
  Expect(trees.Apply(Placed<app::SetBox>(2, 0, 0, 400, 320)).has_value());
  const std::array<std::string_view, 4> fills = {"panel", "accent", "line",
                                                 "ink-soft"};
  for (std::uint32_t i = 0; i < fills.size(); ++i) {
    Expect(trees.Apply(Added(3 + i, app::NodeKind::kBox, 2)).has_value());
    auto box = Placed<app::SetBox>(3 + i, static_cast<int>(i % 2) * 200,
                                   static_cast<int>(i / 2) * 160, 200, 160);
    box.container.fill = fills.at(i);
    Expect(trees.Apply(box).has_value());
  }
  (void)trees.Commit();
  Drawing drawing(variant, scale);
  const solibre::display::ScrollsOf scrolls = BothBarsShown;
  return drawing.Whole(trees.Committed(1)->tree, {.scrolls = &scrolls});
}

// Covers: canvas-slider R30: a two-way view with both bars shown, at scales
// one and two, light and dark.
void TestTheScrollBothCaseMatchesItsReferences() {
  Expect(MatchesReference("scroll-both", ScrollBothCase(1, Variant::kLight)));
  Expect(
      MatchesReference("scroll-both-dark", ScrollBothCase(1, Variant::kDark)));
  Expect(MatchesReference("scroll-both-2", ScrollBothCase(2, Variant::kLight)));
  Expect(MatchesReference("scroll-both-dark-2",
                          ScrollBothCase(2, Variant::kDark)));
}

// A frame drawn from the damage of a commit is an offline match for a full
// redraw of the same tree (R27): draws the first state whole, then each
// change over it from its damage alone.
void ExpectDamageFramesMatch(Variant variant, double scale) {
  SceneTrees trees(scale);
  Client client("Notes", 3);
  static_cast<void>(
      client.Handle(app::Hello{.min_version = 13, .max_version = 13}));
  Feed(trees, client.Handle(app::Session{0}).send);
  Drawing drawing(variant, scale);
  ResolvedFrame held_frame = drawing.Resolved(trees.Committed(1)->tree);
  Image held = drawing.Whole(trees.Committed(1)->tree);
  const app::Region click{.window = 1,
                          .region = solibre::display::kButtonRegion,
                          .kind = app::RegionKind::kClicked};
  std::vector<app::FromWorker> events;
  events.emplace_back(click);
  events.emplace_back(
      app::Key{.window = 1, .keysym = 0x48, .text = "H", .pressed = true});
  events.emplace_back(
      app::Key{.window = 1, .keysym = 0x69, .text = "i", .pressed = true});
  events.emplace_back(click);
  events.emplace_back(
      app::Key{.window = 1, .keysym = 0xFF08, .text = "\b", .pressed = true});
  for (const app::FromWorker &event : events) {
    const solibre::display::CommitResult result =
        Feed(trees, client.Handle(event).send);
    Expect(result.changed.size() == 1);
    if (result.changed.size() != 1) {
      return;
    }
    const solibre::display::Tree &tree = trees.Committed(1)->tree;
    ResolvedFrame next = drawing.Resolved(tree);
    const Region damage =
        Diff(held_frame, next)
            .Intersect(solibre::display::BufferSize(tree, scale));
    Expect(!damage.Empty());
    Drawing::Render(next, damage, held);
    Expect(solibre::display::testing::OfflineMatch(held, drawing.Whole(tree)));
    held_frame = std::move(next);
  }
}

void TestEveryDamageFrameOfTheClientMatchesAFullRedraw() {
  ExpectDamageFramesMatch(Variant::kLight, 1);
}

void TestEveryDamageFrameOfTheClientMatchesAFullRedrawAtScaleOneAndAHalf() {
  ExpectDamageFramesMatch(Variant::kDark, 1.5);
}

// A grid of 100 rows by 12 columns in a window with its linked field over it: a
// few cells of text, numbers and an error, the selection on cell C2... (2, 1)
// with the text typed into it pending, both scroll bars, and the headers.
Image GridCase(double scale, Variant variant = Variant::kLight,
               bool focused = false, bool focus_ring = true) {
  using solibre::display::GridCells;
  using solibre::display::GridDrawn;
  using solibre::display::GridGroup;
  using solibre::display::GridPlace;
  using solibre::display::GridView;
  SceneTrees trees(1);
  // jscpd:ignore-start (the grid cases set their windows up alike)
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "grid",
                                      .width = 400,
                                      .height = 240,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddField(trees, 2, 8, 8, "", "Formula", true);
  Expect(trees.Apply(Added(4, app::NodeKind::kGrid)).has_value());
  // jscpd:ignore-end
  auto grid = Placed<app::SetGrid>(4, 8, 40, 384, 192);
  grid.rows = 100;
  grid.columns = 12;
  grid.item.enabled = true;
  grid.linked_field = 2;
  grid.item.selection_focus = focused;
  grid.item.focus_ring = focus_ring;
  Expect(trees.Apply(grid).has_value());
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(variant, scale);
  const solibre::display::StatesOf states =
      StatesOfCase(0, 0, focused ? 4 : 0, 0);
  solibre::display::scene::RopeAllocator &allocator =
      solibre::display::scene::DefaultRopeAllocator();
  GridCells cells(allocator);
  GridGroup group(allocator);
  const auto put = [&](std::uint32_t row, std::uint32_t column,
                       std::string_view text, app::CellKind kind) {
    Expect(
        group.Add({.row = row, .column = column, .kind = kind, .text = text}));
  };
  put(0, 0, "Item", app::CellKind::kStart);
  put(0, 1, "Count", app::CellKind::kEnd);
  put(0, 2, "Price", app::CellKind::kEnd);
  put(1, 0, "Apples", app::CellKind::kStart);
  put(1, 1, "12", app::CellKind::kNumber);
  put(1, 2, "0.5", app::CellKind::kNumber);
  put(2, 0, "Pears", app::CellKind::kStart);
  put(2, 1, "7", app::CellKind::kNumber);
  put(2, 2, "3.14159265358979", app::CellKind::kNumber);
  put(3, 0, "A very long text that is cut at its cell", app::CellKind::kStart);
  put(3, 2, "#DIV/0!", app::CellKind::kEnd);
  Expect(cells.Apply(group));
  GridDrawn drawn;
  GridView view(100, 12);
  view.SetBox(384, 192, 0);
  drawn.Select({.row = 2, .column = 1});
  drawn.SetPending("=A1+", true, false);
  const solibre::display::TextMeasure measure = [&](std::string_view text) {
    return drawing.Width(text);
  };
  const solibre::display::GridsOf grids =
      [&](solibre::display::NodeId node) -> std::optional<GridPlace> {
    if (node != 4) {
      return std::nullopt;
    }
    GridPlace place;
    place.shown = view.Shown(cells, drawn, measure, drawing.Scale(), 0);
    place.linked_field = 2;
    return place;
  };
  const Image image = drawing.Whole(tree, {.states = &states,
                                           .fields = nullptr,
                                           .scrolls = nullptr,
                                           .grids = &grids});
  Expect(image.width == static_cast<int>(400 * scale));
  return image;
}

// A grid of 100 rows by 12 columns, 400 by 240, with an edit open over the
// cell B2 (1, 1), a `kStart` cell holding `hello`, in the cell editor the grid
// holds, which has the focus and its caret after the text: the cell editor
// drawn as the cell, in the grid's fill with no border, radius or ring, and
// the selection's outline over it (grid-cell-editor R5, R7).
Image GridEditCase(double scale) {
  using solibre::display::FieldDrawing;
  using solibre::display::FieldShown;
  using solibre::display::GridCells;
  using solibre::display::GridDrawn;
  using solibre::display::GridGroup;
  using solibre::display::GridPlace;
  using solibre::display::GridView;
  using solibre::display::TextLayout;
  constexpr std::uint32_t kGridNode = 1;
  constexpr std::uint32_t kCellEditorNode = 2;
  const std::string text = "hello";
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "grid edit",
                                      .width = 400,
                                      .height = 240,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  Expect(trees.Apply(Added(kGridNode, app::NodeKind::kGrid)).has_value());
  auto grid = Placed<app::SetGrid>(kGridNode, 0, 0, 400, 240);
  grid.rows = 100;
  grid.columns = 12;
  grid.item.enabled = true;
  grid.item.focus_ring = false;
  grid.linked_field = -1;
  Expect(trees.Apply(grid).has_value());
  Expect(trees.Apply(Added(kCellEditorNode, app::NodeKind::kField, kGridNode))
             .has_value());
  Expect(trees.Apply(CellEditorField(kCellEditorNode, text)).has_value());
  (void)trees.Commit();
  const auto &tree = trees.Committed(1)->tree;
  Drawing drawing(Variant::kLight, scale);
  const solibre::display::StatesOf states =
      StatesOfCase(0, 0, kCellEditorNode, 0);
  solibre::display::scene::RopeAllocator &allocator =
      solibre::display::scene::DefaultRopeAllocator();
  GridCells cells(allocator);
  GridGroup group(allocator);
  Expect(group.Add(
      {.row = 0, .column = 0, .kind = app::CellKind::kStart, .text = "Item"}));
  Expect(group.Add(
      {.row = 1, .column = 1, .kind = app::CellKind::kStart, .text = text}));
  Expect(group.Add(
      {.row = 2, .column = 1, .kind = app::CellKind::kNumber, .text = "12"}));
  Expect(cells.Apply(group));
  GridDrawn drawn;
  GridView view(100, 12);
  view.SetBox(400, 240, 0);
  drawn.Select({.row = 1, .column = 1});
  const solibre::display::TextMeasure measure = [&](std::string_view cell) {
    return drawing.Width(cell);
  };
  const solibre::display::GridsOf grids =
      [&](solibre::display::NodeId node) -> std::optional<GridPlace> {
    if (node != kGridNode) {
      return std::nullopt;
    }
    GridPlace place;
    place.shown =
        view.Shown(cells, drawn, measure, drawing.Scale(), 0,
                   OpenCellEditor{.cell = drawn.Selected(), .text = text});
    place.cell_editor = kCellEditorNode;
    place.open = solibre::display::GridField::kCellEditor;
    return place;
  };
  const solibre::display::FieldsOf fields =
      [&](solibre::display::NodeId node, const TextLayout &layout,
          double inner) -> std::optional<FieldShown> {
    if (node != kCellEditorNode) {
      return std::nullopt;
    }
    FieldDrawing field(text.size());
    FieldShown shown;
    shown.scroll = field.Scroll(layout, inner);
    shown.caret = field.Caret();
    return shown;
  };
  const Image image = drawing.Whole(tree, {.states = &states,
                                           .fields = &fields,
                                           .scrolls = nullptr,
                                           .grids = &grids});
  Expect(image.width == static_cast<int>(400 * scale));
  return image;
}

// Covers: toolkit-polish R21, R55: a focused grid draws its selected cell's
// outline and no ring, so with its focus ring off it looks the same.
void TestAFocusedGridWithItsRingOffLooksAsWithItOn() {
  const auto same = [](const Image &a, const Image &b) {
    return a.width == b.width && a.height == b.height && a.pixels == b.pixels;
  };
  const Image light = GridCase(1, Variant::kLight, true, true);
  Expect(same(light, GridCase(1, Variant::kLight, true, false)));
  Expect(MatchesReference("grid-focus", light));
  const Image dark = GridCase(1, Variant::kDark, true, true);
  Expect(same(dark, GridCase(1, Variant::kDark, true, false)));
  Expect(MatchesReference("grid-focus-dark", dark));
}

// A focused grid of no rows and twelve columns, as a client can send one.
Image EmptyGridCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "empty grid",
                                      .width = 200,
                                      .height = 100,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddField(trees, 2, 8, 8, "", "Formula", true);
  Expect(trees.Apply(Added(4, app::NodeKind::kGrid)).has_value());
  auto grid = Placed<app::SetGrid>(4, 8, 40, 184, 52);
  grid.rows = 0;
  grid.columns = 12;
  grid.item.enabled = true;
  grid.linked_field = 2;
  Expect(trees.Apply(grid).has_value());
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  const solibre::display::StatesOf states = StatesOfCase(0, 0, 4, 0);
  return drawing.Whole(trees.Committed(1)->tree, {.states = &states});
}

// Covers: toolkit-polish R23, Q1: a focused grid with no rows draws the focus
// ring, in both variants.
void TestAFocusedGridWithNoRowsMatchesItsReferences() {
  Expect(MatchesReference("grid-empty", EmptyGridCase(Variant::kLight)));
  Expect(MatchesReference("grid-empty-dark", EmptyGridCase(Variant::kDark)));
}

// A box of `fill` and a 2-wide `line` border at (x, y), 96 by 60, with the
// radius 12 on the corners and the border on the edges that the bits name.
void AddShapedBox(SceneTrees &trees, std::uint32_t node, int x, int y,
                  std::uint8_t corners, std::uint8_t edges) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox)).has_value());
  auto box = Placed<app::SetBox>(node, x, y, 96, 60);
  box.container.fill = "panel";
  box.container.border = "line";
  box.container.border_width = 2;
  box.container.radius = "12";
  box.container.radius_corners = corners;
  box.container.border_edges = edges;
  Expect(trees.Apply(box).has_value());
}

// Containers choosing their corners and edges: one corner rounded, the top
// two, a border on the top edge alone at rounded corners, and a focused
// button whose top-left corner is square, so its ring is square there.
Image BoxShapesCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "shapes",
                                      .width = 464,
                                      .height = 168,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  constexpr std::uint8_t kTopLeft = 1;
  constexpr std::uint8_t kTopCorners = 3;
  constexpr std::uint8_t kAll = 15;
  constexpr std::uint8_t kTopEdge = 1;
  constexpr std::uint8_t kAllButTopLeft = 14;
  AddShapedBox(trees, 1, 16, 16, kTopLeft, kAll);
  AddShapedBox(trees, 2, 128, 16, kTopCorners, kAll);
  AddShapedBox(trees, 3, 240, 16, kAll, kTopEdge);
  AddShapedBox(trees, 4, 352, 16, kAll, kAll);
  Expect(trees.Apply(Added(5, app::NodeKind::kButton)).has_value());
  auto button = Placed<app::SetButton>(5, 16, 100, 96, 40);
  button.container.fill = "button.fill";
  button.container.radius = "12";
  button.container.radius_corners = kAllButTopLeft;
  Expect(trees.Apply(button).has_value());
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  const solibre::display::StatesOf states = StatesOfCase(0, 0, 5, 0);
  return drawing.Whole(trees.Committed(1)->tree, {.states = &states});
}

// Covers: toolkit-polish R53, Q1: a container with one corner rounded, the
// top two, its border on one edge at rounded corners, and a focus ring square
// at a corner that is off, in both variants.
void TestTheBoxShapesCaseMatchesItsReferences() {
  const Image light = BoxShapesCase(Variant::kLight);
  Expect(light.width == 464 && light.height == 168);
  Expect(MatchesReference("box-shapes", light));
  Expect(MatchesReference("box-shapes-dark", BoxShapesCase(Variant::kDark)));
}

// The committed window of `trees` drawn whole with the `focused` nodes
// focused, at the ring's room of 8.
Image WholeFocused(Drawing &drawing, SceneTrees &trees,
                   const std::set<std::uint32_t> &focused) {
  const solibre::display::StatesOf states =
      [&focused](solibre::display::NodeId node) {
        solibre::display::ControlStates control;
        control.focus = focused.contains(node);
        return control;
      };
  return drawing.Whole(trees.Committed(1)->tree, {.states = &states}, 8);
}

// A button of the toolkit's look at (x, y) of `width` by 32 under `parent`.
void AddInnerButton(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
                    int x, int y, int width) {
  Expect(trees.Apply(Added(node, app::NodeKind::kButton, parent)).has_value());
  auto button = Placed<app::SetButton>(node, x, y, width, 32);
  button.container.fill = "button.fill";
  button.container.radius = "12";
  Expect(trees.Apply(button).has_value());
}

// A box of the `panel` fill, with a `line` border when `border` is wide, at
// (x, y) of w by h under `parent`.
void AddPanel(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
              const std::array<int, 4> &place, std::uint8_t border) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto box = Placed<app::SetBox>(node, place.at(0), place.at(1), place.at(2),
                                 place.at(3));
  box.container.fill = "panel";
  box.container.border = "line";
  box.container.border_width = border;
  Expect(trees.Apply(box).has_value());
}

// Focus rings above their window's content: a field's ring with a later box
// over it, a button's cut by the scroll view that holds it, a button's under
// a tooltip, and a button's under an overlaid box.
Image RingOrderCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "ring-order",
                                      .width = 464,
                                      .height = 176,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddField(trees, 2, 16, 16, "Focused", "", true);
  AddPanel(trees, 3, 0, {16, 48, 220, 24}, 0);
  Expect(trees.Apply(Added(4, app::NodeKind::kScroll)).has_value());
  Expect(trees.Apply(Placed<app::SetScroll>(4, 256, 16, 100, 40)).has_value());
  AddPanel(trees, 5, 4, {0, 0, 100, 40}, 0);
  AddInnerButton(trees, 6, 5, 0, 4, 84);
  AddButton(trees, 8, 372, 16, "Tip", true);
  Expect(trees
             .Apply(app::SetTooltip{.window = 1,
                                    .node = 8,
                                    .text = "A tooltip over the ring",
                                    .beside = -1})
             .has_value());
  AddInnerButton(trees, 9, 0, 372, 60, 84);
  AddPanel(trees, 12, 0, {16, 100, 220, 68}, 0);
  AddInnerButton(trees, 10, 12, 0, 12, 84);
  Expect(trees.Apply(Added(11, app::NodeKind::kBox, 12)).has_value());
  auto overlay = Placed<app::SetBox>(11, 0, 0, 100, 24);
  overlay.item.overlay = app::Overlay::kBottomStart;
  overlay.container.fill = "panel";
  overlay.container.border = "line";
  overlay.container.border_width = 1;
  Expect(trees.Apply(overlay).has_value());
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return WholeFocused(drawing, trees, {2, 6, 9, 10});
}

// Covers: toolkit-polish R52, Q1: a focus ring above a later box, cut only by
// its scroll view, under a tooltip and under an overlaid box, in both
// variants.
void TestTheRingOrderCaseMatchesItsReferences() {
  const Image light = RingOrderCase(Variant::kLight);
  Expect(light.width == 464 && light.height == 176);
  Expect(MatchesReference("ring-order", light));
  Expect(MatchesReference("ring-order-dark", RingOrderCase(Variant::kDark)));
}

// A status bar's text, the secondary body text on one line ending in an
// ellipsis, as the toolkit sends it, under `parent`.
void AddBarText(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
                const std::string &label, std::uint16_t grow) {
  Expect(trees.Apply(Added(node, app::NodeKind::kText, parent)).has_value());
  auto text = Placed<app::SetText>(node, 0, 0, -1, -1);
  text.item.grow = grow;
  text.text = label;
  text.font = "font.body";
  text.colour = "text.secondary";
  text.wrap = app::TextWrap::kNone;
  text.overflow = app::Overflow::kEllipsis;
  text.max_lines = 1;
  Expect(trees.Apply(text).has_value());
}

// A short status bar under `parent`, as the toolkit sends it: 22 high, over
// the parent's bottom leading corner, with its border on its top and
// trailing edges and a curve at the corner they meet.
void AddShortBar(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
                 const std::string &label, bool hidden) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto bar = Placed<app::SetBox>(node, 0, 0, -1, 22);
  bar.item.overlay = app::Overlay::kBottomStart;
  bar.direction = app::Direction::kRow;
  bar.align = app::Align::kCentre;
  bar.hidden = hidden;
  bar.container.fill = "panel";
  bar.container.border = "line";
  bar.container.border_width = 1;
  bar.container.radius = "6";
  bar.container.border_edges = 3;
  bar.container.radius_corners = 2;
  bar.container.clip = true;
  bar.container.padding_top = "0";
  bar.container.padding_bottom = "0";
  bar.container.padding_left = "8";
  bar.container.padding_right = "8";
  Expect(trees.Apply(bar).has_value());
  AddBarText(trees, node + 1, node, label, 0);
}

// A panel `place` with a button over whose ring a short bar is drawn, or a
// panel with a short bar alone.
void AddShortBarPanel(SceneTrees &trees, std::uint32_t node,
                      const std::array<int, 4> &place, const std::string &label,
                      bool hidden) {
  AddPanel(trees, node, 0, place, 0);
  AddInnerButton(trees, node + 1, node, 0, 0, 84);
  AddShortBar(trees, node + 2, node, label, hidden);
}

// Short bars: one with a text over a focused button's ring (R52), one with a
// message too long for half its parent's width, which ends in an ellipsis,
// and one hidden.
Image ShortBarsCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "short bars",
                                      .width = 488,
                                      .height = 168,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddShortBarPanel(trees, 10, {16, 24, 220, 48}, "12 items", false);
  AddShortBarPanel(trees, 20, {252, 24, 220, 48},
                   "Copied 12 items to the Documents folder", false);
  AddShortBarPanel(trees, 30, {16, 104, 220, 48}, "", true);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return WholeFocused(drawing, trees, {11, 21, 31});
}

// Covers: toolkit-polish R27, R28, R32, R52, Q1: a short bar's text over a
// focus ring, a message ending in an ellipsis, and a hidden bar, in both
// variants.
void TestTheShortBarsCaseMatchesItsReferences() {
  const Image light = ShortBarsCase(Variant::kLight);
  Expect(light.width == 488 && light.height == 168);
  Expect(MatchesReference("status-bar-short", light));
  Expect(
      MatchesReference("status-bar-short-dark", ShortBarsCase(Variant::kDark)));
}

// A box of the toolkit's bar row look: a row of padding 0 8, a gap of 8 and
// its widgets centered, growing across its bar, hidden or not.
void AddBarRow(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
               bool hidden) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto row = Placed<app::SetBox>(node, 0, 0, -1, -1);
  row.item.grow = 1;
  row.direction = app::Direction::kRow;
  row.align = app::Align::kCentre;
  row.gap = "8";
  row.hidden = hidden;
  row.container.padding_top = "0";
  row.container.padding_bottom = "0";
  row.container.padding_left = "8";
  row.container.padding_right = "8";
  Expect(trees.Apply(row).has_value());
}

// A bar's edge line: a separator 1 high holding its line, the child `node + 1`.
void AddEdgeLine(SceneTrees &trees, std::uint32_t node, std::uint32_t parent) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto separator = Placed<app::SetBox>(node, 0, 0, -1, 1);
  separator.direction = app::Direction::kRow;
  separator.align = app::Align::kStretch;
  separator.item.role = "separator";
  Expect(trees.Apply(separator).has_value());
  Expect(trees.Apply(Added(node + 1, app::NodeKind::kBox, node)).has_value());
  auto line = Placed<app::SetBox>(node + 1, 0, 0, 0, -1);
  line.item.grow = 1;
  line.container.fill = "separator";
  Expect(trees.Apply(line).has_value());
}

// A full-width status bar under `parent` as the toolkit sends it, `height`
// high, whatever its parent aligns, with an edge line when `line`, and the
// node `node + 10` its message row: with a `message` that row is shown in
// place of the bar's widgets.
void AddFullBar(SceneTrees &trees, std::uint32_t node, std::uint32_t parent,
                int height, bool line, const std::string &message) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox, parent)).has_value());
  auto bar = Placed<app::SetBox>(node, 0, 0, -1, height);
  bar.direction = app::Direction::kColumn;
  bar.align = app::Align::kStretch;
  bar.item.align_self = app::AlignSelf::kStretch;
  bar.container.clip = true;
  Expect(trees.Apply(bar).has_value());
  if (line) {
    AddEdgeLine(trees, node + 1, node);
  }
  const bool has_message = !message.empty();
  AddBarRow(trees, node + 3, node, has_message);
  AddBarText(trees, node + 4, node + 3, "3 items", 1);
  AddBarText(trees, node + 5, node + 3, "42 KB", 0);
  AddBarRow(trees, node + 10, node, !has_message);
  AddBarText(trees, node + 11, node + 10, message, 0);
}

// Full-width bars in a parent that aligns its children at the start, small
// and large, with and without the edge line, and a message in place of the
// widgets of a small and of a large bar, too long to fit.
Image FullBarsCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "full bars",
                                      .width = 360,
                                      .height = 176,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  Expect(trees.Apply(Added(1, app::NodeKind::kBox)).has_value());
  auto parent = Placed<app::SetBox>(1, 0, 0, 360, 176);
  parent.direction = app::Direction::kColumn;
  parent.align = app::Align::kStart;
  parent.gap = "4";
  Expect(trees.Apply(parent).has_value());
  AddLabel(trees, 1, "Content", "text.body");
  const std::string message =
      "Couldn't copy 12 items to the Documents folder: the disk is full";
  AddFullBar(trees, 20, 1, 22, true, "");
  AddFullBar(trees, 40, 1, 32, false, "");
  AddFullBar(trees, 60, 1, 22, true, message);
  AddFullBar(trees, 80, 1, 32, false, message);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return drawing.Whole(trees.Committed(1)->tree);
}

// Covers: toolkit-polish R29, R30, R32, R45, Q1: full-width bars, small and
// large, with and without the edge line, in a start-aligned parent, and a
// message on each size, in both variants.
void TestTheFullWidthBarsCaseMatchesItsReferences() {
  const Image light = FullBarsCase(Variant::kLight);
  Expect(light.width == 360 && light.height == 176);
  Expect(MatchesReference("status-bar-full", light));
  Expect(
      MatchesReference("status-bar-full-dark", FullBarsCase(Variant::kDark)));
}

// A stack sidebar's pane of `width` in full mode as the toolkit sends it, at
// x: its search row stretches across the pane and the field grows in it.
void AddSidebarSearchPane(SceneTrees &trees, std::uint32_t node, int x,
                          int width) {
  Expect(trees.Apply(Added(node, app::NodeKind::kBox)).has_value());
  auto pane = Placed<app::SetBox>(node, x, 0, width, 64);
  pane.direction = app::Direction::kColumn;
  pane.container.fill = "menu.fill";
  Expect(trees.Apply(pane).has_value());
  Expect(trees.Apply(Added(node + 1, app::NodeKind::kBox, node)).has_value());
  auto row = Placed<app::SetBox>(node + 1, 0, 0, -1, -1);
  row.direction = app::Direction::kRow;
  row.item.shrink = 0;
  row.item.align_self = app::AlignSelf::kStretch;
  row.container.padding_top = "8";
  row.container.padding_right = "8";
  row.container.padding_bottom = "0";
  row.container.padding_left = "8";
  Expect(trees.Apply(row).has_value());
  Expect(
      trees.Apply(Added(node + 2, app::NodeKind::kBox, node + 1)).has_value());
  auto search = Placed<app::SetBox>(node + 2, 0, 0, -1, -1);
  search.direction = app::Direction::kRow;
  search.align = app::Align::kCentre;
  search.item.grow = 1;
  Expect(trees.Apply(search).has_value());
  Expect(trees.Apply(Added(node + 3, app::NodeKind::kField, node + 2))
             .has_value());
  auto field = WithFieldLook(Placed<app::SetField>(node + 3, 0, 0, -1, 32), "",
                             "Search");
  field.item.grow = 1;
  Expect(trees.Apply(field).has_value());
}

// Two sidebar panes, 160 and 300 wide, each with its search field filling the
// width between the pane's padding.
Image SidebarSearchCase(Variant variant) {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "sidebar",
                                      .width = 460,
                                      .height = 64,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  AddSidebarSearchPane(trees, 10, 0, 160);
  AddSidebarSearchPane(trees, 20, 160, 300);
  (void)trees.Commit();
  Drawing drawing(variant, 1);
  return drawing.Whole(trees.Committed(1)->tree);
}

// Covers: toolkit-polish R25, Q1: the search field fills the sidebar's width
// at two widths, in both variants.
void TestTheSidebarSearchCaseMatchesItsReferences() {
  const Image light = SidebarSearchCase(Variant::kLight);
  Expect(light.width == 460 && light.height == 64);
  Expect(MatchesReference("sidebar-search", light));
  Expect(MatchesReference("sidebar-search-dark",
                          SidebarSearchCase(Variant::kDark)));
}

// Covers: spreadsheet R13, R14, R16, R21
void TestTheGridCaseMatchesItsReferencesAtScalesOneAndTwo() {
  Expect(MatchesReference("grid", GridCase(1)));
  Expect(MatchesReference("grid-2", GridCase(2)));
}

// Covers: grid-cell-editor R13, R5, R7: the grid with an edit open over a cell
// matches its reference at scales one and two.
void TestTheGridEditCaseMatchesItsReferencesAtScalesOneAndTwo() {
  Expect(MatchesReference("grid-edit", GridEditCase(1)));
  Expect(MatchesReference("grid-edit-2", GridEditCase(2)));
}

// Covers: toolkit-polish R22, Q1: a grid without focus draws its selected
// cell's outline in the inactive role, in the light variant (`grid`, above) and
// the dark one.
void TestAnUnfocusedGridMatchesItsDarkReference() {
  Expect(MatchesReference("grid-dark", GridCase(1, Variant::kDark)));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheClientsWindowMatchesItsLightReference();
  TestTheClientsWindowMatchesItsDarkReference();
  TestTheClientsWindowMatchesItsReferenceAtScaleOneAndAHalf();
  TestTheTokensCaseMatchesItsReference();
  TestTheAlphaSurfaceCaseMatchesItsReference();
  TestScaledPiecesShowEachSourcePixelExactly();
  TestTheControlsCaseMatchesItsReferences();
  TestTheChoicesCaseMatchesItsReferences();
  TestTheSplitViewCaseMatchesItsReference();
  TestTheTooltipCasesMatchTheirReferences();
  TestTheSwitchCaseMatchesItsReferencesAtScalesOneAndTwo();
  TestTheSwitchTextCaseMatchesItsReferences();
  TestTheDisabledLooksCaseMatchesItsReferences();
  TestTheLinkedLabelsCaseMatchesItsReferences();
  TestTheListCaseMatchesItsReference();
  TestTheScrollBarCaseMatchesItsReference();
  TestTheScrollBothCaseMatchesItsReferences();
  TestTheGridCaseMatchesItsReferencesAtScalesOneAndTwo();
  TestTheGridEditCaseMatchesItsReferencesAtScalesOneAndTwo();
  TestAnUnfocusedGridMatchesItsDarkReference();
  TestAFocusedGridWithNoRowsMatchesItsReferences();
  TestAFocusedGridWithItsRingOffLooksAsWithItOn();
  TestTheBoxShapesCaseMatchesItsReferences();
  TestTheRingOrderCaseMatchesItsReferences();
  TestTheShortBarsCaseMatchesItsReferences();
  TestTheFullWidthBarsCaseMatchesItsReferences();
  TestTheSidebarSearchCaseMatchesItsReferences();
  TestEveryDamageFrameOfTheClientMatchesAFullRedraw();
  TestEveryDamageFrameOfTheClientMatchesAFullRedrawAtScaleOneAndAHalf();
  return check_status();
}
