// The audit's measurement of Spreadsheet at the sizes spreadsheet Q3 names: the
// document window at 800 by 560 units at scale 2, a grid of 1,000 rows and 26
// columns in it, drawn in the shipped theme's fonts with every frame
// rasterized. The sheet is Spreadsheet's own core; its cells go through the
// toolkit's `GridCopy` on the worker's `RopeAllocator`, its groups' sets are
// applied to the worker's scene trees as `set-cells`, and each frame is made
// and drawn through the worker's core as the worker does. It times:
//   - reading a CSV of 1,000 by 26 numbers and evaluating every cell, and the
//     worker's first frame of that sheet from its first transaction;
//   - 200 scroll steps across and down the full sheet, and 200 selection
//     moves, each frame;
//   - 100 commits to `A1` of a sheet where every cell depends on it, as a
//     chain and directly, and of a sheet of ranges: the recalculation, and the
//     commit through to the frame that shows the new values;
//   - reading a CSV at the limit of range cells;
//   - a 256-cell group applied to grids of 1,000 and 26,000 cells, and the
//     first load of 26,000 cells in one `Apply`, which have no target and are
//     printed for the record.
// Each opening and first frame is the fastest of five runs after a warm-up.
// Every figure is printed with its target and limit; one over its limit fails
// the run.
// jscpd:ignore-start (this program is built like text_area_speed.cc, and
// shares its rig and its helpers: to be moved to a header both include)
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../display-worker/core/placed.h"
#include "../display-worker/core/shown_text.h"
#include "../drawing/fixtures.h"
#include "../render/reference.h"
#include "../text/font_files.h"
#include "core/address.h"
#include "core/csv.h"
#include "core/frame.h"
#include "core/grid_cells.h"
#include "core/grid_copy.h"
#include "core/scene_tree.h"
#include "core/sheet.h"
#include "core/shown.h"
#include "core/window_scene.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/keysyms.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "solibre/toolkit/types.h"
#include "speed_support.h"
#include "text/fonts.h"
#include "text/unicode.h"

// The sizes and targets are the spec's Q3.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
namespace keysym = solibre::display::keysym;
namespace sp = solibre::spreadsheet;
namespace toolkit = solibre::toolkit;
namespace speed = solibre::display::testing::speed;
using solibre::display::testing::Added;
using solibre::display::testing::Image;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::Placed;
using speed::Clock;
using speed::Milliseconds;
using speed::P95;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kLinkedField = 3;
constexpr std::uint32_t kCellEditor = 4;
constexpr std::uint32_t kGrid = 5;
constexpr int kWindowWidth = 800;
constexpr int kWindowHeight = 560;
constexpr int kBarHeight = 28;
constexpr int kGridTop = 56;
constexpr double kScale = 2;
constexpr int kSubunit = 256;
constexpr std::int64_t kMicrosPerStep = 1000;
constexpr int kSteps = 200;
constexpr int kCommits = 100;
constexpr int kRowHeight = 24;
constexpr int kStepDown = 5 * kRowHeight;
constexpr int kStepAcross = 13;
constexpr int kSetCells = 256;
constexpr int kSmallGrid = 1000;

// The targets, from Q3.
constexpr double kOpenTargetMs = 100.0;
constexpr double kFirstFrameTargetMs = 100.0;
constexpr double kFrameTargetMs = 33.0;
constexpr double kRecalcTargetMs = 20.0;
constexpr double kRangeRecalcTargetMs = 50.0;
constexpr double kCommitFrameTargetMs = 100.0;
constexpr double kLimitOpenTargetMs = 200.0;

void Check(bool holds) {
  if (!holds) {
    std::fputs("sheet-speed: the measurement went wrong\n", stderr);
    std::exit(2);
  }
}

// Prints a figure and whether it fails.
bool Report(std::string_view name, double value, double target) {
  return speed::ReportFigure("sheet-speed", name, value, target);
}

// Prints the runs of `timing`, then its figure, and whether it fails.
bool ReportRepeated(std::string_view name, const speed::RepeatedTiming &timing,
                    double target) {
  speed::ReportRuns("sheet-speed", name, timing);
  return Report(name, timing.Value(), target);
}

// Prints a figure that has no target.
void Note(const char *name, double value) {
  std::println("sheet-speed: {} {:.2f} ms", name, value);
}

// ---- The sheets, as the CSV files they are read from ----------------------

