// A document's session (spreadsheet R18 to R23, R27, R49): owns its `Sheet`
// and `EditFlow`, takes the grid's events, a step's reversal, a settle and a
// later turn's post, and gives plain operations on the grid: the
// cells to set, the selection, the edit to open or end, the address box and
// the formula bar, the answer to a settle. It keeps each cell the grid
// refused and gives it again with its next sets. Pure: no toolkit type.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include <solibre/memory/memory.h>

#include "address.h"
#include "edit_flow.h"
#include "sheet.h"

// Accessors are named as a plain struct's.
// NOLINTBEGIN(readability-identifier-naming)
namespace solibre::spreadsheet {

/// What the session asks of the window's grid.
class SessionOps {
 public:
  SessionOps() = default;
  SessionOps(const SessionOps &) = delete;
  SessionOps &operator=(const SessionOps &) = delete;
  SessionOps(SessionOps &&) = delete;
  SessionOps &operator=(SessionOps &&) = delete;
  virtual ~SessionOps() = default;

  /// Sets the cell's shown text from the sheet; false when the grid can't
  /// hold it, and the session gives it again with its next sets (R49).
  virtual bool SetCell(Address cell) = 0;
  virtual void Select(Address cell) = 0;
  virtual void OpenEdit(bool in_bar, std::string_view text) = 0;
  virtual void EndEdit() = 0;
  /// The address box (R18).
  virtual void ShowAddress(Address cell) = 0;
  /// The formula bar's text, the selected cell's input (R18), not while an
  /// edit is open.
  virtual void ShowBar(std::string_view text) = 0;
  /// The answer to `Settle`, once, from the event or call that settles it.
  virtual void Settled(bool ok) = 0;
  /// Asks for `SheetSession::OnPost` after the events the grid has sent.
  virtual void RequestPost() = 0;
};

/// What a change is kept as: its step's name (R23).
enum class StepKind : std::uint8_t { kTyping, kClear };

/// Where the session keeps the undo step of each change it makes (R54).
class StepSink {
 public:
  StepSink() = default;
  StepSink(const StepSink &) = delete;
  StepSink &operator=(const StepSink &) = delete;
  StepSink(StepSink &&) = delete;
  StepSink &operator=(StepSink &&) = delete;
  virtual ~StepSink() = default;

  /// Keeps `change`, prepared for the cell `cell`, as the step that reverses
  /// it, taking it from `change`, before the session swaps it in. Gives the
  /// change as kept, which stays where it is until the next step is kept or
  /// the steps are removed, or null when the step can't be held, `change`
  /// then dropped (R49).
  [[nodiscard]] virtual PreparedChange *Keep(PreparedChange &change,
                                             StepKind kind, Address cell) = 0;
};

class SheetSession final : private EditSink {
 public:
  /// A session over `sheet`, with its texts built in `memory`, keeping its
  /// steps in `steps`, which outlives it.
  SheetSession(Sheet sheet, memory::MemoryPort &memory, StepSink &steps);
  SheetSession(const SheetSession &) = delete;
  SheetSession &operator=(const SheetSession &) = delete;
  SheetSession(SheetSession &&) = delete;
  SheetSession &operator=(SheetSession &&) = delete;
  ~SheetSession() override = default;

  /// Gives the operations to `ops`, which must outlive the attachment; with
  /// none attached, operations are dropped and a cell counted taken.
  /// `Detach` before the window's grid goes.
  void Attach(SessionOps &ops) { ops_ = &ops; }
  void Detach() { ops_ = nullptr; }

  /// Fills the sheet from a file (R11), taking the texts; every cell is
  /// evaluated and the document is then as the file has it.
  [[nodiscard]] std::expected<void, NoMemory> Load(
      std::span<InputRecord> records);
  /// Replaces the whole sheet by the file's cells, as `Load` fills one, and
  /// sets each cell that was or is now non-empty, the emptied ones too, and
  /// shows the selection (file-tracking R33). The sheet is swapped in only
  /// when it is built whole: `NoMemory` leaves the sheet and the grid as they
  /// were. No step is kept or removed.
  [[nodiscard]] std::expected<void, NoMemory> Replace(
      std::span<InputRecord> records);
  /// Sets every non-empty cell (the window's first transaction), and shows
  /// the selection.
  void SetAllCells();

  // The grid's events, each with its own cell.
  void OnSelected(Address cell);
  void OnStartEdit(Address cell, bool in_bar);
  void OnPending(Address cell, std::string_view text);
  void OnDropped(Address cell);
  void OnOpened(Address cell, bool in_bar);
  void OnCommit(Address cell, bool after_input, std::string_view text);
  void OnCancel(Address cell);
  void OnClear(Address cell);
  /// The post `RequestPost` asked for.
  void OnPost();

  /// R23: swaps `change`, a step's, into the sheet, or out again, for the
  /// cell `cell`: sets the cells it shows, selects `cell` and recalculates by
  /// the change's own values.
  void Reverse(PreparedChange &change, Address cell);
  /// Whether an edit is open, asked or pending, when Undo is refused (R23).
  [[nodiscard]] bool Busy() const { return flow_.Busy(); }

  /// R27: answered through `Settled`.
  void Settle();
  [[nodiscard]] const Sheet &sheet() const { return sheet_; }
  [[nodiscard]] Address selected() const { return flow_.selected(); }
  /// Whether an edit is open (R21): the edit field and the formula bar then
  /// follow each other.
  [[nodiscard]] bool EditOpen() const { return flow_.EditOpen(); }

 private:
  // EditSink: what the flow asks.
  bool Commit(Address cell, std::string_view text) override;
  void ShowAgain(Address cell) override;
  void Select(Address cell) override;
  void OpenEdit(bool in_bar, std::string_view text) override;
  void EndEdit() override;
  void Settled(bool ok) override;
  void RequestPost() override;

  void SetCellAt(Address cell);
  void SetCells(const Changed &changed, Address first);
  void GiveAgainRefused();
  void Refresh();

  Sheet sheet_;
  memory::MemoryPort *memory_;
  StepSink *steps_;
  EditFlow flow_;
  SessionOps *ops_ = nullptr;
  // One flag a cell: a cell the grid refused.
  std::array<unsigned char, kCells> refused_{};
  int refused_count_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_SESSION_H_
