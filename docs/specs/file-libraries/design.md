# Design: file-libraries

## Kind of software

- **Libraries** (the libraries guide), for the file-operations and
  file-chooser libraries: entry-point headers over hidden internals, a
  pure core with ports, a system edge, and for the chooser views over the
  toolkit; shared objects with a version script, as the toolkit is.
- **A system library** (the OS components guide), for the toolkit's stock
  icons: a port, its core rule and its edge, behind the public API.
- **Desktop applications** (the desktop applications guide), for Files,
  Text Editor and Spreadsheet, whose cores, views and edges stand.
- **Build, test and gate tooling:** the Makefile, test kinds, the gate's
  rules and checks, the edition image.

`<FO>` is `src/libraries/org.solibre.file-operations`, `<FC>`
`src/libraries/org.solibre.file-chooser`, `<T>` `src/icons/org.solibre.icons`,
`<F>` `src/applications/org.solibre.files`, `<TE>` Text Editor's and `<SS>`
Spreadsheet's bundle folders, `<K>` the toolkit's, `<P>`
`src/services/org.solibre.pinned-places`.

## Approach

**Move, don't rewrite.** Each library is laid out as the toolkit is: its
entry-point headers in `include/solibre/<name>/`, its sources in `core/`
(pure), `sys/` (the system edge) and, for the chooser, `views/` (over the
toolkit), with any private header beside its sources. A library compiles
with `-I<lib> -I<lib>/include`; every other bundle gets only
`-I<lib>/include`, so a private header fails to build outside it. The moved
headers become entry points where Files, Text Editor or Spreadsheet use
them, and private otherwise.

**Split by layer.** File-operations takes what has no toolkit: the ports of
folder reading and of the file system, `Places` and the Trash's folders,
path rules, entry kinds and every text of a size, date or count, names, the
operations with their undo steps, and the system edge. File-chooser takes
browsing: listing, sidebar places, the browser, Go to Folder's rule, the
views, navigation and the Save and Open windows. Files keeps its windows,
menus, keys, Undo, Properties, pins' rules, remembered windows and every
Files line of text (R8).

**Go to Folder and Back and Forward are one view,** `Navigation`, which owns
the path bar's slot: the path bar or the field, Enter's lookup, and the
history's moves. Files' window and the Save and Open windows each hold one
and turn its refusals into their own lines (R6, R7). The rule "never show a
folder at or below the Trash" is the browser's `Reach`, so every route, Go
to Folder, a row, a pin or the folder a window begins in, meets it once
(R6).

**Icons by name.** The chooser maps each entry kind and sidebar role to a
`toolkit::StockIcon`; the toolkit reads its rasters from the theme through
its `IconFiles` port, falling back to the default theme (R31). No app or
library passes a folder (R12). See [0031](../../adr/0031-icon-themes-are-a-kind-of-their-own.md).

**The pins adapter lives with the pins.** `PinnedPlacesStore`, the pins
port over the pinned-places client, moves from Files to `<P>/file_chooser/`
and is built into `libpinnedplaces.a`, which Files and Text Editor already
link; it names the chooser's pure `pins_port.h` only (R4, R11).

**Other bundles' tests link each library's native archive,** built by the
library's own target with the sanitizers and without coverage or mutation
instrumentation, so each library is measured by its own tests alone (R21,
R28). The library is a library and not toolkit:
[0030](../../adr/0030-the-file-chooser-is-a-library-not-part-of-the-toolkit.md).

Not chosen:

- **The pins adapter in the file-chooser bundle, outside its `.so`:** R4
  and R23 forbid a pinned-places header in any of its files.
- **A third bundle for the adapter:** a manifest, kind map line and rules
  for one 60-line class.
- **Other bundles' tests compiling the libraries' sources, as they do the
  toolkit's:** R21 refuses it, and the libraries' floors would count
  Files' tests.
- **A Go to Folder flag on Files' `GoTo`:** two callers' rules in one
  function; `Reach` names the one difference.

## Components

All C++ is C++23 without exceptions or RTTI. Entry-point headers name
standard headers and entry-point headers only, and carry their library's
export attribute (`export.h`), as the toolkit's do; the libraries build
with `-fvisibility=hidden`.

### File-operations core: `<FO>/core/`, its pure entry points

