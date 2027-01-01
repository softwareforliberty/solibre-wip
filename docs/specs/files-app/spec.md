# Spec: files-app

## Summary

Files becomes a file manager: it makes, renames, duplicates and trashes the
entries of a folder, with one step of undo; navigates by a path bar, a typed
path, type-ahead, more keys and pinned folders; and shows more: sortable
columns, a Modified column, hidden files, kinds and icons by extension, a
status bar, folder item counts, a Properties window and a filter. Each window's
folder, sort and hidden-files setting come back when Files starts again.
Text Editor's Open and Save windows, which show Files' `browse/` list, get
the browsing features of R31 and none of the operations. The user is the
built-in user in `make run`. Toolkit additions, with their display worker
side, let Files give a field keyboard focus or take it away, keep a field
out of a window's first focus, hear a field's focus change, and scroll a
list to a row.

## Scope

**In scope:**

- Files (`src/applications/org.solibre.files/`), its `browse/` library as
  Text Editor's Open and Save windows show it, Files' config and Trash.
- The toolkit's `TextField::Focus`, `SetFirstFocus`, `OnFocusChanged` and
  `HasFocus`,
  `Window::ClearFocus` and `List::ScrollTo`, their messages in the `app`
  and `worker` interfaces' version 6, and the display worker's handling of
  them (R37 to R40, R42 to R44).
- gui.md, the filesystem hierarchy standard, `config/paths.kdl` and the
  earlier specs this
  task changes (R2), the bundle's `docs/` and the toolkit's and display's
  pages, the tests and the smoke test.

**Out of scope:**

- Desktop and display core changes, and any toolkit or worker change but
  R37 to R40 and R42 to R44; menu shortcuts stay letters and digits (desktop R29).
- Copying or moving between folders, cut and paste of files, drag and
  drop, the enclosing-folder key, grid or icon views, thumbnails, selecting
  several items, a context menu, live updates of a folder changed by
  others, reading folders or copying in the background, progress bars,
  searching below the shown folder, Open With, deleting outright other
  than Empty Trash, and going above the home folder.
  Now: files-whole-filesystem R1, R7: Files reaches the whole filesystem,
  so going above the home folder is in, with the enclosing-folder key
  (Super+Up, Enclosing Folder); the rest stays out.

## Definitions

