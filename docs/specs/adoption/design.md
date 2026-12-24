# Design: adoption

## Kind of software

Kinds and conventions as in toolkit-parts', file-libraries' and
toolkit-showcase's designs, which this extends without a new layer:

- **System library** (the Libraries guide): the toolkit's document layer,
  public API for app authors; the file-chooser library.
- **Apps** (the Desktop applications guide, at small-app scale): Files,
  Text Editor, Spreadsheet, System Settings, the demo and the desktop's
  About window, each a pure `core/` and a thin shell over the toolkit,
  wired in `main.cc`.
- **Build tooling:** the Makefile, the gate's rules and breaches, the
  fuzz harness, the reference cases and the smoke test.

`<K>` is `src/libraries/org.solibre.toolkit`; `<FC>`
`src/libraries/org.solibre.file-chooser`; `<F>`, `<TE>`, `<SS>`, `<SET>`,
`<DM>` `src/applications/org.solibre.{files,text-editor,spreadsheet,system-settings,demo}`;
`<DT>` `src/services/org.solibre.desktop`; `<PP>`
`src/services/org.solibre.pinned-places`; `<CL>`
`scripts/on-commit/1-rules/lib/check-lines.sh`; `<GB>`
`scripts/on-commit/gate.bash`.

## Approach

**Each app moves onto a part that exists; nothing new is built.** The
toolkit gains no widget and no call; the work is deleting copies and
re-wiring:

- **Pins (R1 to R3):** Spreadsheet and the demo copy Text Editor's wiring
  exactly: `main.cc` opens the Pins client, the run takes it as a
  `filechooser::PinStore &` and a `config::WatchedConfig`, hands the store
  to `FolderChooser`, and makes `config::ConfigWatches` in its start, as
  `run_text_editor.cc` does. Not chosen: a shared "open pins and watch"
  helper in the file-chooser library: ADR 0030 keeps that library free of
  the pinned-places client and the config library.
- **Modifiers (R4):** `HeldKeys` goes and the pure keys take
  `toolkit::Modifiers`, a header-only value type, so the two pure cores
  name one toolkit header and link nothing more. Not chosen: keeping
  `HeldKeys` and converting in each shell, which is the copy R4 removes.
- **Card layout (R5 to R10):** each window calls `toolkit::SetCardContent`
  and, where it has buttons, `AddButtonRow`. The About window then sets its
  column's justify and align back to centered (R9). A gate rule keeps R10.
- **Format-neutral layer (R11 to R13, R21):** the names of the spec's
  Document layer names table, and the layer's own internal names to match
  (`AlertKind::kUnreadable`, `AlertWords::unreadable`), recorded as
  [0033](../../adr/0033-the-document-layer-refuses-unreadable-bytes-apps-word-the-alert.md),
  which amends 0022. Text Editor's shell checks `IsText` before `Decode`,
  as Spreadsheet's `SheetDocument::Read` already does.
- **Toolbar and status bar (R14 to R16):** Text Editor's content becomes a
  column of its text area and a `StatusBar`; Spreadsheet's top `Row`
  becomes a `Toolbar`. The bar's text is set once, in `Fill`: a document's
  ending is fixed from its read for its life.

## Components

### Toolkit document layer (`<K>`)

- **Job:** R11, R12.
- **Depends on:** unchanged.
- **Interface:** in `document_files.h`, `TextChunks` becomes `Chunks` (the
  `ChunkSink` and the `DocumentFiles::Save` parameter follow); in
  `types.h`, `Refusal::kNotText` becomes `kUnreadable`; in `document.h`,
  `DocumentOptions::not_text` becomes `unreadable` with the spec's default,
  and `untitled_name` defaults to `Untitled`. Inside: `core/document_state`
  maps `kUnreadable` to `AlertKind::kUnreadable` and its own untitled
  default becomes `Untitled`; `core/alert_texts` words it as the quoted
  name plus `AlertWords::unreadable`; `api/document_effects.cc` passes
  `options_.unreadable`; `sys/system_document_files*` take `Chunks`. Doc
  comments say bytes, not text (R11). `toolkit.map` is unchanged: an alias
  and an enumerator are not in any symbol.
