# Design: toolkit-parts

## Kind of software

Kinds and conventions as in spreadsheet's design, which this extends:

- **OS components** (the OS components guide): the display core and the
  scene worker stay pure cores with thin edges and one single-threaded loop
  each; this task changes their stacking, focus, decorations, cursors,
  pop-up menus and text history.
- **System library** (the Libraries guide): the toolkit, behind its public
  headers and export list; every new part is public API for app authors.
- **Apps** (the Desktop applications guide, at the scale of small apps):
  Files, the desktop, Text Editor, Spreadsheet, System Settings and the
  demo move onto the toolkit's parts, their pure cores unchanged in kind.
- **Build tooling and tests:** the Makefile, protogen's schemas, the gates,
  the audit's harnesses, the reference cases and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` its
`display-core/` and `display-worker/`; `<K>` `src/libraries/org.solibre.toolkit`;
`<F>` `src/applications/org.solibre.files`; `<DT>`
`src/services/org.solibre.desktop`; `<TE>` `src/applications/org.solibre.text-editor`;
`<SP>` `src/applications/org.solibre.spreadsheet`; `<DM>`
`src/applications/org.solibre.demo`; `<SS>`
`src/applications/org.solibre.system-settings`; `<SK>`
`src/internal/org.solibre.service-kit`; `<U>` `src/libraries/org.solibre.udev`.

## Approach

