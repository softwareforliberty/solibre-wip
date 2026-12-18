# Explanation

## An app is a process, not a window

The desktop is app-centric: an app is one process with one
event loop for all its windows. It runs once, keeps running when its last window
closes, and quits as a whole. That is why the dock has one tile for an app, why
closing a window leaves the tile green, and why a click on the tile of a
running app with no window asks it to open one (`reopen`) instead of starting
a second copy.

The display finds the apps. Each bundle in `applications/` carries a manifest
that names the app, its entry program and its icon; the display reads them at
its start and starts any of them through the process helper. The desktop only
shows what the display tells it and asks the display to act.

## Why the display draws the menus

An app declares its menus to its scene worker and does nothing more. The worker
keeps them and the display relays them to the desktop, which draws them. The
reason is a hung app: if the app drew its own menus, a hung app would have none,
and the one item you need then, Force Quit, would be out of reach. Because the
desktop draws from a declaration, the menus open, and About and Quit work, while
the app is paused or gone. Shortcuts are taken by the display itself for the same
reason.

## Why the desktop is a client with a few extra rights

The desktop needs to know what apps exist and which one is focused, and it needs
windows no other app may have: the bar, the dock and the menus, drawn above all
others and without decorations. It gets exactly those, and nothing else of other
apps: the found apps, their states and window counts, the focused app's menus and
Settings state, and when to dismiss a menu. It is sandboxed like any worker, runs
under its own identity, and the display validates everything it sends.

It is built only on the toolkit's public API, so the desktop is also the toolkit's
test that an app can do these things.

## Why Super and not Ctrl

Shortcuts of the desktop use Super (the Command key on a Mac keyboard) so that
Ctrl stays the apps': a terminal's Ctrl+C. The display takes
a Super shortcut before the focused window sees it; a Ctrl combination is never
taken.

## Why icons are rasters made at build time

Icons are SVG files in their app's source. The build rasterises each on the host to
a PAM at 1x and 2x, and the toolkit draws the one that matches the scale, so every
icon pixel is one device pixel. Drawing SVG at run time would put a vector renderer
in every app; that is left for a later task.

## What waits

Minimising, hiding, arranging or pinning tiles, notifications, a clock and status
items, keyboard navigation of the menus and submenus are not part of this desktop.
The [spec](../../../../docs/specs/desktop/spec.md) lists them.

## Panel windows and dialogs

An app's panel windows (an inspector, a tool palette) float above all of its own
app's windows while the app is the focused app, and the desktop hides them, in
place, while another app is focused; the bar, the dock and the menus stay above
them. A dialog is an ordinary window the display keeps directly above its owner,
so it never ends up behind it, and it takes part in the stack as any window does.
The dock's tiles are the toolkit's `IconTile`, the same icon the About window
shows through `AppIcon`.