Glossary terms (Document, Home folder, Shortcut, Item, Menu bar, Trash,
Pinned folder) are as the glossary says: an item is a menu's; a folder
holds entries. "Items" in UI text counts entries, as desktop's `More items
not shown` does. An entry's kind (the Kind column's text, [Kinds](#kinds))
isn't the glossary's bundle Kind.

- **Folder window:** a Files window showing a folder, as opposed to a
  Properties or Empty Trash window.
- **Target window:** the folder window that last had keyboard focus, or
  the one a focused Properties or Empty Trash window was opened from. Every
  item acts on it but Close Window, which closes the focused window of any
  kind, else the target window (desktop R53).
- **Selected entry:** the folder entry of the target window's selected
  row, never the `More items not shown` row.
- **Trash:** the folder `items/` of the Trash folder, with a **Trash
  record** for each entry ([Trash folder](#trash-folder)). A **Trash
  entry** is an entry of `items/`. A path at the Trash folder, at its
  `items/`, or at or below its `records/`, shows the Trash; one below `items/` shows that
  folder of the Trash.
- **Protected entry:** the home folder's six place folders, its `library`
  folder and every folder of the Trash folder's path. Rename and Move to
  Trash are disabled on one.
- **Hidden entry:** an entry whose name starts with `.`, and in the home
  folder `library`.
- **Shown rows:** a folder's rows as a window shows them: hidden entries left
  out unless that window shows them (R24), narrowed by its filter (R30), in
  its sort (R22).
- **Valid name** in a folder: 1 to 255 bytes, no `/`, not `.` or `..`, and
  no entry of that folder (hidden ones included, bytes compared exactly)
  has it, the renamed entry's own name aside.
- **Numbered name** of a name: with `e` its extension (empty for a folder,
  or the text from a document's last `.` when that isn't its first byte)
  and `b` the name less `e`, it is `b e`, else `b 2e`, `b 3e` and upwards,
  the lowest that is a valid name: `notes copy.txt`, `notes copy 2.txt`,
  `untitled folder 2`, `Photos copy`.
- **Status message:** a line of [Messages](#messages) shown in place of the
  target window's status bar text until that window's next key, click or
  menu pick, or as R5 says.
- **Own refresh:** after an operation of Files changes a folder, each
  folder window showing it reads it again, keeping its sort, filter and
  hidden setting, and selects the entry the operation names, else keeps the
  selection on the entry of the same name, else none, scrolling the list
  to the selected row (R38). An entry not among the shown rows is never
  selected: one that leaves them, by an own refresh, R24 or R30, is
  deselected.

## Requirements

### Before the work

- **R1:** The task's first commit after its spec and design changes only
  gui.md, the hierarchy standard, `config/paths.kdl` and the tests that
  quote their lines: Task sequence gains row 9 `files-app` (large: Files
  managing files, the Trash, pinned folders, remembered windows, and the
  toolkit's field focus and list scrolling) and `terminal` becomes row 10;
  Deferred's Files item loses dates and renaming, its "copying, moving,
  renaming, deleting" becoming "copying or moving between folders,
  deleting outright other than emptying the Trash", and its user's
  `library` folder item says Files keeps the Trash in it; the standard's
  tree gains `/users/{user}/library/trash/`, the Trash folder, and its
  data kind table the row `trash | no | yes | by the user`;
  `config/paths.kdl` gains `dir "trash" id="users-user-library-trash"`
  under the user's `library` (filesystem-hierarchy R3). The design records
  the Trash's place and record format in a decision record.
- **R2:** Each earlier spec requirement or section this task changes gains
  a `Now: files-app R<n>` line and a change log row: desktop R53, R55
  (`Now: files-app R45: in Files, a click of count 2 or Open opens a
  selected folder; Enter and a second click on it start a rename`), Files
  window and Toolkit API; text-editor R17 (`Now: files-app R45: a click of
  count 2 on a document row, or Open with one selected, sends
  open-document; Enter and a second click no longer do`) and Save and
  Open windows;
  toolkit-demo R22 and R23 (R42, R43: a field may stay out of first
  focus, and the app may clear the focus) and its messages; filesystem-hierarchy's tree; and each
  other the design finds.

### Operations

- **R3:** New Folder empties the target window's filter (R30), then makes
  a folder of the numbered name of
  `untitled folder` in the target window's shown folder, with the mode
  0777 less the umask, then an own refresh selecting it, then starts its
  rename (R4). It is disabled in the Trash and while the folder can't be
  read.
  Now: files-whole-filesystem R11: it is also disabled while the shown folder
  isn't writable by the user (`Browser::Writable()`).
- **R4:** A rename starts on the selected entry, not a protected entry nor
  in the Trash, by F2, the Rename item, Enter, or a click of count 1 on the
  row selected before it followed by 500 ms with no other click or key in
  that window. A field in the row's name's place holds its shown name,
  focused by R37, the caret after the text. On a protected entry, a Trash
  entry or with no selected entry, Enter and that click do nothing.
  Now: files-whole-filesystem R11: Rename is also disabled, and Enter and
  that click do nothing, while the shown folder isn't writable.
- **R5:** After each edit of the rename field whose text isn't a valid
  name, a status message gives the first rule it breaks, in
  [Messages](#messages)' order; Enter does nothing then. An edit leaving a
  valid name, and the field closing, restore the status bar text.
- **R6:** Enter with a valid name renames the entry, never replacing an
  entry, then an own refresh selects it; Enter with the old name closes
  the field and changes nothing. Escape, a click on a row, header button or sidebar button,
  a change of folder, any menu pick (before the item acts), closing the
  window, or the field losing its window's focused control (R44), as by Tab
  or a click on the filter field, closes the field, renaming nothing. A failed rename shows its
  status message and closes the field.
- **R7:** Move to Trash (Super+Backspace, R41) moves the selected entry,
  not a protected entry nor in the Trash, into the Trash under its name, or
  the numbered name of its name when taken there, writes its Trash record,
  then an own refresh. A failure shows its status message and moves nothing.
  Now: files-whole-filesystem R11: Move to Trash is also disabled, and the
  key does nothing, while the shown folder isn't writable.
- **R8:** The sidebar ends with a `Trash` place, after the pinned folders,
  with the `trash` icon; it shows the Trash, titled `Trash`, and an empty
  Trash shows `The Trash is empty` in place of the list. Files makes the
  Trash folder when it first moves an entry there.
- **R9:** Put Back, on a selected Trash entry with a Trash record, moves it
  to its record's path and deletes the record, then an own refresh. It
  refuses, with its status message, when that path's folder is gone or its
  name is taken.
- **R10:** Empty Trash…, enabled while the Trash holds an entry and Files has
  a window (Now: toolkit-parts R15, R33: an About window is not one, and Empty
  Trash… shows a toolkit prompt dialog owned by the target window), shows [Empty Trash window](#empty-trash-window); its `Empty Trash` deletes
  every Trash entry, folders with their contents and links as links, and
  the Trash records of the entries it deletes, then an own refresh. Trash
  entries it can't delete stay, with their records, and a status message
  says how many.
- **R11:** Duplicate empties the target window's filter (R30), then copies
  the selected entry, outside the Trash, as the numbered name of its name
  with ` copy` added to `b` (`notes copy.txt`) in the same folder: a document's bytes and
  mode, a link as a link to the same target, a folder with its contents.
  It refuses, with its status message, an entry of another kind, or holding
  one, and one over 64 MB of documents or 1,000 entries in all, copied in
  one go on the event loop; a failed copy leaves no part of it.
  Then an own refresh selects the copy.
  Now: files-whole-filesystem R11: Duplicate is also disabled while the shown
  folder isn't writable, since the copy goes in it.
- **R12:** The Edit menu's undo item reads `Undo New Folder`, `Undo Rename`,
  `Undo Move to Trash` or `Undo Duplicate` after that operation, the last
  of all Files windows, and `Undo`, disabled, with none or after it is
  undone; it is disabled too while Files has no window, the message of a
  refusal having no window to show in. One undo step is kept, for all of Files; there is no Redo.
  Super+Z in any Files field is this item while it is enabled, as the core takes an enabled
  item's shortcut before a focused field (desktop R29).
  Now: toolkit-parts R55: the step is on the app's undo stack, limit 1, with
  no Redo, each operation registering the reversal under the names above;
  Files' fields are kept out of the stack. The Undo item is still Files' own,
  titled from the stack's step.
- **R13:** Undo reverses the last operation as long as the file system is
  as it left it, else refuses with its status message; either way the step
  is gone, and an own refresh follows, a refusal's too, of the folders the
  step touched, since others changed what it found. New Folder's undo removes the folder
  while it is empty; Rename's renames it back while the old name is free;
  Move to Trash's puts it back as R9 does; Duplicate's moves the copy to the
  Trash, which can't be undone.

### Navigation

- **R14:** The toolbar's title becomes a path bar: a button for each folder
  from the home folder (`Home`) or the Trash (`Trash`) to the shown folder,
  each its display name, separated by `›`; with more than four, the first,
  `…`, then the last three. A click on one but the last shows that folder,
  adding it to the history as a place does (desktop R55). The window's
  title stays the shown folder's display name.
  Now: toolkit-parts R19, R23: the path bar is the toolkit's `BreadcrumbBar`
  of every folder's name, which elides by count as above; `browse/path_bar`
  fills it from the browser and shows the folder of a click.
  Now: files-whole-filesystem R5: outside the home folder the bar's buttons
  start at `Computer` (`/`), not `Home`; in the home folder they start at
  `Home` as before.
  Now: `‹`, `›` and the filter field never shrink; the path bar's place
  grows to fill the toolbar and takes any shortfall, so a long path never
  narrows them.
- **R15:** Go to Folder… (Super+Shift+G) puts a field, focused by R37, in the
  path bar's place, holding the shown folder as `~` or `~/p` (in the
  Trash, `~/library/trash/items` or `~/library/trash/items/p`), the caret
  after it. Enter shows the folder it
  names, adding it to the history as a place does: `~` is the home
  folder, `~/p` a path below it, else an absolute path, trailing `/`
  ignored. Empty or relative text, a path not the home folder or below it,
  or with a `.` or `..` segment, give `Files shows only folders in your
  home folder`, and one that isn't a folder its own status message; both
  leave the field open. "Below it" is checked on the folder the path
  resolves to, links followed, so a link can't lead outside the home
  folder. Escape, a click on a row, header button or sidebar button, a menu
  pick, a change of folder, and the field losing its window's focused
  control (R44), as by Tab or a click on the filter field, close it, going
  nowhere.
  Now: file-libraries R6: the rule, the browser it shows the folder in and
  the keys Super+Left, Super+Right and Super+Shift+G are the file-chooser
  library's, shared with the Save and Open windows, which refuse the Trash;
  Files' browser has the Trash's reach, and its remembered sort is set
  outright (file-libraries R17).
  Now: files-whole-filesystem R6: Enter takes `~`, `~/p` or any absolute
  path, `/` included, not only the home folder and below; empty or relative
  text, or a path with an empty, `.` or `..` segment, gives `Type a path that
  starts with / or ~` (`GoToReason::kNotPath`), and `Files shows only folders
  in your home folder` goes. The Save and Open windows keep the
  home folder's rule. Files' browser has the whole filesystem's reach and the
  Trash's.
- **R16:** A press with non-empty text, no Super, Alt or Ctrl held (R41),
  no rename or Go to Folder field open and the filter field without focus
  (R44), adds its text to the window's search, which starts
  empty again 1 second after the last such press, and selects the first
  shown row whose name starts with the search, ASCII letters compared
  without case; with none, the selection stays.
  Now: toolkit-parts R8, R9: the list's type-ahead does this
  (`List::SetTypeAhead`), over the shown rows' names; the browser keeps no
  search of its own.
- **R17:** Home and End select the first and last shown row; Page Up and
  Page Down move the selection by the rows the list's height holds, at
  least 1, stopping at the ends, Page Down with none selected taking the
  first row and Page Up the last. Each selection that R16, this, Up or Down
  makes scrolls the list to the selected row (R38).
  Now: toolkit-parts R7, R9: the list's keys do this (`List::SetKeysEnabled`),
  paging by the rows the list shows; the row of more items is never
  selected, the last entry taking its place.
- **R18:** Back and Forward are also Go menu items and Super+Left and
  Super+Right (R41).
- **R19:** Add to Sidebar pins the selected entry when it is a folder, else
  the shown folder, as the last pinned folder; it is disabled on the home
  folder, a place, a pinned folder, the Trash and its folders, a path that
  isn't valid UTF-8, and with 16 pinned; a path over 1,024 bytes gives its
  status message. Remove from Sidebar unpins the same folder, enabled only
  when it is pinned. Every Files window's sidebar follows at once.
  Now: pinned-folders R36, R37: Add to Sidebar and Remove from Sidebar send
  `pin` and `unpin` to the pinned-places service, with these enabling rules
  unchanged, and every Files window's sidebar follows each change at once,
  Files' own and every other client's; a path the service refuses as too
  long gives the status message.
  Now: files-whole-filesystem R8: a folder anywhere can be pinned. It is
  disabled on `/` (`Computer`), the home folder, a place, a pinned folder,
  the Trash and its folders (`Pins::CanAdd`), and the other rules stand.
- **R20:** A pinned folder is a sidebar button with the `folder` icon and
  its folder's display name; a click shows it as a place does, the
  can't-open message showing for one that is gone. The pinned folders are
  kept as [Files config](#files-config) says. When Files renames a folder
  (R6, R13), each pin at or below it, and each folder window showing it or
  a folder below it, follows it to its new path; when Files moves one to
  the Trash (R7, R13), those pins are removed, and those windows show the
  folder it was moved from. The sidebar scrolls when its places don't fit.
  Now: pinned-folders R36: the pinned folders are kept by the pinned-places
  service, not as Files config says, and a rename sends `follow` and a move
  to the Trash `drop`; Files no longer rewrites the list itself.
  Now: toolkit-showcase R35, R37, R38: the sidebar is the toolkit's sidebar
  list, and a pin added or removed leaves the shown folder's row selected.
  Everywhere this spec says "sidebar button", read a row of that list: it
  looks and acts as the button did, and the keys of toolkit-showcase R4
  also move among its rows.

### Seeing more

- **R21:** The header's `Name`, `Kind`, `Size` and `Modified` are
  buttons; a click sorts by that column ascending, a click on the sorted
  column reverses it, and the sorted column's header ends ` ↑` or ` ↓`.
- **R22:** Folders come first in every sort, the rest after, each part by
  the column: Name as desktop's list orders names; Kind by kind text; Size
  by bytes, folders by name, and links and other entries by name after
  the documents; Modified by modified time; ties by name.
  Reversing reverses both parts. A new window sorts by Name ascending.
- **R23:** The Modified column, 136 wide, shows each entry's own modified
  time (a link's own, not its target's) as [Dates](#dates) says, and
  `—` when it can't be read.
- **R24:** Show Hidden Files and Hide Hidden Files (the item's title as the
  target window is; Super+Shift+., R41) show or leave out hidden entries in
  that window only. A new window leaves them out.
  Now: the item is always `Show Hidden Files`, a checkable item (toolkit-polish
  R46) checked while the target window shows hidden entries.
- **R25:** A regular file's kind text and icon come from its extension,
  as [Kinds](#kinds) says; one with no listed extension stays `Document`
  with the `document` icon.
  Now: file-libraries R12: the file-chooser library maps each kind to a
  stock icon of the toolkit, and Files passes no icons folder.
- **R26:** A status bar, 24 high, ends the content column: `<n> items,
  <size>` (`1 item`; `<n>` the shown rows' count; `<size>` the size text
  of their documents' total), then, with a selected entry, ` — <name>,
  <size>` (its size text). The `More items not shown` row isn't counted.
  Now: toolkit-parts R20, R23: the toolkit's `StatusBar`, the line its text
  and the messages of R5 its `ShowMessage`.
  Now: toolkit-polish R34, R45: the bar is a full-width, small one, 22 high,
  with its edge line, holding one growing `Label` with centered alignment that
  shows this text, centered as before, the selected entry's part included. Its
  messages hide that label while they show, as toolkit-polish R32 says.
- **R27:** A folder's Size is `<n> items` (`1 item`, `0 items`), counting
  its entries as the window shows them (hidden entries by R24), read when its
  row is first built, at most 10,000 counted, then `10,000+ items`, and `—`
  when it can't be read.
- **R28:** Properties (Super+I) on the selected entry, else the shown
  folder, shows [Properties window](#properties-window); asking again for an entry with
  one open raises it. It isn't updated after it opens, and Escape or its
  close button closes it. Now: toolkit-parts R16: it is an ordinary window
  with the close button only, not resizable.
- **R29:** At its start Files opens a window for each remembered window
  ([Files config](#files-config)), in order, each on its folder, sort and
  hidden setting, a folder that isn't the home folder or below it, or isn't
  a folder, as the home folder; with none, one window on the home folder.
  `reopen` and New Window open one on the home folder as R22 and R24
  say of a new window. The record follows each open folder window's
  changes, the first 8 opened, a folder whose path isn't valid UTF-8
  recorded as the home folder; a window closed by the user leaves it, and
  a quit leaves it as it is. Properties and Empty Trash windows aren't
  remembered.
  Now: files-whole-filesystem R9: a remembered window on a readable folder
  anywhere reopens there; only one whose path has an empty, `.` or `..`
  segment, or whose folder is gone, isn't a folder or isn't readable, opens as
  the home folder.
- **R30:** A filter field, placeholder `Filter`, at the toolbar's end, is
  always shown and stays out of first focus (R42): it has keyboard focus
  only after a click on it or Filter (Super+F), which focuses it (R37).
  While it holds text, the shown rows are those whose shown name contains
  it, ASCII letters compared without case, and an empty result shows
  `No items match` in place of the list. A click on a row, and Escape
  while it has focus (R44), take the focus off it (R43), Escape emptying
  it too; a change of folder empties it and takes the focus off it, so the
  new folder's keys act at once.
  Now: toolkit-parts R22, R23: the toolkit's `SearchField`, whose Escape and
  clear button, shown while it holds text, empty it.

### Text Editor's windows

- **R31:** The Open and Save windows show the sort of R21 and R22, the
  kinds and icons of R25, the counts of R27, the path bar of R14 above the
  list, the pinned folders of R20 without the Trash place, and in the Open
  window the type-ahead of R16 and R17's scrolling. They show no Modified column, status
  bar, filter or hidden entries, start each time sorted by Name, and do no
  operation; Enter there still activates a row as text-editor says.
  Now: file-libraries R5, R6: the windows are the file-chooser library's
  `FolderChooser`, made from an application, a folder source, the home
  folder and optionally a pins port; Super+Shift+G opens Go to Folder in
  them, and a refusal shows a line between the list and the buttons.
  Now: pinned-folders R39: Text Editor's Save and Open windows show the
  pinned folders from the pinned-places service, when a window opens and
  while it is open, and Spreadsheet's show none (R41).
- **R32:** Files' menus are as [Menus](#menus) says; every item that acts
  on a selected entry is disabled while its rule doesn't hold.

### Structure, tests and docs

- **R33:** `browse/core` and its tests stay off the system: the operations
  of R3 to R13 go through a port of their own, the folder port also gives
  modified times, modes and folder counts, and the date and clock come
  through ports.
  Now: file-libraries R1, R3: the operations, their ports and the system edge
  are the file-operations library's, which Files links; the file-chooser
  library's core reaches them through its entry headers.
- **R34:** Native tests cover R3 to R32, R41, R45 and Q1 against fakes of
  the file system, the clock and the config, failing calls included; the gate runs Files'
  and the Open and Save windows' reference cases, retaken.
- **R35:** The smoke test's Files rows and every reference showing a Files
  window or an Open or Save window are retaken; a new row makes a folder
  with Super+Shift+N, types `smoke` and Enter, moves it to the Trash with
  Super+Backspace and matches the Trash's screen.
- **R36:** `src/applications/org.solibre.files/docs/` covers this task's
  features, by the bundle docs' rules, and Text Editor's docs its windows'
  changes. The root `README.md`'s desktop paragraph says to open a text file by a
  double click on it in Files, or by selecting it and pressing Super+O
  (R45). `docs/README.md` links `specs/files-app/` and the task's decision
  record (R1).

### Toolkit and display worker

- **R37:** `TextField::Focus()` asks, at the next commit, that the field
  take its window's keyboard focus, as a press on it does (toolkit-demo
  R22): at once while the window has keyboard focus, else when the window
  next gains it, in place of toolkit-demo R23's first field. The last
  `Focus` of a window's commit wins. A field not in a window, disabled, or
  removed before the worker acts takes no focus, and nothing else changes.
- **R38:** `List::ScrollTo(row)` scrolls the list, at the next commit and
  after that commit's layout, by the least distance that shows the whole
  row, or its top when the row is higher than the list; a row already
  wholly shown doesn't move it. A row at or past the row count gives
  `Error::kOutOfRange` and sends nothing. The user's scrolling afterwards
  moves it as before.
- **R39:** The app and worker interfaces gain
  [Toolkit messages](#toolkit-messages); a `focus-field` naming a node
  that isn't a field, a `scroll-to-row` naming one that isn't a list, or a
  `clear-focus` naming a window that isn't the sender's, is a protocol
  error as the worker's other node rules are. The worker ignores a
  `scroll-to-row` whose row is at or past the list's row count after its
  commit. Of the `focus-field` and `clear-focus` messages of a window in
  one commit, the last wins. `app` and `worker` become version 6, version
  5's messages staying, with these added.
  Now: controls-state-in-app-part-1 R12: a `focus-field` with `within` moves
  the focus only from inside that node, and each such move of a commit applies
  in turn, before the commit's `focus-field` or `clear-focus`.
- **R40:** Native tests cover R37, R38 and R42 to R44 in the toolkit against a fake
  worker and in the worker's scene tests, R39's errors included; the
  toolkit's `Doxyfile`, its reference pages and the display's cover them.

### Keys

- **R41:** Files tracks Super, Shift, Alt and Ctrl as held from their
  presses and releases in each window, forgetting them when the window
  loses keyboard focus, and acts on BackSpace with Super alone held as Move
  to Trash, `period` or `greater` with Super and Shift as Show or Hide
  Hidden Files, and Left and Right with Super alone as Back and Forward,
  each while no rename or Go to Folder field is open in that window and
  its filter field hasn't focus (R44). The menu items for these show no
  shortcut.
  Now: toolkit-parts R5: each key carries its modifiers (`Key::modifiers`),
  and Files tracks none.
  Now: files-whole-filesystem R7: Up with Super alone held is Enclosing
  Folder, the file-chooser library's `NavigationKey::kEnclosing`: it shows
  the enclosing folder, added to the history as a place does, and does
  nothing at `/` and at the Trash's `items/`.
- **R42:** `TextField::SetFirstFocus(bool)`, true by default, says whether
  the field may take the focus as its window's first field (toolkit-demo
  R23); a window whose only fields have it false gains keyboard focus with
  no focused control, and R23 passes over such a field to the next one.
  Tab, a press and `Focus` still focus it.
- **R43:** `Window::ClearFocus()` leaves the window with no focused control
  at the next commit, as a removed focused control does (toolkit-demo R23);
  a field it takes the focus from keeps its text and caret. With no focused
  control it does nothing.
- **R44:** `TextField::OnFocusChanged(handler)` calls `handler(true)` when
  the field takes its window's focused control and `handler(false)` when it
  loses it, by any cause, the window losing keyboard focus aside;
  `TextField::HasFocus()` gives the latest, false before any.
- **R45:** In Files, a click of count 2 on a row, or Open (Super+O) with
  one selected, opens it: a folder in that window, adding it to the
  history (desktop R55), a document as text-editor R17 says. Enter and a
  count-1 click on the selected row never open (R4).

## Interfaces

### Menus

| Menu | Item (shortcut) | Enabled while |
| --- | --- | --- |
| `File` | `New Window` (Super+N), `New Folder` (Super+Shift+N), `Open` (Super+O), `Close Window` | Open: a folder or document is selected (R45); New Folder: R3; Close Window: desktop R53 |
| | `Properties` (Super+I), `Rename`, `Duplicate` (Super+D) | R28, R4, R11 |
| | `Move to Trash`, `Put Back`, `Empty Trash…` | R7, R9, R10 |
| | `Add to Sidebar`, `Remove from Sidebar` | R19 |
| `Edit` | `Undo …` (Super+Z) | R12 |
| `View` | `Show Hidden Files` (checked while shown), `Filter` (Super+F) | while Files has a window |
| `Go` | `Back`, `Forward`, `Go to Folder…` (Super+Shift+G) | Back and Forward at desktop R55's ends |

With no folder window, every item but `New Window` is disabled: each acts on
the target window (Definitions), and there is none. Separators stand between
the File groups. Items whose keys aren't letters
show no shortcut; Files acts on those keys itself (R41).

Now: files-whole-filesystem R7, R11: the `Go` row gains `Enclosing Folder`
between `Forward` and `Go to Folder…`, with no shortcut shown (Super+Up,
R41), disabled at `/` and at the Trash's `items/`; `New Folder`,
`Rename`, `Duplicate` and `Move to Trash` are also disabled while the shown
folder isn't writable.

### Toolkit messages

App to worker, each taking effect in the commit that carries it:

| Message | Fields |
| --- | --- |
| `focus-field` | `node`, a field of the window |
| `scroll-to-row` | `node`, a list of the window; `row`, 0 to its row count less 1 |
| `clear-focus` | `window` |

Now: controls-state-in-app-part-1 R12 (`focus-field` row): `node` is any
control, and `within` and `reveal` are added, for a radio group's focus to
follow its selection.

A field node gains the property `first-focus` (bool, default true), set as
its other properties are. Worker to app: `field-focus`, `node` and
`focused` (bool), sent at each change R44 names.

`TextField::Focus()`, `Window::ClearFocus()`,
`TextField::SetFirstFocus(bool)` and
`TextField::OnFocusChanged(std::function<void(bool)>)` return nothing;
`TextField::HasFocus()` returns `bool`; `List::ScrollTo(row)` returns
`std::expected<void, Error>`.

### Messages

`<name>` is a display name. Rename's rules, in this order: `A name can't be
empty`, `A name can't contain /`, `A name can't be . or ..`, `A name can be at
most 255 bytes`, `<name> is already taken`. Failures: `Couldn't <verb> <name>:
<strerror>`, verbs `make the folder`, `rename`, `move to the Trash`, `put
back`, `duplicate`; `Couldn't put back <name>: its folder is gone`; `Couldn't
put back <name>: <name> is already there`; `Couldn't duplicate <name>: it's
over 64 MB or 1,000 items`; `Couldn't duplicate <name>: it holds a special
file`; `Couldn't delete <n> items in the Trash` (`1 item`); `Couldn't undo: <name> has
changed`; `Files shows only folders in your home folder`; `There's no folder
at <path>`; `Couldn't add <name> to the sidebar: its path is too long`.