// A CSV file of `rows` by `columns`, each field what `field(row, column)`
// gives, each record ended by CR LF.
template <typename Field>
std::string CsvOf(int rows, int columns, Field field) {
  std::string csv;
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      if (column != 0) {
        csv.push_back(',');
      }
      csv += field(row, column);
    }
    csv += "\r\n";
  }
  return csv;
}

// Numbers in every cell.
std::string NumbersCsv() {
  return CsvOf(sp::kRows, sp::kColumns, [](int row, int column) {
    return std::to_string(row * sp::kColumns + column) + ".5";
  });
}

// Every cell but `A1` reads the cell before it in row order (a chain), or `A1`.
std::string DependentCsv(bool chain) {
  return CsvOf(sp::kRows, sp::kColumns, [chain](int row, int column) {
    const int index = row * sp::kColumns + column;
    if (index == 0) {
      return std::string("1");
    }
    const sp::Address from = sp::AddressOfIndex(chain ? index - 1 : 0);
    return "=" + sp::AddressText(from) + "+1";
  });
}

// Numbers in `A1:A1000`, `=SUM(A1:A1000)` in each row of `B` and
// `=SUM(A1:An)` in row n of `C`.
std::string RangesCsv() {
  return CsvOf(sp::kRows, 3, [](int row, int column) {
    switch (column) {
      case 0:
        return std::to_string(row + 1);
      case 1:
        return std::string("=SUM(A1:A1000)");
      default:
        return "=SUM(A1:A" + std::to_string(row + 1) + ")";
    }
  });
}

// Numbers, but for `=SUM(A1:Y1000)` in the first 80 cells of `Z`: the range
// cells of 2,000,000.
std::string LimitCsv() {
  return CsvOf(sp::kRows, sp::kColumns, [](int row, int column) {
    if (column == sp::kColumns - 1) {
      return row < 80 ? std::string("=SUM(A1:Y1000)") : std::string();
    }
    return std::to_string(row + column);
  });
}

// A sheet read and evaluated, and the milliseconds that took.
struct Opened {
  sp::Sheet sheet;
  double millis;
};

Opened Open(const std::string &csv) {
  const auto begin = Clock::now();
  auto records = sp::ReadCsv(csv, solibre::memory::HeapMemory());
  Check(records.has_value());
  auto sheet = sp::Sheet::Create(solibre::memory::HeapMemory());
  Check(sheet.has_value() && sheet->LoadAll(records->fields()).has_value());
  const double millis = Milliseconds(Clock::now() - begin);
  return {.sheet = std::move(*sheet), .millis = millis};
}

// ---- The toolkit's copy of the cells ---------------------------------------

toolkit::CellKind CellKindOf(sp::ShownKind kind) {
  switch (kind) {
    case sp::ShownKind::kStart:
      return toolkit::CellKind::kStart;
    case sp::ShownKind::kEnd:
      return toolkit::CellKind::kEnd;
    case sp::ShownKind::kNumber:
      return toolkit::CellKind::kNumber;
  }
  return toolkit::CellKind::kStart;
}

app::CellKind WireKindOf(toolkit::CellKind kind) {
  switch (kind) {
    case toolkit::CellKind::kStart:
      return app::CellKind::kStart;
    case toolkit::CellKind::kEnd:
      return app::CellKind::kEnd;
    case toolkit::CellKind::kNumber:
      return app::CellKind::kNumber;
  }
  return app::CellKind::kStart;
}

// The cell of the sheet's address, as the toolkit's grid names it.
toolkit::Cell CellOf(sp::Address address) {
  return {.row = static_cast<std::uint32_t>(address.row),
          .column = static_cast<std::uint32_t>(address.column)};
}

// Holds what `sheet` shows at `address` in `copy`.
void CopyShown(const sp::Sheet &sheet, sp::Address address,
               solibre::toolkit::detail::GridCopy &copy) {
  const sp::Shown shown = sheet.ShownAt(address);
  Check(copy.Set(CellOf(address), shown.text(), CellKindOf(shown.kind))
            .has_value());
}

// A set of a group as the `set-cells` that carries it.
app::SetCells SetCellsOf(
    std::span<const solibre::toolkit::detail::GroupCell> set) {
  app::SetCells message;
  message.window = kWindow;
  message.node = kGrid;
  message.cells.reserve(set.size());
  for (const auto &cell : set) {
    message.cells.push_back(
        {.row = cell.cell.row,
         .column = cell.cell.column,
         .kind = WireKindOf(cell.kind),
         .bytes = static_cast<std::uint32_t>(cell.text.Size())});
    cell.text.ForEachChunk(
        0, cell.text.Size(),
        [&message](std::string_view chunk) { message.texts.append(chunk); });
  }
  return message;
}

