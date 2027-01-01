# Reference

## Theme file

KDL v2; names match `[a-z][a-z0-9]*([.-][a-z0-9]+)*`; lengths are in logical
units.

| Node | Rules |
| --- | --- |
| `variant "<name>" { color "<token>" "<colour>" ... }` | exactly one each for `light` and `dark`, defining the same colour tokens; `#rrggbb` or `#rrggbbaa` |
| `radius "<token>" <n>`, `spacing "<token>" <n>` | `n` 0 to 1000 |
| `font "<token>" bundle="<id>" file="<name>" size=<n> weight=<w>` | `n` 1 to 512; `w` 1 to 1000 |
| `fallback bundle="<id>" file="<name>"` | at most 7 |
| `duration "<token>" <ms>` | `ms` 0 to 10000 |
| `role "<role>" "<token>"` | every role the scene uses appears |

An error prints `display-core: <file>: <where>: <problem>`; the problems are
`malformed node`, `invalid name`, `invalid colour`, `out of range`,
`duplicate`, `missing variant`, `missing in <variant>`, `unknown token <token>`
and `missing role`. Only the first is reported.

## Roles

| Group | Roles |
| --- | --- |
| Desktop and card | `desktop.background`, the screen with no window; the core draws no card (since system-settings), so `card.fill`, `card.border` and `card.radius` color nothing the display draws, and the toolkit's card layout (`SetCardContent`) reads `card.padding` and `card.gap` for apps, whose own code names neither |
| Text and fonts | `text.title`, `text.secondary`, `text.body`, `text.title.disabled`, `text.secondary.disabled`, `text.body.disabled` (all three the token `ink-disabled`, the one shared disabled color for text; fills have `disabled`, `accent-disabled` and `line-disabled`), `font.title`, `font.body`, `font.window.title` |
| Fields | `field.fill`, `field.border`, `field.border.focus`, `field.fill.disabled`, `field.caret`, `field.selection`, `field.placeholder`, `field.radius` |
| Switches | `switch.track`, `switch.track.hover`, `switch.track.pressed`, `switch.track.on`, `switch.track.on.hover`, `switch.track.on.pressed`, `switch.track.disabled` (`line-disabled`), `switch.track.on.disabled` (`accent-disabled`), `switch.knob`, `switch.knob.disabled` |
| Sliders | `slider.track` (`line`), `slider.track.disabled` (`line-disabled`), `slider.fill` (`accent`), `slider.fill.hover` (`accent-hover`), `slider.fill.pressed` (`accent-press`), `slider.fill.disabled` (`accent-disabled`), `slider.knob` (`on-accent`), `slider.knob.disabled` (`panel`), `slider.knob.border` (`ink-soft`), `slider.knob.border.hover` (`accent-hover`), `slider.knob.border.pressed` (`accent-press`), `slider.knob.border.disabled` (`ink-disabled`), `slider.tick` (`ink-soft`), `slider.tick.disabled` (`ink-disabled`), `slider.tick.medium` (`win-line`), `slider.tick.medium.disabled` (`line-disabled`), `slider.tick.faint` (`line`), `slider.tick.faint.disabled` (`line-disabled`) |
| Grids | `grid.fill`, `grid.fill.disabled`, `grid.line`, `grid.header.fill`, `grid.header.text`, `grid.header.selected`, `grid.selection`, `grid.selection.inactive` (the selected cell's outline while the grid has no focus) |
| Buttons | `button.fill`, `button.fill.hover`, `button.fill.pressed`, `button.fill.disabled`, `button.text`, `button.text.disabled`, `button.radius`, `choice.border.disabled` (`ink-disabled`), `choice.fill.on.disabled` (now `ink-disabled`, was `disabled`) |
| Windows | `window.background`, `window.title.fill`, `window.title.fill.inactive`, `window.title.fill.unresponsive`, `window.title.text`, `window.close.fill`, `window.close.fill.hover`, `window.border`, `window.unresponsive.overlay` |
| Scrolling and lists | `scroll.indicator`, `scroll.bar.track`, `scroll.bar.thumb`, `scroll.bar.thumb.hover`, `scroll.bar.thumb.pressed`, `scroll.bar.width`, `list.row.fill`, `list.row.placeholder` |
| Separators and links | `separator`, `button.destructive.fill`, `button.destructive.fill.hover`, `button.destructive.fill.pressed`, `button.destructive.text`, `button.destructive.fill.disabled` (`disabled`), `button.destructive.text.disabled` (`ink-soft`), `link.text`, `link.visited`, `link.text.disabled`, `link.visited.disabled` (both `ink-disabled`) |
| Other | `focus.ring`, `cursor.fill`, `cursor.border`, `progress.track`, `progress.bar` |

## Startup file

`/library/settings/machine/org.solibre.display/startup.kdl`, KDL v2, read once.
Nodes: `desktop` (at most once), `app "<app id>"` (at most once for each id) and
`test-client "<title>"`; at most 8 in all. The shipped file holds only `desktop`.

## Settings

`display.kdl`: `display scale=<1 to 4>`. `keyboard.kdl`: `keyboard` with
strings `rules`, `model`, `layout`, `variant`, `options`.

## The `app` interface

Messages, by direction. From the worker: `session`, `region`, `key`, `focus`,
`close`, `rows-wanted`, `resized`, `ping`. From the app:
`join`, `create-window`, `destroy-window`, `node-add`, `node-remove`, `set-box`,
`set-text`, `set-surface`, `set-region`, `set-button`, `set-scroll`, `set-list`,
`set-field`, `set-transition`, `animate`, `stop-animation`, `commit`, `pong`.
Version 3 adds, from the worker, `environment`, `hovered`, `picked`, `settings`,
`quit` and `reopen`; from the app, `set-menu`, `remove-menu`, `set-app` and
`set-title`; and the desktop's own, which only its connection sends or gets:
`found-app`, `app-state`, `focused-app`, `focused-menu`, `focused-menus-end`,
`dismiss`, `activate`, `quit-app`, `open-settings`, `pick` and `raise-window`.
Version 6 adds, from the app, `focus-field`, `clear-focus` and `scroll-to-row`, and from the worker `field-focus`; `set-field` gains `first-focus`. A request naming a node of the wrong kind, or a `clear-focus` for another window, is a protocol error, and the last request of a window's commit wins. The worker applies them at the window's next frame.
Version 8 of `app` and version 7 of `worker` add the window kinds, owners, pop-up
menus, modifiers, About values and undo messages of toolkit-parts. `create-window`
gains `buttons` (1 close, 2 minimize, 4 zoom; default 1), `owner` (a window of the
sender it is kept above, or -1) and the kind `panel`, and for a `menu` its `items`;
`set-box` gains `hidden`; `set-field` and `set-text-area` gain `joins-undo`; `key`
and `region` gain `modifiers` (1 Super, 2 Shift, 4 Alt, 8 Ctrl); `environment` and
the worker's `start` gain `about`, the app's About values. From the app,
`open-pop-up` opens a pop-up menu (`pop-up`, `owner`, `anchor`, `x`, `y`, `items`)
and `open-about` (the desktop's only) asks for an app's About; `undo-text` undoes
or redoes a field's or area's step and `text-break` ends a field's typing run.
From the worker, `pop-up-answer` gives the picked item once (0 for none), `about`
says the app's About was asked for, `text-step` reports each change of a field's
history (`added`, `merged`, `undone`, `redone`, `stale` or `cleared`) and
`undo-asked` an undo or redo the app's stack must order. On the `worker`
interface `window` gains `buttons` and `owner` and the kinds `panel` and
`pop-up`, `cursor-shape` gains `pointer`, `about` goes to the app's worker and
`open-about` comes from the desktop's.
Version 9 of `app` and version 8 of `worker` add the showcase's widgets
(toolkit-showcase). The node kinds `choice` (11, a checkbox's or a radio
option's box) and `divider` (12, a split view's divider), whose state and width
the app holds (version 14). `menu-item` gains `checked` (a 16-unit check
column), `set-box` gains `focus-stop` (a control inside the box that is its one
Tab stop) and `report-size`, `key` from the worker gains `focus`, `open-pop-up`
gains `beside` (a node whose trailing edge the menu sits beside), and
`focus-field` takes any control that takes focus. New from the app:
`set-choice`, `set-divider`, `set-tooltip` (any node, empty removes it) and
`scroll-to`; from the worker `box-sized`. On `worker`,
`cursor-shape` gains `across`, the pointer over a divider. A tooltip is drawn by
the worker inside the window after its tree and focus rings, once the pointer
has rested 500 ms on its node.
Version 10 of `app` and version 9 of `worker` (toolkit-polish, each rising in
place: the earlier version's messages are not kept) add these. `item` gains
`enabled` (the node's own setting, `true` by default), `selection-focus` (the
node shows its inner selection as its focus indicator, which `Grid` sets),
`focus-ring` (`true` by default; `false` draws no ring while the node has
focus) and `overlay` (`none` or `bottom-start`). An overlaid node takes no
room in its parent's flow, sizes to its content up to half its parent's width,
sits with its bottom leading corner on its parent's, and draws and takes
presses after its siblings; the short status bar is one. The worker passes a
node's enabled state down the tree (ADR 0037): a node is enabled in its window
only when it and every ancestor are, and the own setting is the one field the
worker reads for it (the `own-enabled` rule), so the `set-` messages of a
button, field, text area, switch, grid, choice and divider lose their own
`enabled`. `container` gains `border-edges` and `radius-corners`, each a
number 0 to 15 with a bit per side or corner (top, right, bottom, left, or
top-left, top-right, bottom-right, bottom-left, as 1, 2, 4 and 8), 15 by
default. `set-text` gains `label-for`, the control the text names or -1. A
focus ring draws after the window's content and before its overlaid nodes and
tooltip, and is clipped only by an ancestor that clips. New from the worker:
`area-caret`, a text area's line and column from 1, its selected code points
and its line count, sent after each event or commit that changes one; a full
connection keeps the newest of each text area. `menu-item` (on both
interfaces) gains `checkable`, and `checked` is allowed in every menu, on a
checkable item only. A checkable item's node has the role `menu-item-checkbox`
and holds its checked state in the worker's tree; any other item keeps the role
`menu-item`. A menu that holds a checkable item keeps a check gutter on every
item (a 16-unit column for the mark, then the item's 16-unit gap), and a
checked item draws `✓` there in its title's color.

Version 12 of `app` and version 11 of `worker` (file-tracking, rising in place
as before) add the Text protocol, which text editing in the app needs, and the
menu lists in batches (`menu-items`, `focused-menu-items`), which replace the
`items` of `set-menu`, `focused-menu`, `open-pop-up` and a menu window's
`create-window`, and `menu`: a head carries a `count`. From the
worker, `text-theme` (the theme's text in a sealed `memfd`, its variant and the
count of font files) and one `text-font` for each file, which the worker sends
after `environment` when the app joins, and again when its core's theme
changes. The toolkit lays text out with them, at `environment`'s scale, as the
worker draws it (R44).
A menu item may be a submenu item (`submenu`): its items follow the menu's own
as a list of their own, in `menu-items` batches whose `list` is the item's id,
and a `create-window` of a menu window names the submenu's window
(`submenu-window`). The worker draws `›` on a submenu item and opens its menu
window beside it, up to three menu windows at once (R36). A menu or pop-up
menu taller than its room scrolls: the worker draws `▲` and `▼` rows, moves
the items one item's height every 50 ms while the pointer rests on one, and by
the wheel (R43). A list has no count limit but memory (R42).
The worker edits no text and keeps no undo history, so the messages that
reported or ordered its edits are gone, with the fields that numbered them:
`edited`, `submitted`, `area-edited`, `undo-text`, `text-break`, `text-step`
and `undo-asked`, the `undo-change` enum, `seen` of `set-field` and
`set-area-text`, and `joins-undo` of `set-field` and `set-text-area`. A key
reaches the app as `key` or `text-pointer`, and the toolkit says what changed
with `set-field-text`, `change-area-text` and `set-caret`.

Version 12 of `worker` (steadier-speed-checks, rising in place) adds `settle`
from the core and `settled` from the worker, with no fields: a round trip the
smoke flow uses to know an app has handled what was sent before it. On
SIGUSR1 the core reads the input waiting for it, then sends `settle` to each
worker with a window. The worker sends its app a `ping` for it, and sends
`settled` when the app's `pong` answers that ping. A full app connection
keeps up to 16 of these pings, in order. The worker holds at most 16 in all; a
settle past that is covered by the newest, whose pong sends one `settled` for
each settle it covers.
A `settled` with no `settle` outstanding is a protocol error.

Windows stack, bottom to top, as toolkit-parts R13 says: normal windows, each
directly followed by the windows it owns; the focused app's panel windows, which
the other apps' leave hidden but in place; the desktop's `bar` and `dock`; then
menus and pop-up menus. A window has a frame when it is `normal` or `panel`, and
the close button when its `buttons` has the close bit: `Super+W` closes a window
only then. An app has one pop-up at a time, for its window that has the keyboard
focus, and the core closes it, with a `close`, on a press outside, on focus
moving and when its owner or the app goes.
`create-window` gains a `kind` (`normal`, `bar`, `dock` or `menu`), and
`set-surface` an `alpha` mode. `region` gains a `count`: 0 for `pressed` and
`released`, and for `clicked` the number of clicks in a row on the same node,
each press within 500 ms of the last (1 to 255, from the input events' own
times, which the `worker` interface's `pointer` now carries as `time`). A
switch, a checkbox or a radio option is the exception (version 14): its
`clicked` counts 1. The schema is
`src/services/org.solibre.display/protocol/app.kdl`.

Version 4 adds the multi-line text area and opening a document. From the
app: `set-area-text` and `open-document`; from the worker: `area-edited`,
`area-set`, `area-refused` and `open`; `node-add` gains the kind `text-area`
(set with `set-text-area`), `raise-window` may come from any app for its own
normal window, and `environment` gains `opening`. Byte offsets and `memfd`
sizes in these messages are 64-bit, so only memory limits a text.

Version 5 adds the `switch` node and the theme right. A `switch` node (set
with `set-switch`, which carries `on`) is a 40 by 24 unit track with a knob,
drawn on or off as the app last set it (version 14). Only a connection that
holds the theme right may send `set-variant`, and only its worker sends `variant`
to the app; `environment` gains `theme`, true on such a connection.

Version 7 adds the `grid` node, a sheet of cells of text. `set-grid` gives its
size (1 to 1,000,000 rows, 1 to 1,024 columns), whether it takes input and its
linked field, a field of the window that shows the open edit's text too; `set-cells` gives at most 256 cells, with at most 8,192 bytes
of text, that the worker holds whole or answers with `cells-refused` (`cells-set`
otherwise); `select-cell`, `open-edit` and `end-edit` are the app's calls, the
first two carrying the serial `seen` of the latest event the app had heard of;
the app's grid editor decides each selection move and edit, and tells the worker
what to draw with `grid-draw-pending` and `grid-draw-commit`. A window holds
one `grid`, which holds at most one child, a `field` node, its cell editor: the
worker draws it from the open edit's cell, as wide as its text needs and no
wider than the limit edge (never less than the cell), clipped to the cell area,
with no frame and the cell's fill, and its text at the cell's own text place, or
at the end text place in a right-aligned cell while it fits. The selected cell's
outline goes around the grown box. A pending or commit text in a right-aligned
cell follows the same fit rule. No message changes (grid-editor-follow-ups).
Its colors are the `grid.*` roles.

Version 13 of `app` and of `worker` add what pointer areas, sliders, two-way
scroll views and large images need. From the worker, `box-pointer` gives a
`press`, `drag`, `release` or `cancel` on a box that takes the button: the
window and node, the button, the place from the box's top left and the box's
size as shown (1/256 unit, the place held within 1,048,576 units either way),
the modifiers and the time in milliseconds. It carries no serial and no value:
the app decides. `set-box` gains `pointer-buttons` (1 left, 2 right, 4 middle;
0 takes none), `keep-drags` (`newest` or `every`), `focusable` (the box is a
control and a Tab stop) and `takes-ring` (it draws the ring of the control it
is in). `set-scroll` gains `axes` (`vertical` or `both`) and `keep-center`.
`set-surface`'s `pixels` is optional: absent keeps those the node holds, when
they are the size the message names. The sizes, minimums, maximums, `x` and
`y` of a node go to 32,768 units, and `grow` to 65,535. On the `worker`
interface, `pointer` and `scroll` gain `modifiers`, the bits `key` uses.

Version 14 of `app` (controls-state-in-app-part-1) moves the state of switches,
checkboxes and radio groups, and the width a split view's divider sets, into
the app; `worker` stays at version 13. The worker changes none of them: it
draws those of the app's latest committed `set-switch`, `set-choice` and
`set-divider`, which always apply, and keeps only the hover and pressed looks,
the resize cursor, the switch's move to a state the app sent and the focus.
`flipped`, `chosen` and `divided` are gone, their ids unused, as is `seen` of
the three `set-` messages. A left press and release on a switch, a checkbox or
a radio option (its text included), Space on a focused switch or checkbox, and
a click on a label linked to one sends a `region` `clicked` naming it, with the
modifier keys held and a count of 1 however fast the clicks come; it sends no
`pressed` or `released`, and leaves a button's click count as it was. With a
radio option focused, Up, Down, Left and Right go to the app as `key`, reaching
neither the window's keys nor a list's unless the group ignores them, and Space
shows the option pressed and sends nothing. A press, drag, release or `cancel`
on an enabled divider travels as `box-pointer`, which then also names a
`divider` node. `focus-field` gains `within`, with which the focus moves to the
node only if it is then inside that node, and `reveal`, whether the move
scrolls it into view: how the focus of a radio group follows its selection.

## The theme right and the stored variant

An app's manifest may say `rights="theme"`, a claim that the core honours only
for a bundle of the edition (any other value is `invalid rights`); desktop's
manifest rules otherwise hold. The core keeps the variant, `light` or `dark`, in
the config service, as the config named `variant` of the app id
`org.solibre.display`, `/library/settings/editions/<edition>/org.solibre.display/1/variant.kdl`.
At its start it draws its first frame in the stored variant, waiting at most 1
second for the config service; a `set-variant` from the app holding the theme right
switches every worker to the variant at once and stores the new variant, and a hand
edit of the file switches it too. When the config cannot be opened the core
prints `display-core: cannot keep the variant: <the library's message>` and keeps
the variant in memory alone.

The core also keeps `core/apps` beside `core/windows`: one line for each running
app, `<app id> <pid> <state> <focused> <windows>`. A line of `core/windows` is
`<worker pid> <window id> <x> <y> <width> <height> <focused> <state> <input>
<settled> <title>`: `<input>` counts the pointer button presses and releases
and the key presses, repeats and releases the core has sent the window's
worker, and `<settled>` the settles its app has answered, each from 0 since the
window was made.

| Limit | Value |
| --- | --- |
| Windows of one app connection | 256 |
| A window's width and height | 64 to 4096 units |
| Nodes per window | 4096; depth 32 |
| Pending changes before `commit` | 4096 |
| Transitions and animations per window | 256 |
| Text in one window's tree | 256 KiB |
| Text areas | 4 per window |
| A text area's text | none but memory |
| `open`s kept for a busy or hung app | 8 |
| A node's `x`, `y`, width, height, minimum and maximum | 0 to 32,768 units |
| `key`, `text-pointer`, `text-focus`, `grid-pointer`, `box-pointer` and a switch's, checkbox's or radio option's `region` kept for a busy or hung app | 1,024 |
| `box-pointer` drags of boxes that keep `every` drag, kept for a busy or hung app | 1,024, counted apart |

A busy or hung app's input is kept in the order it came, up to that many
messages, and what comes later is dropped. A drag replaces the drag kept last
of its node, when it is the last message kept, so a long drag is one message.
The newest `text-viewport` of each node is kept besides, replacing the one
kept before. A `box-pointer`'s drag on a box that keeps the `newest`, or on a
divider, is such a drag. No click is merged with another; clicks kept for a
window that has closed are dropped, and a dropped one leaves the screen right,
as it shows the app's state. On a box that keeps `every` drag, as a pointer area's does, a drag past
the 1,024 of those replaces the newest kept of its press, or is dropped when
none of its press is kept. The release or `cancel` of a press that was sent or
kept is always kept, even past the 1,024; when a press was dropped, so are its
drags and release.

For a desktop whose connection is full, the desktop's worker also keeps at most
1,024 messages of the focused set (`focused-app`, `focused-menu`,
`focused-menu-items`, `focused-menu-items-end`, `focused-menus-end`). A set that
passes that is dropped whole, with the rest of its messages. When the connection
has taken what is kept, the worker sends the core `menus-dropped`, and the core
asks the focused app for its menus again, so the set comes whole from its
`focused-app`.

## Text areas

A `text-area` node holds multi-line text, shown wrapped to its width in the
theme's `font.mono`. The worker holds the text it draws, in a persistent tree
of chunks so a change copies nothing outside the changed range, and lays out
and draws only the paragraphs it shows, so a hung app's area still scrolls and
blinks. It edits nothing: the toolkit in the app applies each key and press
and sends the change as `change-area-text`. A tab is a gap to a stop every 4
spaces; a control other than tab and line feed is drawn as U+FFFD. The app
sets the text through `set-area-text` (a `memfd` holding UTF-8 with no NUL and
the set's serial). The worker answers `area-set` with that serial, or
`area-refused` with `memory` when it cannot hold the text.

## Text keys

A focused field or text area takes these keys as on a Mac, so Super does what
Control does elsewhere. Alt is either Alt key; AltGr is not Alt. A move extends
the selection when Shift is held, and with a selection and no Shift collapses
it to its start or end. A Control combination goes to the app as a `key`.

| Key | Does |
| --- | --- |
| Left, Right | one grapheme back, forward |
| Alt+Left, Alt+Right | to the start of this or the previous word, the end of this or the next |
| Home, End; Super+Left, Super+Right | to the start, the end of the visual line |
| Super+Up, Super+Down | to the start, the end of the text |
| BackSpace, Delete | delete the selection, else one grapheme back, forward |
| Alt+BackSpace, Alt+Delete | delete the selection, else to the word start back, the word end forward |
| Super+A | select all |
| Super+Z, Super+Shift+Z | undo, redo |

A text area also takes Enter (a line feed), Tab, Up and Down (a visual line,
keeping the caret's horizontal place) and Page Up and Page Down (the area's
height less one line). Typed text one after another within a second is one
undo step.

## Opening documents

An app's manifest may say `opens`, a list of one or more of `text` and `csv`
separated by single spaces, none twice. An app's `open-document` with an
absolute path (1 to 4,095 bytes) goes to the first found app in dock order
that opens the path's format, `csv` when its last segment ends in `.csv` in any
case and `text` otherwise: a running one is sent `open` with the path, one that is not
running is started and sent it once its first `environment` says `opening`.
With no such app the core prints `display-core: no app opens <path>`.