Now: files-whole-filesystem R6: `Files shows only folders in your home folder`
is gone from Files; Go to Folder's refusal of text that isn't a path is `Type
a path that starts with / or ~`.

### Dates

`YYYY-MM-DD HH:MM` in UTC, `2026-12-14 09:30`; the Properties window adds
`:SS UTC`.

### Kinds

Extensions compared without case:

| Kind, icon | Extensions |
| --- | --- |
| `Text`, `text` | `txt`, `md`, `kdl`, `csv`, `log`, `json`, `xml`, `html`, `css`, `c`, `cc`, `cpp`, `h`, `py`, `sh` |
| `Image`, `image` | `png`, `jpg`, `jpeg`, `gif`, `svg`, `webp`, `bmp` |
| `PDF`, `pdf` | `pdf` |
| `Audio`, `audio` | `mp3`, `ogg`, `oga`, `flac`, `wav`, `opus` |
| `Video`, `video` | `mp4`, `mkv`, `webm`, `mov` |
| `Archive`, `archive` | `zip`, `tar`, `gz`, `xz`, `zst`, `bz2`, `7z` |

The icons, and `trash`, are build-time SVG icons in the bundle (ADR 0002).

Now: file-libraries R30: they are the default icon theme's,
`org.solibre.icons`, drawn through the toolkit's stock icons; Files' bundle
holds its own icon, `files`, alone.

