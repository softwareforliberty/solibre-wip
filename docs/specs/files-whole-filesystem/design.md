# Design: files-whole-filesystem

## Kind of software

- **Libraries** (the libraries guide), for the file-operations and
  file-chooser libraries: entry-point headers over a pure core, a system
  edge and the chooser's views, as file-libraries laid them out.
- **Desktop applications** (the desktop applications guide), for Files:
  its core (`core/`), its views and windows, and `main.cc`.
- **Build and test tooling:** a smoke step in Bash, one gate rule's header
  list. The Makefile is unchanged: the libraries' sources are wildcards.

`<FO>` is `src/libraries/org.solibre.file-operations`, `<FC>`
`src/libraries/org.solibre.file-chooser`, `<F>`
`src/applications/org.solibre.files`.

## Approach

**Reach becomes a value of two parts.** The chooser's `Reach` grows from
"with or without the Trash" to an extent, `kHome` or `kWhole`, and whether
the Trash is shown. `Reaches(reach, places, path)` stays the one rule every
route meets: a row, a place, a pin, the path bar, Go to Folder, Enclosing
Folder and a remembered window all end in `Browser::ShowFolder` or
`GoTo`, which ask it. Files makes its browsers whole with the Trash; the
Save and Open windows home without it, inside the library, so their entry
point gains nothing (R2, ADR 0030).

**Computer belongs to the chooser, not to the places.** `fileoperations`'
places stay the home folder's seven: the Trash's protected entries,
Files' pins and the Save window's Documents count them by index from 1.
The Computer button, the title of `/` and the path bar's first button come
from one name in the chooser's sidebar header, present exactly when the
extent is whole (R4, R5).

**Writable is the kernel's answer.** `FolderSource` gains `Writable(path)`,
which the edge answers with `faccessat(path, W_OK | X_OK)`: the kernel's
own check of permission bits, ACLs and a read-only mount (`EROFS`,
access(2)). Files' real and effective ids are the same (the seat helper's
process side sets them with `setresuid`, scene-workers), so no
`AT_EACCESS` is needed. The browser asks it at each read
of the folder and keeps the answer beside `Readable()` (R11).

**Enclosing Folder is a browser move,** beside Back and Forward:
`Browser::Enclosing()` names the folder, `ShowEnclosing()` shows it with
the folder it came from selected, `Navigation::Enclosing()` tells `shown`,
and Super+Up is a navigation key, which the Save and Open windows drop as
they drop Back and Forward (R7).

**The Trash's rule changes in one line:** a record's origin no longer
needs to be below the home folder (R16). Moving into the Trash is as
before, so a move across filesystems fails with its error: ADR 0047.

Not chosen:

- **Computer as place 0 of `kPlaces`:** shifts the indices three callers
  count from, and the chooser would hide a place it holds.
- **Writable from the entry's mode bits:** misses read-only mounts, group
  membership and ACLs; `statvfs` as well is a second call for less.
- **Refusing bad Go to Folder text with `kOutsideHome` at whole reach:**
  one reason would mean two things; `kNotPath` names the text's fault at
  both extents.
- **Super+Up as one of Files' own keys:** the navigation keys hold every
  key that moves through folders, so a chooser window drops it in the one
  place it drops the others.

## Components

All C++ is C++23 without exceptions or RTTI, as now. Entry points are each
library's headers in `include/solibre/<name>/` and Files' as today; the
one new header is the chooser's `reach.h`.

### File-operations core: `<FO>/core/`

