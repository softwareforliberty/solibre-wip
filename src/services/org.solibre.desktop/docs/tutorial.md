# Tutorial: use the desktop

You will start the OS, open two apps from the dock, use their menus and quit
one. It takes about five minutes.

## 1. Start the OS

```sh
make run
```

QEMU opens a window. After a moment the screen shows a menu bar along the top
with `Solibre` in it, and a dock along the bottom with two tiles: Files (a
folder) and Toolkit Demo. Neither has a background, because neither is running.

## 2. Open an app

Click the Files tile. Its tile turns green, which says it is the focused app,
and a Files window opens on your home folder. The menu bar now reads `Solibre
Files File Edit View Go`: the System menu, Files' own menu and Files' four
menus.

## 3. Open a second app

Click the Toolkit Demo tile. Files' tile turns blue (running, not focused) and
the demo's turns green. The bar now reads `Solibre Toolkit Demo`: the demo has
no menus of its own beyond the app menu.

## 4. Use a menu

Click `Toolkit Demo` in the bar. A menu opens below it with `About Toolkit
Demo`, `Settings…` (greyed out: the demo has no settings), and `Quit Toolkit
Demo`, each with its shortcut where it has one. Move the pointer along the bar
and the next menu opens in its place. Press Escape, or click anywhere else, to
close it.

Click `About Toolkit Demo`: the demo shows its own small About window with its
icon, name and manifest details. Its close button closes it.

## 5. Close a window, then bring it back

Close the demo's window with its red button. The demo does not quit: its tile
stays green, and the bar still says `Toolkit Demo`. Click its tile and the
window comes back.

## 6. Quit an app

Click `Toolkit Demo` in the bar and then `Quit Toolkit Demo`, or press Super+Q
(the Command key on a Mac keyboard). The demo quits: its windows close and its
tile loses its background.

## Next

The [how-to guides](how-to.md) cover a hung app and giving your own app menus.
