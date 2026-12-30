// Covers: toolkit-demo R70, R69, R11, R12, R16, R18, R19, R43
//
// The worker's layout, text and animation against reference images, each an
// offline match: flexbox rows and columns, a paragraph at three widths and
// clipped with an ellipsis, seven scripts in the shipped fonts with the real
// Unicode edge, and a transition at 0, 50% and 100% of its duration on a fake
// clock. `make update-references` rewrites them.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "../../render/reference.h"
#include "../../text/font_files.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/text_layout.h"
#include "text/fonts.h"
#include "text/unicode.h"

// The numbers are the cases' sizes, boxes and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CpuRenderer;
using solibre::display::DrawList;
using solibre::display::Fonts;
using solibre::display::MappedText;
using solibre::display::PixelTarget;
using solibre::display::Region;
using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Unicode;
using solibre::display::WindowScene;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::ShippedTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

constexpr std::int64_t kMs = 1000;

// What a node looks like, with the defaults of an unset property.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that each case fills in.
struct Look {
  std::string fill;
  std::string border;
  int x = 0;
  int y = 0;
  int width = -1;
  int height = -1;
  int grow = 0;
  int shrink = 1;
  app::AlignSelf self = app::AlignSelf::kAuto;
  std::string gap = "0";
  std::string padding = "0";
  app::Direction direction = app::Direction::kNone;
  app::Justify justify = app::Justify::kStart;
  app::Align align = app::Align::kStart;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A window of `width` by `height` units drawn with the shipped theme and
// fonts at scale 1, with the real Unicode edge.
class Window {
 public:
  Window(int width, int height, double scale = 1)
      : trees_(scale),
        theme_(ShippedTheme()),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(Open(theme_, files_, scale)),
        layouter_(fonts_, unicode_, scale),
        scale_(scale) {
    Expect(trees_
               .Apply(app::CreateWindow{.window = 1,
                                        .title = "t",
                                        .width = width,
                                        .height = height,
                                        .min_width = 64,
                                        .min_height = 64,
                                        .resizable = false})
               .has_value());
    (void)trees_.Commit();
  }

  void Box(std::uint32_t node, std::uint32_t parent, const Look &look) {
    if (node != 0 && !Added(node)) {
      Add(app::NodeAdd{.window = 1,
                       .node = node,
                       .parent = parent,
                       .kind = app::NodeKind::kBox,
                       .row = 0,
                       .before = 0});
    }
    app::SetBox box;
    box.window = 1;
    box.node = node;
    box.item.x = look.x;
    box.item.y = look.y;
    box.item.width = look.width;
    box.item.height = look.height;
    box.item.grow = static_cast<std::uint16_t>(look.grow);
    box.item.align_self = look.self;
    box.container.fill = look.fill;
    box.container.border = look.border;
    box.container.border_width = look.border.empty() ? 0 : 1;
    box.container.radius = "4";
    box.container.padding_left = look.padding;
    box.container.padding_top = look.padding;
    box.container.padding_right = look.padding;
    box.container.padding_bottom = look.padding;
    box.direction = look.direction;
    box.justify = look.justify;
    box.align = look.align;
    box.gap = look.gap;
    Add(box);
  }

  void Text(std::uint32_t node, std::uint32_t parent, const std::string &text,
            const Look &look, app::TextWrap wrap = app::TextWrap::kWords,
            int max_lines = 0, app::Overflow overflow = app::Overflow::kClip,
            app::TextAlign align = app::TextAlign::kStart) {
    Add(app::NodeAdd{.window = 1,
                     .node = node,
                     .parent = parent,
                     .kind = app::NodeKind::kText,
                     .row = 0,
                     .before = 0});
    app::SetText set;
    set.window = 1;
    set.node = node;
    set.item.x = look.x;
    set.item.y = look.y;
    set.item.width = look.width;
    set.item.height = look.height;
    set.item.shrink = static_cast<std::uint16_t>(look.shrink);
    set.text = text;
    set.colour = "text.body";
    set.wrap = wrap;
    set.max_lines = static_cast<std::uint16_t>(max_lines);
    set.overflow = overflow;
    set.align = align;
    Add(set);
  }

  // Commits at `now`, telling the scene (made on the first commit).
  void Commit(std::int64_t now = 0) {
    const solibre::display::CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    const auto &tree = trees_.Committed(1)->tree;
    if (scene_ == nullptr) {
      scene_ = std::make_unique<WindowScene>(1, tree);
    }
    scene_->OnCommit(tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now, Style());
  }