- **Job:** R6's path rule, R16.
- **Depends on:** the standard library.
- **Interface:**
  - `path_text.h`: `IsRootOrPlain(path)`: `/`, or `IsPlain`. A shown
    folder's rule; an origin keeps `IsPlain`, which `/` isn't.
  - `trash.h`: `ValidOrigin(places, origin)`: at most 1,024 bytes,
    `IsPlain`, not at or below the Trash folder; `Below(origin, home)`
    goes ([Trash records](spec.md#trash-records)).
  - `ports.h`: `FolderSource::Writable(path) -> bool`, whether the `app`
    identity may make, rename and remove entries in the folder at `path`;
    false on any error.
- **Entry points:** as now.

### File-operations edge: `<FO>/sys/`

- **Job:** R11's query.
- **Depends on:** the core, libc.
- **Interface:** `SysFolders::Writable`: `faccessat(AT_FDCWD, path, W_OK |
  X_OK, 0) == 0`.
- **Entry points:** `system.h`, as now.

### File-operations test support: `<FO>/tests/support/`

- **Interface:** the fake `FolderSource` gains `unwritable`, a set of
  folders `Writable` refuses; every other folder is writable, so existing
  tests keep their meaning. `FileSystem`'s `failing["Move"] = EXDEV` is
  there already (R21).

### File-chooser core: `<FC>/core/`

- **Job:** R1 to R7's rules, R11's state, R13.
- **Depends on:** the standard library, file-operations' pure entry points.
- **Interface,** namespace `solibre::filechooser`:
  - `reach.h` (new): `enum class Extent {kHome, kWhole}`; `struct Reach
    {Extent extent; bool with_trash;}` with `==`; `Reaches(reach, places,
    path)`: `IsRootOrPlain(path)`, at or below the home folder unless the
    extent is whole, and not at or below the Trash folder unless
    `with_trash`. Moved from `browser.h`, which includes it: `sidebar.h`
    takes a `Reach` and `browser.h` includes `sidebar.h`, so `Reach` gets
    a header below both.
    - Now: files-whole-filesystem-minors R1: `Reaches` is defined in
      `core/reach.cc`, not `core/browser.cc`.
  - `sidebar.h`: `kComputerName` (`Computer`), the one spelling of the
    place, the title, the path bar's root and Files' Properties title. `SidebarButtons(places,
    pins, reach)`: at whole extent the Computer button (`/`, role
    `kPlace`) first, and every printable pin; at home extent pins below
    the home folder only, as now; the Trash when `with_trash`.
  - `browser.h`: `Browser(places, source, selection, reach)` as now, with
    the new `Reach`. `ShowFolder(path)` shows what `Reaches` reaches.
    `Title()`: `kComputerName` for `/`. `Writable()`, read with
    `Readable()` in each `Load`. `Crumbs()`: rooted at the Trash's
    `items/` in the Trash, else the home folder at or below it, else `/`
    labeled `kComputerName`, then a path bar button per folder. `Enclosing() ->
    std::optional<std::string>`: none at `/`, at the Trash's `items/` or
    where `Reaches` refuses the parent (the home folder, at home extent);
    else `Parent(Path())`. `ShowEnclosing() -> bool`: shows it as a change
    of folder adding to the history, with the entry it came from selected
    when shown. `Sidebar()` passes the reach.
  - `go_to.h`: `GoToReason {kOutsideHome, kNoFolder, kTrash, kNotPath}`, `kNotPath`
    last so the existing values stay (ADR 0016).
    `ShownText`: `~` or `~/p` at or below the home folder, else the path
    itself. `GoTo(text, folders, places, reach)`: `~`, `~/p` or an
    absolute path, trailing `/`s dropped but in `/`; not `IsRootOrPlain`
    is `kNotPath`; at home extent, outside the home folder before or after
    resolving is `kOutsideHome` as today; no resolve, or not a folder, is
    `kNoFolder`; a folder at or below the resolved home folder is given
    below `places.home`, else by its resolved path; then `kTrash` where
    `Reaches` refuses.
  - `navigation_keys.h`: `NavigationKey::kEnclosing`, Super+Up, under
    the same modifier rule.
- **Entry points:** the six core headers (`CHOOSER_CORE_HEADERS`) and
  `reach.h`.

### File-chooser views: `<FC>/views/`

- **Job:** R2, R5, R7's view.
- **Depends on:** the toolkit's public API, both libraries' pure entry
  points, its core.
- **Interface:**
  - `navigation.h`: `Navigation::Enclosing()`: `ShowEnclosing`, and
    `shown` when it moved, as `Back`. `Back`, `Forward` and Enter read the
    folder, so writability follows (R11).
  - `chooser_window` (private): its browser's reach is `{kHome, false}`;
    its key handler drops `kEnclosing` with `kBack` and `kForward`.
  - `messages.h` (private): `kNotPath` and `kOutsideHome` give `Only
    folders in your home folder can be shown`, unchanged (R2).
  - `path_bar`, `folder_view`: unchanged; they show `Crumbs()` and
    `Sidebar()` as given, so the sidebar selects Computer at `/` by its
    folder (R4).
- **Entry points:** as now.

### File-chooser test support: `<FC>/tests/support/`

- **Interface:** `FakeFolders` gains `unwritable`, as the file-operations
  fake.

### Files: `<F>/`

- **Job:** R1, R4, R6 to R13's app side.
- **Interface:**
  - `core/command.h`: `Command::kEnclosingFolder`, after `kForward`.
  - `core/menu_state.h`: `MenuFacts` gains `writable` and `can_enclose`;
    `MenuState` gains `enclosing_folder`. `MenuStateOf`: New Folder,
    Rename, Duplicate and Move to Trash also need `writable`; Enclosing
    Folder needs a target and `can_enclose`. Every key and click of R11
    already reaches `FilesMain::Execute`, which does nothing for a
    disabled item, so the menu state is their one gate. Open stays
    folder-or-document (R13).
  - `core/keys.h`: `KeyCommand::kEnclosingFolder` from
    `NavigationKeyOf`'s `kEnclosing`.
  - `core/texts.h`: `GoToLine`: `kNotPath` gives `Type a path that starts
    with / or ~`; `kOutsideHome`, which whole reach never gives, the same
    line, as `kTrash` keeps its line though reach with the Trash never
    gives it. `Files shows only folders in your home folder` goes.
    `PropertiesTitle` names `/` by `filechooser::kComputerName`, from the
    pure `sidebar.h` (R4).
  - `core/pins.h`: `CanAdd` drops "below the home folder" for "neither
    `/` nor the home folder", both places (R8).
  - `core/window_records.h`: `Start(FolderSource &)` in place of
    `FileSystem &`: a record's folder stays when it is `IsRootOrPlain`
    and `Count(folder, true, 0)` reads it, which opens it as a folder,
    never through a link; else the home folder (R9).
  - `files_window`: browser of `{kWhole, true}`; `GoEnclosing()` calls
    `navigation_.Enclosing()`; `OwnedCommand` maps the new key.
  - `files_menus`: the Go menu's `Enclosing Folder`, between Forward and
    Go to Folder…, no shortcut shown (files-app R41).
  - `files_main`: `FactsOf` sets `writable` and `can_enclose` from the
    target's browser; `Navigate` runs `kEnclosingFolder`; `Start` gets
    `ports_.folders`. `files_main.h`'s comment loses the home ceiling.
- **Entry points:** as now.

### Smoke flow: `scripts/on-audit/boot-smoke/desktop-rows.sh`

- **Job:** R22.
- **Interface:** a step after Files' first window: Super+Shift+G, type
  `/system/current`, Enter, `smoke::await_title current` within 5 seconds
  and a settle (ADR 0044); the same for `/virtual/devices` and
  `devices`; Super+Left twice and `smoke::await_title Home`. No screen is
  matched for the two folders. The title patterns that find Files'
  windows (`Home|Documents|…`) are untouched: the step ends at Home.
  Every reference screen showing a Files window is retaken, its sidebar
  gaining Computer.

### Documents

- **Job:** R17 to R20.
- **Interface:** ADR 0047 and 0017's status line (written with this
  design). R17's `Now:` lines and change log rows, and these the design
  finds: file-libraries R6 (Reach), file-libraries design's File-chooser
  core (`Reach`, `GoToRefusal`) and its Testing (`Reach`); files-app
  design's Files core (`pins`, `window_records`). Files' `docs/` (R19);
  the file-chooser library's reference (`reach.h`, `Reach`, `kNotPath`,
  the Save and Open windows' refusals) and the file-operations library's
  (`IsRootOrPlain`, `Writable`, the origin rule); `gui.md`'s Deferred;
  `docs/README.md` (this spec, ADR 0047); `.vibes/ideas/sandbox-vibe.md`
  (R20).

## Boundary types

- **App to the chooser:** a `Reach` value, given when a `Browser` is made;
  only Files makes one outside the library.
- **System to core:** `faccessat`'s result becomes `Writable`'s bool in
  `<FO>/sys`.
- **Core to view:** `Crumb`, `SidebarButton`, `GoToRefusal` as now, with
  `kNotPath`.

## Flows

- **Go to Folder in Files** (R6): Super+Shift+G → `Navigation::OpenGoTo`
  (field holds `ShownText`) → Enter → `GoTo(text, folders, places,
  {kWhole, true})` → `ShowFolder` → `Load` reads entries and `Writable` →
  `shown`; a refusal → `GoToLine` → the status message.
- **Enclosing Folder** (R7): Super+Up → `KeyCommandOf` →
  `kEnclosingFolder` → `FilesMain::Execute` (gate: `can_enclose`) →
  `FilesWindow::GoEnclosing` → `Navigation::Enclosing` →
  `Browser::ShowEnclosing` → `shown`, the view scrolled to the selection.
- **An operation in a read-only folder** (R11): any route → `Execute` →
  `MenuStateOf(writable = false)` → disabled → nothing.
- **Move to Trash from outside home** (R15, R16): as today:
  `Operations::MoveToTrash` writes the record, then `Move`; `EXDEV` drops
  the record and fails with files-app's line; Put Back meets the wider
  `ValidOrigin`.
- **Start** (R9): `FilesMain` → `WindowRecords::Start(folders)` → each
  record's folder kept or home → `FilesWindow::ApplyRecord` →
  `ShowFolder`.

## State and concurrency

One thread per program, as now. `Browser` owns its reach and the shown
folder's writability, replaced at each `Load`; a folder made read-only
after it is met by the operation's own failure. No library holds global
state.

## Errors

- **Ports:** `Writable` answers false for any error, so an operation is
  disabled where Files can't tell; the others as now.
- **Cores:** `GoToRefusal` gains `kNotPath`; operations' `Failure` as now.
- **Views:** Files' `texts` and the chooser's `messages.h` word them; an
  unreadable folder's line is the browser's, as today (R10).

## Dependencies

None new. Guides: C++, Bash, Make, as the brief gives.

## Testing

- **`file-operations-core`:** `IsRootOrPlain`; `ValidOrigin` for an origin
  outside the home folder, in the Trash, `/`, with `..`, of 1,025 bytes;
  Move to Trash and its undo from `/data/x` in the fake world, and
  `failing["Move"] = EXDEV` leaving no record (R15, R16).
- **`file-operations-sys`:** `Writable` on a scratch folder, a missing one
  and a file; a 0555 folder when the tests' identity isn't root, which
  passes every access check.
  - Now: files-whole-filesystem-minors R5: as root, the test asks as
    `nobody` in a forked child, so the 0555 folder is checked there too.
- **`file-chooser-core`:** `Reaches` at each extent; the browser at whole
  extent showing `/`, titled Computer, path bar buttons `Computer › system
  › current`, the home folder reached from `/users` titled Home with path
  bar buttons starting at Home (R3), `Writable` read on each read and own refresh, `Enclosing`
  at `/`, `items/`, below `items/`, the home folder at each extent; the
  sidebar at each extent, pins outside home; `GoTo`'s table at each
  extent: `/`, `/system/`, `~`, relative, `..`, a link out of home and
  one into it, a file (R6); `kEnclosing`; Open and the click of count 2
  doing nothing on `kOther` and `kLink` rows (R13).
- **`file-chooser-render`:** the Save and Open windows unchanged: no
  Computer, refusals' lines, Super+Up doing nothing (R2).
- **`files-core`:** `MenuStateOf` with `writable` false and
  `can_enclose`; `KeyCommandOf` Super+Up; `GoToLine`; `PropertiesTitle("/")`
  is `Computer Properties` (R4); `Pins::CanAdd` for
  `/`, the home folder, `/system`; `WindowRecords::Start` with a folder
  outside home, unreadable, gone, a file, `/` (R8, R9, R11).
- **`files-render`:** a window over the fakes at `/`, at an unreadable
  folder (R10), at an unwritable one with F2, Super+D, Super+Backspace,
  Super+Shift+N and the slow click doing nothing, Enclosing Folder's item
  and key, the `user` row of `/users` protected (R12).
- **Smoke** (R22) and **Q1** by hand in `make run`, the turn log around
  each turn recorded in the task's measurements. The task adds no timing
  test; any the build adds follows Q2.

## Traceability

| Id | Components |
| --- | --- |
| R1 | File-chooser core (`reach`, `browser`), Files (`files_window`) |
| R2 | File-chooser views (`chooser_window`, `messages`), File-chooser core (`reach`, `go_to`) |
| R3 | File-chooser core (`browser`, `go_to`) |
| R4 | File-chooser core (`sidebar`, `browser`), Files (`texts`) |
| R5 | File-chooser core (`browser` `Crumbs`) |
| R6 | File-chooser core (`go_to`), File-operations core (`path_text`), Files (`texts`) |
| R7 | File-chooser core (`browser`, `navigation_keys`), File-chooser views (`navigation`, `chooser_window`), Files (`command`, `keys`, `menu_state`, `files_menus`, `files_window`, `files_main`) |
| R8 | Files (`pins`), File-chooser core (`sidebar`) |
| R9 | Files (`window_records`, `files_main`) |
| R10 | File-chooser core (`browser`, unchanged) |
| R11 | File-operations core (`ports`), File-operations edge, File-chooser core (`browser`), Files (`menu_state`, `files_main`) |
| R12 | File-operations core (`trash`, unchanged), Testing |
| R13 | File-chooser core (`browser`, unchanged), Files (`menu_state`), Testing |
| R14 | File-operations edge (unchanged), Testing |
| R15 | File-operations core (unchanged), ADR 0047, Testing |
| R16 | File-operations core (`trash`) |
| R17, R19, R20 | Documents |
| R18 | Documents (ADR 0047, ADR 0017) |
| R21 | Testing, both libraries' test support |
| R22 | Smoke flow |
| Q1 | Testing (by hand) |
| Q2 | Testing |
| Q3 | Boundary rules, Testing |

## Boundary rules

Every rule file-libraries set holds unchanged, with one header list grown:

- **Pure layers and self-contained entry points**
  (`library-core-include`, `library-public-include`): `reach.h` joins
  `CHOOSER_CORE_HEADERS` in `check-lines.sh`, so it names only standard
  headers and file-operations' pure entry points. Breach:
  `library-public-include-reach.patch`, `<solibre/toolkit/list.h>` in
  `include/solibre/file-chooser/reach.h`, refused.
- **System headers only in edges** (`cxx-system-include`): `faccessat`'s
  `<unistd.h>` only in `<FO>/sys/`, as every system header.
- File-chooser names no Files header, and Files no private header of
  either library (`library-reach`).
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-31 | Files (`texts`), Testing | `PropertiesTitle` names `/` by `kComputerName`; `files-core` tests it. | Design review 1, architecture-reviewer 1 (spec R4). |
| 2027-01-01 | File-chooser core | `Reaches` is defined in `core/reach.cc`. | files-whole-filesystem-minors R1. |
| 2027-01-01 | Testing | The `file-operations-sys` Writable test asks as `nobody` when root. | files-whole-filesystem-minors R5. |