### Properties window

An ordinary window of Files, 400 × 220, not resizable, titled
`<name> Properties`:
rows `Path` (the full path, U+FFFD for bad bytes), `Kind`, `Size` (a
document's size text then `(<n> bytes)`, a folder's count, else `—`),
`Modified` and `Permissions` (`rwxr-x--- (750)`).

Now: toolkit-parts R16: an ordinary toolkit window with the close button only,
not resizable; no Files class of small window is shared with Empty Trash.

### Empty Trash window

As Text Editor's alerts: 420 × 160, titled `Files`, text `Delete the <n>
items in the Trash for good? This can't be undone.` (`the 1 item`),
buttons `Cancel` and `Empty Trash`. Escape, Cancel and its close button
close it, doing nothing. Files' other windows keep working while it is
shown; Empty Trash… then raises it, and its `Empty Trash` empties the
Trash as it is when clicked.

Now: toolkit-parts R15: a toolkit `PromptDialog` owned by the target window,
in the dialogs' look, `Cancel` of the cancel role and `Empty Trash` of the
destructive one; Enter does nothing, and it closes with its owner. Files'
own window list no longer holds it, so the target window stays the one it
was opened from.

### Trash folder

`/users/user/library/trash/`, mode 0700 with `library/`: `items/`
holds the Trash entries, and `records/<entry name>.kdl` each one's Trash
record, KDL v2: `trashed origin="<absolute path>" date="<RFC 3339 UTC>"`. A
Trash entry's name is at most 251 bytes, numbering included: a longer name
is cut at the last UTF-8 boundary that leaves room for its number and
extension. An entry whose path isn't valid UTF-8 gets no record. A valid
record is a file of at most 4 KiB of KDL v2 holding one `trashed` node
whose `origin` is an absolute path, at most 1,024 bytes, in or below the
home folder and outside the Trash folder, with no empty, `.` or `..`
segment; `date` is optional and unused. A Trash entry without a valid
record can't be put back.

