// Covers: grid-cell-editor R3, R5, R6, R7
//
// A grid with the cell editor it holds as a child, as the toolkit makes it:
// where the worker puts it over its cell, when it is hidden, the outline that
// marks the cell, and where its text sits inside its padding.
// jscpd:ignore-start (the includes, names and rig are the other window scene
// tests')
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "cell_editor_field.h"
#include "core/frame.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/grid_geometry.h"
#include "scene/keysyms.h"
#include "scene/text_layout.h"

// The numbers are the cases' boxes, cells and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::ColourRole;
using solibre::display::CommitResult;
using solibre::display::DrawGlyphs;
using solibre::display::DrawList;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::FocusRequest;
using solibre::display::GridAnswer;
using solibre::display::PointF;
using solibre::display::Region;
using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::WindowScene;
using solibre::display::scene::kGridCellPadding;
using solibre::display::testing::Added;
using solibre::display::testing::CellEditorField;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
using solibre::display::testing::FixedWindow;

constexpr std::int64_t kNow = 1000;
// Longer than a scroll takes to glide to its end.
constexpr std::int64_t kGlide = 2000;
constexpr std::uint32_t kLinked = 3;
constexpr std::uint32_t kCell = 4;
constexpr std::uint32_t kGrid = 5;
constexpr std::uint32_t kScroll = 6;
constexpr std::uint32_t kContent = 7;
constexpr std::uint32_t kSpacer = 8;

