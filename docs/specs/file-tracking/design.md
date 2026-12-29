# Design: file-tracking

## Kind of software

- **Libraries** (the libraries guide): the file-operations, undo, app
  framework and toolkit libraries, each entry headers over a pure core, a
  system edge and a versioned export list (ADR 0016).
- **OS components** (the OS components guide): the display service's scene
  worker and core, and the desktop, whose shape stands: their messages and
  menu code change, and the worker's text editing moves to the toolkit,
  its text layout to a folder both share.
- **Desktop applications:** Text Editor and Spreadsheet, whose `Read`
  changes (R28).
- **Build, test and gate tooling:** the Makefile, test kinds, rules and
  breaches.

`<FO>` is `src/libraries/org.solibre.file-operations`, `<U>` `…/org.solibre.undo`,
`<AF>` `…/org.solibre.app-framework`, `<K>` `…/org.solibre.toolkit`, `<DS>`
`src/services/org.solibre.display`, `<DT>` `src/services/org.solibre.desktop`,
`<SK>` `src/internal/org.solibre.service-kit`; `<TE>` and `<SS>` are Text
Editor's and Spreadsheet's folders.

## Approach

**The watcher is a port with one system adapter.** `fileoperations::FileWatcher`
is an abstract class in a new entry header; `SysFileWatcher` holds one
inotify descriptor for the app and one `O_PATH` descriptor per watch (Q3),
and a pure decoder turns each event and what `fstat` and `lstat` then say
into R2's report. As macOS splits `NSFilePresenter`'s callbacks from
`NSDocument`'s own check, the descriptor carries only what the kernel
reported, and a change a call finds comes in its result: `Watch` gives
`WatchStart::kChanged` when the file at the path is no longer the
identity read (R3), and `Path` gives where the file is (R7). The
framework acts on both at once, inside the effect that made the call.
This changes the spec's watcher API only as R3 now says.

**The framework gains tracking without an ABI break.** No virtual is added
to `DocumentFiles` and no member to `DocumentOptions`. Today's
`DocumentController` constructor opens the system watcher and the app's
recent store itself; a new constructor overload takes a `FileWatcher` and a
`RecentStore`, which tests and a third-party app may give. Everything else
is behind the pimpl. An app reports a window's later refusal of what
`Read` gave with the protected `Refused()` it already has, and that the
window holds it with a new non-virtual `Accepted()` (R33). See
[0038](../../adr/0038-document-read-replaces-an-open-documents-content.md).

**The pure state decides; the edge asks.** `DocumentState` gains tracking
events (Moved, Deleted, Changed, Located), the Changed alert, the reload
wait and recent-list effects; it asks where a file is with a `kLocate`
effect before each Save, Save window and recent write (R10), and the
controller answers from the watcher. Recent documents are a pure list with
a KDL reader and writer; the edge reads and writes `recent.kdl`.

**Reload is a keyed step.** The framework registers `Reload` through the
stack's `StandIns`, each reload under a key of its own, so a refusal that
comes later, the worker's want of memory, can drop it wherever it is
(R15). The undo library gains
`StandIns::Restore(key)`, which takes a keyed step back across the stack,
unrun, while it is still the latest step undone or redone, for an Undo or
Redo of Reload refused later, and for one whose `Read` fails at the call:
that reversal registers a twin doing what it did itself, not the
opposite, and returns `kChanged`, and the base `Document::Undo` and
`Redo`, and the framework's `OnAsked` handler through which the Edit
items and the toolkit's Super+Z reach them, call `Restore` once the
stack returns, putting the step back where it was (R15); a second
`Restore` returns false and changes nothing, so an override calling the
stack itself is still covered on the `OnAsked` path. Each reversal tells
the controller its record is the one whose `Read` ran last, and every
later answer (the put-back, a refusal, `Accepted()`) goes to that
record, not to the newest reload. A refusal belongs to a reload only
until the app calls `Document::Accepted()`, which Text Editor does from
the toolkit's word that the window holds what `Read` set
(`TextArea::OnHeld`) (R33); Spreadsheet's grid resends refused cells
(spreadsheet R49), so it reports no refusal once its window holds its
first cells.

**Text editing moves to the toolkit; the worker draws** (R39, R40, R44 to
R46). The worker's field and area editors, text keys and selection rules
move into the toolkit's core, over the toolkit's own copy of each text,
which becomes the model. Keys and presses for a field or area reach the
toolkit as input, are applied on the app's loop in order with everything
else, and leave a change for the worker: a field's whole text, or an
area's range and its replacement, with the caret and selection. Typing
steps become ordinary closures over the model, still keyed stand-ins so a
field's steps drop by key, merged by the keys' event times. See
[0039](../../adr/0039-text-editing-lives-in-the-app.md).

**For fields, areas and grids the worker keeps only drawing state.** It
edits nothing, a grid's selection included; switches, checkboxes, radio
groups and dividers still change in it, out of scope (R39). It keeps scroll places, the caret's blink, hover and
pressed looks (press counts are the toolkit's, a grid's too, ADR 0039),
because each is how something looks, and none changes what the app holds; keyboard focus
stays too, as out of this task's scope.

**Layout is the same code on both sides.** The worker's text layout
(`text_layout`, `text_paragraph`, `area_lines`, `area_layout`,
`area_layout_lines`, the `UnicodeText` port) is pure, over the
`TextShaper` and `UnicodeText` ports, so it moves to `<DS>/scene/`, which
the toolkit already compiles; FreeType's `Fonts`, the libunibreak edge and
`DescriptorFonts` move to `<DS>/text/` for both programs' edges. The
worker sends the app the theme text and font descriptors the core sent
it, and the toolkit takes the scale from `environment`'s `scale`, the one
the worker draws at, so it shapes with the same bytes at the same scale
and reaches the same glyph positions (R44). Each side lays out only what
it needs: the worker what it shows, the toolkit the paragraphs a vertical
move, a press or a page crosses. Paragraphs neither side has laid out
have estimated heights that differ between the two, so **layout agreement
holds per paragraph, never in whole-text y**: every position that crosses
the protocol is a paragraph's starting byte offset and a y within that
paragraph, which the side sending it has laid out. The worker still owns
scrolling, so the toolkit needs no scroll place but for Page Up and Page
Down, which it reads as the top shown paragraph and the y within it.

