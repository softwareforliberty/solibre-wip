// Covers: spreadsheet R13, R14, R16, R17, R19, R20, R21, R24, R33, R34,
// file-tracking R39
//
// A window with a grid: its keys forwarded and its presses told to the app's
// grid editor, scrolling answered by the worker with no app reading, what the
// editor draws, the cell editor kept over its cell while the app hangs, and the
// cells it draws.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/frame.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "placed.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rule_unicode.h"
#include "scene/keysyms.h"
#include "scene/text_layout.h"

// The numbers are the cases' boxes, cells and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::CommitResult;
using solibre::display::GridAnswer;
using solibre::display::SceneTrees;
using solibre::display::Styling;
using solibre::display::TextLayouter;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::WindowScene;
using solibre::display::testing::Added;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Placed;
using solibre::display::testing::RuleUnicode;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
namespace keys = solibre::display::keysym;
// jscpd:ignore-end
using solibre::display::testing::FixedWindow;

constexpr std::int64_t kNow = 1000;
constexpr std::uint32_t kGrid = 5;
constexpr std::uint32_t kLinkedField = 3;
constexpr std::uint32_t kCellEditor = 4;

// Window 1 of 400 by 300 holding a field 3 (the linked field) at (0, 0), a
// grid 5 of 100 rows by 30 columns at (0, 40), 300 by 200: 252 across and 164
// down for cells and no more than that, once the bars and the headers are
// taken. The grid's child is the field 4, its cell editor.
class Rig {
 public:
  Rig()
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Expect(trees_.Apply(FixedWindow(400, 300)).has_value());
    AddField(kLinkedField, 0);
    Expect(trees_.Apply(Added(kGrid, app::NodeKind::kGrid)).has_value());
    AddField(kCellEditor, 20, kGrid);
    Grid(100, 30);
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    (void)scene_->Frame(kNow, styling_);
    scene_->OnFocus(true, kNow);
    (void)scene_->Frame(kNow, styling_);
  }

  void AddField(std::uint32_t node, int y, std::uint32_t parent = 0) {
    Expect(
        trees_.Apply(Added(node, app::NodeKind::kField, parent)).has_value());
    auto field = Placed<app::SetField>(node, 0, y, 100, 20);
    field.max_length = 1024;
    field.item.enabled = true;
    Expect(trees_.Apply(field).has_value());
  }

  void Grid(std::uint32_t rows, std::uint32_t columns,
            bool selection_focus = false) {
    auto grid = Placed<app::SetGrid>(kGrid, 0, 40, 300, 200);
    grid.rows = rows;
    grid.columns = columns;
    grid.item.enabled = true;
    grid.item.selection_focus = selection_focus;
    grid.linked_field = kLinkedField;
    Expect(trees_.Apply(grid).has_value());
  }

  // The grid as the app sends it with the sizes and selection-focus, applied
  // and shown, then focused as the app's `focus-field` does.
  void ShowGrid(std::uint32_t rows, std::uint32_t columns,
                bool selection_focus) {
    Grid(rows, columns, selection_focus);
    Commit();
    Ask(app::FocusField{.window = 1, .node = kGrid});
  }

  void WindowFocus(bool focused) {
    scene_->OnFocus(focused, kNow);
    Settle(kNow);
  }

  // Whether the grid's outline is filled with the sample theme's colour.
  [[nodiscard]] bool Draws(ColourRole role) const {
    const Colour wanted = SampleColour(role, Variant::kLight);
    const auto &outline = Node(kGrid).grid_outline;
    return std::ranges::any_of(
        outline, [&](const auto &part) { return part.fill == wanted; });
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

  void Commit() {
    const CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(1)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     kNow, styling_);
    for (const GridAnswer &answer : result.grids) {
      scene_->OnGrid(answer, kNow, styling_);
    }
    (void)scene_->Frame(kNow, styling_);
  }

  void Press(std::uint32_t keysym, const std::string &text = "",
             std::int64_t now = kNow) {
    taken_ = scene_->OnKey(
        worker::Key{
            .window = 1, .keysym = keysym, .text = text, .pressed = true},
        now, styling_);
    (void)scene_->OnKey(
        worker::Key{
            .window = 1, .keysym = keysym, .text = text, .pressed = false},
        now, styling_);
    Settle(now);
  }

  void Click(double x, double y, int times = 1) {
    constexpr int kPoints = 256;
    for (int i = 0; i < times; ++i) {
      const auto at = [&](worker::PointerKind kind) {
        return worker::Pointer{
            .window = 1,
            .kind = kind,
            .button = worker::Button::kLeft,
            .x = static_cast<std::int32_t>(x * kPoints),
            .y = static_cast<std::int32_t>(y * kPoints),
            .time = static_cast<std::uint64_t>(kNow + std::int64_t{i} * 1000)};
      };
      scene_->OnPointer(at(worker::PointerKind::kPress), kNow, styling_);
      scene_->OnPointer(at(worker::PointerKind::kRelease), kNow, styling_);
    }
    Settle(kNow);
  }

  void Scroll(std::int32_t dx, std::int32_t dy, std::int64_t now = kNow,
              std::uint8_t modifiers = 0) {
    scene_->OnPointer(worker::Pointer{.window = 1,
                                      .kind = worker::PointerKind::kMotion,
                                      .button = worker::Button::kLeft,
                                      .x = 100 * 256,
                                      .y = 100 * 256,
                                      .time = 0},
                      now, styling_);
    scene_->OnScroll(worker::Scroll{.window = 1,
                                    .source = worker::ScrollSource::kWheel,
                                    .dx = dx,
                                    .dy = dy,
                                    .stop = false,
                                    .modifiers = modifiers},
                     now);
    Settle(now);
  }

  void Settle(std::int64_t now) { (void)scene_->Frame(now, styling_); }

  [[nodiscard]] std::vector<app::GridPointer> Pointers() {
    return scene_->TakeGridPointers();
  }
  [[nodiscard]] WindowScene &Scene() { return *scene_; }
  [[nodiscard]] bool Taken() const { return taken_; }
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
  [[nodiscard]] std::size_t TextParts() const {
    std::size_t count = 0;
    for (const auto &part : Node(kGrid).grid_parts) {
      count += part.text != nullptr ? 1 : 0;
    }
    return count;
  }

 private:
  SceneTrees trees_;
  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  Theme theme_;
  Styling styling_;
  std::unique_ptr<WindowScene> scene_;
  bool taken_ = false;
};