  // The window drawn whole at `now`.
  [[nodiscard]] Image Drawn(std::int64_t now = 0) {
    Commit(now);
    const Region damage = scene_->Frame(now, Style());
    (void)damage;
    const auto &content = scene_->Shown().content;
    Image image(content.width, content.height, 0);
    DrawList list;
    scene_->Draw(list, Region(content));
    CpuRenderer renderer;
    PixelTarget target = image.Target();
    renderer.Render(list, Region(content), target);
    return image;
  }

  [[nodiscard]] SceneTrees &Trees() { return trees_; }

  // The window draws in `variant` from the next frame, once it has a scene.
  void UseVariant(solibre::display::Variant variant) {
    scene_->SetVariant(variant);
  }

  // A text area, node 1, of `width` by `height` at (`x`, `y`) in the mono
  // font, holding `text`, shown and focused, with a frame drawn.
  void TextArea(int x, int y, int width, int height, const std::string &text,
                bool focus_ring = true) {
    Add(app::NodeAdd{.window = 1,
                     .node = 1,
                     .parent = 0,
                     .kind = app::NodeKind::kTextArea,
                     .row = 0,
                     .before = 0});
    app::SetTextArea area;
    area.window = 1;
    area.node = 1;
    area.item.x = x;
    area.item.y = y;
    area.item.width = width;
    area.item.height = height;
    area.container.fill = "field.fill";
    area.container.border = "field.border";
    area.container.border_width = 1;
    area.container.radius = "4";
    area.container.padding_left = "8";
    area.container.padding_top = "8";
    area.container.padding_right = "8";
    area.container.padding_bottom = "8";
    area.font = "font.mono";
    area.colour = "text.body";
    area.item.enabled = true;
    area.item.focus_ring = focus_ring;
    Add(area);
    const auto keeper = std::make_shared<const std::string>(text);
    const std::string_view bytes(*keeper);
    app::SetAreaText set;
    set.window = 1;
    set.node = 1;
    Expect(trees_
               .Apply(std::move(set), {},
                      MappedText{.keeper = keeper, .bytes = bytes})
               .has_value());
    Commit(0);
    (void)scene_->Frame(0, Style());
    scene_->OnFocus(true, 0);
    (void)scene_->Frame(0, Style());
  }

  // A finger scrolls the area by `dy` device pixels, which shows its bar.
  void Scroll(int dy) {
    scene_->OnScroll(
        {.window = 1,
         .source = solibre::display::protocol::worker::ScrollSource::kFinger,
         .dx = 0,
         .dy = dy,
         .stop = false},
        0);
    (void)scene_->Frame(0, Style());
  }

  // The pointer, at (`x`, `y`) device pixels, with the left button.
  // The scene tells the app where it was pressed and dragged, as a paragraph
  // and a place in it; the toolkit makes the selection of it, and so does
  // this, from the lines shown, and the area draws it.
  void Pointer(solibre::display::protocol::worker::PointerKind kind, int x,
               int y) {
    scene_->OnPointer(
        {.window = 1,
         .kind = kind,
         .button = solibre::display::protocol::worker::Button::kLeft,
         .x = x * 256,
         .y = y * 256,
         .time = 0},
        0, Style());
    (void)scene_->Frame(0, Style());
    for (const auto &pointer : scene_->TakeTextPointers()) {
      if (pointer.kind == app::TextPointerKind::kRelease) {
        continue;
      }
      const std::size_t byte =
          ByteAt(x * scale_, y * scale_, pointer.paragraph);
      if (pointer.kind == app::TextPointerKind::kPress) {
        anchor_ = byte;
      }
      caret_ = byte;
    }
  }

  // The selection of the presses and drags so far is the area's.
  void Select() {
    Add(app::SetCaret{
        .window = 1, .node = 1, .caret = caret_, .anchor = anchor_});
    Commit();
    (void)scene_->Frame(0, Style());
  }

 private:
  // The byte of the grapheme boundary nearest the device pixel (`x`, `y`) in
  // the lines shown, the paragraph they are of starting at `paragraph`.
  [[nodiscard]] std::size_t ByteAt(double x, double y,
                                   std::size_t paragraph) const {
    for (const auto &node : scene_->Shown().nodes) {
      for (const auto &shown : node.area_lines) {
        const auto &line = shown.layout->lines.at(shown.index);
        if (y < shown.origin.y || y >= shown.origin.y + line.height) {
          continue;
        }
        const double from_left = x - shown.origin.x;
        std::size_t best = line.begin;
        double nearest = 1e18;
        for (const auto &stop : shown.layout->stops) {
          const double gap = std::abs(stop.x - from_left);
          if (stop.line == shown.index && gap < nearest) {
            nearest = gap;
            best = stop.byte;
          }
        }
        return paragraph + best;
      }
    }
    return paragraph;
  }

