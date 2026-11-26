# Explanation

## Why the server draws everything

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

## Not responding

A worker pings its app after each message it sends it; an app that does not
answer within 5 seconds is marked not responding, in the window's title, and its
windows go on working. A worker that stops is killed and replaced, and its window
shows its last frame, dimmed, until the new one draws.

## What is left to later

The theme is read once at start; a theme change needs a restart. Settings for
the key repeat and a clipboard come later.
