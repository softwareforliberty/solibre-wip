#include "sheet.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>

#include "address.h"
#include "dependency_index.h"
#include "evaluator.h"
#include "formula.h"
#include "formula_parser.h"
#include "number_syntax.h"
#include "shown.h"
#include "value.h"

namespace solibre::spreadsheet {

// A formula cell's value as it is stored.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Sheet::StoredValue {
  explicit StoredValue(memory::MemoryPort &memory) : text(memory) {}
  ValueKind kind = ValueKind::kEmpty;
  ErrorCode error = ErrorCode::kValue;
  double number = 0;
  memory::FallibleText text;
};

struct Sheet::Cell {
  explicit Cell(memory::MemoryPort &memory)
      : input(memory), formula(memory), value(memory) {}
  memory::FallibleText input;
  InputKind kind = InputKind::kEmpty;
  bool broken = false;      // a formula that didn't parse: `#ERROR!`
  bool over_limit = false;  // broken for the sheet's range cells (R3)
  double number = 0;        // a number cell's
  Formula formula;          // a formula cell's, empty when it is broken
  StoredValue value;        // a formula cell's
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

namespace {

// The scratch of a recalculation is four int32 a cell, in four parts.
constexpr std::size_t kIndexPart = 0;
constexpr std::size_t kLowPart = 1;
constexpr std::size_t kSlotPart = 2;
constexpr std::size_t kFlagsPart = 3;
constexpr std::size_t kScratchParts = 4;
constexpr std::int32_t kNoSlot = -1;

constexpr std::int32_t kOnStack = 1;
constexpr std::int32_t kSelfReading = 2;
constexpr std::int32_t kInCycle = 4;

// The place of a cell's entry in a part of the scratch.
std::size_t ScratchAt(std::size_t part, int cell) {
  return part * kCells + static_cast<std::size_t>(cell);
}

std::int32_t ScratchStart(std::size_t i) {
  return i / kCells == kSlotPart ? kNoSlot : 0;
}

}  // namespace

// One recalculation: the cells to evaluate in dependency order, their new
// values aside, and the new cell of the one that changed, not yet in the
// sheet.
class Sheet::Recalculation final : public CellReader {
 public:
  /// `changed` is the cell being replaced by `changed_cell`, or -1.
  Recalculation(Sheet &sheet, int changed, const Cell *changed_cell)
      : sheet_(sheet),
        changed_(changed),
        changed_cell_(changed_cell),
        emitted_(*sheet.memory_),
        ends_(*sheet.memory_),
        frames_(*sheet.memory_),
        stack_(*sheet.memory_) {}

  /// Orders the cells to evaluate: those that read a seed, directly or not,
  /// and the seeds. A strongly connected component comes out as one group;
  /// groups come out readers first. False when the memory isn't there.
  bool Order(std::span<const int> seeds) {
    std::int32_t counter = 1;
    for (const int seed : seeds) {
      if (Index(seed) == 0 && !Visit(seed, counter)) {
        return false;
      }
    }
    return true;
  }

  /// Evaluates each group in dependency order into the staged values, noting
  /// each cell evaluated in `changes` when it is not null.
  bool Evaluate(Changed *changes) {
    memory::MemoryPort &memory = *sheet_.memory_;
    if (!staged_.Build(memory, emitted_.size(), [&memory](std::size_t) {
          return StoredValue(memory);
        })) {
      return false;
    }
    for (std::size_t i = 0; i < emitted_.size(); ++i) {
      Slot(emitted_[i]) = static_cast<std::int32_t>(i);
    }
    return EachInOrder([this, changes](std::size_t i) {
      return EvaluateOne(emitted_[i], i, changes);
    });
  }

  /// Lists in `changes.shown` the changed cell and each evaluated cell whose
  /// value differs from the stored one.
  bool Compare(Changed &changes) {
    return EachInOrder([this, &changes](std::size_t i) {
      const int cell = emitted_[i];
      const bool differs =
          cell == changed_ || !Same(sheet_.cells_[cell].value, staged_[i]);
      return !differs || changes.shown.PushBack(AddressOfIndex(cell));
    });
  }

  /// The place in the staged values of the cell's, or -1 when it has none.
  [[nodiscard]] std::int32_t SlotOf(int cell) { return Slot(cell); }
  /// The staged value at `slot`.
  StoredValue &Staged(std::size_t slot) { return staged_[slot]; }
  /// Hands the order the cells were evaluated in, and their values, to the
  /// caller; the recalculation is done with after this.
  void Take(memory::FallibleVector<int> &cells,
            memory::FallibleArray<StoredValue> &values) {
    cells = std::move(emitted_);
    values = std::move(staged_);
  }

