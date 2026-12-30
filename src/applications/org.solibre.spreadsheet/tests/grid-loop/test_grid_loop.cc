// Covers: spreadsheet R19, R20, R24, R49
//
// The worker's `GridEditor` and Spreadsheet's `SheetSession` run against each
// other through the test's own queue of grid events and a `room` it sets,
// never the worker's outbox: the app stopped, busy or never reading, keys and
// presses typed meanwhile, and each acceptance line of R19 and R20 that
// depends on the two agreeing.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/address.h"
#include "core/grid_editor.h"
#include "core/sheet.h"
#include "core/sheet_session.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "sheet_fixtures.h"
#include "step_fixtures.h"

// The numbers are rows, columns and counts of keys.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes,bugprone-unchecked-optional-access)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::GridEditor;
using solibre::display::GridEffects;
using solibre::display::GridEvent;
using solibre::display::GridEventKind;
using solibre::display::GridField;
using solibre::display::GridKey;
using solibre::display::scene::CellPos;
using solibre::display::scene::GridHit;
using solibre::memory::MemoryPort;
using solibre::spreadsheet::Address;
using solibre::spreadsheet::SessionOps;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::SheetSession;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::FakeSteps;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
// jscpd:ignore-end

CellPos PosOf(Address cell) {
  return {.row = static_cast<std::uint32_t>(cell.row),
          .column = static_cast<std::uint32_t>(cell.column)};
}

Address AddressOf(CellPos cell) {
  return {.row = static_cast<int>(cell.row),
          .column = static_cast<int>(cell.column)};
}

// The worker's grid and the app's session joined by a queue: what the grid
// tells the app waits in `queue` until `Read`, as it waits in the app's kept
// events while the app is stopped or busy. The edit field is a string the
// test types into.
class Loop final : private SessionOps {
 public:
  explicit Loop(MemoryPort &memory = solibre::memory::HeapMemory())
      : editor_(1000, 26),
        steps_(memory),
        session_(*Sheet::Create(memory), memory, steps_) {
    session_.Attach(*this);
  }

  // What the user does.
  void Type(std::string_view text) {
    Take(editor_.Key(GridKey::kText, text, room));
  }
  void Press(GridKey key) { Take(editor_.Key(key, "", room)); }
  void PressInField(GridKey key) {
    Take(editor_.EditKey(key, field_text, room));
  }
  void PressCell(Address cell, int count = 1) {
    GridHit hit;
    hit.kind = GridHit::Kind::kCell;
    hit.cell = PosOf(cell);
    Take(editor_.Press(hit, count, field_text, room));
  }
  void TypeInField(std::string_view text) { field_text += text; }

  // What the app does: reads the next event kept.
  void ReadNext() {
    const GridEvent event = queue.front();
    queue.pop_front();
    Handle(event);
  }

  // Reads every event kept, then the post it asked for.
  void Read() {
    while (!queue.empty()) {
      ReadNext();
    }
    if (post_asked_) {
      post_asked_ = false;
      session_.OnPost();
    }
  }

  // What the document layer asks before a save or a quit.
  void Settle() { session_.Settle(); }

  GridEditor &Editor() { return editor_; }
  [[nodiscard]] std::string Input(const char *cell) const {
    return std::string(session_.sheet().Input(At(cell)));
  }

  std::deque<GridEvent> queue;
  std::size_t room = 4096;
  std::string field_text;
  int settled = 0;

 private:
  void Take(const GridEffects &effects) {
    for (const GridEvent &event : effects.events) {
      queue.push_back(event);
    }
  }

  void Handle(const GridEvent &event) {
    seen_ = event.serial;
    const Address cell = AddressOf(event.cell);
    switch (event.kind) {
      case GridEventKind::kSelected:
        session_.OnSelected(cell);
        break;
      case GridEventKind::kStartEdit:
        session_.OnStartEdit(cell, event.in_linked_field);
        break;
      case GridEventKind::kPending:
        session_.OnPending(cell, event.text);
        break;
      case GridEventKind::kDropped:
        session_.OnDropped(cell);
        break;
      case GridEventKind::kOpened:
        session_.OnOpened(cell, event.in_linked_field);
        break;
      case GridEventKind::kCommitted:
        field_text.clear();
        session_.OnCommit(cell, event.after_input, event.text);
        break;
      case GridEventKind::kCancelled:
        field_text.clear();
        session_.OnCancel(cell);
        break;
      case GridEventKind::kCleared:
        session_.OnClear(cell);
        break;
    }
  }

