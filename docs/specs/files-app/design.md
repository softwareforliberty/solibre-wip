# Design: files-app

## Kind of software

- **Files and Text Editor's Save and Open windows** (the Desktop
  applications guide, at the scale of an app with several windows): pure
  cores with ports, thin system edges, and views over the toolkit's public
  API, as desktop's and text-editor's designs left them.
- **A system library and an OS component** (the Libraries and OS
  components guides): the toolkit's additions behind its public headers
  and export list, and the scene worker's side of them in its pure core.
- **Build tooling and tests:** the Makefile, protogen's schemas, the
  gate's rules, the audit's seeds and the smoke test.

`<F>` is `src/applications/org.solibre.files`, `<B>` its `browse/`, `<TE>`
`src/applications/org.solibre.text-editor`, `<K>`
`src/libraries/org.solibre.toolkit`, `<D>` `src/services/org.solibre.display`,
`<W>` its `display-worker/`, `<CF>` `src/services/org.solibre.config`.

Now: file-libraries R8, R9, R3, R12: Files' `browse/` folder is gone. Its code
is the file-operations and file-chooser libraries
(`src/libraries/org.solibre.file-operations/` and
`src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
Spreadsheet name through entry-point headers only; read each `browse/` below
as that library.

## Approach

**Three pure layers, three edges.** `<B>/core` (shared with Text Editor)
grows from one folder's rows to the whole browsing model: every entry
read, arranged by a window's sort, hidden setting and filter, the Trash's
places, pinned folders in the sidebar, type-ahead and the path bar's
crumbs. Files' own `<F>/core` takes everything only Files does: the
operations and their one undo step, the Trash's rules, pins' rules,
remembered windows, the menus' state, the keys of R41, Go to Folder and
every line of text the spec gives. Each core reaches the system through
ports it owns; `<B>/sys` and a new `<F>/sys` implement them, and only
`main.cc` wires the two. R33 holds because no core names a system header.

**One operation, one outcome.** Each operation of R3 to R13 is a call on
`Operations`, which checks its rule, acts through the `FileSystem` and
`TrashRecords` ports, keeps the undo step, and gives an `Outcome`: the
folders it changed, the entry to select, a typed failure, and a folder
it renamed or moved to the Trash. `FilesMain` applies an outcome the same
way whatever made it: an own refresh of each folder window showing a
changed folder, R20's following for pins and windows, the failure's line
from `texts` in the target window, and the menus. Undo is the same path (R13).

**The Trash** is [0017](../../adr/0017-the-trash-is-a-folder-of-the-users-library-with-a-record-file-per-entry.md).
Move to Trash writes the record first (`O_EXCL`), then moves the entry,
removing the record if the move fails, so a failure moves nothing (R7).
Every move is one `renameat2(RENAME_NOREPLACE)`, made through `syscall`
as `<CF>/service/sys/tree.cc` does, since musl declares no `renameat2`;
so nothing is ever replaced (Q1).

**The config, without the loop's help.** The toolkit can't watch a
descriptor, so the config library is driven by hand, by one
`ConfigDriver` in `<B>/sys` that both config edges use, each keeping only
its schema's mapping. `main.cc` opens two
configs of `org.solibre.files` (name `sidebar`, holding `pinned`, and name
`windows`, holding the four lists), and waits for both to be `Synced()`
until one shared deadline 1 second after the opens, as the display core's
`AwaitFirst` does. After each edit Files dispatches them on
`Application::After`, at 100 ms and then doubling to at most 5 seconds
while either isn't `Synced()`; after `Run` returns, `main.cc` flushes them
until synced or 1 second. Files is their only writer, so it needs no
change events. Text Editor opens `sidebar` alone, with the same schema
from `<B>/sys` (config-service R38 would put a different one in
conflict), never waits, and dispatches it each time a Save or Open window
opens, before reading the pins. Two configs rather than one: Text Editor
then holds no copy of Files' windows. Text Editor's read of
`org.solibre.files`'s config works only because the library doesn't yet
enforce one app's configs per app (config-service R43): the task that adds
that enforcement must grant Text Editor this config or move the pins to a
shared app id; Text Editor's explanation page says so.

Now: config R8, R9, R10: the pump is gone too. Files' `RunFiles` and Text
Editor's `RunTextEditor` make a `config::ConfigWatches<toolkit::Application>`
in their start callbacks, so each config's descriptor is watched on the
loop; no `After` timer, no `Edited` and no backoff remain, and Text Editor
reads the pins as they stand when a Save or Open window opens.

Now: config R7, R11, R12, R17: `ConfigDriver` is gone. `ConfigPins` and
`ConfigWindows` each hold a `Config<T>` opened with `OpenOrInMemory`,
whose lead is `files: cannot keep the <name> config: `, and delegate
`Dispatch`, `Synced`, `EventFd` and `AwaitSynced` to it; `main.cc` waits
both to one deadline of `steady_clock::now() + 1s` before it connects, and
to a new 1-second deadline after `RunFiles`. A refused open keeps its
values in the Config, in memory (config R3, R4).

**Pins reach views as values.** `PinStore::Pinned()` is a plain read.
`Pins` in Files' core owns the list; `FilesMain` gives each window's
`Browser` the list at its start and at each change (R19), and Text
Editor's `editor_main` gives the list to each Save or Open window as it
opens. No view calls a port.

**Fields and focus.** A row's button can't hold a field, so each built row
is a `Row` holder whose one child is the row's button; a rename swaps that
child for a row of the same look with the field in the name's place, and
back. The toolkit queues a window's last focus request (`Focus` or
`ClearFocus`) and each list's last `ScrollTo`, and sends them after the
commit's other messages, so their nodes exist; the worker applies a focus
request at once while the window has keyboard focus and keeps it, in
place of the first field, until it gains it (R37), and scrolls with
`Scroller::Reveal` after layout (R38).

**Measuring Q2.** `TurnLog` notes the steady time at the first Files
handler of an event-loop turn, and `Post`s the end, which runs after the
turn's messages; a turn of 100 ms or more prints `files: turn <n> ms` to
standard error. Every handler Files sets, and `FolderView`'s, marks it.
Unattended decision: the line is listed in desktop's Messages through a
`Now: files-app Q2` line (Documents); not chosen: listing it in this
spec, or printing it only in a measurement build.

Not chosen:

- **One config for both groups:** Text Editor would open Files' windows
  too, and every schema change would touch both apps.
- **A periodic dispatch timer:** Files would wake ten times a second for
  changes only it makes.
- **Each config edge driving its own config:** the open, await, flush and
  refused-open plumbing would be written twice and drift.
- **Files' operations in `<B>/core`:** Text Editor would compile and link
  them for nothing.
- **Recreating a row's widget for a rename by resetting the list's row
  count:** it drops and rebuilds every held row, and loses the scroll.
- **A worker thread for Duplicate and the counts:** the spec keeps every
  operation on the event loop (Constraints), within Q2's caps.

## Components

### Documents

- **Job:** R1, R2, R36, R40's pages.
- **Interface:** R1's commit (gui.md, the hierarchy standard,
  `config/paths.kdl`, the tests quoting them); `<F>/docs/` and `<TE>/docs/`,
  Text Editor's explanation page also saying its Save and Open windows read
  `org.solibre.files`'s `sidebar` config (config-service R43, Approach);
  the toolkit's `Doxyfile` and reference pages and the display's pages for
  R37 to R44; the README's desktop paragraph and `docs/README.md`'s Specs
  (`specs/files-app/`) and Decisions (`0017 The Trash is a folder of the
  user's library, with a record file for each entry`) lists (R36).
  R2's `Now: files-app R<n>` lines and change log rows, each
  in the commit of the part it describes; besides R2's list:
  - desktop R54 (R24's hidden entries), R56 (R8's and R30's messages),
    Edition layout (Files' new icons), and Messages (`files: turn <n> ms`,
    `Now: files-app Q2`);
  - text-editor's spec Summary, Scope, R1 and Assumptions (`Now: files-app
    R1: Terminal is task 10`), and its design's Boundary rules
    (`app-include`, `cxx-system-include`: as Boundary rules here widen
    them);
  - config-service's design, on `sys/internal.h`'s "for the probe and the
    tests only": `browse/sys/config_driver.h` also opens the library
    through `detail::Internal`, behind `OpenAt` (Boundary rules), until a
    public test seam in `config.h`, opening the library at a given socket,
    replaces it.
    Now: config R5, R6, R17: the public test seam, `Options::socket_path`,
    has replaced it; `config_driver.h` and its `detail::Internal` use are
    gone.

### Schemas: `<D>/protocol/`

- **Job:** R39.
- **Interface:** `app.kdl` version 6: `focus-field`, `clear-focus`,
  `scroll-to-row` from the app, `field-focus` from the worker, as the
  spec's Toolkit messages; `set-field` gains `first-focus`. `worker.kdl`
  version 6, its messages unchanged (R39).

### Scene worker core: `<W>/core/`

- **Job:** R37 to R39 and R42 to R44, the worker's side.
- **Depends on:** as now.
- **Interface:**
  - `scene_tree`: a field's `first_focus`; a commit's focus request and
    its list scrolls, each node checked as R39 says (a protocol error
    otherwise).
  - `focus`: `FirstField` passes over a field whose `first_focus` is false
    (R42).
  - `interaction`: `RequestFocus(node, frame)` and `ClearFocus(frame)`,
    applied at once with keyboard focus, else kept and applied when it is
    gained, in place of the first field; a disabled or vanished field takes
    none. `Effects` gains each field whose focused-control state changed,
    by any cause but the window's keyboard focus (R44).
  - `window_scene`: applies a commit's focus request after its tree, and
    each `scroll-to-row` after its layout through `Scroller::Reveal`,
    ignoring a row at or past the count (R38, R39).
  - `app_outbox`: keeps the newest `field-focus` of each field.
- **Entry points:** as now.

### Toolkit: `<K>/`

- **Job:** R37, R38, R42 to R44.
- **Depends on:** as now.
- **Interface:**
  - Public: the spec's Toolkit messages signatures on `TextField`
    (`text_field.h`), `Window::ClearFocus` (`window.h`) and `List::ScrollTo`
    (`list.h`); the export list gains them.
  - `core/node_state`: a field's `first-focus` and latest focus; a list's
    pending scroll row.
  - `core/window_model`: the window's pending focus request, the last of
    the commit, dropped for a field removed, disabled or out of a window by
    then; sent with the list scrolls after the commit's other messages.
  - `core/dispatch`: `field-focus` to the field's state and handler.
- **Entry points:** as now.

### Folder list core: `<B>/core/`

- **Job:** R14, R16, R17, R21 to R25, R27, R30, R31's model, R33.
- **Depends on:** the standard library.
- **Interface:**
  - `files_ports.h`: `Entry` gains `modified` (optional seconds since the
    epoch) and `mode`; `FolderSource` gains `Count(path, dot_names, limit)
    -> std::expected<std::size_t, int>`, counting up to `limit + 1`;
    `Clock` (`Steady()` in ms, `Utc()` in seconds); `PinStore`
    (`Pinned()`, a plain read of the values last heard or stored,
    `Store(std::vector<std::string>)`).
  - `places.h`: `Places{home, trash}`: the place folders and their names,
    the Trash's folders (`TrashItems`, `TrashRecordsFolder`), `ShowsTrash(path)`, `AtOrBelow(path, folder)` and the folder a Trash path
    shows (Definitions' Trash), and `SidebarButtons(places, pins,
    with_trash) -> std::vector<SidebarButton>`, leaving out a pin that
    isn't valid UTF-8 or isn't below the home folder.
    Now: files-whole-filesystem R4, R8: `SidebarButtons(places, pins, reach)`
    takes the file-chooser library's `Reach`: with whole extent it starts with
    `Computer` (`filechooser::kComputerName`) and keeps every pin that is
    valid UTF-8, wherever its folder is.
  - `listing.h`: `Listing(entries, home_folder)` keeps every entry read
    with its kind, icon and texts; `Column`, `ViewOptions{column,
    descending, hidden, filter}`; `Arrange(listing, options) ->
    Arrangement`, the shown rows as indexes, immutable, and the `More items
    not shown` row; `SizeText`, `DateText` and `LongDateText`
    ([Dates](spec.md#dates)), the [Kinds](spec.md#kinds), `Printable`,
    `DisplayName`, `CountText(expected)` (a folder's count as R27 words it,
    shared by the folder list and Properties) and the constants `kEllipsis`
    and `kDash`.
  - `files_ports.h` also holds `RowSelection`: `Selected()`, `Select(row)`
    and `Reset(row)`, the selected row of the shown rows, which the
    toolkit's list owns (toolkit-parts R6, R9) and the browser reads and
    sets through it.
  - `browser.h`: `Browser(Places, FolderSource &, RowSelection &)`, which
    keeps no selection or search (R16, R17 are the list's keys). Beside
    today's calls: `Options()`, `SortBy(Column)`, `SetHidden(bool)`,
    `SetFilter(text)`, each keeping the selected entry while it is shown;
    `Shown()` (the `Arrangement` a view keeps), `SelectedRow()` (the
    port's); `Crumbs()` (R14); `CountText(row)`,
    each folder counted once per read and setting (R27); `Reload(select)`
    (own refresh); `Follow(from, to)` and `Leave(folder, to)` (R20);
    `SetPins(std::vector<std::string>)` and `Sidebar(with_trash) ->
    std::vector<SidebarButton>`; `ShowFolder` takes any sidebar button's
    folder and shows a Trash path as R8 says. `ShowPlace` goes.
- **Entry points:** `files_ports.h`, `places.h`, `listing.h`, `browser.h`.

### Folder list edge: `<B>/sys/`

- **Job:** the ports of `<B>/core` on the system; the `sidebar` config.
- **Depends on:** `<B>/core`, the system; `<CF>/config.h` in
  `pins_config.cc` alone.
  Now: pinned-folders R41: `pins_config.cc` is deleted; `config.h` is named in
  `sys/windows_config.cc` alone.
- **Interface:** `folders.h`: `SysFolders` gives `modified` and `mode` from
  the `fstatat` it makes, and `Count` from `getdents` with no `stat`;
  `SysClock`; `TrashFolder()` from `<solibre/paths.h>`.
  `pins_config.h`: `ConfigPins : PinStore`, the `sidebar` schema's mapping
  over a `Config<SidebarConfig>` behind its `Impl`: `Open()`,
  `OpenAt(socket_path)` (the tests' seam, through `Options::socket_path`),
  `Pinned()` (a plain read), `Store`, and the Config's `Dispatch()`,
  `Synced()`, `EventFd()`, `AwaitSynced(deadline)`; a refused open keeps the
  paths in memory (config R3).
  Now: pinned-folders R36: `browse/sys/pinned_places_store.{h,cc}`:
  `PinnedPlacesStore : PinStore` over a `pinned_places::Pins` client, replaces
  `ConfigPins`; the `PinStore` port is `Pinned()`, `Pin`, `Unpin`, `Follow`,
  `Drop` and `OnChanged`, and `Pins` holds no list.
- **Entry points:** `folders.h`, `pins_config.h`.
  Now: pinned-folders R41: `folders.h`, `pinned_places_store.h`.

### Folder list views: `<B>/`

- **Job:** R8, R14, R17's scrolling, R20, R21, R23, R25, R27, R31's views.
- **Depends on:** the toolkit's public API, `<B>/core`.
- **Interface:**
  - `list_selection.h`: `ListSelection : RowSelection`, the selection of the
    list the view built for the rows shown: the list's own while attached
    (`Attach(list)`, `Detach()`), and the row the browser chose, held for
    the next list, between a new arrangement (`Reset`) and that list.
  - `folder_view.h`: `FolderView(application, browser, selection, icons,
    Features{modified_column, trash_place}, TurnMark)`. The sidebar
    (`Browser::Sidebar`'s buttons) in a scroll view, rebuilt by
    `RebuildSidebar()` after the owner's `Browser::SetPins`; header buttons that sort; rows as Approach
    says; the content column put back in its old place at each `Refresh`,
    so an owner's widgets after it stay after it. `ShowSelection()`
    restyles, scrolls to the selected row (R38) and notifies;
    `OpenField(text) -> TextField *` and `CloseField()` on the selected
    row; `OnRowClicked(row, count, was_selected)`, `OnFieldDropped`;
    `SetListKeys(on)` turns on the list's keys and type-ahead (R16, R17;
    toolkit-parts R7 to R9), of which the view restyles, tells the owner
    and never selects the row of more items. `OnKey` keeps Up and Down, and
    Return only when the owner passes it (Text Editor's windows).
  - `path_bar.h` (new): `PathBar(application, browser, on_navigated)`:
    `Build(container)`, `Refresh()`, a toolkit `BreadcrumbBar` of the
    browser's crumbs, every folder of the path, which the bar elides
    (toolkit-parts R19, R23).
- **Entry points:** `folder_view.h`, `path_bar.h`.

### Files core: `<F>/core/`

- **Job:** R3 to R13, R15, R19, R20's rules, R26, R28 and R29's texts and
  rules, R32, R41, R45's choice, the Messages.
- **Depends on:** the standard library and `<B>/core`'s entry points.
- **Interface:**
  - `system_ports.h`: `FileSystem` (`Describe(path) -> expected<Entry,
    int>` with an `Identity{dev, ino}`; `Exists`; `MakeFolder(path,
    shared|private)`; `Names(path, limit) -> expected<vector<string>, int>`
    (Empty Trash's and `TrashHolds`' listing); `Move(from, to)`, never replacing;
    `RemoveEmptyFolder`; `RemoveTree`; `Survey(path) -> expected<Survey,
    int>`, stopping past R11's limits; `Copy(from, to)`, leaving no part
    on failure; `Resolve(path)`), `TrashRecords` (`Origin(name) ->
    std::optional<std::string>` for a record of the format, `Write(name,
    origin, utc)`, never replacing, `Remove(name)`, `Exists(name)`) and
    `WindowStore` (`Load()`, `Store(records)`).
  - `failure.h`: `Failure`, a typed refusal or failure: a `Reason` enum
    (one for each of Messages' lines but R5's), the display name, and the
    `errno` where Messages gives `<strerror>`.
  - `entry_names.h`: the first rule a name breaks (R5), as a `NameRule` enum,
    `NumberedName` (R3, R7,
    R11), the Trash name cut to 251 bytes; a name is taken as `Exists`
    says, and in the Trash also when its record exists (0017).
  - `trash.h`: protected entries; `ValidOrigin(origin, places)` (the
    spec's valid record); `IsTrashEntry(places, path)`, whether a path is
    directly in the Trash's items (R9: Put Back takes no entry inside a
    trashed folder).
  - `properties.h`: `PropertiesOf(places, files, folders, path, hidden,
    row_kind_text) -> std::optional<PropertiesView>` (R28), counting a
    folder as the folder list does.
  - `operations.h`: `Operations(FileSystem &, TrashRecords &, Clock &,
    Places)`: `NewFolder`, `CheckName`, `Rename`, `MoveToTrash`,
    `PutBack`, `EmptyTrash`, `Duplicate`, `Undo`, each giving an
    `Outcome{changed, select, failure, renamed, trashed_folder}`, `failure`
    an optional `Failure` (Empty Trash's with its count);
    `UndoTitle()`, `TrashHolds()`, `TrashCount()`, `CanPutBack(name)`. It holds the one
    `UndoStep` (a variant of the four, with each entry's `Identity`).
  - `pins.h`: `Pins(PinStore &, Places)`: `List()`, `CanAdd`, `Add` (R19's
    `Failure`), `CanRemove`, `Remove`, `Follow(from, to)`,
    `RemoveBelow(path)`.
    Now: files-whole-filesystem R8: `CanAdd` refuses `/` and the home folder,
    both places, and no longer a folder outside the home folder.
  - `window_records.h`: `WindowRecord{folder, column, descending,
    hidden}`; `WindowRecords(WindowStore &, Places)`: `Start(FileSystem &)`,
    the records with R29's folders checked by `Describe` (the home folder
    for one outside it or not a folder), `Opened(window) -> bool`, `Changed(window, record)`, `Closed(window)`;
    the lists cut to the shortest, a long or non-UTF-8 path as the home
    folder, a quit leaving them.
    Now: files-whole-filesystem R9: `Start(FolderSource &)` in place of
    `FileSystem &`: a record's folder stays when it is `IsRootOrPlain` and
    `Count(folder, true, 0)` reads it, wherever it is; else the home folder.
  - `files_app.h`: windows of three kinds, each Properties or Empty Trash
    window opened from a folder window; `Target()` and `CloseTarget()`
    as the spec's Definitions and desktop R53 say.
  - `menu_state.h`: `MenuFacts` (the target's selection, folder, history,
    hidden setting, pins, undo title and the Trash) to `MenuState`: each
    item's enabled state and the two changing titles (R12, R24, R32).
  - `keys.h`: `KeyCommandOf(keysym, held, open_field, filter_focused)`:
    R4's F2 and Enter, R6's and R15's and R30's Escape and R41's, with `held`
    the modifiers the key carries (toolkit-parts R5), as `HeldKeys`.
  - `go_to.h`: the text a folder is shown as, and `GoTo(text, FileSystem &,
    Places) -> std::expected<std::string, Failure>`: parses, `Resolve`s,
    checks the resolved path is the resolved home folder or below it and a
    folder, and gives the folder to show (R15, Q1).
    Now: files-whole-filesystem R6: the check of the home folder goes: Go to
    Folder takes any absolute path that resolves to a folder; the text that
    isn't a path gives `GoToReason::kNotPath` (`Type a path that starts with
    / or ~`).
  - `texts.h`: Messages' lines from a `Failure` or a `NameRule`, the status
    bar (R26), the Properties rows and the Empty Trash text.
- **Entry points:** each header above.

### Files edge: `<F>/sys/` (new)

- **Job:** the ports of `<F>/core` on the system; the `windows` config.
- **Depends on:** `<F>/core`, `<B>/core`'s entry points, the system,
  `<solibre/paths.h>`; `kdl.h` in `trash_records.cc` alone, `config.h` in
  `windows_config.cc` alone.
- **Interface:** `file_system.h`: `SysFileSystem` with `*at` calls, every
  one with `AT_SYMLINK_NOFOLLOW` or `O_NOFOLLOW` but `Resolve`
  (`realpath`), `Copy` with `copy_file_range`, `readlinkat` and
  `symlinkat`. `trash_records.h`: `SysTrashRecords`, reading at most 4 KiB
  and one byte more, writing mode 0600. `windows_config.h`:
  `ConfigWindows : WindowStore`, the `windows` schema's mapping over a
  `Config<WindowsConfig>` behind its `Impl`, with `ConfigPins`' calls.
- **Entry points:** the three headers, for `main.cc` and the tests.

### Files views: `<F>/`

- **Job:** R3 to R30, R32, R35's app, R41, R45, Q2's log.
- **Depends on:** the toolkit's public API, `<F>/core`, `<B>`'s and
  `<B>/core`'s entry points.
- **Interface:**
  - `files_main`: `FilesMain(application, Ports, mark)`: the windows, the menus, `Operations`, `Pins`,
    `WindowRecords`; each pick and key
    closes the target's fields first (R6, R15), runs, and applies the
    `Outcome` as Approach says, its `Failure` shown through `texts`; a
    change of the pins gives `Pins::List()` to every window's `Browser`
    and rebuilds its sidebar (R19); `OnQuit` stops `WindowRecords` hearing
    closes (R29).
  - `files_menus`: the Menus table as items, `Apply(MenuState)`, picks as
    a `Command`.
  - `files_window`: one folder window, 800 × 480: the toolbar (‹, ›, the
    `PathBar` or the Go to Folder field in its place, the filter field,
    first focus false), the `FolderView`, the 24-high status bar; the
    Go to Folder field, its Enter calling `GoTo` and showing the folder or
    the `Failure`'s line; the
    rename field, its edits checked by `Operations::CheckName` (R5); the
    slow click by `Application::After` (R4); the `ListSelection`; the status
    message.
  - `properties_window`: the spec's window, an ordinary toolkit window; Empty
    Trash's question is a toolkit `PromptDialog` that `FilesMain` shows.
  - `turn_log`: `TurnLog(application, clock, say)`, `Mark()`.
  - `run_files`: `RunFiles(application, Ports, configs, say)`, `configs` a span of
    `config::WatchedConfig`, watched on the loop from the start callback; `Ports`
    holds the seven port references and `Places`.
  - `main.cc`: wires `SysFolders`, `SysClock`, `SysFileSystem`,
    `SysTrashRecords`, `ConfigPins`, `ConfigWindows`, awaits and flushes
    the configs.
- **Entry points:** `main.cc`; the tests and desktop's render tests use
  `files_main.h`, `files_window.h` and `run_files.h`.

### Text Editor: `<TE>/`

- **Job:** R31, R2's text-editor rows.
- **Interface:** `file_dialog`: a `Browser` with `Places` and the clock,
  `FolderView` with neither feature, a `PathBar` above the list, sorting
  starting by Name each time, and in the Open window type-ahead and
  R17's scrolling; it takes the pins as a value as it opens.
  `editor_main`, `run_text_editor`: take a `PinStore &`, a `Clock &` and a
  `config::WatchedConfig sidebar` (the config's descriptor and `Dispatch`),
  which `run_text_editor` watches on the loop; `editor_main` reads
  `PinStore::Pinned()` as it opens a Save or Open window. `main.cc`: `ConfigPins::Open()` and `SysClock`.
  Now: pinned-folders R39: Text Editor opens `PinnedPlacesStore::Open("text-editor: ")`, links `libpinnedplaces.a` and not `libconfig.a`, and its Save and Open
  windows follow `PinStore::OnChanged` while open (`FolderChooser::PinsChanged`).
- **Entry points:** as now.

### Bundle files and icons

- **Job:** R8's and R25's icons.
- **Interface:** `<F>/icons/`: `text`, `image`, `pdf`, `audio`, `video`,
  `archive` and `trash`, 16 units, beside `folder` and `document`.

### Build: the Makefile

- **Job:** R34's kinds, the links, the icons.
- **Interface:** Files compiles `sys/*.cc` and `<B>/sys/*.cc` with `<CF>`'s
  and the KDL parser's folders and `SOLIBRE_CONFIG_BUNDLE`, links the KDL
  parser's objects, `libconfig.a` and `libservicekit.a`, its stamp on
  their digests; Text Editor links `pins_config`'s object, `libconfig.a`
  and `libservicekit.a` the same way. `FILES_ICONS` gains the seven.
  Test kinds: `files-core` also links `<B>/core` and names
  `-I$(FILES_SRC_DIR)`; `files-sys` (new: `core sys`, `<B>/core`, the KDL
  parser, the config library); `files-browse` gains the config library;
  `FILES_VIEW_SOURCES` gains the new view files, for `files-render`,
  `desktop-render` and `text-editor-render`. `update-references` retakes
  Files' and the Save and Open windows' cases.

### Smoke test: `scripts/smoke-desktop.sh`

- **Job:** R35.
- **Interface:** `files browse`'s rows retaken; a new row `files trash`
  after it: Super+Shift+N, `smoke`, Enter, Super+Backspace, a click on the
  sidebar's Trash place, and a match of the Trash's screen.

### Gates and tests

- **Job:** Testing, Boundary rules, Q3.
- **Interface:** `scripts/check-lines.sh`'s rules and their breach patches;
  the scripted config service of display's `test_stored_variant` moved to
  `tests/support/cxx/config_service.h`, which it and Files' config tests
  share; `make update-fuzz-seeds` makes version 6 seeds for the `app` and
  `worker` harnesses, with R39's messages (Q3).

## Boundary types

- **System to cores:** `stat` and `dirent` become `Entry`, `Identity` and
  counts in `<B>/sys` and `<F>/sys`; errors stay `errno` values to the core.
- **Records:** KDL becomes an origin string in `SysTrashRecords`;
  `ValidOrigin` in `<F>/core` decides if it may be used.
- **Config:** the library's structs become `std::vector<std::string>`
  pins and `WindowRecord`s in the two config edges; no config type
  reaches a core or a view.
- **Toolkit to views:** `Key` becomes `KeyCommandOf`'s inputs in
  `files_window`; no toolkit type reaches a core.
- **App and worker:** R39's messages, checked in `scene_tree`; `field-focus`
  becomes the field's `bool` in the toolkit's `dispatch`.

## Flows

- **New Folder** (R3, R4, R6): pick → `FilesMain` closes fields, empties
  the filter → `Operations::NewFolder` (`NumberedName`, `MakeFolder`,
  undo step) → `Outcome` → each window showing the folder `Reload(name)` →
  `FolderView::ShowSelection` (`ScrollTo`) → `OpenField` → `Focus()` →
  `focus-field` after the commit → the worker focuses it → `field-focus`
  → `OnFocusChanged(true)`.
- **Rename** (R4 to R6, R20): an edit → `CheckName` → status message or
  none; Enter → `Operations::Rename` (`Move`) → `Outcome.renamed` →
  `Pins::Follow`, each window's `Browser::Follow` → own refresh. A lost
  focus, a dropped row or any R6 cause → `CloseField`.
- **Move to Trash** (R7, R8, R20): Super+Backspace → `KeyCommandOf` →
  `Operations::MoveToTrash` (folders made 0700, name, `TrashRecords::Write`,
  `Move`, the record removed on failure) → `Outcome.trashed_folder` →
  `Pins::RemoveBelow`, `Browser::Leave` → own refreshes.
- **Put Back, Undo** (R9, R12, R13): `Operations` checks the step's
  `Identity` by `Describe`, then moves back or refuses with Messages' line;
  the step goes either way.
- **Empty Trash** (R10): the question's `Empty Trash` answer → `EmptyTrash`:
  `RemoveTree` each entry, then its record → a count of failures.
- **Duplicate** (R11): `Survey` → refusal or `NumberedName` → `Copy`.
- **Go to Folder** (R15): Enter → `GoTo` (parse, `Resolve`, below the
  resolved home folder and a folder) → `Browser::ShowFolder(resolved)`, or
  the `Failure`'s line with the field left open.
- **Start** (R29): `main.cc` → configs awaited → `RunFiles` →
  `WindowRecords::Start(file_system)`, each folder already checked → a
  `FilesWindow` for each, its `Browser` given `Pins::List()` → each change
  → `Changed` → `Store` → the config's descriptor, which the loop's watch
  dispatches.
- **Text Editor's Save or Open** (R31): `editor_main` →
  `PinStore::Pinned()` → `file_dialog` with the list → `Browser::SetPins`.

## State and concurrency

Each process is single-threaded: every call is on the thread of `Run`.
`FilesMain` owns `Operations` (with the undo step), `Pins`,
`WindowRecords`, `FilesApp` and the windows; each `FilesWindow` owns its
`ListSelection`, `Browser`, fields and status message; `Browser` owns its
history, options and counts, and the toolkit's list the selection; the config edges own their
`Config`s. The toolkit owns each node's focus and scroll requests until
the commit; the worker's `Interaction` owns the focused control.

## Errors

- **Ports:** `std::expected<…, int>` with the `errno`; `TrashRecords`
  gives no origin for a record it can't read or parse.
- **Cores:** a typed `Failure` (`Outcome.failure`, `Pins::Add`, `GoTo`) or
  `NameRule`; no core prints, and no rule builds a line.
- **Views:** `FilesMain` and `files_window` turn it into Messages' line
  through `texts` (`std::error_code`'s text for `<strerror>`), as the
  target's status message; R19's and R15's in the field's window.
- **Config:** a refused open leaves the values in memory, the library
  printing its own refusal (config-service R5).
- **Worker:** R39's protocol errors. **Toolkit:** `kOutOfRange` (R38).

## Dependencies

None new: the project's config library and service kit (static archives)
and the KDL parser (internal code). Guides: the brief's; SVG icons as
before.

## Testing

- **`files-browse`:** `Listing`, `Arrange`, kinds, dates, `Places`,
  `Browser` against a fake `FolderSource` and `Clock`; `SysFolders` against
  a scratch folder; `ConfigPins` through `OpenAt` at a
  test socket served by the shared scripted service, the production
  schema included (Boundary rules).
- **`files-core`:** every module against fakes of the three ports and the
  clock, failing calls included; `Operations` does then undoes each
  operation, and refuses each changed one (R13), matching `Failure`s;
  `GoTo` and `WindowRecords::Start` with a fake `FileSystem` (R15, R29);
  `texts` each line once.
- **`files-sys` (new):** `SysFileSystem` and `SysTrashRecords` against a
  scratch folder (links not followed, nothing replaced, a failed copy
  leaving nothing, Q1); `ConfigWindows` through its `OpenAt`, as
  `ConfigPins`.
- **`files-render`, `text-editor-render`, `desktop-render`:** the views
  over the toolkit and the whole worker with fakes, the reference cases
  retaken, the slow click and type-ahead by the fake clock (R34).
- **`toolkit-core`, `toolkit-api`:** R37, R38, R42 to R44 against a fake
  worker; **`worker-core`, `scene-rules`, `worker-render`:** R39's errors,
  the first focus, a request before and after keyboard focus, the scroll
  after layout (R40).
- **Audit:** the harnesses (Q3), the smoke test (R35), Q2's measurement in
  `make run` on a folder of 10,000 entries, kept in
  `docs/specs/files-app/measurements.md`.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents, ADR 0017 |
| R2 | Documents |
| R3 | Files core (`operations`, `names`), Files views (`files_main`) |
| R4 | Files views (`files_window`), Folder list views, Files core (`keys`) |
| R5 | Files core (`names`, `texts`), Files views (`files_window`) |
| R6 | Files core (`operations`), Files views (`files_window`, `files_main`), Toolkit |
| R7 | Files core (`operations`, `trash`, `names`), Files edge |
| R8 | Folder list core (`places`, `browser`), Folder list views, Bundle files and icons |
| R9 | Files core (`operations`, `trash`), Files edge (`trash_records`) |
| R10 | Files core (`operations`), Files views (`files_main`) |
| R11 | Files core (`operations`, `names`), Files edge (`file_system`) |
| R12 | Files core (`operations`, `menu_state`), Files views (`files_menus`) |
| R13 | Files core (`operations`) |
| R14 | Folder list core (`browser`), Folder list views (`path_bar`) |
| R15 | Files core (`go_to`, `texts`), Files views (`files_window`), Files edge (`file_system`) |
| R16 | Folder list core (`browser`), Files core (`keys`) |
| R17 | Folder list core (`browser`), Folder list views, Toolkit |
| R18 | Files views (`files_menus`, `files_window`), Files core (`keys`) |
| R19 | Files core (`pins`), Folder list edge (`pins_config`, `config_driver`), Folder list core (`browser`), Folder list views, Files views (`files_main`) |
| R20 | Files core (`pins`), Folder list core (`browser`, `places`), Folder list views |
| R21 | Folder list views, Folder list core (`browser`) |
| R22 | Folder list core (`listing`) |
| R23 | Folder list core (`listing`), Folder list edge (`folders`), Folder list views |
| R24 | Folder list core (`listing`, `browser`), Files core (`menu_state`) |
| R25 | Folder list core (`listing`), Bundle files and icons |
| R26 | Files core (`texts`), Files views (`files_window`) |
| R27 | Folder list core (`browser`), Folder list edge (`folders`) |
| R28 | Files views (`properties_window`), Files core (`texts`) |
| R29 | Files core (`window_records`), Files edge (`windows_config`), Folder list edge (`config_driver`), Files views (`files_main`, `run_files`) |
| R30 | Folder list core (`listing`, `browser`), Files views (`files_window`), Toolkit |
| R31 | Text Editor, Folder list views, Folder list core |
| R32 | Files core (`menu_state`), Files views (`files_menus`) |
| R33 | Folder list core, Files core, Boundary rules |
| R34 | Gates and tests, Build |
| R35 | Smoke test |
| R36 | Documents |
| R37 | Toolkit, Scene worker core (`interaction`, `window_scene`), Schemas |
| R38 | Toolkit, Scene worker core (`window_scene`), Schemas |
| R39 | Schemas, Scene worker core (`scene_tree`), Toolkit |
| R40 | Gates and tests, Documents |
| R41 | Files core (`keys`), Files views (`files_window`) |
| R42 | Toolkit, Scene worker core (`focus`) |
| R43 | Toolkit, Scene worker core (`interaction`) |
| R44 | Toolkit, Scene worker core (`interaction`, `app_outbox`) |
| R45 | Folder list core (`browser`), Files views (`files_window`, `files_menus`) |
| Q1 | Files edge (`file_system`), ADR 0017 |
| Q2 | Files views (`turn_log`), Folder list core (`browser`), Gates and tests |
| Q3 | Gates and tests, Schemas |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check`; the earlier
rules stand. Each new or widened rule gets a breach patch in
`scripts/breaches/` and is seen to fail on it before the code it covers.

- **Apps' includes** (`app-include`, widened):
  - Files' `core/` names standard headers, its own files and `<B>/core`'s
    entry headers; `<B>/core` names standard headers and its own files.
  - Files' `sys/` names standard and system headers, `<solibre/paths.h>`,
    `core/`, `<B>/core`'s entry headers and `browse/sys/folders.h`.
    Now: config R17: `windows_config.cc` no longer names a `browse/sys`
    header.
  - Files' and Text Editor's views name the public API, their `core/`
    and `<B>`'s and `<B>/core`'s entry headers, and no `sys/`;
    `<B>`'s views no `browse/sys/`.
  - Files' `main.cc` adds `sys/` and `<B>/sys`'s entry headers; Text
    Editor's `main.cc` `<B>/sys`'s entry headers. Text Editor's core as
    now.
- **Only the config edges name the config library**
  (`files-config-include`, new): over `<F>` and `<TE>` and their tests,
  `config.h` only in `browse/sys/pins_config.cc` and `sys/windows_config.cc`
  and `sys/internal.h` in none; the tests reach the production schemas
  through `OpenAt`, which sets `Options::socket_path`. Now: config R17:
  `config_driver.h` is gone from the rule and `config_watch.h` is allowed
  in the apps' run files and `main.cc` and their tests alone.
- **Only the record edge names the KDL parser** (`files-kdl-include`,
  new): `kdl.h` only in `sys/trash_records.cc` and its test.
- **System headers only in the edges** (`cxx-system-include`, widened):
  Files' `sys/` joins `<B>/sys`.
- **Each program speaks only its interfaces** (`program-protocol`):
  unchanged; no file of `<F>` or `<TE>` names a `protocol/` header.
- **The toolkit's public headers are self-contained**
  (`toolkit-public-include`): over the changed headers.
- **The worker's allow-list** (`worker-sandboxed`): unchanged.
- **Links** (the `app-links` gate check): `files` and `text-editor`
  `NEEDED` only `libc.so`, `libc++.so.1` and the toolkit.
- **No path literal** (opengrep): covers `<F>/sys/`; the Trash folder comes
  from `<solibre/paths.h>`.
- Outside each component, code and the component's tests use only its
  entry points, as each Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Files core | `FileSystem` gains `Names(path, limit)`, which Empty Trash and `TrashHolds` list the Trash with | files-app build 4: no port listed names without the entries' reads. |
| 2026-12-14 | Folder list core | `places.h`'s `TrashRecords(places)` is `TrashRecordsFolder(places)` | files-app build 4: it clashed with the `TrashRecords` port class. |
| 2026-12-14 | Files core | `names.h` is `entry_names.h` | files-app build 4: it clashed with the config's `names.h` on the include path of the `files-sys` tests. |
| 2026-12-14 | Folder list views | `FolderView::OnKey(key, with_return)` takes whether Return is the view's; `OpenField` gives null while the selected row isn't built; `PathBar` runs `on_navigated` after the click's handler; `Features` and `TurnMark` are nested in `FolderView` | files-app build 5: Files' Enter is a rename, not the view's; a row scrolled out of view has no widget to swap; a crumb can't be destroyed in its own handler. |
| 2026-12-14 | Files window | `FilesWindow` takes `Services` and an `Owner` it tells of its closing, focus, changes, commands and renames; `FilesMain` takes `Ports` and implements `Owner`; `SmallWindow` is the base of the Properties and Empty Trash windows; `Browser::Readable()` and `FolderView::OpenSelected()` are added | files-app build 6: the window, the menus and the operations needed them. |
| 2026-12-15 | Files window, Folder list core | `Ports` holds `Places{HomeFolder(), TrashFolder()}` in place of `home`, so Files' Trash folder comes from `<solibre/paths.h>`; `PlacesOf(home)` stays for the tests and for Text Editor's dialogs, which never show the Trash | rebuild round 1 architecture-reviewer 1, project-docs-reviewer 1. |
| 2026-12-15 | Folder list core, Files core | `list_keys.h` (`ModifierKeys`, `ListKey`, `ListKeyOf`) is a new entry point of the folder list core, which Text Editor's Open window uses too, and `ModifierKeys` leaves `keys.h`; `listing.h` gains `CountText(expected)`, `kEllipsis` and `kDash`, `places.h` `AtOrBelow`; the Files core gains `properties.h` (`PropertiesOf`), `Operations::TrashCount()` and `trash.h`'s `IsTrashEntry`; the Links check is `app-links` | rebuild round 1 architecture-reviewer 2 and spec-reviewer 5, round 2 architecture-reviewer 1 and project-docs-reviewer 6: the fixes added them, and the entry-point lists are the contract `scripts/check-lines.sh` enforces. |
| 2026-12-14 | Smoke test | `files trash` ends with a click on `‹`, which shows Home again, so the rows after it start from the state they had | files-app build 6: later rows read Files' window by its title `Home`. |
| 2026-12-17 | Folder list core, Files core, Folder list views | `list_keys.h` goes, with `ModifierKeys`, the browser's `TypeAhead`, `First`, `Last`, `PageUp` and `PageDown` and `FolderView`'s `RowsPerPage` and `Resized`: the toolkit list's keys and type-ahead (toolkit-parts R7 to R9) and `Key::modifiers` (R5) do them; `files_ports.h` gains `RowSelection` and the browser takes it in place of the `Clock`; `list_selection.h` is a new entry point of the folder list views; `keys.h`'s `KeyCommandOf` takes `HeldKeys` | toolkit-parts build batch 7 entry 7.5. Unattended decision: the toolkit list owns the selection and the browser reads and sets it through the port. |
| 2026-12-17 | Folder list views | `PathBar` fills a toolkit `BreadcrumbBar`; `Browser::Crumbs` gives every folder, not the elided few; `KeyCommand::kClearFilter` goes with the filter becoming a `SearchField` | toolkit-parts R23, 7.6 |
| 2026-12-17 | Files views | `small_window` and `empty_trash_window` go: Properties owns its window, Empty Trash is a `PromptDialog<EmptyTrash>` of `FilesMain` owned by the target window; `WindowKind::kEmptyTrash` and `FilesApp::OpenEmptyTrash` go | toolkit-parts R15, R16, 7.7 |
| 2026-12-17 | Files core, Files views | `Operations` takes an `UndoPort` and keeps no step: `Undo`, `CanUndo` and `UndoTitle` go; `app_undo` (views) implements the port over a toolkit `UndoStack` of limit 1, and `FilesMain` runs and titles it | toolkit-parts R55, 7.8 |
| 2026-12-20 | Folder list edge, Files edge, Boundary rules | `ConfigDriver` goes: `ConfigPins` and `ConfigWindows` hold a `Config<T>` from `OpenOrInMemory`, with `AwaitSynced`, and `files-config-include` names the two edges alone | config R7, R11, R12, R17. |
| 2026-12-20 | Files views, Text Editor | The pump goes: `RunFiles` and `RunTextEditor` watch the configs' descriptors on the toolkit's loop with `ConfigWatches` | config R8, R9, R10. |
| 2026-12-21 | Folder list edge, Files core, Text Editor | `Now:` lines for pinned-folders R36 to R41: `ConfigPins` and `pins_config` give way to `PinnedPlacesStore`, and Text Editor links `libpinnedplaces.a` | pinned-folders build 3 (R47) |
| 2026-12-22 | Folder list, Files core, Bundle files and icons, Build | A `Now: file-libraries R8, R9, R3, R12` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
| 2026-12-31 | Folder list, Files core | `Now: files-whole-filesystem R4, R6, R8, R9` lines: `SidebarButtons` takes the chooser's `Reach`, `CanAdd` refuses only `/` and the home folder, Go to Folder takes any absolute path, `WindowRecords::Start(FolderSource &)` keeps a readable folder anywhere | files-whole-filesystem R17 (build batch 6, entry 6.1) |
