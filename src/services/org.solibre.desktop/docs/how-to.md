# How-to guides

## Force quit an app that has hung

The menus are drawn by the desktop, not by the app, so they open while an app
is not answering. Click the app's name in the bar. Its last item reads `Force
Quit <name>` while the app is not responding; picking it ends the app with
`SIGKILL` and removes its windows at once. Super+Q does the same.

## Open an app's About window

Click the app's name in the bar, then `About <name>`. The desktop asks the app,
which shows its own About window (the toolkit makes it from the app's manifest),
so a busy or hung app shows it once it can. The item is disabled while the app
is gone. `About Solibre` is the desktop's own window, and only one is open at a
time.

## Bring an app's windows to the front

Click its tile in the dock. All its windows rise above every other app's, in
their order, and its topmost is focused. If it has no windows, the app is told
to `reopen` and decides what to do (Files opens a new window, the demo opens
its window again).

## Give your app a menu

Declare it in your app, through the toolkit:

```cpp
if (auto menu = application.AddMenu("Edit")) {
  if (auto copy = menu->get().AddItem("Copy", "Super+C")) {
    copy->get().OnPicked([] { /* copy */ });
  }
}
```

Both calls give a `std::expected`, which holds an error when the title is not
display text or a limit is passed. Your app tells its scene worker about the
menu, and the worker keeps it for the desktop to draw. A menu holds any
number of items, bound only by memory, and the app has at most 8 menus
beside the app menu.
[The toolkit's reference](../../../libraries/org.solibre.toolkit/docs/reference.md) lists the
calls.

## Give an item a shortcut

Pass it as the item's second argument, written `Super+K` or `Super+Shift+K`. The
display takes the key press before the focused window sees it, so it works while
the app is not responding, and only when exactly those modifiers are held. Ctrl
combinations are never taken, so they stay the app's.

## Handle Settings

Call `Application::OnSettings`. The app menu's `Settings…` (Super+,) is enabled
only while the app has set it, and picking it sends the app `settings`.

## Make the desktop start by itself

It is already in the shipped startup file, `desktop`. Put it first in
`/library/settings/machine/org.solibre.display/startup.kdl`; at most once.
