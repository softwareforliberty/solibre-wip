# Explanation

Why the toolkit works as it does.

## The service draws everything

An app never draws. It tells its scene worker, a process of its own, what the
window holds, as a tree of boxes, text, buttons, fields, lists and scrolling
areas with properties, and the worker lays it out (as CSS flexbox does for the
listed properties), draws it with the theme's roles and gives the finished
frames to the display core. Because the worker does the drawing, a window
keeps hover, pressed states, text editing in a field, scrolling and animation
working while the app is busy.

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
content stays live: hover, field editing and scrolling still work, because
the worker does them. When the app answers, the mark goes. An idle app is
never pinged, so an app that hangs while idle is noticed at its next event.

## Why retained objects with stable identity

A widget is an object the app keeps, with a stable identity, and a setter
changes it in place. That fits an event-driven app with long-lived windows,
lets a callback capture the widget it changes, and maps one-to-one onto the
worker's scene nodes. A declarative layer, where the app describes the whole
tree again and the toolkit works out the changes, is to come in a later task,
on top of the same objects.

## A `Switch` flips in the worker

Like a text area's edits, a switch's flips happen in the scene worker, so a
click answers at once whatever the app is doing. The worker numbers each
flip and tells the app; the toolkit hands the app only the last flip of a
switch that is waiting when it reads, so an app that was stopped switches once,
to the state the user left it in. `SetOn` carries the number of the latest
flip the app has heard of, so the worker never undoes a flip the app has not
handled yet.

## A grid shows texts, and the app owns the sheet

A `Grid` holds only the shown text of each cell the app has set: what a sheet
means by those texts stays in the app. Like a text area's edits, a grid's
selection, edit start and typing happen in the scene worker, which numbers
each event and keeps them until the app reads them, so no key typed while the
app was busy is lost. The app's own `Select` and `OpenEdit` carry the number
of the latest event it has heard of, so the worker ignores a call that the
user's later keys have overtaken.

## A text area's text lives in the worker

A text area is the one widget whose text the app does not hold. The worker
edits it, lays out only the paragraphs it shows, and tells the app of each edit
as a change: which bytes were replaced and by what. The toolkit keeps a copy
that follows those changes, sharing its bytes with every `AreaText` handle, so
a text of any size is neither copied nor re-sent. The app's own `SetText` is
asked of the worker and answered, one at a time, because an edit may come
first: then the worker refuses it as stale and the app's copy is never ahead of
the worker's. A new session sends the toolkit's copy again.

## Focus and scrolling are asked for, then applied by the worker

`Focus`, `ClearFocus` and `ScrollTo` send a request with the next commit, not
a change of state: only the scene worker knows the resolved frame, whether the
window has keyboard focus and where the rows are. So the worker applies a
request at the window's next frame, and tells the app with `field-focus`, which
`OnFocusChanged` and `HasFocus` follow. A request made while the window has no
keyboard focus waits for it and takes the place of the first field.

## Why the toolkit holds dialogs and documents

Any app that opens, edits and saves files needs the same things: the `File`
menu, a window per document with its edited mark, and a question before work is
lost. They are in the toolkit, as AppKit and Qt hold theirs, so an app writes
only what is its own: how its content reads, shows and writes, and what its
Save and Open windows look like. The document state that decides what each
action does has no windows or files in it; the toolkit's controller carries
out its steps, so a rule that changes changes in one place (ADR 0021, 0022).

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
and a content pane with a divider the worker drags; a `PageStack` holds pages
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

Checkboxes and radio groups, like switches, flip in the worker at once and
tell the app. Tooltips are drawn by the worker inside the window after the
tree, so they appear while the app is busy.

## Not done yet

The text clipboard, a toolkit manifest format, wrapping containers and grids,
and the declarative layer.