// Window 1 of 400 by 300 holding a linked field 3 at (0, 0) and a grid 5 of
// 100 rows by 30 columns at (0, 40), 300 by 200, whose child is the cell
// editor 4, with the look the toolkit gives it: the grid's fill, no border,
// radius or ring, and the cell padding at the sides.
class Rig {
 public:
  // With `in_scroll` the grid is 300 units down in a scroll box 100 high, so
  // it is wholly out of view.
  explicit Rig(double scale = 1, bool in_scroll = false)
      : trees_(1),
        shaper_(scale),
        layouter_(shaper_, unicode_, scale),
        theme_(SampleTheme()),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Expect(trees_.Apply(FixedWindow(400, 300)).has_value());
    Expect(trees_.Apply(Added(kLinked, app::NodeKind::kField)).has_value());
    auto linked = Placed<app::SetField>(kLinked, 0, 0, 100, 20);
    linked.max_length = 1024;
    linked.item.enabled = true;
    Expect(trees_.Apply(linked).has_value());
    std::uint32_t parent = 0;
    int top = 40;
    if (in_scroll) {
      Expect(trees_.Apply(Added(kScroll, app::NodeKind::kScroll)).has_value());
      Expect(trees_.Apply(Placed<app::SetScroll>(kScroll, 0, 20, 400, 100))
                 .has_value());
      Expect(trees_.Apply(Added(kContent, app::NodeKind::kBox, kScroll))
                 .has_value());
      auto content = Placed<app::SetBox>(kContent, 0, 0, 400, 600);
      content.direction = app::Direction::kColumn;
      Expect(trees_.Apply(content).has_value());
      Expect(trees_.Apply(Added(kSpacer, app::NodeKind::kBox, kContent))
                 .has_value());
      Expect(trees_.Apply(Placed<app::SetBox>(kSpacer, 0, 0, 400, 300))
                 .has_value());
      parent = kContent;
      top = 0;
    }
    Expect(
        trees_.Apply(Added(kGrid, app::NodeKind::kGrid, parent)).has_value());
    Expect(trees_.Apply(GridMessage(top, !in_scroll)).has_value());
    Expect(
        trees_.Apply(Added(kCell, app::NodeKind::kField, kGrid)).has_value());
    SetCellEditorText("");
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    (void)scene_->Frame(kNow, styling_);
    scene_->OnFocus(true, kNow);
    (void)scene_->Frame(kNow, styling_);
    if (in_scroll) {
      // Enabled only now, as an enabled grid would have the first focus,
      // which scrolls it into view.
      Expect(trees_.Apply(GridMessage(top, true)).has_value());
      Commit();
    }
  }

  static app::SetGrid GridMessage(int top, bool enabled) {
    auto grid = Placed<app::SetGrid>(kGrid, 0, top, 300, 200);
    grid.rows = 100;
    grid.columns = 30;
    grid.item.enabled = enabled;
    grid.linked_field = kLinked;
    return grid;
  }

  // The cell editor's look, holding `text`.
  void SetCellEditorText(const std::string &text) {
    Expect(trees_.Apply(CellEditorField(kCell, text)).has_value());
  }

  // The app's cells, committed, answered and shown.
  void SetCell(std::uint32_t row, std::uint32_t column, const std::string &text,
               app::CellKind kind = app::CellKind::kStart) {
    app::SetCells set;
    set.window = 1;
    set.node = kGrid;
    set.cells.push_back({.row = row,
                         .column = column,
                         .kind = kind,
                         .bytes = static_cast<std::uint32_t>(text.size())});
    set.texts = text;
    Expect(trees_.Apply(set).has_value());
    Commit();
  }

  // What the app asked of the grid, committed and told to the scene.
  template <typename Message>
  void Ask(const Message &message) {
    Expect(trees_.Apply(message).has_value());
    Commit();
  }

  // The app's opening of an edit of the cell at `row` and `column` in the
  // field `field`.
  void Open(std::uint32_t field, std::uint32_t row = 0,
            std::uint32_t column = 0) {
    Ask(app::OpenEdit{.window = 1,
                      .node = kGrid,
                      .row = row,
                      .column = column,
                      .field = field,
                      .text = ""});
  }

  void Commit() {
    const CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(1)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now_, styling_);
    for (const GridAnswer &answer : result.grids) {
      scene_->OnGrid(answer, now_, styling_);
    }
    for (const FocusRequest &request : result.focus) {
      scene_->RequestFocus(request.node);
    }
    // A focus the app asked for is given in this frame and shown in the next.
    (void)scene_->Frame(now_, styling_);
    (void)scene_->Frame(now_, styling_);
  }

  // The glyph origins of the grid's first text, in device pixels: the grid
  // draws its cells' texts before its headers', so with one cell showing text
  // it is that cell's.
  [[nodiscard]] std::vector<PointF> CellTextOrigins() const {
    std::vector<PointF> origins;
    for (const auto &part : Node(kGrid).grid_parts) {
      if (part.text == nullptr) {
        continue;
      }
      for (const auto &line : part.text->lines) {
        for (const auto &placed : line.runs) {
          origins.push_back({.x = part.origin.x + line.x + placed.x,
                             .y = part.origin.y + line.top + line.ascender});
        }
      }
      break;
    }
    return origins;
  }

  // The glyph origins of the cell editor's text, in device pixels.
  [[nodiscard]] std::vector<PointF> CellEditorTextOrigins() const {
    std::vector<PointF> origins;
    const auto &node = Node(kCell);
    if (node.text == nullptr) {
      return origins;
    }
    for (const auto &line : node.text->lines) {
      for (const auto &placed : line.runs) {
        origins.push_back({.x = node.text_origin.x + line.x + placed.x,
                           .y = node.text_origin.y + line.top + line.ascender});
      }
    }
    return origins;
  }

  // The x of the first glyph origin of the cell editor's text.
  [[nodiscard]] double FirstCellEditorTextX() const {
    const auto origins = CellEditorTextOrigins();
    Expect(!origins.empty());
    return origins.empty() ? 0.0 : origins.front().x;
  }

  // The app's drawing of `text` as the first cell's commit, after the pending
  // text it drew is gone.
  void DrawCommitOfFirstCell(const std::string &text) {
    Ask(app::GridDrawPending{
        .window = 1, .node = kGrid, .present = false, .text = ""});
    Ask(app::GridDrawCommit{.window = 1,
                            .node = kGrid,
                            .row = 0,
                            .column = 0,
                            .after_input = false,
                            .text = text});
  }

  // The edit of the first cell of row 0 open in the cell editor, holding
  // `text` with the caret at its end.
  void OpenWith(const std::string &text) {
    Open(kCell);
    Ask(app::SetFieldText{.window = 1,
                          .node = kCell,
                          .text = text,
                          .caret = text.size(),
                          .anchor = text.size()});
  }

  // A press and release of the left button at (`x`, `y`), in window units.
  void Click(double x, double y) {
    constexpr int kPoints = 256;
    for (const auto kind :
         {worker::PointerKind::kPress, worker::PointerKind::kRelease}) {
      scene_->OnPointer(
          worker::Pointer{.window = 1,
                          .kind = kind,
                          .button = worker::Button::kLeft,
                          .x = static_cast<std::int32_t>(x * kPoints),
                          .y = static_cast<std::int32_t>(y * kPoints),
                          .time = static_cast<std::uint64_t>(now_)},
          now_, styling_);
    }
    (void)scene_->Frame(now_, styling_);
  }

  [[nodiscard]] std::vector<app::GridPointer> GridPointers() {
    return scene_->TakeGridPointers();
  }
  [[nodiscard]] std::vector<app::TextPointer> TextPointers() {
    return scene_->TakeTextPointers();
  }

  // A press and release of `keysym`.
  void Press(std::uint32_t keysym) {
    for (const bool pressed : {true, false}) {
      (void)scene_->OnKey(
          worker::Key{
              .window = 1, .keysym = keysym, .text = "", .pressed = pressed},
          now_, styling_);
    }
    (void)scene_->Frame(now_, styling_);
  }

  [[nodiscard]] std::optional<std::uint32_t> Focused() const {
    return scene_->FocusedControl();
  }

  void WindowFocus(bool focused) {
    scene_->OnFocus(focused, now_);
    (void)scene_->Frame(now_, styling_);
  }

  // The commands that draw the whole window.
  [[nodiscard]] DrawList Drawn() const {
    DrawList list;
    scene_->Draw(list, Region(scene_->Shown().content));
    return list;
  }

  // The place in `list` of the first fill of the sample theme's `role` that
  // is a plain rectangle, or the list's size when it has none.
  [[nodiscard]] static std::size_t FirstStrip(const DrawList &list,
                                              ColourRole role) {
    const auto wanted = SampleColour(role, Variant::kLight);
    for (std::size_t i = 0; i < list.size(); ++i) {
      const auto *fill = std::get_if<FillRect>(&list.at(i));
      if (fill != nullptr && fill->colour == wanted) {
        return i;
      }
    }
    return list.size();
  }

  // The clips of the glyph runs drawn over the cell editor's box.
  [[nodiscard]] std::vector<solibre::display::PixelRect> GlyphClipsOver(
      const DrawList &list) const {
    const auto &box = Node(kCell).device;
    std::vector<solibre::display::PixelRect> clips;
    for (const auto &command : list) {
      const auto *glyphs = std::get_if<DrawGlyphs>(&command);
      if (glyphs != nullptr && glyphs->clip &&
          !solibre::display::Intersect(*glyphs->clip, box).Empty()) {
        clips.push_back(*glyphs->clip);
      }
    }
    return clips;
  }

  // The place in `list` of the fill that is the cell editor's box.
  [[nodiscard]] std::size_t CellEditorFill(const DrawList &list) const {
    const auto &box = Node(kCell).device;
    for (std::size_t i = 0; i < list.size(); ++i) {
      const auto *fill = std::get_if<FillRoundedRect>(&list.at(i));
      if (fill != nullptr && fill->rect.x == box.x && fill->rect.y == box.y &&
          fill->rect.width == box.width) {
        return i;
      }
    }
    return list.size();
  }

  // A wheel scroll over the grid, down by `dy` and across by `dx`, glided to
  // its end.
  void Scroll(std::int32_t dy, std::int32_t dx = 0) {
    scene_->OnPointer(worker::Pointer{.window = 1,
                                      .kind = worker::PointerKind::kMotion,
                                      .button = worker::Button::kLeft,
                                      .x = 100 * 256,
                                      .y = 100 * 256,
                                      .time = 0},
                      now_, styling_);
    scene_->OnScroll(worker::Scroll{.window = 1,
                                    .source = worker::ScrollSource::kWheel,
                                    .dx = dx,
                                    .dy = dy,
                                    .stop = false},
                     now_);
    const std::int64_t end = now_ + kGlide;
    for (std::int64_t at = now_; at < end; at += 16) {
      scene_->OnTime(at);
      (void)scene_->Frame(at, styling_);
    }
    now_ = end;
    (void)scene_->Frame(now_, styling_);
  }

  [[nodiscard]] const solibre::display::ResolvedNode &Node(
      std::uint32_t id) const {
    static const solibre::display::ResolvedNode kNone{};
    for (const auto &node : scene_->Shown().nodes) {
      if (node.id == id) {
        return node;
      }
    }
    return kNone;
  }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  std::int64_t now_ = kNow;
};

