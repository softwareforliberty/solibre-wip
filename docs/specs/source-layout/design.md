# Design: source-layout

## Kind of software

Build tooling: the Makefile, the gate's Bash checks and one Python tool,
held to the rules for all software, scaled to scripts. The C and C++ code
changes only by renames (R18 to R23); its structure stays as its own
designs give it.

## Approach

One plain-text kind map, `config/kind-map.txt`, says where every bundle's
folder is (ADR 0015). The Makefile, `scripts/check` and the mutation scope
each read it through one reader of their own and never spell a bundle's
folder. The edition is staged from one table in the Makefile, each word
naming a bundle and the kind it installs as, so the kind a bundle installs
as is written in one place a host check can read. The three checks that
need the Makefile's facts (`bundle kinds`, `tests not in image`, `library
visibility`) share a Bash reader of the Makefile's text, which expands
variables and the few make functions and templates the Makefile uses for
image file lists and bundle rules, and fails loudly on any form it must
read and can't.
`service naming` is two new `check-lines.sh` rules, so its pattern lives
in the one file our code files leave out. Library visibility is a node in
each library's manifest (ADR 0016). The work follows the spec's order: the
kind map and every reader, with each reader giving today's flat folders;
then the move, which changes only the readers' one line each and the paths;
then the renames, visibility and the layout checks.

Alternatives considered:

- **The kind map in KDL,** like `config/paths.kdl`: the host has no Python
  and the Makefile no KDL parser, and a `<kind>/<id>` line per folder reads
  in make, Bash and Python with no parser.
- **The kind map under `src/`:** R2 lets `src/` hold only folders.
- **Staging from the kind map** (each bundle installs as its folder's
  kind): R31's `installs as` could then never fail, so the check would
  hold nothing. The table keeps the installed kind a separate statement
  the check compares.
- **The Makefile checks run by make in the container,** which knows every
  value: the spec makes them host checks, which need no Docker.
- **`service naming` in its own script:** that script would hold the words
  it refuses, and only `check-lines.sh` is left out of our code files.

## Components

### Kind map: `config/kind-map.txt`

- **Job:** the spec's kind map: one line per folder under `src/`,
  `<kind>/<id>`, sorted, no comments or blank lines; `internal` for
  internal code.
- **Depends on:** nothing.
- **Interface:** the file's lines.
- **Entry points:** the readers below; nothing else opens the file.

### Kind map readers

- **Job:** turn an id into its folder, failing for an id the map lacks.
- **Depends on:** the kind map.
- **Interface:**
  - Makefile: `KIND_MAP_FILE := config/kind-map.txt`, `KIND_MAP :=
    $(shell cat $(KIND_MAP_FILE))` and `src_dir = src/$(or $(filter
    %/$(1),$(KIND_MAP)),$(error $(1) is not in $(KIND_MAP_FILE)))`.
  - Bash, `scripts/lib/kind-map.bash`: `kind_map::folder <id>` prints
    `src/<kind>/<id>` or fails; `kind_map::entries [<kind>]` prints
    `<kind> <id>` lines, of one kind when given.
  - Python, `tools/mutationscope/cli.py`: reads the lines into the bundle
    folders it passes the core (see Mutation scope).
- **Entry points:** `src_dir`; `kind_map::folder` and `kind_map::entries`;
  `cli.py`'s reader.
- Before the move each reader checks the id is in the map and gives
  `src/<id>`; the move commit changes that one line in each.

### Makefile: bundle folders and the edition table

- **Job:** build from the moved tree (R7, R8, R10) and stage the edition
  from one table (R34).
- **Depends on:** `src_dir`, each bundle's `build.mk`, `paths.mk`.
- **Interface:**
  - Every bundle and internal code folder has a literal
    `<P>_BUNDLE := <id>` in the Makefile's id block and
    `<P>_SRC_DIR := $(call src_dir,$(<P>_BUNDLE))`. Its tests are
    `$(<P>_SRC_DIR)/tests`. The fonts' `<P>_FONT_BUNDLE` lines move from
    their `build.mk` to the id block, so their `build.mk` is included
    through `<P>_FONT_SRC_DIR`. Where a name now means a program's folder
    it is renamed (`DISPLAY_SRC_DIR` is the display bundle's; display-core's
    is `DISPLAY_CORE_SRC_DIR`), and gui-check's variables share the prefix
    `GUICHECK_`; `KIT_SRC_DIR` is `SERVICE_KIT_SRC_DIR`.
  - `src_wildcard = $(foreach f,$(wildcard $(1)),$(if $(findstring
    /tests/,$(f)),,$(f)))`, used by every source glob with a wildcard
    folder directly under a bundle's folder, such as
    `$(INIT_SRC_DIR)/*/*.c` (R10). A glob naming its folders, such as
    `$(KDL_SRC_DIR)/core/*.cc`, can't reach `tests/` and stays.
  - The manifest copy becomes one static pattern rule per kind, made by a
    `foreach` over the kind map, as `%` can't span the kind.
  - **Edition table:** `EDITION_BUNDLES`, one word `<kind>:<P>` per staged
    bundle, the init's included. For `fonts` the bundle is
    `<P>_FONT_BUNDLE` and the list `$(call font_list,…)`; for the rest the
    bundle is `<P>_BUNDLE` and the image file list `<P>_FILES`, which every
    library also gets (`library_common` sets `$(1)_FILES` beside the
    id-keyed one); an app's folder name is `<P>_COMMAND`. One
    `stage_<kind>` helper per kind puts a bundle at its hierarchy format.
    `STAGE_EDITION` is `rm -rf` of the stage, one `foreach` over the table,
    musl's loader link, toybox's applet links and the keymap data, and
    nothing else; `EDITION_INPUTS` comes from the same table.
  - `INIT_FILES := $(INIT_COMMAND):0755 manifest.kdl:0644`, staged as at
    the base (R34).
- **Entry points:** the Makefile's targets, as before.

### Makefile reader: `scripts/lib/make-reader.bash`

- **Job:** the Makefile's facts for the host checks, from its text and
  every bundle's `build.mk`, without make.
- **Depends on:** Bash 4.4 and the kind map readers.
- **Interface:**
  - `make_reader::load` reads the Makefile and each `build.mk` once into
    a table of assignments (`:=`, `=`, `?=`, `+=`, continuation lines
    joined, the last one winning) and a list of rule lines. It accepts
    these line forms, leading whitespace aside, and no others: an
    assignment; a rule and its recipe; `define … endef`, its body read as
    a value; `include` of a checked-in `.mk` file (each `build.mk`,
    `paths.mk`, `xkeyboard-config.mk`), read in place; `-include`, which
    names only generated dependency files and is skipped; `ifeq`, `ifneq`,
    `ifdef`, `ifndef`, `else` and `endif`, every branch read; `export`; a
    comment or blank line; and a top-level function reference, such as
    `$(call copy_licences,LIBCXX)` or `$(foreach …,$(eval …))`. A
    top-level function reference is expanded by `value`'s rules, and each
    `$(eval …)` it reaches has its text, `$$` becoming `$`, read as
    Makefile lines by the same rules, so the rules and lists the
    `library_common`, `copy_licences`, `copy_file`, `ICON_RASTERS` and
    `font_bundle_rule` templates make are read as make makes them. Any
    other line exits 2 with `cannot read <line>` (Errors).
  - `make_reader::value <name>` expands references recursively. It
    expands variables and these functions, the ones the image file lists
    and the rules under `$(BUNDLES)` use at the base: `call` (with `$(n)`
    substituted), `foreach`, `eval`, `addprefix`, `addsuffix`,
    `patsubst`, `subst`, `filter`, `filter-out`, `findstring`, `if`, `or`,
    `firstword`, `lastword`, `word`, `notdir`, `dir`, `sort`, `wildcard`
    (globbed in the checkout), and two `shell` forms:
    `$(shell cat $(KIND_MAP_FILE))`, read through `kind_map::entries`, and
    `$(shell printf '%s' <word> | tr A-Z a-z)` (`<ID>_NAME` in
    `library_common`), read as the word in lower case. Any other reference
    stays as its text. Phase 1 runs the reader against the base Makefile to
    check the list: every check passes with no `cannot read`.
  - `make_reader::edition` prints `<kind> <id> <list name>` per table
    word, the list empty for fonts.
  - `make_reader::rules` prints each rule's expanded target and
    prerequisites, tab-separated.
  - `make_reader::links` prints `<owner id> <library id>` per id of each
    link list (`<P>_LINKS`, a `*_LINK_ONLY` list left out). Each word of a
    list is a literal id or a `<P>_BUNDLE` reference. The owner is, in
    order: the bundle whose folder holds the `build.mk`; the bundle of
    `$(BUNDLES)/$(<X>_BUNDLE)/` in the same `<P>`'s `<P>_FILE`, which
    covers `WORKER_LINKS` and the helpers' `$(2)_LINKS`; the id of
    `<P>_BUNDLE` (`CONFIG_LINKS`).
- **Entry points:** the five functions; anything else is private.

### Bundle checks: `scripts/check-bundles.sh`

- **Job:** the gate checks `bundle kinds` (R31, R32), `tests not in
  image` (R33) and `library visibility` (R27 to R29), each a rule.
- **Depends on:** the kind map readers, the Makefile reader, `git
  ls-files` for the folders under `src/`, and the manifests.
- **Interface:** `check-bundles.sh kinds|tests-in-image|visibility`,
  printing each problem in the spec's words, one a line; exit 0, 1 on a
  problem, 2 on a usage error or a form the reader can't resolve.
  - `kinds`: folders against the kind map, each table word's kind against
    its folder's, `src/internal/<id>` with a table word or a manifest, and
    a bundle with no table word.
  - `tests-in-image`: each word of each image file list with a `tests`
    path component; each rule whose target is in a bundle's build folder,
    a prerequisite with a `tests` component or under `build/obj/tests/`,
    and the target's path below the folder a word of that bundle's list.
  - `visibility`: each library manifest, by the
    [Library manifest](spec.md#library-manifest) form, as `scripts/check-
    app-manifests.sh` reads an app's (R28); a `library` node in any other
    bundle's manifest, and a library manifest line that isn't a node of
    the form is `malformed node`; then each link to a private library whose
    `linkers` don't name the owner (R27).
- **Entry points:** the script's command line.

### Line rules: `scripts/check-lines.sh`

- **Job:** the new rules, with their patterns kept here as every rule's is.
- **Interface:**
  - `service-path`: a given path whose name holds `server` or `daemon`, any
    case, printing `<path>: names server or daemon`; it reads no file.
  - `service-line`: a line holding either word once `jobserver` and
    `NBD_SERVER` are taken out, printed in the script's
    `<file>:<line number>:<line>` form (R24).
  - `bundle-folder`: a Makefile or `build.mk` line with a `src/` that
    begins a path word (at the line's start or after a space, `=`, `:`,
    `(`, `,` or `-I`), other than the `src_dir` definition (R8). A vendor
    path's inner `src/`, such as `$(VENDOR_FONTS)/$(p)/src/`, is not one.
  - `bundle-glob`: a Makefile or `build.mk` `$(wildcard` whose pattern has
    a wildcard folder directly under a `*_SRC_DIR` reference, such as
    `$(wildcard $(INIT_SRC_DIR)/*/*.c)`, outside `src_wildcard`'s
    definition (R10).
  - `kind-map-reader`: a line naming `kind-map.txt` outside the three
    readers.
  - `make-reader-entry`: a line sourcing `make-reader.bash` outside
    `scripts/check-bundles.sh`, or naming a `make_reader::` function other
    than the five entry points outside `scripts/lib/make-reader.bash`.
  - `kind-map-entry`: a line naming a `kind_map::` function other than
    `kind_map::folder` and `kind_map::entries` outside
    `scripts/lib/kind-map.bash`.
- `service-path` is the one rule given paths rather than files: it prints
  each match as R24's `<path>: names server or daemon` and reads no file,
  so a file it can't read never arises. test-scaffolding's Interfaces gains
  the Now line R24 quotes, with a change log row.

### Gate wiring: `scripts/check`, `scripts/audit`, `scripts/check-app-manifests.sh`

- **Job:** run the new checks and read the moved tree (R9, R15, R17, R30).
- **Depends on:** the kind map readers, the checks above.
- **Interface:**
  - Every `*_DIR`, `CXX_FOLDERS` and `CXX_INCLUDES` entry naming a bundle
    comes from `kind_map::folder`; `CXX_FOLDERS` is each C++ bundle's
    folder, its `tests/` within it, and `tests/support/cxx`.
  - `source_files <pathspec>…` is `files` with every `src/*/*/tests/`
    left out; each pathspec over a bundle's folder that didn't reach its
    tests at the base uses it, and each that named `tests/<id>/` names
    `<folder>/tests/`, so each check reads the same files (Q1). Lizard's
    `-w src` run leaves out the same folders.
  - `bundle ids` reads the second level of `src/` (R15). The manifests the
    `app manifests` check gets leave out `src/libraries/` (R30).
  - The host checks `bundle kinds`, `tests not in image`, `library
    visibility` and `service naming`. `service naming` runs `service-path`
    over every tracked path outside `vendor/` and `service-line` over our
    code files, one pathspec list for each.
  - The host checks `makefile spells no bundle folder` (`bundle-folder`),
    `source globs leave out tests` (`bundle-glob`), `only the readers open
    the kind map` (`kind-map-reader`) and `readers used through their
    entry points` (`make-reader-entry`, `kind-map-entry`).

### Library manifests

- **Job:** each library bundle's `manifest.kdl` gains its node from
  [Visibility](spec.md#visibility), below its comment (R26, R37).

### Config service

- **Job:** R18 to R22: `git mv` of the config bundle's `server/` and the
  files R18 names; the [Renames](spec.md#renames) across the Makefile, the
  init, the config bundle, the display's config client, `scripts/` and
  `check-lines.sh`; the messages and labels of R21; and `Render`'s header
  line in `service/core/document.cc`. A file's header is a KDL comment the
  reader drops, so an old file reads as before (R22).

### Mutation scope: `tools/mutationscope/`

- **Job:** R38.
- **Interface:** `cli.py` passes the core the bundle folders,
  `src/<kind>/<id>` from the kind map, in place of the names under `src/`.
  `scope.py`'s `_in_a_bundle_folder` and `_bundles_of` match a path below
  a folder, its `tests/` included, so a change under a bundle's `tests/`
  reaches the programs it reached under `tests/<id>/`.

### Tool configs

- **Job:** R11, R12 and the Python tests' move (R4, R5).
- **Interface:** `gcovr.cfg`'s filters name the new folders and exclude
  `.*/tests/.*`; `pyproject.toml`'s `pythonpath` and `mypy_path` are `.`
  and `tests/support`, `testpaths` the tools' `tests/`, ruff's test
  ignores cover `tools/*/tests/**`, and coverage omits `tools/*/tests/*`;
  a tool's tests import their helpers as `tools.<tool>.tests.<module>`.
  `.opengrep/solibre.yaml`, `.editorconfig` and `.gitattributes` take
  `src/*/<id>/` with `tests/` excluded where the base's path didn't reach
  tests.

### Docs and specs

- **Job:** R12, R14, R16, R23, R24, R25, R36, R39: `README.md`, `docs/README.md`,
  `docs/architecture/gui.md`, every component doc and Doxyfile, the
  glossary, and each spec and design, each with one change log row; the
  `git mv` of `docs/specs/config-server/` to `config-service/`.
  `docs/README.md`'s Decisions list also gains records 0015 and 0016.

## Boundary types

- **Kind map to its readers:** text lines `<kind>/<id>`; each reader turns
  them into its own folders, as a make word, a Bash line or a Python
  string.
- **Makefile text to the checks:** the reader's expanded values and its
  tab-separated lines; an unexpanded `$(…)` stays as text, never guessed,
  and fails the check wherever a check reads it (Errors).
- **Checks to the gate:** problem lines on standard output and the exit
  status, as `host_check` takes them.

## Flows

- **Phase 1, nothing moved:** the kind map, its readers giving `src/<id>`,
  `<P>_SRC_DIR` for every bundle, `src_wildcard`, the edition table and the
  `kind_map::` folders in `scripts/check`; the gate passes and the staged
  edition is unchanged (Q2).
- **Phase 2, the move (one commit):** `git mv` of each bundle to
  `src/<kind>/`, of `tests/<id>/` into it and of each tool's tests; each
  reader's one line; every path R12 to R14 and R38 name; the breaches (R13).
- **Phase 3:** the config service renames and their docs; then the library
  nodes and `library visibility`; then `bundle kinds`, `tests not in
  image`, `service naming`, the other new line rules and their breaches.
- **A gate run:** `scripts/check` sources `kind-map.bash`; each new host
  check runs without Docker; the first `check-bundles.sh` of a run saves
  what the reader read to the file `MAKE_READER_STATE` names, in the run's
  folder, and the next two restore it, so the Makefile is read once a run
  (Q3). Without the variable each rule reads it itself.

## State and concurrency

None: each check reads files and writes nothing. The Makefile's state is
as before.

## Errors

- **Makefile:** `src_dir` stops make with `<id> is not in
  config/kind-map.txt`.
- **Kind map readers:** `kind_map::folder` prints the same and returns 1,
  and `scripts/check` exits on it at start, under `set -e`; `cli.py`
  raises its `InputError`.
- **Makefile reader:** a line of a form `load` doesn't accept, a table
  word, link list word, owner or
  `<P>_BUNDLE` it can't resolve, and any word of an image file list or
  target or prerequisite of a rule under `$(BUNDLES)` still holding `$(`
  after expansion, prints `check-bundles.sh: <file>:<line>: cannot read
  <what>` and exits 2, so a new form fails the gate and never passes
  unread.
- **Checks:** problems as the spec words them, exit 1; `host_check`
  prints `==> <name> failed (`.

## Dependencies

None new. Bash 4.4, `git` and the coreutils on the host, as the other host
checks use. Guides: build/Make, languages/BASH, languages/Python,
data/TOML and data/YAML for the configs; `config/kind-map.txt`, like
`*.txt`, has no guide.

## Testing

- **Breaches (rules-bite, R35):** each of R24 (one for a path, one for a
  line), R27, R28, R31 (`installs as`), R32, R33 (one of each kind, the
  file list one through a library's `library_files` list), and the
  `bundle-folder`, `bundle-glob`, `kind-map-reader`, `make-reader-entry`
  and `kind-map-entry` rules has a patch in
  `scripts/breaches/`, and every old breach is moved to the new paths
  (R13). rules-bite runs them all.
- **Mutation scope:** pytest cases for a data file under a bundle's
  `tests/`, a source file and a header in the new layout, with folders from
  a kind map in `tmp_path` (R38).
- **Acceptance, once, at the end:** each shipped program's and library's
  object list and the staged edition's paths and modes against the base's,
  moved paths mapped (R10, Q2); the gate's file lists per check, the test
  programs and Python tests run, and gcovr's file list and line counts
  against the base's (Q1); the `git grep` of R12 and R36; the time of the
  four checks on a warm `--all` (Q3); `git log --follow` on sampled moved
  files (R6). The results go in `measurements.md`.
- **The audit and the smoke test (R17):** a full audit, which rebuilds
  because store entries, such as unit records, key on the moved paths, then `make stop` and `make run`; the
  smoke test checks `config-service` by name and its log prefix (R19).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Kind map, Makefile (bundle folders) |
| R2 | Kind map, Bundle checks (`kinds`) |
| R3 | Makefile (bundle folders), Gate wiring |
| R4 | Tool configs |
| R5 | Tool configs |
| R6 | Flows (phase 2 `git mv`), Testing |
| R7 | Makefile (bundle folders) |
| R8 | Kind map readers, Makefile, Line rules (`bundle-folder`) |
| R9 | Kind map readers, Gate wiring |
| R10 | Makefile (`src_wildcard`), Line rules (`bundle-glob`), Testing |
| R11 | Tool configs |
| R12 | Docs and specs, Tool configs, Gate wiring |
| R13 | Testing (breaches) |
| R14 | Docs and specs |
| R15 | Gate wiring (`bundle ids`), Docs and specs |
| R16 | Docs and specs |
| R17 | Gate wiring, Testing |
| R18 | Config service |
| R19 | Config service, Makefile |
| R20 | Config service |
| R21 | Config service |
| R22 | Config service, Docs and specs |
| R23 | Config service, Docs and specs |
| R24 | Line rules (`service-path`, `service-line`), Gate wiring, Docs and specs |
| R25 | Docs and specs |
| R26 | Library manifests |
| R27 | Makefile reader (`links`), Bundle checks (`visibility`) |
| R28 | Bundle checks (`visibility`) |
| R29 | Bundle checks (`visibility`) |
| R30 | Gate wiring |
| R31 | Makefile (edition table), Makefile reader, Bundle checks (`kinds`) |
| R32 | Makefile (edition table), Bundle checks (`kinds`) |
| R33 | Makefile reader (`rules`, `value`), Bundle checks (`tests-in-image`) |
| R34 | Makefile (edition table) |
| R35 | Testing (breaches) |
| R36 | Docs and specs |
| R37 | Library manifests |
| R38 | Mutation scope |
| R39 | Docs and specs |
| Q1 | Gate wiring (`source_files`), Tool configs, Testing |
| Q2 | Makefile (edition table), Testing |
| Q3 | Makefile reader, Bundle checks, Line rules, Testing |

## Boundary rules

Each is a host check of `scripts/check` unless it says otherwise.

- Only the three kind map readers open `config/kind-map.txt`:
  `check-lines.sh kind-map-reader` over the Makefile, `build.mk` files,
  `scripts/` and `tools/`, leaving out `scripts/lib/kind-map.bash`,
  `tools/mutationscope/cli.py`, `scripts/breaches/` and `check-lines.sh`;
  in the Makefile it allows the one `KIND_MAP_FILE` line.
- No Makefile or `build.mk` path word begins with `src/` but in
  `src_dir`'s definition: `check-lines.sh bundle-folder`.
- No Makefile or `build.mk` glob puts a wildcard folder directly under a
  bundle's folder but `src_wildcard`: `check-lines.sh bundle-glob`.
- Only `scripts/check-bundles.sh` sources `scripts/lib/make-reader.bash`,
  and outside each reader's file only its entry points are named:
  `check-lines.sh make-reader-entry` and `kind-map-entry` over `scripts/`,
  leaving out `scripts/breaches/` and `check-lines.sh`.
- `scripts/check-bundles.sh` and `scripts/lib/make-reader.bash` run no
  `docker`: the existing `docker-call` rule.
- `tools/mutationscope/scope.py` reads no files: the existing
  `scope-core-pure` rule.
- Outside each component, code uses only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-14 | Bundle checks, Gate wiring | `visibility` prints `malformed node` (R28); the reader's state is shared through `MAKE_READER_STATE`; `tests-in-image` exits 2 for an image file list word it can't resolve. | Rebuild review 1. |