// The `set-cells` of a copy's whole group, which the copy is not yet answered.
std::vector<app::SetCells> SetsOfGroup(
    solibre::toolkit::detail::GridCopy &copy) {
  auto taken = copy.TakeGroup();
  Check(taken.has_value());
  std::vector<app::SetCells> sets;
  const std::optional<solibre::toolkit::detail::CellGroup> made =
      std::move(taken).value_or(std::nullopt);
  if (made.has_value()) {
    const solibre::toolkit::detail::CellGroup &group = *made;
    for (std::size_t set = 0; set < group.SetCount(); ++set) {
      sets.push_back(SetCellsOf(group.SetCells(set)));
    }
  }
  Check(!sets.empty());
  return sets;
}

// The same, answered: the worker took it.
std::vector<app::SetCells> SetsOf(solibre::toolkit::detail::GridCopy &copy) {
  std::vector<app::SetCells> sets = SetsOfGroup(copy);
  Check(copy.Answered(false));
  return sets;
}

// ---- The worker's core around one grid -------------------------------------

// The worker's core around the window's grid, driven as the worker drives it,
// in the shipped theme's fonts with every frame rasterized.
class Rig {
 public:
  Rig()
      : trees_(kScale),
        theme_(solibre::display::testing::ShippedTheme()),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(LoadFonts(theme_, files_)),
        layouter_(fonts_, unicode_, kScale),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Check(trees_
              .Apply(app::CreateWindow{.window = kWindow,
                                       .title = "t",
                                       .width = kWindowWidth,
                                       .height = kWindowHeight,
                                       .min_width = 64,
                                       .min_height = 64,
                                       .resizable = false})
              .has_value());
    AddField(kLinkedField, 0);
    Check(trees_.Apply(Added(kGrid, app::NodeKind::kGrid)).has_value());
    AddField(kCellEditor, kBarHeight / 2, kGrid);
    auto grid = Placed<app::SetGrid>(kGrid, 0, kGridTop, kWindowWidth,
                                     kWindowHeight - kGridTop);
    grid.rows = sp::kRows;
    grid.columns = sp::kColumns;
    grid.item.enabled = true;
    grid.linked_field = kLinkedField;
    Check(trees_.Apply(grid).has_value());
    scene_ = solibre::display::testing::ShownFocused(trees_, kWindow, now_,
                                                     styling_);
  }

  // Applies the sets as one transaction, as they arrive one after another,
  // then commits it and draws the frame.
  void Deliver(const std::vector<app::SetCells> &sets) {
    for (const app::SetCells &set : sets) {
      Check(trees_.Apply(set).has_value());
    }
    Show();
  }

  // The group the copy holds, delivered and answered, the frame drawn.
  void Deliver(solibre::toolkit::detail::GridCopy &copy) {
    for (const app::SetCells &set : SetsOfGroup(copy)) {
      Check(trees_.Apply(set).has_value());
    }
    Show();
    Check(copy.Answered(false));
  }

  // The window's pointer is over the grid, and a scroll of a finger moves it.
  void ScrollBy(int dx, int dy) {
    Pointer(kWindowWidth / 2, kWindowHeight / 2);
    scene_->OnScroll({.window = kWindow,
                      .source = worker::ScrollSource::kFinger,
                      .dx = dx,
                      .dy = dy,
                      .stop = false},
                     now_);
    Settle();
  }

  // The key goes down and up; the frame is drawn.
  void Press(std::uint32_t key) {
    (void)scene_->OnKey(worker::Key{.window = kWindow,
                                    .keysym = key,
                                    .text = "",
                                    .pressed = true,
                                    .repeat = false},
                        now_, styling_);
    (void)scene_->OnKey(worker::Key{.window = kWindow,
                                    .keysym = key,
                                    .text = "",
                                    .pressed = false,
                                    .repeat = false},
                        now_, styling_);
    Settle();
  }

  // A press and a release at the grid's middle, which selects a cell there.
  void ClickMiddle() {
    Pointer(kWindowWidth / 2, kWindowHeight / 2, worker::PointerKind::kPress);
    Pointer(kWindowWidth / 2, kWindowHeight / 2, worker::PointerKind::kRelease);
    Settle();
  }

 private:
  static solibre::display::Fonts LoadFonts(const solibre::display::Theme &theme,
                                           MemoryFonts &files) {
    auto fonts = solibre::display::Fonts::Load(theme, kScale, files);
    Check(fonts.has_value());
    return *std::move(fonts);
  }

  void AddField(std::uint32_t node, int y, std::uint32_t parent = 0) {
    Check(trees_.Apply(Added(node, app::NodeKind::kField, parent)).has_value());
    auto field = Placed<app::SetField>(node, 0, y, 100, 20);
    field.max_length = 1024;
    field.item.enabled = true;
    Check(trees_.Apply(field).has_value());
  }

  void Pointer(int x, int y,
               worker::PointerKind kind = worker::PointerKind::kMotion) {
    now_ += kMicrosPerStep;
    scene_->OnPointer({.window = kWindow,
                       .kind = kind,
                       .button = worker::Button::kLeft,
                       .x = x * kSubunit,
                       .y = y * kSubunit,
                       .time = static_cast<std::uint64_t>(now_)},
                      now_, styling_);
  }

  // Commits what was applied, tells the scene and draws the frame.
  void Show() {
    now_ += kMicrosPerStep;
    const solibre::display::CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(kWindow)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now_, styling_);
    for (const solibre::display::GridAnswer &answer : result.grids) {
      scene_->OnGrid(answer, now_, styling_);
    }
    Draw(scene_->Frame(now_, styling_));
  }

  // Makes and draws the frame, taking the events the app would read.
  void Settle() {
    now_ += kMicrosPerStep;
    Draw(scene_->Frame(now_, styling_));
  }

  // Draws the damaged part of the window and rasterizes it.
  void Draw(const solibre::display::Region &damage) {
    solibre::display::DrawList list;
    scene_->Draw(list, damage);
    if (!image_) {
      const auto &content = scene_->Shown().content;
      image_.emplace(content.width, content.height, 0);
    }
    solibre::display::PixelTarget target = image_->Target();
    renderer_.Render(list, damage, target);
  }

  solibre::display::SceneTrees trees_;
  solibre::display::Theme theme_;
  MemoryFonts files_;
  solibre::display::Fonts fonts_;
  solibre::display::Unicode unicode_;
  solibre::display::TextLayouter layouter_;
  solibre::display::Styling styling_;
  solibre::display::CpuRenderer renderer_;
  std::optional<Image> image_;
  std::unique_ptr<solibre::display::WindowScene> scene_;
  std::int64_t now_ = 1000;
};