  // SessionOps: the session's calls on the grid, as the window makes them.
  bool SetCell(Address cell) override {
    const CellPos pos = PosOf(cell);
    editor_.CellsSet({&pos, 1});
    return true;
  }
  void Select(Address cell) override {
    Take(editor_.Select(PosOf(cell), seen_));
  }
  void OpenEdit(bool in_linked_field, std::string_view text) override {
    const auto opened = editor_.OpenEdit(
        editor_.Selected(),
        in_linked_field ? GridField::kLinkedField : GridField::kCellEditor,
        text, seen_);
    if (opened) {
      field_text = opened->text;
      Take(opened->effects);
    }
  }
  void EndEdit() override { Take(editor_.EndEdit(field_text)); }
  void ShowAddress(Address /*cell*/) override {}
  void ShowBar(std::string_view /*text*/) override {}
  void Settled(bool /*ok*/) override { ++settled; }
  void RequestPost() override { post_asked_ = true; }

  GridEditor editor_;
  FakeSteps steps_;
  SheetSession session_;
  std::uint32_t seen_ = 0;
  bool post_asked_ = false;
};

// Covers: spreadsheet R19: `5`, Enter typed on `A1` commits 5 to `A1` with
// `A2` selected, within one frame and with the app stopped between them.
void TestTypedTextAndEnterCommitWhetherTheAppReadsBetweenOrNot() {
  Loop busy;
  busy.Type("5");
  busy.Press(GridKey::kEnter);
  busy.Read();
  Expect(busy.Input("A1") == "5");
  Expect(busy.Editor().Selected() == CellPos{.row = 1, .column = 0});

  Loop reading;
  reading.Type("5");
  reading.Read();
  reading.PressInField(GridKey::kEnter);
  reading.Read();
  Expect(reading.Input("A1") == "5");
  Expect(reading.Editor().Selected() == CellPos{.row = 1, .column = 0});
}

// Covers: spreadsheet R19: `5`, BackSpace, `6` typed while stopped open an
// edit holding `6`.
void TestBackSpaceWhileStoppedLeavesTheEditHoldingTheRest() {
  Loop loop;
  loop.Type("5");
  loop.Press(GridKey::kBackSpace);
  loop.Type("6");
  loop.Read();
  Expect(loop.Editor().OpenField() == GridField::kCellEditor);
  Expect(loop.field_text == "6");
}

// Covers: spreadsheet R19: F2 on `A1` holding `=1+2`, then `4`, Enter while
// stopped commits the input then `4`, drawn until the app sets the cell.
void TestAnEditStartedByF2CommitsTheInputThenTheText() {
  Loop loop;
  loop.Type("=1+2");
  loop.Press(GridKey::kEnter);
  loop.Read();
  Expect(loop.Input("A1") == "=1+2");
  loop.PressCell(At("A1"));
  loop.Press(GridKey::kUp);
  loop.Read();
  Expect(loop.Editor().Selected() == CellPos{.row = 0, .column = 0});

  loop.Press(GridKey::kF2);
  loop.Type("4");
  loop.Press(GridKey::kEnter);
  Expect(loop.Editor().CommitText(CellPos{.row = 0, .column = 0}).has_value());
  Expect(loop.Editor().CommitText(CellPos{.row = 0, .column = 0})->after_input);
  Expect(loop.Editor().CommitText(CellPos{.row = 0, .column = 0})->text == "4");
  loop.Read();

  Expect(loop.Input("A1") == "=1+24");
  Expect(loop.Editor().Commits() == 0);
}

// Covers: spreadsheet R19: `5`, Enter typed on `A1000` commits 5 to `A1000`,
// which stays selected.
void TestACommitAtTheLastRowKeepsItsSelection() {
  Loop loop;
  loop.PressCell(At("A1000"));
  loop.Read();
  loop.Type("5");
  loop.Press(GridKey::kEnter);
  loop.Read();
  Expect(loop.Input("A1000") == "5");
  Expect(loop.Editor().Selected() == CellPos{.row = 999, .column = 0});
}

// Covers: spreadsheet R19, R24: 1,100 `a`s typed while stopped open an edit
// holding 1,024.
void TestTextTypedWhileStoppedIsHeldUpToTheLimit() {
  Loop loop;
  for (int count = 0; count < 1100; ++count) {
    loop.Type("a");
  }
  loop.Read();
  Expect(loop.field_text == std::string(1024, 'a'));
}