- **Job:** R1's pure part, R15, R16.
- **Depends on:** the standard library.
- **Interface,** namespace `solibre::fileoperations`, each a header of
  `include/solibre/file-operations/`:
  - `ports.h`: `Entry`, `Kind`, `kMostEntries`, `Identity`, `Described`,
    `Surveyed`, `Privacy`; `FolderSource` (`Read`, `Count`, and
    `Resolve(path) -> std::expected<Resolved, int>`, `Resolved{path,
    folder}`, the real path every link followed and whether it is a
    folder: Go to Folder's lookup, from Files' `FileSystem::Resolve`, which
    goes); `Clock`; `FileSystem` and `TrashRecords` as now.
  - `path_text.h`: `Parent`, `BaseName`, `Join`, `IsPlain`, `AtOrBelow`:
    the one definition of each (R15).
  - `places.h`: `kPlaces`, `Places{home, trash}`, `PlacesOf`, `PlacePath`,
    `TrashItems`, `TrashRecordsFolder`, `ShowsTrash`, `TrashShown`.
  - `entry_texts.h`: `kEllipsis`, `kDash`, `kHiddenHomeFolder`;
    `CountText(expected)`, the one count text (Files' `ItemsText` goes,
    R16); `SizeText`, `DateText`, `LongDateText`, `Printable`,
    `DisplayName`, `Lowered`; `EntryKind` and `EntryKindOf(entry)`,
    `KindText(EntryKind)` (files-app R25 and Kinds).
  - `entry_names.h`, `trash.h`, `operations.h` as Files' are today. Each
    operation hands the step that undoes it to the caller's `UndoPort`
    (`Keep(name, reverse)`, `Drop()`): that is R1's "returns an undo step
    that its caller keeps", and the library holds none. The port's comment
    becomes app-neutral: the caller keeps the step in whatever history it
    has (Files: its one-step toolkit `UndoStack`).
  - `failure.h`: `Reason` keeps the operations' reasons; `kOutsideHome`,
    `kNoFolder` and `kPinTooLong` leave it (Go to Folder's and Files' pins'
    refusals have their own types).
- **Entry points:** the headers above.

### File-operations edge: `<FO>/sys/`, `system.h`

- **Job:** R1's system edge, R2.
- **Depends on:** the core, libc, `<solibre/paths.h>`, and the KDL parser
  in `trash_records.cc` alone.
- **Interface:** `include/solibre/file-operations/system.h`: `SysFolders`
  (`FolderSource`, `Resolve` by `realpath` then `fstatat`), `SysClock`,
  `SysFileSystem`, `SysTrashRecords`, `HomeFolder()`, `TrashFolder()`.
  `FilesBundleFolder()` goes (R12). Private: `descriptors.h`,
  `file_tree.h`; the descriptors are `kit::UniqueFd`s of the service kit,
  as the library names no toolkit header.
- **Entry points:** `system.h`, for programs' `main.cc` and tests.

### File-operations library: `<FO>/` as a bundle

- **Job:** R13, R14.
- **Interface:** `libsolibre-file-operations.so.0` from `core/` and `sys/`,
  `file-operations.map` exporting `solibre::fileoperations::*`;
  `manifest.kdl`: `library visibility="private" linkers="org.solibre.files
  org.solibre.text-editor org.solibre.spreadsheet
  org.solibre.file-chooser"`; `docs/` (R26).
- **Test support:** `tests/support/fakes.h` (the fake `FolderSource`,
  `Clock`, `FileSystem`, `TrashRecords`, `UndoPort`) and `world.h`, from
  Files' `tests/core/`.

### File-chooser core: `<FC>/core/`, its pure entry points

- **Job:** R3's cores, R4, R6's rules, R17.
- **Depends on:** the standard library and file-operations' pure entry
  points.
