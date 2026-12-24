# 25. Undo is a toolkit stack; text history stays in the worker

Status: superseded by 0034

Amends 0022, whose toolkit had no undo stack.

Every app wrote its own undo, and text undid itself in the scene worker
apart from the app's changes, so Edit > Undo and Super+Z could disagree.
The toolkit gains `UndoStack`, NSUndoManager's model: an app registers a
closure that reverses a change, with a name; undoing runs it, and what it
registers meanwhile becomes the redo. Steps of one event-loop turn group
into one, steps may merge by id, a clean mark gives a document's edited
state, and a step that changes nothing is dropped. A stack takes all its
memory through a memory port: registering holds the closure and reserves
the step's room first, so a step joins without failing (ADR 0020's rule).

Text history stays in the worker, for speed and so a hung app's fields
keep typing. A field or text area that joins a stack numbers each worker
step with a serial and reports it added, merged, undone, redone, stale or
cleared, in order with its other messages; the toolkit stands a Typing
step in the stack for each, whose undo asks the worker to undo that
serial, which it does only when that serial is its top step. A joined
field's Super+Z goes to the app's stack, kept for a busy app as a menu
pick is, so one undo order holds. A save sends the stack's fields a break
so typing after it starts a new step.

Merging stays the worker's, and the worker's one ordered stream decides
the order: every message to an app passes one door, which ends its joined
fields' typing runs before any kind but a named few (such as the field's
own reports, hover, focus, resize and a modifier key alone; toolkit-parts
R51 gives the full list), so text typed after a
click is a new step after it; an app's own step, registered outside Undo
and Redo, sends the fields a break naming the serial last heard, for
steps no input caused. A joined field's Super+Z (`undo-asked`) is one of
the few, so text typed just after it joins the step being undone rather
than making that Undo answer stale. Each Typing
step is a step of its own, never grouped with an app's step, and goes to
the stack of its field's window. A Typing step the stack can't hold is
left out, since the worker has already made the edit: its older steps
answer stale and go, and the stack loses its clean mark, as it does when
any step between its place and the mark is dropped unrun.

## Considered options

- **Each app its own history** (Spreadsheet's `SheetUndo`, Files'
  `Operations`): copies, and text apart from them.
- **Text history in the app:** every keystroke's undo waits for the app,
  and a hung app's field can't undo its own typing.
- **QUndoStack's command objects:** each change a class; closures are
  shorter, and AppKit's text system already works this way.
- **The stack doing all merging,** the worker reporting every edit as its
  own step: the worker's bounded history would be spent a keystroke at a
  time.

## Consequences

- `DocumentController`'s Edit menu and edited state follow the document's
  stack; Spreadsheet's `SheetUndo` and edited comparison go.
- A field's history overflowing the worker's kept messages is cleared,
  and its Typing steps drop from the stack.
- Undoing typing past a save marks the document edited, as on macOS.
- For a step no input caused, such as a timer's, text the worker takes
  before the app's break arrives can still join the run under that step;
  the toolkit takes a `merged` for a step wherever it lies.
- A reversal takes no memory but the room the stack holds for its one
  registration, so Undo and Redo can't fail part way: an app whose change
  needs memory holds it from registration, as Spreadsheet's steps hold
  the cells their change displaced and swap them back (ADR 0020's
  staging, kept).
- Text Editor's edited state follows the clean mark too, so ADR 0011's
  consequence that it compares two texts with `==` to know a document is
  edited no longer holds.
