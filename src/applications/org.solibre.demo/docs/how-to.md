# How-to guides

## Freeze the demo

On the `Behavior` page, click `Freeze for 10 seconds`. The demo's event loop blocks for 10 seconds.
Within 5 or 6 seconds the title becomes `Toolkit Demo (not responding)` and its bar
changes colour. The window still works: the buttons light up, the fields take
typing, the list scrolls (rows not built yet show placeholders), the progress
bar moves. After 10 seconds the demo answers, the mark goes, and what you did
meanwhile (a click on `Count`, typed text) reaches the app.

## Stop the demo from outside

In a shell on the machine, find the demo's pid with the process list and send
it `SIGSTOP`; the window is marked as in the freeze. `SIGCONT` ends it.

## Kill the demo

`SIGKILL` to the demo: its window stays, dimmed, with a different title bar
colour (unresponsive). Its close button takes the window away, with its scene
worker.

## Resize the window

Drag any edge or corner; the pointer shows a two-headed arrow over the resize
areas. The window is resizable down to 360 by 480 units; the sidebar follows
the width, as the reference says.

## Take the references again

`UPDATE_REFERENCES=1 make smoke-test` writes the smoke test's demo references
again. Read each image before you commit it: a pass line does not prove the
screen.

## Try the panel window, the dialog and undo

Open the `Windows & dialogs` page. `Show Inspector` opens a panel window with
the count; click another app's tile and the panel window hides, and it comes
back with the demo. `Show Dialog` opens a dialog above the demo's window, which
its owner can't be raised over; `Cancel` and Escape answer `none`, `Delete`
answers `Delete`, and the caption says which. On `Behavior`, `Count` and then
Super+Z (or `Edit`, `Undo Count`) counts back.

## Try the ready-made Open and Save windows

On `Windows & dialogs`, `Open…` and `Save…` show the file chooser library's
windows, the same ones Text Editor uses; the captions give the answer. Their
sidebar lists the pinned folders, and pins or unpins you make in Files show in
an open window.
