# Spec: text-editor

## Summary

The desktop gains Text Editor, a plain-text editor app, and the means it
needs: a multi-line **text area** that the scene worker edits, as it edits
single-line fields, so typing, selecting, scrolling and undoing go on while
the app hangs; the toolkit's `TextArea`; and opening a document from Files,
which asks the core to open it in the app whose manifest says it opens
text. Text Editor has one window per document and a `File` menu to make,
open, save and close documents. A document may be as large as memory
allows. Fields and text areas edit with Mac-style keys, Super and Alt,
leaving Ctrl to apps. gui.md changes first (R1). The users are the user,
through `make run`; app authors, through the toolkit; and the developer,
through `make smoke-test`. Task 8, `terminal`, comes next.

Now: file-tracking R39, R44 to R46: the toolkit's text input edits the field's and area's text and keeps their undo steps; the worker draws the caret and selection and scrolls, and a hung app's keys wait for it in order.

Now: system-settings R1, R27: `system-settings` is task 8 and `terminal`,
the next, is task 9.

Now: files-app R1: `terminal` is task 10.
Now: spreadsheet R1: `spreadsheet` is task 10 and `terminal`, the next, is
task 11.

## Scope

**In scope:**

- `docs/architecture/gui.md`, changed first (R1).
- `src/services/org.solibre.display/`: the `app` and `worker` interfaces' version 4;
  the worker's text area and its fields' keys; the core's routing of
  `open-document`; the theme.
- `src/libraries/org.solibre.toolkit/`: `TextArea`, opening documents and
  `Window::Raise`.
- A new bundle `src/applications/org.solibre.text-editor/`; Files opening a document.
- Component docs, `docs/README.md`, the Makefile, `scripts/check`,
  `scripts/audit`, the smoke test, tests, references, fuzz seeds, the
  README, and the edits to earlier specs R38 names.

