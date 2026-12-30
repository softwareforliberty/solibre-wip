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

## Make an app open text files

Add `opens="text"` to the `app` node of its manifest (or `opens="csv"`, or `opens="text csv"`, for a program that opens `.csv` paths), then call
`Application::OnOpen` with a handler that opens the path it is given. An
`open` that arrives before the handler is set, up to 8, is given when it is
set; `Application::StartedToOpen()` says the app was started to open one, so it
need not show an empty window first. Files sends the open when a document row
is opened, with a double click or Super+O.

## Let an app change the variant

Add `rights="theme"` to the `app` node of the manifest of a bundle that ships in
the edition (the display honours it for no other), then call
`Application::SetVariant` with `Variant::kLight` or `Variant::kDark`, and
`Application::OnVariant` to hear every change, including those other apps make.
The core switches every window and stores the choice. An app without the right
gets `Error::kNotPermitted`. System Settings is the example.

## Show text that can be edited

Use a `TextArea` of the toolkit: `SetText` gives it text, `Text()` reads the
toolkit's copy, which follows each edit the worker reports before `OnEdited`
is called. Do not edit the text yourself; the worker does it as the user types.

## Set the scale or the keyboard

In `/library/settings/machine/org.solibre.display/`, `display.kdl` holds
`display scale=2` (1 to 4, integer or decimal) and `keyboard.kdl` holds, for
example, `keyboard layout="gb"`. They are read once, when the core starts.

## Read the window record

`core/windows`, under the display's runtime folder, lists each window, one
line: worker pid, window id, x, y, width, height, focused (0 or 1), state, input,
settled and title. The state is `ok`, `not-responding` or `unresponsive`.
Input counts the pointer buttons and keys the core has sent the window's
worker, and settled the settles its app has answered, each from 0.