// Covers: file-tracking R39: the grid's keys are not taken here: they go to
// the app's grid editor as `key`s, and the worker tells it nothing of them.
void TestAKeyOnTheGridIsLeftForTheApp() {
  Rig rig;
  rig.Ask(app::FocusField{.window = 1, .node = kGrid});
  rig.Press(keys::kDown);
  Expect(!rig.Taken());
  rig.Press('h', "h");
  Expect(!rig.Taken());
  Expect(rig.Pointers().empty());
}

// Covers: spreadsheet R19, R24, file-tracking R39: the pending text the app's
// editor draws shows in the cell at once, and goes when the app drops it.
void TestThePendingTextTheAppDrawsShowsInTheCell() {
  Rig rig;
  const std::size_t before = rig.TextParts();
  rig.Ask(app::GridDrawPending{.window = 1,
                               .node = kGrid,
                               .present = true,
                               .by_typing = true,
                               .in_linked_field = false,
                               .text = "hi"});
  Expect(rig.TextParts() == before + 1);
  rig.Ask(app::GridDrawPending{.window = 1,
                               .node = kGrid,
                               .present = false,
                               .by_typing = false,
                               .in_linked_field = false,
                               .text = ""});
  Expect(rig.TextParts() == before);
}

// Covers: spreadsheet R33, file-tracking R39: a commit text the app's editor
// draws shows until the app sets that cell.
void TestACommitTheAppDrawsShowsUntilTheCellIsSet() {
  Rig rig;
  const std::size_t before = rig.TextParts();
  rig.Ask(app::GridDrawCommit{.window = 1,
                              .node = kGrid,
                              .row = 0,
                              .column = 0,
                              .after_input = false,
                              .text = "4"});
  Expect(rig.TextParts() == before + 1);
  rig.SetCell(0, 0, "");
  Expect(rig.TextParts() == before);
}

// The app's opening of an edit of the cell of `row` in the first column, in
// the cell editor, with no text.
app::OpenEdit EditOfRow(std::uint32_t row) {
  return app::OpenEdit{.window = 1,
                       .node = kGrid,
                       .row = row,
                       .column = 0,
                       .field = kCellEditor,
                       .text = ""};
}

