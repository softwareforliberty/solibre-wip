// A grid's selection, pending edit, commit texts and open edit, and the
// events it tells the app (spreadsheet R16, R19, R20, R22, R34). The worker
// keeps all of it, so a grid answers keys and presses with no app: the app's
// `Select` and `OpenEdit` carry the serial of the last event it had seen, and
// are ignored when a move or an edit change it hadn't seen came first. The
// caller gives each call the room the app's outbox has for events, and a key
// or press that would add more takes no effect. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_EDITOR_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_EDITOR_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "scene/grid_geometry.h"

namespace solibre::display {

/// The keys a grid acts on, as `Interaction` maps them (R16, R19, R20, R22).
enum class GridKey : std::uint8_t {
  kLeft,
  kRight,
  kUp,
  kDown,
  kTab,
  kShiftTab,
  kEnter,
  kShiftEnter,
  kEscape,
  kBackSpace,
  kDelete,
  kF2,
  /// Printable text, given beside the key.
  kText,
  /// Any other key: it changes nothing.
  kOther,
};

/// What a grid tells the app (R34), in the order they happened.
enum class GridEventKind : std::uint8_t {
  kSelected,
  kStartEdit,
  kPending,
  kDropped,
  kOpened,
  kCommitted,
  kCancelled,
  kCleared,
};

/// One event: numbered in order from 1, naming the cell it happened on.
struct GridEvent {
  std::uint32_t serial = 0;
  GridEventKind kind = GridEventKind::kSelected;
  scene::CellPos cell;
  /// A start or an open in the formula bar.
  bool in_bar = false;
  /// A commit whose text follows the cell's input.
  bool after_input = false;
  /// The whole pending text, or the committed text.
  std::string text;
  friend bool operator==(const GridEvent &, const GridEvent &) = default;
};

/// The fields an edit lives in.
enum class GridField : std::uint8_t { kEditField, kBar };

/// Where the focus goes.
enum class GridFocus : std::uint8_t { kNone, kGrid, kEditField, kBar };

/// What a call did, for the owner to carry out.
struct GridEffects {
  std::vector<GridEvent> events;
  GridFocus focus = GridFocus::kNone;
  /// The selection moved: the view reveals it (R17).
  bool reveal = false;
  /// What the grid draws changed.
  bool redraw = false;
};

/// An open edit the app asked for: the field it is in and what it holds.
struct OpenedEdit {
  GridField field = GridField::kEditField;
  /// The app's text then the pending text, each cut at 1,024 bytes on a
  /// character boundary.
  std::string text;
  GridEffects effects;
};

/// The pending edit, as drawn.
struct PendingView {
  std::string_view text;
  /// Started by typing: the text is drawn in place of the shown text, not
  /// after it.
  bool by_typing = false;
  bool in_bar = false;
};

/// The text a commit draws until the app sets its cell.
struct CommitView {
  std::string_view text;
  bool after_input = false;
};

class GridEditor {
 public:
  /// A grid of `rows` by `columns`, A1 selected.
  GridEditor(std::uint32_t rows, std::uint32_t columns)
      : rows_(rows), columns_(columns) {}

  /// A key on the focused grid, `text` beside `kText`. `room` is the number
  /// of events the outbox can keep: an action that would add more takes no
  /// effect. While an edit is open the grid is not focused and the key does
  /// nothing.
  [[nodiscard]] GridEffects Key(GridKey key, std::string_view text,
                                std::size_t room);

  /// A press on the grid at `hit` of press `count`. `field_text` is the open
  /// edit's text, which a press on another cell commits.
  [[nodiscard]] GridEffects Press(const scene::GridHit &hit, int count,
                                  std::string_view field_text,
                                  std::size_t room);

  /// A press on the formula bar with no edit open.
  [[nodiscard]] GridEffects BarPressed(std::size_t room);

  /// A key of the open edit's focused field that R20 takes, `field_text`
  /// being its text. Left and Right and all other keys do nothing.
  [[nodiscard]] GridEffects EditKey(GridKey key, std::string_view field_text,
                                    std::size_t room);

