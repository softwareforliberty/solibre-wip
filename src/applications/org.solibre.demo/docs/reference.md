# Reference

## The window

Titled `Toolkit Demo`, 900 by 640 units, at least 360 by 480, resizable. The
root is a split view: a stack sidebar on the left, over a page stack of eight
pages on the right. The sidebar's mode is automatic, full above 720 units wide,
a strip of icons between 520 and 720, and a menu button below 520, which opens
the list as an overlay over the page. The app's manifest is
`app id="org.solibre.demo" name="Toolkit Demo" entry="demo" icon="demo"`, with
the About values the toolkit's About window shows.

The sidebar has a search field. Its rows, under headers, each a page, with a
child row for each section of the page, which scrolls the page to it:

| Header | Page | What its sections show |
| --- | --- | --- |
| Widgets | `Text` | labels in several fonts and scripts, a link, a text field, a digits-only field, a search field, two text areas side by side, the second with its focus ring off, and a caption saying which draws what |
| Widgets | `Controls` | buttons, a switch, checkboxes (including a tri-state `All fruit`), radio groups, selects, sliders (horizontal: plain, with a step, disabled, and with tick marks plain, with a step and locked to them; vertical: plain, with a step, disabled, and with tick marks plain and with a step), a pop-up menu, progress bars (one running, three at set values without a percentage and two with one, and one that `Less` and `More` move), number fields (whole numbers, decimals, one at its limit and a disabled one), a widget with a tooltip |
| Widgets | `Collections` | a list of 1,000 rows, a grid whose cells edit (F2, a press of count 2 or typing opens an edit; Enter commits), a scroll view |
| Widgets | `Icons & images` | the app icon, an icon tile, stock and bundle icons, a placeholder icon a switch shows or clears, a pointer area that draws on a picture the view zooms and scrolls |
| Structure | `Layout` | row, column, box, a `Corners and edges` section of three swatches (top corners rounded, one corner rounded, and a border on the top and right edges only, as the short status bar has), separators, the card layout window, gaps, alignment, grow and shrink, a group box (`Shipping`) and a disabled one (`Billing`), collapsible sections (`Details`, expanded, and `More options`, collapsed) |
| Structure | `Window parts` | a toolbar with a short status bar, a full-width status bar (the default) in a small and a large sample, whose `Show message` link shows `Saved` for 3 seconds, a breadcrumb bar, a menu bar note, a tab view, the sidebar's own mode switch and select |
| Structure | `Windows & dialogs` | the panel window, the options window, a prompt dialog, a message dialog, the ready-made Open and Save windows, the About window, an input dialog that takes any text and one that takes only digits, a closeable and a locked progress dialog over pretend work |
| Toolkit | `Behavior` | the freeze, `Count` with undo and redo, a reflowing paragraph, a linked label (`Name`, dimming with its field when the `Field enabled` switch is turned off) and a disabled container (a `Group enabled` switch over a bordered column of a label, a checkbox, a radio group, a field and a button, all dimmed while it is off) |

A footer row, `About`, opens the About window. Each section's caption shows
what the widget last did, such as `Ticked: Apples, Pears` or `Size: Medium`.

The File chooser section's windows show the pinned folders, read from the
pinned-places service, and follow a change while open. The demo says one line
on standard error, `demo: cannot reach the pinned-places service; keeping the
pinned folders in memory` once if the service is down, and `demo: cannot watch
the pinned-places config` if the event loop refuses the watch; it carries on
after either.

The menus are the app's, `Edit` and `View`. `View` holds a checkable item
`Check Mark`, checked at first, whose picking flips its mark, then a plain item
`Plain Item`, whose picking does nothing and which shows that every item of the
menu keeps the check gutter.

A `Show` button whose window is open raises that window instead of making
another. The progress dialogs' pretend work runs on a timer, its caption
showing how far it has come whether the dialog is open or not, and each dialog
closes at 100%. The closeable one's work takes 10 seconds: closing it leaves the
work going, and `Cancel` stops it. The locked one's takes 5 seconds. Closing the
demo's window ends both. `Count` registers an undo step `Count`, and the fields of the page
join the window's undo stack; the app's `Edit` menu holds the ready-made `Undo`
and `Redo`.

## Keys

| Key | Does |
| --- | --- |
| Tab, Shift+Tab | moves the focus; the sidebar list is one stop |
| Up, Down, Home, End | in the sidebar list, move among its rows and show their pages |
| Left, Right | in the sidebar list, collapse and expand a page's sections |
| Space | presses the focused button, flips a checkbox |
| Up, Down, Left, Right | on a radio group, select the previous or next option |
| Up, Down | in a number field, step its value |
| Left, Right, Home, End | move the caret in a field |
| Alt+Left, Alt+Right | moves by a word |
| Super+Left, Super+Right | moves to the start, the end of the text |
| BackSpace, Delete | deletes; with Alt by a word |
| Super+A | selects the field's text |
| Super+Z, Super+Shift+Z | undoes, redoes |
| Escape | closes the sidebar's overlay |

A Ctrl combination edits no text: it goes to the app. The display's
reference lists every text key.

## Running it

The demo is started by the display, through the process helper, under the `app`
identity, when its tile in the dock is clicked or a startup file's
`app "org.solibre.demo"` names it. It takes no option. It is at
`applications/demo.app/demo` in the image.

Closing its window leaves the demo running, as for any app: its tile stays and a
click on it, or `reopen`, opens the window again in its initial state. Its app
menu is the desktop's own, with `About Toolkit Demo` and `Quit Toolkit Demo`; it
has no further menus and no Settings.

## Limits

It holds one window, 1,000 list rows and a count that is kept in memory only.
