# Spec: file-tracking

## Summary

An open document follows its file: when the user renames or moves the file,
in Files or from a shell, the window's title follows and Save writes to the
file where it now is; when the file is deleted, the document stays open,
edited, and Save asks where to save; when another process changes it, the
app asks whether to reload it, a reload being one undoable step. Text
editing moves from the scene worker into the toolkit, in the app's
process, as on macOS: the app holds each field's and text area's text,
caret and selection, applies every key and keeps the undo steps, and the
worker draws what the app sends. Each document app also gains Open Recent in
its `File` menu: its own recent documents, kept in its own state folder.

A new file watcher in the public file-operations library does the watching,
with no toolkit; the app framework's documents use it, so Text Editor,
Spreadsheet and later Image Editor gain all of this with no code of their
own. A third-party app may use the watcher directly. The users are the
people using Solibre's document apps, and app authors through the two
libraries' headers and docs.

## Scope

**In scope:**

- The file watcher in `org.solibre.file-operations`; the app framework's
  use of it and its Open Recent; submenus and single-item removal in the
  toolkit's menus and the desktop's menu bar; menus, submenus and pop-up
  menus with no 32-item cap, sent in batches and scrolling when taller
  than the screen (R42, R43, user 2026-12-25); `Document::Read`'s contract
  on an open document, and Text Editor's and Spreadsheet's `Read` to meet
  it; fields' and text areas' editing and undo steps moved from the scene
  worker into the toolkit in the app (R39, R40, R44 to R46, user
  2026-12-25), with the protocol change; decision records (R37, R41, and
  those the design adds);
  their tests, docs, manifests and export lists.
- `docs/architecture/gui.md`, the glossary, `Now:` lines in earlier specs.

**Out of scope:**

- The file portal and the sandbox, window and session restoration,
  reopening documents at login.
- Versions, autosave, conflict merging, comparing a changed file's bytes.
- Watching folders in Files: its refresh stays.
- A recent list shared by apps (Files' or the desktop's Recents) (user,
  2026-12-25).
- Following a recent document that isn't open when it is renamed or moved.
- The text clipboard and input methods, deferred as gui.md says; keyboard
  focus and Tab order, which stay the worker's; switches, checkboxes,
  radio groups and split-view dividers, which still change in the worker
  without the app and tell it, as gui.md says.
  Now: controls-state-in-app-part-1 R1: the app holds their state, and the
  worker only draws them and forwards their input.
- The items in `toolkit-text-helpers.md`, `pinned-folders-later.md`,
  `icon-themes-later.md`, `files-app-deferred.md`, `eintr-cleanup.md`.

## Definitions

- **text-editor, spreadsheet, app-framework, filesystem-hierarchy:** the
  specs in `docs/specs/<name>/spec.md`. Document, App, App id, Dialog,
  Item, Separator, File-operations library and App framework are as the
  glossary says, and so are the new File watcher, Recent documents and
  State folder.
- **Display name, edited, untitled:** as text-editor's Definitions and R20
  say; a document's **title** is text-editor R20's.
- **The file:** the file a document was read from or last saved to.
- **Another process:** any process writing the file other than through
  the document's own saves, the app's own process included; those saves
  write a new file in the file's place (R12), so they never count.
- **Moved:** the file gets another path on the same file system, by a
  rename of it; a rename of a folder above it is caught as R10 says.
- **Deleted:** the file has no name left: removed, or moved to another
  file system (a copy and a delete). A file put at its path in its place is
  Changed, not Deleted.
- **Changed:** another process wrote the file's bytes and then a process
  that had it open for writing closed it, or another file was put at the
  file's path (as a safe save does) while the file lost that name. A change of only permission bits, owner or times is not
  one.
- **Untracked:** a document whose file isn't watched, as on master: no
  title change, no Changed alert, Save writes to the path it holds.
- **The alert:** a dialog of the document's window, titled the app's
  `DocumentOptions::alert_title`, as the app's other alerts are.

## Requirements

### File watcher

