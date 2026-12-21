# Spec: source-layout

## Summary

`src/` is laid out as the edition installs: each bundle's folder moves from
`src/<bundle-id>/` to `src/<kind>/<bundle-id>/`, where `<kind>` is the
folder of `/system/current/` it installs under, and our own source compiled
into several programs moves to `src/internal/`. Each bundle's tests move
into its own `tests/` folder and each tool's beside the tool, leaving the
root `tests/` the smoke test and shared helpers. Our own code says
"service", never "server" or "daemon": the config bundle's `server/`
becomes `service/` and its program `config-service`. Each library's
manifest says whether it is public or private, and the gate refuses a
link to a private library from a bundle it doesn't name. Four new gate
checks hold the layout. The users are developers and agents reading and
building the tree; the installed system changes only in the config
service's program name and its file header. The plan is the decisions
document `.vibes/ideas/source-layout.md` (decisions 1 to 15, settled).

## Scope

**In scope:**

- Moving every bundle, its tests and the tools' tests (R1 to R7).
- The Makefile, `scripts/`, the gate's and the audit's checks, configs,
  breach patches, docs, component docs, `GLOSSARY.md`, and the earlier
  specs and designs, for the new paths (R8 to R17, R38).
- The service renames (R18 to R25, R36).
- Library visibility (R26 to R30, R37, R39) and the layout checks (R31 to
  R35).

**Out of scope:**

- Splitting the display's `protocol/`, `shared/` and `scene/` into their
  own bundle, and taking `test-client` off the image (the next task).
- An edition rule for dev-only bundles (`demo`, `gui-check`,
  `test-client`) and a `development/` kind; they stay where they install.
- The rest of the manifest format, and enforcing visibility at run time.
- Installed app folder names (`files.app` stays as built), bundle ids,
  `vendor/` and `config/`'s layout.
- The config bundle's static `libconfig.a` and the internal code's static
  links: they aren't library bundles.

## Definitions

- **Bundle, Manifest, App, Store, Seed corpus:** as `GLOSSARY.md` defines
  them; **Kind**, **Service**, **Internal code**, **Public library** and
  **Private library** are added to it with this spec.
- **Base:** master at 3e4f6f73, before this task.
- **Kind map:** the one list pairing each bundle id and each internal code
  folder's id under `src/` with its kind, or `internal`.
- **Link list:** a list in the Makefile or a bundle's `build.mk` of the
  library bundles one of the bundle's programs or libraries links, such as
  `DISPLAY_LINKS`, `WORKER_LINKS` or `LIBINPUT_LINKS`; a `*_LINK_ONLY`
  list is not one. A list belongs to the bundle whose build folder,
  `build/obj/bundles/<bundle-id>/`, its program or library is written to:
  `WORKER_LINKS`, `CLIENT_LINKS` and the helpers' `$(2)_LINKS` are the
  display's, `CONFIG_LINKS` the config bundle's. A bundle **links** a
  library when any of its link lists names it.
- **Image file list:** a bundle's explicit list of the files its folder in
  the edition holds, such as `TOOLKIT_FILES`.