**A value that may be absent is an optional**
([0023](../../adr/0023-a-value-that-may-be-absent-is-an-optional.md), R37).
Every public call this task adds or changes follows it; [Optionals
audit](#optionals-audit) lists the calls on master that change.

**The core keeps dialogs above their owner and hides panel windows**
([0024](../../adr/0024-the-core-stacks-windows-in-layers-with-owned-windows-above-their-owner.md),
R11 to R13, R71). A window's record gains an optional owner and two kinds,
`panel` and `pop-up`. `WindowStack` keeps one order and derives it from
layers after every change: normal windows, each followed directly by the
windows it owns, newest topmost; then the focused app's panel windows;
then the bar and dock; then menus and pop-ups. A raise moves a window's
whole group (its owner chain's root and everything owned under it), so a
press on an owner or a dialog raises both. Panel windows of an app that
isn't focused stay in the stack, marked hidden: drawn nowhere, hit by no
press, left out of the window record, and shown again in place when their
app is focused. One function, `Restack`, holds the layer rule.

**Undo is a toolkit stack; text history stays in the worker**
([0025](../../adr/0025-undo-is-a-toolkit-stack-text-history-stays-in-the-worker.md),
R43 to R57). `UndoStack` is NSUndoManager's model over a pure `UndoSteps`
in `core/`, taking all its memory through a memory port: `Register` holds
the reversal and reserves the step's room before the app changes anything,
so the turn's end joins the step without failing (R49). A field or text
area that joins a stack (`joins-undo`) keeps its worker history, each
worker step now carrying a serial: the worker reports each step `added`,
`merged`, `undone`, `redone`, `stale` or `cleared` (`text-step`) in one
ordered stream, and the toolkit stands a **Typing step** in the stack for
each `added`, whose reversal sends `undo-text` with that serial. The
worker acts only when its history's top step in that direction has the
serial, else answers `stale`, and the toolkit drops the step (R48). A
joined field's Super+Z that no enabled menu item takes is not undone in
the worker but sent as `undo-asked`, kept for a busy app as `picked` is,
so the app's stack orders it (R51, R52). `SetClean` sends `text-break` to
the stack's joined fields so a save separates two typing runs (R46); a
`merged` report into the step at the clean mark makes the stack not
clean. Merging stays the worker's, and its order is the worker's one
stream: every message to an app passes one door, `Worker::ToApp`, which
ends that app's joined fields' and areas' runs unless the message's kind
is one R51 names as not ending them, so a click and the text typed after
it reach the app in the order the user made them. The app's own
`text-break` (each registration outside Undo and Redo) names the serial
it last heard for the field, so a run the worker already ended isn't
split again; it covers steps no input caused, with R51's known window.
Each Typing step is a step of its own (R44);
`text-step` goes to the stack of the field's window, keyed by the field's
`{window, node}`; and a step dropped unrun between the stack's place and
its clean mark, any step R48 drops, an `added` the stack can't hold, or a
serial the worker's bounded history evicts (reported `stale`) loses the
clean mark (R47). A reversal takes no memory but the room the stack holds
for its one registration (R49): an app whose change needs memory holds it
from registration, as Spreadsheet's prepared change does, so `UndoResult`
keeps two outcomes.

**The memory port and the owned descriptor are public toolkit headers**
([0026](../../adr/0026-the-memory-port-and-owned-descriptor-are-toolkit-headers.md),
amending 0020; R58, R59). `memory.h` (the `MemoryPort`, `HeapMemory()`,
and `FallibleVector`, `FallibleText`, `FallibleArray`, header-only
templates) and `owned_fd.h` (`OwnedFd`, header-only) are public;
`MemoryPort::Allocate` gives `std::optional<void *>`, empty when it can't,
never null (ADR 0023), and `Free` takes only what it gave. The
toolkit's internals use them, giving `TextRope` a `RopeAllocator` adapter
over a port. Spreadsheet's pure core names `memory.h` alone of the
toolkit. Services and `udev` sit below the toolkit, so they can't name its
headers: `<U>` moves onto `<SK>`'s internal `kit/unique_fd.h`, which
holds the one copy below the toolkit (R59's "else" branch).

**The worker builds every pop-up menu from its items**
([0027](../../adr/0027-the-scene-worker-builds-pop-up-menus-from-their-items.md),
R24 to R27). Hover and closing must work while the app hangs (R25), so the
app sends the items, not widgets: `open-pop-up` for an app, and for the
desktop a `menu` window whose `create-window` carries the items (R27).
The worker's `pop_up_menu` builds the menu's scene from the items by
desktop's Menus look, one builder for both, and answers `pop-up-answer`
with the picked item's id or 0. For an app it also closes the menu itself
on Escape. The core, which trusts no worker, closes an app's pop-up
itself on a press outside it, on focus moving and when its owner or app
goes, and sends the worker `close` only as a notice, which the worker
answers as none; a worker that never closes its pop-up can't hold the
screen. For the desktop the worker reports Escape and picks and leaves the
closing to the desktop, as desktop R24 to R30 say. The desktop's front
door is `Desktop::CreateMenuWindow(anchor, menu)`, taking a
`PopUpMenu<T>`'s untyped core as `Show` does; the window holds no widgets,
and its picks and Escape come back as `pop-up-answer` for that window (0
for Escape), mapped to the menu's `OnAnswer` through the same
`pop_up_items`. `Show` stays for apps alone.

**Tab content is hidden, not removed.** `set-box` gains `hidden`: a hidden
node and everything in it has no box, draws nothing, takes no press and no
focus, and a focused control in it loses focus (`field-focus` false), so a
field in a tab keeps its text, caret and history while another tab shows
(R70). Not chosen: removing the content's nodes, which drops the worker's
text and history.

**The About values come with the connection.** The core already parses
and checks manifests; `start` (worker) and `environment` (app) gain an
`about` struct of the app's name, id, icon and R31's values, so the
toolkit builds the About window with no manifest parser of its own.
Picking `About <name>` goes desktop → `open-about` → core → the app's
worker → `about`, kept for a busy app as `settings` is (R32). Not chosen:
the toolkit reading `manifest.kdl`, a second parser of one format.

**Cursors are figures.** `CursorOutline` becomes `CursorFigure(shape)`: an
outline polygon and zero or more marks, each a polygon filled in
`cursor.border`. The pointing hand's outline is flattened once, at first
use, from its path (lines, cubic curves and an arc, each curve and the
arc sampled at 32 segments, under a quarter of a device pixel apart at the
largest scale) by a pure `drawing/path_flatten`, and each knuckle stroke
is a round-capped capsule polygon. So a shape can be any sampled curve plus inner strokes,
not a fixed point list (spec Cursors).

**Prompts answer with the app's value.** `PromptDialog<T>` is a header
template over the exported `Dialog`: it keeps the buttons' values and maps
the untyped dialog's answer (`std::optional` of a button's place, never
public) to `std::optional<T>` (R39). The application still owns it with
its window's node.

**Modifiers.** The worker's `Interaction` already tracks held modifiers per
window, reset on focus; `key` and `region` carry them as four bits.

Not chosen, overall: a private library for the shared parts (ADR 0021); a
second renderer of the menu look in the toolkit's widgets (two looks to
keep equal); the core undoing text (it holds no text).

### Spike first

The spike builds these before anything else, each to a passing test or a
finding:

1. **Stacking:** `WindowStack::Restack` with a dialog above its owner
   through raises, presses and closes, and panel windows hiding and coming
   back as the focused app changes (R11 to R13, R71), shown live in `make
   run`.
2. **Typing steps:** a joined text area typed into, undone and redone
   through the app's stack mixed with app steps, a busy app, a `stale`
   answer and the clean mark (R46, R48, R51, R52), against the real worker
   core and the toolkit's stack.
3. **The memory port shared:** Spreadsheet's core and `UndoSteps` over
   `memory.h`, every allocation failing in turn (R49, R58, Q4).
4. **The pop-up menu:** `pop_up_menu` drawing the desktop's menus with an
   unchanged look (desktop reference cases) and an app's pop-up closing
   while the app is stopped (R25, R27).

## Components

### Documents

- **Job:** R1 (the first commit), R2 (Now lines and change log rows, each
  in the commit of the part it describes), R66, R67.
- **Interface:** gui.md (R1); `GLOSSARY.md` as the spec gives it; the
  records 0023 to 0027, 0020 marked `Status: amended by 0025 and 0026`
  and 0022
  `Status: amended by 0025`; `docs/README.md` links this spec's folder and
  the new records; `<K>/docs/` pages for each new part, a how-to for undo
  and one for the window kinds; `<D>/docs/` the new messages and stacking;
  `<F>`, `<DT>`, `<TE>`, `<SP>` and `<DM>` `docs/` their changes; the
  toolkit's `Doxyfile` over the new headers. Besides R2's list the design
  adds Now lines on scene-workers' Outbox (kept `text-step`, `undo-asked`,
  `pop-up-answer`, `about`), Interfaces and messages (`window`'s
  `owner`, `buttons` and kinds; `start`'s `about`; `key`'s and `region`'s
  `modifiers`; `create-window`'s `buttons`, `owner` and `items`) and
  Decorations (the close button optional, R10); and on toolkit-demo's
  Theme additions (`separator`, `button.destructive.*`, `link.text`,
  `link.visited`), Toolkit API (`Click`, `Insert`'s `before`, `Remove`'s
  result, `CreateWindow`'s signature), App interface and Scene nodes
  (`set-box` `hidden`, `joins-undo`) and Decorations (R10).
  Toolkit-demo R3 is untouched (no new library).

### Schemas: `<D>/protocol/`

- **Job:** R14 and the spec's App interface.
- **Interface:** `app.kdl` version 8:

  | Change | Fields |
  | --- | --- |
  | `key`, `region` (worker) | gain `modifiers` u8: 1 Super, 2 Shift, 4 Alt, 8 Ctrl |
  | `create-window` (app) | gains `buttons` u8 (1 close, 2 minimize, 4 zoom; default 1), `owner` i32 (-1 none), kind `panel` 4; kind `menu` gains `items` (list of `menu-item`, 1 to 32, required for `menu`, empty for others) |
  | `set-box` (app) | gains `hidden` bool |
  | `set-field`, `set-text-area` (app) | gain `joins-undo` bool |
  | `environment` (worker) | gains `about` (struct `about-values`: `name`, `id`, `icon`, R31's ten, each a string of its rule's most, empty for absent) |
  | `open-pop-up` 73 (app) | `pop-up` (a new window id), `owner` (window), `anchor` i32 node or -1, `x`, `y`, `items` (1 to 32) |
  | `pop-up-answer` 74 (worker) | `pop-up` (an app's pop-up, or a desktop `menu` window), `item` u32 (0 for none, or Escape in a `menu`) |
  | `about` 75 (worker) | none |
  | `open-about` 76 (app, desktop only) | `app` u32 max 15 |
  | `undo-text` 77 (app) | `window`, `node`, `serial`, `redo` bool |
  | `text-break` 78 (app) | `window`, `node`, `serial` (end the run only if its step is still this serial) |
  | `text-step` 79 (worker) | `window`, `node`, `serial`, `change` (enum `added`, `merged`, `undone`, `redone`, `stale`, `cleared`) |
  | `undo-asked` 80 (worker) | `window`, `redo` bool |

  `worker.kdl` version 7: `window` (worker) gains `buttons`, `owner` u32 (0
  none) and kinds `panel` 4 and `pop-up` 5; `cursor-shape` gains `pointer`
  2; `start` gains `about`; `about` 46 (core) and `open-about` 47 (worker,
  with `app`). Version 7's and 6's other messages stay.

### Scene rules: `<D>/scene/`

- **Job:** the rules the toolkit refuses with and the worker rejects with,
  in one place (R14, R26, R50, R70, R72).
- **Interface:** `rules.h`: an owner or anchor must be the sender's own
  shown normal window or one of its nodes; a `panel`, `open-pop-up` or
  owner from the desktop's connection is a rule broken; a node message
  from an app naming its pop-up window, or a desktop `menu` window, is a
  rule broken, the worker alone building their trees; roles gain `link`;
  tab titles 1 to 32 bytes of display text. `menus.h`: `CheckPopUpItems`
  (1 to 32, titles 1 to 64 bytes, shortcut texts at most 16, by
  `IsDisplayText`), used for `open-pop-up` and a `menu` window's items;
  the menu look's sizes (item 24 high, separator 9, padding 4, least width
  160, most width 480) and `kMaxPopUpWidth`/`kMaxPopUpHeight` derived from
  them (480 by 32 items), which `pop_up_menu`'s `Build` and the core's
  `PlacePopUp` both use.
  `limits.h`: Limits' rows (64 watches, 16 tabs, undo names 59 bytes, kept
  `text-step` 4,096). `kept_messages.h`: kinds `kAbout` (one) and
  `kUndoAsked` (counted with `kPicked`, 32 together).
- **Entry points:** as now.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** spec Theme additions, R28's and R38's colors, R72's link look,
  R74's figure.
- **Interface:** `theme`'s required roles gain the additions; `solibre.kdl`
  gains the tokens and roles. `path_flatten.h` (new, pure):
  `FlattenPath(PathSteps, segments) -> std::vector<PointF>` over move,
  line, cubic and elliptic arc steps, and `Capsule(from, to, width,
  segments)`.
- **Entry points:** as now, and `path_flatten.h`.

### Display core: `<C>/core/`

- **Job:** R10's frame, R11 to R13, R14's core side, R32's routing, R71,
  R74's drawing, R31's parsing.
- **Depends on:** as now.
- **Interface:**
  - `windows`: `Window` gains `owner` (optional `WindowKey`, the sender's
    app and id), `buttons` (`TitleBarButtons`, a named bit set with
    `HasClose()`, converted once from the protocol's `buttons`), `hidden`;
    `WindowKind` gains `kPanel`, `kPopUp`. `HasFrame(window)` is the one
    predicate for "draws a frame", and `IsDesktopLayer` the one for
    `FirstDesktop`'s layer start; `router`, `session`, `window_record`,
    `app_sessions`, `focus_rules` and `display_model` move their
    `kind == kNormal` checks onto them. `WindowStack`: `Place` takes the
    kind and owner, an owner that isn't an existing, shown normal window of
    the same app being a protocol error; `PlacePopUp(key, place)` (as a
    `menu`: focus, return window) places a pop-up only when the window it
    names as owner has keyboard focus (R26), else closes it at once
    (`close`, which the worker answers as none); a second pop-up of an
    app, or one larger than `menus.h`'s `kMaxPopUpWidth` by
    `kMaxPopUpHeight`, is a protocol error. A pop-up from the desktop is
    refused before it reaches `WindowStack`, by `WorkerState`'s `desktop_`
    flag next to `CheckKind`, never guessed from the app's window kinds.
    `display_model` closes an app's pop-up itself (`Remove`, focus back to
    its return window, `close` to the worker as a notice) on a press
    outside it, on focus moving, and when its owner or app goes; the
    router's `Dismissed` goes to the pop-up's app, not always the desktop.
    `SetFocusedApp(optional app)` stores the focused app, and
    `Restack()` (private), the one layer rule, derives every panel
    window's `hidden` from it, so `Place`, `Raise` and `Remove` apply it
    too; hiding the focus or return window moves it to the focused app's
    topmost shown window, or none. `Raise` raises the window's group, a
    panel window to its layer's top. `BottomToTop` keeps every window,
    hidden ones included; `Visible()` is the drawn and pressable order,
    which `At` uses. `Remove` clears `owner` on each window the removed
    one owned, which stays in place as a root until its app closes it;
    `Restack` emits any window its walk from the roots doesn't reach as a
    root, so it never loses one. `Place`, `PlacePopUp`, `Raise`,
    `Remove` and `SetFocusedApp` invalidate every `Window *`, as
    `windows.h` says: callers hold keys and re-`Find`.
  - `focus_rules`: a `panel` is a window of its app; a `pop-up` behaves as
    a `menu` for the return window.
  - `decorations`: the close button only with `HasClose()` (R10).
  - `shortcuts`/`display_model`: Super+W does nothing to a focused window
    without `close`.
  - `window_record`: R71: dialogs as windows; hidden panel windows and pop-up
    menus left out; `focused` 0 while a pop-up is shown.
  - `cursors`: `CursorFigure(shape) -> {outline, marks}` and `CursorBox`,
    the pointing hand from spec Cursors through `path_flatten`.
  - `manifest`, `found_apps`: R31's keys and rules, `invalid <property>`.
  - `app_sessions`, `router`: the `about` values into `start`; `open-about`
    from the desktop to the app's session, kept as `settings` (R32); a
    stopped app's `open-about` dropped (the desktop disables it).
- **Entry points:** as now.

### Scene worker core: `<W>/core/`

- **Job:** R3, R4's worker side, R10, R11, R12's messages, R14's checks,
  R22's Escape, R24 to R27's menus, R51 and R52's worker side, R70's
  hidden nodes, R72, R74's request.
- **Depends on:** as now.
- **Interface:**
  - `interaction`: `key` and `region` `clicked` carry `Modifiers` as bits;
    a joined field's or area's `kUndo`/`kRedo` sends `undo-asked` instead
    of undoing; the pointer cursor over an enabled `link`; hidden nodes
    take nothing.
  - `undo_history`: each `UndoStep` gains a `serial` (per field, from 1);
    `Record` reports `added` or `merged`; `UndoIf(serial)` and
    `RedoIf(serial)` act only on a top step of that serial; `Clear`
    reports `cleared`; a step its bound evicts reports `stale` with its
    serial.
  - `field_editor`, `area_editor`: `joins-undo`; a joined field clears its
    history when it loses focus; `undo-text` and `text-break` applied in
    order with the field's other calls; each report a `TextStepEvent`; a
    joined field's own `Step` (Undo and Redo) is never run, its keys going
    as `undo-asked`.
  - `window_scene`/`worker`: `Worker::ToApp`, which `SendAreaEdit`,
    `RelayToApp` and every other sender use, is the one door to an app:
    a `std::visit` that every `app::FromWorker` alternative must answer
    says whether its kind ends runs (R51's list of those that don't, a
    `key` judged by `ModifierBit` and by whether a field took it), and
    before one that does it calls `EndTypingRuns`, which ends the runs of
    that app's joined fields and areas. A field's `text-step` reports go
    out with its `edited` (`SendFieldChanges`, `SendAreaChanges`), before
    the turn's other input; `SendSceneEvents` drains `TakeTextSteps` each
    turn into the outbox. `text-break` ends a run only while its step is
    the serial named.
  - `pop_up_menu` (new, pure): `PopUpMenu::Build(items, kind) ->` the
    nodes of desktop's Menus look in a window's tree; `Press(node) ->
    optional item`, `Key(keysym)`; the hover is the scene's own.
  - `window_scene`, `worker`, `app_role`: `open-pop-up` checked
    (`CheckPopUpItems`, owner, anchor, R26's focus rule answering 0 at
    once), placed below its anchor or at its point, moved left and up to
    stay on screen, sent as a `pop-up` window; one open per app, a second
    closing the first with 0; closing on Escape, a core `close`, focus
    loss and its owner going; a desktop `menu` window built from its
    `create-window` items, reporting picks and Escape only, each as
    `pop-up-answer` with the window's id (0 for Escape). `owner`,
    `buttons` and `panel` checked and passed in `window`.
  - `layout`, `focus`, `scene_draw`: `hidden`.
  - `app_outbox`: keeps `text-step` in order (a `merged` replacing the
    field's kept `merged`), at most 4,096: past it the field's history is
    cleared and one `cleared` kept in place of its kept steps; keeps
    `undo-asked`, `about` and each pop-up's `pop-up-answer` as
    `KeptMessages` keeps `picked`.
- **Entry points:** as now: each header in `<W>/core/`.

### Toolkit: `<K>/`

- **Job:** every toolkit row of the spec's Toolkit API; R3 to R12 and R14's
  app side, R17 to R30, R33, R36 to R53, R58, R59, R70, R72, R73, R75.
- **Depends on:** as now; nothing of an app's or of Files'.
- **Interface, public (new headers):**
  - `run.h`: `using Say = std::function<void(const std::string &)>`;
    `RunApplication(Application &, name, start, Say)` (R75), over
    `Application::Connect`, `Run` and `LastFailure`. `document.h` gains
    `ShowDocumentWindow` (R75).
  - `modifiers.h`: `enum class Modifier {kSuper, kShift, kAlt, kCtrl}`,
    `Modifiers` (`Has`, `With`, `None()`); `types.h`'s `Key` gains
    `modifiers`; `Click {count, modifiers}`; `Button::OnClicked(
    std::function<void(Click)>)` replaces the count form.
  - `window.h`: `WindowOptions {TitleBarButtons buttons (close by
    default), bool resizable = true, Size minimum}`; `Window` stays
    `final`; `Window::UndoStack()`, `SetUndoStack(UndoStack &)`, which
    drops the window's fields' Typing steps and keys from the old stack,
    as a field's removal does, and sends each joined field `text-break`.
    A field or text area is sent as joining (`joins-undo`) only while its
    window has a stack and the app hasn't kept it out (`SetJoinsUndo`).
    There is no `panel_window.h` (built so, not as first designed): a
    panel window is a `Window`, its kind being data in `detail::WindowSpec`
    and the window's node, as every other kind is, and `CreatePanelWindow`
    gives a `Window &`; `Application` owns and destroys it as any window.
  - `application.h`: `CreateWindow(title, size, WindowOptions)`;
    `CreatePanelWindow(owner, title, size, WindowOptions)` with `owner` an
    optional window; `Watch(const OwnedFd &, handler) ->
    std::expected<DescriptorWatch, Error>` (`DescriptorWatch` ends it when
    destroyed; the `OwnedFd` must outlive its watch, as the header says;
    Now: config: `Watch(int, handler)` also, for a descriptor another owns,
    which `Watch(const OwnedFd &, ...)` calls);
    `OnAbout`, `ShowAbout`, `SetAboutOptions(AboutOptions)` (each value
    optional); `UndoStack()`.
  - `desktop.h`: `CreateMenuWindow(const Widget &anchor, PopUpMenu<T> &)`
    (a template over the menu's untyped core) in place of the
    widget-filled form; `ShowAbout(app)` sends `open-about`.
  - `list.h`: `SetSelected(optional row)`, `Selected()`, `OnSelected`,
    `SetKeysEnabled`, `SetTypeAhead(text_of_row)`.
  - `label.h`: `Label::Body(text, color)`, `Label::Styled(text, font,
    color)`.
  - `breadcrumb_bar.h`, `status_bar.h`, `toolbar.h`, `search_field.h`,
    `tab_view.h`, `separator.h`, `pop_up_menu.h` (`PopUpMenu<T>`, a header
    template over an untyped exported core keeping item ids; `Show` on the
    desktop's connection gives `kOutOfRange`, R14),
    `app_icon.h` (`AppIcon`, `IconTile`), `link.h`, as the Toolkit API.
  - `dialog.h`: `ButtonRole {kPlain, kCancel, kDefault, kDestructive}`;
    `DialogButton<T>`; `PromptDialog<T>` (header template, Approach);
    `MessageDialog`; owners optional.
  - `file_chooser.h`: `ChooserAnswers` becomes `OpenAnswered(
    std::optional<std::string> path)` and `SaveAnswered(
    std::optional<SaveTarget>)`, each once, after the window has gone
    (R41).
  - `undo_stack.h`: `UndoStack` as the Toolkit API; `UndoResult
    {kChanged, kNothing}`, the header saying a reversal takes no memory
    but its one registration's held room (R49); `Register(F &&reversal)` a
    template erasing `F` into port memory; `Undo()` and `Redo()` give
    `std::expected<void, Error>`: `kNoMemory` when the room can't be held,
    before any reversal runs, and R44's `kOutOfRange`, each changing
    nothing; `static AddMenuItems(Application &, Menu &)`, whose items
    drop such an error (`Ignore`), the step staying for a later try and
    the items as they were.
  - `undo_stack.h` also gives `RemoveAll()`, destroying every step unrun
    (the clean mark lost), for the one place an app replaces what its steps
    change (Spreadsheet's sheet).
  - `document.h`: `Document(Application &, MemoryPort &)` making its
    stack; `Document::UndoStack()`; `Start() -> std::expected<void,
    Error>`; the Edit menu from `AddMenuItems`. `SetEdited` and
    `UndoChanged` go: the controller follows the stack's `OnChanged` for
    the items and its clean mark for edited (R53). The virtual `CanUndo`,
    `CanRedo`, `Undo` and `Redo` stay as overrides, defaulting to the
    stack, `Undo` and `Redo` giving its `std::expected<void, Error>`,
    which the Edit items drop as `AddMenuItems`' do.
  - R36's helpers, each with what it does: `Ignore`, `All` and
    `FirstError` in `error.h`; `AddTo` in `container.h`; `Metric::Units`
    in `types.h`; `SetCardContent` and `AddButtonRow` in `card_layout.h`.
  - `memory.h`, `owned_fd.h` (Approach).
  - `toolkit.h` includes each.
- **Interface, inside:**
  - `core/` (pure): `undo_steps` (the stack's steps, groups, pauses,
    merges, limit, clean mark, R43 to R48, over a `MemoryPort`; each step
    carries an opaque key its owner gives, and `DropIf(predicate)` drops
    the steps whose key matches, losing the clean mark when one lies
    between the place and the mark; every step `Run` drops for R48 loses
    the mark; a Typing step closes the turn's
    pending step before and after it, so it stands alone, waits above an
    open explicit group until it closes, and isn't paused; while running,
    each reversal gets one reserved block of its own size, a second or
    larger registration giving `kOutOfRange`, R49);
    `typing_steps` (each joined field's Typing steps keyed by `FieldKey
    {window, node}` and serial, its fields kept in a `FallibleVector` over
    the stack's port, reserved before `Register`, a failed reserve an
    unheld step, so no `std::` container is on the registration path; what
    each `text-step` does to the stack, a `merged` for any held step,
    wherever it lies, only marking the stack not clean; a field's removal,
    and a text field's focus loss, drop its steps and its key whatever the
    worker reports; a Typing reversal reaches its `TypingSteps` through
    the stack that owns both, never a pointer that can outlive it);
    `active_stack` (R50's rule from
    window focus); `list_keys` (R7, R8: the row a key selects, paging by
    rows shown, the search and its 1-second timer); `breadcrumb_elision`
    (R19); `status_message` (R20's timing); `pop_up_items` (values by item
    id); `about_lines` (spec About window's lines from values and
    options); `watches` (R17's set and its checks); `rope_memory` (the
    `RopeAllocator` over a port); `looks` gains each new part's look; the
    dialogs' look takes the card layout.
  - `api/`: each new widget built from existing ones (`StatusBar` a `Row`
    and `Label`, `SearchField` a `Row` of a `TextField` and a `×`
    `Button`, `Link` a button node in the `link` role, `TabView` a strip of
    buttons over hidden boxes, `IconTile` a `Button` holding an
    `AppIcon`); `window.cc`'s key path: a list with its keys on, then
    Escape on a panel window (its node's kind), then `OnKey`; `dispatch`:
    `text-step` to the stack of the field's window, by `{window, node}`;
    `undo-asked` and `picked` of the ready-made items to the active stack;
    `pop-up-answer` and `about` to their owners.
  - `sys/`: `Platform::Wait` also waits on the watched descriptors
    (`poll`), giving each ready one; the toolkit's icons folder from
    `solibre/paths.h` for the generic app icon.
- **Entry points:** each public header; its tests also the `core/` headers
  named above.

### Files: `<F>/`

- **Job:** R5, R9, R15, R16, R18, R23, R36, R55.
- **Interface:** `files_window`: a `Toolbar` (Back, Forward, a
  `BreadcrumbBar`, a `SearchField`), the list with keys and type-ahead on,
  a `StatusBar`; keys from `Key::modifiers`. `browse/path_bar` becomes a
  function filling a `BreadcrumbBar` with folders; `browse/core/list_keys`,
  `core/keys`' modifier tracking, `small_window`, `BodyLabel`, `Ignore` and
  `Units` go; `sys/descriptors.h` stays for the folder walk, which holds
  `toolkit::OwnedFd`, its own descriptor class gone. Empty Trash a `PromptDialog<
  EmptyTrash>` (one value, `kEmpty`). Properties a window of
  `WindowOptions{close, not resizable}`. `core/operations` keeps the
  operations, each giving its reversal (its `UndoStep`) as Spreadsheet's
  `document_sheet` does, and a pure `Reverse(step) -> Outcome`;
  `Operations`' `step_`, `Undo`, `UndoTitle` and `CanUndo` go. `AppUndo`
  registers each reversal on a stack of its own, limit 1 (built so, not as
  first designed: the app's own stack is the toolkit's fallback for the
  Edit menu's ready-made items, which Files doesn't use, and one private
  stack keeps Files' one Undo item from ever reading another), named `New
  Folder`, `Rename`, `Move to Trash` or `Duplicate` as files-app R12
  titles them; a reversal registers no redo. Fields kept out. Files keeps
  its one Undo item, not `AddMenuItems`: titled from the stack's
  `UndoTitle`, no Redo, enabled while the stack can undo and Files has a
  window (files-app R12).
- **Entry points:** as now; `browse/` entry headers keep their names for
  `<TE>` and `<SP>`.

  Now: file-libraries R8, R9, R5: Files' `browse/` folder is gone. Its code is
  the file-operations and file-chooser libraries
  (`src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
  Spreadsheet name through entry-point headers only; read each `browse/` below
  as that library.

### Desktop: `<DT>/`

- **Job:** R27 to R30, R34, R36's desktop side, R32's item.
- **Interface:** `bar_view`: each menu a `PopUpMenu<std::uint32_t>`
  anchored to its title; the bottom line a `Separator`. `menu_view` stays
  (built so, not as first designed) as the adapter that cuts an app's item
  titles and shortcut texts to the scene's limits before they reach the
  `PopUpMenu`.
  `dock_view`: `IconTile`s over `AppIcon`. `about_view` and
  `core/about_content` keep About Solibre alone. `core/menu_content`:
  `About <name>` picks `Desktop::ShowAbout(app)` (new, sending
  `open-about`), disabled while the app is gone. `view_support` keeps
  `MakeDesktopWindow`; `icons/` goes.

### Text Editor: `<TE>/`

- **Job:** R5, R9, R36, R42, R56, R60, R61.
- **Interface:** `text_document` (new): `TextDocument : Document`, reading
  and writing by `core/document_text`, its window a text area that joins
  the document's stack. `run_text_editor`: a `DocumentController` with
  `DocumentOptions` from text-editor's texts and `edit_menu`.
  `folder_chooser` is Files' `files::FolderChooser`, which replaces
  `file_dialog` (build batch 8); it stays in Files' `browse/` until the
  shared-file-parts plan moves the folder listing. `run_text_editor` runs
  through `RunApplication`. `titles`,
  `save_name`, `sys/`, `editor_state`, `editor_ports`, `alert_window`,
  `document_model`, `editor_menu`, `editor_main`, `window_parts`,
  `ignore.h` go. The batch's first entry runs text-editor R19 to R28's
  cases against `DocumentState`; each difference gets a Now line, and one
  that changes what Text Editor does is asked of the user (R60).
- **Known difference (decided by the user, spec R56):** edited follows the
  clean mark (R53), not text-editor's comparison with the file's text, so
  retyping the saved text leaves ` — Edited`, as does an untitled window
  typed into and emptied again. Now lines go on text-editor's Definitions
  (Edited) and R20.

### Spreadsheet: `<SP>/`

- **Job:** R36, R41, R42, R54, R58.
- **Interface:** `core/` over `memory.h` (`sheet_memory.h` goes);
  `Sheet::Commit` and `Clear` split into `Prepare(address, input) ->
  std::expected<PreparedChange, NoMemory>`, which stages the new cell,
  its dependency entries and every recalculated value aside (ADR 0020),
  and `Swap(PreparedChange &) noexcept`, which swaps them in and leaves
  what they displaced (cells, parsed formulas, dependency entries,
  values, counts and the cells to redraw) in the same `PreparedChange`,
  so a second `Swap` puts the sheet back, allocating nothing.
  `document_sheet` gives that prepared change without an undo list;
  `sheet_undo` and `saved` go. `sheet_document` prepares each change,
  registers on its document's stack (limit 100, names `Typing` and
  `Clear`) a reversal owning the prepared change in port memory, then
  swaps it in; the reversal swaps and registers itself, the same size, as
  the redo, so Undo and Redo take no memory (R49, R54). A `Prepare` or
  `Register` giving `kNoMemory` is R49's path, nothing changed. A
  `PreparedChange` owns its blocks through the port and names nothing
  inside a live `Sheet`, so destroying it unrun is safe at any time, in
  any order with the sheet; `Swap` takes the sheet as an argument, and
  the reversal reaches the sheet through its document, as a Typing
  reversal reaches its `TypingSteps` through the owning stack. A
  `PreparedChange` swaps only against the sheet as it left it, which the
  stack's order gives, every change of a document's sheet going through
  its stack; `sheet_document` is the one place that replaces a document's
  sheet (open, revert, new), and it empties the stack when it does.
  Edited follows the stack (R53). Its fields kept out; choosers answer
  through R41.

### Demo: `<DM>/`

- **Job:** R57, R62, the demo's reference cases and smoke rows.
- **Interface:** `demo_window`: a `TabView` root, `Basics` the old root
  and `Parts` as spec Demo window; the inspector a `PanelWindow`; the
  options window; `Count` registering `Count`; the `Edit` menu from
  `AddMenuItems`; `core/demo_state` gains the answer and search texts.
  Now: toolkit-showcase Demo (`pages/`, `core/pages`): the window is a split
  view of a stack sidebar and eight pages, one file each, and `core/demo_state`
  holds the count and the fruit.

### System Settings: `<SS>/`

- **Job:** R36 (`ignore.h` goes; its `bool` overload is the toolkit's).

### Service kit and udev: `<SK>/`, `<U>/`

- **Job:** R59: `<U>`'s `sys/unique_fd.h` goes, `<U>` naming
  `kit/unique_fd.h` (its flags gain `-I<SK>`); `<SK>`'s header unchanged.

### Build: the Makefile

- **Job:** the toolkit's new sources in its existing rules and
  `toolkit.map`; `<TE>`'s smaller source list; the generic app icon's
  PAM rule moved to the toolkit's bundle (spec Edition layout);
  `update-references` runs the new cases.

### Smoke test: `scripts/smoke-desktop.sh`

- **Job:** R65, Q5: the four new rows after `app about`, each polled by its
  deadline; the retaken references.

### Gates and tests

- **Job:** Testing, Boundary rules, R63 to R65, Q1, Q2.
- **Interface:** `scripts/check`'s rules below; `scripts/audit`: version 8
  and 7 seeds and harness cases for each new message, the manifest
  harness's keys (Q2), Mull subjects for `undo_steps`, `typing_steps`,
  `list_keys`, `Restack`.

### Optionals audit

The calls on master that change for R37: `PromptDialog::Show` and
`MessageDialog::Show`'s `Window *owner`; `Container::Insert`'s `before`
(an optional reference on `Add`); `Container::Remove`, which gives
`std::expected<std::unique_ptr<W>, Error>` (`kOutOfRange` for a widget
not its child) in place of null; `Widget`'s internal `old_child` pointer
stays `detail`; `DocumentController::Start`; `ChooserAnswers` (R41);
`FoundAppInfo::icon`, `MenuItemInfo::title` and `Application::BundleFolder`
become optionals; `Environment::bundle` the same. Each other public call
is checked by the first batch's entry and listed in its Now line.

## Boundary types

- **App to worker:** `open-pop-up` and a `menu`'s items become
  `scene::MenuItemSpec`s, checked on receipt; `undo-text` and `text-break`
  reach a field's editor in order; `hidden` a node property.
- **Worker to core:** `window`'s `owner`, `buttons` and kinds become the
  core's `Window`; `cursor` `pointer` a `CursorShape`.
- **Worker to toolkit:** `modifiers` bits become `Modifiers` in
  `dispatch`; `text-step` becomes `typing_steps` calls; `pop-up-answer`'s
  id becomes the app's value in `PopUpMenu<T>`; `about` values become
  `AboutValues` in `Environment`.
- **Core:** a manifest's About keys become the `about` struct in
  `manifest`, checked there.

## Flows

- **A dialog above its owner** (R12, R13): `PromptDialog<T>::Show(owner)`
  → `create-window owner` → worker checks → `window owner` → core `Place`
  → `Restack` → a press on the owner → `Raise(group)` → both on top, the
  dialog above.
- **Panel windows** (R11): the focused app changes → `SetFocusedApp` →
  the other apps' panel windows hidden, the focused app's shown in place.
- **Typing then undo** (R51): typing → `FieldEditor` records serial 7
  `added` → `text-step` → the stack of the field's window → `typing_steps`
  registers a Typing step, a step of its own → Super+Z
  → the core picks the enabled Undo item (or, with none, `undo-asked`) →
  the active stack's `Undo` → the step's reversal sends `undo-text 7` and
  registers its redo → the worker undoes 7 → `text-step undone`; a
  `stale` instead drops the step, losing the clean mark if it lay between
  the place and the mark.
- **Typing around a click** (R51): typing "a" → a click on `Count` →
  `ToApp(clicked)` ends the field's run, then sends it → typing "b" is
  `added` as a new serial → the app registers `Count`, then the Typing
  step for "b" above it. A busy app's click is dropped, as now, so only
  the run break remains: "a" and "b" are two Typing steps, in order,
  their kept `text-step` reports never reordered by coalescing.
- **Registering an app step** (R43, R49): `Count` → `Register(reversal)`
  (port memory held, room reserved) → the change → the turn ends →
  `UndoSteps` joins the group as `Count`, never failing → `OnChanged` →
  the items retitled.
- **Pop-up menu** (R24, R25): `PopUpMenu<T>::Show(widget)` →
  `open-pop-up` → `pop_up_menu` builds it → a `pop-up` window over all →
  a click → closed at once → `pop-up-answer` (kept while the app hangs) →
  `OnAnswer(value)`.
- **About** (R32): the desktop's item → `open-about` → core → `about` →
  the toolkit's About window, or the app's `OnAbout`.
- **Watching** (R17): `Watch(fd)` → `watches` → `Platform::Wait` polls it
  → ready → the handler once that turn.

## State and concurrency

- **Core:** single-threaded; `WindowStack` owns the order, owners and
  hidden flags.
- **Worker:** single-threaded; each field editor owns its history and
  serials; `window_scene` each pop-up menu; `AppOutbox` the kept reports.
- **Toolkit:** a window uses a stack only while the loop knows it: a
  document's stack goes before its window, which then has none (a
  `WindowNode` asks the core's `ActiveStack`, and its content leaves
  before the window is unregistered). The thread of `Run` owns every `UndoStack` (a document's,
  a window's or the app's), the Typing steps, the watches and the dialogs.
  Each `UndoStack` owns its `TypingSteps`, and destroys its steps (never
  running them) before it, so no Typing step's reversal outlives the
  `TypingSteps` it names.
  The worker's history is the truth for text; the stack holds only serials
  and keeps in step by the ordered `text-step` stream.
- **Apps:** single-threaded, as now.

## Errors

- **Worker:** R14's broken rules are protocol errors found on receipt; a
  full outbox clears a joined field's history, never aborts.
- **Core:** `invalid <property>` for R31's keys.
- **Toolkit:** `Error` values: `kOutOfRange` for every range of the spec,
  `kLimit` for a 65th watch, `kNotConnected`, `kNoMemory` from `Register`,
  from `UndoStack::Undo` and `Redo` (and `Document`'s) before any
  reversal runs, and from the containers; a dialog or chooser that can't show answers nothing.
- **Apps:** `kNoMemory` from `Register` (or Spreadsheet's `Prepare`) is
  the change not made (spreadsheet R49); a reversal never fails for want
  of memory (R49).

## Dependencies

None new. Guides: the brief's; KDL, SVG and PAM have none.

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `display-core`: `WindowStack` (R11 to R13: raises, presses, closes,
    owners of owners, panel windows across focused-app changes, pop-ups
    over all), `focus_rules`, `window_record` (R71), `decorations` and
    Super+W (R10), `cursors` (the hand's bounds, its damage), `manifest`
    (R31), `app_sessions` (`about` kept, R32).
  - `drawing`: `path_flatten` and `Capsule`.
  - `worker-core`: modifiers on keys and clicks (R3, R4), `pop_up_menu`
    and every closing (R24 to R27), `undo_history` serials and every
    report, joined fields (R51), `app_outbox`'s kept reports and its bound,
    `hidden` (R70), the link's cursor (R74).
  - `worker-render`: the new reference cases, each icon in them a fixed
    test raster kept with the tests (desktop R71); the moved `app` icon
    keeps its header-and-size build check.
  - `toolkit-core`: `undo_steps` (R43 to R50, every allocation failing in
    turn, Q4, a reversal registering twice, two reversals of truly
    different sizes ordered so a reversed pool would fail, a save under a
    step whose reversal reports nothing then `!IsClean()`, a part-run step
    likewise, a Typing step during an open group and while paused),
    `typing_steps` against a fake
    worker history (R51, R52: a Typing step and an app step in one turn in
    both orders, two windows' fields of one node id on one stack, removal
    and focus loss, `SetUndoStack` moving a window, the clean mark lost on
    `cleared`, an evicted serial and an unheld `added`, a `merged` for a
    step under an app step, every allocation of the registration path
    failing in turn with no abort, and the stack and its `TypingSteps`
    destroyed with Typing steps held, then an Undo, in both declaration
    orders under the sanitizers),
    `list_keys` (R7, R8, against a fake clock), `breadcrumb_elision`,
    `status_message`, `about_lines`, `watches`, `active_stack`.
  - `spreadsheet-core`: `Prepare` and `Swap` (a swap twice is the sheet
    as it was; `Swap` allocates nothing, under a port failing every
    allocation; every `Prepare` allocation failing in turn changes
    nothing). Spreadsheet's app tests (`test_sheet_steps`), over the public
    `UndoStack` and the whole worker: an Undo under a memory failing from
    each allocation in turn is done whole or refused before anything runs,
    no step lost and `CanUndo` kept on a refusal; a document destroyed with
    steps held, and its sheet replaced with steps held (the stack emptied),
    under the sanitizers.
  - `toolkit-api`: each widget and dialog against the fake worker; every
    R14 refusal before sending; each answer of nothing chosen; `Watch` over
    a pipe.
  - Each app's tests as its component says; `desktop-render`, Files',
    Text Editor's and Spreadsheet's render tests with unchanged references.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), the smoke test
  (R65, Q5).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Documents |
| R3 | Scene worker core (`interaction`), Toolkit (`modifiers.h`, `dispatch`), Schemas |
| R4 | Scene worker core, Toolkit (`Button`, `Click`), Schemas |
| R5 | Files, Text Editor |
| R6 | Toolkit (`list.h`) |
| R7 | Toolkit (`list_keys`, `window.cc`) |
| R8 | Toolkit (`list_keys`) |
| R9 | Files, Text Editor |
| R10 | Toolkit (`WindowOptions`), Display core (`decorations`, `shortcuts`), Schemas |
| R11 | Display core (`windows`), Toolkit (`panel_window.h`), Scene worker core |
| R12 | Display core (`windows`), Toolkit (`dialog`) |
| R13 | Display core (`windows`, `focus_rules`) |
| R14 | Schemas, Scene rules, Scene worker core, Toolkit |
| R15 | Files, Toolkit (`dialog`) |
| R16 | Files |
| R17 | Toolkit (`watches`, `sys/`) |
| R18 | Toolkit (`label.h`), Files |
| R19 | Toolkit (`breadcrumb_bar`, `breadcrumb_elision`) |
| R20 | Toolkit (`status_bar`, `status_message`) |
| R21 | Toolkit (`toolbar`) |
| R22 | Toolkit (`search_field`), Scene worker core |
| R23 | Files, Text Editor, Spreadsheet |
| R24 | Toolkit (`pop_up_menu.h`), Scene worker core (`pop_up_menu`), Scene rules |
| R25 | Scene worker core (`pop_up_menu`, `window_scene`, `app_outbox`), Display core |
| R26 | Scene rules, Scene worker core, Toolkit, Display core (`PlacePopUp`) |
| R27 | Desktop, Toolkit (`desktop.h` `CreateMenuWindow`, `pop_up_items`), Scene worker core (`pop_up_menu`) |
| R28 | Toolkit (`separator`), Desktop, Drawing and themes, Scene worker core (`pop_up_menu`) |
| R29 | Toolkit (`app_icon`), Build |
| R30 | Toolkit (`IconTile`), Desktop |
| R31 | Display core (`manifest`), Schemas |
| R32 | Display core (`app_sessions`, `router`), Scene worker core (`app_outbox`), Toolkit, Desktop |
| R33 | Toolkit (`about_lines`, `api/`) |
| R34 | Desktop |
| R35 | Files, Text Editor, Spreadsheet, System Settings, Demo (manifests) |
| R36 | Toolkit (`error.h`, `container.h`, `types.h`, `card_layout.h`), every app |
| R37 | Toolkit (Optionals audit), Documents (0023) |
| R38 | Toolkit (`dialog`), Drawing and themes |
| R39 | Toolkit (`PromptDialog<T>`) |
| R40 | Toolkit (`MessageDialog`) |
| R41 | Toolkit (`file_chooser.h`, `document`), Spreadsheet, Text Editor |
| R42 | Spreadsheet, Text Editor, Files |
| R43 | Toolkit (`undo_steps`, `undo_stack.h`) |
| R44 | Toolkit (`undo_steps`) |
| R45 | Toolkit (`undo_steps`) |
| R46 | Toolkit (`undo_steps`, `typing_steps`), Scene worker core (`text-break`) |
| R47 | Toolkit (`undo_steps`, `typing_steps`), Scene worker core (`undo_history`) |
| R48 | Toolkit (`undo_steps`, `typing_steps`) |
| R49 | Toolkit (`undo_steps`, `memory.h`), Spreadsheet (`Prepare`, `Swap`) |
| R50 | Toolkit (`active_stack`, `AddMenuItems`) |
| R51 | Scene worker core (`undo_history`, `field_editor`, `area_editor`, `interaction`, `window_scene`), Toolkit (`typing_steps`, `dispatch`), Schemas |
| R52 | Scene worker core (`app_outbox`), Scene rules (`kept_messages`) |
| R53 | Toolkit (`document`) |
| R54 | Spreadsheet |
| R55 | Files |
| R56 | Text Editor, Toolkit (`document`) |
| R57 | Demo |
| R58 | Toolkit (`memory.h`, `rope_memory`), Spreadsheet, Documents (0026) |
| R59 | Toolkit (`owned_fd.h`), Service kit and udev, Files, Text Editor |
| R60 | Text Editor |
| R61 | Text Editor |
| R62 | Demo |
| R63 | Gates and tests |
| R64 | Gates and tests, Build |
| R65 | Smoke test |
| R66 | Documents |
| R67 | Documents |
| R68 | Boundary rules |
| R69 | every component |
| R70 | Toolkit (`tab_view`), Scene worker core (`hidden`), Schemas |
| R71 | Display core (`window_record`) |
| R72 | Toolkit (`link`), Scene rules, Drawing and themes |
| R73 | Toolkit (`link`) |
| R74 | Display core (`cursors`), Drawing and themes (`path_flatten`), Scene worker core |
| R75 | Toolkit (`run.h`, `document.h`), Text Editor, Spreadsheet, Demo |
| Q1 | Gates and tests |
| Q2 | Gates and tests |
| Q3 | Gates and tests (reference cases) |
| Q4 | Toolkit (`undo_steps`, `typing_steps`), Spreadsheet, Gates and tests |
| Q5 | Smoke test |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new or widened rule is written,
and seen to fail on a planted breach, before the code it covers.

- **Public headers are self-contained** (`toolkit-public-include`): over
  every new public header; `memory.h` and `owned_fd.h` name standard and
  system headers alone.
- **The toolkit's layers** (`toolkit-escape`): unchanged; `core/` names no
  `sys/`.
- **Apps use only public APIs** (`app-include`): `<SP>/core/` names
  standard headers, its own, and `<solibre/toolkit/memory.h>` alone (new
  breach: an `<SP>/core/` file naming `button.h`); `<TE>` names Files'
  `browse/` entry headers only in `editor_file_chooser` and `main.cc`, as
  `<SP>` does.
- **Below the toolkit** (`toolkit-below`, new): no file of `<D>`, `<SK>`,
  `<U>` or `src/internal/` names `<solibre/toolkit/…>`; breach: `<U>`
  naming `owned_fd.h`.
- **One owned descriptor below the toolkit** (`unique-fd-copies`, new): no
  file but `<SK>/kit/unique_fd.h` and `<K>/include/solibre/toolkit/owned_fd.h`
  defines a class closing a descriptor in its destructor by name
  (`UniqueFd`, `OwnedFd`, `Descriptor`); breach: a `<F>/sys/` copy.
- **No modifier tracking in apps** (`app-modifiers`, new): no app file
  names `Super_L`'s keysym `0xffeb` or `ModifierKeys`.
- **The cross tests are built in one place** (`cross-tests`, new): the
  worker core's tests name no toolkit path, Spreadsheet's core tests name
  only the toolkit's `include/`, and only the toolkit's worker tests and
  the render kinds name both the toolkit's and the display's folders, so
  a test of one side never reaches into the other; breaches in
  `scripts/breaches/cross-tests-*.patch`.
- **Links** (audit, `check-bundles.sh`): every app's `NEEDED` unchanged;
  `display-core` and the helpers gain none (R68).
- **The worker opens no path** (R68): its allow-list unchanged.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-16 | Toolkit, Optionals audit | `MemoryPort::Allocate` gives an optional, never null | project-docs-reviewer 1 (spike-1) |
| 2026-12-16 | Spreadsheet, Toolkit, Flows | `Sheet` splits into `Prepare` and `Swap`; a step's reversal owns its prepared change and swaps it back, taking no memory; `UndoResult` keeps two outcomes, a reversal taking no memory but its held room | spike-2: spec-reviewer 1, bug-reviewer 1, architecture-reviewer 6, resource-leak-reviewer 1 |
| 2026-12-16 | Spreadsheet, Gates and tests | A `PreparedChange` names nothing inside a live `Sheet` and is safe to destroy unrun; the reversal reaches the sheet through its document; `sheet_document` alone replaces a sheet, emptying the stack; Testing destroys a document and replaces its sheet with steps held | approve-2: architecture-reviewer 1 |
| 2026-12-16 | Scene rules | A pop-up or desktop `menu` window takes no node messages from its app | architecture-reviewer 9 (spike-1) |
| 2026-12-16 | Display core | `BottomToTop` keeps every window, hidden panel windows included, and `Visible()` gives the drawn and pressable order; `At` uses it. Not "BottomToTop skips hidden": its callers use `size()`, `at()` and `back()` and the record already reads each window's `hidden` | spike |
| 2026-12-16 | Display core | The interface bullet now says `BottomToTop` keeps hidden windows and `Visible()` is drawn | spec-reviewer 18, architecture-reviewer 5 (spike-1) |
| 2026-12-16 | Display core | `Restack` derives panel windows' `hidden` from a stored focused app, moving focus off a hidden window | architecture-reviewer 4, security-reviewer 4 (spike-1) |
| 2026-12-16 | Display core | `Remove` clears owned windows' owner; `Place` checks the owner; `Restack` never loses an unreached window | bug-reviewer 3, security-reviewer 1 (spike-1) |
| 2026-12-16 | Display core | Pop-ups placed only for the focused app's focused window, one per app, of bounded size | security-reviewer 2 (spike-1) |
| 2026-12-16 | Display core, Boundary rules | `HasFrame` the one frame predicate, with a `window-kind-frame` rule; `TitleBarButtons`; which calls invalidate `Window *` | architecture-reviewer 6, 7, security-reviewer 3 (spike-1) |
| 2026-12-16 | Display core, Scene rules, Scene worker core | The core closes an app's pop-up itself and routes `Dismissed` by app; the desktop refused by its connection; the pop-up's bounds in `menus.h`, `Build` capped at 480 and tested to fit; a pop-up owned by its own window | spike-2: security-reviewer 1, 2, 3, architecture-reviewer 9, 10, spec-reviewer 4, 5; architecture-reviewer-design-3 4 |
| 2026-12-16 | Scene rules | A pop-up or desktop `menu` window takes no node messages from its app | architecture-reviewer 9 (spike-1) |
| 2026-12-16 | Scene worker core | The worker closes an app's pop-up on its own only on Escape and a pick, answering none only on the core's `close` notice and a second pop-up | approve-2: architecture-reviewer 3 |
| 2026-12-16 | Scene worker core, Display core | The worker gives a pop-up's `window` `x`, `y` from its owner's content, which it can't see on the screen; `display_model` adds the owner's content origin before `PlacePopUp` keeps it on the screen. A `pop-up-answer` is kept for a busy app as `picked` is (build batch 3) | build batch 3: the worker has no screen place for a window |
| 2026-12-16 | Scene worker core | `UndoHistory::Record` returns `{added \| merged, serial}`; a step its bound evicts is `stale` | spike |
| 2026-12-16 | Scene worker core | The worker ends joined fields' runs before other input to the app; an evicted serial reports `stale`; a joined field's own `Step` never runs | architecture-reviewer 3, bug-reviewer 1 (spike-1) |
| 2026-12-16 | Scene worker core | `undo-text` and `text-break` are applied when they arrive, not in order with the commit's other calls: they name serials, and a stale one changes nothing | builder (batch 3) |
| 2026-12-16 | Scene worker core, Schemas, Flows | One door, `Worker::ToApp`, ends runs by a `std::visit` over every message kind; modifier keys alone don't end a run; `text-break` names a serial; reports go out with the field's `edited` and are drained each turn; kept `text-step` a barrier in the outbox; a busy app's click dropped as now | spike-2: architecture-reviewer 1, 2, 7, 8, spec-reviewer 3, bug-reviewer 2, 3, resource-leak-reviewer 2; architecture-reviewer-design-3 2 |
| 2026-12-16 | Toolkit | `undo_steps` holds its nodes as intrusive lists in port memory; `Register` reserves the step node as well as the reversal; Undo and Redo reserve, before running, a block as big as each reversal they run, so what the reversals register can't fail (Q4). `typing_steps` takes `BreakAll` from every app registration (spec R51), and a catch-up of a busy app's reports in one turn is one step | spike |
| 2026-12-16 | Toolkit | Typing steps stand alone, keyed by `{window, node}` and dropped by an owner's predicate; `text-step` routed to the field's window's stack; each stack owns its `TypingSteps`; a reversal reaches it through the owning stack | spike-1: architecture-reviewer, resource-leak-reviewer 1, project-docs-reviewer 3 |
| 2026-12-16 | Toolkit | Every R48 drop loses the clean mark; Typing steps wait above an open group and aren't paused; `merged` for any held step; `SetUndoStack` moves a window's Typing steps off the old stack; `typing_steps`' fields over the port and its reversal reaching it through the owning stack | spike-2: bug-reviewer 1, resource-leak-reviewer 3, 4; spec-reviewer-spec-5 3; architecture-reviewer-design-3 1, 3 |
| 2026-12-16 | Documents | ADR 0025 names its few kinds as examples, pointing to R51, with `undo-asked`'s reason; ADR 0025 amended | approve-2: architecture-reviewer 4, project-docs-reviewer 3 |
| 2026-12-16 | Toolkit, Errors | `UndoStack::Undo`/`Redo` and `Document`'s give `std::expected<void, Error>` (`kNoMemory`, `kOutOfRange`); the Edit items drop the error, the step staying | approve-2: architecture-reviewer 2 |
| 2026-12-16 | Toolkit | A field or text area is sent as joining only while its window has a stack and the app hasn't kept it out; a field leaving its window drops its Typing steps through the window's events | builder (batch 4): R51's "of a window with a stack" |
| 2026-12-17 | Toolkit, Documents | ADR 0020 marked amended by 0025 and 0026, each undo step keeping what its change displaced; `Document` takes the `Application` and makes its stack, the controller sets the stack on the window and the clean mark on a save; `UndoStack::RemoveAll`; a window never reaches a stack that went before it | builder (batch 4, entry 4.8): R53, R54 |
| 2026-12-17 | Spreadsheet | `document_sheet`, `sheet_undo` and `saved` go (`document_sheet` had nothing left but the sheet); `sheet_session` owns the `Sheet` and keeps each change through a `StepSink` that `sheet_document` is; Undo and Redo do nothing while an edit is open or pending, but the Edit items are no longer disabled by it | builder (batch 4, entry 4.8): R23, R54 |
| 2026-12-16 | Text Editor | Edited follows the clean mark, decided | project-docs-reviewer 6 (spike-1, carried from design-2); built with batch 8, Text Editor |
| 2026-12-18 | Toolkit, Text Editor, Spreadsheet, Demo | `run.h` (`RunApplication`) and `ShowDocumentWindow`; `editor_file_chooser` is `files::FolderChooser`, staying in Files' `browse/` | builder (batch 9): R75; batch 8's duplicated run and window code |
| 2026-12-18 | Toolkit, Files, Desktop, Boundary rules | Recorded what was built: no `panel_window.h`; Files' `sys/descriptors.h` stays for the folder walk; `AppUndo` keeps a private stack of limit 1; the desktop's `menu_view` stays as the limits' adapter; the `cross-tests` rule is a boundary | architecture-reviewer (rebuild-1) |
| 2026-12-18 | Toolkit, Files, System Settings, Desktop | `RunApplication` also runs Files, System Settings and the desktop (its `made` noun), so no app keeps the connect, start and failure lines | architecture-reviewer (rebuild-1) |
| 2026-12-20 | Toolkit | `Application::Watch(int, handler)` borrows a descriptor; the `OwnedFd` form calls it | config R9, ADR 0028 |
| 2026-12-22 | Files, Text Editor, Boundary rules | A `Now: file-libraries R8, R9, R5` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