// jscpd:ignore-end

bool SameOrigins(const std::vector<PointF> &left,
                 const std::vector<PointF> &right) {
  return std::ranges::equal(left, right, [](const PointF &a, const PointF &b) {
    return a.x == b.x && a.y == b.y;
  });
}

// Covers: grid-cell-editor R6: the cell editor draws the `5` the grid showed
// as pending at the same device pixel.
void TestTheCellEditorDrawsPendingTextWhereTheGridDid(double scale) {
  Rig rig(scale);
  rig.Ask(app::GridDrawPending{.window = 1,
                               .node = kGrid,
                               .present = true,
                               .by_typing = true,
                               .in_linked_field = false,
                               .text = "5"});
  const auto before = rig.CellTextOrigins();
  Expect(!before.empty());
  rig.SetCellEditorText("5");
  rig.Open(kCell);
  Expect(!rig.Node(kCell).hidden);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
}

// Covers: grid-cell-editor R6: the cell editor draws the text F2 opens it with
// where the grid drew it as the cell's.
void TestTheCellEditorDrawsAnOpenedTextWhereTheGridDid(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 0, "hello");
  const auto before = rig.CellTextOrigins();
  Expect(!before.empty());
  rig.SetCellEditorText("hello");
  rig.Open(kCell);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
}

