# 24. The core stacks windows in layers, with owned windows above their owner

Status: amended by 0039

Dialogs fell behind their window, and panel windows must float above
every normal window while their app is focused and vanish when it isn't
(toolkit-parts R11 to R13). The display core's `WindowStack` gives a
window an optional owner, a window of the same app, and keeps one order
derived after every change by one rule: normal windows, each directly
followed by the windows it owns, newest topmost; the focused app's panel
windows; the desktop's bar and dock; then menus and pop-up menus. A raise
moves a window's whole group, so pressing an owner raises its dialogs
with it and raising a dialog raises its owner. Panel windows of an app
that isn't focused stay in the stack marked hidden, so they come back in
place.

## Considered options

- **The toolkit re-raising dialogs after each raise of their owner:** a
  hung app's dialog would fall behind, and every raise flickers through
  two frames.
- **Modal dialogs that block their owner:** the spec keeps the owner
  usable, as macOS's document-modal sheets and Files' windows do.
- **Removing hidden panel windows and making them again:** they would lose
  their place and size, and the app would have to hear of each change.

## Consequences

- `window` messages carry an owner, checked by the worker to be the
  sender's own normal window.
- The window record lists dialogs directly above their owner and leaves
  hidden panel windows out.
- Minimize, when it comes, moves a group, not one window.
