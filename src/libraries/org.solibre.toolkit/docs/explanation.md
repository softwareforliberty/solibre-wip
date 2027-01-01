# Explanation

Why the toolkit works as it does.

## The service draws everything

An app never draws. It tells its scene worker, a process of its own, what the
window holds, as a tree of boxes, text, buttons, fields, lists and scrolling
areas with properties, and the worker lays it out (as CSS flexbox does for the
listed properties), draws it with the theme's roles and gives the finished
frames to the display core. Because the worker does the drawing, a window
keeps hover, pressed states, scrolling and animation working while the app is
busy.

## Commits

Setters do not send anything at once. Each records a change, and the toolkit
sends all the changes of one turn of the event loop together, as one
transaction ending in a `commit`, when the callback returns. The window never
shows a half-made state, and a callback that sets twenty properties costs one
frame.

## Sessions

An application joins a session with its worker over a local socket. The
worker sends `session`, the app sends `join`, and the windows it creates
belong to that session. If the worker is replaced (it was killed, or the
display restarted) the window is made again; the app's `Connect` fails or the
loop ends with status 1 when the connection cannot be made.

## Not responding

After each event the worker handles that sends the app a message, the worker
sends a `ping`; the toolkit answers it between the callbacks of the messages
before it. A ping unanswered for 5 seconds makes the worker tell the display
core, which marks the window "not responding" in its title bar. The window's
content stays live: hover and scrolling still work, because the worker does
them. What the app holds, such as typed text, a switch, a checkbox, a radio
group, a slider or a split view's divider, stays as it is until the app
answers. When it does, the mark goes. An idle app is never pinged, so an app
that hangs while idle is noticed at its next event.

## Why retained objects with stable identity

A widget is an object the app keeps, with a stable identity, and a setter
changes it in place. That fits an event-driven app with long-lived windows,
lets a callback capture the widget it changes, and maps one-to-one onto the
worker's scene nodes. A declarative layer, where the app describes the whole
tree again and the toolkit works out the changes, is to come in a later task,
on top of the same objects.

## The app holds a control's state

Like typed text and a slider's value, the state of a switch, a checkbox or a
radio group, and the width a split view's divider sets, are the app's: the
worker forwards clicks, keys and drags, and draws what the app last sent
(ADR 0048). So only one process holds the state, a set from the app and the
user's input take effect in the order the app handles them, and what is on
screen is never a state the app may still refuse. The cost is that a hung
app's controls stay as they are until it answers. Its input waits, and the
toolkit then applies it in order but runs a switch's, a checkbox's or a radio
group's handler once, so an app that was stopped switches once, to the state
the user's clicks end in.

## A grid shows texts, and the app owns the sheet

A `Grid` holds only the shown text of each cell the app has set: what a sheet
means by those texts stays in the app. A grid's selection and its cell editor
are the toolkit's: the worker forwards keys as `key` and presses as
`grid-pointer`, the toolkit decides what they mean, and the worker draws and
scrolls the cells. The worker keeps the app's input in order, up to 1,024
messages, while the app is busy, so no key typed meanwhile is lost.

A grid owns its cell editor. It is a field the grid makes with itself and
holds as its one child, so an app never makes, sees or places one. It has no
frame, no radius and no ring, the cell's fill and font, and its text at the
same place as the cell's own text (a number's or `kEnd` cell's text at its end,
while it fits the cell), so opening an edit changes nothing the user sees but
the caret. As the text gets longer the editor grows right to the text's width,
up to the limit edge, covering the cells it lies over, and then scrolls its
text; the selected cell's outline, drawn as ever, goes around the whole editor.
ADR 0045 records this. An app may link a second field, such as a
spreadsheet's formula bar, with `SetLinkedField`: the grid keeps it and the
cell editor showing the same text, so the app handles one edit and neither
field is the grid's owner. The name says what the field is to the grid, a
field linked to the cell editor, not what an app calls it. ADR 0043 records
the choice; Qt's item views likewise make the editor of a cell themselves.