Now: files-whole-filesystem R16: a valid record's `origin` is any absolute
path of at most 1,024 bytes outside the Trash folder, not only one in or
below the home folder; the other rules stand.

### Files config

The config library's edition scope, app `org.solibre.files`, version 1:

- `sidebar`: `pinned`, a list of at most 16 paths of at most 1,024 bytes.
  Now: pinned-folders R41: this config is deleted; the pinned folders are
  the pinned-places service's (R36).
- `windows`: lists of at most 8, index for index: `folders` (paths of at
  most 1,024 bytes; a longer one is remembered as the home folder),
  `sorts` (`name`, `kind`, `size` or `modified`), `descending` and
  `hidden` (bools). Lists of different lengths are cut to the shortest.

### Window

800 × 480, minimum 600 × 320: the sidebar; the content column of the
toolbar (`‹`, `›`, the path bar, the filter field), the header, the list or
its message, and the status bar.

Now: toolkit-parts R23: the toolbar, path bar, filter and status bar are the
toolkit's `Toolbar`, `BreadcrumbBar`, `SearchField` and `StatusBar`.

Now: toolkit-showcase R45, Stock widgets: a focused control's ring and a
focused field's border are orange, the `focus` token, in this window.

Now: toolkit-showcase R35: the sidebar is a sidebar list, 168 units wide,
valued by each place's index, with the look the buttons had.