  /// Swaps the staged values in, which can't fail.
  void Apply() {
    for (std::size_t i = 0; i < emitted_.size(); ++i) {
      Cell &cell = sheet_.cells_[emitted_[i]];
      if (cell.kind == InputKind::kFormula) {
        cell.value = std::move(staged_[i]);
      }
    }
  }

  /// Clears the scratch of every cell visited, which a finished or failed
  /// recalculation leaves set. A failed one may have cells on its stack that
  /// were never emitted, so it clears all.
  void Reset(bool everything) {
    if (everything) {
      for (std::size_t i = 0; i < sheet_.scratch_.size(); ++i) {
        sheet_.scratch_[i] = ScratchStart(i);
      }
      return;
    }
    for (std::size_t i = 0; i < emitted_.size(); ++i) {
      const int cell = emitted_[i];
      Index(cell) = 0;
      Low(cell) = 0;
      Slot(cell) = kNoSlot;
      Flags(cell) = 0;
    }
  }

  [[nodiscard]] Value Read(int index) const override {
    const Cell &cell = CellAt(index);
    if (cell.kind != InputKind::kFormula) {
      return Sheet::ClassValue(cell);
    }
    const std::int32_t slot = sheet_.scratch_[ScratchAt(kSlotPart, index)];
    return slot >= 0 ? Sheet::ViewOf(staged_[static_cast<std::size_t>(slot)])
                     : Sheet::ViewOf(cell.value);
  }

 private:
  struct Frame {
    int cell;
    int level;
    int position;
  };

  // Calls `each` with the place in `emitted_` of every cell, in dependency
  // order: the groups were emitted readers first, so the last goes first.
  // Stops at the first call that gives false.
  template <typename Each>
  bool EachInOrder(Each each) {
    std::size_t end = emitted_.size();
    for (std::size_t group = ends_.size(); group-- > 0;) {
      const std::size_t first =
          group == 0 ? 0 : static_cast<std::size_t>(ends_[group - 1]);
      for (std::size_t i = first; i < end; ++i) {
        if (!each(i)) {
          return false;
        }
      }
      end = first;
    }
    return true;
  }

  std::int32_t &Index(int cell) {
    return sheet_.scratch_[ScratchAt(kIndexPart, cell)];
  }
  std::int32_t &Low(int cell) {
    return sheet_.scratch_[ScratchAt(kLowPart, cell)];
  }
  std::int32_t &Slot(int cell) {
    return sheet_.scratch_[ScratchAt(kSlotPart, cell)];
  }
  std::int32_t &Flags(int cell) {
    return sheet_.scratch_[ScratchAt(kFlagsPart, cell)];
  }

  [[nodiscard]] const Cell &CellAt(int index) const {
    return index == changed_ ? *changed_cell_ : sheet_.cells_[index];
  }

  static bool Same(const StoredValue &a, const StoredValue &b) {
    if (a.kind != b.kind) {
      return false;
    }
    switch (a.kind) {
      case ValueKind::kEmpty:
        return true;
      case ValueKind::kNumber:
        return a.number == b.number;
      case ValueKind::kText:
        return a.text.view() == b.text.view();
      case ValueKind::kError:
        return a.error == b.error;
    }
    return true;
  }

  // Keeps `value` in `stored`; false when its text can't be copied.
  static bool Store(const Value &value, StoredValue &stored) {
    if (value.kind == ValueKind::kText && !stored.text.Assign(value.text)) {
      return false;
    }
    stored.kind = value.kind;
    stored.error = value.error;
    stored.number = value.number;
    return true;
  }

  bool Enter(int cell, std::int32_t &counter) {
    Index(cell) = counter;
    Low(cell) = counter;
    ++counter;
    Flags(cell) |= kOnStack;
    return stack_.PushBack(cell) &&
           frames_.PushBack({.cell = cell, .level = 0, .position = 0});
  }