  template <typename Message>
  void Add(Message message) {
    if constexpr (requires { message.node; }) {
      seen_.insert(message.node);
    }
    Expect(trees_.Apply(std::move(message)).has_value());
  }
  [[nodiscard]] bool Added(std::uint32_t node) const {
    return seen_.contains(node);
  }
  Styling Style() {
    return {.theme = &theme_, .text = &layouter_, .unicode = &unicode_};
  }

  static Fonts Open(const Theme &theme, MemoryFonts &files, double scale) {
    auto fonts = Fonts::Load(theme, scale, files);
    Expect(fonts.has_value());
    return std::move(*fonts);
  }

  SceneTrees trees_;
  Theme theme_;
  MemoryFonts files_;
  Fonts fonts_;
  Unicode unicode_;
  TextLayouter layouter_;
  std::unique_ptr<WindowScene> scene_;
  std::set<std::uint32_t> seen_;
  double scale_;
  std::size_t anchor_ = 0;
  std::size_t caret_ = 0;
};

Look Row(app::Justify justify, app::Align align) {
  Look look;
  look.direction = app::Direction::kRow;
  look.justify = justify;
  look.align = align;
  look.gap = "8";
  look.padding = "8";
  look.fill = "card.fill";
  look.border = "line";
  look.height = 64;
  return look;
}

// Rows and columns of fixed and growing boxes with each justify, align, gap
// and padding.
void TestTheLayoutCaseMatchesItsReference() {
  Window window(640, 400);
  Look root;
  root.direction = app::Direction::kColumn;
  root.align = app::Align::kStretch;
  root.gap = "12";
  root.padding = "16";
  window.Box(0, 0, root);
  const std::array justifies{app::Justify::kStart, app::Justify::kCentre,
                             app::Justify::kEnd, app::Justify::kSpaceBetween};
  const std::array aligns{app::Align::kStart, app::Align::kCentre,
                          app::Align::kEnd, app::Align::kStretch};
  const std::array<const char *, 3> colours{"accent", "button.fill", "line"};
  std::uint32_t node = 1;
  for (std::size_t i = 0; i < 4; ++i) {
    const std::uint32_t row = node++;
    window.Box(row, 0, Row(justifies.at(i), aligns.at(i)));
    for (int box = 0; box < 3; ++box) {
      Look item;
      item.width = box == 1 && i == 0 ? 0 : 60 + (box * 30);
      item.height = i == 3 ? -1 : 24 + (box * 8);
      item.grow = box == 1 && i == 0 ? 1 : 0;
      item.fill = colours.at(static_cast<std::size_t>(box));
      window.Box(node++, row, item);
    }
  }
  Expect(MatchesReference("layout", window.Drawn()));
}

const char *const kParagraph =
    "The quick brown fox jumps over the lazy dog, and then it does so again "
    "until the line has to wrap.";

// The demo's paragraph at 400, 240 and 120 units wide, and with two lines and
// an ellipsis.
void TestTheTextWrapCaseMatchesItsReference() {
  Window window(480, 320);
  Look root;
  root.direction = app::Direction::kColumn;
  root.gap = "4";
  root.padding = "6";
  window.Box(0, 0, root);
  std::uint32_t node = 1;
  const std::array widths{400, 240, 160, 240};
  for (std::size_t i = 0; i < widths.size(); ++i) {
    Look look;
    look.width = widths.at(i);
    look.shrink = 0;
    window.Text(node++, 0, kParagraph, look, app::TextWrap::kWords,
                i == 3 ? 2 : 0,
                i == 3 ? app::Overflow::kEllipsis : app::Overflow::kClip);
  }
  Expect(MatchesReference("text-wrap", window.Drawn()));
}

// Seven scripts, each line in the font that has its letters, and a
// right-to-left paragraph aligned to the start.
void TestTheTextScriptsCaseMatchesItsReference() {
  Window window(480, 200);
  Look root;
  root.direction = app::Direction::kRow;
  root.gap = "16";
  root.padding = "10";
  window.Box(0, 0, root);
  Look column;
  column.direction = app::Direction::kColumn;
  column.gap = "6";
  window.Box(1, 0, column);
  window.Box(2, 0, column);
  const std::array<const char *, 4> left{
      "Latin: Hello, world",
      "Greek: \xCE\x93\xCE\xB5\xCE\xB9\xCE\xB1 \xCF\x83\xCE\xBF\xCF\x85",
      "Cyrillic: \xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82",
      "Thai: "
      "\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0\xB8\x94\xE0\xB8"
      "\xB5"};
  std::uint32_t node = 3;
  for (const char *line : left) {
    window.Text(node++, 1, line, {}, app::TextWrap::kNone);
  }
  window.Text(node++, 2,
              "Arabic: \xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 "
              "\xD8\xA8\xD8\xA7\xD9\x84\xD8\xB9\xD8\xA7\xD9\x84\xD9\x85",
              {}, app::TextWrap::kNone);
  window.Text(node++, 2,
              "Hebrew: \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D "
              "\xD7\xA2\xD7\x95\xD7\x9C\xD7\x9D",
              {}, app::TextWrap::kNone);
  window.Text(node++, 2,
              "Devanagari: "
              "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0"
              "\xA5\x87",
              {}, app::TextWrap::kNone);
  Look paragraph;
  paragraph.width = 200;
  window.Text(
      node++, 2,
      "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D \xD7\xA2\xD7\x95\xD7\x9C\xD7\x9D "
      "\xD7\x9E\xD7\x94 \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9E\xD7\x9A "
      "\xD7\x94\xD7\x99\xD7\x95\xD7\x9D \xD7\x95\xD7\x9E\xD7\x94 "
      "\xD7\xA7\xD7\x95\xD7\xA8\xD7\x94",
      paragraph, app::TextWrap::kWords);
  Expect(MatchesReference("text-scripts", window.Drawn()));
}

// A fill's transition on a fake clock: three boxes changed at different times
// are, at one time, at 100%, 50% and 0% of their transitions.
void TestTheAnimationCaseMatchesItsReference() {
  Window window(320, 120);
  window.Box(0, 0, {});
  for (std::uint32_t node = 1; node <= 3; ++node) {
    Look box;
    box.x = 10 + static_cast<int>(node - 1) * 104;
    box.y = 10;
    box.width = 96;
    box.height = 100;
    box.fill = "#e04040";
    window.Box(node, 0, box);
    Expect(window.Trees()
               .Apply(app::SetTransition{.window = 1,
                                         .node = node,
                                         .property = app::Property::kFill,
                                         .duration = "1000",
                                         .easing = app::Easing::kLinear})
               .has_value());
  }
  window.Commit(0);
  const auto change = [&](std::uint32_t node, std::int64_t at) {
    Look box;
    box.x = 10 + static_cast<int>(node - 1) * 104;
    box.y = 10;
    box.width = 96;
    box.height = 100;
    box.fill = "#4060e0";
    window.Box(node, 0, box);
    window.Commit(at);
  };
  // Box 3 changes at 0, box 2 at 500 ms, box 1 at 1,000 ms; all drawn at 1,000.
  change(3, 0);
  change(2, 500 * kMs);
  change(1, 1000 * kMs);
  Expect(MatchesReference("animation", window.Drawn(1000 * kMs)));
}

// A text area of mono text with a tab, a line that wraps, a right-to-left
// word, a control, a selection across two lines, the caret and the scroll bar,
// at scales 1 and 2.
void TestTheTextAreaCasesMatchTheirReferences() {
  using Kind = solibre::display::protocol::worker::PointerKind;
  std::string text =
      "Text area\n\tA tab, then a line that is long enough to wrap onto a "
      "second visual line.\n"
      "A word \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D and a control \x01 in it\n";
  for (int i = 1; i <= 12; ++i) {
    text += "Line " + std::to_string(i) + "\n";
  }
  for (const double scale : {1.0, 2.0}) {
    Window window(320, 200, scale);
    window.Box(0, 0, {});
    window.TextArea(16, 16, 288, 168, text);
    const auto at = [scale](int units) {
      return static_cast<int>(units * scale);
    };
    window.Pointer(Kind::kMotion, at(30), at(50));
    window.Scroll(at(12));
    window.Pointer(Kind::kPress, at(30), at(50));
    window.Pointer(Kind::kMotion, at(110), at(66));
    window.Pointer(Kind::kRelease, at(110), at(66));
    window.Select();
    Expect(MatchesReference(scale == 1.0 ? "text-area" : "text-area-2",
                            window.Drawn()));
  }
}

// Covers: toolkit-polish R55, Q1: a focused text area whose focus ring is off
// draws no ring, in both variants.
void TestTheTextAreaWithItsRingOffMatchesItsReferences() {
  const std::string text = "Text area\nIts focus ring is off";
  for (const bool dark : {false, true}) {
    Window window(320, 120);
    window.Box(0, 0, {});
    window.TextArea(16, 16, 288, 88, text, false);
    if (dark) {
      window.UseVariant(solibre::display::Variant::kDark);
    }
    Expect(MatchesReference(
        dark ? "text-area-no-ring-dark" : "text-area-no-ring", window.Drawn()));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheTextAreaWithItsRingOffMatchesItsReferences();
  TestTheTextAreaCasesMatchTheirReferences();
  TestTheLayoutCaseMatchesItsReference();
  TestTheTextWrapCaseMatchesItsReference();
  TestTheTextScriptsCaseMatchesItsReference();
  TestTheAnimationCaseMatchesItsReference();
  return check_status();
}
