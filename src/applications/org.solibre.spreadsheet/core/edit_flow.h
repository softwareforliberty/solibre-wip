// The app's view of the grid's editing (spreadsheet R19 to R22, R27, R49):
// from the grid's events, in order, what to ask of the grid and the sheet
// next: the edit to open, the text to commit, a failed commit's edit to open
// again, the answer to a settle. Each event acts on its own cell, never on a
// selection kept elsewhere. Pure: it holds no toolkit type.
#ifndef SOLIBRE_SPREADSHEET_CORE_EDIT_FLOW_H_
#define SOLIBRE_SPREADSHEET_CORE_EDIT_FLOW_H_

#include <cstdint>
#include <string_view>

#include <solibre/memory/memory.h>

#include "address.h"
#include "sheet.h"

// Accessors are named as a plain struct's.
// NOLINTBEGIN(readability-identifier-naming)
namespace solibre::spreadsheet {

/// Where an edit is open: in the cell's own editor, or in the formula bar.
enum class EditIn : std::uint8_t { kCell, kFormulaBar };

/// What the flow asks, each call made in order, none after the event that
/// asked it has returned.
class EditSink {
 public:
  EditSink() = default;
  EditSink(const EditSink &) = delete;
  EditSink &operator=(const EditSink &) = delete;
  EditSink(EditSink &&) = delete;
  EditSink &operator=(EditSink &&) = delete;
  virtual ~EditSink() = default;

  /// Sets `cell`'s input to `text` (R20); false, changing nothing, when
  /// Spreadsheet couldn't hold it (R49).
  virtual bool Commit(Address cell, std::string_view text) = 0;
  /// Sets `cell`'s shown text again, replacing what the grid drew for a
  /// commit that wasn't held (R49).
  virtual void ShowAgain(Address cell) = 0;
  virtual void Select(Address cell) = 0;
  /// Opens the edit on the cell last selected or asked to select, in the
  /// formula bar when `in` is `kFormulaBar`, holding `text`.
  virtual void OpenEdit(EditIn in, std::string_view text) = 0;
  /// Commits the open edit with no move.
  virtual void EndEdit() = 0;
  /// The answer to `Settle`, once.
  virtual void Settled(bool ok) = 0;
  /// Asks for `EditFlow::OnPost` after the events the grid has already sent.
  virtual void RequestPost() = 0;
};

class EditFlow {
 public:
  /// A flow over `sheet`, building its texts in `memory`.
  EditFlow(const Sheet &sheet, memory::MemoryPort &memory)
      : sheet_(&sheet), memory_(&memory), failed_text_(memory) {}

  // The grid's events (Toolkit API), each in the order it came and with its
  // own cell.
  void OnSelected(Address cell, EditSink &sink);
  void OnStartEdit(Address cell, EditIn in, EditSink &sink);
  void OnPending(Address cell, std::string_view text, EditSink &sink);
  void OnDropped(Address cell, EditSink &sink);
  void OnOpened(Address cell, EditSink &sink);
  void OnCommit(Address cell, bool after_input, std::string_view text,
                EditSink &sink);
  void OnCancel(Address cell, EditSink &sink);
  void OnClear(Address cell, EditSink &sink);

  /// The window moved the selection (undo, redo) with `Select`.
  void Selected(Address cell) { selected_ = cell; }
  /// The cell of the latest event or `Select`, as the grid's `Selected`.
  [[nodiscard]] Address selected() const { return selected_; }

  /// The post `RequestPost` asked for came, after the events already sent:
  /// R49's reopen of a commit that couldn't be held, unless a later commit,
  /// edit start or pending text came.
  void OnPost(EditSink &sink);

  /// A Save, close or quit waits on the edit (R27): answered now, or after
  /// the commit or cancel, on every path.
  void Settle(EditSink &sink);

  /// Whether an edit is open, asked to open or pending: Undo and Redo wait.
  [[nodiscard]] bool Busy() const { return open_ || asked_ || pending_; }
  /// Whether an edit is open: the formula bar then holds the edit's text.
  [[nodiscard]] bool EditOpen() const { return open_; }

 private:
  void Saw(Address cell, EditSink &sink);
  void Ask(Address cell, EditIn in, std::string_view text, EditSink &sink);
  void Commit(Address cell, bool after_input, std::string_view text,
              EditSink &sink);
  void Answer(bool ok, EditSink &sink);
  void AnswerIfNothingWaits(EditSink &sink);
  void NoteLater() { later_ = true; }

  const Sheet *sheet_;
  memory::MemoryPort *memory_;
  Address selected_;
  Address asked_cell_;
  bool asked_ = false;
  bool open_ = false;
  bool pending_ = false;
  bool settling_ = false;
  // A commit that couldn't be held, kept to open again.
  bool failed_ = false;
  bool later_ = false;
  Address failed_cell_;
  memory::FallibleText failed_text_;
};

/// A cell's input as an edit starts on it: each line break as one space, in
/// `text`; false, when there is no memory.
[[nodiscard]] bool InputForEdit(std::string_view input,
                                memory::FallibleText &text);

}  // namespace solibre::spreadsheet
// NOLINTEND(readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_EDIT_FLOW_H_