  // Tarjan's algorithm over the edges from a cell to the cells that read it,
  // with an explicit stack of frames: no recursion per cell (R12).
  bool Visit(int root, std::int32_t &counter) {
    if (!Enter(root, counter)) {
      return false;
    }
    while (!frames_.empty()) {
      const std::size_t top = frames_.size() - 1;
      const Frame frame = frames_[top];
      if (frame.level == DependencyIndex::kLevels) {
        if (!Leave(frame.cell)) {
          return false;
        }
        continue;
      }
      const Address at = AddressOfIndex(frame.cell);
      const auto readers =
          sheet_.index_.Readers(at.row, at.column, frame.level);
      if (static_cast<std::size_t>(frame.position) >= readers.size()) {
        frames_[top] = {
            .cell = frame.cell, .level = frame.level + 1, .position = 0};
        continue;
      }
      ++frames_[top].position;
      const auto next =
          static_cast<int>(readers[static_cast<std::size_t>(frame.position)]);
      if (!Follow(frame.cell, next, counter)) {
        return false;
      }
    }
    return true;
  }

  // The edge from `cell` to the reader `next`.
  bool Follow(int cell, int next, std::int32_t &counter) {
    if (next == cell) {
      Flags(next) |= kSelfReading;
    } else if (Index(next) == 0) {
      return Enter(next, counter);
    } else if ((Flags(next) & kOnStack) != 0) {
      Low(cell) = std::min(Low(cell), Index(next));
    }
    return true;
  }

  // All of `cell`'s readers are done: it closes a group when nothing below
  // it reaches above it.
  bool Leave(int cell) {
    frames_.PopBack();
    if (Low(cell) == Index(cell) && !CloseGroup(cell)) {
      return false;
    }
    if (!frames_.empty()) {
      const int parent = frames_[frames_.size() - 1].cell;
      Low(parent) = std::min(Low(parent), Low(cell));
    }
    return true;
  }

  bool CloseGroup(int root) {
    const std::size_t first = emitted_.size();
    int member = -1;
    while (member != root) {
      member = stack_[stack_.size() - 1];
      stack_.PopBack();
      Flags(member) &= ~kOnStack;
      if (!emitted_.PushBack(member)) {
        return false;
      }
    }
    const bool cycle =
        emitted_.size() - first > 1 || (Flags(root) & kSelfReading) != 0;
    if (cycle) {
      for (std::size_t i = first; i < emitted_.size(); ++i) {
        Flags(emitted_[i]) |= kInCycle;
      }
    }
    return ends_.PushBack(static_cast<int>(emitted_.size()));
  }

  bool EvaluateOne(int index, std::size_t slot, Changed *changes) {
    const Cell &cell = CellAt(index);
    if (changes != nullptr &&
        !changes->evaluated.PushBack(AddressOfIndex(index))) {
      return false;
    }
    if (cell.kind != InputKind::kFormula) {
      return true;
    }
    Value value;
    if ((Flags(index) & kInCycle) != 0) {
      value = Value::Error(ErrorCode::kCycle);
    } else if (cell.broken) {
      value = Value::Error(ErrorCode::kParse);
    } else {
      value = solibre::spreadsheet::Evaluate(cell.formula, *this);
    }
    return Store(value, staged_[slot]);
  }