// Covers: spreadsheet R20, R34, file-tracking R39: the app opens an edit in
// the cell editor, which is then over the cell with the cell's size, and
// ending the edit hides it.
void TestTheAppsOpenEditShowsTheCellEditorOverItsCell() {
  Rig rig;
  rig.Ask(EditOfRow(0));
  Expect(!rig.Node(kCellEditor).hidden);
  // The field is over cell 0, 0 (48, 24 in the grid, at (0, 40) in the window).
  Expect(rig.Node(kCellEditor).box.x == 48 &&
         rig.Node(kCellEditor).box.y == 64);
  Expect(rig.Node(kCellEditor).box.width == 100 &&
         rig.Node(kCellEditor).box.height == 24);
  Expect(rig.Node(kCellEditor).grid_edit);
  rig.Ask(app::EndEdit{.window = 1, .node = kGrid});
  Expect(rig.Node(kCellEditor).hidden);
}

// Runs the clock to the end of a scroll's glide.
void Glide(Rig &rig) {
  for (std::int64_t at = kNow; at < kNow + 2000; at += 16) {
    rig.Scene().OnTime(at);
    rig.Settle(at);
  }
}

// Covers: spreadsheet R21: scrolled wholly out of view, the open edit stays
// open with nothing shown that takes a press.
void TestTheCellEditorStaysOpenScrolledOutOfView() {
  Rig rig;
  rig.Ask(EditOfRow(0));
  Expect(!rig.Node(kCellEditor).visible.Empty());
  rig.Scroll(0, 12000);
  Glide(rig);
  Expect(rig.Node(kCellEditor).grid_edit &&
         rig.Node(kCellEditor).visible.Empty());
  Expect(!rig.Node(kCellEditor).hidden);
}

// Covers: spreadsheet R13, R21: the cell editor is kept over its cell as the
// grid scrolls, clipped to the cell area (the grid less its headers).
void TestTheCellEditorFollowsItsCellWhileTheGridScrolls() {
  Rig rig;
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 1, .column = 0});
  rig.Ask(EditOfRow(1));
  const double was = rig.Node(kCellEditor).box.y;
  rig.Scroll(0, 1200);
  Glide(rig);
  const auto &field = rig.Node(kCellEditor);
  Expect(field.box.y < was - 9.9 && field.box.y > was - 10.1);
  // The cell's top is above the area, which cuts it.
  Expect(field.visible.y >= 40 + 24);
}

// Covers: spreadsheet R13: a horizontal wheel scrolls across, and a vertical
// one down; a cell out of view is drawn once it is scrolled to.
void TestScrollingAcrossAndDownBringsCellsIntoView() {
  Rig rig;
  rig.SetCell(0, 12, "far");
  rig.SetCell(60, 0, "low");
  const std::size_t before = rig.TextParts();
  rig.Scroll(1200, 0);
  Glide(rig);
  const std::size_t across = rig.TextParts();
  Expect(across > before - 1 && across >= 1);
  rig.Scroll(-1200, 0);
  Glide(rig);
  rig.Scroll(0, 1440);
  Glide(rig);
  Expect(rig.TextParts() >= 1);
}

// Covers: canvas-slider R22: with Shift held, a wheel over a grid goes across
// and not down.
void TestAShiftWheelOverAGridScrollsItAcross() {
  Rig rig;
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 1, .column = 0});
  rig.Ask(EditOfRow(1));
  const double x = rig.Node(kCellEditor).box.x;
  const double y = rig.Node(kCellEditor).box.y;
  rig.Scroll(0, 1200, kNow, 2);
  Glide(rig);
  const auto &field = rig.Node(kCellEditor);
  Expect(field.box.x < x - 9.9 && field.box.x > x - 10.1);
  Expect(field.box.y == y);
}

// Covers: spreadsheet R33: cells set are shown, and a cell with text has a
// drawn text part.
void TestCellsSetAreDrawn() {
  Rig rig;
  const std::size_t before = rig.TextParts();
  rig.SetCell(0, 0, "hello");
  rig.SetCell(2, 1, "3.5", app::CellKind::kNumber);
  Expect(rig.TextParts() == before + 2);
}