- **Old-form path:** `src/<id>` or `tests/<id>` for an id of the
  [Layout](#layout); the placeholder forms `src/<bundle-id>/`,
  `src/<bundle>/`, `src/<name>/`, `tests/<bundle-id>/`, `tests/<bundle>/`
  and `tests/<name>/`; a glob that takes a folder directly under `src/` for
  a bundle's, such as `src/org.solibre.*/` or `src/*/build.mk`;
  `tests/<tool>` for a tool of `tools/`; or `tests/import_rule.py`.
- **Dated record:** a file under `docs/adr/`, a spec's `measurements.md`,
  or a file under a spec's `research/`. They keep the paths they were
  written with.
- **Our code files:** tracked files that aren't Markdown, under `src/`,
  `tests/`, `tools/`, `scripts/`, `docker/` and `config/`, and the root's
  `Makefile`, `Dockerfile`, `pyproject.toml`, `gcovr.cfg` and dotfiles,
  less `scripts/breaches/` and `scripts/check-lines.sh`.
- **Breach:** a patch in `scripts/breaches/` that vibes' rules-bite applies
  to show its check fails (`Rule:` and `Fails with:` header lines).

## Requirements

### The move

- **R1:** Each bundle's folder is at `src/<kind>/<bundle-id>/` for the kind
  the [Layout](#layout) gives it, and `org.solibre.kdl` and
  `org.solibre.service-kit`, internal code, are at `src/internal/<id>/`. Each file
  keeps its path within the folder.
- **R2:** `src/` holds only the folders `applications`, `services`,
  `commands`, `libraries`, `fonts` and `internal`. A kind with no bundle
  has no folder.
  Now: file-libraries R29: the folders also include `icons`.
- **R3:** Every file of `tests/<id>/` is at
  `src/<kind>/<id>/tests/` (or `src/internal/<id>/tests/`)
  with the same path below it, the fuzz seed corpora and
  `equivalent-mutants.txt` included.
- **R4:** Every file of `tests/<tool>/` for the twelve tools of `tools/`
  is at `tools/<tool>/tests/` with the same path below it.
- **R5:** The root `tests/` holds only `smoke/` and `support/`;
  `tests/import_rule.py` is `tests/support/import_rule.py`.
- **R6:** `git log --follow` on any moved file shows its commits from
  before the move, except the 43 files listed under R6 in
  `measurements.md`, small files with identical copies that git can't pair
  to one source.
- **R7:** Bundle ids, the build folders `build/obj/bundles/<bundle-id>/`,
  and every installed path except R19's are as at the base. Object and
  test-program paths under `build/obj/` that mirror a source path, such as
  `core.objs/tests/org.solibre.init/core/test_time`, follow its move.

### Paths follow the move

- **R8:** The Makefile takes every bundle's source folder from one
  variable per bundle, made from the kind map. No other Makefile line
  spells `src/<kind>/` or a bundle's folder.
- **R9:** `scripts/check` and `scripts/audit` take every bundle folder they
  name from the kind map, which they read and don't copy.
- **R10:** No source under a `tests/` folder is compiled into a program or
  library the edition ships: every source glob of the Makefile, the gate
  and the audit, such as `$(INIT_SRC_DIR)/*/*.c`, leaves out `tests/`.
  Acceptance: each shipped program's and library's object list is the
  base's, moved paths mapped.
- **R11:** The coverage filters (`gcovr.cfg`, the Python coverage
  settings) leave out every `tests/` folder.
- **R12:** No tracked file outside `vendor/` and the dated records names an
  old-form path. Acceptance: `git grep -E` for the old-form paths finds
  only dated records and this task's own spec and design. This covers the Makefile, `build.mk` files,
  `scripts/`, `.opengrep/`, `.gitattributes`, `.editorconfig`,
  `pyproject.toml`, `gcovr.cfg`, Doxyfiles, the init's equivalent mutant
  list, the scope tool's tests, `README.md`, `docs/`, component docs,
  `GLOSSARY.md`, and the specs and designs (R14).
- **R13:** Every breach naming an old-form path (36 at the base) names the
  new path, and still makes its check fail.
- **R14:** Each `spec.md` and `design.md` under `docs/specs/` that names an
  old-form path names the new path instead, a placeholder form taking
  `src/<kind>/`, and gains a change log row: the date, the ids or sections
  whose text changed, `Paths moved by source-layout.` and `source-layout
  R14.`
- **R38:** The audit's mutation scope finds a bundle's folders in the new
  layout: mutation-scope's test bundle folder is `src/<kind>/<name>/tests/`
  (or `src/internal/<name>/tests/`), and R2's `src/<name>/` or
  `tests/<name>/` is the bundle's folder `src/<kind>/<name>/` (or
  `src/internal/<name>/`). `tools/mutationscope` and its tests follow, and
  mutation-scope's Definitions and R2 gain `Now: source-layout R38.`
  Acceptance: a branch whose only change is a data file under a bundle's
  `tests/` takes up the same programs as the same change at the base.
- **R15:** The `bundle ids` check fails, printing `src/<path> is not a
  bundle id`, for a folder under `src/<kind>/` or `src/internal/` not
  named by a bundle id. filesystem-hierarchy R2 gains `Now: source-layout
  R15.`, with a change log row.
- **R16:** The README's layout section describes `src/<kind>/<bundle-id>/`,
  `src/internal/`, each bundle's `tests/`, `tools/<tool>/tests/` and the
  root `tests/`, and `docs/README.md` lists this spec.
- **R17:** The smoke test, the gate (`scripts/check --all`) and the full
  audit pass on the new layout.

### Service, never server

- **R18:** The config bundle's `server/` folder is `service/`, and in its
  `tests/`, `server/` is `service/` and `integration/test_server.cc` is
  `integration/test_service.cc`; `server/sys/server.cc` and `server.h` are
  `service/sys/service.cc` and `service.h`.
- **R19:** The config bundle's program is `config-service`, installed as
  `/system/current/services/org.solibre.config/config-service`; init starts
  it under that name, its process's `comm` is `config-service`, and its log
  lines begin `config-service: `.
- **R20:** Each name in our code files that says server or daemon for one
  of our programs is renamed, including the [renames](#renames). The sides
  of a connection are the client and the service.
- **R21:** Each message our programs print that calls our service a server
  says service: init's `the config server keeps failing` is `the config
  service keeps failing`, `cannot give %s to the config server: %s` is
  `cannot give %s to the config service: %s`, and `cannot start the config
  server: %s` is `cannot start the config service: %s`. The smoke test's
  label `config server` is `config service`; so is any other message or
  label R24 would refuse.
- **R22:** The config service writes the first line of each config file as
  `// Written by the config service: <app id> <config name>.` A file with
  the old line is read as before and gets the new line at its next write.
  config-service's Config file section says so, with a change log row.
- **R23:** `GLOSSARY.md`, `README.md`, `docs/architecture/gui.md`, every
  component doc under `src/` and every comment in our code files say
  service where they said server or daemon for one of ours ("display
  server" becomes "display service"). In Markdown, third-party names stay,
  such as the Docker daemon and make's jobserver. In our code files, a
  mention of a third-party server or daemon is reworded without the words,
  as R24 requires: `.opengrep/dockerfile.yaml`'s "whatever the server
  sends" says "whatever the download's host sends", and
  `api/monitor.cc`'s "as no daemon sends any other" in the udev bundle
  says "as no other process sends any".
- **R24:** A gate check, `service naming`, fails when a tracked path
  outside `vendor/` holds `server` or `daemon` (any case, inside a word
  too), printing `<path>: names server or daemon`, or any whole line of
  our code files does, comments and strings included, printing
  `<path>:<line number>:<line>`. It allows only `jobserver` and
  `NBD_SERVER`, and no other name, path or citation. It reads no Markdown,
  so the config-service spec's prose (R36) is not checked. The path check
  is a `check-lines.sh` rule given paths, not files, so test-scaffolding's
  Interfaces gains `Now: source-layout R24: a rule may check the paths it
  is given, reading no file, printing each matching path as <path>:
  <message>.`, with a change log row.
- **R25:** Each spec or design naming a path, program or identifier R18 to
  R20 renames, or quoting a message, label or other text of our code files
  that R21 to R24 change, names or quotes the new one, with a change log
  row `Renamed by source-layout.` and `source-layout R25.` These include
  config-server R54, R56, R61, its Smoke test row `config server` and its
  User decisions, console-shell's Smoke test rows and whole-log check, and
  smoke-speed's labels.
- **R36:** The spec folder `docs/specs/config-server/` is
  `docs/specs/config-service/`, and every `config-server R<n>` citation
  and every path or link to that folder, in code, tests, specs and docs,
  says `config-service` instead. That spec's prose keeps the word server
  where R25 doesn't rename it, and it gains a change log row as R25 gives,
  citing `source-layout R36.` too; so does each other spec or design this
  changes. Acceptance: `git grep -E 'config-server( R[0-9]|/)'` finds
  only dated records and this task's own spec and design.

### Library visibility

- **R26:** Each library bundle's manifest holds one `library` node, as
  [Library manifest](#library-manifest) gives, with the visibility and
  linkers of [Visibility](#visibility). Its other lines are comments or
  blank.
- **R39:** Each earlier requirement that holds a library bundle's manifest
  to a comment alone, console-shell R19 (musl), gui-toolchain R35 and
  toolkit-demo R3 (the toolkit, through gui-toolchain R35), gains `Now:
  source-layout R26: a library's manifest also holds its library node.`
- **R27:** A gate check, `library visibility`, fails when a bundle links a
  private library whose linkers don't name it, printing `<bundle> links
  private library <library>, which allows only <linker>, ...`.
- **R28:** It also fails, printing `<manifest>: <problem>`, when a library
  bundle's manifest has no `library` node (`missing library node`), more
  than one (`more than one library node`), a single line that isn't a
  node of that form, such as a bare value, a child block or another node
  name (`malformed node`), a visibility other than
  `public` or `private` (`invalid visibility <value>`), a private one with
  no linkers (`private library names no linker`), a public one with
  linkers (`public library names linkers`), a linker that isn't a bundle
  of the Layout other than internal code (`linker <id> is not a bundle`),
  a linker named twice (`linker <id> named twice`), or another property
  (`unknown property <key>`); or when a bundle that isn't a library has a
  `library` node (`library node outside libraries`).
- **R29:** A public library may be linked by any bundle: changing a
  private library's node to `library visibility="public"` is the only edit
  that lets every bundle link it.
- **R30:** The `app manifests` check skips library manifests, and still
  checks every app manifest as before.
- **R37:** The gate refuses no link the base makes: each private library's
  linkers are the decisions document's, widened, by the user's decision,
  to every bundle that links it at the base (HarfBuzz for FreeType,
  gui-check for FreeType and HarfBuzz, libinput for libevdev, mtdev and
  udev), as [Visibility](#visibility) gives.

### Layout checks

- **R31:** A gate check, `bundle kinds`, fails when a bundle's folder is
  under a kind other than the one its image file list or font list is
  staged under,
  printing `src/<kind>/<bundle-id> installs as <kind>`; when the kind map
  and the folders under `src/` differ, printing `src/<path> is not in the
  kind map` or `<bundle-id> has no folder under src/`; or when a folder
  directly under `src/` is not a kind or `internal`, printing `src/<name>
  is not a kind`.
- **R32:** It also fails, printing `src/internal/<id> is installed`,
  when internal code has an image file list or a manifest, and printing
  `<bundle-id> is not installed` when a bundle has neither an image file
  list nor a font list.
- **R33:** A gate check, `tests not in image`, fails, printing
  `<bundle-id> ships <file> from tests`, when a word of an image file list
  has a `tests` path component, or names a file that a Makefile rule makes
  in the bundle's build folder from a prerequisite under a `tests/` folder
  or `build/obj/tests/`. Acceptance: one breach of each kind fails it.
- **R34:** The edition is staged only from the image file lists, the font
  lists, toybox's applet links, musl's loader link and the keymap data;
  nothing else is copied into it. The init gains an image file list, its
  program at 0755 and `manifest.kdl` at 0644, staged as at the base.
- **R35:** Each of R24, R27, R28, R31, R32 and R33 has a breach, and
  rules-bite shows every breach, old and new, makes its check fail.

## Interfaces

### Layout

| Kind | Bundles |
| --- | --- |
| `applications` | `org.solibre.files`, `org.solibre.text-editor`, `org.solibre.system-settings`, `org.solibre.demo` |
| `services` | `org.solibre.display`, `org.solibre.desktop`, `org.solibre.config` |
| `commands` | `org.solibre.init`, `org.solibre.sandbox`, `org.solibre.gui-check`, `org.gnu.bash`, `net.landley.toybox` |
| `libraries` | `org.solibre.toolkit`, `org.solibre.udev`, `org.libc.musl`, `org.llvm.libcxx`, `org.freetype`, `io.github.harfbuzz`, `io.github.tehreer.sheenbidi`, `io.github.adah1972.libunibreak`, `org.freedesktop.libinput`, `org.freedesktop.libevdev`, `org.bitmath.mtdev`, `org.xkbcommon` |
| `fonts` | `me.rsms.inter`, `com.jetbrains.mono`, `io.github.notofonts.noto-sans`, `com.google.noto-color-emoji` |
| `icons` | `org.solibre.icons` |
| `internal` | `org.solibre.kdl`, `org.solibre.service-kit` |

### Library manifest

KDL v2, one node with properties only, as an app's `app` node:

```kdl
library visibility="public"
library visibility="private" linkers="org.solibre.display org.solibre.gui-check"
```

`linkers` is bundle ids separated by single spaces.

### Visibility

| Library | Visibility | Linkers |
| --- | --- | --- |
| `org.solibre.toolkit`, `org.libc.musl`, `org.llvm.libcxx` | public | |
| `org.freetype` | private | display, gui-check, harfbuzz |
| `io.github.harfbuzz` | private | display, gui-check |
| `io.github.tehreer.sheenbidi`, `io.github.adah1972.libunibreak` | private | display |
| `org.freedesktop.libinput`, `org.xkbcommon` | private | display, gui-check |
| `org.freedesktop.libevdev`, `org.bitmath.mtdev`, `org.solibre.udev` | private | display, gui-check, libinput |

Linkers are written as full bundle ids: display is `org.solibre.display`,
gui-check `org.solibre.gui-check`, harfbuzz `io.github.harfbuzz`, libinput
`org.freedesktop.libinput`.

### Renames

| Was | Is |
| --- | --- |
| `config-server` (program) | `config-service` |
| `CONFIG_SERVER_*`, `BUILD_CONFIG_SERVER` | `CONFIG_SERVICE_*`, `BUILD_CONFIG_SERVICE` |
| `-DSOLIBRE_CONFIG_SERVER_COMMAND` | `-DSOLIBRE_CONFIG_SERVICE_COMMAND` |
| test programs `config-server-core`, `config-server-sys` | `config-service-core`, `config-service-sys` |
| checks and `check-lines.sh` rules `config-server-*`, "config server ..." | `config-service-*`, "config service ..." |
| `ServerMessage`, `DecodeServer…` and every other `Server` identifier of the config protocol | `ServiceMessage`, `DecodeService…`, `Service…` |
| init's `step_config_server` and its other `server` names | `step_config_service`, `service` |
| `scripts/start-priority.sh`'s server, `_START_PRIORITY_SERVER`, `server.pid` | runner, `_START_PRIORITY_RUNNER`, `runner.pid` |

### Gate checks

`bundle kinds`, `tests not in image`, `library visibility` and `service
naming` are host checks of `scripts/check`, run in every mode, named to
`--only`, failing as `==> <name> failed (`.

## Quality requirements

- **Q1:** Every check of the gate and the audit reads the same files as at
  the base, moved and renamed paths and programs mapped, plus the new checks; the same test
  programs and Python tests run, and the coverage report lists the same
  source files with the same line counts, except the files whose lines
  R18 to R23 change.
- **Q2:** The staged edition holds the same paths, with the same modes, as
  at the base, except `config-server` replaced by `config-service`.
- **Q3:** The four new checks together add under 10 seconds to a warm
  `scripts/check --all` on the developer's Mac.

## Constraints

- Vendor sources are never changed; vendor and kernel option names keep
  their spelling.
- Bash 4.4 for scripts; the gate's host checks need no Docker.
- New boundary checks follow `scripts/check-lines.sh` and its breach form.
- Earlier specs are amended only as R14, R15, R22, R24, R25, R36, R38 and
  R39 say; decision records are not edited. Each spec or design this task
  changes gains one change log row, holding every change's text and citing
  every id that changed it.
- The plan's order: variables and narrowed globs first, with nothing
  moved; the move in one commit; then the renames, visibility and the
  layout checks.

## Assumptions

- `tests/import_rule.py` is a shared helper, so it joins `tests/support/`.
- Dated records and paths to things gone for other reasons (`src/init/`,
  `tests/scripts/`) keep their text: they record what was so.
- Nothing reads a library manifest at run time, so the new node changes no
  program's behaviour.
- `config-service` is 14 bytes, within the 15 of a `comm`.
- Every component doc, not only the config bundle's, is reworded (R23),
  since each says "server" for the display or the config service.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | R24, Constraints | A line match prints `<path>:<line number>:<line>`, check-lines.sh's form; the path check is a `check-lines.sh` rule given paths, amending test-scaffolding's Interfaces. | Design review 1, project-docs-reviewer 1. |
| 2026-12-13 | R24 | The Now line R24 gives test-scaffolding's Interfaces also says a path rule prints each matching path as `<path>: <message>`. | Spec review 3, spec-reviewer 1. |
| 2026-12-14 | R28, Q3 | R28 names the `malformed node` case; the three checks that read the Makefile share one read of it in a gate run. | Rebuild review 1, spec-reviewer 1 and 6. |
| 2026-12-14 | R6 | R6 excepts the 43 moved files whose history `git log --follow` doesn't find, listed in `measurements.md`. | The user's decision (2026-12-14): rewriting the history meant redoing the move and every later commit. |
| 2026-12-21 | R2, Layout | R2 and the kinds table gain a `Now: file-libraries R29` line: the kind `icons`, holding `org.solibre.icons`. | file-libraries R29. |