**A position is measured on the text the worker drew,** which trails the
model by the changes not yet answered, so a press queued behind typed
keys (R46) would land wrong on the newer text. An area's `text-pointer`
and `text-viewport` carry the `serial` of the text the worker last
applied; the toolkit lays out the named paragraph of that text (the
rope `area_pending` keeps for it, or the model when the serial is the
model's), takes the byte offset there, and maps it forward through the
later kept changes onto the model, as an offset before, inside or after
each replaced range. The worker's outbox never sends an `area-set` ahead
of a `kTextInput` message kept before it, so the rope is still kept when
the press arrives. A field has one paragraph and no serial: its press
maps by x onto the model's text.

**A worker refusal is rare and undone by serials the app owns.** Each
area change and set carries the toolkit's `serial`; a change also carries
`after`, the serial of the text it was made on. The worker applies a set
whenever it can hold it, and a change only when its `after` equals the
last serial it applied, ignoring any other; it answers the newest applied
(`area-set`, newest kept) and a refusal by serial. After `area-refused{n}`
the toolkit's model is back on the text of the last serial the worker
applied, so its next change carries that serial as `after`, and the
changes it sent after n, built on n, are ignored. The toolkit keeps, as
shared ropes, the text before each unanswered change, so a refusal puts
the area back in O(1) (R40). No serial exists for fields: their 1,024
bytes are always held.

**Menus have no item cap and scroll** (R42, R43). Every list of a menu's
items and separators crosses the protocol as its begin message carrying a
`count`, then `menu-items` batches of at most 32 (about 3 KB, under the
worker interface's 8,192 bytes), then `menu-items-end`; a submenu's
items follow as a list of their own, named by its item. No count bound
replaces the 32s: the toolkit, the workers and the desktop gather a list
through the memory they can get, a list one can't hold being dropped
whole (the toolkit gives `kNoMemory`; a worker and the desktop keep the
last list shown), and a list's batches don't count toward the
transaction's change limit.

**The display core holds no menu** (see
[0041](../../adr/0041-the-display-core-passes-menus-on-without-holding-them.md)).
An app's menus stay in its worker, which already gathers and checks
them. The core passes each batch on to the desktop's worker as it comes,
checking that batch alone and counting it against the begin's `count`,
and keeps of each app only what it acts on itself: the Settings flag and
the table of its enabled items' shortcuts, at most one item per
shortcut, so at most 70 (`ParseShortcut`'s 72 less Super+Q and
Super+W), built beside the old table as a set's batches pass and swapped
in at its end; a disabled item's shortcut is left out, so its key
reaches the window as now. When focus moves to an app, the core asks
that app's worker for its menus again with `send-menus`; the worker
answers without its app. A new begin for a target drops any list still
gathering for it in the desktop's worker's `ItemList`, and the core
sends no further batch of a list it stopped passing on, whether focus
moved or the desktop's worker could not take a batch. In the second case
the core asks again once the desktop's worker can take messages, at most
once per focus change or set. The desktop's worker's outbox keeps at
most 1,024 messages of the focused set for a desktop whose connection is
full and drops a larger set whole (R42); when the connection then
drains, the worker sends the core `menus-dropped`, and the core asks the
focused app for its menus again with `send-menus`, the set coming whole
from its `focused-app`. A `pick` goes to the app's worker, which
checks the item is held and enabled before sending `picked`, as the core
did, so a stale shortcut table picks nothing. The worker's `pop_up_menu`
builds both the desktop's menus and apps' pop-up menus (ADR 0027), so
scrolling is written once there, in a pure `menu_scroll`, and both gain
it; the toolkit's `PopUpMenu` and the desktop only lose the cap.

**A submenu is a window the desktop's worker opens itself,** under a
window id the toolkit reserves when the desktop makes the menu window, so
hover opens it without waiting on any app. See
[0040](../../adr/0040-a-submenu-is-a-window-the-desktops-worker-opens.md).

Not chosen:

- **A new virtual on `DocumentFiles` for watching, or a watcher member in
  `DocumentOptions`:** breaks every implementer or the struct's layout.
- **An epoll or eventfd beside inotify, so a change `Watch` finds is
  queued and wakes the loop:** three descriptors where Q3 allows one.
- **A submenu's items inline in its item, under a total cap:** a menu
  of about 85 entries would overflow `focused-menu`; batches remove the
  limit instead of moving it.
- **The core gathering each app's menus, under a per-worker byte
  budget:** in 0041.
- **Raising the worker interface's message size:** only moves the cap.
- **Fanotify:** needs `CAP_SYS_ADMIN`; no requirement needs it.
- **The worker reporting layout to the app, or the app sending placed
  lines:** in 0039.
- **The editing cores shared between worker and toolkit,** in
  `<DS>/scene/`: the worker no longer edits, so they would be dead code
  there; only layout is used by both.
- **A second window per submenu made by the desktop app on hover:** opening
  waits on the desktop's turn, against R36's "at once".
- **The recent list in the app framework's own KDL parser:** the project's
  parser, `org.solibre.kdl`, is compiled in and hidden by the version
  script, as file-operations does.

## Components

All C++ is C++23 without exceptions or RTTI. Entry headers name standard
headers and the entry headers the Boundary rules allow.

### File watcher: `<FO>`

- **Job:** R1 to R7.
- **Depends on:** the standard library, Linux's inotify; its own `sys/`
  descriptors.
- **Interface,** namespace `solibre::fileoperations`, in
  `include/solibre/file-operations/watcher.h`:
  - `Identity`, the one `ports.h` already exports, which `watcher.h`
    includes; `WatchKey`
    (`std::uint64_t`); `WatchReport{key, kind, path}`, `kind` one of
    `kMoved` (with `path`), `kDeleted`, `kChanged`.
  - `FileWatcher` (abstract, no data): `Descriptor() const -> int` (R4);
    `Watch(path, Identity, WatchKey) -> std::expected<WatchStart, int>`,
    `WatchStart` `kSame` or `kChanged`, the watch then of the file now
    there (R3, R5);
    `Follow(WatchKey, path) -> std::expected<void, int>` (R6);
    `Path(WatchKey) -> std::optional<std::string>`, none when the file has
    no name left or the key watches nothing (R7); `End(WatchKey)`;
    `TakeReports() -> std::vector<WatchReport>`, never blocking (R4).
  - `SysFileWatcher final : FileWatcher`, `static Open() ->
    std::expected<std::unique_ptr<SysFileWatcher>, int>` (inotify with
    `IN_NONBLOCK | IN_CLOEXEC`; no I/O in a constructor).
  - Private: `core/watch_events.{h,cc}`: `Decide(mask, Facts) ->
    std::optional<WatchReport::Kind>`, R2's table over the event mask, the
    link count, whether a file is at the last path and whether an
    `IN_MODIFY` came since the last report. `sys/system_watcher.cc`: a
    watch is an `O_PATH | O_NOFOLLOW` open of the path, checked against the
    identity, and `inotify_add_watch` of `/proc/self/fd/<n>` with
    `IN_MOVE_SELF | IN_ATTRIB | IN_MODIFY | IN_CLOSE_WRITE | IN_DELETE_SELF`;
    a file that isn't regular is refused with `EINVAL`. The path is
    `readlink` of the same link, taken only when it fits the buffer and
    `lstat` of it gives the watch's identity; otherwise, with the link
    count above 0, the last path given (R7), and an `IN_MOVE_SELF` whose
    link fails that check is reported as nothing, `Path` or the next event
    giving the path. A Changed by rename-over
    re-watches the file at the last path when it is a regular file, and is
    Deleted when it isn't. Each watch keeps the path, modification time
    and size of its last report (or its start); on `IN_Q_OVERFLOW` (watch
    descriptor -1) every watch is checked again (`fstat` of its
    descriptor, `readlink` and `lstat`) and `Decide`'s overflow case gives
    Moved, Deleted or Changed from what differs (R2). Events of a watch descriptor
    that no longer maps to a key (after `Follow` or `End`) are dropped, so
    a save's swap reports nothing (R6, R12).
  - `file-operations.map` exports the new names in
    `SOLIBRE_FILE_OPERATIONS_0`.
- **Entry points:** `watcher.h`. Test support: `tests/support/fake_watcher.h`
  (`FakeFileWatcher`: queued reports, paths set by the test).

### Undo library: `<U>`

- **Job:** R15's put-back.
- **Interface:** `stand_ins.h`: `Restore(StepKey) -> bool`: the keyed step
  `key`, when it is the latest step undone (top of the redo side) or redone
  (top of the undo side), goes back to the other side unrun; false, with
  nothing changed, otherwise. Named owner ranges beside `StepKey`:
  `kAppFrameworkOwner` (1), `kFirstAppOwner` (2) to `kLastAppOwner`
  (2^32 - 1), free for apps, and `kFirstToolkitOwner` (2^32, window above
  node); the toolkit and the framework key their steps with their own
  constant. `undo_stack.h`: `SetByteLimit(std::size_t bytes)` (0 for
  none) and `HeldBytes() const -> std::size_t` beside `SetLimit` (R47);
  `stand_ins.h`: `Fits(std::size_t bytes) const -> bool` (R40). The memory
  library's `FallibleVector::GrowthBytes(count)` and
  `FallibleText::GrowthBytes(added)` give the room a reserve would take,
  doubling included, which `TypingRecord::GrowthBytes` passes to `Fits`.
  `UndoSteps` wraps the port it is given in a private `CountingPort`,
  which adds and subtracts each block's size; the stack's `Memory()`, and
  so `StandIns().Memory()`, is that wrapper, no longer the given port, so
  everything allocated through it is counted (nodes, reversal blocks,
  the stack's spare room, Reload's `FallibleText`s, reserved or in a
  step) with no per-step record. When a new step is placed or a merge
  grows one, but not while an Undo or Redo runs, nor at an allocation,
  `EnforceLimit` drops the oldest undo step and measures again while the
  count or the held bytes pass a limit, never the newest step nor a redo
  step, losing the clean mark as `DropOldest` does now; `SetLimit` and
  `SetByteLimit` enforce at once. Step data held elsewhere is not
  counted, so the toolkit's typing records, and the
  framework's reload texts, are allocated through `StandIns().Memory()`;
  Spreadsheet's own pool isn't, its own 100-step limit bounding it.
  Exported in `SOLIBRE_UNDO_0`.
- **Entry points:** as now.

### Shared text layout: `<DS>/scene/` and `<DS>/text/`

- **Job:** R44: one layout for the toolkit and the worker.
- **Interface:** moved, not rewritten: `text_layout`, `text_paragraph`,
  `area_lines`, `area_layout`, `area_layout_lines` and `unicode.h` (the
  `UnicodeText` port) from `<DS>/display-worker/core/` to `<DS>/scene/`,
  pure, over `drawing/glyphs.h`'s `TextShaper`; `keysyms.h` likewise, for
  the toolkit's keys. `<DS>/text/`: `fonts` (FreeType, HarfBuzz) as now;
  `unicode` (libunibreak and SheenBidi, from the worker's `sys/unicode`)
  and `descriptor_fonts` (from the worker's `sys/fonts`), each an edge
  both programs compile. The layout's comments say both sides lay out
  only what they need (text-editor R45).
- **Entry points:** the headers named, for the worker and the toolkit.

### Toolkit text editing: `<K>`

- **Job:** R39, R40, R44 to R46, Q5.
- **Interface:**
  - `core/field_editor`, `core/area_editor`, `core/text_keys`,
    `core/selection` (moved from the worker's core): each applies a key,
    press, drag or Typing step's change to the model, over the shared
    layout, and gives the change to send. `press_counter` is the toolkit's
    (it counts a field's and an area's presses by their event times, ADR
    0039); `caret_blink` stays in the worker (R45).
  - `core/area_copy` becomes the area's model alone: the text
    (`TextRope`), caret and selection, and the serial of the text it
    holds. `core/area_view` (new): the layout cache and the shown width,
    height and top (paragraph and y) the worker last told.
    `core/area_pending` (new): the ropes before each unanswered change by
    serial, with each change's `after`; `Refused(serial)` gives the rope,
    caret and selection before that serial, for `area_copy` to put back,
    and drops the later ones; `TextAt(serial)` gives the rope of a kept
    serial, and `MapForward(serial, offset)` carries an offset on it
    through the later changes onto the model (a press or viewport on
    older text); `Set` (newest applied) frees the older
    ropes. `core/node_state`: a field's model, its text, caret and
    selection, with no `seen`.
  - `core/text_input` (new): routes each `key` with a field or area
    `focus`, each `text-pointer` and each `text-focus`, to its editor, in
    the order they came; Enter in a field gives `OnSubmit` as `submitted`
    did; a field's `text-focus{focused: false}` calls
    `TypingSteps::Forget` for it (R40).
  - `core/typing_steps`: `TypingSteps(undo::UndoStack &, TextModel &)`,
    where the port `TextModel` (replacing `TextHistory`) applies a change
    to a field's or area's model and sends it. `OnEdit(FieldKey, Change,
    time)` registers a Typing step through `StandIns`, or merges it into
    the field's run while each is a printable insertion at the caret, the
    keys' times are within 1 second, and no break came; `BreakAll`,
    `Forget`, `ForgetWindow` as now; `Dropped(FieldKey, after)` drops the
    steps made after a refused serial (`StandIns::DropIf`); an edit whose
    step can't be held calls `DropIf` for the field's older steps and
    `LoseClean`. A step holds a shared record (start, removed, inserted,
    carets), which the run's merge grows through the memory port; its
    reversal applies to the model at once and registers the opposite.
  - `core/dispatch`: before each message R51 lists as ending runs, every
    link's `BreakAll`; `key`, `text-pointer` and `text-focus` for a field
    or area to `text_input`; `area-set`, `area-refused` to
    `area_pending` and the model; `text-viewport` to `area_view`.
  - `core/text_layouts` (new): holds the `TextShaper` and `UnicodeText`
    ports the editors lay out with, made through the core-owned port
    `TextFontsMaker` (`Make(theme text, font descriptors, scale)`) from
    `text-theme`, its `text-font`s and `environment`'s `scale`, again on
    each change of either; until they come, a vertical move or press waits
    in `text_input`. The descriptors stay owned fds in the message the
    application hands `TextFontsMaker`; `core/` names no FreeType type.
  - `sys/text_fonts` (new): implements `TextFontsMaker`: maps the font
    descriptors (`DescriptorFonts`) and makes `Fonts` and the Unicode
    edge behind the two ports; the application (`api/`) wires it into
    `text_layouts`. The toolkit shapes with `ShapeRun` alone, so it makes
    no glyph masks.
  - `api/stack_link`: `StackEvents` becomes `OnEdit`, `Dropped`, `Forget`,
    `ForgetWindow`.
  - `api/undo_registry`: a field or area kept out of every stack
    (`SetJoinsUndo(false)`) gets a stack of its own, limit 100, held by the
    registry until the node goes.
  - `text_field.h`, `text_area.h`: comments: `SetJoinsUndo` is
    toolkit-side; `TextArea::SetText` replaces the text, caret and
    selection at once, leaving the steps (R40); `OnRefused` is given only
    `kNoMemory` (`AreaRefusal::kStale` stays declared, never given).
    One new non-virtual member, `TextArea::OnHeld(handler)`,
    run when `area-set` names the serial of the latest `SetText` and no
    later set waits unsent (R33); its handler lives in the application's
    node state, so no layout changes. Both answers follow one rule, said
    in both comments: a hold or refusal of a set older than the latest
    `SetText` is reported to neither handler, the latest set's own answer
    deciding; `OnRefused` reports a refusal of the latest set or of a
    change made after it.
  - `core/grid_editor` (moved from the worker): the grid's selection, its
    pending edit, commit texts and open edit, applying the grid's keys and
    presses (spreadsheet R16, R19, R20, R22) in `core/grid_copy`, the open
    and pending edit over `field_editor`; it calls `grid.h`'s callbacks
    where a `grid-event` called them, and sends
    the selection and edit to draw. `grid.h` keeps its members (R39).
- **Entry points:** as now.

### Toolkit menus and app id: `<K>`

- **Job:** R27 (the app id), R29, R42.
- **Interface:**
  - `menu.h`: new `Submenu final` (owned by the application's pimpl, so no
    public class changes layout): `AddItem`, `AddSeparator`, `RemoveAt(index)`,
    `Size()`, as `Menu`'s; `Menu::AddSubmenu(title) ->
    std::expected<std::pair<std::reference_wrapper<MenuItem>,
    std::reference_wrapper<Submenu>>, Error>`, `Menu::RemoveAt(index)`,
    `Menu::Size()`. The submenu item is a `MenuItem`: `SetTitle`,
    `SetEnabled`; `SetShortcut` gives `kOutOfRange`. `RemoveAt` of no entry,
    a submenu in a submenu: `kOutOfRange`; an entry it can't hold:
    `kNoMemory` (R29, R42).
  - `core/menu_model`: entries of three kinds, checked whole by
    `CheckMenus` before any change; `Flush` and `Replay` give each menu
    as its begin, batches and end (`core/item_batches`, new, shared with
    the pop-up's and menu window's sends).
  - `pop_up_menu.h`, `core/pop_up_items`: the 32 cap goes, memory alone
    bounding a menu and an empty one still `kOutOfRange` (R42), `Select`
    following; pop-up menus gain no submenu names.
  - `desktop.h` (desktop-only, so no app can misuse it): new
    `MenuWindowItem{title, enabled, shortcut}` (an empty title a
    separator) and `MenuWindowSubmenu{at, items}`, `at` the place in the
    menu of the item that becomes the submenu item; a new overload
    `CreateMenuWindow(anchor, PopUpMenuCore &menu,
    std::vector<MenuWindowSubmenu> submenus, std::function<void(std::size_t
    at, std::size_t item)> on_submenu_pick)`, which reserves a second
    window id and sends the submenus' lists; a pick in a submenu calls
    `on_submenu_pick` and closes both windows, `menu` then giving no
    answer (R29, R36, 0040). `kOutOfRange` for an `at` past the menu or
    a separator's place.
  - `application.h`: `AppId() const -> std::optional<std::string>`, the
    latest `environment`'s `about.id`, none when no bundle started the app
    (ADR 0023).
- **Entry points:** as now.

### Scene rules: `<DS>/scene/`

- **Job:** R29's, R42's and R46's shared rules.
- **Interface:** `menus.h`: `MenuItemSpec` gains `submenu` (a
  `std::vector<MenuItemSpec>`) and `is_submenu`; `CheckMenus` and
  `CheckPopUpItems` refuse nesting, a submenu in a pop-up, an empty pop-up
  (`kMaxMenuItems` goes, with no count in its place), a shortcut on a
  submenu item, and ids or shortcuts held twice across
  a menu and its submenus; `kMaxPopUpHeight` goes, a pop-up's height being
  the screen's at most (R43). `ItemList` (new, pure): gathers a begin, its
  batches and its end into one list, refusing a count that doesn't add
  up and giving want of memory as its own result; the workers use it, the
  core only `ItemCount` (new, pure), which counts a list's batches
  against its begin. `kept_messages`: `kUndoAsked` and the grid's events go;
  new `kTextInput` (a `key`, `text-pointer`, `text-focus` or
  `grid-pointer` for a field, area or grid), up to 1,024 in order,
  counted apart from `picked`, a drag following a kept drag of the same
  press replacing it (R46); new `kTextViewport` and `kAreaSet`, the
  newest of each node only. `limits.h`:
  `kMaxUndoSteps` goes (the toolkit's own stacks keep the 100).

### Scene worker: `<DS>/display-worker/`

- **Job:** R36, R39, R42, R43, R45, R46.
- **Interface:** `menu_scroll` (new, pure): a menu's room, its shown
  range, the arrow rows, the 50 ms steps on an arrow and a scroll's move,
  clamped (R43); `pop_up_menu` builds only the shown items and the arrow
  rows, for the desktop's menu windows, their submenus and apps' pop-ups
  alike, rebuilding on a scroll; the arrow timer is the worker's, as the
  caret blink's. `pop_up_menu`: a submenu item drawn with `›` in its
  shortcut column (R36); `submenu_window` (new): opens the submenu in the
  reserved window on hover or click, places it as R36 says from the screen
  size, closes it on hover elsewhere, and destroys it with its menu window.
  `scene_tree` holds the app's menus as now, gathered by `ItemList`;
  `worker` sends them again (`MenuSet`) on `send-menus`, and checks a
  `pick`'s item is held and enabled before sending `picked`.
- **Text:** `field_editor`, `area_editor`, `text_keys`, `selection` and
  `undo_history.h` go (to the toolkit, or gone). New `drawn_text` (pure):
  a field's or area's copy to draw, its caret and selection, applying
  `set-field-text`, `set-area-text`, `change-area-text` (by `after`, as
  the Approach says, refusing one it can't hold) and `set-caret`; at
  decoding, a field text over 1,024 bytes or not UTF-8, a caret or anchor
  past the end or off a character boundary, and a range outside the text
  held are protocol errors, the caret and anchor checked against the text
  after the change;
  revealing the caret by the shared layout, and turning a press or drag
  into the pressed visual line's paragraph start and the x and y within
  that paragraph, with a press count of 1 (the toolkit counts); while a drag is
  held above or below an area, it scrolls it every 50 ms, each step
  sending a drag `text-pointer` at the pointer's place in the new
  scroll (Press flow).
  `area_edits` keeps the pending and committed trees per transaction, now
  of changes the app sent. `interaction`: a key on a focused field or area
  goes to the app as `key` with its time, a press, drag or release as
  `text-pointer`, and a field's or area's gain or loss of keyboard focus
  as `text-focus`; `caret_blink` counts them as now. `app_outbox`: no door
  and no `text-step`; `text-viewport` after a resize or scroll; `area-set`
  after each commit that applied to an area, never ahead of a
  `kTextInput` message kept before it. On join and each theme
  change, the outbox sends `text-theme` and its `text-font`s from the
  `theme` and `font` the core sent.
- **Grid** (R39): `grid_editor` goes to the toolkit. `grid_view` draws
  the selection, the pending text and the open edit's field (by
  `drawn_text`) the app sends, keeps the grid's scroll, scrolling the least
  to show the cell each `select-cell` names (R45), and forwards keys as
  `key` and presses as `grid-pointer`; `scroll-to-row` stays.

### Display core: `<DS>/display-core/`

- **Job:** R29, R42, R43.
- **Interface:** `workers`: a desktop holds three `menu` windows at most
  (two before); a `menu` window owned by a `menu` window is accepted
  (ADR 0040, amending 0024); a worker's `menu` set is never held: each
  batch is checked alone, counted by `ItemCount` and, for the focused
  app, sent on to the desktop's worker as `focused-menu`'s batch, a set
  the desktop's worker can't take being asked for again. `app_model`
  keeps each app's Settings flag and `MenuShortcuts` (new, pure: at most
  70 shortcut-to-item pairs of enabled items, a set's new table built as its batches pass
  and swapped in at its end) in place of `AppMenus`; `shortcuts` matches
  against it; `app_sessions` sends `send-menus` to the newly focused
  app's worker and passes a `pick` to the app's worker unchecked but for
  its id's range. A pop-up's size is checked against the screen, not 32
  items.

### Protocol: `<DS>/protocol/`

- **Job:** the spec's Menu and Text protocols, at app 10 and worker 9, or
  the next numbers if toolkit-polish merges first (worker 9 only for
  menus: the text change is the `app` interface's).
- **Interface:** `app.kdl` 10: `set-menu`, `focused-menu`, `open-pop-up`
  and a `menu` window's `create-window` lose `items` and gain `count`
  (u32, bound by memory alone); new `menu-items` (both ways): `target` (the menu, window
  or pop-up the begin named), `list` (0 for its own items, else the
  submenu item's id), `items` (at most 32 `menu-item`s); new
  `menu-items-end`: `target`; a submenu's list begins with its item's
  `menu-item` and its own count. `menu-item` gains `submenu` bool;
  `create-window` gains `submenu-window` (-1 or an id).
  Text: `key` gains `time` (u64 ms); new `text-pointer` (worker):
  `window`, `node`, `kind` (press, drag, release), `paragraph` (u64, the
  byte offset where the pressed visual line's paragraph starts), `x`, `y`
  (device pixels within that paragraph, from its top and the text's left
  edge), `serial` (an area's last applied text, 0 for a field), `count`,
  `modifiers`, `time`; new `text-focus` (worker):
  `window`, `node`, `focused` bool; new `text-viewport` (worker):
  `window`, `node`, `width`, `height`, `top-paragraph` (u64, the byte
  offset where the top shown visual line's paragraph starts), `top-y`
  (device pixels within it), `serial` (as `text-pointer`'s); new
  `text-theme` (worker): `text` (memfd),
  `variant`, `fonts`, then `text-font` (worker): `font` (fd), as
  `worker.kdl`'s `theme` and `font`, the scale being `environment`'s;
  new `set-field-text` (app): `window`, `node`, `text`
  (at most 1,024 bytes), `caret`, `anchor`; new `change-area-text` (app):
  `window`, `node`, `serial`, `after`, `start`, `end`, `text` (inline to 8,192
  bytes) or `text-memfd`, `caret`, `anchor`; new `set-caret` (app):
  `window`, `node`, `caret`, `anchor` (u64 byte offsets);
  `set-area-text` swaps `seen` for `serial`; `area-set` and `area-refused`
  gain `serial`, `reason` keeping only `memory`. Gone: `edited`,
  `area-edited`, `submitted`, `undo-text`, `text-break`, `text-step`,
  `undo-asked`, `set-field`'s `seen`, and `joins-undo`; the toolkit's
  sends of `set-field` keep its other properties. Grid: `grid-event`
  goes; new `grid-pointer` (worker): `window`, `node`, `kind`, `row` and
  `column` under the point (-1 past the last), `count`, `modifiers`,
  `time`; `select-cell`, `open-edit` and `end-edit` lose their seen serials
  and become what to draw, `select-cell` also revealing the cell, the open
  edit's text and caret coming by `set-field-text` and `set-caret` on its
  field. `worker.kdl` 9: `menu` and
  `focused-menu` take the same `count`, `menu-items` and
  `menu-items-end`, and `menu-item` the `submenu` flag; new `send-menus`
  (core): the worker sends its app's `menu` set again; new
  `menus-dropped` (worker): the desktop's worker dropped a focused set it
  could not keep, and the core asks the focused app for its menus again;
  `window` of kind
  `menu` may name a `menu` owner.

### Desktop: `<DT>`

- **Job:** R29, R36, R42.
- **Interface:** `core/menu_content`: `Item` gains `submenu` items, and no
  count is capped (the menu window's own scroll is the worker's, R43);
  `menu_view`: passes them as `MenuWindowSubmenu`s to the
  `CreateMenuWindow` overload; a pick's place, or a submenu pick's `at`
  and item, maps to the app's item id and `Desktop::Pick`, as now.
  `core/about_content`'s `EditionOf` moves to `<SK>/kit/edition.{h,cc}`,
  the desktop and the app framework calling it (one rule, R27).

### App framework core: `<AF>/core/`

- **Job:** R8 to R27, R33 to R35's decisions.
- **Interface:**
  - `document_state` (+ `document_state_tracking.cc`): `OpenDocument` gains
    `tracked`, `deleted`, `pending_changed`, `held`; events `Moved(doc, path)`,
    `Deleted(doc)`, `Changed(doc)`, `Located(doc, Location)` (a path, or no
    name), `Reloaded(doc, OpenResult)` (what the read of the file gave, as
    an open's), `Accepted(doc)` (sets `held`), `Refused(doc, of_reload)`,
    which decides R33's outcome: before `held` the window closes as now;
    after it, No memory shows and the window stays, edited when `of_reload`
    (the edge taking the reload's step back); `Wait::Action::kReload`;
    `AlertKind::kChanged` with `AlertButton::kKeepAsIs`, `kReload`; effects
    `kWatch`, `kFollow`, `kUnwatch`, `kLocate`, `kReload`, `kRecentAdd`,
    `kRecentMove`, `kRecentDrop`. Save, Save As and Close of a deleted
    document act as R11 says; R35's waiting alert is shown, dropped or
    raised as the other dialogs end. `Effect` gains `changed_flags`
    (edited, undoable), apart from `error`; the state sets edited, and the
    edge sets undoable from the snapshot's reservation before showing.
  - `alert_texts`: Changed's four rows (R34's flags: edited, undoable).
  - `recent_documents` (new): R20 to R25's list: `Add`, `Move`, `Drop`,
    `Clear`, `KeepExisting(exists)`, `Titles()` (R22's names and 64-byte
    cut).
  - `recent_file` (new): `ParseRecent(bytes)` and `FormatRecent(paths)`
    over `org.solibre.kdl` (Recent file).
  - `save_start` (new): R11's Save window start for a deleted document.
- **Entry points:** none; private.

### App framework edge: `<AF>/sys/`

- **Job:** R26, R27.
- **Interface:** `system_recent_store.{h,cc}`: the state folder from
  `<solibre/paths.h>`'s `users-user-library-state-editions-edition-id-bundle`,
  the built-in user, `kit::EditionOf` of `/virtual/processes/cmdline`
  (checked 1 to 64 of `a`-`z`, `0`-`9`, `-`) and the app id; folders made
  0700 by walking down from the home folder with `openat(O_DIRECTORY |
  O_NOFOLLOW)` and `mkdirat`, the app's own folder checked to be a
  directory the user owns, else the list kept in memory; `recent.kdl`
  read (no link followed, at most 64 KiB) and written
  whole (a 0600 temporary file renamed over it), both relative to that
  folder's descriptor.
- **Entry points:** none; private.

### App framework: `<AF>/api/` and its entry headers

- **Job:** R8 to R27, R33 to R35.
- **Interface,** namespace `solibre::appframework`:
  - `document.h`: `DocumentController(application, files, choosers, make,
    options, fileoperations::FileWatcher &watcher, RecentStore &recent)`,
    both outliving it; the first constructor's comment says it opens the
    system watcher (every document untracked when it can't) and
    `MakeRecentStore(application)`. `Document::Read`'s comment as R33
    says. `Document`'s own constructor sets
    its stack to `SetLimit(100)` and `SetByteLimit(250 MiB)` right after
    making it, before a subclass constructor's body runs, and `Bind`
    sets neither, so a limit the app sets in its constructor or later
    stays (R47). New protected non-virtual `Accepted()`: the window holds
    what was last set. `Refused()`'s comment: before the first `Accepted()`
    the window closes, as now; between a reload's `Read` and the next
    `Accepted()` it is R15's want of memory; at any other time No memory
    shows and the window stays (R33). `Undo()` and `Redo()` call
    `StandIns().Restore` for the record whose `Read` failed at the call
    once the stack returns; their comments say an override calling the
    stack itself gets that only through the Edit items and Super+Z
    (R15).
  - `recent_store.h` (new): `RecentStore` (abstract: `Load() ->
    std::vector<std::string>`, `Store(paths) -> bool`);
    `MakeRecentStore(toolkit::Application &) -> std::unique_ptr<RecentStore>`,
    the system's or, without an app id or a valid edition, one in memory.
  - Private: `api/document_tracking.cc`: a `DescriptorWatch` on the
    watcher's descriptor; doc ↔ `WatchKey`; carries `kWatch`, `kFollow`,
    `kUnwatch`, `kLocate` (`Path`, `TrashFolder()`), and gives reports to
    the state. `api/document_reload.cc`: R15, R34: the snapshot reserved as
    the alert shows (a `Write` into a `FallibleText` over the stack's
    memory, its outcome setting the alert's undoable flag), the press's
    settle, locate, read and `Read`, the bytes read copied into a
    `FallibleText` over the same memory, and `ReloadStep`, a
    shared record (snapshot, the bytes read, the document, refusable)
    under its own `StepKey`, registered by `StandIns::Register`; a block
    that can't be had is never given to `Read` as empty content. The
    document's controller `Entry` holds its reload records by `StepKey`
    (`weak_ptr`s), its reload count and `last_read`, the key of the
    record whose `Read` ran last: `Reload` sets it, and each reversal
    sets it to its own record through a hook into the controller as it
    runs. A no-step reload (R34) still makes a record, with no step,
    refusable until `Accepted()`. A `Read` that fails at the call or comes
    back refused (`Refused`) before `Accepted()` drops or restores
    `last_read`'s step as R15 says; `Accepted()` clears `last_read`'s
    refusable flag and gives the state `Accepted(doc)`; every refusal
    after the window first held its content calls `StandIns().LoseClean()`
    unless a restored step brings the clean mark back. Closing the
    document drops its `Entry`, and so all of this, at once. `api/open_recent.cc`:
    the `Open Recent` submenu, rebuilt on each change; picks open; Clear
    Menu.
  - `app-framework.map`: the new names in `SOLIBRE_APP_FRAMEWORK_0`.
- **Entry points:** the six headers. Test support: `documents_rig.h` builds
  the controller with `FakeFileWatcher` and `FakeRecentStore` (new,
  `tests/support/fake_recent_store.h`).

### Public headers reviewed

| Library | Change | Review |
| --- | --- | --- |
| File-operations | `watcher.h` | New names only; ports take no nullable pointer (ADR 0023). |
| Undo | `StandIns::Restore`, `StandIns::Fits`, owner constants, `UndoStack::SetByteLimit`, `UndoStack::HeldBytes` | Four exported members (`Fits` says whether bytes more keep the stack within its byte limit, so a typing run ends where its text's growth would pass it, R40) and `constexpr` names; `UndoStack` holds its state behind its pimpl, and `StandIns` lives in the stack's Impl, so no layout. The export map's `solibre::undo::*` covers them. |
| Memory | `GrowthBytes` on `FallibleVector` and `FallibleText` | New inline const members of the header-only library, no data member, no layout change; a typing run asks them, through `StandIns::Fits`, for the bytes its text's growth takes (R40). |
| App framework | constructor overload, `recent_store.h`, `Document::Accepted` | No virtual added, no data member, no layout change; an app that never calls `Accepted` keeps today's `Refused`; `Read`'s meaning per ADR 0038. The map's `solibre::appframework::*` covers them. |
| Toolkit | `MenuItemInfo` gains `is_submenu` and `submenu` (a layout change: it is reached only on the desktop's path, `kNotDesktop` for any other connection, as toolkit-polish's `checked` was, and the desktop is built with the toolkit, so no app built apart holds one), `Submenu`, `Menu::AddSubmenu`/`RemoveAt`/`Size`, `MenuWindowItem`, `MenuWindowSubmenu`, the `CreateMenuWindow` overload, `Application::AppId` (an optional, ADR 0023), `TextArea::OnHeld`; `TextField`, `TextArea` comments | New names; submenus of a menu window are on `desktop.h`'s desktop-only path, so `PopUpMenuCore` gains none; `MenuItem`, `PopUpMenu<T>`, `TextField`, `TextArea` keep their members; `Menu` keeps the layout it has on master (`application_`, `key_`, `items_`; ADR 0016): a menu's entry ids and its `Submenu` objects are held by the application's private state, keyed by the menu (`detail::MenuEntries`), and a test pins `sizeof(Menu)`; `Submenu` is a new class; `AreaRefusal::kStale` and `Error::kTooManyMenuItems` stay declared (values unshifted), never given. |

### Apps

- **Text Editor** (R28, R33): `Read` on a shown document sets the area's
  text, keeps the line ending read and updates the bar; `OnRefused` calls
  `Refused()`; the area's `OnHeld` calls `Accepted()`.
- **Spreadsheet** (R28, R33): `Read` on a shown document replaces the
  sheet and the grid's rows; its steps name cells by place, so they apply
  again once Undo Reload's `Read` has put the sheet back. The grid's
  first answer for the window's first cell sets decides as now: its
  `OnHeld` calls `Accepted()` once, its `OnRefused` `Refused()`; later
  answers call neither, the toolkit resending refused cells (spreadsheet
  R49).

### Overlap with toolkit-polish

Whichever merges second brings the other onto its model:

- **Protocol versions:** the second takes the next numbers (Menu protocol).
- **`text_area`:** polish's caret API reads `area_copy`'s caret, and its
  `area-caret` report (id 88) and its `kept_messages` kind go, the
  toolkit already holding the caret (R39).
- **`pop_up_menu`** (toolkit and worker): polish's check gutter and
  `menu-item.checkable` sit beside this task's submenu flag, batches and
  scrolling; one `menu-item` carries both.
- **Menus:** `MenuItem::SetChecked` and `IsChecked` beside `Submenu` and
  `RemoveAt`; polish's enabled-state ADR kept 0037, so this task's records are 0038 to 0041.

### Build, Gate, Documents

- **Makefile:** `<FO>` compiles `watcher` core and sys; `<AF>` compiles
  `org.solibre.kdl`'s core and `kit/edition.cc`; the desktop names `<SK>`;
  the toolkit compiles the moved layout, `<DS>/text/`'s `fonts.cc`,
  `unicode.cc` and `descriptor_fonts.cc`, and `<DS>/drawing/theme.cc`
  (which its `sys/text_fonts` names), and links
  FreeType, HarfBuzz, libunibreak and SheenBidi as the worker does, in
  its native test kinds and its image library alike, each library's
  manifest adding the toolkit to its `linkers` (ADR 0016);
  test kinds `file-operations-sys` gains `test_system_watcher`, new
  `app-framework` tests below.
- **Gate:** the Boundary rules' rules and breaches.
- **Documents:** ADRs 0038 to 0041 (0039 restating 0019's reason);
  0016's, 0018's, 0024's, 0027's and 0034's Status lines; the
  three libraries', the desktop's and the display service's docs (R30);
  `gui.md` (R31, its Not responding and Full control bullets included)
  and R31's `Now:` lines with change log rows, the 32-item lines
  of desktop, toolkit-parts and toolkit-showcase among them (R42); the glossary's Submenu, Stand-in step, Typing step and Text area.

## Boundary types

- **Watcher to framework:** `fileoperations::Identity` and `WatchKey`;
  `document_tracking` converts `FileId` to `Identity` and `DocId` to
  `WatchKey`, the one place.
- **Worker and toolkit:** `key`, `text-pointer` and `text-focus` become
  the editors' input in `dispatch`; an editor's `Change` leaves as
  `set-field-text`, `change-area-text` or `set-caret`; `text-theme` and
  `text-font` become `Fonts` in `sys/text_fonts`, the one place, behind
  `TextFontsMaker`. Positions cross as a paragraph's start and a y within
  it, never as whole-text y.
- **Framework to undo:** `StepKey{owner, detail}`: the framework's owner
  is `kAppFrameworkOwner`, its detail the document's id in the high 32
  bits and that document's reload count in the low 32, so each reload's
  step is dropped or restored alone; a refusal, a put-back and
  `Accepted()` find their record through the `Entry`'s `last_read` key.
- **Menus:** `Submenu` and its items become `MenuItemSpec`s in
  `menu_model`, and wire `menu-item`s with `submenu` in `desktop_events`.

## Flows

- **Open and save** (R3, R8, R12): `ReadDone` → `kWatch{doc, path, file}`
  → `FileWatcher::Watch` → on `kChanged`, `Changed(doc)` at once, in the
  same effect; `Written` → `kFollow` (or `kWatch` for a first save);
  `Gone`, `CloseDocument` → `kUnwatch`.
- **A report** (R9, R11, R13, R14, Q1): the loop → the watch → `TakeReports`
  → `Moved`, `Deleted` or `Changed` → retitle, recent effects, the Changed
  alert or its wait (R35).
- **Save** (R10): `Save`, or Save changes' Save on close or quit → `kSettle` → `Settled` → `kLocate` → `Path` →
  `Located` → `kWrite` at the current path, or R11's Save window, or R13's.
- **Reload** (R15, R34, R35): Changed → `kShowAlert{kChanged}`, the edge
  reserving the snapshot and setting undoable → Reload → `kSettle` →
  `kLocate` → `Located` (no name: R11, no read) → `kReload`, a Changed since
  the press dropped → snapshot `Write` → `Read`
  file → copy kept → `Document::Read` → `StandIns::Register("Reload")` →
  `SetClean` (which breaks typing runs) → `Reloaded` → later
  `Accepted()` ends its refusable time.
- **Undo Reload:** the Edit item or Super+Z → `OnAsked` →
  `Document::Undo` → the stack → the step's reversal → `Read(snapshot)`,
  registering its twin and setting `last_read` to its record; a failure
  now registers a twin of itself and marks the record, and `Document::Undo`
  (and `OnAsked` after it) calls `StandIns::Restore(last_read)` once the
  stack returns; `area-refused` before `Accepted()` →
  `StandIns::Restore(last_read)`.
- **Typing** (R39, R40, Q5): the core's `key` → worker `interaction` →
  `key{focus, time}` → toolkit `dispatch` → `text_input` → `area_editor`
  applies it to the model → `TypingSteps::OnEdit` → `StandIns::Register`
  or merge → `change-area-text{serial, after}` + `commit` → worker
  `drawn_text` → frame; `area-set{serial}` frees the kept rope.
- **A press or Down** (R44, R45): worker → `text-pointer{paragraph, x,
  y}` or `key` → `area_editor` over the shared layout of that paragraph
  at the last `text-viewport` width → `set-caret` → the worker reveals
  the caret and draws it. A drag held above or below the area → each
  50 ms scroll step → a drag `text-pointer` at the new place (coalesced
  as R46 says) → the selection extends.
- **Focus leaves a field** (R40): worker `interaction` →
  `text-focus{focused: false}`, in order with keys → `text_input` →
  `TypingSteps::Forget`.
- **Undo typing:** Super+Z or the Edit item → the stack → the reversal
  applies to the model → `change-area-text`.
- **A refusal** (R40): `area-refused{serial}` → `area_pending::Refused`
  → `area_copy` put back → `TypingSteps::Dropped` →
  `OnRefused(kNoMemory)`; the next change's `after` is the last applied
  serial.
- **Open Recent** (R19 to R27): Start → `RecentStore::Load` → parse →
  `KeepExisting` → the submenu; a recent effect → `kLocate` of each tracked
  document → the list → `Store` → the submenu rebuilt.
- **A long menu** (R42, R43): `menu_model::Flush` → `set-menu{count}`, its
  `menu-items` batches, `menu-items-end` → the worker's `ItemList` →
  `menu` batches → the core, batch by batch, keeping the shortcuts → the
  desktop's worker's `ItemList` → the desktop → its menu window's batches
  → `pop_up_menu` builds the shown range → an arrow row's timer or a
  scroll → `menu_scroll` → rebuilt. A focus change → `send-menus` → the
  newly focused app's worker sends its set again → the same path.
- **A submenu** (R29, R36): the app's `AddSubmenu` → `set-menu` → core →
  desktop's `focused-menu` → `CreateMenuWindow` with `submenu-window` →
  the desktop's worker opens the submenu window on hover → a pick →
  `pop-up-answer` → `Desktop::Pick` → the app's `picked`.

## State and concurrency

One thread per program, as now. The controller owns its watcher when it
opened it, and its `DescriptorWatch` goes before the watcher; each watch
ends with its document. A `ReloadStep` is held by its step's reversal
alone; the document's `Entry` keeps a `weak_ptr` by its `StepKey`, an
expired one meaning no reload's refusal, with the reload count,
`last_read` and nothing else per document beside it, so a close drops
them together; `held` is the state's.
The toolkit's run state lives in `TypingSteps`, a record in its steps,
each text, caret and selection in its field's or area's model, with the
area's kept ropes in `area_pending` until `area-set`; the worker's copy is drawn, never
edited, so the two never diverge but for R40's refusal. The worker's submenu
window lives no longer than its menu window. An app's menus live in its
worker, the desktop's worker and the desktop; the core holds one batch
at a time and each app's shortcut table. No library holds global
state.

## Errors

- **Watcher:** `std::expected<…, int>` with the system's error number;
  a failed watch leaves the document untracked, unseen (R8).
- **Recent store:** `Store` false leaves the list in memory, unseen
  (R26).
- **Reload:** read and `Read` failures show text-editor's open alerts;
  refusals as R15 says. **Undo:** `undo::Error`, as now.
- **Toolkit and worker:** a refused area change puts the area back and
  drops its later steps, calling `OnRefused(kNoMemory)` (R40); a change
  the toolkit can't hold in memory ends `Run` with `out of memory`, as an
  `area-edited` it couldn't hold does today; menus give
  `Error::kOutOfRange` (R29).

## Dependencies

No new library: the toolkit links FreeType, HarfBuzz, libunibreak and
SheenBidi, which the image already ships for the display service.
Guides: the brief's.

## Testing

- **`file-operations-core`:** `test_watch_events` (R2's table, the
  overflow's re-check over facts included, since a test can't overflow
  the queue on demand).
- **`file-operations-sys`:** `test_system_watcher`, on real files in a
  temporary folder: R2's cases (rename, move, delete, rename-over, write,
  chmod, cross-file-system as delete), R3, R5 (a FIFO refused), R6 after
  a safe save with a second watch's report still readable after
  `Follow`, R7 after a folder rename and after the name's removal with
  another hard link left (R32).
- **`undo-api`:** `test_stand_ins` gains `Restore`; `test_undo_stack`
  and core tests gain the byte limit (oldest dropped only as needed, an
  oversized newest kept alone, none, the clean mark lost, a merge passing
  it, a reservation held while a step joins, nothing dropped at an Undo
  or Redo, `HeldBytes`) (R47).
- **Toolkit:** the worker's editor tests move with the editors and run
  over the toolkit's model (R39); `test_typing_steps` over a fake
  `TextModel` (merge by event time, door, drop after a refusal, memory);
  `test_area_copy`, `test_area_view` and `test_area_pending` (kept
  ropes, refusal, the next change's `after`, `area-set` freeing,
  `MapForward` before, inside and after a range);
  `test_text_input` (order, waiting for fonts, a field's focus loss
  dropping its steps, keys typed then a press measured on the text
  before them landing where it was pressed); `test_layout_agreement`
  (R44: the toolkit's boundaries for press points and Up and Down against
  the worker's drawn layout over the layout tests' texts, scales 1 and
  2, and a text of more than 64 paragraphs scrolled past those both
  sides have laid out, each side laying out a different set);
  `test_undo_fields` (own stacks, rename field);
  `test_menus` and `test_menu_model` (R29, R42: 10,000 entries flushed in
  batches, an entry the memory port refuses giving `kNoMemory`);
  `test_pop_up_menu` (no 32 cap); `test_desktop` (the `CreateMenuWindow`
  overload, a submenu pick).
- **Display:** `test_item_list` (counts, batches, a short list refused);
  `test_menu_scroll` (room, arrows, steps, clamping, R43); worker tests
  for `drawn_text` (changes by `after`, refusal and the change after it,
  reveal, paragraph press points, drag scrolling sending drags, blink,
  R45), `kept_messages` (1,024 inputs, newest viewports, R46), the
  submenu window (R36), `send-menus` and a pick's check, a scrolled
  menu's render in both variants; core tests for the menu window count,
  a pop-up's screen bound, `MenuShortcuts` (70 pairs, the swap at a
  set's end, a disabled item's shortcut passing its key on), a
  10,000-item set passed on batch by batch with no item held after,
  `send-menus` on a focus change, a list cut short by a focus change or
  a full desktop worker, and one ask again once it can take messages;
  the worker's outbox keeping `area-set` behind earlier input.
- **Desktop:** `test_menu_content`, `test_desktop_views` (submenu render).
- **App framework:** `test_recent_documents`, `test_recent_file`,
  `test_document_state_tracking`, `test_alert_texts` (core); system store
  over a temporary folder (sys); `test_document_tracking`,
  `test_document_reload` (a reversal's failing `Read` leaving the step
  where it was, through `OnAsked` and a direct `Document::Undo`; two
  reloads, undone down to the first, whose `Read` then fails at the call
  and, apart, is refused later; two reloads refused apart, a refusal
  after `Accepted()` keeping the window, a no-step reload refused losing
  the clean mark, R34's no-undo alerts, a limit set in a `Document`
  constructor surviving `Bind`, the defaults of 100 steps and 250 MiB, a
  closed reloaded document leaving no record), `test_open_recent` over
  the fakes (api); `test_document_state_tracking` gains `Accepted` and
  `Refused`'s close-or-No-memory choice (core).
- **Apps:** Text Editor's and Spreadsheet's render tests of `Read` on a
  shown window and R40's acceptance.
- **Audit:** the smoke test (Q4); Q1 by `test_system_watcher`'s timing
  over the loop; Q5 by text-editor Q3's native measurement, now driving
  the toolkit and the worker in one process over an in-memory `app`
  connection, with the field case added.

## Traceability

| Id | Components |
| --- | --- |
| R1 | File watcher, Build |
| R2 | File watcher (`watch_events`, `system_watcher`) |
| R3 to R7 | File watcher |
| R8 | App framework core, App framework (`document_tracking`) |
| R9 | App framework core (`Moved`, `kShowSave`) |
| R10 | App framework core (`kLocate`), App framework (`document_tracking`) |
| R11 | App framework core (`Deleted`, `save_start`) |
| R12 | File watcher (`Follow`), App framework core (`kFollow`) |
| R13 | App framework core (`Located`), App framework (`TrashFolder`) |
| R14 | App framework core (`Changed`, `kChanged`) |
| R15 | App framework (`document_reload`), App framework core, Undo library |
| R16 to R18 | App framework core |
| R19 | App framework (`open_recent`), Toolkit menus |
| R20, R21 | App framework core (`recent_documents`, recent effects) |
| R22 | App framework core (`Titles`) |
| R23 to R25 | App framework core, App framework (`open_recent`) |
| R26 | App framework edge, App framework core (`recent_file`), App framework (`recent_store.h`) |
| R27 | App framework edge, Toolkit menus and app id (`AppId`), Desktop (`kit/edition`) |
| R28 | Apps, Testing |
| R29 | Toolkit menus, Scene rules, Display core, Protocol, Desktop, Scene worker |
| R30 | Documents |
| R31 | Documents |
| R32 | Testing |
| R33 | App framework (`document.h`, `Accepted`, `document_reload`), App framework core (`Accepted`, `Refused`, `held`), Toolkit text editing (`TextArea::OnHeld`), Apps |
| R34 | App framework (`document_reload`), App framework core (`alert_texts`) |
| R35 | App framework core |
| R36 | Scene worker (`pop_up_menu`, `submenu_window`) |
| R37 | Documents (ADR 0038) |
| R38 | Removed |
| R39 | Toolkit text editing (editors, `grid_editor`), Scene worker (text, grid), Protocol |
| R40 | Toolkit text editing (`typing_steps`, `area_copy`, `area_pending`, `text_input`), Scene worker (`drawn_text`, `interaction`), Protocol (`after`, `text-focus`) |
| R41 | Documents (ADR 0039) |
| R42 | Toolkit menus (`menu_model`, `item_batches`, `pop_up_items`), Scene rules (`ItemList`, `ItemCount`), Protocol (`send-menus`), Display core (`MenuShortcuts`), Desktop |
| R43 | Scene worker (`menu_scroll`, `pop_up_menu`), Display core (pop-up bound) |
| R44 | Shared text layout, Toolkit text editing (`text_layouts`, `area_view`, `area_pending::MapForward`, `sys/text_fonts`), Protocol (`text-theme`, `text-pointer`, `text-viewport`) |
| R45 | Scene worker (`drawn_text`, `caret_blink`) |
| R46 | Scene rules (`kept_messages`), Scene worker (`interaction`, `app_outbox`) |
| R47 | Undo library (`SetByteLimit`, `HeldBytes`, `CountingPort`, `EnforceLimit`), App framework (defaults in `Document`'s constructor), Toolkit text editing (`typing_steps`' records), Testing |
| Q1 | File watcher, App framework (`document_tracking`), Testing |
| Q2 | Public headers reviewed, Testing (audit) |
| Q3 | File watcher |
| Q4 | Gate, Testing |
| Q5 | Toolkit text editing, Shared text layout, Testing (audit) |

## Boundary rules

Each is a `check-lines.sh` rule or a `check-bundles.sh` mode, with a
breach patch in `scripts/breaches/` it refuses, landing in the first
batch.

- **File-operations names nothing above it** (`file-operations-no-toolkit`,
  R1): the pattern also refuses `solibre/app-framework/`. Breach:
  `<solibre/app-framework/document_files.h>` in `<FO>/sys/system_watcher.cc`.
- **Pure layers** (`library-core-include`): `<FO>/core/watch_events.*`
  name standard headers alone; `<AF>/core/` may also name `kdl.h` (in
  `recent_file.cc` only). Breach: `<sys/inotify.h>` in
  `<FO>/core/watch_events.cc`.
- **The service kit's edition rule** (`kit-escape`): `<AF>/sys/` may name
  `"kit/edition.h"` and nothing else of `<SK>`; the desktop's `core/` and
  `sys/` name it as they name `kit/` now. Breach: `"kit/unique_fd.h"` in
  `<AF>/sys/system_recent_store.cc`.
- **System headers only in edges** (`cxx-system-include`): `sys/inotify.h`
  and `/proc` paths only under `<FO>/sys/` and `<AF>/sys/`. Breach:
  `<sys/inotify.h>` in `<AF>/api/document_tracking.cc`.
- **Entry headers self-contained** (`library-public-include`): `watcher.h`
  names standard headers and `ports.h` alone; `document.h` may name `watcher.h`;
  `recent_store.h` standard, its own and `application.h`. Breach:
  `<solibre/toolkit/types.h>` in `watcher.h`.
- **The toolkit's includes** (`toolkit-escape`): no `solibre/app-framework/`
  and no `solibre/file-operations/watcher.h`; `core/` may also name
  `drawing/glyphs.h` and `drawing/geometry.h` (already allowed:
  `"scene/…"`, `"protocol/app.h"`), and `sys/`
  `text/(fonts|unicode|descriptor_fonts).h` and `drawing/theme.h`, so
  FreeType stays in the edge. Breaches: `watcher.h` in
  `<K>/api/application.cc`; `"text/fonts.h"` in
  `<K>/core/area_editor.cc`.
- **The shared layout is pure** (`scene-include`): the moved files may
  also name `drawing/glyphs.h` and `drawing/geometry.h`, which
  `area_lines.h` and `area_layout_lines.h` name now; `"protocol/app.h"`,
  which `text_layout.h` names, is already allowed; nothing else new.
  Breach: `"text/fonts.h"` in `<DS>/scene/text_layout.cc`.
- **Unicode libraries in one edge** (`unicode-include`): only
  `<DS>/text/unicode.cc`, where the worker's `sys/unicode.cc` was.
  Breach: `<linebreak.h>` in `<K>/core/area_editor.cc`.
- **The worker edits no text** (new `worker-no-editing`, R39): no include
  of `field_editor.h`, `area_editor.h`, `grid_editor.h`, `text_keys.h`,
  `selection.h`, `undo_history.h` or an `undo` library header under
  `<DS>/display-worker/`. Breach: `#include "field_editor.h"` in
  `<DS>/display-worker/core/interaction.cc`.
- **The core holds no menu** (new `core-no-menus`, R42, gui.md's Bounded
  core): no `AppMenus`, `MenuSpec` or `ItemList` under
  `<DS>/display-core/`. Breach: a `scene::AppMenus` member in
  `<DS>/display-core/core/app_model.h`.
- **Apps' includes** (`app-include`): Text Editor and Spreadsheet as now
  (they name no `watcher.h`). Breach: `<solibre/file-operations/watcher.h>`
  in `<TE>/text_document.cc`.
- **Each library behind its entry points** (`library-reach`): as now, now
  over the new files. Breach: a relative include of
  `org.solibre.app-framework/core/recent_documents.h` in
  `<TE>/run_text_editor.cc`.
- Outside each component, code and its tests use only its entry points
  and its `tests/support/`.

## Open questions

None.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-25 | File watcher, Boundary rules | `watcher.h` reuses `ports.h`'s `Identity`; the entry-header rule allows `ports.h` | spike-1 architecture-reviewer 8: `ports.h` already exports `Identity` |
| 2026-12-25 | File watcher, Testing | A path only where `lstat` finds the watched identity, else the last path; non-regular files refused, and a non-regular rename-over is Deleted | spike-1 bug-reviewer 7, security-reviewer 4, 5 |
| 2026-12-25 | File watcher, Testing | Each watch keeps its last path, modification time and size; `IN_Q_OVERFLOW` re-checks every watch | spike-1 bug-reviewer 12 |
| 2026-12-25 | File watcher | A Moved whose link fails the `lstat` check reports nothing | spike-2 spec-reviewer 4; spike fix notes |
| 2026-12-25 | Flows, App framework core | Reload locates first, and a Changed since its press is dropped at the read; `Reloaded` takes an open's result; `Accepted` and `Refused(doc, of_reload)` decide R33's outcome in the state | spike-1 bug-reviewer 9, 10, 14 |
| 2026-12-26 | Documents | This task's four records are numbered 0038 to 0041, after toolkit-polish's 0037, which merged first and keeps its number | toolkit-polish merged to master as 0037 |
| 2026-12-28 | Text protocol, Worker, Typing steps | The messages and fields the spec's Text protocol lists as gone are gone from `app.kdl` and the code: `edited`, `submitted`, `area-edited`, `undo-text`, `text-break`, `text-step`, `undo-asked`, the `undo-change` enum, `seen` of `set-field` and `set-area-text`, `joins-undo` of `set-field` and `set-text-area`; with them the worker's `AppOutbox` text barrier, `SceneTrees::ApplyEdit`, `IsModifierKey`, the kept `undo-asked`, and the toolkit's `TextHistory` and `TypingSteps::OnReport`. The interface versions stay app 11 and worker 10 (rising in place) | entry 24 (J step 4): the dead protocol of the worker's own editor and history |
| 2026-12-29 | Text protocol, Worker outbox, Typing steps | `area-refused`'s `stale` is gone (`memory` is value 0), as is `AreaRefusal::kStale`; the outbox keeps input in order to 1,024, the newest `text-viewport` per node, and `area-set` and `area-refused` apart; `EditSteps::Dropped` and `FieldTexts::AreaRefused` put an area back on the text before a refused change; `AreaCopy` keeps the serial of the text it holds apart from the newest serial taken; `NodeState::AnswerArea` and `AreaCopy::Answered` take the answer's serial. The interface versions stay | entry 22: R46, R40 |
| 2026-12-29 | Toolkit menus, Public headers | `Menu` keeps master's layout: its entry ids and `Submenu` objects live in the application's private state, not in `Menu` (the Q2 row said it gained `submenus_`); `AreaRefusal::kStale` stays declared, as the Q2 row says, so the 2026-12-29 row above means it is never given; a menu's entries each hold room from the memory port until they go, a removal needing none (R42) | rebuild-1 spec-reviewer 4, architecture-reviewer 7 |
| 2026-12-29 | Text protocol, Grid | `select-cell` and `open-edit` lose their `seen` field, as ADR 0039 says every `seen` goes (the grid's own serial gating stays inside the toolkit, between the editor and the app's handlers); the interface versions stay app 12 and worker 11, this task's | rebuild-1 project-docs-reviewer 4 |
| 2026-12-29 | R39, R45, Worker, Toolkit grid | The toolkit counts a grid's presses too, as ADR 0039 says: the worker sends every `grid-pointer` with a count of 1 and its `time` in milliseconds; the grid's input counts a press on the same place within 500 ms as the last one's count plus one (it was the worker's per-grid count, whatever the place); the worker keeps no press count | rebuild-1 project-docs-reviewer 2, architecture-reviewer 3 |
| 2026-12-29 | Approach, Undo, App framework, App framework core, Flows, Boundary types, Testing, Traceability | The spike's corrections brought over: a reversal whose `Read` fails registers a twin of itself and `Document::Undo`, `Redo` and `OnAsked` restore it; one `StepKey` per reload, kept in the document's `Entry` with `last_read`; `Document::Accepted()` from `TextArea::OnHeld` (Spreadsheet's first cell sets only) ends a reload's refusable time, a later refusal losing the clean mark and showing No memory; the edge reserves the snapshot as the alert shows and copies the bytes read into the stack's memory; Save changes' Save and Reload locate first; byte accounting by a `CountingPort`, `SetByteLimit`, `HeldBytes`, the defaults set in `Document`'s constructor; the state folder walked with `openat` and `O_NOFOLLOW`; the undo docs. The ADR numbers stay 0038 to 0041 | rebuild-1 spec-reviewer 1: plan entries 12, 14, 15, 16 named them and the diff against the spike showed them missing |
| 2026-12-29 | Public headers | The Toolkit row lists `MenuItemInfo`'s new `is_submenu` and `submenu`, with why the layout change is acceptable (desktop-only path, built with the toolkit) | rebuild-1 project-docs-reviewer 7 |
| 2026-12-29 | Undo, Public headers | `StandIns::Fits` (four exported members) and the memory library's `GrowthBytes`; `TypingRecord::GrowthBytes` is what the typing run asks `Fits`; ADR 0040 carries the `MenuItemInfo` reason | rebuild-2 architecture-reviewer, spec-reviewer 1 and 2, resource-leak-reviewer 1 |
