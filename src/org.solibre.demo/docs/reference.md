# Reference

## The window

Titled `Demo`, 560 by 640 units, at least 360 by 480, resizable. The root is a
column with the card's padding and gap.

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

## Keys

| Key | Does |
| --- | --- |
| Tab, Shift+Tab | moves the focus |
| Space | presses the focused button |
| Left, Right, Home, End | moves the caret in a field |
| Ctrl+Left, Ctrl+Right | moves by a word |
| BackSpace, Delete | deletes; with Ctrl by a word |
| Ctrl+A | selects the field's text |

## Running it

The demo is started by the display's startup file, `app "org.solibre.demo"`,
through the process helper, under the `app` identity. It takes no option.
It is at `applications/demo.app/demo` in the image.

## Limits

It holds one window, 1,000 list rows and a count that is kept in memory only.