  /// A press on one of the open edit's fields: it takes the focus.
  [[nodiscard]] GridEffects FieldPressed(GridField field);

  /// The app's `select-cell`, `seen` the serial of the latest event it had:
  /// ignored after a move, edit start or pending change it hadn't seen,
  /// during an open edit and outside the grid; else it selects the cell, a
  /// pending edit dropped.
  [[nodiscard]] GridEffects Select(scene::CellPos cell, std::uint32_t seen);

  /// The app's `open-edit` on `cell` in `field`, holding `text` then the
  /// pending text, which it takes; nothing when the cell isn't the selected
  /// one, an edit is open, or a move or a drop the app hadn't seen came
  /// first. An edit pressed in the bar during pending opens there.
  [[nodiscard]] std::optional<OpenedEdit> OpenEdit(scene::CellPos cell,
                                                   GridField field,
                                                   std::string_view text,
                                                   std::uint32_t seen);

  /// The app's `end-edit`: commits the open edit, whose field holds
  /// `field_text`, with no move.
  [[nodiscard]] GridEffects EndEdit(std::string_view field_text);

  /// The app set these cells: their commit texts are dropped.
  void CellsSet(std::span<const scene::CellPos> cells);

  /// The grid is now `rows` by `columns`.
  void Resize(std::uint32_t rows, std::uint32_t columns);

  [[nodiscard]] scene::CellPos Selected() const { return selected_; }
  [[nodiscard]] std::uint32_t Serial() const { return serial_; }
  /// The field an edit is open in, if one is.
  [[nodiscard]] std::optional<GridField> OpenField() const { return open_; }
  [[nodiscard]] std::optional<PendingView> Pending() const;
  [[nodiscard]] std::optional<CommitView> CommitText(scene::CellPos cell) const;
  /// How many commit texts are drawn.
  [[nodiscard]] std::size_t Commits() const { return commits_.size(); }

 private:
  struct PendingEdit {
    std::string text;
    bool by_typing = false;
    bool in_bar = false;
  };
  struct Commit {
    scene::CellPos cell;
    std::string text;
    bool after_input = false;
  };

  /// Adds an event on the selected cell, numbered next.
  GridEvent &Emit(GridEffects &out, GridEventKind kind, std::string text = {});
  /// The cell a move key goes to, none at the sheet's edge.
  [[nodiscard]] std::optional<scene::CellPos> Target(GridKey key) const;
  /// Ends the pending edit as a commit to the selected cell.
  void CommitPending(GridEffects &out);
  /// Ends the open edit as a commit with the field's text, the grid focused.
  void CommitOpen(GridEffects &out, std::string_view field_text);
  void MoveTo(GridEffects &out, scene::CellPos cell);
  /// Ends what is pending or open and moves to `target` if there is one:
  /// the events are a commit, and its move when the cell changes.
  void EndAndMove(GridEffects &out, std::string_view field_text,
                  std::optional<scene::CellPos> target);
  void Draw(scene::CellPos cell, std::string text, bool after_input);
  void TypeWhilePending(GridEffects &out, PendingEdit &pending,
                        std::string_view text, std::size_t room);
  void PressOther(GridEffects &out, scene::CellPos cell,
                  std::string_view field_text, std::size_t room);
  void KeyWhilePending(GridEffects &out, PendingEdit &pending, GridKey key,
                       std::string_view text, std::size_t room);
  void KeyWhileIdle(GridEffects &out, GridKey key, std::string_view text,
                    std::size_t room);
  void ChangePending(GridEffects &out, const PendingEdit &pending);

  std::uint32_t rows_;
  std::uint32_t columns_;
  scene::CellPos selected_;
  std::uint32_t serial_ = 0;
  /// The serials of the latest move, edit start, pending change and drop.
  std::uint32_t move_serial_ = 0;
  std::uint32_t start_serial_ = 0;
  std::uint32_t pending_serial_ = 0;
  std::uint32_t drop_serial_ = 0;
  std::optional<PendingEdit> pending_;
  std::optional<GridField> open_;
  std::vector<Commit> commits_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_EDITOR_H_