## A text area's text is edited in the app and drawn by the worker

The toolkit edits every field and area: it applies each key and press to its
own copy of the text, places the caret by the layout the worker draws, makes
the undo steps (typing runs of one second or less are one step, as the keys'
event times say), and sends the worker the change. The worker holds the text
only to lay out the paragraphs it shows and draw them, and to scroll and blink
the caret when the app is hung. The toolkit's copy shares its bytes with every
`AreaText` handle, so a text of any size is neither copied nor re-sent. The
app's own `SetText` is asked of the worker and answered, one at a time, by its
serial. The worker refuses a text only when it has no memory for it, and the
toolkit then puts the text back and drops the steps made since. A new session
sends the toolkit's copy again. Presses are counted by the toolkit's
`PressCounter`, not the worker.

## Focus and scrolling are asked for, then applied by the worker

`Focus`, `ClearFocus` and `ScrollTo` send a request with the next commit, not
a change of state: only the scene worker knows the resolved frame, whether the
window has keyboard focus and where the rows are. So the worker applies a
request at the window's next frame, and tells the app with `field-focus`, which
`OnFocusChanged` and `HasFocus` follow. A request made while the window has no
keyboard focus waits for it and takes the place of the first field.

## Why the toolkit holds dialogs

Any app asks the user a question before work is lost, and shows a message the
same way. Dialogs are in the toolkit, as AppKit and Qt hold theirs, so an app
writes only what is its own (ADR 0021). The document layer, the `File` menu, a
window per document and the Save flow are not: they are the app framework's,
which sits above the toolkit and the undo library (see its
[explanation](../../org.solibre.app-framework/docs/explanation.md), ADR 0034).

## Stock icons come from a theme, not from the app

The icons of the entry kinds (a folder, a text file, the Trash) are the same
in every app's Save and Open windows, so they are not in any app's bundle.
They are in an icon theme, a bundle of the kind `icons` (ADR 0031), and an app
names one by a `StockIcon` value, so a misspelled icon is a compile error and
no app names a folder or a file. The toolkit reads the rasters in its own
process, with no service, as it reads an app's icon files: no link followed,
no wait, regular files of at most 40 KiB. For now it reads only the edition's
default theme, `org.solibre.icons`; when it later reads a chosen theme, an
icon that theme lacks comes from the default theme, which is the lookup it
already has.

## The sidebar is made of parts

The stack sidebar is not one big widget. A `SplitView` holds a sidebar pane
and a content pane with a divider the user drags; a `PageStack` holds pages
of which one is shown; a `SidebarList` shows rows and one selection; and the
`StackSidebar` joins a list, a search field, a footer and a strip of icons to
a page stack and a split view. Each part is usable alone: Files' sidebar is a
`SidebarList` and nothing else, with no split view, no search and no compact
mode. The worker learns of none of this. They are boxes, buttons and texts
with a few generic properties (a tooltip, a `focus-stop` that makes a column
one Tab stop, the choice and divider kinds), so a new widget does not need a
new kind of scene node (ADR 0032).

What decides which rows show, which row is selected, and what mode the sidebar
is in lives in pure state, with no widgets in it: `sidebar_rows` and
`sidebar_modes`. The views are rebuilt from that state, which is why a search
that matches a child, a parent or a header can be tested without a worker.

The worker draws checkboxes, radio groups and the divider, whose state the
app holds, as it draws switches. Tooltips are drawn by the worker inside the
window after the tree, so they appear while the app is busy.

## Menus

A menu holds any number of entries, as macOS's do, so the toolkit sends each
list in batches and holds no count of its own: only memory bounds it (R42). A
submenu item, one level deep, carries its items as a list of their own; the
desktop draws and opens it without the app, and a pick of one of its items
reaches the app like any other. A menu taller than its room scrolls in the
worker (R43). The File menu's Open Recent is a submenu the app framework
rebuilds as the recent documents change.

## Not done yet

The text clipboard, a toolkit manifest format, wrapping containers and grids,
and the declarative layer.
