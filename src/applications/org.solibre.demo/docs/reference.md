# Reference

## The window

Titled `Toolkit Demo`, 560 by 640 units, at least 360 by 480, resizable. The root
is a tab view with no padding, of two tabs, `Basics` (selected first) and `Parts`.
The app's manifest is
`app id="org.solibre.demo" name="Toolkit Demo" entry="demo" icon="demo"`, with the
About values the toolkit's About window shows.

### `Basics`

A column with the card's padding and gap:

| Part | Content |
| --- | --- |
| Heading | `Toolkit demo` |
| Paragraph | wrapping text in Latin, Hebrew and Arabic |
| Field | a text field, placeholder `Type something` |
| Echo | `You typed: <the field's text>`, one line with an ellipsis |
| Digits | a text field, placeholder `Digits only`, which keeps digits |
| Buttons | `Count`, `Clicks: <n>`, a disabled `Disabled` |
| Freeze | `Freeze for 10 seconds` |
| Progress | an indeterminate progress bar |
| List | 1,000 rows, `Row 1` to `Row 1000`, each 28 units high |

### `Parts`

A column with no gap: a toolbar, a body that takes the rest, and a status bar.

| Part | Content |
| --- | --- |
| Toolbar | a `Pop-up` button, which opens a pop-up menu of `First`, `Second`, a separator and a disabled `Third`; a search field that takes the rest; an edge line below |
| Breadcrumb bar | `Home`, `Documents`, `Projects`, `Solibre`, `Notes`, at most 4 shown |
| Separator | a line |
| Icons | the demo's app icon, 48 units, and an icon tile of it, filled `dock.running`, which a click leaves as it is |
| Windows | `Show Inspector` (a panel window, 240 by 200, holding `Count: <n>`), `Show Dialog` (a prompt, `Delete the sample item?`, with `Cancel` and a destructive `Delete`) |
| Options | `Show Options Window`: a 320 by 160 window with the close button only, which can't be resized |
| Link | `solibre.example`, which tracks being visited and does nothing else |
| Status bar | `Answer: <answer>, search: <text>`: the pop-up menu's or the dialog's last answer (`none` when nothing is chosen) and the search field's text |

A `Show` button whose window is open raises that window instead of making
another. `Count` registers an undo step `Count`, and the fields of `Basics` join
the window's undo stack; the app's `Edit` menu holds the ready-made `Undo` and
`Redo`.

## Keys

| Key | Does |
| --- | --- |
| Tab, Shift+Tab | moves the focus |
| Space | presses the focused button |
| Left, Right, Home, End | moves the caret in a field |
| Alt+Left, Alt+Right | moves by a word |
| Super+Left, Super+Right | moves to the start, the end of the text |
| BackSpace, Delete | deletes; with Alt by a word |
| Super+A | selects the field's text |
| Super+Z, Super+Shift+Z | undoes, redoes |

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