// Covers: grid-cell-editor R6: where a scroll leaves a cell between device
// pixels, the cell editor still draws its text where the grid draws the
// cell's.
void TestTheCellEditorFollowsTheGridsRoundingWhileScrolled(double scale) {
  Rig rig(scale);
  rig.SetCell(2, 0, "hello");
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 2, .column = 0});
  rig.Scroll(1000);
  const auto before = rig.CellTextOrigins();
  Expect(!before.empty());
  rig.SetCellEditorText("hello");
  rig.Open(kCell, 2);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
}

// Covers: grid-editor-follow-ups R25: in a number's cell, a pending text and a
// commit text that fit end at the end text place, at the device pixel the
// grid draws the cell's own text.
void TestAFittingPendingAndCommitTextEndWhereTheCellsTextDoes(double scale) {
  for (const auto kind : {app::CellKind::kNumber, app::CellKind::kEnd}) {
    Rig rig(scale);
    rig.SetCell(0, 0, "5", kind);
    const auto cell = rig.CellTextOrigins();
    Expect(!cell.empty());
    rig.Ask(app::GridDrawPending{.window = 1,
                                 .node = kGrid,
                                 .present = true,
                                 .by_typing = true,
                                 .in_linked_field = false,
                                 .text = "5"});
    Expect(SameOrigins(rig.CellTextOrigins(), cell));
    rig.DrawCommitOfFirstCell("5");
    Expect(SameOrigins(rig.CellTextOrigins(), cell));
  }
}

// Covers: grid-editor-follow-ups R25: a pending text and a commit text that
// need more than the cell's width start at the cell's text place.
void TestANotFittingPendingAndCommitTextStartAtTheTextPlace(double scale) {
  // 15 characters of 10 units need 158 units, past the cell's 100.
  const std::string text(15, '5');
  // A1's left, which the header column ends at, and the padding.
  const double place = (48 + kGridCellPadding) * scale;
  for (const auto kind : {app::CellKind::kNumber, app::CellKind::kEnd}) {
    Rig rig(scale);
    rig.SetCell(0, 0, "5", kind);
    rig.Ask(app::GridDrawPending{.window = 1,
                                 .node = kGrid,
                                 .present = true,
                                 .by_typing = true,
                                 .in_linked_field = false,
                                 .text = text});
    const auto pending = rig.CellTextOrigins();
    Expect(!pending.empty() && pending.front().x == place);
    rig.DrawCommitOfFirstCell(text);
    const auto commit = rig.CellTextOrigins();
    Expect(!commit.empty() && commit.front().x == place);
  }
}

// 15 characters of 10 units and 4 of padding each side need 158 units: past
// the cell's 100, within the 240 the cell area leaves from A1.
const std::string kGrowing(15, 'x');
// Past the limit edge: 40 characters need 408, past the 240 the cell area
// leaves from A1.
const std::string kPastTheEdge(40, 'x');

// Covers: grid-editor-follow-ups R14, R15: the field is resolved on the grown
// box, and its text shows between the paddings of that box.
void TestTheCellEditorIsResolvedOnItsGrownBox(double scale) {
  Rig rig(scale);
  rig.OpenWith(kGrowing);
  const auto &field = rig.Node(kCell);
  Expect(field.box.x == 48 && field.box.width == 158 && field.box.height == 24);
  const int pad = static_cast<int>(kGridCellPadding * scale);
  Expect(field.text_clip.x == field.device.x + pad &&
         field.text_clip.Right() == field.device.Right() - pad);
  rig.OpenWith(kPastTheEdge);
  Expect(rig.Node(kCell).box.width == 240);
}

// Covers: grid-editor-follow-ups R15: past the limit edge the text scrolls to
// keep the caret between the paddings of the grown box.
void TestPastTheLimitEdgeTheTextScrollsToTheCaret(double scale) {
  Rig rig(scale);
  rig.OpenWith(kPastTheEdge);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  const auto &field = rig.Node(kCell);
  const int pad = static_cast<int>(kGridCellPadding * scale);
  // The caret's own left edge is where the padding ends.
  Expect(field.caret.x >= field.device.x + pad &&
         field.caret.x <= field.device.Right() - pad);
  const auto clips = rig.GlyphClipsOver(rig.Drawn());
  Expect(!clips.empty());
  for (const auto &clip : clips) {
    Expect(clip.x >= field.device.x + pad &&
           clip.Right() <= field.device.Right() - pad);
  }
}

