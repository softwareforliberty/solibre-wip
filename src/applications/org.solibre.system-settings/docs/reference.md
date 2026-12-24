# Reference

## The program and its bundle

| Part | Value |
| --- | --- |
| Program | `system-settings`, in `/system/current/applications/system-settings.app/` |
| Manifest | `app id="org.solibre.system-settings" name="System Settings" entry="system-settings" icon="system-settings" rights="theme"` |
| Namespace | `solibre::systemsettings` |
| Links | the toolkit, through its public API only |
| Menus | none beyond the desktop's; it does not handle Settings |

## The Settings window

| Part | Value |
| --- | --- |
| Title | `System Settings` |
| Size | 400 × 72 units, not resizable |
| Content | the toolkit's card layout (`SetCardContent`: a column with the card's padding) holding one `Switch`, `Dark mode`, filling its width |
| Switch on | while the variant is `dark`, from the variant at the window's making, then each `variant` the display sends |
| A flip | asks the display for `dark` when on and `light` when off, at once |

At most one window is open. On the desktop's request to open a window again, it
shows the window when there is none; a window the display refuses changes nothing.

## Messages

| Text | Then |
| --- | --- |
| `system-settings: cannot connect to the display` | exit 1 |
| `system-settings: cannot make the window` | exit 1, at its start |
| `system-settings: <cause>` | exit 1, after the loop ends on a failed connection |
| `system-settings: not permitted to change the variant` | the switch is set back; it carries on |

## The right

The theme right is claimed by `rights="theme"` in a manifest, and honoured only for
a bundle in `/system/current/applications/`. A bundle in `/applications/` that
claims it is found and starts, with no right and no message.

## Its tile

The dock's second tile, by dock order: Files first, then the other apps by name.
