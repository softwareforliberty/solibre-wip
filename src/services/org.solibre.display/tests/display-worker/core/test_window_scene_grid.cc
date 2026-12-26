// Covers: spreadsheet R13, R14, R16, R17, R19, R20, R21, R24, R33, R34
//
// A window with a grid: its keys, presses and scrolling answered by the
// worker with no app reading, the events it tells the app, the edit field
// kept over its cell while the app hangs, and the cells it draws.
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

constexpr std::int64_t kNow = 1000;
constexpr std::uint32_t kGrid = 5;
constexpr std::uint32_t kBar = 3;
constexpr std::uint32_t kEdit = 4;

// Window 1 of 400 by 300 holding a field 3 (the bar) at (0, 0), a field 4 (the
// edit field) at (0, 20), and a grid 5 of 100 rows by 30 columns at (0, 40),
// 300 by 200: 252 across and 164 down for cells and no more than that, once the
// bars and the headers are taken.
class Rig {
 public:
  Rig()
      : trees_(1),
        layouter_(shaper_, unicode_, 1),
        theme_(SampleTheme()),
        styling_{&theme_, &layouter_, &unicode_} {
    Expect(trees_.Apply(app::CreateWindow{1, "t", 400, 300, 64, 64, false})
               .has_value());
    AddField(kBar, 0);
    AddField(kEdit, 20);
    Expect(trees_.Apply(Added(kGrid, app::NodeKind::kGrid)).has_value());
    Grid(100, 30);
    (void)trees_.Commit();
    scene_ = std::make_unique<WindowScene>(1, trees_.Committed(1)->tree);
    (void)scene_->Frame(kNow, styling_);
    scene_->OnFocus(true, kNow);
    (void)scene_->Frame(kNow, styling_);
  }

  void AddField(std::uint32_t node, int y) {
    Expect(trees_.Apply(Added(node, app::NodeKind::kField)).has_value());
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
    grid.bar = kBar;
    Expect(trees_.Apply(grid).has_value());
  }

  // The grid as the app sends it with the sizes and selection-focus, applied
  // and shown, then focused by a press on a cell.
  void ShowGrid(std::uint32_t rows, std::uint32_t columns,
                bool selection_focus) {
    Grid(rows, columns, selection_focus);
    Commit();
    Click(48 + 100 + 10, 40 + 24 + 5);
  }

  void WindowFocus(bool focused) {
    scene_->OnFocus(focused, kNow);
    Settle(kNow);
  }

  // Whether any part of the grid is filled with the sample theme's colour.
  [[nodiscard]] bool Draws(ColourRole role) const {
    const Colour wanted = SampleColour(role, Variant::kLight);
    const auto &parts = Node(kGrid).grid_parts;
    return std::ranges::any_of(
        parts, [&](const auto &part) { return part.fill == wanted; });
  }

  // The app's cells, committed, answered and shown.
  void SetCell(std::uint32_t row, std::uint32_t column, const std::string &text,
               app::CellKind kind = app::CellKind::kStart) {
    app::SetCells set;
    set.window = 1;
    set.node = kGrid;
    set.cells.push_back(
        {row, column, kind, static_cast<std::uint32_t>(text.size())});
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
    taken_ = scene_->OnKey(worker::Key{1, keysym, text, true}, now, styling_);
    (void)scene_->OnKey(worker::Key{1, keysym, text, false}, now, styling_);
    Settle(now);
  }

  void Click(double x, double y, int times = 1) {
    constexpr int kPoints = 256;
    for (int i = 0; i < times; ++i) {
      const auto at = [&](worker::PointerKind kind) {
        return worker::Pointer{
            1,
            kind,
            worker::Button::kLeft,
            static_cast<std::int32_t>(x * kPoints),
            static_cast<std::int32_t>(y * kPoints),
            static_cast<std::uint64_t>(kNow + std::int64_t{i} * 1000)};
      };
      scene_->OnPointer(at(worker::PointerKind::kPress), kNow, styling_);
      scene_->OnPointer(at(worker::PointerKind::kRelease), kNow, styling_);
    }
    Settle(kNow);
  }