// Covers: grid-editor-follow-ups R17: no neighbor text and no grid line shows
// inside the grown box.
void TestNoNeighborTextOrLineShowsInsideTheGrownBox(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 1, "neighbor");
  rig.OpenWith(kGrowing);
  const auto list = rig.Drawn();
  const std::size_t fill = rig.CellEditorFill(list);
  Expect(fill < list.size());
  const auto &box = rig.Node(kCell).device;
  const int pad = static_cast<int>(kGridCellPadding * scale);
  const auto line = SampleColour(ColourRole::kGridLine, Variant::kLight);
  for (std::size_t i = fill + 1; i < list.size(); ++i) {
    const auto *glyphs = std::get_if<DrawGlyphs>(&list.at(i));
    if (glyphs != nullptr && glyphs->clip &&
        !solibre::display::Intersect(*glyphs->clip, box).Empty()) {
      Expect(glyphs->clip->x >= box.x + pad &&
             glyphs->clip->Right() <= box.Right() - pad);
    }
    const auto *strip = std::get_if<FillRect>(&list.at(i));
    if (strip != nullptr && strip->colour == line) {
      const auto &rect = strip->rect;
      Expect(rect.x + rect.width <= box.x || rect.x >= box.Right() ||
             rect.y + rect.height <= box.y || rect.y >= box.Bottom());
    }
  }
}

// The union of the outline strips of `role`, which is the box they outline.
solibre::display::RectF OutlineOf(const DrawList &list, ColourRole role,
                                  std::size_t *first = nullptr) {
  const auto wanted = SampleColour(role, Variant::kLight);
  double left = std::numeric_limits<double>::max();
  double top = left;
  double right = std::numeric_limits<double>::lowest();
  double bottom = right;
  bool any = false;
  for (std::size_t i = 0; i < list.size(); ++i) {
    const auto *fill = std::get_if<FillRect>(&list.at(i));
    if (fill == nullptr || fill->colour != wanted) {
      continue;
    }
    if (!any && first != nullptr) {
      *first = i;
    }
    any = true;
    left = std::min(left, fill->rect.x);
    top = std::min(top, fill->rect.y);
    right = std::max(right, fill->rect.x + fill->rect.width);
    bottom = std::max(bottom, fill->rect.y + fill->rect.height);
  }
  return {.x = left, .y = top, .width = right - left, .height = bottom - top};
}

// Covers: grid-editor-follow-ups R18: the outline goes around the whole grown
// editor, in the active or the inactive color, drawn over its fill.
void TestTheOutlineGoesAroundTheGrownBox(double scale) {
  Rig rig(scale);
  rig.OpenWith(kGrowing);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  // A copy: each frame swaps the scene's shown nodes.
  const auto box = rig.Node(kCell).device;
  const auto list = rig.Drawn();
  std::size_t first = 0;
  const auto active = OutlineOf(list, ColourRole::kGridSelection, &first);
  Expect(active.x == box.x && active.y == box.y);
  Expect(active.x + active.width == box.Right());
  Expect(active.y + active.height == box.Bottom());
  Expect(first > rig.CellEditorFill(list));
  rig.Ask(app::FocusField{.window = 1, .node = kLinked});
  const auto inactive =
      OutlineOf(rig.Drawn(), ColourRole::kGridSelectionInactive);
  Expect(inactive.x == box.x && inactive.x + inactive.width == box.Right());
}

// Covers: grid-editor-follow-ups R20: a press in the grown part is a press on
// the cell editor, which places the caret; one on a cell outside the box is
// the grid's.
void TestAPressInTheGrownPartPlacesTheCaret() {
  Rig rig;
  rig.OpenWith(kGrowing);
  (void)rig.GridPointers();
  (void)rig.TextPointers();
  // The box spans x 48 to 206 and row 0, at y 64 to 88: this is B1's part.
  rig.Click(48 + 150, 64 + 10);
  const auto texts = rig.TextPointers();
  Expect(texts.size() == 1 && texts.at(0).node == kCell);
  // The cell below B1 lies outside the box.
  (void)rig.GridPointers();
  rig.Click(48 + 150, 64 + 24 + 10);
  const auto cells = rig.GridPointers();
  Expect(cells.size() == 1 && cells.at(0).node == kGrid);
  Expect(cells.at(0).row == 1 && cells.at(0).column == 1);
}

// The text of the cell editor, set with the caret at `caret`.
void SetEditorText(Rig &rig, const std::string &text, std::size_t caret) {
  rig.Ask(app::SetFieldText{.window = 1,
                            .node = kCell,
                            .text = text,
                            .caret = caret,
                            .anchor = caret});
}

// Covers: grid-editor-follow-ups R19: a grown editor in a left-aligned cell
// starts its text at the cell's text pixel.
void TestAGrownEditorStartsItsTextAtTheTextPlace(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 0, kGrowing);
  const auto before = rig.CellTextOrigins();
  Expect(!before.empty());
  rig.SetCellEditorText(kGrowing);
  rig.Open(kCell);
  Expect(rig.Node(kCell).box.width == 158);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
}

