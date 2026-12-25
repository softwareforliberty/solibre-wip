# 34. Documents are the app framework's; undo is a library under the toolkit

Status: amended by 0038

Supersedes 0022 and 0025.

The toolkit is the widget layer (`docs/architecture/gui.md`), and files
and documents are not its concern; Files needs undo without documents. So
the undo stack is the public library `org.solibre.undo`, below the
toolkit as Foundation's `NSUndoManager` is below AppKit, and the document
layer (`Document`, `DocumentController`, `DocumentFiles` and the Save and
Open port `FileChoosers`) is the public app framework
`org.solibre.app-framework`, above the toolkit, the undo library and the
file libraries. The undo library knows no event loop or window: its owner
ends each turn, which the toolkit does for every stack it made or was
given, and its `StandIns` give the toolkit keyed steps of their own and
word of where a run of typing breaks, which the toolkit's Typing steps
use. Its error type is its own, `kOutOfRange` and `kNoMemory`, not the
toolkit's, whose other values are the scene's rules.

What still holds of 0022, now of the app framework: the layer is modeled
on `NSDocument` and `NSDocumentController`, the app subclassing `Document`
for its content and the controller doing the rest over a pure state and a
safe file edge, showing its alerts as toolkit dialogs; the Save and Open
windows come through a port the app fills, which the framework's
`MakeFileChoosers` fills with the file-chooser library's windows (ADR
0035); content decoding stays in the app's `Document`, and 0033's
format-neutral refusal holds.

What still holds of 0025, now of the undo library and the toolkit's
hooks: `NSUndoManager`'s model (closures that reverse a change, with a
name; what they register while undoing becomes the redo; a turn's
registrations one step; merge ids; a clean mark giving a document's
edited state; a step that changes nothing dropped; all memory through a
memory port, reserved before a step joins). Text history stays in the
worker, its steps standing in the stack as Typing steps, in the worker's
one ordered stream; a joined field's Super+Z goes to the active stack; a
save, and an app's own step, break the fields' typing runs; a Typing step
is a step of its own, and one the stack can't hold loses the clean mark.
0025's consequences hold.

## Considered options

- **The window, app and menu hooks in the app framework:** a toolkit-only
  app's fields would lose undo, and Files would link the framework.
- **One library for documents and undo:** Files would link documents.
- **The stack holding the toolkit's `Application`, as before:** the undo
  library would depend on the toolkit above it.
- **The toolkit's `Error` for the stack:** the undo library would name a
  toolkit header, or carry the scene's limits below the toolkit.

## Consequences

- The toolkit links the undo library; `Window::UndoStack`,
  `Application::UndoStack` give an `undo::UndoStack`, and the ready-made
  items are `toolkit::AddUndoItems`.
- The toolkit gains `Window::OnClosed`, which the document layer used to
  reach through the toolkit's internals.
- Files' one-step stack is `Application::UndoStack()`.
- `Document::Undo` and `Redo` give `undo::Error`.
