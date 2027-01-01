# Spec: file-libraries

## Summary

Files' reusable code moves into two shared libraries: the file-operations
library, `org.solibre.file-operations`, with no toolkit, and the
file-chooser library, `org.solibre.file-chooser`, over the toolkit and
file-operations. Files moves onto both and keeps its windows, menus and
Undo history. Text Editor and Spreadsheet, whose Save and Open windows
compile Files' `browse/` sources today, link the libraries instead, and
their Save and Open windows gain Go to Folder. File-kind icons leave Files'
bundle for an icon theme, a new kind of bundle, which apps reach only
through the toolkit's stock icons. Decision records say why the chooser is
a library and not toolkit, and why the hierarchy gains the `icons` kind.
Gate rules keep each bundle out of an app's folder and each library behind
its entry points. The users are Files, Text Editor and Spreadsheet users,
app authors (through the bundles' docs), and later the adoption vibe and
the file portal.

## Scope

**In scope:**

- `src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`: code moved from Files, entry
  points, version scripts, manifests, tests, test support and docs.
- `src/icons/org.solibre.icons/`, the default icon theme; the `icons` kind
  in the hierarchy standard, `config/paths.kdl` and the gate's kind checks;
  the toolkit's stock icons.
- Files, Text Editor, Spreadsheet and the desktop's render tests moved onto
  the libraries; the Makefile; the gate's rules and breaches; the edition
  image; `config/kind-map.txt`; decision records; the glossary;
  `docs/README.md`; the README's layout section; `Now:` lines in the
  specs R27 names.
- The files-app duplication and `deferred: shared-file-parts` findings
  (R15 to R19).

**Out of scope:**

- Text Editor's and Spreadsheet's other changes, such as the toolkit's
  toolbar and status bar, Back and Forward in the Save and Open windows,
  and every other app's adoption: the adoption vibe.
- A Trash service, the file portal, and sandboxing apps.
- Reordering pins, and pins whose folder is gone (pinned-folders Out of
  scope).
- Choosing an icon theme, machine and user themes taking effect, apps
  declaring icons for their own document formats, and a wider theme of
  how icon themes relate to the display's theme model and cursors (R34).
- Files showing `/` and the system folders (R34).
  Now: files-whole-filesystem R1: Files shows `/` and the system folders,
  with the whole filesystem's reach; the Save and Open windows don't.
- The `Ignore()` and card-layout copies across apps (the adoption vibe's
  sweep), and files-app's deferred `TryRename` finding (bug-reviewer R2-3).
- The toolkit's, the display's and the pinned-places service's own copies
  of the ellipsis and the at-or-below rule: they sit below or beside
  file-operations and can't link it.

## Definitions

- **files-app, pinned-folders, toolkit-parts, text-editor, spreadsheet,
  desktop, console-shell, filesystem-hierarchy:** the specs in
  `docs/specs/<name>/spec.md`. Trash, Pinned folder, Pinned-places service,
  Private library, Kind, Save and Open windows, Icon theme and Stock icon
  are as the glossary says.
- **The libraries:** the file-operations library and the file-chooser
  library (glossary).
- **Entry-point header:** a header in a library's
  `include/solibre/<file-operations|file-chooser>/` folder, which other
  bundles include as `<solibre/<name>/<header>.h>`.
- **Test support:** a library's `tests/support/` folder of fakes and
  helpers, which other bundles' tests may include.
- **Unchanged:** every existing test and smoke reference of the bundle
  passes with its assertions as they are; only its includes, namespaces
  and `using` lines, build lines and `Covers:` comments change, and the
  set-up of its fakes where a port moved or R5 and R12 remove an argument
  (such as kind icons held in the theme, not Files' bundle). A test of what
  R5 or R12 removes, the icons folder a view is given or the bundle folder
  `FilesBundleFolder` names, gives way to a test of R31.
- **Go to Folder:** files-app R15's field, path rules, links resolved
  first, and refusals.
- **The kind icons:** `folder`, `document`, `text`, `image`, `pdf`,
  `audio`, `video`, `archive` and `trash`, today in Files' `icons/`.
- **Entry kind:** an entry's kind as files-app's Kinds say (folder, text,
  image and so on), not the glossary's bundle Kind.
- **Namespaces:** the file-operations library's C++ code is in
  `solibre::fileoperations` and the file-chooser library's in
  `solibre::filechooser` (ADR 0003, as `solibre::texteditor`); stock icons
  are in `solibre::toolkit`.

## Requirements

### The file-operations library

- **R1:** The file-operations library holds, moved from Files: folder
  reading and its system edge (files-app R33's folder port), entry kinds
  and their texts (files-app R25), numbered names (files-app
  Definitions), size, date and count texts, path rules (R15), New Folder,
  rename, duplicate, folder-tree copy and remove, and the Trash with its
  records (ADR 0017), which stays a library and not a service. Each
  operation returns an undo step that its caller keeps; the library keeps
  no undo history.
- **R2:** It names no toolkit, config or pinned-places header, and its
  shared library needs only libc and the C++ runtime.

### The file-chooser library

- **R3:** The file-chooser library holds, moved from Files: the browser and
  listing cores, places, the folder view, the path bar over the toolkit's
  breadcrumb bar, the sidebar, the Save and Open windows, Go to Folder, and
  Back and Forward's history and actions. Its shared library needs only
  the toolkit, the file-operations library and the C++ runtime.
- **R4:** It takes the pinned folders through a pins port the app hands
  in, which reads the list, sends pin, unpin, follow and drop, and tells
  of changes, as Files' `PinStore` does today. No file of the library
  names a config or pinned-places header, and its shared library needs
  neither.
- **R5:** The Save and Open windows implement the toolkit's
  `FileChoosers`, `FileChooser` and `ChooserAnswers`: an app makes them
  from its application, folder source, home folder and, optionally, a pins
  port, and passes them to the document layer. With no pins port the
  sidebar shows no pinned folders. Their entry-point header offers
  nothing else: no call reads or sets their shown folder, rows or
  selection.
  Now: adoption R5: the windows' content and button row are the toolkit's
  card layout (`SetCardContent`, `AddButtonRow`), with no copy in the
  library.
  Now: app-framework R10, R30: `FolderChooser` implements the file-chooser
  library's own `ChooserAnswers`, `FileChooser` and `SaveTarget`
  (`<solibre/file-chooser/chooser.h>`), not the toolkit's; the app framework's
  `MakeFileChoosers` adapts them to its `FileChoosers`.
- **R6:** In the Save and Open windows, Super+Shift+G opens Go to Folder in
  the path bar's place, the field focused and holding the shown folder as
  files-app R15 says, also while the Save window's name field has focus.
  Enter in it shows the folder and never presses Save or Open. A refusal
  shows its text of [Messages](#messages) in a line between the list and
  the buttons, the field staying open, until the window's next key, click,
  or the field closing. The line is there only while a refusal shows, and
  the list is one line shorter while it is. Escape with the field open
  closes the field only; files-app R15's other closings hold. When the
  field closes by Enter, Escape or a change of folder, focus returns to
  the control that had it when the field opened; when it closes by a click
  or Tab, focus goes where that click or Tab puts it. The windows have no
  Back or Forward, and Super+Left and Super+Right stay the name field's.
  Now: toolkit-showcase R45, Stock widgets: in the windows a focused
  control's ring and a focused field's border are orange, the `focus`
  token.
  Now: adoption R4: the navigation keys take the toolkit's `Modifiers`,
  and the library's `HeldKeys` is gone; no binding changes.
  The windows never show a folder at or below the Trash folder, by any
  route: Go to Folder to such a path, such as `~/library/trash/items` or
  `~/library/trash/items/p`, is refused with its text of
  [Messages](#messages), and the `trash` row of the `library` folder is
  left out of its rows. A hidden folder, such as
  `~/library` or `~/.notes`, is shown, its entries listed without hidden
  ones, and the Save window saves into it.
  Now: files-whole-filesystem R2, R6: the windows' reach is `{kHome, false}`,
  as today, and their Go to Folder still refuses a path outside the home
  folder; Files' browser has `{kWhole, true}`, and `GoTo` gives
  `kNotPath` for text that isn't a path.
- **R7:** Files' Go menu items Back, Forward and Go to Folder… call the
  file-chooser library's actions, with files-app R15 and R18 unchanged.

### Apps on the libraries

- **R8:** Files' `browse/` folder and the moved files of `core/` and
  `sys/` leave Files' bundle; Files keeps its windows, menus, keys, Undo
  history, Properties, Empty Trash, menu state and remembered windows.
  Files is unchanged.
- **R9:** Text Editor and Spreadsheet include the libraries only through
  entry-point headers and link both shared libraries; the
  `CXX_ALSO_text-editor-render` and `CXX_ALSO_spreadsheet-render` lines
  compile no Files source. Each is unchanged but for R6, which reaches both
  through the ready-made windows they already show.
  Now: app-framework R16: Text Editor and Spreadsheet name the app
  framework's entry headers and link the app framework; of the file
  libraries' headers they name only `pins_port.h`, in `main.cc`, outside
  their tests (R29 lets any app name them).
- **R10:** No bundle's test includes Files', Text Editor's or
  Spreadsheet's tests by relative path, but for R20's exception: the
  desktop's render test keeps including Files' `tests/render/window_fakes.h`.
  The fakes Files, Text Editor, Spreadsheet and the desktop share come from
  the libraries' test support. Includes of the toolkit's and the display's
  tests stay as they are.
- **R11:** The pinned-places client's adapter to the pins port is used by
  Files and Text Editor from one place, no app including another app's
  file; Text Editor's pins behave as pinned-folders R39 says, and
  Spreadsheet still shows none (pinned-folders R41).
  Now: adoption R1, R2: Spreadsheet and the demo use the same adapter from
  their `main.cc`, and show the pinned folders as Text Editor does.
- **R12:** No app and neither library names an icons folder, a bundle
  folder or an icon file to draw a kind icon: the file-chooser library maps
  each entry kind and place to a stock icon (R31), and Files', Text
  Editor's and Spreadsheet's mains stop passing Files' bundle folder.

### Libraries as bundles

- **R13:** The libraries are `libsolibre-file-operations.so.0` and
  `libsolibre-file-chooser.so.0`, ABI 0 as the toolkit is, each built with
  a version script that exports only its public namespace;
  `scripts/on-commit/gate.bash`'s `No guide:` line names both scripts.
- **R14:** Each library's manifest is a private library (ADR 0016):
  file-operations' linkers are `org.solibre.files`,
  `org.solibre.text-editor`, `org.solibre.spreadsheet` and
  `org.solibre.file-chooser`; file-chooser's are the three apps. The gate's
  visibility check holds them.
  Now: toolkit-showcase R41: both libraries' linkers also name
  `org.solibre.demo`, whose Windows & dialogs page opens the file windows.
  Now: app-framework R7, R17: both libraries are public, and the linkers are
  the app framework, Files and the demo; Text Editor and Spreadsheet link
  the app framework instead.

### Duplication and deferred findings

- **R15:** One definition each, in the file-operations library, used by
  every caller in Files and the file-chooser library: the at-or-below
  rule, the plain-path check (Browser's `HasDotSegment` goes) and path
  joining (Browser's `Joined` goes) (files-app architecture 3).
- **R16:** One definition each, in the file-operations library: the count
  text of files-app R27 (`listing.h`'s `CountText` and Files' `ItemsText`
  become one), the dash `—` and the ellipsis `…`; Files' menu titles use
  the ellipsis definition. The list keys stay only in the toolkit's
  `List` (toolkit-parts R7 to R9), with no copy in any app or library.
- **R17:** The browser has a call that sets the sort column and direction
  outright; restoring a remembered window's sort uses it rather than
  replaying header clicks (files-app architecture 5).
- **R18:** Which of Files' menu commands are enabled is decided in Files'
  pure core, keyed by command; the view only applies it, and the
  `Enabled(MenuState, Command)` view function goes (files-app
  architecture 8).
- **R19:** No moved header re-exports another (no `IWYU pragma: export`),
  so `path_text.h`'s export of `places.h` goes (files-app cleanliness
  R2-2). Files' tests and program use the same include folders in the same
  order (files-app architecture 7).

### Gate rules

- **R20:** A gate rule refuses an include, or a Makefile line, in one
  bundle that names a file in another app's bundle folder; a Makefile line
  belongs to the bundle whose target or variable it sets. Its one
  exception is the desktop's render test, which keeps compiling Files'
  views and including Files' `tests/render/window_fakes.h` to draw Files'
  window for its `desktop scale 2` reference. It has a breach patch
  in `scripts/breaches/` that it refuses.
- **R21:** A gate rule refuses, from outside the file-operations or
  file-chooser library's bundle, an include of its file that isn't an
  entry-point header or, from a test, a test support file, and a Makefile
  line that names one of its source files: other bundles' programs and
  tests, render tests included, link the library as built by its own
  target. The toolkit is outside this rule. Each library has a breach
  patch it refuses.
- **R22:** The "app links" check lets an app link the two libraries, and
  the "links" check holds the file-operations library to the C++ runtime
  and the file-chooser library to the toolkit, file-operations and the C++
  runtime. Breach patches show it refuses an app linking another library,
  and the file-operations library linking the toolkit.
  Now: app-framework R16: Text Editor and Spreadsheet may link the toolkit,
  the undo library and the app framework, and no file library.
- **R23:** The rule of R2 that file-operations names no toolkit header,
  and of R4 that file-chooser names no config or pinned-places header, are
  gate rules, each with a breach patch.

### Icon themes and stock icons

- **R29:** The hierarchy standard's kinds gain `icons`: the components
  shape gains `icons/{bundle}/`, so an icon theme is found at
  `/system/current/icons/{bundle}/`, `/components/icons/{bundle}/` and
  `/users/{user}/components/icons/{bundle}/`, looked up user, then
  machine, then edition. `config/paths.kdl` gains the three folders,
  sources go in `src/icons/` (ADR 0015), the glossary's Kind lists
  `icons`, and the gate's kind checks accept it. A new decision record
  says why icon themes are a kind of their own, as fonts are, and
  filesystem-hierarchy's Kinds and scopes and tree gain a `Now:` line.
- **R30:** The edition ships one icon theme, `org.solibre.icons`, the
  default theme, holding the kind icons, built from the SVGs now in Files'
  `icons/` into the same 1x and 2x rasters; Files' bundle keeps only its
  app icon, `files`. Every kind icon draws as it does today.
- **R31:** The toolkit gains stock icons: a typed list of the kind icons,
  so a misspelled icon is a compile error, and a way to show one in an
  `Image` at a side, as `Image::SetIcon` takes today. The toolkit finds a
  stock icon in its process, with no service: in its theme, then, when that theme lacks it, in the default theme; with neither, the
  image shows as `Image::SetIcon` shows an unreadable icon today. The theme
  is the default theme, or in tests the one R32's seam names. It reads
  rasters as its icon files are read today (no link followed, no wait,
  regular files of at most 40 KiB).
- **R32:** For now the toolkit uses only the edition's default theme: no
  machine or user theme is read and no theme can be chosen. Its native
  tests cover R31's fallback with a theme folder given through a test
  seam.

### Image, docs and records

- **R24:** The edition image gains exactly [Edition layout](#edition-layout),
  Files' bundle loses its kind icons' rasters, and `config/kind-map.txt`
  gains `icons/org.solibre.icons`, `libraries/org.solibre.file-operations`
  and `libraries/org.solibre.file-chooser`.
- **R25:** `docs/adr/0030-*.md` records that the file-chooser library is a
  library and not part of the toolkit, because the file portal will show
  the Save and Open windows from a trusted service, and that apps reach
  them only through the toolkit's `FileChoosers`; it cites ADR 0021 and
  says this is the "reason the toolkit can't hold the code" its
  consequences ask for. It also records that the Trash stays in the
  file-operations library until a feature such as Put Back from any app
  needs a service.
  Now: app-framework R23: the portal reason stands; ADR 0035 amends the
  record so that an app on the direct path may link the library, and the
  app framework's Save and Open port is what the portal answers.
- **R26:** Each library's `docs/`, and the icon theme's, holds `README.md`
  (what it is, who each page is for, links to the others, this spec, the
  design and `docs/README.md`), `tutorial.md`, `how-to.md`, `reference.md`
  (every entry point, or for the theme every icon and its file),
  `explanation.md` (the split, the pins port, and for the file-chooser
  library ADR 0030; for the theme, R29's lookup and R31's fallback), and
  for each library a `Doxyfile` building the entry-point headers' API
  pages as config-service R77 says. The toolkit's reference and
  explanation gain stock icons. Files', Text Editor's and Spreadsheet's
  docs that describe `browse/` link the libraries' docs instead.
  `docs/README.md` indexes the three bundles' docs, the new decision
  records and this spec; the README's layout section names the three
  bundles and its list of kinds gains `icons`. `docs/architecture/gui.md`'s Layers table gains the
  file-chooser library as a shared UI part outside the toolkit, citing ADR
  0030.
- **R27:** Each of these gains a `Now: file-libraries Rn` line and a change
  log row: files-app R15 and R31 (R6), R25 and Kinds (R30), R33 (R1, R3);
  text-editor's and spreadsheet's Save and Open windows requirements (R6,
  R9), text-editor R18 and spreadsheet R25 and R53 (R9); pinned-folders
  R36 and R39 (R4, R11), R42 (R11: `file_chooser/pinned_places_store.h`
  is the client library's second public header, which Files and Text
  Editor may include) and R43 (R11: the bundle's docs cover it); the desktop spec's Links (R22), R45, Icon files
  and Edition layout (R12, R30); console-shell's Edition layout (R24); filesystem-hierarchy's
  Kinds and scopes and tree (R29); and each other the design finds.
- **R28:** The libraries' tests are the moved tests of Files, with their
  `Covers:` lines kept, and native tests of R6 for both windows against
  the test support's fakes. Each library's code is measured on its own by
  Q1's floors.
- **R33:** The run's final report names the two later ideas of R34 and
  that the user's notes hold them.
- **R34:** The later tasks stay in the git-ignored notes, never in this
  task: `.vibes/ideas/icon-themes-later.md` (choosing a theme in System
  Settings, machine and user themes taking effect, apps declaring icons
  for their own document formats in manifests, whether icon themes join
  the display's KDL theme of `docs/architecture/gui.md`, and cursors) and `.vibes/ideas/files-app-deferred.md` (Files showing `/`
  and the system folders).

## Interfaces

### Edition layout

Owned by uid and gid 0; `<icon>` is each kind icon.

```text
icons/                                                     dir 0755
icons/org.solibre.icons/                                   dir 0755
icons/org.solibre.icons/manifest.kdl                       file 0644
icons/org.solibre.icons/<icon>-1x.pam                      file 0644
icons/org.solibre.icons/<icon>-2x.pam                      file 0644
libraries/org.solibre.file-operations/                     dir 0755
libraries/org.solibre.file-operations/0/                   dir 0755
libraries/org.solibre.file-operations/0/libsolibre-file-operations.so.0  file 0755
libraries/org.solibre.file-operations/0/manifest.kdl       file 0644
libraries/org.solibre.file-chooser/                        dir 0755
libraries/org.solibre.file-chooser/0/                      dir 0755
libraries/org.solibre.file-chooser/0/libsolibre-file-chooser.so.0  file 0755
libraries/org.solibre.file-chooser/0/manifest.kdl          file 0644
```

`applications/files.app/icons/` loses `<icon>-1x.pam` and `<icon>-2x.pam`
for each kind icon, keeping `files-1x.pam` and `files-2x.pam`.

### Messages

The Save and Open windows' Go to Folder refusals (R6): `Only folders in
your home folder can be shown`, where Files says `Files shows only folders
in your home folder`; `The Trash can't be shown here` for a path at or
below the Trash folder; and Files' `There's no folder at <path>`. Files'
texts are unchanged.

Now: files-whole-filesystem R2, R6: the Save and Open windows' refusals are
unchanged; Files' `Files shows only folders in your home folder` goes, and
Files says `Type a path that starts with / or ~` for text that isn't a path.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: the 80% gcovr branch floor over each library and the
  toolkit, and every C++ test program under AddressSanitizer and
  UndefinedBehaviorSanitizer. Mull's 80% for each moved or new test
  program holds when the user runs `scripts/by-hand/run-mutation-tests.sh`
  (mutation-on-request R1): the mutation scope names both libraries, and
  this run doesn't run it unasked.
- **Q2:** The target build (`make build` in the instance) passes before
  the first review round, and each program's `NEEDED` list is as R2, R3
  and R22 say.
- **Q3:** `make smoke-test` passes with every reference unchanged, under
  console-shell Q1's 420 seconds as desktop Q5 changed it, and no new smoke
  step uses `/dev` or `grep -s`.
- **Q4:** Every new or changed file passes its guide's linters.

## Constraints

- C++23 on musl, Clang 18, no exceptions or RTTI, errors as
  `std::expected`; no third-party library; vendor sources untouched.
- ADRs 0002 (build-time icons), 0015 (source folders), 0016 (visibility),
  0017 (Trash), 0021 (toolkit parts), 0022 (document layer) and 0029
  (configs) hold.
- Hierarchy paths come from `paths.h` and `paths.mk`
  (filesystem-hierarchy R8, R9).
- Tests are native and name ids as `Covers: file-libraries Rn`; timed
  tests stay well inside Mull's 30-second first run.
- American spelling; "service", never server or daemon; no affix in bundle
  ids.

## Assumptions

- User decisions (2026-12-21): the Trash stays in the file-operations
  library (R1, R25); no other run is changing Text Editor's or
  Spreadsheet's Save and Open windows; the pinned-folders TODOs stay out;
  Text Editor and Spreadsheet get Go to Folder now (R9); its refusals show
  in a line in the window (R6); no Back or Forward in the windows (R6);
  the libraries' names (R13) and private visibility (R14); the desktop's
  render test is R20's one exception; and the kind icons go to an icon
  theme reached through toolkit stock icons (R29 to R32), not into the
  file-chooser bundle. Q11: the Save and Open windows' Go to Folder
  refuses a Trash path and shows hidden folders (R6). Following it, the
  windows never show a folder at or below the Trash folder by any route,
  and the `library` folder's `trash` row is left out rather than refusing
  when opened, as the windows have no Trash place to lead to.
- The default theme's bundle id is `org.solibre.icons`, by the bundle id
  rule with no affix. Not chosen: `org.solibre.icon-theme`,
  `org.solibre.default-icons`.
- The theme keeps the rasters' names and sizes Files' bundle uses today,
  so every reference stays unchanged.
- Apps aren't sandboxed yet: nothing in the project gives an app an
  allow-list, so the brief's sandbox allow lists have nothing to change;
  the sandbox vibe must allow the libraries' and the theme's folders.
- The toolkit's, the display's and the pinned-places service's ellipsis
  and at-or-below copies stay: the toolkit can't depend on a library above
  it (ADR 0021), and linking file-operations into a service for one rule
  isn't worth its NEEDED entry.
- The list keys' one home is already the toolkit's `List`
  (toolkit-parts), so R16 only keeps it so.
- Public names other than the namespaces, the theme's manifest node, and
  where the pins adapter lives are the design's, within R4, R11, R21 and
  R29.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-21 | Definitions (Unchanged) | Moved tests may change namespaces and their fakes' set-up, and tests of the icons folder and bundle folder R5 and R12 remove give way to R31's | Design: the moved code changes namespace (Definitions' Namespaces), Go to Folder's lookup moves to the folder source the windows are made from (R5), and no icons folder is passed (R12), so those tests can't stay word for word |
| 2026-12-21 | Q1 | Mull's floor holds when the user runs the by-hand mutation script, not in the audit | design-1 project-docs-reviewer 1: mutation-on-request R1 and CLAUDE.md keep mutation tests out of the audit and out of a vibe unless asked |
| 2026-12-21 | R27 | pinned-folders R42 and R43 gain `Now:` lines: the adapter's header is the client library's second public header, and the bundle's docs cover it | design-1 project-docs-reviewer 2, 3: the adapter moves into the pinned-places bundle (R11), which R42's gate rule and R43's docs rule would otherwise forbid or leave out |
| 2026-12-21 | R26 | The README's list of kinds gains `icons` | design-1 project-docs-reviewer 4: it would contradict the glossary's Kind and ADR 0031 |
| 2026-12-22 | R5 | A `Now: toolkit-showcase R45` line: the windows' focus ring and focused field border are the orange `focus` token | toolkit-showcase R45 (build batch 1, entry 1.4) |
| 2026-12-24 | R14 | A `Now: toolkit-showcase R41` line already in the spec without a row: both libraries' linkers also name the demo | docs-reviewer rebuild-1, toolkit-showcase R41 |
| 2026-12-24 | R5 | A `Now: adoption R5` line: the windows use the toolkit's card layout | adoption R5, build batch 1, entry 4. |
| 2026-12-24 | R6 | A `Now: adoption R4` line: the navigation keys take the toolkit's `Modifiers`, `HeldKeys` is gone | adoption R4, build batch 1, entry 2. |
| 2026-12-24 | R11 | A `Now: adoption R1, R2` line: Spreadsheet and the demo use the adapter from their `main.cc` and show the pinned folders | adoption R1, R2, build batch 3, entries 1 and 2. |
| 2026-12-25 | R5, R9, R14, R22, R25 | `Now: app-framework` lines: `FolderChooser` implements the library's own chooser types, both libraries are public, Text Editor and Spreadsheet link the app framework in place of them, and ADR 0035 amends ADR 0030's record | app-framework R26, build batch 3, entry 3. |
| 2026-12-31 | Out of scope, R6, Messages | `Now: files-whole-filesystem R1, R2, R6` lines: Files shows `/` and the system folders, the Save and Open windows keep the home folder's reach and refusals, and Files' one refusal line for a path outside the home folder goes for `Type a path that starts with / or ~` | files-whole-filesystem R17 (build batch 6, entry 6.2) |