// Covers: spreadsheet R17, file-tracking R39: the app's `select-cell` selects
// the cell and scrolls it into view.
void TestTheAppsSelectRevealsTheCell() {
  Rig rig;
  rig.SetCell(60, 0, "low");
  const std::size_t before = rig.TextParts();
  rig.Ask(app::SelectCell{.window = 1, .node = kGrid, .row = 60, .column = 0});
  Glide(rig);
  Expect(rig.TextParts() > before);
}

// Covers: spreadsheet R19, R34, file-tracking R39: a press on a cell is told
// to the app's editor with its cell and modifiers, a press on a header
// as a header press, and a press on the linked field by the linked field's
// node.
void TestPressesAreToldToTheAppsEditor() {
  Rig rig;
  // Cell 2, 1: x 48 + 100 + 10, y 40 + 24 + 24 * 2 + 5.
  rig.Click(48 + 100 + 10, 40 + 24 + 48 + 5);
  auto pointers = rig.Pointers();
  Expect(pointers.size() == 1 && pointers.at(0).node == kGrid);
  Expect(!pointers.at(0).header && pointers.at(0).count == 1);
  Expect(pointers.at(0).row == 2 && pointers.at(0).column == 1);
  Expect(pointers.at(0).window == 1);
  rig.Click(48 + 100 + 10, 40 + 24 + 48 + 5, 2);
  pointers = rig.Pointers();
  // The worker counts none: the app's editor counts them by their times.
  Expect(pointers.size() == 2 && pointers.at(0).count == 1 &&
         pointers.at(1).count == 1);
  rig.Click(10, 40 + 5);
  pointers = rig.Pointers();
  Expect(pointers.size() == 1 && pointers.at(0).header);
  rig.Click(10, 10);
  pointers = rig.Pointers();
  Expect(pointers.size() == 1 && pointers.at(0).node == kLinkedField);
}

// Covers: toolkit-polish R21, R24: a focused grid that asks for its selection
// as its focus indicator draws no ring, and its outline is the active one.
void TestAFocusedGridWithSelectionFocusDrawsNoRingAndTheActiveOutline() {
  Rig rig;
  rig.ShowGrid(100, 30, true);
  Expect(rig.Node(kGrid).ring.Empty());
  Expect(rig.Draws(ColourRole::kGridSelection));
  Expect(!rig.Draws(ColourRole::kGridSelectionInactive));
}

// Covers: toolkit-polish R22: a grid without focus draws its selected cell's
// outline in the inactive role, and the active one again with focus.
void TestAGridWithoutFocusDrawsTheInactiveOutline() {
  Rig rig;
  rig.ShowGrid(100, 30, true);
  rig.WindowFocus(false);
  Expect(rig.Draws(ColourRole::kGridSelectionInactive));
  Expect(!rig.Draws(ColourRole::kGridSelection));
  rig.WindowFocus(true);
  Expect(rig.Draws(ColourRole::kGridSelection));
  Expect(!rig.Draws(ColourRole::kGridSelectionInactive));
}

// Covers: toolkit-polish R23: a focused grid with no rows, as a client can
// send one, draws the focus ring.
void TestAFocusedGridWithNoRowsDrawsTheRing() {
  Rig rig;
  rig.ShowGrid(0, 30, true);
  Expect(!rig.Node(kGrid).ring.Empty());
  rig.ShowGrid(100, 0, true);
  Expect(!rig.Node(kGrid).ring.Empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAKeyOnTheGridIsLeftForTheApp();
  TestThePendingTextTheAppDrawsShowsInTheCell();
  TestACommitTheAppDrawsShowsUntilTheCellIsSet();
  TestTheAppsOpenEditShowsTheCellEditorOverItsCell();
  TestTheCellEditorStaysOpenScrolledOutOfView();
  TestTheCellEditorFollowsItsCellWhileTheGridScrolls();
  TestScrollingAcrossAndDownBringsCellsIntoView();
  TestAShiftWheelOverAGridScrollsItAcross();
  TestCellsSetAreDrawn();
  TestTheAppsSelectRevealsTheCell();
  TestPressesAreToldToTheAppsEditor();
  TestAFocusedGridWithSelectionFocusDrawsNoRingAndTheActiveOutline();
  TestAGridWithoutFocusDrawsTheInactiveOutline();
  TestAFocusedGridWithNoRowsDrawsTheRing();
  return check_status();
}
