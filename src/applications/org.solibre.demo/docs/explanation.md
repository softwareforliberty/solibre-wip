# Explanation

## What it shows

Every part exists to show something the scene worker or the core does on its
own: the paragraph reflows when the window is resized (layout and text
shaping, with right-to-left scripts), the buttons and fields react while the
app is frozen (they are the worker's), the list builds only the rows in view,
the progress bar moves without the app, and the not-responding mark and the
dimmed window show how the display treats an app that stops answering or is
gone. The `Parts` tab shows the parts every app gets from the toolkit, and the
windows they open: a panel window that floats above its app's windows and hides
while another app is in front, a dialog kept above its owner, and a window with
only the title-bar buttons it asks for. It is a tab view rather than a scrolling
page because the `Basics` list already grows to the window's height.

## Why the freeze is a button

The not-responding mark follows messages to the app, so an idle app is never
pinged. A blocking callback is the case it has to catch, and a button that
blocks for 10 seconds makes that easy to see and to test: the second smoke
boot clicks it and waits for the mark and for the mark to go.

## Why it takes no option

The demo never changes its identity or starts in another mode, so what you run
is what the smoke test runs. Its sleep is the only thing a test changes, and
tests do that through `DemoWindow::Make`'s argument, not through the command
line.

## What it is not

It is not a design for any app. It exists to exercise the toolkit and to give
`make run` something to show.