**Out of scope** (each goes on gui.md's Deferred list, R1):

- The text clipboard (cut, copy, paste) and an Edit menu, which come in
  their own task; drag and drop.
- Find and replace, line numbers, printing, autosave and
  versions, reloading a file changed on disk, encodings other than UTF-8,
  rich text, and syntax colouring.
- Input methods (M2); horizontal scrolling and unwrapped lines.
- Limiting `raise-window` to an app the user has just acted on, such as
  by an activation token.
- In Files: opening a document in an app other than the one the core picks,
  and opening a link or a folder's contents in an app.
- Anything of task 8: Terminal, pseudo-terminals, escape codes, a
  monospace grid and the shell's identity.
  Now: system-settings R1, R27: Terminal is task 9.
  Now: files-app R1: Terminal is task 10.
  Now: spreadsheet R1: Terminal is task 11.

## Definitions

- **gui.md, the earlier specs and their terms** (core, worker, app
  connection, window, protocol error, scale, unit, screen match, offline
  match, boot 1 and 2, toolkit, found app, focused app, activating,
  `core/apps`, Files, Files window, display name of a folder): as desktop
  defines them; "desktop R55" is its R55.
- **App, manifest, app menu, further menus, item, shortcut, quit, force
  quit, reopen, home folder, text area, document:** as `GLOSSARY.md`
  defines them, Text area and Document being added to it with this spec.
- **Text Editor:** the app `org.solibre.text-editor`. **Document window:**
  its window of one document. An **untitled** document has no file yet.
- **Text:** valid UTF-8 holding no NUL byte.
- **Can't hold:** a program can't hold a text, or a change to one, when
  the memory it needs for it can't be allocated or mapped.
- **Edited:** a document whose text differs from its file's as last read
  or saved; an untitled one, while its text isn't empty.
  Now: toolkit-parts R56: a document is edited while its undo stack is not at the clean mark, so typing the saved text again leaves it edited, and undoing back to the last save clears it.
- **Display name of a file:** its last path segment, shown as Files shows
  names (desktop's Files window: U+FFFD for each byte that isn't valid
  UTF-8, then cut past 128 bytes to end in `…`).
- **Visual line:** one line of a text area's wrapped layout. **Paragraph:**
  the text between two line breaks (U+000A), or the text's start or end.
- **Anchor:** in a paragraph over 16 KiB, for each positive multiple of
  8 KiB of bytes from the paragraph's start, the first line break
  opportunity at or after it and before the paragraph's end, found by
  UAX #14 run on the paragraph's text as if it began at the first
  character start at or after 64 bytes before that multiple; a multiple
  finding none gives none, and two multiples finding one opportunity give
  one anchor. Anchors depend only on the paragraph's text.
- **Taken:** a key the worker handles and doesn't send the app as `key`,
  its repeats and release included (toolkit-demo R26).

## Requirements

### Documents first

- **R1:** The task's first commit after its spec and design changes only
  gui.md and the tests that quote the lines it changes: Server-side
  behaviours' text editing line covers text fields and multi-line text
  areas, an area's edits reaching the app as changes and its undo running in
  the worker; text is edited with Super and Alt as on a Mac, Ctrl being left
  to apps (R42); Desktop says an app may open documents, Files asking the
  core to open one in the found app whose manifest says it opens text;
  Deferred drops Files' "opening files" and lists every Out of scope item
  above but task 8's.
  Now: system-settings R1, R27: Terminal is task 9, and the first commit of
  system-settings changes gui.md's rows.
  Now: files-app R1: Terminal is task 10.
  Now: spreadsheet R1: Terminal is task 11, and the first commit of
  spreadsheet changes gui.md's rows.

### Text areas

- **R2:** A `text-area` node ([Scene nodes](#scene-nodes)) holds a text as
  large as memory allows, with no fixed limit (neither TextEdit nor Notepad
  documents a current limit, and in practice both are bound by memory;
  source: research/editor-size-limits.md), always clipped. It lays its
  text out as a `text` node of `wrap` `words` (toolkit-demo R16 to R19) at
  its width less its padding, but that a visual line also starts at each
  anchor: each span of a paragraph from one anchor to the next (from the
  paragraph's start for the first, to its end for the last) wraps as a
  `text` node holding just that span's text, the line before an anchor
  ending short. It has no
  horizontal scrolling, and scrolls
  vertically as a `scroll` node does (toolkit-demo R38 to R41, R72 to R75),
  its content's height being its visual lines' and its padding's.
- **R45:** No frame, key, press or scroll of a text area lays out, shapes
  or copies any of its text outside the paragraphs it shows and edits
  (see Q3); finding a place in the text may cost time growing with the
  text's size only as its logarithm, never linearly. A test sees it by
  counting the bytes laid out and shaped for the same keys, presses,
  scrolls and frames over the same shown paragraphs in a 1 MiB and a
  128 MiB text: the counts are equal. The content height of paragraphs not
  yet laid out may be estimated, and as an estimate is replaced, the scroll
  bar's thumb may move and resize, but the shown text moves only when the
  area scrolls. This holds at any size memory allows, not only Q3's. A
  paragraph with no anchors is laid out whole; an edit may move the
  anchors after it in its paragraph, rewrapping that paragraph's lines
  past the edit, as any wrapping does.
- **R3:** A U+0009 is drawn as a gap to the next tab stop, every 4 times the
  advance of a space in the area's font from the start of its visual line.
  Each C0 control other than U+0009 and U+000A, and U+007F, is one
  grapheme, drawn as U+FFFD.
- **R4:** A text area is a control (toolkit-demo's Definitions), so it has
  the focus ring (toolkit-demo R24) and state colours (toolkit-demo R20).
  A focused text area shows its caret and selection as a field does
  (toolkit-demo R28, R29); a press on it focuses it (toolkit-demo R22), and
  it is focusable while `enabled`, and counts with fields as a window's first
  focus (toolkit-demo R23), so the document window's area has it when the
  window is shown. A disabled one takes no focus and no
  edit, and still scrolls. The pointer over an enabled text area, but for
  its scroll bar, is the I-beam, as toolkit-demo R50 says of a field; over
  its scroll bar, or over a disabled one, the arrow.

  Now: toolkit-showcase R45, Reference cases: the focus ring is the orange
  `focus` token, so the `text-area` and `text-area-2` references are retaken.

  Now: toolkit-polish R55, R56: a text area has a focus ring setting, on by
  default, and Text Editor's document text area has it off: its caret shows
  focus, and it takes focus by Tab and click as before.
- **R5:** A focused text area takes printable text, inserting it at the
  caret as toolkit-demo R30 does but with no length limit; Enter, inserting
  U+000A; Tab, inserting U+0009; and the keys of [Text keys](#text-keys)
  and [Area keys](#area-keys). Shift+Tab moves the focus back
  (toolkit-demo R23). An edit the worker can't hold changes nothing.
  Now: file-tracking R39: the toolkit inserts the text into its copy of the area, and the worker sends the key on and draws the result.
- **R6:** A left press puts the caret at the grapheme boundary nearest the
  pointer; moving with the button held selects from there, and while the
  pointer is held above or below the area, it scrolls one visual line
  towards the pointer every 50 ms, extending the selection. The area counts
  its own left presses as toolkit-demo R32 does a field's: a press within
  500 ms (by desktop R73's event times) and 4 units of the last press on it
  has that press's count plus 1, any other count 1. A press of count 2
  selects the segment under it, and of count 3 or more the paragraph under
  it, its line break included. Shift with a
  press extends the selection to the boundary nearest the pointer.
- **R7:** After each edit and caret move, the area scrolls the least it
  must to show the caret's whole visual line inside its box less padding.
- **R8:** Super+Z undoes the last undo step and Super+Shift+Z redoes the
  last undone, each restoring the text, caret and selection, and each an
  edit (R9). An undo step is one edit, but that printable insertions typed
  one after another at the caret, with no other key, press or pause of 1
  second between, make one step. A new edit drops every redo. An area
  keeps at most 100 steps, dropping the oldest. With nothing to undo or
  redo, the key does nothing.
  Now: toolkit-parts R60: Super+Z and Super+Shift+Z are the Edit menu's Undo and Redo, which act on the text area through the document's undo stack (toolkit-parts R56).
  Now: file-tracking R40: the undo steps are the toolkit's, kept in the app
  (typing runs of one second or less are one step by the keys' event times);
  a field or area kept out of every stack keeps up to 100 steps of its own.
- **R9:** Each edit is shown in the next frame without the app, as
  toolkit-demo R34 says of fields, and gets the area's next serial. The
  worker then tells the app of it, in order, by `area-edited`. While the
  connection can't take them, it keeps them up to [Limits](#limits)'
  pending edits, then replaces the edits it keeps for that area since the
  last other message it keeps for that app connection (`area-set` and
  `area-refused` included; a message it keeps only the newest of counts
  where its newest copy was kept) by one
  `area-edited` covering the range they changed, so no edit moves past
  another kept message: its `serial` is the
  newest covered edit's, and its `start` and `end` are in the text as it
  stood before the edits it covers, after every earlier `area-edited` and
  `area-set`. So once the app has read
  every message for an area, its copy of the text is the worker's,
  whatever the app's pauses, and no message's size grows with the text
  outside the range an edit changed.
  Now: file-tracking R39, R45: the toolkit applies each edit to its own copy
  and sends the worker the change; the worker draws it, and a hung app's area
  still scrolls and blinks.
- **R10:** A `set-area-text` is decided as its transaction commits: one
  whose `seen` is then the area's latest serial (or 0 before its first
  edit) sets its text, putting the caret at the start,
  clearing the selection and the undo steps, and scrolling to the top, and
  the worker sends `area-set`; a set takes no serial. With an older `seen`,
  an edit made between its arrival and its commit included, it changes
  nothing, and the worker sends `area-refused` `stale`. A `seen` newer than
  the latest serial as it arrives, or a text that isn't text, is a protocol
  error. A text the
  worker can't hold changes nothing, and the worker sends `area-refused`
  `memory`.
  Now: file-tracking R33, R39: the toolkit applies a set to its own copy and holds the app's set text until the area is told; `stale` is no longer given, and a refusal for want of memory is `kNoMemory` (its value unchanged; `kStale` stays declared, never given).
- **R11:** While the app is not responding, stopped or gone, every
  behaviour of R2 to R10 and R45 goes on, as toolkit-demo R49 says.
  Now: file-tracking R39, R46: the keys wait for the app in order, as on macOS, while the worker keeps drawing, scrolling and blinking.
  Now: toolkit-parts R60: a `TextDocument` under the toolkit's `DocumentController` reads, writes and shows the text; the app's refusals are `Refusal` values.
  Now: app-framework R8: `Document`, `DocumentController` and `Refusal` are the app framework's, not the toolkit's.

### Text keys

- **R42:** Fields and text areas take the keys of [Text keys](#text-keys)
  in place of toolkit-demo's Field keys, as on a Mac: Super to undo, select
  all and move to an end, Alt for words. A Ctrl combination is no longer
  taken on a focused field or area, and goes to the app as `key`. This
  changes toolkit-demo R26, R31 and Field keys.
- **R43:** The core's keys come first: a Super press desktop R29 takes
  (Super+Q, Super+W, Super+, and an enabled shortcut of the focused app's
  items) acts as R29 says and never reaches a field or text area; every
  other key of Text keys on a focused field or area is taken by the
  worker. So an app with an item whose shortcut is Super+A, Super+Z or
  Super+Shift+Z gives that key to the item in its windows, as a Mac menu's
  key equivalent does. This changes desktop R29's last sentence to say
  Ctrl stays the apps', and Super's text keys the fields' and areas'.
  Now: file-tracking R42: the core holds the shortcuts of the focused app's enabled items, and the toolkit takes the text keys.
- **R44:** A focused field undoes and redoes as R8 says of an area, its
  undo steps cleared whenever the app sets its text, each undo and redo
  sending `edited`.
  Now: toolkit-parts R60: a focused field joins its window's undo stack as toolkit-parts R51 says.

### Toolkit

  Now: file-tracking R40, R44: the field's steps are the toolkit's, and its
  Super+Z works in a field kept out of the window's stack.
- **R12:** The toolkit gains `TextArea`, the opening calls and
  `Window::Raise` of [Toolkit API](#toolkit-api). `TextArea::Text()` is the
  toolkit's copy, which follows each `area-edited` before `OnEdited` is
  called, once for that message, with its `start`, `end` (in the text
  before it) and inserted bytes. `SetText` sends as `seen` the serial of the last `area-edited`
  applied, or 0, and leaves `Text()` as it is until the worker answers: on
  `area-set`, `Text()` becomes the set text, calling no `OnEdited`; on
  `area-refused`, it stays, and `OnRefused` is called with the reason,
  `kStale` or `kNoMemory`. When the toolkit can't hold an `area-edited`'s change, `Run` ends
  with `LastFailure()` `out of memory`. On a new session (toolkit-demo
  R54), the toolkit sends each area's text again in the replay's
  transactions.
  Now: toolkit-parts R60: the toolkit's document layer is the one that opens, saves and closes documents, as R19 to R28 say.
  Now: app-framework R8: that layer is the app framework's.

### Opening documents

- **R13:** A manifest may have `opens="text"`, the one value allowed; the
  gate checks it as desktop R5 checks manifests.
  Now: spreadsheet R31: `opens` is a list of one or more of `text` and `csv`.
- **R14:** An app's `open-document` asks the core to open a path. A path
  that isn't absolute, or is over 4,095 bytes, is a protocol error, and so
  is an `open-document` from the desktop. The core gives it to the first
  found app in dock order whose manifest has `opens="text"`:
  - running, the app is sent `open` with the path;
  - not running, the core activates it (desktop R17), and sends it `open`
    once its first `environment` is sent;
  - with its start pending, the `open` waits for that start.

  An app's first `environment` has `opening` true when an `open` waits for
  its start as it is sent, a start begun from its tile included.

  With no such app, the core prints `display-core: no app opens <path>`; a
  start that fails prints desktop R13's line.
  Now: spreadsheet R31: the app is the first whose manifest opens the path's
  format, `csv` for a last segment ending in `.csv` in any case, else `text`.
- **R15:** A busy or hung app keeps up to 8 `open`s in order, a later one
  being dropped, as desktop R28 keeps `picked`.
- **R16:** An app's `raise-window` raises its own normal window above every
  other normal window and focuses it, as desktop R15 says; another window is
  a protocol error. (This widens desktop's `raise-window` from the desktop
  to every app.)

### Files

- **R17:** In Files, a second click on a selected document row, a click of
  count 2 on one, or Enter with one selected, as desktop R55 opens a
  folder, sends `open-document` with its path, replacing desktop R55's
  "Opening a document does nothing". A path that isn't valid UTF-8, and a
  link or other row, sends nothing.
  Now: files-app R45: a click of count 2 on a document row, or Open with
  one selected, sends `open-document`; Enter and a second click no longer
  do, they start a rename.

### Text Editor

- **R18:** Text Editor is the program `text-editor` in the built-in app
  bundle `/system/current/applications/text-editor.app/`, built from
  `src/applications/org.solibre.text-editor/` in the namespace `solibre::texteditor`,
  linking the toolkit, using only its public API and the headers of
  Files' folder list library (`browse/`, which this task splits out of
  Files so the Save and Open windows show Files' list; its entry headers
  are the design's), and meeting gui-toolchain
  R40. Its manifest is
  `app id="org.solibre.text-editor" name="Text Editor" entry="text-editor" icon="text-editor" opens="text"`.
  It doesn't handle Settings.
  Now: file-libraries R9: the run file includes the file-chooser library's
  entry headers and links both libraries; there is no `browse/`.
  Now: app-framework R16: it links the toolkit, the undo library and
  the app framework, names the app framework's entry headers and none of
  the file libraries', and its `main.cc` makes its windows with
  `MakeFileChoosers`.
- **R19:** Started with `opening` false, Text Editor opens one untitled
  document window; started with it true, only the windows of the documents
  it is asked to open. On `reopen` it opens an untitled one.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
- **R20:** A document window is as [Document window](#document-window)
  says, titled the display name of its file, or `Untitled`, then
  `Untitled 2` and upwards, the lowest number no open untitled window has;
  while edited, its title ends ` — Edited`.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
  Now: file-tracking R9, R11, R14: the title follows a moved file, and a document whose file was deleted or changed elsewhere is edited, the change shown with the Changed alert.
- **R21:** Its `File` menu is as [File menu](#file-menu) says. Close
  Window, Save and Save As act on the document window that last had
  keyboard focus, and are disabled while Text Editor has none.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
  Now: file-tracking R19: the `File` menu has Open Recent after `Open…`.
- **R22:** On `open`, and from Open… (R26), Text Editor opens the path:
  - one a document window already holds (same device and inode) has that
    window raised (R16);
  - one that is a regular file of text, of any size, opened following no
    symlink in its last segment and never waiting on a FIFO, gets a new
    document window holding it, its line breaks as R23 reads them, the
    window first shown in the same transaction as its `set-area-text`
    (R10), so, when the set takes, its first frame already holds the
    whole text;
  - one Text Editor can't hold, or whose `set-area-text` gets
    `area-refused` (R10), shows the No memory alert, its window, if made,
    closed at once; nothing is ever shown cut short;
  - one that isn't a regular file, a symlink in its last segment, a
    directory, a FIFO and a device included, shows Not a file;
  - one that isn't text shows Not text;
  - one whose open or read fails otherwise shows Open failed with that
    failure's `strerror`.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
  Now: adoption R21: `TextDocument::Read` refuses bytes that aren't text with the toolkit's `IsText`, and the core's `Decode` no longer checks UTF-8.
  Now: app-framework R8: `IsText` is the app framework's.

  When the display refuses a window, nothing opens and Text Editor carries
  on, as desktop R53 says of Files.
- **R23:** A file's CR LF pairs and lone CRs read as U+000A. A document
  keeps its file's **ending**: CR LF when its first line break is CR LF, CR
  when it is a lone CR, else LF; Save writes that ending at every U+000A.
  An untitled document's ending is LF.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
- **R24:** Save writes the document's text as it stood at the pick, every
  edit before the pick included, to its file, replacing it whole so a
  failure leaves the file as it was, keeping its permission bits (never
  its set-user-ID, set-group-ID or sticky bit), and clears edited.
  A failure shows the Save failed alert and leaves the document edited.
  Save on an untitled document acts as Save As.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
  Now: file-tracking R10, R12: the file's current path is asked of the watcher before each Save, and the save itself reports no change.
- **R25:** Save As shows the [Save window](#save-and-open-windows). Its
  Save writes the document's text as it stands at that press to the chosen
  folder and name, as R24 writes, as a new file of mode 0600 or, after the
  Replace alert's Replace, replacing one and keeping its permission bits; the
  document's file becomes that one, its title following.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
  Now: file-tracking R12, R20: the watch follows the file saved, and the saved path is first among the recent documents.
- **R26:** Open… shows the [Open window](#save-and-open-windows); its Open
  opens the selected document as R22 says.
  Now: file-libraries R5, R6, R9: the Open and Save windows are the
  file-chooser library's, which Text Editor includes through its entry
  headers, handing it its `PinStore`; Super+Shift+G opens Go to Folder in
  them. Text Editor compiles no Files source.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
- **R27:** Closing an edited document window (its close button, Super+W or
  Close Window) shows the Save changes alert instead: Save saves it as R24
  says and closes it once saved; Don't Save closes it; Cancel keeps it.
  When that Save doesn't finish (its Save window closed by Escape, Cancel,
  its close button or Super+W, or its write failing with the Save failed
  alert), the document window stays open, as Cancel keeps it. Replace's
  Cancel shows the Save window again, so that Save goes on.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
- **R28:** Quitting Text Editor (desktop R19's `quit`) first closes every
  shown Save window, Open window and alert as Escape does, then shows the
  Save changes alert for each edited document in turn; Cancel, or a Save
  that doesn't finish (R27), ends the quit. It quits once none is left. A
  force quit loses every edit.
  Now: toolkit-parts R60: the document layer's state machine does this, with the same alerts and file flow; the line ending stays in `TextDocument`.
- **R29:** Text Editor's failure lines are as Files' ([Messages](#messages)).

### Theme

- **R30:** The shipped theme gains [Theme additions](#theme-additions);
  display-core's, scene-workers' and toolkit-demo's theme rules hold with
  them.

### Build, docs and documents

- **R31:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout); `tests/build/edition_image.bats`
  checks them.
  Now: mutation-scope R36.
- **R32:** A no-change build runs no step of Text Editor or its icon;
  editing a toolkit source relinks only what links it.
- **R33:** `make run` ends showing the desktop with a Text Editor tile, and
  every behaviour of R2 to R29 and R42 to R44 working under the host's
  mouse and keyboard, a document opened from Files included, the Super
  keys within QEMU's grab (desktop R62).
- **R34:** The README says how to open a text file from Files and edit it,
  and its layout section names `src/applications/org.solibre.text-editor/`.
- **R35:** `src/applications/org.solibre.text-editor/docs/` holds `README.md`,
  `tutorial.md`, `how-to.md`, `reference.md` and `explanation.md`, for its
  users, as desktop's Component docs say of Files; the toolkit's, the
  display's and Files' pages cover this task's changes, the new text keys
  included; `docs/README.md` links the new pages and this spec's folder.
- **R36:** The toolkit's `Doxyfile` covers its new public headers by
  toolkit-demo R76's rules.
- **R37:** gui.md's other sections hold: no Wayland or X11 path, no
  exceptions, no new library in the core or the helpers, and the worker's
  allow-list gains no call that opens a path (toolkit-demo's Constraints).
- **R38:** Each earlier spec requirement or section this task changes gains
  a `Now: text-editor R<n>` line and a change log row: toolkit-demo's Out of
  scope, Definitions (Control), R23, R26, R31, R50, Field keys, Scene
  nodes, Tree rules, Limits, Accessibility roles and Assumptions (the
  `Now: desktop R29` line on Ctrl); desktop's R5, R29, R55, Manifest, App
  interface (`raise-window`, `environment`), Toolkit API, Limits, Edition
  layout, Reference cases and Smoke test; scene-workers' Scene nodes; and
  each other the design finds.

### Testing

- **R39:** Native tests cover the text area (R2 to R11, R45) against fake
  clocks, the text keys of fields and areas (R42 to R44), the toolkit's
  additions against a fake worker, the core's routing and its limits (R13
  to R16), Files' open (R17), and Text Editor's documents, menu, line
  endings, saves and alerts (R18 to R28) against fakes of the toolkit and
  the file system, failing allocations included.
- **R40:** The gate runs [Reference cases](#reference-cases) natively;
  `make update-references` rewrites them and the boxes files.
- **R41:** Boot 2 runs [Smoke test](#smoke-test)'s rows; every reference
  showing the dock is retaken with its new tile.

## Interfaces

### App interface

Now: file-tracking R33, R39: the app's text messages are the toolkit's, which edits and keeps its own copy; the worker's `set-area-text` and `area-set` stay, and `area-refused` has no `stale`.

`app`, version 4. Version 3's messages stay, with these changes. Byte
offsets and `memfd` sizes in these messages are 64-bit, so no text is
limited by the wire below memory.

| Message | From | Fields |
| --- | --- | --- |
| `node-add` | app | `kind` also `text-area` |
| `set-text-area` | app | `window`, `node`, then [Scene nodes](#scene-nodes)' properties of a `text-area`, replacing all of the node's but its text |
| `set-area-text` | app | `window`; `node`; `seen`; `text`, a `memfd` of any size (R10) |
| `area-edited` | worker | `window`; `node`; `serial`; `start`, `end`: the byte range the edit replaced, in the text as it stood before the edits it covers, after every earlier `area-edited` and `area-set`; `text`, the bytes put there, inline up to 8,192 bytes; `text-memfd`, a sealed memfd holding them instead when there are more, else none |
| `area-set` | worker | `window`; `node` (R10) |
| `area-refused` | worker | `window`; `node`; `reason`, `stale` or `memory` (R10) |
| `open-document` | app | `path`, 1 to 4,095 bytes (R14) |
| `open` | worker | `path` |
| `raise-window` | app | now from any app connection, for its own `normal` window (R16) |
| `environment` | worker | version 3's, and `opening` (R14) |

The `worker` interface's version 4 carries `open-document`, `open`,
`raise-window` and `opening` between the worker and the core; the design
names its messages.

### Scene nodes

| Kind | Properties | Children |
| --- | --- | --- |
| `text-area` | container less `clip` (always clipped); `font`; `colour`; `enabled` | none |

Its text is set only by `set-area-text`. Tree rules: a `text-area`'s
parent rules are a `field`'s.

### Text keys

Replaces toolkit-demo's Field keys. Super is either Super key, Alt either
Alt key (AltGr isn't Alt). Each moves the caret, or, with a selection and no
Shift, collapses it to the selection's start (backward moves) or end; Shift
with a move extends the selection from where it began. Moves go by
graphemes in logical order; word moves and deletions pass over the segments
that aren't words, at most 256 spans (R45) at a key press: with more, the
move or deletion ends at the edge of the last span it passed. In a field,
its visual line is its whole text.

| Key | Moves, or does |
| --- | --- |
| Left, Right | one grapheme back, forward |
| Alt+Left, Alt+Right | to the start of this or the previous word, the end of this or the next |
| Home, End; Super+Left, Super+Right | to the start, the end of the visual line |
| Super+Up, Super+Down | to the start, the end of the text |
| BackSpace, Delete | deletes the selection, else one grapheme back, forward |
| Alt+BackSpace, Alt+Delete | deletes the selection, else to the word start back, the word end forward |
| Super+A | selects the whole text |
| Super+Z, Super+Shift+Z | undo, redo (R8, R44) |

### Area keys

A text area's keys beyond Text keys, moving as Text keys say, but that
with a selection and no Shift, each moves from the selection's start (Up,
Page Up) or end (Down, Page Down), as on a Mac, rather than collapsing to
it. Up and Down keep the caret's horizontal place from the move before, if
that was an Up or Down.

| Key | Moves |
| --- | --- |
| Up, Down | to the visual line above, below, at the boundary nearest the caret's horizontal place; on the first line Up goes to the start, on the last Down to the end |
| Page Up, Page Down | by the area's height less one visual line, as Up and Down do, scrolling as far |

### Manifest

desktop's [Manifest](../desktop/spec.md#manifest) gains `opens`:
optional, `text` only (R13); another value is `invalid opens`.

Now: spreadsheet R31: `opens` is a list of one or more of `text` and `csv`
separated by single spaces, none twice; another value is `invalid opens`.

### Toolkit API

Now: toolkit-parts R60: Text Editor is a `Document` of the toolkit's document
layer; it names `TextArea` and `AreaText` below, the layer's `Document`,
`DocumentController` and `FileChoosers`, and no longer an alert or a file
dialog of its own.

Now: app-framework R8, R10: the document layer's `Document`,
`DocumentController` and `FileChoosers` are the app framework's, in
`solibre::appframework`; they are not the toolkit's, and their calls are
unchanged.

Added to desktop's [Toolkit API](../desktop/spec.md#toolkit-api):

| Class | Calls |
| --- | --- |
| `AreaText` | a text area's text, read-only, sharing its bytes with the toolkit's copy: `Size()`; `ForEachChunk(visit)`, calling `visit` with each chunk's bytes in order; `Copy(begin, end)`, giving those bytes as a `std::string`, `kOutOfRange` for a range past `Size()` or `begin` after `end`, or `kNoMemory`; `==` |
| `TextArea` | constructed with the `Application`, as `Image` is; `SetText(text)`, giving the `AreaText` that `Text()` becomes on `area-set`, or `kTextInvalid` for one that isn't text and `kNoMemory` for one the toolkit can't hold; `Text()`, an `AreaText`; `SetFont`, `SetColour`, `SetEnabled`, `SetPadding`; `OnEdited(handler(start, end, text))`, `text` an `AreaText`; `OnRefused(handler(reason))` (R10, R12; Now: file-tracking R33, R39: the toolkit's text input edits the area, and a refusal reason is `kNoMemory`, never stale). Default look: fill `text-area.fill`, padding 8, `font.mono`, `text.body`, role `text-area` |
| `Application` | `OnOpen(handler(path))`, the `open`s that came before it is set, up to 8, a later one dropped, given at once; `StartedToOpen()`, `environment`'s `opening`; `OpenDocument(path)`, giving `kPathInvalid` for a path R14 refuses |
| `Window` | `Raise()` (R16) |

### Document window

640 × 480 units, minimum 320 × 200, resizable; its content a `TextArea`
filling the window, which takes the focus when the window is shown.

Now: adoption R14, R15, R23: the content is a column of the `TextArea`, which
grows, above a toolkit `StatusBar` 24 high with no edge line, reading
`UTF-8 · <ending>`, where the ending is `LF`, `CRLF` or `CR` as the file had
it (`LF` for an untitled document). The bar never takes the focus, so Tab
never reaches it, and shows no messages.

Now: toolkit-polish R36, R45: the bar is a full-width, small one, 22 high, with
its edge line, holding in order `Ln <line>, Col <column>` of the caret,
`<n> lines`, `<n> selected` while there is a selection, a growing empty label
and `UTF-8 · <ending>`.

### File menu

`New` (Super+N), `Open…` (Super+O), a separator, `Close Window`, `Save`
(Super+S), `Save As…` (Super+Shift+S). New opens an untitled document
window.

Now: file-tracking R19 to R25: Open Recent, a submenu of the recent documents
and `Clear Menu`, follows `Open…`.

Now: toolkit-parts R60, R56: the `File` menu is the document layer's, followed
by an `Edit` menu of `Undo` and `Redo` (Super+Z, Super+Shift+Z), each with the
step's name.

Now: toolkit-polish R43: a `View` menu follows `Edit`, holding one checkable
item, `Status Bar`, checked while the document windows' bars are shown. Picking
it shows or hides the bar of every open document window, and windows opened
later follow; each launch starts with the bars shown and the item checked.

### Save and Open windows

Now: file-tracking R9, R11: a Save window starts in the folder a moved file
is in, or suggests the last name of a deleted one.

Now: toolkit-parts R41, R61: the windows are Files' folder list under the
toolkit's `FileChoosers` (`files::FolderChooser`), answering once after the
window has gone; they look and behave as below.

Now: app-framework R10: the windows are made by the app framework's
`MakeFileChoosers(application, pins)` over the file-chooser library's
`FolderChooser`, as `appframework::FileChoosers`; Text Editor names no header
of either file library.

Ordinary windows of Text Editor, 600 × 440, not resizable, titled `Save`
or `Open`: a Save window belongs to one document window, at most one at a
time; the Open window is one for Text Editor, shown with or without
document windows. Asking for a Save or Open window while it is shown
raises it (R16). A column, padding `card.padding`, gap `card.gap`:

- Save only: a row of `Save as:` and a field holding the name of the
  document's file when it is valid UTF-8, else, for an untitled document or
  a name that isn't valid UTF-8, `Untitled.txt`, with the field focused and
  the caret after the name;
- a row: Files' sidebar of seven places, and a list of the shown folder as
  Files' list shows it, beginning at the folder of the document (for the
  Open window, the document window that last had keyboard focus) when it
  is below the home folder, else at `documents`; a click of count 2 or
  Enter on a folder shows it, and on a document in the Open window opens
  it;
  Now: files-app R31: the sidebar also holds the pinned folders after the
  seven places, the list is sorted by Name as each window opens, with the
  header's sort, kinds and icons, folder counts and path bar above it, and
  the Open window has Files' type-ahead and Home, End, Page Up and Page
  Down; there is no Trash place, Modified column, status bar, filter or
  hidden entries.
  Now: toolkit-parts R5, R9: those keys are the toolkit list's
  (`SetKeysEnabled`, `SetTypeAhead`), the window tracks no modifier keys, and
  a page is the rows the list shows.
- a row aligned `end`: `Cancel`, then `Save` or `Open`.

Save is enabled while the name is 1 to 255 bytes, not `.` or `..`, holds no
`/` and doesn't start with `.`; Enter in the name field presses it while
enabled. Open is enabled while a document row is selected. Escape and
Cancel close the window, doing nothing.

Pressing Save closes the Save window, then shows Replace if the name is
taken, else writes (R25); Replace's Cancel shows the Save window again, as
it was, and its Replace writes; a failed write shows Save failed. Opening
a document from the Open window closes it, then opens as R22 says, an
alert showing with the Open window closed. Any button of the Save changes
alert closes it before it acts, so its Save on an untitled document shows
the Save window in its place.

A Save, Open or alert window's close button, and Super+W on it, act as
Escape. While a document window's Save window or alert is shown, the
document window still edits and scrolls, and its Save, Save As…, Close
Window, close button and Super+W raise that window instead.

### Alerts

Now: file-tracking R14 to R18, R35: the Changed alert, with Keep As-Is and
Reload, is one of a document window's alerts.

Now: toolkit-parts R42, R60: the alerts are the toolkit's dialogs, whose
buttons have roles (R38); their text and look are as below.

Ordinary windows of Text Editor, 420 × 160, not resizable, titled
`Text Editor`: the text wrapping in `font.body`, then the buttons aligned
`end`, the last the default, which Enter presses; Escape presses Cancel, or
OK. `<name>` is a display name. Save failed, Replace and Save changes
belong to a document window, at most one at a time; each failed open
shows its own alert.

| Alert | Text | Buttons |
| --- | --- | --- |
| Not a file | `“<name>” can't be opened because it isn't a file.` | OK |
| No memory | `“<name>” can't be opened because there isn't enough memory.` | OK |
| Not text | `“<name>” can't be opened because it isn't UTF-8 text.` | OK |
| Open failed | `“<name>” can't be opened: <strerror>` | OK |
| Save failed | `“<name>” couldn't be saved: <strerror>` | OK |
| Replace | `“<name>” already exists. Replace it?` | Cancel, Replace |
| Save changes | `Save changes to “<name>”?` | Don't Save, Cancel, Save |

Now: adoption R13: Not text is the toolkit's refusal as unreadable
(`kUnreadable`), worded by Text Editor's `DocumentOptions::unreadable`; the
text is unchanged.

### Theme additions

| Kind | New |
| --- | --- |
| Font | `font.mono`, a new token `mono`: JetBrains Mono (`com.jetbrains.mono`, `JetBrainsMono[wght].ttf`) 14, weight 400 |
| Colour | `text-area.fill`, `text-area.fill.disabled` |

Accessibility roles gain `text-area`. A `TextArea`'s label is empty unless
`SetLabel` sets it.

### Limits

| Limit | Value |
| --- | --- |
| A text area's text | none but memory (R2); not counted in toolkit-demo's 256 KiB of a window's text. Now: toolkit-parts R60: a file the toolkit can't hold is refused with `No memory`, as before |
| Text areas | 4 per window. Now: file-tracking R33: a refusal for want of memory is `kNoMemory` (its value unchanged; `kStale` stays declared, never given), and no `stale` refusal is given |
| Pending area edits kept by a worker | 256 per area in each run between other kept messages, or 64 KiB of inserted text, then one `area-edited` covering that run (R9). Now: file-tracking R39, R46: the toolkit edits, so no `area-edited` is kept; a busy app's key, text-pointer and text-focus input is kept in order up to 1,024 |
| Undo steps | 100 per area or field (R8, R44) |
| `open`s kept for a busy or hung app | 8 (R15) |

### Messages

| Program | Text | Then |
| --- | --- | --- |
| core | `display-core: no app opens <path>`, `<path>`'s control and C1 bytes written as gui-toolchain's `\xNN` (as toolkit-demo's problem lines quote app text) | drops the request |
| text-editor | `text-editor: cannot connect to the display` | exit 1 |
| text-editor | `text-editor: cannot make the window`, when the display refuses the untitled window of a start that opens no document (R19); a refused document window ends nothing (R22) | exit 1 |
| text-editor | `text-editor: <cause>` (`Application::LastFailure()`, such as `out of memory`, R12) | exit 1, after `Run` |
| text-editor | `text-editor: cannot watch the pinned-places config` (`Now: config R10`, `Now: pinned-folders R39`) | carries on |

### Edition layout

Owned by uid and gid 0:

```text
applications/text-editor.app/                         dir 0755
applications/text-editor.app/text-editor              file 0755
applications/text-editor.app/manifest.kdl             file 0644
applications/text-editor.app/icons/                   dir 0755
applications/text-editor.app/icons/text-editor-1x.pam file 0644
applications/text-editor.app/icons/text-editor-2x.pam file 0644
```

The icon is an original SVG holding no text, rasterised as desktop R43
says.

### Reference cases

| Case | Draws |
| --- | --- |
| `text area` | 320 × 200 at scales 1 and 2: wrapped text with a tab, a right-to-left word and a control, a selection over two visual lines, the caret and the scroll bar |
| `document window` | an edited document window |
| `save window`, `open window` | each on a fake `documents` folder |
| `alerts` | Save changes and Not text |
| `files downloads` | Files' window on a fake `downloads` holding `notes.txt`; writes `files-boxes.txt`'s `notes.txt` row and sidebar `Downloads` too |
| `desktop scale 2` | as before, with three tiles. Now: system-settings R29: with four tiles, System Settings' second. Now: spreadsheet R43: with five tiles, Spreadsheet's second |

### Smoke test

Before boot 2's rows, the smoke test writes `/users/user/downloads/notes.txt`,
`app:app` 0600, holding `Hello` LF `second line` LF. These rows follow
`app about`, clicking by the boxes files:

| Label | Sends | Passes when |
| --- | --- | --- |
| `editor open` | a click on Files' tile; a click on Files' sidebar `Downloads`; a double click on `notes.txt` (as `files browse`'s) | `editor-notes` (titled `notes.txt`, both lines) within 30 seconds; `core/apps` Text Editor running, focused, 1 window |
| `editor typing` | Super+Down, then `!` | `editor-typed` (the `!` on a third line, ` — Edited`) within 5 seconds |
| `editor hung typing` | `SIGSTOP` to Text Editor; `?`; then `SIGCONT` | before `SIGCONT`, `editor-hung` (`!?`) within 5 seconds |
| `editor save` | Super+S | within 5 seconds the file holds `Hello` LF `second line` LF `!?`, and `editor-saved` (no ` — Edited`) |
| `editor quit` | Super+Q | within 5 seconds its window gone, Text Editor gone from `core/apps`, no `text-editor:` line in the kernel log |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered, as desktop Q1 says, over the new and changed C++.
- **Q2:** The audit's harnesses cover version 4 of `app` and `worker`, by
  seat-helper-split Q2's rules, and the manifest harness `opens`; two more
  take any bytes of at most 64 KiB, one as a text area's text followed by
  key and pointer events (R2 to R10, R42 to R44), one as a file Text
  Editor reads (R22, R23).
- **Q3:** In a native measurement the audit runs, with a text area at scale
  2, 640 units wide, holding 128 MiB of wrapped prose in paragraphs of at
  most 4 KiB but for a 1 MiB paragraph at its middle:
  - the worker shows its first frame within 100 ms of the
    `set-area-text`'s arrival;
  - it lays out and draws each of 200 keys typed at the text's middle, and
    each of a Super+Down and a Super+Up, with a p95 of at most 33.0 ms;
  - the toolkit applies each of those 200 typed keys to its copy with a
    p95 of at most 1.0 ms.

  Each figure is printed, and a higher one fails. These targets cover
  documents whose paragraphs are each at most 1 MiB; a longer paragraph,
  such as a one-line minified file, edits as R2 to R10 say but has no speed
  target.
  Now: file-tracking R44: the typing figures measure the toolkit's own editor joined to the worker.
  Now: steadier-speed-checks R5, R9, R10: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10.
- **Q4:** desktop Q3, Q4 and Q8 hold, boot 2's with Text Editor's rows.
- **Q5:** `make smoke-test` meets desktop Q5's 7 minutes.
- **Q6:** Each helper still holds at most seat-helper-split Q3's 2,000
  lines.
- **Q7:** Every new or changed file passes its guide's linters; the
  manifest, SVG and PAM files go on the scripts' `# No guide` lines.

## Constraints

- As desktop's Constraints say: C++23 on musl with `-fno-exceptions`,
  `-fno-rtti` and `std::expected`; vendored code pristine; zero legacy
  folders, with paths only from `config/paths.kdl`; incremental builds.
- The worker gets an area's text only through `memfd`s, opening no path.
- `font.mono` makes JetBrains Mono the theme's eighth distinct font file,
  scene-workers R59's limit, so no later font can be added without one
  going.

## Assumptions

- The text area is a new node kind rather than a `field` that takes several
  lines, so a
  field's 1,024-byte rules, whole-text `edited` and Enter's `submitted` stay
  as they are.
- An area's edits reach the app as changes, never as its whole text, since
  a document may be as large as memory allows (R2); memfds carry large
  insertions, such as an undone deletion.
- The title's ` — Edited` follows the app's copy, so while Text Editor
  hangs it lags the worker's text; the text itself is never lost (R9).
- When Text Editor can't hold an edit, it exits as R12 says, losing edits
  since the last save, as it would to the kernel's out-of-memory killer.
- Text Editor opens any path it is given that the `app` identity can read,
  since every app runs as `app`; Files and the Save and Open windows show
  only the home folder and below.
  Now: files-whole-filesystem R1, R2: Files shows the whole filesystem; the
  Save and Open windows still show only the home folder and below.
- A new file is mode 0600, as the home folder's folders are 0700.
- A document is known by device and inode, so two paths to one file share
  a window.
- Text Editor, an app, has no `Doxyfile`, as Files and the desktop have
  none: it has no public headers.
- Super edits text and picks shortcuts, the core's shortcuts winning
  (R43), and Alt moves by words; Ctrl edits no text and is left to apps,
  such as Terminal's shell in task 8. Home, End, Page Up and Page Down keep
  their meanings.
  Now: system-settings R27: Terminal's shell is in task 9.
  Now: files-app R1: Terminal's shell is in task 10.
  Now: spreadsheet R1: Terminal's shell is in task 11.
- The 1 second that ends an undo step's typing, and the 50 ms auto-scroll,
  are fixed until there are settings, as key repeat's are.
- Unattended decision: printable text typed with Super or Alt held (not
  AltGr) is not inserted, as with Control, and goes to the app. Not chosen:
  inserting it, which types `e` for Alt+E where a Mac types an accent.
- Unattended decision: a document window the display refuses, at start or
  later, shows nothing and Text Editor carries on (R22); only the untitled
  window of a start that opens nothing ends the run. Not chosen: ending the
  run for any refused window, which loses the documents already open.
- Unattended decision: a window's first focus goes to the first field or text
  area in tree order (R4), so the document window's area has it when the
  window is shown. Not chosen: the first field only, which leaves the area
  without it.
- Unattended decision: a `SetText` that no answer reached when a new session
  begins is sent again after the replayed copy's answer, unless a newer set
  waits (R12). Not chosen: dropping it, which loses the text the app set while
  its `Text()` never becomes it.
- A tab in a right-to-left visual line is measured in logical order from the
  line's start, as in a left-to-right one (R3).
- Unattended decision: a quit closes a shown Replace alert as it closes the
  other windows, showing nothing in its place, though Escape on Replace
  shows its Save window again (R25, R28). Not chosen: Escape's own effect,
  which would show a Save window during a quit that closes them.
- Unattended decision: the Save window's name field has the focus and the
  caret after its text, not the text selected: the toolkit has no call that
  selects a field's text and the first focus selects none. Not chosen: a
  new toolkit call and worker rule for it, which this task's batches leave
  alone; Super+A selects it.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-06 | R9, Limits | Kept edits are coalesced only among those kept since the app's last other kept message | design-1 architecture-reviewer 2: coalescing them all moved an edit made after a Save's pick before it, against R24 |
| 2026-12-06 | R22 | The document window is first shown in its set's transaction, holding the whole text, and closed at once when the set is refused | design-1 architecture-reviewer 3: the toolkit has no hidden windows, so a window can't wait unshown for `area-set` |
| 2026-12-06 | Toolkit API (`TextArea`) | `SetText` gives the text `Text()` becomes on `area-set` | design's unattended decision: Text Editor keeps it as the saved text without a call the API doesn't list |
| 2026-12-06 | R18 | Text Editor may use the entry headers of Files' `browse/` library beside the toolkit's public API | design-1 project-docs-reviewer 2: the Save and Open windows show Files' shared folder list |
| 2026-12-06 | R9 | Names the messages that split coalesced edits: any other kept on the app connection, `area-set` and `area-refused` included, a newest-only one where its newest copy was kept | spec-4 spec-reviewer 1 |
| 2026-12-06 | Limits | The pending edits bound is per run between other kept messages | spec-4 spec-reviewer 2 |
| 2026-12-06 | R22 | The first frame holds the whole text only when the set takes | spec-4 spec-reviewer 3 |
| 2026-12-06 | R18 | Says `browse/` is Files' folder list library this task splits out, its entry headers the design's | spec-4 spec-reviewer 4 |
| 2026-12-07 | App interface (`area-edited`) | `text` is inline only, up to 8,192 bytes; a longer insertion is a run of `area-edited`s | spike: a worker-to-app message holding a descriptor can't be kept in `AppOutbox`'s copyable `FromWorker`, so `text-memfd` isn't built; a run of pieces keeps R9's ordering and size bounds |
| 2026-12-07 | App interface (`area-edited`), R12 | Reverts the row above: an insertion over 8,192 bytes goes in `text-memfd`, so each `area-edited` is one edit and `OnEdited` is called once for it. Unattended decision: the memfd, made only as the message is sent. Not chosen: runs of inline pieces with a `more` flag, which needs gui.md's Transport line changed and sends a 100 MiB undo as 12,800 messages | spike-1 project-docs-reviewer 1, spec-reviewer 1, 2, architecture-reviewer 4, 5, performance-reviewer 7: gui.md sends long text in memfds; the outbox need not keep a descriptor |
| 2026-12-07 | Definitions (Anchor), R2, R45 | A paragraph over 16 KiB starts a visual line at each anchor, a pure function of its text, so it may wrap differently from the `text` node near one; R45 holds at any size | spike-1 spec-reviewer 4, architecture-reviewer 1: a long paragraph's true line starts can't be known without laying it from its start, and anchors found from what was laid before wrap differently from visit to visit |
| 2026-12-07 | R10 | A set is decided at its commit, an edit between its arrival and commit making it stale | spike-1 bug-reviewer 1: a set decided on arrival and overwritten by an edit before commit splits the app's copy from the worker's |
| 2026-12-07 | Toolkit API (`AreaText`, `TextArea`) | `AreaText` specified, read by `ForEachChunk`; `TextArea` is constructed with the `Application` | spike-1 spec-reviewer 3, architecture-reviewer 8: public types must be specified, and a span of chunks costs a view array growing with the text |
| 2026-12-07 | Toolkit API (`OnOpen`) | Keeps at most 8 `open`s until `OnOpen` is set | spike-1 resource-leak-reviewer 8 |
| 2026-12-07 | Area keys | Unattended decision: with a selection and no Shift, Up and Page Up move from its start, Down and Page Down from its end, as on a Mac. Not chosen: collapsing to the selection's edge, which on a Mac only Left and Right do | spike-1 bug-reviewer 8 |
| 2026-12-07 | Scene nodes | `text-area` has no `seen` property; `set-area-text` carries its own | spike-1 spec-reviewer 16 |
| 2026-12-07 | Messages | The core's `no app opens` line escapes the path's control bytes | spike-1 security-reviewer 2: an app's path could forge log lines |
| 2026-12-07 | Out of scope | Limiting `raise-window` to an app the user just acted on is deferred | spike-1 security-reviewer 5 |
| 2026-12-07 | R1 | The first commit after the spec and design | spike-1 spec-reviewer 15 |
| 2026-12-07 | R45 | Nothing outside the shown and edited paragraphs is laid out, shaped or copied; finding a place may grow only logarithmically with the text's size; tested by equal byte counts at 1 MiB and 128 MiB. Unattended decision: this is the reading of the user's "no slowdown as files grow"; Q3's fixed targets still hold. A paragraph with no anchors is laid out whole | spec-5 spec-reviewer 1, 2: no structure finds a place in an edited text of any size in constant time, and the anchor sentence promised a bound unbroken paragraphs don't have |
| 2026-12-07 | Toolkit API (`AreaText`, `TextArea`) | `Text()`, `SetText` and `OnEdited`'s `text` are `AreaText`s; `Copy` gives `kOutOfRange` for a bad range | spec-5 spec-reviewer 3, 4 |
| 2026-12-07 | R2 | Wording: the anchor clause ends its sentence | spec-5 spec-reviewer 5 |
| 2026-12-07 | R45 (change log) | Wording: the R45 row's unsourced claim about TextEdit's structures dropped | spec-6 spec-reviewer 1 |
| 2026-12-07 | Definitions (Anchor) | An anchor is found by UAX #14 run from 64 bytes before its 8 KiB multiple, as if the text began there, and a multiple finding no opportunity before the paragraph's end gives none | spike-2 bug-reviewer 1, spec-reviewer 4: UAX #14 rules such as LB30a and LB14 to LB17 have unbounded context, so an anchor defined over the whole paragraph can't be found by a bounded scan, and scans begun from different places could disagree |
| 2026-12-07 | R2 | Each span between anchors wraps as a `text` node holding just that span's text; "near an anchor" dropped | spec-7 spec-reviewer 1: a span's breaks, such as LB30a's flag pairing, may differ from the whole paragraph's all the way to the next anchor, and a test needs one expected answer |
| 2026-12-07 | R4 | A text area counts with fields as a window's first focus | batch 2: the document window's area takes the focus when the window is shown (Document window), which toolkit-demo R23's "first field" didn't give it. Unattended decision: the first field or area in tree order |
| 2026-12-07 | R12 | On a new session a set the old worker never answered is sent again after the replayed copy's answer, unless a newer set waits | batch 4: the replay sends the current copy, never the last `SetText`'s, so the unanswered set would otherwise be lost silently |
| 2026-12-08 | R28 | Unattended decision: a quit closes a shown Replace alert without showing its Save window again | rebuild batch 6 entry 6.10: R28 says a quit closes every shown dialog "as Escape does", which for Replace shows its Save window again |
| 2026-12-08 | Save and Open windows | Unattended decision: the name field has the caret after its text, not the text selected | rebuild batch 7 entry 7.7: no toolkit call selects a field's text |
| 2026-12-08 | R24, R25 | A replaced file keeps its permission bits, not its set-user-ID, set-group-ID or sticky bit | rebuild-1 security-reviewer 1: the new file is Text Editor's own, so a kept set-user-ID bit made a file that runs as the app |
| 2026-12-08 | R5, R42 | Printable text typed with Super or Alt held is not inserted, in an area or a field, and a tab in a right-to-left visual line is measured in logical order (both were assumptions without rows). Alt+E types no `e`, which changes toolkit-demo R26 and R30: its `Now:` line says text typed with Super or Alt goes to the app | rebuild-1 spec-reviewer 4 |
| 2026-12-08 | R1 | The first commit after the spec and design changes gui.md and the tests that quote the lines it changes (tests/scripts/readme.bats) | rebuild-1 spec-reviewer 6: a gui.md-only commit cannot pass the gate |
| 2026-12-08 | Text keys | A word move or deletion passes at most 256 spans, ending at the edge of the last one passed (it was an undescribed bound that keeps a key's cost fixed over a run of blank lines) | rebuild-2 spec-reviewer 2, test-reviewer 1 |
| 2026-12-08 | Smoke test (`editor open`) | The row's Sends begin with a click on Files' tile, which focuses Files before its sidebar is clicked | rebuild-1 spec-reviewer 5 |
| 2026-12-08 | R22, Messages | `cannot make the window` is only for the untitled window at a start that opens nothing; a document window the display refuses, at start or later, shows nothing and Text Editor carries on | rebuild-1 spec-reviewer 4: a refused window for an `open` delivered during Start ended the run, against R22. Unattended decision: carry on without a line; not chosen: a Messages line for each refused document, which has nobody to read it |
| 2026-12-08 | R25 | Unattended decision: a new file made by linking its temporary stays named by it when the temporary cannot be unlinked, as the file is already made; not chosen: removing the new file, which would lose the text just written | rebuild-2 resource-leak-reviewer 2 |
| 2026-12-09 | Summary, Scope, R1, Assumptions | `Now: system-settings` lines: `terminal` is task 9, after `system-settings` | system-settings R1, R27. |
| 2026-12-13 | R31 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Reference cases | A `Now: system-settings R29` line: `desktop scale 2` has four tiles | system-settings R29, R27 (build batch 6). |
| 2026-12-13 | Scope, R18, R34, R35 | Paths moved by source-layout. | source-layout R14. |
| 2026-12-14 | Summary, Scope, R1, Assumptions | `Now: files-app R1` lines: `terminal` is task 10, after the files-app task | files-app R1, R2. |
| 2026-12-14 | Save and Open windows | A `Now: files-app R31` line: pinned folders, the sort, kinds, counts, the path bar and, in the Open window, type-ahead and the keys of R17 | files-app R31. |
| 2026-12-14 | R17 | A `Now: files-app R45` line: Open (Super+O) and a click of count 2 send `open-document`; Enter and a second click start a rename | files-app R45. |
| 2026-12-14 | Summary, Scope, R1, R13, R14, Manifest, Assumptions | `Now: spreadsheet` lines: `terminal` is task 11; `opens` is a list of `text` and `csv`, and the core picks the app by the path's format | spreadsheet R1, R31, R44 (build batch 1). |
| 2026-12-15 | Reference cases | A `Now: spreadsheet R43` line: `desktop scale 2` has five tiles, Spreadsheet's second | spreadsheet R43, R44 (build batch 6). |
| 2026-12-17 | Save and Open windows | A `Now: toolkit-parts R5, R9` line: the Open window's type-ahead and keys are the toolkit list's, the window tracks no modifiers, and a page is the rows the list shows | toolkit-parts R5, R9 (build batch 7 entry 7.5). |
| 2026-12-17 | Definitions, R8, R11, R12, R19 to R28, R44, File menu, Alerts, Save and Open windows, Toolkit API, Limits | `Now: toolkit-parts` lines: Text Editor is a `Document` under the toolkit's `DocumentController`, its alerts and file windows the toolkit's and Files' parts, an `Edit` menu of Undo and Redo, and edited follows the undo stack's clean mark (R56). The layer's state machine runs the cases of R19 to R28 and its tests hold them (the one Text Editor case with no layer twin, a file keeping its line ending, is `TextDocument`'s); each difference found is the layer's alert and option texts, which are as before | toolkit-parts R56, R60, R61 |
| 2026-12-20 | Messages | A `Now: config R10` row: the line for a config watch the loop refuses | config R10 (rebuild-1 project-docs-reviewer 2) |
| 2026-12-21 | Messages | The `cannot watch` row names the `pinned-places` config, not `sidebar`, with a `Now: pinned-folders R39` | pinned-folders build 3 (R47) |
| 2026-12-22 | R18, R25, R26 | A `Now: file-libraries R5, R6, R9` line: the Save and Open windows are the file-chooser library's, Files' `browse/` is gone, and the windows take Go to Folder. | file-libraries R5, R6, R9, build batch 4. |
| 2026-12-22 | R4 | A `Now: toolkit-showcase R45` line: the focus ring is the orange `focus` token; the `text-area` references are retaken | toolkit-showcase R45 (build batch 1, entry 1.4) |
| 2026-12-24 | R22 | A `Now: adoption R21` line: the shell refuses bytes that aren't text with `IsText`; the core's `Decode` takes checked bytes | adoption R21, build batch 2, entry 2. |
| 2026-12-24 | Alerts | A `Now: adoption R13` line: Not text is the toolkit's `kUnreadable`, worded by Text Editor's options; the text is unchanged | adoption R13, build batch 2, entry 1. |
| 2026-12-24 | Out of scope, Document window | A status bar is no longer out of scope: a `Now: adoption R14, R15, R23` line says the window has one reading `UTF-8 · <ending>` | adoption R14, R15, R23, build batch 2, entry 3. |
| 2026-12-25 | R4, Document window, Menus | `Now: toolkit-polish R36, R43, R45, R56` lines: the document text area has its focus ring off; the bar is full-width and holds the caret's line and column, the line count, the selection's length and the encoding and ending; a `View` menu with a checkable `Status Bar` item shows or hides it | toolkit-polish R41 (build batch 4, entry 4.4) |
| 2026-12-25 | R18, Toolkit API, Save and Open windows | `Now: app-framework R8, R10, R16, R18` lines: the document layer and `FileChoosers` are the app framework's, the windows are made by `MakeFileChoosers`, and Text Editor links the toolkit, the undo library and the app framework and no file library; behavior unchanged | app-framework R26, build batch 3, entry 3. |
| 2026-12-26 | R20, R21, R24, R25, File menu, Save and Open windows, Alerts | `Now: file-tracking` lines: tracking of a moved, deleted or changed file, Open Recent, the Changed alert; the document is read again into its window on Reload | file-tracking entry 16 |
| 2026-12-29 | Summary, R5, R10, R11, R43, Q3, Limits, App interface, `TextArea` row | `Now: file-tracking` lines: the toolkit edits and times typing, the keys wait in order for a hung app, `kNoMemory` replaces `stale` | file-tracking entry 26 (evidence fix) |
| 2026-12-29 | R10, Limits | The `Now:` lines name the refusal `kNoMemory`, its value unchanged with `kStale` kept declared, not `kMemory` value 0 (ADR 0016's stable ABI); a `Now:` line on the pending-area-edits Limits row | file-tracking rebuild-1 project-docs-reviewer 3, 5 |
| 2026-12-29 | R8, R9, R44 | `Now: file-tracking` lines: the toolkit edits and keeps the undo steps in the app; the worker draws, and a hung app's area still scrolls and blinks | file-tracking entry 26 |
| 2026-12-30 | Q3 | A `Now: steadier-speed-checks` line: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10 | steadier-speed-checks R11 |
| 2026-12-31 | Assumptions | A `Now: files-whole-filesystem R1, R2` line: Files shows the whole filesystem, the Save and Open windows still the home folder and below | files-whole-filesystem R17 (build batch 6, entry 6.2) |