// Covers: grid-editor-follow-ups R19, R25: a number's text that fits ends at
// the end text place in the editor as in the grid, moves to the text place at
// the keystroke that makes the editor grow, and back when deleting brings it
// within the cell.
void TestANumbersTextMovesToTheTextPlaceWhenItGrowsTheEditor(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 0, "12", app::CellKind::kNumber);
  const auto before = rig.CellTextOrigins();
  Expect(!before.empty());
  rig.SetCellEditorText("12");
  rig.Open(kCell);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
  const int pad = static_cast<int>(kGridCellPadding * scale);
  // 10 characters need 108 units: the first that passes the cell's 100.
  const std::string passing(10, '1');
  SetEditorText(rig, passing, passing.size());
  Expect(rig.Node(kCell).box.width == 108);
  Expect(rig.FirstCellEditorTextX() ==
         static_cast<double>(rig.Node(kCell).device.x + pad));
  // 9 characters need 98: within the cell, so at its end again.
  SetEditorText(rig, std::string(9, '1'), 9);
  Expect(rig.Node(kCell).box.width == 100);
  Expect(rig.FirstCellEditorTextX() + 9 * 10 * scale ==
         static_cast<double>(rig.Node(kCell).device.Right() - pad));
  SetEditorText(rig, "12", 2);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), before));
}

// Covers: grid-editor-follow-ups R15, R19: in the last column, where the
// editor can't grow, a number whose needed width passes the cell's starts at
// the text place and scrolls with the caret.
void TestALastColumnNumberThatPassesItsWidthStartsAtTheTextPlace(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 29, "5", app::CellKind::kNumber);
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 0, .column = 29});
  const std::string text(12, '1');
  rig.SetCellEditorText(text);
  rig.Open(kCell, 0, 29);
  // A copy: each frame swaps the scene's shown nodes.
  const auto device = rig.Node(kCell).device;
  Expect(!rig.Node(kCell).visible.Empty() && rig.Node(kCell).box.width == 100);
  const int pad = static_cast<int>(kGridCellPadding * scale);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  SetEditorText(rig, text, 0);
  Expect(rig.FirstCellEditorTextX() == static_cast<double>(device.x + pad));
  SetEditorText(rig, text, text.size());
  Expect(rig.FirstCellEditorTextX() < static_cast<double>(device.x + pad));
  Expect(rig.Node(kCell).caret.x <= device.Right() - pad);
}

// Covers: grid-editor-follow-ups R14, R16, R22: a cell left partly under the
// vertical bar keeps its width, however long its text, and is clipped at the
// cell area's right edge.
void TestACellPartlyUnderTheVerticalBarKeepsItsWidthAndIsClipped(double scale) {
  Rig rig(scale);
  const std::string text(40, 'x');
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 0, .column = 2});
  rig.SetCellEditorText(text);
  rig.Open(kCell, 0, 2);
  // Opened, the grid has revealed C against the area's edge, 288 units across;
  // scrolling back 40 units (a wheel step of 120 is a unit) leaves C past it.
  rig.Scroll(0, -4800);
  const auto &field = rig.Node(kCell);
  Expect(field.box.width == 100);
  Expect(field.box.x + field.box.width > 288 && field.box.x < 288);
  Expect(!field.visible.Empty());
  Expect(field.visible.Right() == static_cast<int>(288 * scale));
}

// Covers: grid-editor-follow-ups R25: `5` typed in a number's cell is drawn at
// the same device pixel as the pending text, the open edit, the commit text
// and the set cell.
void TestATypedNumberStaysAtTheSamePixelThroughCommit(double scale) {
  Rig rig(scale);
  rig.SetCell(0, 0, "7", app::CellKind::kNumber);
  rig.Ask(app::GridDrawPending{.window = 1,
                               .node = kGrid,
                               .present = true,
                               .by_typing = true,
                               .in_linked_field = false,
                               .text = "5"});
  const auto pending = rig.CellTextOrigins();
  Expect(!pending.empty());
  rig.SetCellEditorText("5");
  rig.Open(kCell);
  Expect(SameOrigins(rig.CellEditorTextOrigins(), pending));
  rig.Ask(app::EndEdit{.window = 1, .node = kGrid});
  rig.DrawCommitOfFirstCell("5");
  Expect(SameOrigins(rig.CellTextOrigins(), pending));
  rig.SetCell(0, 0, "5", app::CellKind::kNumber);
  Expect(SameOrigins(rig.CellTextOrigins(), pending));
}

// Covers: grid-cell-editor R3: the cell editor is hidden from the first frame
// while no edit is open, shown over its cell while one is, and hidden again
// when it ends.
void TestTheCellEditorIsHiddenWhileNoEditIsOpen() {
  Rig rig;
  Expect(rig.Node(kCell).hidden && rig.Node(kCell).visible.Empty());
  rig.Open(kCell);
  Expect(!rig.Node(kCell).hidden && rig.Node(kCell).grid_edit);
  // The cell 0, 0 is at (48, 24) in the grid, which is at (0, 40).
  Expect(rig.Node(kCell).box.x == 48 && rig.Node(kCell).box.y == 64);
  Expect(rig.Node(kCell).box.width == 100 && rig.Node(kCell).box.height == 24);
  rig.Ask(app::EndEdit{.window = 1, .node = kGrid});
  Expect(rig.Node(kCell).hidden && rig.Node(kCell).visible.Empty());
}