  void Scroll(std::int32_t dx, std::int32_t dy, std::int64_t now = kNow) {
    scene_->OnPointer(
        worker::Pointer{1, worker::PointerKind::kMotion, worker::Button::kLeft,
                        100 * 256, 100 * 256, 0},
        now, styling_);
    scene_->OnScroll(
        worker::Scroll{1, worker::ScrollSource::kWheel, dx, dy, false}, now);
    Settle(now);
  }

  void Settle(std::int64_t now) { (void)scene_->Frame(now, styling_); }

  [[nodiscard]] std::vector<app::GridEvent> Events() {
    return scene_->TakeGridEvents();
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

using Kind = app::GridEventKind;

// Covers: spreadsheet R16, R24, R34: the arrow keys move the selection with
// the app never reading, each move one `selected` with the next serial, and
// the grid has the first focus.
void TestArrowKeysMoveTheSelectionAndTellTheApp() {
  Rig rig;
  rig.Press(keys::kDown);
  rig.Press(keys::kRight);
  const auto events = rig.Events();
  Expect(events.size() == 2);
  Expect(events.at(0).kind == Kind::kSelected && events.at(0).serial == 1);
  Expect(events.at(0).row == 1 && events.at(0).column == 0);
  Expect(events.at(1).serial == 2 && events.at(1).row == 1 &&
         events.at(1).column == 1);
  Expect(events.at(0).window == 1 && events.at(0).node == kGrid);
  Expect(rig.Taken());
  Expect(rig.Events().empty());
}

// Covers: spreadsheet R19, R24: typing on a cell shows the text in it at once
// with no app, and tells the app the pending text, the first of which starts
// the edit.
void TestTypingShowsTheTextInTheCellAtOnceAndTellsTheApp() {
  Rig rig;
  const std::size_t before = rig.TextParts();
  rig.Press('h', "h");
  rig.Press('i', "i");
  Expect(rig.TextParts() == before + 1);
  const auto events = rig.Events();
  Expect(events.size() == 2);
  Expect(events.at(0).kind == Kind::kPending && events.at(0).text == "h");
  Expect(events.at(1).kind == Kind::kPending && events.at(1).text == "hi");
}

// Covers: spreadsheet R34: a key that would add events past the room the app's
// outbox has takes no effect.
void TestAKeyTakesNoEffectWithNoRoomForItsEvents() {
  Rig rig;
  rig.Scene().SetGridRoom(0);
  rig.Press(keys::kDown);
  Expect(rig.Events().empty());
  rig.Scene().SetGridRoom(1);
  rig.Press(keys::kDown);
  Expect(rig.Events().size() == 1);
}

// Covers: spreadsheet R34, Limits: the app's own opening and ending of an edit
// add events too, so with no room for them they take no effect, as a key's
// would not, and a stopped app can't make the worker keep without end.
void TestTheAppsEditCallsTakeNoEffectWithNoRoomForTheirEvents() {
  Rig rig;
  rig.Press('a', "a");
  const std::uint32_t seen = rig.Events().back().serial;
  rig.Scene().SetGridRoom(0);
  rig.Ask(app::OpenEdit{1, kGrid, 0, 0, kEdit, "", seen});
  Expect(rig.Events().empty());
  rig.Scene().SetGridRoom(1);
  rig.Ask(app::OpenEdit{1, kGrid, 0, 0, kEdit, "", seen});
  Expect(rig.Events().size() == 1);
  rig.Scene().SetGridRoom(0);
  rig.Ask(app::EndEdit{1, kGrid});
  Expect(rig.Events().empty());
  rig.Scene().SetGridRoom(1);
  rig.Ask(app::EndEdit{1, kGrid});
  Expect(rig.Events().size() == 1);
}

// Covers: spreadsheet R20, R34: the app opens the edit with the pending text,
// the edit field holds it over the cell and has the focus, Enter commits it
// with the field's text and moves down, and the grid has the focus again.
void TestTheAppsOpenEditPutsThePendingTextInTheEditField() {
  Rig rig;
  rig.Press('a', "a");
  const auto typed = rig.Events();
  const std::uint32_t seen = typed.back().serial;
  rig.Ask(app::OpenEdit{1, kGrid, 0, 0, kEdit, "", seen});
  const auto opened = rig.Events();
  Expect(opened.size() == 1 && opened.at(0).kind == Kind::kOpened);
  Expect(!opened.at(0).in_bar);
  const auto changes = rig.Scene().TakeChanges();
  Expect(changes.size() == 1 && changes.at(0).node == kEdit &&
         changes.at(0).text == "a");
  Expect(!rig.Scene().Shown().nodes.empty());
  Expect(!rig.Node(kEdit).hidden);
  // The field is over cell 0, 0 (48, 24 in the grid, at (0, 40) in the window).
  Expect(rig.Node(kEdit).box.x == 48 && rig.Node(kEdit).box.y == 64);
  Expect(rig.Node(kEdit).box.width == 100 && rig.Node(kEdit).box.height == 24);
  Expect(rig.Node(kEdit).grid_edit);
  rig.Press(keys::kReturn);
  const auto done = rig.Events();
  Expect(done.size() == 2);
  Expect(done.at(0).kind == Kind::kCommitted);
  Expect(done.at(1).kind == Kind::kSelected && done.at(1).row == 1);
  Expect(rig.Node(kEdit).hidden);
}

// Runs the clock to the end of a scroll's glide.
void Glide(Rig &rig) {
  for (std::int64_t at = kNow; at < kNow + 2000; at += 16) {
    rig.Scene().OnTime(at);
    rig.Settle(at);
  }
}

// Covers: spreadsheet R21: scrolled wholly out of view, the open edit stays
// open and focused with nothing shown that takes a press, and Enter still
// commits it, the app never reading.
void TestTheEditFieldStaysOpenAndFocusedScrolledOutOfView() {
  Rig rig;
  rig.Press('a', "a");
  rig.Ask(app::OpenEdit{1, kGrid, 0, 0, kEdit, "", rig.Events().back().serial});
  (void)rig.Events();
  Expect(!rig.Node(kEdit).visible.Empty());
  rig.Scroll(0, 12000);
  Glide(rig);
  Expect(rig.Node(kEdit).grid_edit && rig.Node(kEdit).visible.Empty());
  Expect(!rig.Node(kEdit).hidden);
  Expect(rig.Scene().TakeGridEvents().empty());
  rig.Press(keys::kReturn);
  const auto events = rig.Events();
  Expect(!events.empty() && events.front().kind == Kind::kCommitted);
}

// Covers: spreadsheet R13, R21: the edit field is kept over its cell as the
// grid scrolls, clipped to the cell area (the grid less its headers).
void TestTheEditFieldFollowsItsCellWhileTheGridScrolls() {
  Rig rig;
  rig.Press(keys::kDown);
  rig.Press('a', "a");
  rig.Ask(app::OpenEdit{1, kGrid, 1, 0, kEdit, "", rig.Events().back().serial});
  (void)rig.Events();
  const double was = rig.Node(kEdit).box.y;
  rig.Scroll(0, 1200);
  Glide(rig);
  const auto &field = rig.Node(kEdit);
  Expect(field.box.y < was - 9.9 && field.box.y > was - 10.1);
  // The cell's top is above the area, which cuts it.
  Expect(field.visible.y >= 40 + 24);
  Expect(rig.Scene().TakeGridEvents().empty());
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

// Covers: spreadsheet R33: cells set are shown, and a cell with text has a
// drawn text part.
void TestCellsSetAreDrawn() {
  Rig rig;
  const std::size_t before = rig.TextParts();
  rig.SetCell(0, 0, "hello");
  rig.SetCell(2, 1, "3.5", app::CellKind::kNumber);
  Expect(rig.TextParts() == before + 2);
}

// Covers: spreadsheet R19, R34: the app's `select-cell` that has seen the
// latest event moves the selection and tells the app nothing of it, and a
// stale one is ignored.
void TestTheAppsSelectMovesWhatItHasSeen() {
  Rig rig;
  rig.Press(keys::kDown);
  const auto events = rig.Events();
  rig.Ask(app::SelectCell{1, kGrid, 7, 3, events.back().serial});
  Expect(rig.Events().empty());
  rig.Press(keys::kDown);
  Expect(rig.Events().back().row == 8);
  rig.Ask(app::SelectCell{1, kGrid, 0, 0, 0});
  rig.Press(keys::kDown);
  Expect(rig.Events().back().row == 9);
}

// Covers: spreadsheet R19, R34: a press on a cell selects it, one of count 2
// starts an edit, and a press on the bar with no edit starts one in the bar.
void TestPressesSelectAndStartEdits() {
  Rig rig;
  // Cell 2, 1: x 48 + 100 + 10, y 40 + 24 + 24 * 2 + 5.
  rig.Click(48 + 100 + 10, 40 + 24 + 48 + 5);
  auto events = rig.Events();
  Expect(events.size() == 1 && events.at(0).kind == Kind::kSelected);
  Expect(events.at(0).row == 2 && events.at(0).column == 1);
  rig.Click(48 + 100 + 10, 40 + 24 + 48 + 5, 2);
  events = rig.Events();
  Expect(!events.empty() && events.back().kind == Kind::kStartEdit);
  rig.Press(keys::kEscape);
  (void)rig.Events();
  rig.Click(10, 10);
  events = rig.Events();
  Expect(!events.empty() && events.back().kind == Kind::kStartEdit &&
         events.back().in_bar);
}

// Covers: spreadsheet R16, R34: a header press is no cell, and a grid made
// smaller keeps the selection in it.
void TestAHeaderPressSelectsNothingAndAShrinkMovesTheSelection() {
  Rig rig;
  rig.Click(10, 40 + 5);
  Expect(rig.Events().empty());
  for (int i = 0; i < 20; ++i) {
    rig.Press(keys::kDown);
  }
  (void)rig.Events();
  rig.Ask([] {
    auto grid = Placed<app::SetGrid>(kGrid, 0, 40, 300, 200);
    grid.rows = 5;
    grid.columns = 3;
    grid.item.enabled = true;
    grid.bar = kBar;
    return grid;
  }());
  rig.Press(keys::kUp);
  const auto events = rig.Events();
  Expect(events.size() == 1 && events.at(0).row == 3);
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
  TestTheAppsEditCallsTakeNoEffectWithNoRoomForTheirEvents();
  TestArrowKeysMoveTheSelectionAndTellTheApp();
  TestTypingShowsTheTextInTheCellAtOnceAndTellsTheApp();
  TestAKeyTakesNoEffectWithNoRoomForItsEvents();
  TestTheAppsOpenEditPutsThePendingTextInTheEditField();
  TestTheEditFieldStaysOpenAndFocusedScrolledOutOfView();
  TestTheEditFieldFollowsItsCellWhileTheGridScrolls();
  TestScrollingAcrossAndDownBringsCellsIntoView();
  TestCellsSetAreDrawn();
  TestTheAppsSelectMovesWhatItHasSeen();
  TestPressesSelectAndStartEdits();
  TestAHeaderPressSelectsNothingAndAShrinkMovesTheSelection();
  TestAFocusedGridWithSelectionFocusDrawsNoRingAndTheActiveOutline();
  TestAGridWithoutFocusDrawsTheInactiveOutline();
  TestAFocusedGridWithNoRowsDrawsTheRing();
  return check_status();
}