## Quality requirements

- **Q1:** No operation follows a symbolic link, but Go to Folder's path
  (R15); no operation replaces an existing entry.
- **Q2:** No operation of R3 to R13 within R11's limits, nor the counts of
  R27 for the rows of one screen, holds Files' event loop over 500 ms in
  `make run` on a folder of 10,000 entries, measured by a timer log around
  each event-loop turn and recorded in the task's measurements.
- **Q3:** The audit's harnesses cover version 6 of `app` and `worker`,
  with the messages of R39 included.

## Constraints

- The toolkit and worker additions keep gui.md's rules and the worker's
  allow-list as it is (text-editor R37).
- C++23 and Make, the toolkit's public API, `browse/` shared with Text
  Editor (text-editor R18), the config library as the display core uses
  it, and internal code's KDL parser for Trash records.
- Desktop R29 gives menu shortcuts only Super or Super+Shift with a letter
  or digit; `Key` carries no modifier state.
- Every operation runs on Files' event loop; Files reads no folder but on
  the user's action and its own refreshes.

## Assumptions

- Super, Shift, Alt and Ctrl presses reach the window as keys when no
  field takes them (desktop R29, toolkit-demo R26), and a focused field
  takes Super+Left and Super+Right but not Super+Backspace (the worker's
  `text_keys.cc`), so Files can track modifiers itself (R41).