// Covers: grid-cell-editor R3: an edit open in the linked field leaves the
// cell editor hidden.
void TestTheCellEditorIsHiddenWhileTheEditIsInTheLinkedField() {
  Rig rig;
  rig.Open(kLinked);
  Expect(rig.Node(kCell).hidden && !rig.Node(kCell).grid_edit);
  Expect(rig.Node(kLinked).grid_edit);
}

// Covers: grid-cell-editor R3: scrolled, the cell editor follows its cell,
// clipped to the cell area (the grid less its headers).
void TestTheCellEditorFollowsItsCellWhileTheGridScrolls() {
  Rig rig;
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 1, .column = 0});
  rig.Open(kCell, 1);
  const double was = rig.Node(kCell).box.y;
  rig.Scroll(1200);
  const auto &field = rig.Node(kCell);
  Expect(field.box.y < was - 9.9 && field.box.y > was - 10.1);
  // The cell's top is above the area, which cuts it.
  Expect(field.visible.y >= 40 + 24);
}

// Covers: grid-cell-editor R3: scrolled wholly out of view, the open edit
// stays open and focused with nothing shown that takes a press.
void TestTheCellEditorStaysOpenScrolledOutOfView() {
  Rig rig;
  rig.Open(kCell);
  Expect(!rig.Node(kCell).visible.Empty());
  rig.Scroll(12000);
  Expect(rig.Node(kCell).grid_edit && rig.Node(kCell).visible.Empty());
  Expect(!rig.Node(kCell).hidden);
}

// Covers: grid-cell-editor R7: the outline is in `grid.selection` while the
// cell editor has the focus, and in the inactive color while the linked field
// has it or the window is not active.
void TestTheOutlineFollowsTheFocusOfTheCellEditor() {
  Rig rig;
  const auto list = [&] { return rig.Drawn(); };
  rig.Open(kCell);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  Expect(rig.Focused() == kCell);
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelection) < list().size());
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelectionInactive) ==
         list().size());
  rig.WindowFocus(false);
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelectionInactive) <
         list().size());
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelection) == list().size());
  rig.WindowFocus(true);
  rig.Ask(app::FocusField{.window = 1, .node = kLinked});
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelectionInactive) <
         list().size());
  Expect(Rig::FirstStrip(list(), ColourRole::kGridSelection) == list().size());
}

// Covers: grid-cell-editor R7: the outline is drawn after the cell editor's
// fill, so the fill never covers it.
void TestTheOutlineIsDrawnOverTheCellEditorsFill() {
  Rig rig;
  rig.Open(kCell);
  // The outline is in the inactive color unless the cell editor is focused,
  // which tells it from any other fill apart.
  rig.Ask(app::FocusField{.window = 1, .node = kLinked});
  const auto list = rig.Drawn();
  const std::size_t fill = rig.CellEditorFill(list);
  const std::size_t strip =
      Rig::FirstStrip(list, ColourRole::kGridSelectionInactive);
  Expect(fill < list.size() && strip < list.size());
  Expect(strip > fill);
}

// Covers: grid-cell-editor R3: a grid wholly clipped, as in a scroll box
// scrolled past it, still hides its cell editor while no edit is open, and Tab
// never reaches it.
void TestAWhollyClippedGridHidesItsCellEditorFromTab() {
  Rig rig(1, true);
  Expect(rig.Node(kGrid).visible.Empty());
  Expect(rig.Node(kCell).hidden);
  rig.Ask(app::FocusField{.window = 1, .node = kLinked});
  for (int i = 0; i < 3; ++i) {
    rig.Press(solibre::display::keysym::kTab);
    Expect(rig.Focused() != kCell);
  }
}

// Covers: grid-cell-editor R3: an edit open in a wholly clipped grid stays
// open and focused with nothing shown.
void TestAnEditInAWhollyClippedGridStaysOpen() {
  Rig rig(1, true);
  rig.Open(kCell);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  Expect(rig.Focused() == kCell);
  Expect(!rig.Node(kCell).hidden && rig.Node(kCell).grid_edit);
  Expect(rig.Node(kCell).visible.Empty());
}