- **R1:** The file-operations library gains a public file watcher, named
  by an entry header, with no toolkit header and no app framework header,
  behind a port so its users test with a fake, as [File watcher
  API](#file-watcher-api) says.
- **R2:** A watch of a file reports, with the key the watch was made with,
  once per event (source: research/inotify-o-path.md):
  - Moved, with the file's new absolute path, when the file itself is
    renamed or moved on its file system (inotify's `IN_MOVE_SELF`);
  - Deleted when the file's link count falls to 0 (`IN_ATTRIB`, which comes
    at once, while `IN_DELETE_SELF` waits for the watch's own descriptor to
    close) and nothing is at its last path;
  - Changed when its link count falls to 0 and a file is at its last path
    (another file renamed over it), the watch then following that file, and
    on an `IN_CLOSE_WRITE` when an `IN_MODIFY` came since the watch was
    made or last reported, from any process, the caller's own included
    (inotify names no process); an open for writing that writes nothing
    reports nothing;
  - nothing for an `IN_ATTRIB` that leaves the link count above 0, such as
    a change of permission bits, owner or times;
  - when the system's event queue overflows (`IN_Q_OVERFLOW`), events
    being lost, each watch is checked again and reports what differs from
    its last report: Moved when its path differs, Deleted or Changed by
    the link count and the file at its last path as above, and Changed
    when its modification time or size differs, so a write in place lost
    with the queue still shows (a change of times alone then reads as
    Changed, as it can't be told from a write);
  - only a regular file at the last path counts as the file there: a file
    of another kind there (such as a FIFO renamed over it) reads as
    Deleted.
- **R3:** A watch is made of an open file by its path and the identity
  (device, inode) the caller read; when the file at that path is no longer
  that identity, the watch is made of the file now there and the call's
  own result says the file changed, as macOS's `NSDocument` finds a change
  in its own check rather than through its presenter's callbacks (user,
  2026-12-25); no report is queued for it.
- **R4:** The watcher gives one descriptor, readable while a report the
  system made waits (as `NSFilePresenter`'s callbacks), which a caller
  puts on its own event loop; reading the reports never blocks. A change a
  call finds comes only in that call's result (R3, R7).
- **R5:** Making a watch that the system refuses (a limit, a path gone, a
  permission) gives the system's error number and watches nothing; the
  other watches go on. A path that names no regular file (a FIFO, a
  device, a folder) is refused with `EINVAL`.
- **R6:** A watch can be moved to the file now at a path (after the
  caller's own safe save swapped a new file in), reporting nothing for that
  swap, and ended; ending it reports nothing more for it and releases what
  it held.
- **R7:** The watcher gives a watched file's current absolute path on
  request, also after a folder above it was renamed or moved, which no
  event reports (source: research/inotify-o-path.md), and says when the
  file has no name left. Moved's path is where the file is at the time of
  the report. A path, given or in Moved, is only ever one at which the
  watched file (its device and inode) is found; whenever the watched file
  can't be found at the path the system names while it still has a name,
  such as when the name the watch knows is gone while another hard link
  keeps the file, the watcher gives the last path it gave (Assumptions),
  never a name the system marks deleted, and reports no Moved for that
  event, the next event or path request giving the path.

### Documents follow their files

- **R8:** Each document with a file is watched from its open or its save
  to a new file; an untitled document isn't. When the watch can't be made,
  the document is untracked, and nothing is shown. When the watch's result
  says the file changed (R3), the document acts at once as on Changed
  (R14).
- **R9:** On Moved, the document's path becomes the new path, its title
  becomes the new path's display name (keeping ` — Edited` while edited),
  and its Save window starts in the new folder when it is below the home
  folder, else as text-editor's Save window starts. Edited stays as it was.
- **R10:** A rename of a folder above the file comes as no event, and
  changes no title (the file's name is the same). The document asks the
  watcher for the file's current path (R7) before each Save (Save changes'
  Save on close and quit included), each Save As window, each Reload's
  read (R15) and each write of the recent documents (R26), and takes it as R9 does when it differs;
  Save writes to that path, Reload reads it, and a file at an old path is
  never written.
  When the path request says the file has no name left, the document is
  as R11 says (a Reload then reads nothing), and when the current path is below
  `/users/user/library/trash/`, as R13 says. Acceptance: open `/users/user/documents/a.txt`, rename it to
  `b.txt` in Files, edit, Save: the window is titled `b.txt`, `b.txt`
  holds the edit and no `a.txt` is made; likewise, rename `documents/x/`
  to `documents/y/` above an open `x/c.txt`, edit, Save: `y/c.txt` holds
  the edit and no `x/` is made; and trash `documents/x/` in Files above an
  open `x/c.txt`, edit, Save: the Save window shows, nothing is written
  below the Trash, and `c.txt`'s recent entry drops.
- **R11:** On Deleted (the file removed, or moved to another file system,
  which is a copy and then a removal), the document stays open with its content and title,
  becomes edited (title ends ` — Edited`), and is untracked; its Save acts
  as Save As, the Save window suggesting the file's last name in its last
  folder when that folder exists and is below the home folder but not the
  Trash, else as text-editor's Save window
  starts. Closing it shows Save changes.
- **R12:** The document's own saves, Save and Save As, never report Moved,
  Deleted or Changed; after each, the watch follows the file saved.
- **R13:** A document whose file is moved into the Trash (below
  `/users/user/library/trash/`) is as R11 says, not R9 (user,
  2026-12-25): Save asks where, never writing into the Trash.

### Changed by another process

- **R14:** On Changed, the Changed alert ([Alerts](#alerts)) shows for the
  document, edited or not; the document never reloads without the
  alert's Reload (user, 2026-12-25).
- **R15:** Reload is one undo step (user, 2026-12-25). At the press, the
  framework first ends any edit open in the window (`Settle`, as Save
  does); when that gives false, the reload is dropped and the document is
  as after Keep As-Is (R16). It then keeps a snapshot of the document's content in memory (its
  `Write`), reads the file now at the document's path as an open does and
  gives the bytes to the same open document's `Read` (R33), in the same
  window. On success it pushes one step named `Reload` on the document's
  undo stack, above the earlier edits, and the document isn't edited (the
  clean mark at that step). Undo Reload gives the snapshot to `Read`: the
  content is exactly as before, the earlier edits still undoable, and the
  document edited. Redo Reload gives `Read` the bytes the Reload read,
  kept with the step. A read or `Read` that fails shows the alert that
  failure shows on an open (text-editor's Alerts), pushes no step, and
  the document keeps its content and undo stack, edited. A refusal that
  comes after `Read` returned (R33), which only the worker's want of
  memory gives (R40), takes the `Reload` step and the clean
  mark back, the `Reload` step removed wherever it is on the stack, the
  steps above it staying (with no `Reload` step, R34, only the edited state
  is restored), the document keeping its content, edited, and
  shows No memory. An Undo or Redo of Reload whose `Read` fails at the
  call leaves the content as it was and the step where it was, as the Edit
  menu drops an error, when it comes through the framework: the Edit
  items, Super+Z, or `Document`'s own `Undo` and `Redo`; an app calling
  its undo stack's `Undo` or `Redo` itself gets the step moved across, and
  `document.h` says so. One refused later leaves the content as R40 puts
  it back, and the step goes back where it was while it is still the
  latest step undone or redone, and is otherwise gone.
- **R33:** A document's `Read` works on an open document, not only before
  its `Show`: on an open document it replaces the content its window shows,
  the window keeping its place, size and keyboard focus, and a `Read` that
  fails leaves the shown content as it was. It pushes no step on the
  document's undo stack and leaves the steps already on it applicable once
  the content they were made on is back (fields' and areas' through R40). When
  the window refuses the content after `Read` returned, as a text area's
  set does when the worker can't hold it (R40), the app reports it to the
  framework, which treats it as a failed `Read` (R15); how is the
  design's, with no class layout or virtual change. A refusal counts as
  the reload's only until the app tells the framework the window holds
  what `Read` gave. Once the window has held its content, a refusal at any
  other time, such as of a change the toolkit put back (R40), shows No
  memory and the window stays, its content as the toolkit left it; before
  the window first holds its content, it closes as on master. Spreadsheet's
  grid never refuses a reload's cells for good: it keeps refused cells and
  sends them again with the next cell sets (spreadsheet R49), so after
  its window first holds its content Spreadsheet reports no refusal and a
  reload there is never taken back. Where the caret,
  selection and scroll go is the app's; Text Editor and Spreadsheet put
  them as an open does. `document.h` and the framework's docs say so
  (ADR 0016, R37).
- **R37:** A new decision record, amending ADR 0016's stable-ABI promise
  for this one case, gives the user's 2026-12-25 choice, `Read`'s old
  contract (staging for `Show`) and new one (R33), the call telling the
  framework the window holds what was set and that only a refusal before
  it is the reload's, later ones showing No memory and keeping the window,
  and Q2's fallback for an app whose `Read` only stages. ADR 0016's Status line gains
  `amended by <its number>`, and the record opens `Amends 0016.`, as ADR
  0035 does.
- **R38:** Removed: the worker no longer holds text history (R39), so no
  set that keeps it is needed (user, 2026-12-25).
- **R34:** When the snapshot's memory can't be had as the Changed alert
  shows, the alert says the reload can't be undone ([Alerts](#alerts)).
  The snapshot and the copy of the bytes read kept with the step are held
  in the undo stack's memory (ADR 0034). When either can't be had at the
  press, or the `Reload` step can't be pushed
  for want of memory, the reload still goes ahead, no step is pushed and
  the undo stack is emptied, the document not edited. The steps a stack
  keeps are bound as R47 says.
- **R47:** Each document's undo stack keeps, by the app framework's
  default, at most 100 steps and at most 250 MiB of the memory held
  through the stack's memory port (ADR 0034), a `Reload` step's
  snapshot and copy included (user, 2026-12-25). That memory is all the
  port holds: its undo and redo steps', its own room for the next step,
  and what is reserved there for a step not yet pushed, such as a
  snapshot while the Changed alert shows; memory a step holds elsewhere
  isn't counted. When a new step, or a step growing by a merge
  (toolkit-parts R46), would pass either limit, the oldest undo steps
  drop first, only as many as it needs to fit, never a redo step; the
  newest step is always kept, everything older dropping, when it alone
  passes the byte limit. Nothing drops as memory is reserved, nor at an
  Undo or Redo, whose steps were already held. An app may change or
  remove both on a document's stack, and read the bytes held: the count
  through the undo library's existing limit (1 to 1,000, or none), the
  bytes through a new byte limit beside it (any number of bytes, or
  none), so an app with large steps, such as an image editor's, picks its
  own. Dropping a step below the clean mark loses the clean mark, as the
  count limit does now. The defaults are set by `Document`'s constructor,
  so a limit the app's own constructor sets stays, and the controller sets
  neither when it binds the document.
- **R35:** The Changed alert is one of a document window's alerts, at most
  one at a time (text-editor's Alerts): Changed while any other alert of
  the document window, or its Save window, is shown waits, and
  the Changed alert shows once that window closes and no other of them
  follows, once however many Changed came. A save of the document that
  succeeds meanwhile, or one in progress as Changed comes, drops the
  waiting alert (the file then holds the document); Deleted drops it and
  acts as R11. A Changed that comes after Reload's press but before its
  read starts is dropped, that read taking the new bytes (R17).
- **R16:** Keep As-Is closes the alert; the document becomes edited and
  keeps its content, and its next Save writes it over the file without
  asking.
- **R17:** At most one Changed alert per document: Changed while it shows
  adds none, and Reload reads the file as it is at the press. Deleted
  while it shows closes it as Keep As-Is and then acts as R11.
- **R18:** While a Changed alert shows, the document window acts as
  text-editor's Save and Open windows section says of a document's alert:
  it edits and scrolls, and Save, Save As…, Close Window, its close button
  and Super+W raise the alert. A quit closes it as Keep As-Is, then
  goes on as text-editor R28 says.

### Text editing in the app

- **R39:** Each field and text area is edited in the app by the toolkit,
  as macOS's text views edit in the app's process (user, 2026-12-25): the
  toolkit holds its text, caret and selection, applies each key and press
  to it, and keeps its undo steps (R40). The rules of toolkit-demo R28 to
  R33, text-editor R2 to R8 and R42 to R45, its Text keys and Area keys,
  hold unchanged but where this section says. The scene worker draws what
  the toolkit sends and forwards keys and presses ([Text
  protocol](#text-protocol)); it applies nothing to text and keeps no undo
  steps. Accepted costs (user, 2026-12-25): each key is drawn only once
  the app has handled it, and while the app is busy or hung its fields and
  areas take no typing, press or undo until it handles them (R46). The
  same holds for the spreadsheet grid (user, 2026-12-25): its open and
  pending edit (spreadsheet R20) are fields under this rule, and its cell
  selection and the keys and presses that move or extend it (spreadsheet
  R16, R19, R22) are applied by the toolkit, which sends the selection to
  draw; a hung Spreadsheet doesn't move between cells, as on macOS. For
  fields, text areas and the grid, the worker edits nothing and keeps no
  state of its own but what drawing needs: scroll places, the caret's
  blink, hover and pressed looks, which are how input looks, not what it
  changes. Press counts, of a field, an area and a grid, are the toolkit's,
  from the presses' event times (ADR 0039). Keyboard focus, Tab order and the
  other controls the worker changes without the app stay the worker's in
  this task (Out of scope).
  Now: controls-state-in-app-part-1 R1: the state of switches, checkboxes,
  radio groups and dividers is the app's too; keyboard focus and Tab order
  stay the worker's.
- **R40:** The toolkit keeps the undo steps in the app:
  - A field or text area that joins a stack (toolkit-parts R51) registers
    steps named `Typing` in that stack, each a step of its own, never
    grouped with the turn's other registrations nor paused, as
    toolkit-parts R44 says. Their undo and redo change the text, caret and
    selection in the app at once, each an edit as text-editor R8 says. A
    field or text area kept out of every stack has a stack of its own, held
    for it by the toolkit, keeping at most 100 steps as on master
    (text-editor R8, R44), so a toolkit-only app such as Files keeps text
    undo.
  - Printable insertions typed one after another at the caret, with no
    other key, press or pause of 1 second between by the keys' event times
    (the `key` time of the [Text protocol](#text-protocol)), make one step (text-editor R8), so a busy app catching
    up makes the same steps as an idle one; a run ends where growing it
    would take the stack past its byte limit (250 MiB by default, or what
    the app set with `SetByteLimit`; with none set it never ends for size),
    the key that would pass it starting the next step, after which the
    oldest steps go as R47 says, so no one step outgrows the limit; a run also ends at every
    message toolkit-parts R51 lists as ending it, at a save, and at a step
    the app registers of its own. A text field's steps drop when keyboard
    focus leaves it.
  - Super+Z and Super+Shift+Z on a focused field or area are keys like any
    other, handled in order with the app's other messages, and act on its
    stack.
  - A joined area's own limit of 100 steps goes; its steps are kept as
    its stack's limit says.
  - The app setting a field's text, or removing it, drops its steps, as on
    master (toolkit-parts R51). Setting an area's text leaves its steps on
    the stack, so Undo Reload (R15) finds them applicable again. An edit
    whose step the stack can't hold for want of memory is still made; the
    field's or area's older steps drop and the stack loses its clean mark.
  - A set or change of an area's text the worker can't hold for want of
    memory changes nothing there; the worker ignores the area's changes
    sent after it until the toolkit has heard of it. The toolkit then puts
    the area's text, caret and selection back to what the worker holds,
    drops every Typing step made on the area since, and calls `OnRefused`
    with `kNoMemory`, as on master; `kStale` is no longer given.
  - Acceptance: in Text Editor type `a`, then `b` after a pause of over 1
    second, Reload a file holding `xyz`, Undo Reload: the window reads
    `ab`; Undo: it reads `a`; Undo: it is empty. Every field of Files
    that undoes typing on master still does, joined or kept out as on
    master; in Files' rename field, which the app fills with the name as
    it opens, Super+Z before any typing changes nothing.
- **R44:** The toolkit places the caret by the layout the worker draws:
  for Up, Down, Page Up, Page Down, the ends of a visual line, a press and
  a drag, the caret goes where text-editor's and toolkit-demo's rules put
  it over the text as the worker draws it, at the width and height the
  worker last told the app. A key decided while a newer width is on its
  way lands where the older one put it, and is drawn there. Acceptance:
  for the texts of the worker's layout tests on master (wrapping, both
  directions, tabs, controls, fallback faces, long paragraphs), the
  boundary the toolkit gives each press point and each Up and Down equals
  the one the worker's drawn layout gives, at scales 1 and 2.
- **R45:** Without the app, the worker draws each field's and area's
  caret and selection where the toolkit last put them (toolkit-demo R28,
  R29), blinking the caret as R28 says, its 10-second rule counting the
  window's events as they reach the worker; scrolls a field sideways and
  an area as toolkit-demo R33 and text-editor R7 say, to show the caret
  each time the toolkit moves it; scrolls an area by wheel, finger and
  scroll bar, and every 50 ms while a drag's pointer is held above or
  below it (text-editor R6), telling the toolkit its new place; counts
  presses (toolkit-demo R32, text-editor R6); scrolls a grid the least it
  must to show the selected cell each time the toolkit moves the
  selection (spreadsheet R17), and by wheel, finger and scroll bar; and
  keeps keyboard focus, Tab order, the focus ring and the pointer's shape.
  So a hung app's areas and grids still scroll and its caret still blinks.
- **R46:** Keys to a focused field, area or grid, and presses, drags and
  releases on one, reach the app in order with its other messages. While
  the connection can't take them, the worker keeps up to 1,024 of them, as
  macOS's window server queues a busy app's events, dropping each later
  one; drags in a row between a press and its release are kept as the
  newest alone, as macOS coalesces mouse drags. Once it can, they are
  sent in order, and the toolkit applies them as typed (user,
  2026-12-25). This one bound holds for a grid's input too, replacing
  spreadsheet R34's 4,096 grid events, which go with `grid-event`.
  Now: canvas-slider R3, R10: a slider's presses, releases, drags and keys, and
  a pointer area's presses and releases, count in the 1,024; a pointer area's
  drags are counted apart, up to 1,024. The release of a press sent or kept is
  always kept, even past the 1,024.
  Now: controls-state-in-app-part-1 R8, R17: clicks on flip controls count in
  the 1,024, none merged, and a divider's presses, drags and releases are kept
  as a slider's are.
- **R41:** A new decision record amends ADR 0034, replacing its "Text
  history stays in the worker" paragraph and the 0025 consequences it
  carries about Typing steps: text editing and its history live in the
  app, the worker drawing (R39, R40, R44 to R46). It names 0025's rejected
  option "Text history in the app" as now chosen and widened to editing,
  with R39's costs, and amends ADR 0018 where it says the worker edits,
  selects and moves between cells while the app hangs. The record opens `Amends 0018 and 0034.`,
  and ADRs 0018 and 0034 gain a `Status: amended by <its number>` line,
  0034's above its `Supersedes` line, as ADR 0026 has.

### Open Recent

- **R19:** The app framework's `File` menu gains Open Recent after
  `Open…`, a submenu listing the app's recent documents, newest first,
  then a separator and `Clear Menu`, as [File menu](#file-menu) says. The
  recent documents are the app framework's, so every app on its
  `DocumentController`, a third-party app's included, gains R19 to R27
  with no code of its own.
- **R20:** A document's path is put first in the recent documents, and
  any older entry of the same path dropped, when it opens from a file
  (Open…, an `open`, Open Recent, the app's start) and when Save As or a
  first save gives it a new file. Untitled documents, and paths that aren't
  valid UTF-8, never enter. At most
  10 are kept: an 11th drops the oldest.
- **R21:** On Moved (R9) of an open document, its entry's path becomes the
  new path, in place, and any other entry of the new path drops; a new
  path that isn't valid UTF-8 drops the entry; on Deleted (R11), its entry
  drops.
- **R22:** Each entry's item reads the path's display name; when two
  entries share a display name, each reads `<name> — <folder>`, `<folder>`
  the display name of its parent folder. An item's text over 64 bytes is
  cut at a character boundary to at most 61 bytes and ends `…`.
- **R23:** Picking an entry opens its path as text-editor R22 says (an
  open document's window is raised). When nothing is at the path, the Open
  failed alert shows (`No such file or directory`) and the entry drops;
  another failure keeps it.
- **R24:** At the controller's `Start` and before each change it writes,
  every entry whose path names nothing drops.
- **R25:** `Clear Menu` empties the list; it is disabled while the list is
  empty.
- **R26:** The list is kept in the app's state folder as [Recent file](#recent-file)
  says, read at `Start` and written whole after each change, so a failure
  leaves the old file; the app alone writes it. A missing, unreadable,
  invalid or over-64-KiB file reads as an empty list and is replaced at the
  next change; a write failure shows nothing and the list stays in memory.
- **R27:** The state folder is
  `/users/user/library/state/editions/<edition-id>/<app id>/`: the
  built-in user's; the edition id the last `solibre.edition=` of
  `/virtual/processes/cmdline`, as About Solibre reads it; the app id the
  manifest's, as the display's `environment` gives it. Missing folders on
  that path are made, mode 0700. With no app id (no bundle started the
  app), an app id holding `/` or starting with `.`, or an edition id that isn't 1 to 64 bytes of `a` to `z`, `0` to `9`
  and `-` (`EditionOf` gives an empty one when there is none), the list is
  kept in memory for the run.

### Apps, toolkit and desktop

- **R28:** Text Editor and Spreadsheet gain R8 to R27 with no change to
  their sources but their documents' `Read`, which today only stages
  content for `Show` and changes to meet R33, and the report that the
  window holds what was set (R33); their behavior otherwise is unchanged, and every existing
  test passes unchanged except where R19's new item is seen or a test
  drives the worker's editing, which R39 moves to the toolkit. Each render
  or smoke reference retaken names its cause in a change log row.
- **R29:** The toolkit's menu-bar menus (`menu.h`) gain a submenu item,
  whose submenu holds items and separators, and the removal of one item,
  separator or submenu item, its later entries moving up; the desktop's
  menu bar draws and opens submenus without the app, as it draws menus
  now, through the [Menu protocol](#menu-protocol). Submenus nest one
  level only. A submenu offers no call to add a submenu item (its
  `menu.h` comment says so), and removing an entry that isn't there gives
  `Error::kOutOfRange` and changes nothing. Pop-up
  menus gain no submenus.
- **R42:** A menu-bar menu, a submenu and a pop-up menu each hold any
  number of items and separators, bound only by memory, as macOS sets no
  count (user, 2026-12-25); the 32-item limits of desktop's Limits and App
  interface, toolkit-parts R24, R26 and Limits, and toolkit-showcase's
  `Select` options go. An entry the toolkit can't hold for want of memory
  gives `Error::kNoMemory` and changes nothing; a menu a worker or the
  desktop can't hold for want of memory keeps the entries it last showed,
  and the display core holds no menu's entries, so no menu's length
  bears on its memory (gui.md's Bounded core). For a desktop whose
  connection is full, the desktop's worker keeps at most 1,024 messages
  of the focused set (`focused-app`, `focused-menu`, `focused-menu-items`,
  `focused-menu-items-end`, `focused-menus-end`); a set that passes that
  is dropped whole, and so are the rest of its messages, even when the
  connection could take them at once, until the next `focused-app`. Once the
  connection has taken all that is kept, the worker sends the core
  `menus-dropped` (worker interface 11), and the core asks the focused
  app's worker for its menus again with `send-menus`, so the whole set
  comes again, from its `focused-app`; until then the desktop shows the
  entries it last had. This bounds the backlog for a connection that is
  full, not a menu's length (ADR 0041): the set is asked for again once
  the connection has room. A pop-up menu still needs at least 1 item, an empty one
  giving `Error::kOutOfRange` as toolkit-parts R24 says. Each list of
  entries crosses the protocol in batches (Menu protocol), so no
  message's size limits its length.
- **R43:** A menu-bar menu, a submenu or a pop-up menu taller than its room
  on screen scrolls, as macOS's do (user, 2026-12-25). Its room runs from
  its top, kept as desktop's Menus, R36 and toolkit-parts R24 place it,
  down to the screen's bottom edge, a menu-bar menu's top staying at 28;
  it is as tall as its room. While items lie below the shown ones, a row 24
  high at its bottom shows `▼`, centered, in `menu.text`; while items lie
  above, a like row at its top shows `▲`. While the pointer rests on an
  arrow row, the items move one item's height toward it every 50 ms until
  the last or first item shows whole, when that row goes. A wheel or finger
  scroll over the menu moves its items by the scroll's amount, kept within
  its ends. An arrow row picks nothing, hovers nothing and closes nothing;
  a menu opens scrolled to its top, and a submenu's top (R36) is level with
  its item's top as shown. Keyboard scrolling stays deferred with
  keyboard navigation.
- **R36:** In the menu bar, a submenu item is drawn as an item, its title
  at the left and `›` at the right in its shortcut's place and colors
  (`menu.shortcut`, `.hover`, `.disabled`), with no shortcut; a disabled
  one is drawn as a disabled item and opens nothing. The pointer coming
  onto an enabled submenu item opens its submenu at once, closing any other
  submenu; the pointer coming onto another item or separator of the same
  menu closes it; a click on the submenu item opens it if closed and picks
  nothing, the menu staying open. The submenu, drawn as desktop's Menus
  section draws a menu, has its top item's top level with
  the submenu item's top and its left at the menu's right edge, or, with
  no room there, its right at the menu's left edge, moved up to stay on
  screen. A pick in it acts as desktop R27 and closes both; whatever
  closes the menu (desktop R26) closes its submenu too. A `set-menu` that
  changes the open menu closes it and its submenu as Escape does.
  Keyboard navigation of submenus stays deferred, as gui.md says of menus.
- **R30:** A how-to in the file-operations library's docs shows an app
  wiring the watcher without the app framework: making it, putting its
  descriptor on the loop with `Application::Watch`, and handling each
  report. Its reference and explanation cover R1 to R7; the app
  framework's docs cover R8 to R27, R33 to R35 and R47's defaults, the
  undo library's reference and how-to R47's byte limit, what it counts
  (step data allocated through `StandIns().Memory()`, which is no longer
  the port the stack was given), and a failing reversal that keeps its
  step (it registers a twin of itself and returns `kChanged`, its owner
  calling `StandIns::Restore` once `Undo` or `Redo` returns), the toolkit's
  reference and explanation R29, R39, R40, R42 to R46, and the desktop's
  and display service's references R36, R42, R43, R45 and R46.
- **R31:** `docs/architecture/gui.md`'s Deferred list drops "reloading a
  file changed on disk" and "submenus", and its "the rest of `library` waits for accounts" says
  documents apps keep state in `library/state`; "submenus" stays deferred
  for pop-up menus; its Protocol line gives the versions the [Menu
  protocol](#menu-protocol) and [Text protocol](#text-protocol) bring; its
  Text editing paragraph moves from the worker's behaviors to the
  toolkit's, saying the worker draws the caret and selection and scrolls
  (R39, R45), and its text-editor task row drops "in the worker". gui.md
  is changed first, before the code (its own rule): its GUI first goal
  says a busy or hung app's fields, text areas and grids take no typing
  until it handles the keys, which wait for it in order, as on macOS
  (R39, R46), in place of "a field still takes typing"; its Layers table
  says the toolkit edits text and lays it out to place the caret, and the
  scene workers draw it; and "Layout runs in the worker" adds that the
  toolkit lays out text too, with the worker's code, to edit it (R44);
  its Not responding bullet drops editing from what goes on in a marked
  window, and its Full control bullet offers only a raw surface, every
  text model now being the app's (R39).
  These gain `Now: file-tracking Rn` lines
  and change log rows: desktop's Limits, App interface (`set-menu`,
  `focused-menu`, `create-window`) and Menus, toolkit-parts R24, R26, its
  Limits and its `open-pop-up` row, and toolkit-showcase's `Select`
  options (R42, R43); text-editor R20, R21, R24, R25, the File menu, Save
  and Open windows (R9, R11) and Alerts (R35) sections, and spreadsheet
  R52; desktop's Out of scope, R22, R26, R27, Menus and App interface (R29,
  R36); scene-workers' Interfaces and messages (the versions);
  app-framework's requirement giving `Document`'s members (R33, naming
  R37's record); text-editor's Summary, R5, R8 to R12, R43, R44, its
  Limits' pending edits, Q3 (Q5), its App interface rows and Toolkit API
  `TextArea` row; toolkit-demo R28 to R35 and R49 (who applies keys, R39,
  R45), its Scene nodes and App interface (`seen`, `edited`, `joins-undo`);
  toolkit-parts R44, R47, R49 to R52, R60 and its App interface rows;
  app-framework R5 (Typing steps no longer stand-ins for worker steps);
  scene-workers R6's Now lines, its rule keeping only the newest `edited`
  and spreadsheet R34's grid events giving way to R46's 1,024 inputs;
  spreadsheet R16, R17, R19, R20, R22, R34, its App interface rows
  (`select-cell`, `open-edit`, `end-edit`, `grid-event`), its Toolkit API
  `Grid` row (`Select`, `Selected`, `OnSelected`, `OpenEdit`: no race with
  the worker's moves, every move now the toolkit's) and its assumptions on
  the pending edit and the edit field (R39); desktop's Summary and task
  row saying the worker edits; and the display service's, toolkit's and
  undo library's docs where they say the worker edits text or keeps its
  history (R39 to R41, R44 to R46).
- **R32:** The native tests cover R1 to R29, R33 to R36, R39, R40, R42 to R47 with fakes and name `Covers:
  file-tracking Rn`; integration tests run the system watcher on real files
  in a temporary folder for R2 to R7.

## Interfaces

### File watcher API

Names are the design's. Operations: make a watcher (or an error number);
its descriptor; watch `(path, identity, key)` giving whether the file now
at the path is still that identity (R3), or an error number; follow `(key, path)` after the caller's save; the current path
of `(key)`, or that it has none (R7); end `(key)`; read
the waiting reports, each `{key, kind}` with kind Moved (new path),
Deleted or Changed. It reports with the library's own types
(`fileoperations::Identity`), never an app framework type, and takes no
nullable pointer (ADR 0023).

### Framework and toolkit names

Authors gain, with the design's names and only as additions (Q2): a
`DocumentController` constructor taking a file watcher and a recent
store; a recent store header; the app's id from `Application`; a
`Document` call telling the framework the window holds what was set
(R33); a text area handler run when the worker holds the text set,
as the grid's `OnHeld` is; an undo stack byte limit beside its
count limit, with the bytes the stack holds (R47); `StandIns::Restore`
with named step-key owner ranges (R15, R30); `StandIns::Fits(bytes)`,
whether that many bytes more allocated through the stack's memory keep it
within its byte limit (always, with none set), which the toolkit asks for
the room a typing run's text would take, doubling included (R40); and the
memory library's `GrowthBytes(count)` on `FallibleVector` and
`FallibleText`, what a reserve would take from the port (R40). One existing call changes what
it returns: `StandIns().Memory()` gives a counting port over the port the
stack was given, allocating through it as before, so what is allocated
there counts toward the byte limit (R47).

### File menu

`New` (Super+N), `Open…` (Super+O), `Open Recent` (a submenu item), a
separator, `Close Window`, `Save` (Super+S), `Save As…` (Super+Shift+S).
The Open Recent submenu holds up to 10 entries (R22), a separator, and
`Clear Menu`; with no entries, only `Clear Menu`, disabled, and no
separator. No entry has a shortcut.

### Menu protocol

The `app` interface goes to version 10 and `worker` to version 9; if
toolkit-polish, which takes those numbers too, merges first, this task
takes the next ones, app 11 and worker 10, with a change log row (user,
2026-12-25), and so throughout this spec. A list of menu entries, those
of `set-menu`, `focused-menu`, a `menu` window and `open-pop-up`, no
longer rides inside one message: it is sent as a begin naming the list
and its count (from 0, bound by memory alone, R42), its entries in batches each within the
interface's message size, and an end, in one transaction, and a list
whose batches don't add up to its count is a protocol error; message names
are the design's. Entries gain a third kind beside an item and a
separator: a submenu item, with `title` (1 to 64 bytes of display text)
and `enabled`, whose submenu's entries follow as a list of their own,
items and separators only; a submenu item inside a submenu, or in a
pop-up, is a protocol error. Its items' ids share the menu's id space, so
`picked` and `pick` carry them unchanged. The worker opens and
closes a submenu without the app; the design says whether it is its menu
window's child or one more `menu` window, the desktop's `menu` limit
rising by one if needed. The versions' other messages stay, but for the
[Text protocol](#text-protocol)'s.

### Text protocol

On the same versions (`app` 12, `worker` 11), for R39, R40 and R44 to
R46; message and field names are the design's where not given:

- **Gone:** `edited`, `area-edited`, `submitted`, `undo-text`, `text-break`,
  `text-step` and `undo-asked`; the worker's edit serials and every `seen`
  (`set-field`, `set-area-text`, text-editor R9, R10, toolkit-demo R35),
  so the worker never refuses the app's text as stale; `area-refused`'s
  `stale`; the scene property `joins-undo`; and the worker's bounded list
  of text steps.
- **To the app:** keys to a focused field or area come as `key`, which
  gains the event's time in milliseconds; presses, drags and releases on a
  field or area come as one message naming its node, the point as the
  pressed line's paragraph (the byte where it starts) and the x and y
  within that paragraph, a press count of 1 (the toolkit counts double and
  triple presses by the times), the modifiers and the time; a
  field's or area's gain and loss of keyboard focus come
  in order with its keys (R40); each field's and area's shown width and
  height, and an area's scroll place as its top shown paragraph and the y
  within it, come when they change, the newest
  only. No position crosses as a y in the whole text, which each side
  estimates for paragraphs it hasn't laid out (the spike found 34 percent
  of such presses placed wrong). What the
  toolkit needs to lay text out as the worker draws it (R44), such as the
  theme, its fonts and the scale, the worker sends as the app joins and on
  each change.
- **To the worker:** a field's change carries its whole text (at most
  1,024 bytes), caret and selection; an area's carries a range of the text
  as the worker holds it, the range's replacement (inline within the
  message's room, else in a sealed `memfd`), and the caret and selection;
  a move of the caret or selection alone carries no text. Each asks the
  worker to scroll the caret into view (R45). A whole text is still set
  by `set-area-text`. The worker answers an area's set as now (`area-set`,
  or `area-refused` `memory`), and a change it can't hold with
  `area-refused` `memory` (R40).
- **Grid:** keys to a focused grid come as `key`; presses, drags and
  releases on a grid come as one message naming the grid and the cell
  under the point (row and column, or none past the last), the press
  count, the modifiers and the time. `grid-event` goes; `select-cell`,
  `open-edit` and `end-edit` lose their serials and carry what to draw
  (the selection, the pending text, the open edit's field), and each
  `select-cell` asks the worker to scroll the selected cell into view
  (R45). The open edit's field changes as a field's do.
  Now: grid-cell-editor R2, R16: the open edit's field is the grid's own cell
  editor or its linked field (the formula bar), `open-edit` carrying an
  `EditPlace` in the toolkit; the wire is unchanged.
- No message's size grows with an area's text outside the range a change
  replaced.

### Alerts

`<text>` is `“<name>” was modified elsewhere and has diverged from this
version. Reload it?`. Buttons in order, the last the default unless
said; with no default, Enter does nothing.

| Alert | Text | Buttons |
| --- | --- | --- |
| Changed, not edited | `<text>` | Keep As-Is (cancel), Reload (default) |
| Changed, edited | `<text>` then ` You can undo the reload.` | Keep As-Is (cancel), Reload (default) |
| Changed, not edited, no undo (R34) | `<text>` then ` The reload can't be undone.` | Keep As-Is (cancel), Reload (default) |
| Changed, edited, no undo (R34) | `<text>` then ` Reloading discards your changes and can't be undone.` | Keep As-Is (cancel), Reload (destructive), no default |

### Recent file

`recent.kdl` in the state folder, mode 0600, UTF-8 KDL: one `document`
node per entry, newest first, its one argument the absolute path as a KDL
string, such as `document "/users/user/documents/notes.txt"`. Reading
skips a node that isn't that shape or whose path isn't absolute, and keeps
the first 10.

## Quality requirements

- **Q1:** A rename, deletion or change by another process shows in the
  document (title, edited or alert) within 1 second while the app's loop
  is idle.
- **Q2:** An app built against master 3d59f0d4's app framework,
  file-operations, toolkit and undo headers runs against the new libraries unchanged: no
  exported name is removed or changes meaning, and no public class or
  struct changes layout, unless a decision record says why under ADR 0016.
  The one change of meaning is R33's `Read` contract (user, 2026-12-25),
  recorded by R37's decision record: an
  app whose `Read` only stages content still runs, but its window shows
  no change on Reload, Undo Reload or Redo Reload until it meets R33.
- **Q3:** A watched document holds at most one descriptor beyond what it
  holds on master, and the app one more for the watcher.
- **Q4:** `scripts/check` and the full `scripts/audit` pass with no floor or
  limit lowered; every new or changed file passes its guide's linters;
  `make smoke-test` passes.
- **Q5:** text-editor Q3's measurement runs the toolkit and the worker
  together over the `app` interface, and its targets hold with the app in
  the loop: the first frame within 100 ms of `SetText`'s call; each of
  the 200 keys and the Super+Down and Super+Up, from the key's arrival at
  the worker to the frame showing it, the toolkit's handling included,
  with a p95 of at most 33.0 ms; and the toolkit's handling of each
  (applying it, making or merging its step, sending its change) with a p95
  of at most 1.0 ms. 200 keys at the end of a field holding 1,000 bytes,
  alternating a printable key and Backspace so the field stays within its
  1,024 bytes, arrival to frame, have a p95 of at most 16.7 ms.
  text-editor R45's
  counts hold for the toolkit's layout and shaping too. Each figure is
  printed, and a higher one fails; beside each p95, the first key's figure
  and the maximum are printed, and so is a key typed after the caret moves
  into a long paragraph neither side has laid out.
  Now: steadier-speed-checks R5, R9, R10: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10.

## Constraints

- C++23 on musl, Clang 18, no exceptions or RTTI, errors as
  `std::expected`; no new third-party library (the toolkit may use the
  text libraries the display service already builds, each such private
  library's manifest adding the toolkit to its `linkers`, as ADR 0016
  asks); vendor sources untouched.
- Layering (brief, user 2026-12-24): the watcher in file-operations, which
  names no app framework or toolkit header; the app framework uses it;
  Open Recent in the framework's `File` menu; recent documents are each
  app's own state. ADRs 0016 (as R37's record amends it), 0023, 0034 (as
  R41's record amends it) and 0035 hold.
- The watcher uses inotify, as the config service's watcher does
  (`services/org.solibre.config/service/sys/watcher.cc`) (user,
  2026-12-25); fanotify only if a requirement needs it.
- The toolkit-polish vibe runs in parallel and changes toolkit widgets,
  `text_area.cc` and `text_area.h` included (a caret API and an
  `area-caret` report), the pop-up menu and menu items; toolkit changes
  are kept to what R29, R39, R40 and R42 to R46 need, and whichever task
  merges second brings the other's text area changes onto R39's model.
- American spelling; each bundle's docs in its `docs/`.

## Assumptions

- 10 recent documents, as macOS's default ("about 10" in the brief).
- KDL for the recent file: the project's format, whose parser the
  file-operations library already carries for Trash records.
- The app id comes from the `environment`'s About values (`AboutValues::id`,
  empty when no bundle started the app), so apps pass nothing.
- The edition id is read by the service kit's `kit::EditionOf`, the one
  reader the desktop's About Solibre also uses
  (`services/org.solibre.desktop/sys/system_info.cc`); the user is the
  built-in user until accounts come.
- No alert on Deleted: macOS shows none until Save.
- A joined text area's own limit of 100 steps goes, its steps kept as its
  stack's limit says (R40) (user accepted, 2026-12-25).
- Dead keys and compose, which nothing handles on master (the core's
  keymap gives each key's own text), stay where they would go, in the
  core's keymap ahead of the worker, so the toolkit gets their result as a
  `key`'s text; this task adds neither.
- Deleted and Changed are decided when the watcher reads the event, by the
  link count and the file at the last path then, with no grace period, as
  inotify gives no more: a process that removes the file and then writes
  a new one at its path (no rename) gives Deleted when the read comes
  between, and Changed when it comes after; either way the document is
  untracked or follows the new file. A removal of the document's own
  name while another hard link to the file remains reports nothing (R2);
  the document keeps its path, and its Save writes a new file there (R12).
- Two entries with the same display name and the same parent folder's
  name (`/a/x/n.txt`, `/b/x/n.txt`) read the same in Open Recent, as
  macOS's do.
- A recent entry is keyed by path alone; an entry whose file was renamed
  while not open drops at R24.
- Not reported, as inotify doesn't report them (source:
  research/inotify-o-path.md): writes through a shared memory map; and
  file systems other than the generic VFS path (network, FUSE) may differ.
  A safe save by another process with `renameat2(RENAME_EXCHANGE)` moves
  the file to that process's temporary name, so it reads as Moved and then,
  when that name is removed, Deleted.
- The research note read the 7.3.3 source and didn't run it; R32's
  integration tests confirm R2's cases on the real kernel.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-25 | R3, R4, R8, File watcher API | A change a watch call finds comes in the call's own result, not as a queued report; the descriptor is readable only for reports the system made; the framework acts on it at once | design open question 1; user: as macOS (`NSFilePresenter` callbacks, `NSDocument`'s own check) |
| 2026-12-25 | R29, R42, R31, Menu protocol, Scope | No 32-item cap on menus, submenus and pop-up menus, only a memory bound of 4,096; entry lists sent in batches between a begin and an end | design open question 2: a submenu inline overflowed the worker interface's 8,192-byte messages; user: as macOS, no cap |
| 2026-12-25 | R43, R30, R32 | Menus, submenus and pop-up menus taller than the screen scroll, with macOS's arrow rows and wheel scrolling | user, 2026-12-25 |
| 2026-12-25 | Menu protocol | Whichever of this task and toolkit-polish merges second takes the next versions | design open question 3; user, 2026-12-25 |
| 2026-12-25 | Summary, Scope, R39, R40, R44, R45, Text protocol | Text editing moves from the scene worker to the toolkit in the app, as macOS's text views: the app holds text, caret and selection, applies keys and presses and keeps the steps; the worker draws, blinks, scrolls and forwards input; edit reports, `replace-text`, the undo key, `run`, combining and every `seen` go | design open question 4; user, 2026-12-25 |
| 2026-12-25 | R44 | The toolkit places the caret by the layout the worker draws, at the size the worker last told it | follows from R39: Up, Down, presses and wrapping need glyph positions in the app |
| 2026-12-25 | R15, R33, R40 | A later refusal comes only from the worker's want of memory; the toolkit puts the area back and drops the steps made since; an Undo or Redo of Reload refused later goes back only while it is the latest undone or redone | R39 makes the stale refusal impossible; old Q4's race remains only on this failure |
| 2026-12-25 | R46 | Keys and presses for fields, areas and grids wait for a busy app, up to 1,024, in order | R39: typing is no longer applied without the app; user answered Q7 yes, 2026-12-25 |
| 2026-12-25 | R39, R41, R31 | The grid's typing and its cell selection and selection keys move to the app; the worker edits nothing and keeps only drawing state (scroll, blink, hover, press counts); ADR 0018 amended | user answered Q6, 2026-12-25: both into the app, the worker only draws |
| 2026-12-25 | Q5, R30, R31, R32, Constraints, Assumptions, Out of scope | Speed targets with the app in the loop; docs, `Now:` lines and tests for R44 to R46; the toolkit may use the display's text libraries; clipboard, input methods, focus out of scope | R39 |
| 2026-12-25 | R39, Out of scope | The worker-edits-nothing rule covers fields, text areas and the grid; switches, checkboxes, radio groups and dividers stay in the worker | spec-6 spec-reviewer 1 |
| 2026-12-25 | R45, R31, Text protocol | Grid input reaches the app as `key` and a press naming the cell; `grid-event` goes, `select-cell`, `open-edit`, `end-edit` carry what to draw; the worker scrolls the selected cell into view; spreadsheet's `Grid` API row gains a `Now:` line | spec-6 spec-reviewer 2 |
| 2026-12-25 | R29, R42, Menu protocol | No count bound on menus, only memory: `kNoMemory` in the toolkit, the last shown entries kept elsewhere; a pop-up still needs 1 item | spec-6 spec-reviewer 3, 6: the user asked for no cap, as macOS |
| 2026-12-25 | R40 | Typing runs are timed by the Text protocol's `key` time, not desktop R73 | spec-6 spec-reviewer 5 |
| 2026-12-25 | R46, R31 | Drags between a press and its release are kept as the newest; the 1,024 bound replaces spreadsheet R34's 4,096 grid events; scene-workers R6 gains a `Now:` line | spec-6 spec-reviewer 7, project-docs-reviewer 2 |
| 2026-12-25 | R31 | gui.md's GUI first goal, Layers table and "Layout runs in the worker" change first, to typing waiting for a busy app and the toolkit editing and laying out text | spec-6 project-docs-reviewer 1 |
| 2026-12-25 | Constraints | The text libraries' manifests add the toolkit to their `linkers` (ADR 0016) | spec-6 project-docs-reviewer 3 |
| 2026-12-25 | R31 | gui.md's Not responding bullet drops editing from what goes on, and Full control drops the app-controlled text model, now every app's | design-1 project-docs-reviewer 6 |
| 2026-12-25 | Text protocol | A field's or area's focus gain and loss reach the app in order with its keys, so R40's drop on focus loss has its message | design-1 architecture-reviewer 2 |
| 2026-12-25 | R42 | The display core holds no menu's entries, so only a worker or the desktop keeps the last shown entries for want of memory | design-1 project-docs-reviewer 1: gui.md's Bounded core with no menu cap |
| 2026-12-25 | Assumptions | Deleted and Changed are decided when the watcher reads the event, not at the event | spike-1 bug-reviewer 11: inotify gives no more |
| 2026-12-25 | R2 | On a queue overflow each watch is checked again: path, link count, the file at its last path, and modification time and size | spike-1 bug-reviewer 12: a lost Changed would let the next Save overwrite another process's write |
| 2026-12-25 | R2 | After an overflow a change of times alone reads as Changed | spec-9 spec-reviewer 1 |
| 2026-12-25 | R7, Assumptions | A path is given only where the watched file is found; with only another hard link left, the last path given | spike-1 bug-reviewer 7, security-reviewer 4: the system's link reads `… (deleted)` |
| 2026-12-25 | R7 | The last path is given whenever the watched file can't be found at the system's path; such a Moved isn't reported | spike-2 spec-reviewer 4: the spike drops it, the spec covered only the hard link case |
| 2026-12-25 | R10 | The path is asked before Save changes' Save and before each Reload's read too | spike-1 bug-reviewer 9, 10 |
| 2026-12-25 | R35 | A Changed between Reload's press and its read is dropped | spike-1 bug-reviewer 14 |
| 2026-12-25 | Scope, Interfaces | Scope counts the design's decision records; Interfaces name the public additions authors see | spike-1 spec-reviewer 12, 13 |
| 2026-12-26 | Assumptions (the edition id) | The edition id is read by the service kit's `kit::EditionOf`, which the desktop's About also uses, not by the desktop's own function | entry 12: the move the design says |
| 2026-12-26 | R47, R34, Interfaces | Each document's stack keeps at most 100 steps and 250 MiB of step memory by default, set by `Document`'s constructor, which an app's own constructor may change, dropping the oldest only as needed, the newest always kept; the byte limit counts all the port holds, redo steps and reservations included, and only undo steps drop | entry 14: spike-1 resource-leak-reviewer 2, performance-reviewer 4 (reload snapshots grew without bound); user, 2026-12-25 |
| 2026-12-26 | Menu protocol, Text protocol | The protocol versions are app 11 and worker 10, the next after toolkit-polish's app 10 and worker 9, which merged first; gui.md's Protocol line says so | entry 18: the spec's own provision for toolkit-polish merging first |
| 2026-12-26 | Text protocol | Presses place as a paragraph's start and the x and y within it, and an area's scroll as its top shown paragraph and the y within it; no position crosses as a y in the whole text | entry 19: the spike found 34 percent of whole-text positions placed wrong |
| 2026-12-28 | R40, Text protocol | Step H: a text area's text is the toolkit's alone: the worker applies `change-area-text` and `set-caret`, a `set-area-text` carries a serial, is never refused as stale and is answered by `area-set` or `area-refused` `memory` with that serial; each set of a transaction is answered; a set puts the caret at the start (text-editor R10), in the copy and the worker alike | entry 24 (H): the live flip; the toolkit's copy had put the caret at the end, which text-editor R10 does not say |
| 2026-12-28 | Text protocol | The Gone list is done in the schema: `edited`, `submitted`, `area-edited`, `undo-text`, `text-break`, `text-step`, `undo-asked`, the `undo-change` enum, `seen` of `set-field` and `set-area-text` and `joins-undo` of `set-field` and `set-text-area` no longer exist; the versions stay app 11 and worker 10; the toolkit decides on its own, not by a message, which fields join their window's stack (entry 23) | entry 24 (J step 4): dead messages and their code deleted |
| 2026-12-28 | R39, R45 | The grid's open edit field and formula bar are fields like any other: the worker forwards their keys as `key` and their presses and drags as `text-pointer` (a press on one also as `grid-pointer`), edits nothing in them and sends no `edited`; the toolkit's text input edits them and sends their text, caret and selection by `set-field-text`. No protocol row is added | entry 23 (J, grid fields): the last place the worker edited text; the design's `GridInput` over a toolkit editor is the toolkit's existing field input, which already holds every `field` node |
| 2026-12-29 | R46, R40, Text protocol | Entry 22: the app's input to fields, areas and grids (`key`, `text-pointer`, `text-focus`, `grid-pointer`) is kept in order to 1,024 while its connection is full, a drag replacing the drag kept last of its node; the newest `text-viewport` of each node, and the newest `area-set` and `area-refused` of each area apart, are kept; `area-refused`'s `stale` and the toolkit's `AreaRefusal::kStale` are gone from the schema and the API (`memory` is value 0); an answer is taken for the outstanding set by its serial, and a refusal of a change puts the area back on the text before it, drops its steps and tells the app | R39 made the stale refusal impossible; the Gone list named it |
| 2026-12-29 | Q5 | The field case alternates a key and Backspace within 1,024 bytes; the first key, the maximum and a key in a never-laid-out long paragraph are printed | spike-1 spec-reviewer 5, performance-reviewer 1 |
| 2026-12-29 | R42, Menu protocol | The inline `items` of `set-menu`, `focused-menu`, `open-pop-up`, a menu window's `create-window` and the worker's `menu` are gone from both interfaces: a head carries its `count`, and the list comes in `menu-items` or `focused-menu-items` batches; `kMaxMenuItems`, `kMaxPopUpWidth` and `kMaxPopUpHeight` are gone (a pop-up's width is `kMenuMostWidth`); the interface versions are app 12 and worker 11 | entry 32: the old menu lists go |
| 2026-12-29 | R39, R45, Text protocol | The toolkit counts a field's and an area's presses by their event times (ADR 0039), so the worker's `text-pointer` carries a count of 1; the worker keeps the counts of a grid's presses only. The spec and design said the worker counts all | rebuild-1 fix (project-docs, spec and architecture reviewers: the code and ADR 0039 agree, the spec didn't) |
| 2026-12-29 | R39, R45 | The toolkit counts a grid's presses too (the worker sends each with a count of 1), so the worker keeps no press count | rebuild-1 project-docs-reviewer 2: ADR 0039 says the toolkit counts all presses |
| 2026-12-29 | R40, R47 | A typing run ends where growing it would take the stack past its byte limit (250 MiB by default, or the app's `SetByteLimit`; none set, never); the key past it starts the next step. This replaces the fixed 1 MiB cap of the same day, by the user's decision | rebuild-1 resource-leak-reviewer 1: a run's one step grew without bound |
| 2026-12-29 | R15 | A failed Undo or Redo of Reload is put back when it comes through the framework (Edit items, Super+Z, `Document::Undo`/`Redo`), not through the stack called directly | spike-2 spec-reviewer 5, brought over by rebuild-1 spec-reviewer 1 |
| 2026-12-29 | R33, R37, R28, Interfaces | A refusal is the reload's only until the app reports the window holds what `Read` gave; later refusals keep the window open with No memory; first content refused still closes it; Spreadsheet reports no refusal after its first content, its grid resending refused cells (spreadsheet R49) | spike-1 bug-reviewer 4, architecture-reviewer 5; spike-2 spec-reviewer 1: brought over by rebuild-1 spec-reviewer 1 |
| 2026-12-29 | R34 | The snapshot and the kept copy of the bytes read are held in the undo stack's memory; either failing takes the no-step path | spike-1 resource-leak-reviewer 1, brought over |
| 2026-12-29 | R27 | An app id holding `/` or starting with `.` keeps the list in memory | spike-1 spec-reviewer 14, brought over |
| 2026-12-29 | R47, R30, R32, Interfaces | The undo docs say what the byte limit counts and the keep-the-step pattern of a failing reversal; the native tests cover R47; `StandIns::Restore`, the step-key owner ranges and the counting `StandIns().Memory()` are named | spike-2 spec-reviewer 2; spec-10 spec-reviewer 1, brought over |
| 2026-12-29 | R2, R5 | Only a regular file at the last path is Changed (any other reads as Deleted); a path naming no regular file is refused with `EINVAL` | rebuild-1 spec-reviewer 9: the watcher's behavior, tested, was undescribed |
| 2026-12-29 | R29, Text protocol | A submenu offers no call to add a submenu item (not an `kOutOfRange` one); the Text protocol body says app 12, worker 11 | rebuild-1 spec-reviewer 10, 11 |
| 2026-12-29 | R40, R47, Framework and toolkit names, Q2 | `StandIns::Fits(bytes)` and the memory library's `GrowthBytes` are named as additions; a typing run asks `Fits` for the growth its text's reserve takes, doubling included, not the keystroke's bytes; ADR 0040 records `MenuItemInfo`'s layout change under ADR 0016 | rebuild-2 architecture-reviewer, spec-reviewer 1 and 2, resource-leak-reviewer 1 |
| 2026-12-29 | R42, Menu protocol | The desktop's worker keeps at most 1,024 messages of the focused set for a desktop whose connection is full; past that it drops the set whole and, once the connection has taken what is kept, sends the core `menus-dropped` (worker 11), which asks the focused app for its menus again, so the desktop never keeps another app's menus after the focus moved | round-3 spec-reviewer 1: the outbox's bound had no spec and its "the core asks again" had no path |
| 2026-12-29 | R42 | The rule that a dropped set's other messages are dropped holds whether the connection could have taken them at once or not, and a `focused-app` ends it however it is sent | rebuild-4 bug-reviewer 1: messages sent straight to the connection skipped the rule |
| 2026-12-30 | R39, R45 | A `Now: grid-cell-editor R2, R16` line: the grid's open edit field is its cell editor, and its formula bar the linked field | grid-cell-editor R14, build batch 5, entry 5.1 |
| 2026-12-30 | Q5 | A `Now: steadier-speed-checks` line: a single-sample figure is the minimum of five runs after a warm-up, and a figure fails only above its target × 1.10 | steadier-speed-checks R11 |
| 2026-12-31 | R46 | A `Now: canvas-slider R3, R10` line: what is kept of the input on sliders and pointer areas | canvas-slider R33, entry 7.7 |
| 2027-01-01 | Out of scope, R39, R46 | `Now: controls-state-in-app-part-1` lines: the state of the flip controls and dividers is the app's, and their input is kept | controls-state-in-app-part-1 R23 |
