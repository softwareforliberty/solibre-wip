# 22. Documents are a toolkit layer modeled on AppKit's

Status: superseded by 0034 (earlier amended by 0025, the toolkit has an undo stack, and 0033, a read is refused as unreadable, the app wording the alert)

Every document app needs the same flow: the open documents, untitled
names, a title that shows edits, the `File` menu, Save and Save As,
asking to save changes on close and quit, alerts, and saving a file
without losing it on failure. AppKit ships it whole as `NSDocument` and
`NSDocumentController`; Qt and SerenityOS ship its parts (a window's
modified flag, the save-changes prompt). The toolkit holds it as a
document layer: the app subclasses `Document` for its content (reading
bytes, writing chunks, ending an open edit) and `DocumentController`
does the rest, over a pure state in the toolkit's `core/` and safe file
reading and saving in its `sys/`, showing its alerts as the toolkit's
dialogs.

The toolkit can't depend on Files' folder list, so the Save and Open
windows come through `FileChoosers`, a port the app fills: today with
windows built over Files' `browse/` compiled into the app, later with
`org.solibre.file-chooser`'s.

The `Edit` menu's Undo and Redo act on the focused document through
`Document`'s undo calls, as AppKit routes `undo:` to a document's
`undoManager`; the toolkit has no undo stack yet. `NSUndoManager` is
Foundation's, not AppKit's, and the one user, Spreadsheet, needs steps
that allocate through its sheet's memory port and stage each change
(ADR 0020), with edited not a stack's clean mark but whether the inputs
differ from the file's. A general stack waits for a second app.

## Considered options

- **A private library `org.solibre.documents`** shared by Text Editor and
  Spreadsheet: against ADR 0021, and a second public API beside the
  toolkit's.
- **Each app its own flow**, as Text Editor has: the next document app
  copies it again.
- **A toolkit `UndoStack`**, as Qt and SerenityOS have, under
  Spreadsheet's steps: it would allocate outside the sheet's memory port
  and couldn't give the sheet's edited state.

## Consequences

- The toolkit gains public `Document`, `DocumentController`,
  `DocumentFiles` and `FileChoosers`, and a `sys/` edge that opens and
  writes the files apps name.
- Until Text Editor moves onto the layer, it and the toolkit each hold a
  document flow.
- Content decoding, such as line endings or CSV, stays in the app's
  `Document`, which may refuse bytes as not text using the layer's
  `IsText` (valid UTF-8, no NUL) and the layer shows Not text.
