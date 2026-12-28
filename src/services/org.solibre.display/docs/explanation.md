# Explanation

## Why the service draws everything

An app that draws its own pixels cannot be themed, scaled, kept responsive when
it stalls, or sandboxed tightly. So an app sends a tree of boxes and text and
the display draws it: the scene worker, one per app, in a sandbox that opens no
file and starts no process, lays the tree out, shapes the text, draws it with the
theme's roles and gives the finished frames to the core. The theme and the
scale therefore apply to every app, and a stalled app's window still redraws.

## The processes

The core owns the screen and the input and composites each worker's frames. The
device helper holds the display and input devices; the process helper starts
workers and apps, with the identities they run as. The worker for an app has
one connection to the core and one to the app. Each does one job so that each
can be sandboxed to it.

## Why the worker holds a text area's text

An editor's text can be 100 MiB, and a hung app's window must still scroll and
blink its caret. So the worker keeps the text it draws: a persistent tree of
chunks (decision record 0011), where a change shares every chunk it does not
change, so nothing is copied outside the changed range. The worker lays out
and draws only the paragraphs on show. It edits nothing: the app's toolkit
applies each key to its own copy and sends the worker the change as
`change-area-text`, so the two copies agree and the app's undo steps are the
toolkit's. The text reaches the worker through a `memfd`, so no path is opened
and no byte is copied twice, and the app sends no more of the text than the
range a change touched.

## Why the core opens documents

A worker opens no path. Files asks the core to open a document, and the core
gives the path to an app whose manifest says it opens the path's format (`csv` for a `.csv` path, `text` for any other), starting it when
it is not running, so Files never needs to know which app edits text, and the
app opens the file itself in its own sandbox.

## Not responding

A worker pings its app after each message it sends it; an app that does not
answer within 5 seconds is marked not responding, in the window's title, and its
windows go on working. A worker that stops is killed and replaced, and its window
shows its last frame, dimmed, until the new one draws.

## Why the variant is the core's, and kept

Light and dark are the whole system's, not an app's: the core sends every worker
the variant, so one switch changes every window at once, even a stopped app's.
The core, not an app, keeps the choice in the config service so that it is the
first frame of the next start, and only an app that claims the theme right in its
manifest, in a bundle of the edition, may change it. The core draws no card of its
own any more: with System Settings there is a window to change the variant from,
so the screen with no window is the plain background.

## What is left to later

The theme file is read once at start; a change to its colours needs a restart.
Settings for the key repeat and a clipboard come later.
