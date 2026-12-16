# 25. Undo is a toolkit stack; text history stays in the worker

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

## Considered options

- **Each app its own history** (Spreadsheet's `SheetUndo`, Files'
  `Operations`): copies, and text apart from them.
- **Text history in the app:** every keystroke's undo waits for the app,
  and a hung app's field can't undo its own typing.
- **QUndoStack's command objects:** each change a class; closures are
  shorter, and AppKit's text system already works this way.

## Consequences

- `DocumentController`'s Edit menu and edited state follow the document's
  stack; Spreadsheet's `SheetUndo` and edited comparison go.
- A field's history overflowing the worker's kept messages is cleared,
  and its Typing steps drop from the stack.
- Undoing typing past a save marks the document edited, as on macOS.
- Text Editor's edited state follows the clean mark too, so ADR 0011's
  consequence that it compares two texts with `==` to know a document is
  edited no longer holds.
