# How-to guides

## Add a colour token

Define it in both variants (a token in one variant only is an error,
`missing in <variant>`), then map a role to it with `role "<role>" "<token>"`.
A role names a token of the kind it needs: a colour, a radius, a spacing, a
font or a duration.

## Use a different font

Add `font "<token>" bundle="<bundle id>" file="<name>" size=<n> weight=<w>`.
The file is `/system/current/fonts/<bundle id>/<name>`. Add up to 7
`fallback bundle="<bundle id>" file="<name>"` nodes for glyphs the font lacks;
the worker holds at most 8 distinct files.

## Start an app at boot

Put `app "<app id>"` in the startup file, at most once for each id; the core
activates that found app as a click on its tile does, and an id that names no app
prints `display-core: <file>: unknown app <id>` and is skipped. The node `desktop`
starts the desktop, at most once. A `test-client "<title>"` node (1 to 64 bytes)
starts the test client; at most 8 nodes in all. Anything else makes the file invalid
and prints `display-core: <file>: invalid startup file`.

## Set the scale or the keyboard

In `/library/settings/machine/org.solibre.display/`, `display.kdl` holds
`display scale=2` (1 to 4, integer or decimal) and `keyboard.kdl` holds, for
example, `keyboard layout="gb"`. They are read once, when the core starts.

## Read the window record

`core/windows`, under the display's runtime folder, lists each window, one
line: worker pid, window id, x, y, width, height, focused (0 or 1), state and
title. The state is `ok`, `not-responding` or `unresponsive`.