// Covers: spreadsheet R19, R24: with no room for another event, a press on
// another cell changes nothing, and after the app reads, one selects it.
void TestAPressTakesNoEffectWithNoRoomUntilTheAppReads() {
  Loop loop;
  loop.room = 0;
  loop.PressCell(At("C3"));
  Expect(loop.queue.empty());
  Expect(loop.Editor().Selected() == CellPos{.row = 0, .column = 0});
  loop.room = 4096;
  loop.PressCell(At("C3"));
  loop.Read();
  Expect(loop.Editor().Selected() == CellPos{.row = 2, .column = 2});
}

// Covers: spreadsheet R20: typing in the open edit's field and Enter commits
// the field's text and moves down, with the app reading in between.
void TestAnOpenEditCommitsTheFieldsTextWithTheMove() {
  Loop loop;
  loop.Type("x");
  loop.Read();
  Expect(loop.Editor().OpenField() == GridField::kCellEditor);
  loop.TypeInField("y");
  loop.PressInField(GridKey::kEnter);
  loop.Read();
  Expect(loop.Input("A1") == "xy");
  Expect(loop.Editor().Selected() == CellPos{.row = 1, .column = 0});
  Expect(!loop.Editor().OpenField().has_value());
}

// Reads the next event with the memory failing from its first allocation, then
// the rest, and the post, with it restored.
void ReadTheNextEventWithNoMemory(Loop &loop, FailingMemory &memory) {
  memory.FailFrom(1);
  loop.ReadNext();
  memory.FailFrom(-1);
  loop.Read();
}

// Covers: spreadsheet R49: a commit the sheet can't hold sets its cell again;
// text typed on the next cell before the post is not lost, and the post
// reopens nothing.
void TestACommitThatCannotBeHeldThenTypingOnTheNextCellBeforeThePost() {
  FailingMemory memory;
  Loop loop(memory);
  loop.Type("x");
  loop.Press(GridKey::kEnter);
  loop.Type("y");
  loop.ReadNext();
  ReadTheNextEventWithNoMemory(loop, memory);

  Expect(loop.Input("A1").empty());
  Expect(loop.Editor().Selected() == CellPos{.row = 1, .column = 0});
  Expect(loop.Editor().OpenField() == GridField::kCellEditor);
  Expect(loop.field_text == "y");
}

// Covers: spreadsheet R49: a commit the sheet can't hold, with nothing typed
// after it, opens its edit again on its cell holding the text.
void TestACommitThatCannotBeHeldOpensItsEditAgain() {
  FailingMemory memory;
  Loop loop(memory);
  loop.Type("x");
  loop.Press(GridKey::kEnter);
  loop.ReadNext();
  ReadTheNextEventWithNoMemory(loop, memory);

  Expect(loop.Input("A1").empty());
  Expect(loop.Editor().Selected() == CellPos{.row = 0, .column = 0});
  Expect(loop.Editor().OpenField() == GridField::kCellEditor);
  Expect(loop.field_text == "x");
}

// Covers: spreadsheet R19, R27, R49, Smoke test (`sheet hung`, `sheet save`,
// `sheet quit`): `5`, Enter, then `4`, Enter typed while the app is stopped,
// read when it goes on, leave nothing open or asked, so a settle for the save
// and one for the quit are each answered at once.
void TestASettleAfterTypingWhileStoppedIsAnswered() {
  Loop loop;
  loop.Type("5");
  loop.Read();
  loop.PressInField(GridKey::kEnter);
  loop.Read();
  loop.Type("4");
  loop.Press(GridKey::kEnter);
  loop.Read();
  Expect(loop.Input("A2") == "4");
  loop.Settle();
  Expect(loop.settled == 1);
  loop.Settle();
  Expect(loop.settled == 2);
}
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes,bugprone-unchecked-optional-access)

int main() {
  TestTypedTextAndEnterCommitWhetherTheAppReadsBetweenOrNot();
  TestBackSpaceWhileStoppedLeavesTheEditHoldingTheRest();
  TestAnEditStartedByF2CommitsTheInputThenTheText();
  TestACommitAtTheLastRowKeepsItsSelection();
  TestTextTypedWhileStoppedIsHeldUpToTheLimit();
  TestAPressTakesNoEffectWithNoRoomUntilTheAppReads();
  TestAnOpenEditCommitsTheFieldsTextWithTheMove();
  TestACommitThatCannotBeHeldThenTypingOnTheNextCellBeforeThePost();
  TestACommitThatCannotBeHeldOpensItsEditAgain();
  TestASettleAfterTypingWhileStoppedIsAnswered();
  return check_status();
}
