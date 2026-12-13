# Tutorial: change the theme and the startup

You will change the accent colour of the shipped theme, and choose which app the
display starts. It takes about ten minutes.

## 1. Find the theme

The shipped theme is `src/services/org.solibre.display/themes/solibre.kdl`. It has two
`variant` nodes, `light` and `dark`, each giving the same colour tokens, then
`radius`, `spacing`, `font` and `duration` tokens, then a `role` node for each
thing the display draws, naming the token that gives it its look.

## 2. Change a colour

Find the colour token `accent` in both variants and change its hex value, for
example `#d9480f` in `light`. Buttons, the focus ring and the progress bar use
it through the roles `button.fill`, `focus.ring` and `progress.bar`.

## 3. Rebuild and look

Run `make run`. The display reads the theme once, at its start, so the new
accent shows when the machine boots. A mistake makes the display print one line
`display-core: <file>: <where>: <problem>` and exit; fix what it names.

## 4. Choose the app

`src/services/org.solibre.display/startup.kdl` holds `desktop`. The core starts the
desktop, the menu bar and dock, when it starts, and the dock starts the apps. To
open an app at boot too, add `app "org.solibre.files"`; the core activates it as
a click on its tile would. Remove the `desktop` line and the display shows only
its plain background, with no window and no menu bar. To see the dark theme you
have edited, start System Settings from its tile and turn on `Dark mode`.

Next, the [how-to guides](how-to.md) add a role and a font.