- `Focus` leaves the caret after the field's text, as Text Editor's Save
  window does; no call selects a field's text.
- A field can't sit inside a button (toolkit-demo's tree rules), so the
  rename field replaces the row's button while open; the design places it.
- Files clears the focus on a click on a row, not on the list's empty
  space, which tells the app nothing.
- A rename's field closing on a click elsewhere renames nothing, rather
  than committing: no name is changed without Enter.
- The kinds table is a first set; more extensions are a later change.
- Dates are UTC because the OS has no time zone yet.
- A window's Back history is not capped: it holds one short path per
  navigation of the window's life, which is accepted.
- Unattended decision: Empty Trash… and Undo are disabled while Files has no
  window, rather than acting without one (rebuild round 1).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | R6, R15 | "sidebar item" becomes "sidebar button" | design-1 project-docs-reviewer 1: Item is the glossary's menu entry; R20 calls them sidebar buttons. |
| 2026-12-14 | R36 | The root `README.md`'s desktop paragraph and `docs/README.md`'s index are updated | design-1 project-docs-reviewer 2 and 4: R45 makes the README's Enter wrong (text-editor R34); the index lists every spec folder and record (config-service R78). |
| 2026-12-15 | R10, R12, R13 | Empty Trash… and Undo are enabled only while Files has a window; a refused undo's own refresh reloads the folders its step touched | Unattended decision: rebuild round 1 spec-reviewer 2 and 3: the recommended option is to disable the two items: with no window there is nowhere to show a refusal, nor an owner for the Empty Trash window, and a way to act without one would add behavior nobody asked for. |
| 2026-12-15 | R32 | The View items and every other item but `New Window` are disabled while Files has no window; the Menus table says so | rebuild round 2 spec-reviewer 2: the table said `always`, and `menu_state` and its test already disabled them. |
| 2026-12-15 | Assumptions | A window's Back history is not capped: it holds one short path per navigation of the window's life | rebuild round 2 security-reviewer 2: stated as accepted, not left open. |
| 2026-12-17 | R16, R17, R41 | `Now: toolkit-parts` lines: the list's keys and type-ahead (`List::SetKeysEnabled`, `SetTypeAhead`) do R16 and R17, so the browser keeps no search, paging or selection of its own, the list holding the selection (the browser reads and sets it through a port); each key carries its modifiers, so Files tracks none; the row of more items is never selected | toolkit-parts R5 to R9, build batch 7 entry 7.5. Unattended decision: the list owns the selection, as the orchestrator chose. |
| 2026-12-17 | R14, R26, R30, Window | `Now: toolkit-parts` lines: the window's toolbar, path bar, filter and status bar are the toolkit's `Toolbar`, `BreadcrumbBar`, `SearchField` and `StatusBar`; the browser gives a crumb for every folder and the bar elides | toolkit-parts R23 |
| 2026-12-17 | R10, R28, Empty Trash window, Properties window | `Now: toolkit-parts` lines: Empty Trash is a toolkit prompt dialog owned by the target window, Properties an ordinary window of the close button only; `FilesApp` no longer lists an Empty Trash window | toolkit-parts R15, R16 |
| 2026-12-17 | R12 | `Now: toolkit-parts` line: the undo step is on the app's undo stack (limit 1, no redo, fields kept out); `Operations` keeps no step and gives it to an `UndoPort` | toolkit-parts R55 |
| 2026-12-21 | R19, R20, R31, Files config | `Now:` lines for pinned-folders R36 to R41: the pinned folders come from the pinned-places service, send as requests and follow live, and the `sidebar` config is deleted | pinned-folders build 3 (R47) |
| 2026-12-21 | R33 | A `Now: file-libraries R1` line: the ports, operations, Trash and system edge are the file-operations library's. | file-libraries R1, build batch 2. |
| 2026-12-22 | R25, Kinds | `Now: file-libraries R12, R30` lines: the kind icons are the default icon theme's, drawn as the toolkit's stock icons; Files' bundle holds `files` alone. | file-libraries R12, R30, build batch 4. |
| 2026-12-22 | R15 | A `Now: file-libraries R6` line: Go to Folder's rule, the browser and the navigation keys are the file-chooser library's, with the Trash's reach in Files. | file-libraries R6, R17, build batch 3. |
| 2026-12-22 | R31 | A `Now: file-libraries R5, R6` line: the Open and Save windows are the file-chooser library's, with Go to Folder and its refusal line. | file-libraries R5, R6, build batch 4. |
| 2026-12-22 | Window | A `Now: toolkit-showcase R45` line: a focused control's ring and a focused field's border are the orange `focus` token | toolkit-showcase R45 (build batch 1, entry 1.4) |
| 2026-12-23 | R20, Window | `Now: toolkit-showcase R35, R37, R38` lines: the sidebar is a sidebar list; "sidebar button" reads as a row of it, everywhere this spec says it | toolkit-showcase R35 to R38 (build batch 6, entries 6.1, 6.2) |
| 2026-12-25 | R26 | A `Now: toolkit-polish R34, R45` line: the bar is full-width and small, 22 high, holding one growing centered label | toolkit-polish R41 (build batch 4, entry 4.4) |
| 2026-12-31 | Out of scope, R3, R4, R7, R11, R14, R15, R19, R29, R41, Menus, Messages, Trash folder | `Now: files-whole-filesystem` lines: Files reaches the whole filesystem (Computer, path bar from `Computer`, any absolute path in Go to Folder with `Type a path that starts with / or ~`, Enclosing Folder on Super+Up, pins and remembered windows anywhere, Trash origins anywhere outside the Trash); New Folder, Rename, Duplicate and Move to Trash are disabled where the folder isn't writable | files-whole-filesystem R17 (build batch 6, entry 6.1) |
| 2027-01-01 | R14 | A `Now:` line: `‹`, `›` and the filter field never shrink; the path bar's place takes the toolbar's shortfall | A deep folder's path bar shrank Back and Forward until their arrows were hidden (user report) |
| 2027-01-01 | R24, Menus | A `Now:` line: the item stays `Show Hidden Files` and carries a check mark while hidden entries show, instead of its title becoming `Hide Hidden Files` | The user asked for a checked item, which the toolkit has had since toolkit-polish R46 |
| 2027-01-01 | R39, Toolkit messages | `Now: controls-state-in-app-part-1 R12` lines: `focus-field` gains `within` and `reveal` | controls-state-in-app-part-1 R23 |