// Every non-empty cell of `sheet` held in `copy`.
void CopyAll(const sp::Sheet &sheet, solibre::toolkit::detail::GridCopy &copy) {
  for (int i = 0; i < sp::kCells; ++i) {
    const sp::Address address = sp::AddressOfIndex(i);
    if (!sheet.Input(address).empty()) {
      CopyShown(sheet, address, copy);
    }
  }
}

// ---- The figures ------------------------------------------------------------

// Reading the numbers and the worker's first frame of them.
bool MeasureLoad() {
  const std::string csv = NumbersCsv();
  bool failed = ReportRepeated(
      "open 1,000 x 26 numbers",
      speed::Repeat([&csv] { return Open(csv).millis; }), kOpenTargetMs);
  const Opened opened = Open(csv);
  solibre::toolkit::detail::GridCopy copy;
  CopyAll(opened.sheet, copy);
  const std::vector<app::SetCells> sets = SetsOf(copy);
  std::println("sheet-speed: first load is {} set-cells", sets.size());
  // Each run delivers the sets to a new rig, with nothing laid out or shaped
  // by an earlier one (R6).
  failed |= ReportRepeated("first frame from the first transaction",
                           speed::Repeat([&sets] {
                             Rig rig;
                             const auto begin = Clock::now();
                             rig.Deliver(sets);
                             return Milliseconds(Clock::now() - begin);
                           }),
                           kFirstFrameTargetMs);
  return failed;
}

