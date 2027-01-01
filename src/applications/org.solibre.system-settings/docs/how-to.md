# How-to guides

## Switch with the keyboard

Press Tab until the focus ring is on the switch, then press Space. Enter does
nothing on a switch. The window's first focus is not the switch, so the ring shows
only after your first Tab.

## Open the window again

Closing the window leaves System Settings running. Click its tile in the dock and
the window opens again, in the state of the system: on while the system is dark.
There is never more than one window; a click on the tile while it is open changes
nothing.

## Leave it running when it is stopped

If System Settings stops responding, its switch does not move under your click until
System Settings runs again. Then the switch and the system change once, to the state
your clicks end in, and never through the states between; an even number of clicks
changes nothing. If the window goes first, the clicks are lost and the system keeps
its look.

## See why a switch has no effect

A System Settings started from a shell has no right to change the look: it prints
`system-settings: not permitted to change the variant` and the switch goes back to
the state of the system. Started from the dock it has the right, from its manifest.

## Change the look by hand

The choice is kept in the config service as the `variant` of the display, `light` or
`dark`. A hand edit of its file switches the screen at once, and the switch follows.
