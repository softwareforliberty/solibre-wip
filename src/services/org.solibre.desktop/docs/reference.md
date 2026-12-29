# Reference

## The menu bar

A window along the top of the screen, the screen's width by 28 units, above
every other window; no window's frame is placed or moved above its bottom edge.
From the left it shows the System menu's title `Solibre`, then, while an app is
focused, that app's name (its app menu) and its further menus' titles in order.
A click on a title opens its menu below it; the pointer moving onto another title
opens that one instead; Escape, a click anywhere else or a change of the focused
app closes it.

## The menus

| Menu | Items |
| --- | --- |
| `Solibre` | `About Solibre` |
| `<app name>` | `About <name>`, `Settings…` (Super+,), `Quit <name>` (Super+Q); `Force Quit <name>` while the app is not responding |
| further menus | what the app declared, any number of items each, as separators, titles, enabled or not, shortcuts and submenu items |

A submenu item shows `›` where a shortcut would be. The pointer coming onto
an enabled one opens its submenu in a menu window beside it, its top level
with the item's, and the pointer coming onto another item or a separator of the
same menu closes it; a click on it picks nothing. A submenu is one level deep.

A menu taller than its room on screen scrolls: a `▲` row shows at its top while
items lie above and a `▼` row at its bottom while items lie below, the items
moving one item's height every 50 ms while the pointer rests on an arrow row,
and by the wheel. An arrow row picks nothing.

An app's menus, those of the menu bar and its pop-up menus alike, may have
checked items. An app marks an item checkable with its first `SetChecked`, and
a menu with a checkable item keeps a check gutter on every item: a 16-unit
column at the left, then a 16-unit gap, before the title, holding a check mark
in the title's color when the item is checked. No title moves when a mark is
set or cleared. A menu with no checkable item has no gutter.

`Settings…` is enabled only while the app handles Settings. A disabled item or a
separator does nothing when clicked. The menus open for an app that is not
responding, paused or gone; Quit acts at once, and an app's own item, its
Settings and its About wait for the app. `About <name>` is disabled while the app
is gone.

## The dock

Centred along the bottom, 4 units above the edge, 64 units high and
`8 + 56n + 4(n − 1)` units wide for `n` apps. One 56 by 56 tile for each found
app, Files first, then the rest by name, with the icon of its manifest or the
toolkit's generic app icon when it has none or it can't be read.

| Tile background | Means |
| --- | --- |
| none | the app is not running |
| blue (`dock.running`) | it is running and not focused, or its start is pending |
| green (`dock.active`) | it is the focused app |

A click on a tile activates its app: it is started if it is not running, its
windows are raised if it has some, and it is sent `reopen` if it is running with
none.

## The About windows

`About Solibre` is the desktop's own window: 320 by 220 units, not resizable, at
most one open, showing the name, the edition (left out when none is named) and
the Linux release and machine. An app's About is the app's own window, which the
toolkit makes.

## Shortcuts

Taken by the display before the focused window sees them, so they work on an app
that is not responding. Super is the Command key of a Mac keyboard and the
Windows key of a PC's.

| Shortcut | Does |
| --- | --- |
| Super+Q | quits the focused app, or force quits it when it is not responding |
| Super+W | closes the focused window, as its close button does |
| Super+, | opens the focused app's Settings |
| an item's shortcut | picks that item of the focused app |

A shortcut matches only with exactly its modifiers held; Ctrl combinations are
never taken.

## The startup file

`desktop` starts the desktop, at most once. The shipped file holds only that.
If the desktop ends, the display starts it again after a second; a fourth end
within 60 seconds of the first of three prints `display-core: the desktop keeps
failing` and it is not started again until the display restarts.

## The apps record

`core/apps` in the display's runtime folder, one line for each running app in
dock order: `<app id> <pid> <state> <focused> <windows>`, the state being
`starting`, `running` or `not-responding`.

## Limits

| What | Limit |
| --- | --- |
| Apps found | 16 |
| Windows of an app | 256 (the display's limit for an app connection) |
| Further menus of an app | 8 |
| Items of a menu | any number, bound only by memory |
| A manifest | 4 KiB |
| An icon file | 40 KiB |

The desktop runs as the `desktop` identity (uid and gid 105, no groups, no
capabilities, no new privileges).