  Sheet &sheet_;
  int changed_;
  const Cell *changed_cell_;
  memory::FallibleVector<int> emitted_;
  memory::FallibleVector<int> ends_;
  memory::FallibleVector<Frame> frames_;
  memory::FallibleVector<int> stack_;
  memory::FallibleArray<StoredValue> staged_;
};

namespace {

// Gives `cell` its class and, for a formula, its parse, from its input (R2),
// when the sheet's other formulas hold `others` range cells; false when there
// is no memory. A formula whose range cells would pass the sheet's limit is
// `#ERROR!`, with no reads (R3).
bool ParseInput(std::string_view input, std::int64_t others, double &number,
                InputKind &kind, Formula &formula, bool &broken,
                bool &over_limit) {
  kind = Classify(input);
  if (kind == InputKind::kNumber) {
    number = ParseNumber(input).value_or(0);
  } else if (kind == InputKind::kFormula) {
    std::expected<Formula, ParseFailure> parsed =
        ParseFormula(input, formula.mutable_nodes().memory());
    if (!parsed.has_value()) {
      broken = true;
      return parsed.error() != ParseFailure::kNoMemory;
    }
    if (others + parsed->RangeCells() > kMostRangeCells) {
      broken = true;
      over_limit = true;
    } else {
      formula = std::move(*parsed);
    }
  }
  return true;
}

}  // namespace

Sheet::Sheet(memory::MemoryPort &memory, memory::FallibleArray<Cell> cells,
             memory::FallibleArray<std::int32_t> scratch)
    : memory_(&memory),
      cells_(std::move(cells)),
      index_(memory),
      scratch_(std::move(scratch)) {}

Sheet::Sheet(Sheet &&) noexcept = default;
Sheet &Sheet::operator=(Sheet &&) noexcept = default;
Sheet::~Sheet() = default;

std::expected<Sheet, NoMemory> Sheet::Create(memory::MemoryPort &memory) {
  memory::FallibleArray<Cell> cells;
  memory::FallibleArray<std::int32_t> scratch;
  if (!cells.Build(memory, kCells,
                   [&memory](std::size_t) { return Cell(memory); }) ||
      !scratch.Build(memory, kScratchParts * kCells, ScratchStart)) {
    return std::unexpected(NoMemory{});
  }
  return Sheet(memory, std::move(cells), std::move(scratch));
}

PreparedChange::PreparedChange(Changed changed)
    : changed_(std::move(changed)), cells_(changed_.shown.memory()) {}
PreparedChange::PreparedChange(PreparedChange &&) noexcept = default;
PreparedChange &PreparedChange::operator=(PreparedChange &&) noexcept = default;
PreparedChange::~PreparedChange() = default;

// What a change gives when it changed nothing: the committed cell to show.
std::expected<PreparedChange, NoMemory> Sheet::NothingToSwap(Address address,
                                                             Changed changes) {
  changes.unchanged = true;
  if (!changes.shown.PushBack(address)) {
    return std::unexpected(NoMemory{});
  }
  return PreparedChange(std::move(changes));
}

std::expected<PreparedChange, NoMemory> Sheet::Prepare(Address address,
                                                       std::string_view input) {
  const int at = address.Index();
  Changed changes(*memory_);
  const Cell &old = cells_[at];
  const bool same_input = old.input.view() == input;
  // A formula past the range cells limit is checked again, whatever its text.
  if (same_input && !old.over_limit) {
    return NothingToSwap(address, std::move(changes));
  }
  Cell fresh(*memory_);
  if (!fresh.input.Assign(input) ||
      !ParseInput(fresh.input.view(), range_cells_ - old.formula.RangeCells(),
                  fresh.number, fresh.kind, fresh.formula, fresh.broken,
                  fresh.over_limit)) {
    return std::unexpected(NoMemory{});
  }
  if (same_input && fresh.over_limit) {
    return NothingToSwap(address, std::move(changes));
  }
  changes.unchanged = same_input;
  return Stage(at, std::move(fresh), std::move(changes));
}

// Stages `fresh` for the cell at `at` with everything it changes. The graph is
// the new one's while it recalculates and the old one's again when it is
// done, so the sheet is as it was, with room kept for either.
std::expected<PreparedChange, NoMemory> Sheet::Stage(int at, Cell fresh,
                                                     Changed changes) {
  PreparedChange change(std::move(changes));
  const Cell &old = cells_[at];
  const auto reader = static_cast<std::uint32_t>(at);
  index_.Remove(old.formula.reads(), reader);
  if (!index_.Add(fresh.formula.reads(), reader)) {
    // The lists kept their room, so putting the old reads back can't fail
    // (test_dependency_index).
    (void)index_.Add(old.formula.reads(), reader);
    return std::unexpected(NoMemory{});
  }
  Recalculation work(*this, at, &fresh);
  const int seed = at;
  const bool staged = work.Order({&seed, 1}) &&
                      work.Evaluate(&change.changed_) &&
                      work.Compare(change.changed_);
  index_.Remove(fresh.formula.reads(), reader);
  (void)index_.Add(old.formula.reads(), reader);
  const auto cell_memory = [this](std::size_t) { return Cell(*memory_); };
  if (!staged || !change.cell_.Build(*memory_, 1, cell_memory)) {
    work.Reset(true);
    return std::unexpected(NoMemory{});
  }
  // The new cell carries its own value; the others' go aside.
  if (fresh.kind == InputKind::kFormula) {
    fresh.value =
        std::move(work.Staged(static_cast<std::size_t>(work.SlotOf(at))));
  }
  change.cell_[0] = std::move(fresh);
  change.at_ = at;
  change.non_empty_delta_ =
      (change.cell_[0].kind == InputKind::kEmpty ? 0 : 1) -
      (old.kind == InputKind::kEmpty ? 0 : 1);
  change.range_cells_delta_ =
      change.cell_[0].formula.RangeCells() - old.formula.RangeCells();
  work.Reset(false);
  work.Take(change.cells_, change.values_);
  return change;
}

void Swap(PreparedChange &change, Sheet &sheet) noexcept {
  if (change.cell_.size() == 0) {
    return;
  }
  Sheet::Cell &cell = sheet.cells_[change.at_];
  Sheet::Cell &other = change.cell_[0];
  const auto reader = static_cast<std::uint32_t>(change.at_);
  sheet.index_.Remove(cell.formula.reads(), reader);
  // The lists kept their room for these reads when the change was prepared.
  const bool held = sheet.index_.Add(other.formula.reads(), reader);
  assert(held);
  static_cast<void>(held);
  std::swap(cell, other);
  for (std::size_t i = 0; i < change.cells_.size(); ++i) {
    Sheet::Cell &recalculated = sheet.cells_[change.cells_[i]];
    // The changed cell's value is with it, in the cell.
    if (change.cells_[i] != change.at_ &&
        recalculated.kind == InputKind::kFormula) {
      std::swap(recalculated.value, change.values_[i]);
    }
  }
  sheet.non_empty_ += change.non_empty_delta_;
  sheet.range_cells_ += change.range_cells_delta_;
  change.non_empty_delta_ = -change.non_empty_delta_;
  change.range_cells_delta_ = -change.range_cells_delta_;
}

std::expected<Changed, NoMemory> Sheet::Commit(Address address,
                                               std::string_view input) {
  std::expected<PreparedChange, NoMemory> change = Prepare(address, input);
  if (!change.has_value()) {
    return std::unexpected(change.error());
  }
  Swap(*change, *this);
  return std::move(change->changed_);
}

std::expected<Changed, NoMemory> Sheet::Clear(Address address) {
  return Commit(address, {});
}

std::expected<void, NoMemory> Sheet::LoadAll(std::span<InputRecord> records) {
  memory::FallibleVector<int> formulas(*memory_);
  for (InputRecord &record : records) {
    if (record.text.view().empty()) {
      continue;
    }
    const int at = record.address.Index();
    Cell fresh(*memory_);
    fresh.input = std::move(record.text);
    Cell &cell = cells_[at];
    range_cells_ -= cell.formula.RangeCells();
    if (!ParseInput(fresh.input.view(), range_cells_, fresh.number, fresh.kind,
                    fresh.formula, fresh.broken, fresh.over_limit)) {
      return std::unexpected(NoMemory{});
    }
    index_.Remove(cell.formula.reads(), static_cast<std::uint32_t>(at));
    non_empty_ += cell.kind == InputKind::kEmpty ? 1 : 0;
    range_cells_ += fresh.formula.RangeCells();
    cell = std::move(fresh);
    if (cell.kind == InputKind::kFormula &&
        (!index_.Add(cell.formula.reads(), static_cast<std::uint32_t>(at)) ||
         !formulas.PushBack(at))) {
      return std::unexpected(NoMemory{});
    }
  }
  Recalculation work(*this, -1, nullptr);
  if (!work.Order({formulas.data(), formulas.size()}) ||
      !work.Evaluate(nullptr)) {
    work.Reset(true);
    return std::unexpected(NoMemory{});
  }
  work.Apply();
  work.Reset(false);
  return {};
}

std::string_view Sheet::Input(Address address) const {
  return cells_[address.Index()].input.view();
}

Value Sheet::ClassValue(const Cell &cell) {
  switch (cell.kind) {
    case InputKind::kNumber:
      return Value::Number(cell.number);
    case InputKind::kText:
      return Value::Text(cell.input.view());
    case InputKind::kEmpty:
    case InputKind::kFormula:
      break;
  }
  return Value::Empty();
}

Value Sheet::ViewOf(const StoredValue &stored) {
  switch (stored.kind) {
    case ValueKind::kEmpty:
      return Value::Empty();
    case ValueKind::kNumber:
      return Value::Number(stored.number);
    case ValueKind::kText:
      return Value::Text(stored.text.view());
    case ValueKind::kError:
      return Value::Error(stored.error);
  }
  return Value::Empty();
}

Value Sheet::Read(int index) const {
  const Cell &cell = cells_[index];
  return cell.kind == InputKind::kFormula ? ViewOf(cell.value)
                                          : ClassValue(cell);
}

Value Sheet::ValueAt(Address address) const { return Read(address.Index()); }

Shown Sheet::ShownAt(Address address) const {
  return ShownOf(Read(address.Index()));
}

}  // namespace solibre::spreadsheet