- **Entry points:** its public headers, as today.

### File-chooser library (`<FC>`)

- **Job:** R4, R5.
- **Depends on:** unchanged; its pure core and pure entry headers now also
  name `<solibre/toolkit/modifiers.h>`.
- **Interface:** `navigation_keys.h` drops `HeldKeys`; `NavigationKeyOf(
  std::uint32_t keysym, toolkit::Modifiers held)`, Alt or Ctrl held still
  making every key none. `views/chooser_window.cc` loses its own
  `SetCardContent` and `AddButtonRow` for the toolkit's, and passes
  `key.modifiers` straight through.
- **Entry points:** unchanged (`include/solibre/file-chooser/*.h`).

### Files (`<F>`)

- **Job:** R4, R6.
- **Interface:** `core/keys.h`'s `KeyCommandOf(keysym, toolkit::Modifiers
  held, open_field, filter_focused)`; `files_window.cc` passes
  `key.modifiers`; `properties_window.cc` builds its column with
  `SetCardContent`, closing the window on its error as now.
- **Entry points:** unchanged.

### Text Editor (`<TE>`)

- **Job:** R13, R14, R15, R21.
- **Depends on:** unchanged; `core/` still names no toolkit header.
- **Interface:**
  - `core/document_text.h`: `NotText` goes; `Decoded Decode(std::span<char>
    bytes)`, for bytes the caller has checked with `IsText`; new
    `std::string_view EndingName(Ending)` gives `LF`, `CRLF` or `CR`.
  - `TextDocument::Read`: `Refusal::kUnreadable` when `!toolkit::IsText`,
    else `Decode`. `Fill` makes the content a `Column` (stretching) of the
    `TextArea` (grow 1) then a `StatusBar` (no edge line) whose text is
    `UTF-8 · ` and `EndingName(ending_)`; it never calls `ShowMessage`. The
    text area stays the window's only focusable part (R15).
  - `run_text_editor.cc` sets `options.unreadable` (R13).
- **Entry points:** unchanged.

### Spreadsheet (`<SS>`)

- **Job:** R1, R13, R16.
- **Depends on:** also the pinned-places client library's
  `file_chooser/pinned_places_store.h` (from `main.cc` only) and the
  config library's `config_watch.h` (from the run only), as Text Editor.
- **Interface:**
  - `main.cc` opens `PinnedPlacesStore::Open("spreadsheet: ")` and passes
    it, and `{.name = "pinned-places", .descriptor = pins.EventFd(),
    .dispatch = ...}`, to the run.
  - `RunSpreadsheet(application, files, folders, filechooser::PinStore &pins,
    const config::WatchedConfig &pinned_places, home, memory, say)`: gives
    `&pins` to `FolderChooser`, and makes `ConfigWatches` named
    `spreadsheet` in its start.
  - `sheet_window.cc` `Build`: the first child is a `toolkit::Toolbar` (no
    edge line) of the address label (64 wide) and the formula bar (grow 1).
  - `sheet_document.*`: `kUnreadable`, `Chunks`; the run already sets the
    wording (renamed `unreadable`).
- **Entry points:** unchanged.

### Demo (`<DM>`)

- **Job:** R2, R8.
- **Interface:** `main.cc` opens the Pins client with lead `demo: `;
  `RunDemo(application, folders, filechooser::PinStore &pins, const
  config::WatchedConfig &pinned_places, home, sleep, say)` as Spreadsheet's
  run, with `ConfigWatches` named `demo`. `pages/windows_page.cc`
  `FillWindow` uses `SetCardContent`.
- **Entry points:** unchanged.

### System Settings (`<SET>`) and the desktop's About window (`<DT>`)

- **Job:** R7 (`settings_window.cc`), R9 (`about_view.cc`: `SetCardContent`,
  then `SetJustify(kCentre)` and `SetAlign(kCentre)` on the column). The
  About column gains `card.padding` (24), which it never had. Its content
  is centered both ways, and its widest line, `Linux <release> <machine>`
  in `font.body`, stays well inside the 272 units the padding leaves of
  320. So no line moves, and the desktop's references stay unchanged. If
  one did change, the retake goes back to the spec before it is taken.

### Build (`Makefile`)

- **Job:** what the components above need to build and link.
- **Interface:** Spreadsheet's flags gain `-I` of the config, service kit,
  KDL and pinned-places folders and its link `$(PINNED_PLACES_LIB)
  $(KIT_LIB)` with their keys, as Text Editor's; the comment saying it
  links no client goes. `CXX_INCLUDES_file-chooser-core` gains
  `-I$(TOOLKIT_SRC_DIR)/include`. `fuzz_document` also compiles
  `<K>/api/document_files.cc`, `<K>/core/text_bytes.cc` and the display's
  `scene/text_check.cc` (which `text_bytes.cc` includes), with
  `-I$(TOOLKIT_SRC_DIR)/include -I$(TOOLKIT_SRC_DIR) -I$(DISPLAY_SRC_DIR)`
  after `-I$(TEXT_EDITOR_SRC_DIR)`. No `*_LINKS` list changes, so no program's
  `NEEDED` does (Q2): the two archives are static.

### Gate rules (`<CL>`, `<GB>`, `scripts/breaches/`)

- **Job:** R3, R4, R10; listed under Boundary rules.

### Documents

- **Job:** R17, R18, R19, R22, R23.
- **Interface:** ADR 0033 and 0022's Status line (written in this phase);
  `docs/README.md` links 0033 and this spec's folder. Now lines and change
  log rows: R17's list, plus text-editor R22 (R21) and text-editor's Out of
  scope "a status bar" (R14, change log row only). Bundle docs as R18
  lists, and the run_*.h and `navigation_keys.h` comments. Two more docs
  change. The display's `docs/reference.md` will say that the toolkit's
  card layout (`SetCardContent`) reads `card.padding` and `card.gap` for
  apps, not that apps read them (R10). Text Editor's `docs/explanation.md`
  will say that the shell refuses bytes with the toolkit's `IsText` and
  that the core decodes the line endings (R21). The glossary's
  Document already says "unsaved content of an untitled window": R18's
  glossary item needs no edit. `docs/architecture/gui.md` as R23 says.
  R19's note `.vibes/ideas/toolkit-text-helpers.md` is the main agent's
  and the final report's, never committed.

## Boundary types

- `toolkit::Modifiers` crosses from each shell's `toolkit::Key` into the
  pure keys of `<FC>` and `<F>` as is: no conversion.
- `toolkit::FileBytes` enters `Document::Read`; Text Editor's shell checks
  it with `IsText` and hands the core a `std::span<char>`; the core gives
  back `Decoded {size, Ending}`.
- `Ending` leaves the core as a name through `EndingName`; the shell adds
  `UTF-8 · `.
- `Refusal::kUnreadable` crosses from a document into the controller,
  which turns it into the alert with the app's `unreadable` wording.

## Flows

- **Open a Save or Open window in Spreadsheet or the demo (R1, R2):** the
  window reads `pins.Pinned()` as it opens; the loop's watch dispatches the
  client on a change, and the `FolderChooser`'s open windows rebuild their
  sidebars (pinned-folders R39, unchanged library code).
- **Open a file that isn't text in Text Editor (R12, R13, R21):** the
  controller reads the bytes; `TextDocument::Read` finds `!IsText` and
  returns `kUnreadable`; the core maps it to `AlertKind::kUnreadable`; the
  alert shows the quoted name and Text Editor's wording.
- **A navigation key (R4):** the shell passes `key.keysym` and
  `key.modifiers` to `NavigationKeyOf` or `KeyCommandOf`.
- **Show a document (R14, R16):** `Show` calls `ShowDocumentWindow`, whose
  build makes the column with the toolbar or status bar, all in the
  window's first transaction, as now.

## State and concurrency

One UI thread per app, as today. `main.cc` owns each Pins client; it
outlives the run, the `FolderChooser` and every chooser window. Each run
owns its `ConfigWatches`, made in the start and gone when the run ends.
`TextDocument` owns `ending_`, which the status bar shows and nothing
changes after `Read`.

## Errors

Unchanged in kind. A read the app can't use is `Refusal::kUnreadable` and
becomes the controller's alert (R12). The Pins client's unreachable service
is its own one line with the app's lead (pinned-folders R32); a refused
watch is `ConfigWatches`' line (config R10); both leave the app running.
A refused `SetCardContent` closes the half-made window, as each window's
own code does now.

## Dependencies

None new. The config library's loop watch helper and the pinned-places
client archive, which Text Editor and Files already use, now also reach
Spreadsheet and the demo.

## Testing

- **Pure cores:** `<FC>` `test_navigation_keys` and `<F>` `test_keys` with
  `Modifiers` constants for the same cases (R4). `<TE>`
  `test_document_text` drops the three refusal tests and gains
  `EndingName`'s three cases (R14). `<K>` core tests rename; new cases for
  the default wording and the `Untitled` default (R11, R12); tests that
  relied on the old untitled default pass `Untitled.txt`.
- **Shells, over the whole worker (render kinds):**
  `<TE>` `test_text_document`: the moved refusal cases through
  `TextDocument::Read` (R21); the bar's text for an LF, CRLF and CR file
  and an untitled document, the text area focused when shown, and Tab
  never reaching the bar (R14, R15); the Not text alert's wording through
  the run's options (R13). `<SS>` `test_run_spreadsheet` and `<DM>`
  `test_demo_window`: with the file-chooser library's `FakePins`, the Save
  and Open windows show the pins, follow a change while open, and a refused
  watch says the `cannot watch` line and carries on (R1, R2); Spreadsheet's
  Not text alert (R13). The `cannot reach` line and its lead are the
  client's (pinned-folders R32's tests); `main.cc` only passes the lead.
- **References:** retaken only as R15 and R16 list; every other one
  unchanged proves R5 to R9 and Q3.
- **Fuzz:** `fuzz_document` returns at once for bytes `IsText` refuses,
  else checks Q2's claims on `Decode` as now (R21).
- **Gate:** each breach below fails with its rule's name (R3, R4, R10).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Spreadsheet, Build, Gate rules |
| R2 | Demo, Gate rules |
| R3 | Gate rules |
| R4 | File-chooser library, Files, Build, Gate rules |
| R5 | File-chooser library |
| R6 | Files |
| R7 | System Settings |
| R8 | Demo |
| R9 | Desktop's About window |
| R10 | Gate rules (`card-layout-copies`) |
| R11 | Toolkit document layer, Text Editor, Spreadsheet |
| R12 | Toolkit document layer |
| R13 | Text Editor, Spreadsheet |
| R14 | Text Editor |
| R15 | Text Editor |
| R16 | Spreadsheet |
| R17 | Documents |
| R18 | Documents |
| R19 | Documents (main agent's note and report) |
| R20 | Testing, in every component |
| R21 | Text Editor, Build (fuzz) |
| R22 | Documents (ADR 0033) |
| R23 | Documents |
| Q1 | Testing; every component |
| Q2 | Build |
| Q3 | Testing (references) |
| Q4 | every component |

## Boundary rules

Each rule below is added or changed in `<CL>` (and `<GB>` for file
lists), with its breach patch in `scripts/breaches/`:

1. **The file-chooser library's pure core** (`core/*`) and **its pure entry
   headers** (`CHOOSER_CORE_HEADERS`) may name
   `<solibre/toolkit/modifiers.h>` and no other toolkit header:
   `rule_allowed library-core-include`'s file-chooser case and
   `library_public_allowed`'s pure-header case gain it. Breaches: the
   existing `library-core-include.patch` (core naming
   `<solibre/toolkit/list.h>`) still fails; new
   `library-public-include-pure-toolkit.patch`: `navigation_keys.h` naming
   `<solibre/toolkit/list.h>`.
2. **Files' `core/`** may name `<solibre/toolkit/modifiers.h>` and no other
   toolkit header: `app_allowed`'s `*/org.solibre.files/core/*` case gains
   it. Breach `app-include-files-core-toolkit.patch`: a Files `core/` header
   naming `<solibre/toolkit/list.h>`.
3. **Spreadsheet and the demo reach the pinned-places bundle only through
   `file_chooser/pinned_places_store.h`, from `main.cc`:** `app_denied`
   adds `pinned_places_denied` for `*/org.solibre.spreadsheet/*` and
   `*/org.solibre.demo/*`; `spreadsheet_allowed`'s `*/main.cc` case gains
   the store's header (the demo's `main.cc` already takes the general
   `*/main.cc` case, which allows it). Breaches (R3):
   `app-include-spreadsheet-main-pinned.patch` (Spreadsheet's `main.cc`
   naming `"sys/engine.h"`) and `app-include-demo-pins-store.patch`
   (`run_demo.cc` naming `"file_chooser/pinned_places_store.h"`).
4. **Only the runs name the config library's loop watch helper:**
   `<GB>`'s `files_config_files` also holds Spreadsheet's and the demo's
   sources and tests, so `files-config-include` and
   `pinned-places-include` cover them; `rule_allowed
   files-config-include`'s `config_watch.h` list gains
   `*/org.solibre.spreadsheet/run_spreadsheet.*`,
   `*/org.solibre.spreadsheet/main.cc`, `*/org.solibre.demo/run_demo.*`,
   `*/org.solibre.demo/main.cc`, `*/tests/*/test_run_spreadsheet.cc` and
   `*/tests/*/test_demo_window.cc`. Breaches:
   `files-config-include-spreadsheet.patch` (`sheet_window.cc` naming
   `"config_watch.h"`) and `pinned-places-include-demo.patch` (a demo
   source naming `"pinned_places.h"`).
5. **The demo's run may name `<solibre/file-chooser/pins_port.h>`:**
   `app_allowed`'s `*/run_demo.*` case gains it. A widening: the existing
   `app-include-demo-pages-chooser.patch` still fails.
   Spreadsheet's run test, `test_run_spreadsheet.cc`, may also name
   `tests/support/cxx/pipe.h` and the display's `"protocol/app.h"`, as Text
   Editor's run test does: `spreadsheet_allowed` gains a case for it.
6. **No app copies the card layout (R10),** new rule `card-layout-copies`,
   "no app copies the card layout": no line of the sources (tests left
   out, as `source_files` does) under `src/applications/*`, the desktop
   and the file-chooser library names `card.padding`. The files are
   chosen by folder, so a new app is held by it. The display service stays
   out, with a comment saying why: it defines the role in its theme. Breach `card-layout-copies-settings.patch`:
   `settings_window.cc` setting its column's padding to
   `Metric::Role("card.padding")`.

Unchanged and still holding: Text Editor's `core/` names no toolkit header;
the file-operations library names no toolkit header; the file-chooser
library names no config or pinned-places header (ADR 0030); outside each
component, code and tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-24 | Build, Boundary rules | `fuzz_document` also compiles the display's `scene/text_check.cc` with `-I$(DISPLAY_SRC_DIR)`; rule 5 notes that Spreadsheet's run test may name `tests/support/cxx/pipe.h` and `"protocol/app.h"` | The toolkit's `text_bytes.cc` includes `scene/text_check.h`; Text Editor's run test is allowed the same two headers. Review round 1. |