- **Interface,** namespace `solibre::filechooser`:
  - `pins_port.h`: `PinRefusal`, `PinStore`, Files' port as now (R4).
  - `listing.h`: `Row` (its `icon` an `EntryKind`), `Listing`, `Column`,
    `ViewOptions`, `Arrangement`, `Arrange`.
  - `sidebar.h`: `PlaceName`, `SidebarButton` (its `Role` gives its
    icon), `SidebarButtons`.
  - `browser.h`: `Activation`, `Crumb`, `RowSelection`; `Reach
    {kWithTrash, kWithoutTrash}` and `Reaches(reach, places, path)`;
    `Browser(Places, FolderSource &, RowSelection &, Reach)`: today's
    calls, `ShowFolder` refusing a path `Reaches` refuses and, with
    `kWithoutTrash`, `Listing` built without the Trash folder's own entry
    in its parent; `SetSort(Column, bool descending)` (R17); `Places()`,
    `GetReach()`. `Sidebar()` takes no `with_trash`: the Trash place is
    there exactly when the reach is `kWithTrash`, the one place that choice
    is made. Its `HasDotSegment` and `Joined` go for `IsPlain` and `Join`
    (R15).
    Now: files-whole-filesystem R1, R2: `Reach` is `reach.h`'s `enum class
    Extent {kHome, kWhole}` and `struct Reach {Extent extent; bool
    with_trash;}`, in place of `kWithTrash` and `kWithoutTrash`: the Trash's
    place is there exactly when `with_trash`, and the Save and Open windows
    are `{kHome, false}`, Files `{kWhole, true}`. `Sidebar()` starts with
    `Computer` (`kComputerName`) at whole extent.
  - `go_to.h`: `ShownText(places, path)`; `GoToRefusal {kOutsideHome,
    kNoFolder, kTrash}`; `GoTo(text, FolderSource &, places, reach) ->
    std::expected<std::string, GoToRefusal>`, files-app R15's rule, then
    `kTrash` where `Reaches` refuses the folder.
    Now: files-whole-filesystem R6: the refusal's reason enum is
    `GoToReason {kOutsideHome, kNoFolder, kTrash, kNotPath}` (the struct
    `GoToRefusal {reason, path}` holds it): `kNotPath` is text that isn't a
    path, and whole extent never gives `kOutsideHome`. `NavigationKey` gains
    `kEnclosing`, `Navigation` gains `Enclosing()`, and `Browser` gains
    `Enclosing()` and `ShowEnclosing()`.
  - `navigation_keys.h`: `HeldKeys`; `NavigationKey {kNone, kBack,
    kForward, kGoTo}`, `NavigationKeyOf(keysym, held)`.
- **Entry points:** the six headers above.

### File-chooser views: `<FC>/views/`

- **Job:** R3's views, R5 to R7, R12's mapping.
- **Depends on:** the toolkit's public API, both libraries' pure entry
  points, its core.
- **Interface:**
  - `list_selection.h`, `path_bar.h` as now; `folder_view.h`:
    `FolderView(application, browser, selection, Features, TurnMark)`, no
    icons folder, and `Features` loses `trash_place` (the sidebar follows
    the browser's reach); `views/stock_icons.{h,cc}` (private) map
    `EntryKind` and `SidebarButton::Role` to `toolkit::StockIcon` (R12).
  - `views/messages.h` (private): [Messages](spec.md#messages)'s two
    window lines and the no-folder line, which only `chooser_window` uses.
  - `navigation.h`: `Navigation(application, browser, path_bar,
    FolderSource &, Hooks)`, `Hooks{shown, refused(GoToRefusal, path),
    closed(Closing), mark}`, `Closing {kEnter, kEscape, kFolderChanged,
    kFocusLost}`. `Build(slot)`, `Back()`, `Forward()`, `OpenGoTo()` (the
    field holding `ShownText`, focused), `CloseGoTo(Closing)`, `GoToOpen()`.
    Enter runs `GoTo`: shown, `ShowFolder` and `closed(kEnter)`, else
    `refused` with the field kept.
  - `folder_chooser.h`: `FolderChooser final : toolkit::FileChoosers`,
    `FolderChooser(application, FolderSource &, home, PinStore *pins =
    nullptr)` and `Make` only (R5). It listens to `pins->OnChanged` behind
    a shared liveness flag; `PinsChanged()` and the icons argument go.
  - `views/chooser_window.{h,cc}` (private): a Save or Open window with a
    `Browser` of `Reach{Extent::kHome, false}` (was `kWithoutTrash`) and a `Navigation`; its key handler
    takes `NavigationKeyOf`'s `kGoTo` before the name field and drops
    `kBack` and `kForward`; Enter with the field open never answers; a
    refusal is a `Label` added between the list and the buttons, removed at
    the window's next key, click or the field closing; on `closed` of
    Enter, Escape or a change of folder it focuses the name field if it had
    the focus when the field opened, else `ClearFocus` (R6).
- **Entry points:** `list_selection.h`, `folder_view.h`, `path_bar.h`,
  `navigation.h`, `folder_chooser.h`.

### File-chooser library: `<FC>/` as a bundle

- **Job:** R13, R14.
- **Interface:** `libsolibre-file-chooser.so.0` from `core/` and `views/`,
  `file-chooser.map` exporting `solibre::filechooser::*`; runpath and
  `NEEDED` the toolkit, file-operations and libc++; `manifest.kdl`:
  private, linkers the three apps; `docs/` (R26).
- **Test support:** `tests/support/`: `fakes.h` (fake folders, `FakePins`
  of `PinStore`, the kind icons put in the fake default theme) and
  `chooser_rig.h`, from Files' `tests/render/document_app_rig.h`: the rig
  Text Editor's and Spreadsheet's tests start their Save and Open windows
  with, which is chooser set-up (folders, icons, a `FolderChooser`). The
  helpers that aren't the chooser's go to the shared
  `tests/support/cxx/`: `pipe.h` (a stand-in descriptor for a watched
  config) and `scene_probes.h` (reads of the committed scene).

### Toolkit stock icons: `<K>/`

- **Job:** R31, R32.
- **Interface:**
  - Public: `stock_icon.h`: `enum class StockIcon {kFolder, kDocument,
    kText, kImage, kPdf, kAudio, kVideo, kArchive, kTrash}`;
    `Image::SetStockIcon(StockIcon, int size) -> std::expected<void,
    Error>`, re-shown at each change of scale, with `SetIcon`'s errors.
  - `core/ports.h`: `IconFiles` gains `ThemeFolder()` and
    `DefaultThemeFolder()`.
  - `core/icons`: `StockIconName`; `IconCache::LoadStock(files, icon,
    size)` reads `<theme>/<name>-1x.pam` and `-2x.pam`, then the default
    theme's when that differs and the theme lacks either; kept in the same
    cache of 64.
  - `sys/file_icons`: both folders are `/system/current/icons/org.solibre.icons`
    from `SOLIBRE_PATH_SYSTEM_CURRENT_ICONS_BUNDLE_FMT` (R32).
  - `tests/support.h`: `FakeIconFiles` gains `theme`, `default_theme` (the
    seam) and `AddThemeIcon(folder, name, size, argb)`.
- **Entry points:** as now, with `stock_icon.h`.

### Icon theme: `<T>/`

- **Job:** R29, R30.
- **Interface:** the nine SVGs, moved from `<F>/icons/`; `manifest.kdl`
  holds the comment fonts' manifests hold (the format is designed later);
  `docs/` (R26). The Makefile rasters each at 1x and 2x into the bundle's
  root (Edition layout).

### Pins adapter: `<P>/file_chooser/`

- **Job:** R11.
- **Interface:** `pinned_places_store.{h,cc}`: `PinnedPlacesStore final :
  filechooser::PinStore`, moved from `<F>/browse/sys/`, unchanged
  otherwise; its test moves to `<P>/tests/file_chooser/`.
- **Depends on:** `pinned_places.h`, `core/pin_types.h`,
  `<solibre/file-chooser/pins_port.h>`.

### Files: `<F>/`

- **Job:** R7, R8, R16, R18, R19.
- **Interface:**
  - `browse/` and the moved `core/` and `sys/` files go; `core/` keeps
    `files_app`, `keys`, `menu_state`, `pins`, `properties`, `texts`,
    `window_records`, `system_ports.h` (`WindowStore`, `WindowRecord`),
    and gains `command.h` from the root.
  - `menu_state.h`: `MenuState` holds each command's enabled state and
    `Enabled(Command) const`; `files_menus`' `Enabled` goes (R18).
  - `keys.h`: `KeyCommandOf` takes Back and Forward from
    `NavigationKeyOf`.
  - `texts.h`: `GoToLine(GoToRefusal, path)` (Files' texts) and
    `PinTooLongLine(name)`; `ItemsText` goes; `pins.h`'s `Add` gives
    `std::expected<void, PinTooLong>`.
  - `files_window`: a `Navigation` of `Reach{Extent::kWhole, true}` (was `kWithTrash`); `GoBack`,
    `GoForward`, `OpenGoTo` call it (R7); `ApplyRecord` uses `SetSort`
    (R17). `files_menus`: titles use `kEllipsis` (R16).
  - `main.cc` wires `<solibre/file-operations/system.h>` and
    `"file_chooser/pinned_places_store.h"`; no bundle folder (R12).
- **Entry points:** as now.

### Text Editor and Spreadsheet

- **Job:** R9, R11, R12.
- **Interface:** their run files include `<solibre/file-chooser/folder_chooser.h>`
  and `<solibre/file-operations/ports.h>`; `RunTextEditor` and
  `RunSpreadsheet` lose `icons`; Text Editor passes its `PinStore` to
  `FolderChooser` and drops its `PinsChanged` wiring; `main.cc`s include
  `system.h`, Text Editor's also the adapter.

### Build: the Makefile

- **Job:** R13, R19, R24, R30, Q1, Q2.
- **Interface:**
  - Bundle ids, `_SRC_DIR`s and kind map lines for the three bundles.
  - `FILE_OPERATIONS_*` and `FILE_CHOOSER_*` sections as `TOOLKIT_*`'s:
    ABI 0, `_LINKS`, `_FILES`, digest, stamped link with the version
    script; `FILE_OPERATIONS_NATIVE_LIB` and `FILE_CHOOSER_NATIVE_LIB`,
    native archives with their stamps for other bundles' test kinds.
  - `ICON_RASTER` takes the folder in the bundle, `icons/` or none;
    `ICONS_BUNDLE`, `ICONS_FILES`, `ICONS_ICONS`; `FILES_ICONS` is
    `files:48`; `edition_folder_icons`, `stage_icons`; `EDITION_BUNDLES`
    gains `libraries:FILE_OPERATIONS libraries:FILE_CHOOSER icons:ICONS`.
  - Files, Text Editor and Spreadsheet: `_LINKS` gain both libraries; their
    objects are their own; `FILES_INCLUDES`, one list used by Files'
    program and every Files test kind, first (R19).
  - `libpinnedplaces.a` gains `<P>/file_chooser/*.cc` with
    `-I<FC>/include -I<FO>/include`.
  - Test kinds: `file-operations-core` (`core`), `file-operations-sys`
    (`sys core`), `file-chooser-core` (`core`), `file-chooser-render`
    (`core views`, over the toolkit and worker as `files-render`), each
    with its `CXX_BUNDLE_`; `files-browse` goes; `files-core`, `files-sys`,
    `files-render`, `text-editor-render`, `spreadsheet-render`,
    `desktop-render` link the native archives in place of Files' sources;
    `pinned-places-sys` gains the `file_chooser` layer.
  - `scripts/check`, gate lists, `.clang-tidy`, `gcovr.cfg` and the
    mutation scope name the libraries as the toolkit; Mull runs only by
    hand (Q1), so the run checks the timed tests' first-run limit and the
    scope, not the score.

### Gate: `check-lines.sh`, `check-bundles.sh`, `gate.bash`

- **Job:** R13, R20 to R23, R29.
- **Interface:** Boundary rules' rules and breach patches;
  `check-bundles.sh`'s `KINDS` gains `icons`, `APP_LIBRARIES` and
  `allowed_links` the libraries (R22), new modes `app-reach` and
  `library-reach`; `gate.bash`'s `No guide:` names both `.map` files.

### Documents

- **Job:** R24 to R27, R33, R34.
- **Interface:** the hierarchy standard's commit: `config/paths.kdl`'s six
  `icons` folders, pathgen's `test_paths_file.py`, the glossary's Kind
  (already `icons`), ADR 0031. The three bundles' `docs/`, two
  `Doxyfile`s; the toolkit's reference and explanation; ADR 0030;
  `docs/README.md`, the README's Layout (the three bundles, and its list
  of kinds gaining `icons`), `gui.md`'s Layers; the audit's
  `edition_image.bats`. The pinned-places bundle's docs, as
  pinned-folders R43 asks of its client library: `reference.md` gains
  `PinnedPlacesStore`'s calls, `how-to.md` hands it to `FolderChooser` in
  place of the listener that showed the list in a window, and the
  `Doxyfile`'s `INPUT` gains `file_chooser/pinned_places_store.h`. R27's
  `Now:` lines, and these, each with a change log row, in the commit of
  the part they describe:
  - files-app design: the folder list's three components, Files core's
    moved headers, Bundle files and icons, Build;
  - text-editor, spreadsheet and desktop designs: `browse/` and Files'
    sources in their builds, the icons folder;
  - pinned-folders design: `PinnedPlacesStore`'s folder, and its
    `pinned-places-include` and `app_denied` rules allowing the adapter's
    header (R42's line is in R27's list);
  - config and config-service designs, config spec, toolkit-parts spec and
    design: their lines naming `browse/`;
  - source-layout spec R2 and its kinds table: `icons`.
  - R34's two ideas files.

## Boundary types

- **App to the chooser:** `FolderSource &`, a home path, `PinStore *`; out,
  only `toolkit::FileChooser`'s answers (R5).
- **Core to view:** `Arrangement`, `SidebarButton`, `Crumb`, `GoToRefusal`;
  `EntryKind` and `Role` become `StockIcon` in `views/stock_icons` alone.
- **System to core:** `stat`, `dirent` and `realpath` become `Entry`,
  `Identity`, `Resolved` in `<FO>/sys`; errors stay `errno`.
- **Pins:** `pinned_places::Refusal` becomes `PinRefusal` in the adapter.
- **Toolkit to theme:** `StockIcon` becomes a raster path in `core/icons`.

## Flows

- **Go to Folder in a Save window** (R6): Super+Shift+G → the window's key
  handler → `NavigationKeyOf` gives `kGoTo` → `Navigation::OpenGoTo` → Enter
  → `GoTo(text, source, places, {kHome, false})` → `ShowFolder` and
  `closed(kEnter)`, focus back; or `refused` → the window's line.
- **Files' Go menu** (R7): `FilesMain` → `FilesWindow::GoBack`, `GoForward`,
  `OpenGoTo` → `Navigation`; a refusal → `GoToLine` → the status message.
- **A kind icon** (R12, R31): `FolderView` builds a row → `StockIconOf(row
  icon)` → `Image::SetStockIcon` → `IconCache::LoadStock` → `IconFiles`.
- **Pins in a Save window** (R4, R11): the store's listener →
  `FolderChooser`'s open windows → `Browser::SetPins`, `RebuildSidebar`.
- **A Files operation** (R1): unchanged, through `fileoperations::Operations`.

## State and concurrency

One thread per program, as now. `Browser` owns its history, options and
reach; `Navigation` the slot's field and its serial; a chooser window
whether its field had focus and its refusal line; `FolderChooser` the
liveness flag its pins listener checks; `IconCache` the icons read. The
libraries hold no global state.

## Errors

- **Ports:** `std::expected<…, int>` with the `errno`.
- **Cores:** `Failure`, `NameRule`, `GoToRefusal`, `PinRefusal`; no core
  builds a line.
- **Views:** Files turns them into its lines through its `texts`; the
  chooser windows through `views/messages.h`; a stock icon neither theme
  has is `kIconUnreadable`, which the views ignore, as they do `SetIcon`'s
  today.

## Dependencies

None new. Guides: the brief's; `.map` files have no guide (R13).

## Testing

- **`file-operations-core`, `-sys`:** Files' moved core and sys tests, and
  `test_folders` from `files-browse`, with their `Covers:` lines;
  `SysFolders::Resolve` against a scratch tree.
- **`file-chooser-core`:** the moved browser, listing, arrange, places,
  browser-views and Go to Folder tests; `Reach` (R6's paths, the `trash`
  row), `SetSort` (R17), `NavigationKeyOf`.
  Now: files-whole-filesystem R1, R2, R6: `Reach` is tested at both extents
  and with and without the Trash, and `GoTo` for `kNotPath`.
- **`file-chooser-render`:** the moved view and chooser tests; R6 for both
  windows against the test support's fakes, each closing and focus case,
  each refusal line, the line's coming and going and the list's height.
- **Toolkit:** `toolkit-core` `LoadStock` with a theme, a default theme and
  neither (R31, R32); `toolkit-api` `SetStockIcon`.
- **Apps:** Files', Text Editor's, Spreadsheet's and the desktop's tests
  unchanged; their fakes hold the kind icons in the default theme.
- **Gate:** `check_lines.bats` and the bundle checks' tests for each rule
  and breach.
- **Audit:** the target build before the first review round (Q2),
  `edition_image.bats` (R24, `NEEDED`), the smoke test (Q3).

## Traceability

| Id | Components |
| --- | --- |
| R1 | File-operations core, File-operations edge |
| R2 | File-operations edge, File-operations library, Boundary rules |
| R3 | File-chooser core, File-chooser views, File-chooser library |
| R4 | File-chooser core (`pins_port`), Pins adapter, Boundary rules |
| R5 | File-chooser views (`folder_chooser`) |
| R6 | File-chooser views (`chooser_window`, `navigation`, `messages`), File-chooser core (`browser`, `go_to`, `navigation_keys`) |
| R7 | File-chooser views (`navigation`), Files (`files_window`, `keys`) |
| R8 | Files |
| R9 | Text Editor and Spreadsheet, Build |
| R10 | File-operations library and File-chooser library (test support), Build |
| R11 | Pins adapter, Text Editor and Spreadsheet |
| R12 | File-chooser views (`stock_icons`, `folder_view`), Files, Text Editor and Spreadsheet |
| R13, R14 | File-operations library, File-chooser library, Build, Gate |
| R15 | File-operations core (`path_text`), File-chooser core (`browser`) |
| R16 | File-operations core (`entry_texts`), Files (`texts`, `files_menus`) |
| R17 | File-chooser core (`browser`), Files (`files_window`) |
| R18 | Files (`menu_state`, `command`, `files_menus`) |
| R19 | File-operations core, Build (`FILES_INCLUDES`), Boundary rules |
| R20, R21, R22, R23 | Gate, Boundary rules |
| R24 | Build, Documents |
| R25 | Documents, ADR 0030 |
| R26, R27 | Documents |
| R28 | Testing, Build |
| R29 | Documents, ADR 0031, Gate, Build |
| R30 | Icon theme, Build |
| R31, R32 | Toolkit stock icons |
| R33, R34 | Documents |
| Q1 | Build, Testing |
| Q2 | Build, Testing (audit) |
| Q3 | Testing (smoke) |
| Q4 | Gate |

## Boundary rules

Each is a `check-lines.sh` rule or a `check-bundles.sh` mode run by
`gate.bash`, with a breach patch in `scripts/breaches/` that it refuses,
landing in the first batch, before the code it covers.

- **No bundle reaches into an app's folder** (`app-reach`, R20, in
  `check-bundles.sh`): an include in a file under `src/<kind>/<id>/` naming
  `applications/org.solibre.<other>/`, and a Makefile line owned by one
  bundle (the bundle of the variable or target it sets: `<P>_…` by
  `<P>_BUNDLE`, a test kind's `CXX_*_<kind>` by `CXX_BUNDLE_<kind>`) naming
  another app's `$(<APP>_SRC_DIR)`, `$(<APP>_WORK)` or a `<APP>_…`
  variable. The one exception: `desktop-render`'s lines naming Files, and
  `test_desktop_views.cc`'s include of Files' `tests/render/window_fakes.h`.
  Breaches: Text Editor's test including Files' `tests/render/fakes.h`;
  `CXX_ALSO_spreadsheet-render` naming `$(FILES_SRC_DIR)/files_main.cc`.
- **Each library behind its entry points** (`library-reach`, R21): from
  outside `<FO>` or `<FC>`, the toolkit outside the rule, an include naming
  the library other than `<solibre/<name>/…>` or, from a `tests/` file,
  `…/org.solibre.<name>/tests/support/…`; and a Makefile line owned by
  another bundle naming `$(<LIB>_SRC_DIR)` other than
  `$(<LIB>_SRC_DIR)/include`. Breaches: `"core/browser.h"` through a
  relative path in Text Editor's run file; `$(FILE_OPERATIONS_SRC_DIR)/core/operations.cc`
  in `CXX_ALSO_files-core`.
- **Links** (R22): `app-links` lets an app link the two libraries;
  `links` holds `org.solibre.file-operations` to `org.llvm.libcxx` and
  `org.solibre.file-chooser` to it, the toolkit and file-operations, and
  Text Editor and Spreadsheet to all four. Breaches: the existing
  `app-links.patch` still refused; file-operations' `_LINKS` gaining the
  toolkit.
- **File-operations names no toolkit header** (`file-operations-no-toolkit`,
  R2, R23): over `<FO>`, `<solibre/toolkit/…>`. Breach: in `core/operations.cc`.
- **File-chooser names no config or pinned-places header**
  (`file-chooser-no-services`, R4, R23): over `<FC>`, `config.h`,
  `config_watch.h`, `pinned_places.h` and anything naming
  `org.solibre.(config|pinned-places)/`. Breach: `"pinned_places.h"` in
  `views/folder_chooser.cc`.
- **Pure layers** (`library-core-include`): `<FO>/core/` names standard
  headers, its pure entry points and `core/`; `<FC>/core/` also
  file-operations' pure entry points. `system.h` is no pure entry point.
  Breach: `<solibre/toolkit/list.h>` in `<FC>/core/browser.cc`.
- **Views** (`file-chooser-views-include`): `<FC>/views/` names standard
  headers, the toolkit's public headers, both libraries' entry points but
  `system.h`, and its own `core/` and `views/`. Breach: `<sys/stat.h>` in
  `views/folder_view.cc`.
- **Entry points are self-contained, by layer** (`library-public-include`),
  and none says `IWYU pragma: export` (R19):
  - a pure entry header (file-operations' but `system.h`; the chooser's
    six core headers) names standard headers and pure entry headers, the
    chooser's also file-operations' pure ones;
  - `system.h` names standard headers and file-operations' pure entry
    headers;
  - the chooser's view entry headers name those, the toolkit's public
    headers and the chooser's other view entry headers, never `system.h`.

  Breaches: `<solibre/file-chooser/folder_view.h>` in
  `include/solibre/file-chooser/browser.h`; `"views/messages.h"` in
  `folder_chooser.h`.
- **System headers only in edges** (`cxx-system-include`): `<FO>/sys/`
  joins; `files-kdl-include` names `<FO>/sys/trash_records.cc`.
- **Apps' includes** (`app-include`): Files' `core/` names standard
  headers, its own and both libraries' pure entry points; its views also
  the toolkit's and the chooser's view headers; `main.cc` also `system.h`
  and `"file_chooser/pinned_places_store.h"`. Text Editor and Spreadsheet
  likewise, `browse/` gone from every list.
- **Pins adapter** (`pinned-places-chooser-include`): `<P>/file_chooser/`
  names standard headers, `pinned_places.h`, `core/pin_types.h` and
  `<solibre/file-chooser/pins_port.h>`; `pinned-places-include` allows
  `pinned_places.h` in no app file, and `app_denied`'s pinned-places list
  lets Files and Text Editor name `file_chooser/pinned_places_store.h`,
  the client library's second public header (pinned-folders R42 as
  file-libraries R11 changes it), and nothing else of the bundle. Breach:
  `"sys/engine.h"` in it.
- **Kinds** (R29): `check-bundles.sh kinds` accepts `icons`, and its
  existing breaches still fail.
- Outside each component, code and its tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-21 | File-operations core, File-chooser core | `kPlaces` and `PlacePath` are file-operations' `places.h`, not the chooser's `sidebar.h`: the Trash's `IsProtected` names the place folders, and the library cannot take them from the chooser. `PlaceName`, `SidebarButton` and `SidebarButtons` stay with the sidebar. | file-libraries build batch 2, entry 2.1. |
| 2026-12-21 | File-operations edge | The edge's descriptors are `kit::UniqueFd` of the service kit, not the toolkit's `OwnedFd`, which R2 keeps out of the library; the gate's one-descriptor-class rule allows no new class. | file-libraries R2, build batch 2, entry 2.3. |
| 2026-12-22 | File-chooser views | `Navigation::CloseGoTo` takes the `Closing` that the owner tells (`kEscape`, `kFolderChanged`) and the view's own closings (`kEnter`, `kFocusLost`) share the one `closed(Closing)` hook, so no second closing path exists; `Navigation`'s hooks are `shown`, `refused(GoToRefusal)`, `closed(Closing)` and `mark`. | The owners of the field (Files, then the Save and Open windows) each need to tell Escape from a change of folder. |
| 2026-12-22 | Documents, Testing | R24 and R13 are checked in the edition build by `scripts/during-make/edition-check-file-libraries-layout.sh`, run in the edition image's recipe, not in the audit's `edition_image.bats`, which doesn't exist; the script and the spec are in `EDITION_INPUTS`. | file-libraries rebuild-2 architecture-reviewer 1, bug-reviewer 1, 2. |
| 2026-12-31 | File-chooser core, Views, Files, Flows, Testing | `Now: files-whole-filesystem R1, R2, R6` lines: `Reach` is an `Extent` and `with_trash`, `GoToReason` gains `kNotPath`, `NavigationKey` gains `kEnclosing`, and the windows' and Files' reaches are named as built | files-whole-filesystem R17 (build batch 6, entry 6.2) |