// Covers: grid-cell-editor R5: a text wider than the cell, with the caret at
// its end, shows only between the cell padding in from each side of the cell.
void TestTheCellEditorsTextShowsOnlyInsideItsPadding(double scale) {
  Rig rig(scale);
  rig.Open(kCell);
  const std::string text = "a text that is much wider than the cell it is in";
  rig.Ask(app::SetFieldText{.window = 1,
                            .node = kCell,
                            .text = text,
                            .caret = text.size(),
                            .anchor = text.size()});
  const auto &box = rig.Node(kCell).device;
  const int pad = static_cast<int>(kGridCellPadding * scale);
  const auto clips = rig.GlyphClipsOver(rig.Drawn());
  Expect(!clips.empty());
  for (const auto &clip : clips) {
    Expect(clip.x >= box.x + pad && clip.Right() <= box.Right() - pad);
  }
}

// Covers: grid-cell-editor R5: the selection of a text wider than the cell
// shows only between the paddings too.
void TestTheCellEditorsSelectionShowsOnlyInsideItsPadding(double scale) {
  Rig rig(scale);
  rig.Open(kCell);
  rig.Ask(app::FocusField{.window = 1, .node = kCell});
  const std::string text = "a text that is much wider than the cell it is in";
  rig.Ask(app::SetFieldText{.window = 1,
                            .node = kCell,
                            .text = text,
                            .caret = text.size(),
                            .anchor = 0});
  const auto &node = rig.Node(kCell);
  const int pad = static_cast<int>(kGridCellPadding * scale);
  Expect(!node.selection.empty());
  for (const auto &shown : node.selection) {
    Expect(shown.x >= node.device.x + pad &&
           shown.Right() <= node.device.Right() - pad);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheCellEditorDrawsPendingTextWhereTheGridDid(1);
  TestTheCellEditorDrawsPendingTextWhereTheGridDid(2);
  TestTheCellEditorDrawsAnOpenedTextWhereTheGridDid(1);
  TestTheCellEditorDrawsAnOpenedTextWhereTheGridDid(2);
  TestTheCellEditorFollowsTheGridsRoundingWhileScrolled(1);
  TestTheCellEditorFollowsTheGridsRoundingWhileScrolled(2);
  TestAFittingPendingAndCommitTextEndWhereTheCellsTextDoes(1);
  TestAFittingPendingAndCommitTextEndWhereTheCellsTextDoes(2);
  TestANotFittingPendingAndCommitTextStartAtTheTextPlace(1);
  TestANotFittingPendingAndCommitTextStartAtTheTextPlace(2);
  TestTheCellEditorIsResolvedOnItsGrownBox(1);
  TestTheCellEditorIsResolvedOnItsGrownBox(2);
  TestPastTheLimitEdgeTheTextScrollsToTheCaret(1);
  TestPastTheLimitEdgeTheTextScrollsToTheCaret(2);
  TestNoNeighborTextOrLineShowsInsideTheGrownBox(1);
  TestNoNeighborTextOrLineShowsInsideTheGrownBox(2);
  TestTheOutlineGoesAroundTheGrownBox(1);
  TestTheOutlineGoesAroundTheGrownBox(2);
  TestAPressInTheGrownPartPlacesTheCaret();
  TestAGrownEditorStartsItsTextAtTheTextPlace(1);
  TestAGrownEditorStartsItsTextAtTheTextPlace(2);
  TestANumbersTextMovesToTheTextPlaceWhenItGrowsTheEditor(1);
  TestANumbersTextMovesToTheTextPlaceWhenItGrowsTheEditor(2);
  TestALastColumnNumberThatPassesItsWidthStartsAtTheTextPlace(1);
  TestALastColumnNumberThatPassesItsWidthStartsAtTheTextPlace(2);
  TestACellPartlyUnderTheVerticalBarKeepsItsWidthAndIsClipped(1);
  TestACellPartlyUnderTheVerticalBarKeepsItsWidthAndIsClipped(2);
  TestATypedNumberStaysAtTheSamePixelThroughCommit(1);
  TestATypedNumberStaysAtTheSamePixelThroughCommit(2);
  TestTheCellEditorIsHiddenWhileNoEditIsOpen();
  TestTheCellEditorIsHiddenWhileTheEditIsInTheLinkedField();
  TestTheCellEditorFollowsItsCellWhileTheGridScrolls();
  TestTheCellEditorStaysOpenScrolledOutOfView();
  TestTheOutlineFollowsTheFocusOfTheCellEditor();
  TestTheOutlineIsDrawnOverTheCellEditorsFill();
  TestAWhollyClippedGridHidesItsCellEditorFromTab();
  TestAnEditInAWhollyClippedGridStaysOpen();
  TestTheCellEditorsTextShowsOnlyInsideItsPadding(1);
  TestTheCellEditorsTextShowsOnlyInsideItsPadding(2);
  TestTheCellEditorsSelectionShowsOnlyInsideItsPadding(1);
  TestTheCellEditorsSelectionShowsOnlyInsideItsPadding(2);
  return check_status();
}
