# Explanation

## Why one switch

System Settings holds the one setting there is: whether the system is light or dark.
Scale, keyboard, wallpapers and other themes are left out, and so is a sidebar of
panes. The app has no state of its own: its whole state is the switch and the
variant the toolkit tells it, so there is no model layer to read.

## Why the screen follows at once

The display core draws the whole screen. When System Settings asks for a variant,
the core sends every window's worker the new variant and draws what it draws
itself, the background, the decorations and the cursor, in it, so every window
turns, a stopped app's included. The core then stores the variant in the config
service, which is why the next start shows it from the first frame.

## Why only this app may ask

Changing the look of every window is not something any app should do. An app says in
its manifest that it wants the theme right, and the core gives it only to a bundle in
the system's own applications folder, by the bundle and not by the app's id, so an app
in `/applications/` that copies the id still has none. A request without the right is
a protocol error for the display, and the toolkit refuses it before it is sent.

## Why a flip does not wait

The worker flips the switch the moment you click, as it moves a text field's caret,
and then tells the app. What the flip does, asking for the variant, waits for the
app. If the app is stopped, several flips wait and only the last is heard, so the
screen changes once when the app runs again. The app's own `SetOn` carries the number
of the last flip it heard, so it never undoes a flip it has not seen.

## Why no message comes back for its own flip

The core tells an app holding the right the variant when it starts and when the
variant changes by anything but that app's own request. System Settings never hears
its own switch back, so two quick clicks cannot make the switch flicker.