// Scrolling across and down, then moving the selection, a frame each.
bool MeasureScrolling() {
  const Opened opened = Open(NumbersCsv());
  solibre::toolkit::detail::GridCopy copy;
  CopyAll(opened.sheet, copy);
  Rig rig;
  rig.Deliver(SetsOf(copy));
  rig.ClickMiddle();
  std::vector<double> scrolls;
  for (int i = 0; i < kSteps; ++i) {
    const auto begin = Clock::now();
    rig.ScrollBy(kStepAcross, kStepDown);
    scrolls.push_back(Milliseconds(Clock::now() - begin));
  }
  std::vector<double> moves;
  for (int i = 0; i < kSteps; ++i) {
    const auto begin = Clock::now();
    rig.Press(i % 8 == 7 ? keysym::kRight : keysym::kDown);
    moves.push_back(Milliseconds(Clock::now() - begin));
  }
  bool failed = false;
  failed |= Report("scroll step frame p95", P95(scrolls), kFrameTargetMs);
  failed |= Report("selection move frame p95", P95(moves), kFrameTargetMs);
  return failed;
}

// 100 commits to `A1` of the sheet the CSV holds, after one more not counted:
// each recalculated, and shown by the worker's frame.
bool MeasureCommits(const char *name, const std::string &csv,
                    double recalc_target) {
  Opened opened = Open(csv);
  solibre::toolkit::detail::GridCopy copy;
  CopyAll(opened.sheet, copy);
  Rig rig;
  rig.Deliver(SetsOf(copy));
  std::vector<double> recalcs;
  std::vector<double> frames;
  std::size_t changed_cells = 0;
  for (int i = -1; i < kCommits; ++i) {
    // The warm-up, at -1, changes the input too.
    const std::string input = std::to_string(i + 10);
    const auto begin = Clock::now();
    auto changed = opened.sheet.Commit({.row = 0, .column = 0}, input);
    const auto recalculated = Clock::now();
    Check(changed.has_value() && !changed->unchanged);
    for (const sp::Address address : changed->shown.view()) {
      CopyShown(opened.sheet, address, copy);
    }
    rig.Deliver(copy);
    if (i >= 0) {
      recalcs.push_back(Milliseconds(recalculated - begin));
      frames.push_back(Milliseconds(Clock::now() - begin));
      changed_cells = changed->shown.size();
    }
  }
  std::println("sheet-speed: {}: a commit shows {} cells", name, changed_cells);
  const std::string recalc_name = std::string(name) + " recalculation p95";
  const std::string frame_name = std::string(name) + " commit to frame p95";
  bool failed = false;
  failed |= Report(recalc_name, P95(recalcs), recalc_target);
  failed |= Report(frame_name, P95(frames), kCommitFrameTargetMs);
  return failed;
}

// A group of 256 cells applied to a grid of `cells` cells, as the worker
// holds them.
double GroupIntoGrid(int cells) {
  auto &allocator = solibre::display::scene::DefaultRopeAllocator();
  solibre::display::GridCells held(allocator);
  {
    solibre::display::GridGroup fill(allocator);
    for (int i = 0; i < cells; ++i) {
      const std::string text = std::to_string(i);
      Check(fill.Add({.row = static_cast<std::uint32_t>(i / sp::kColumns),
                      .column = static_cast<std::uint32_t>(i % sp::kColumns),
                      .kind = app::CellKind::kNumber,
                      .text = text}));
    }
    const auto begin = Clock::now();
    Check(held.Apply(fill));
    std::println("sheet-speed: first load of {} cells in one Apply {:.2f} ms",
                 cells, Milliseconds(Clock::now() - begin));
  }
  solibre::display::GridGroup group(allocator);
  for (int i = 0; i < kSetCells; ++i) {
    Check(group.Add({.row = static_cast<std::uint32_t>(i / sp::kColumns),
                     .column = static_cast<std::uint32_t>(i % sp::kColumns),
                     .kind = app::CellKind::kNumber,
                     .text = "42"}));
  }
  const auto begin = Clock::now();
  Check(held.Apply(group));
  return Milliseconds(Clock::now() - begin);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  bool failed = false;
  failed |= MeasureLoad();
  failed |= MeasureScrolling();
  failed |= MeasureCommits("chain", DependentCsv(true), kRecalcTargetMs);
  failed |= MeasureCommits("direct", DependentCsv(false), kRecalcTargetMs);
  failed |= MeasureCommits("ranges", RangesCsv(), kRangeRecalcTargetMs);
  const std::string limit_csv = LimitCsv();
  failed |= ReportRepeated(
      "open at the range cells' limit",
      speed::Repeat([&limit_csv] { return Open(limit_csv).millis; }),
      kLimitOpenTargetMs);
  Note("256 cells into a grid of 1,000", GroupIntoGrid(kSmallGrid));
  Note("256 cells into a grid of 26,000", GroupIntoGrid(sp::kCells));
  return failed ? 1 : 0;
}
// jscpd:ignore-end
