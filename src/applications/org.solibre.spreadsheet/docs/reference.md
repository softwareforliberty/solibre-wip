# Reference

## Cells

A cell is empty, a number, text or a formula. Input starting with `=` is a
formula; input that is only a number (`-1.5`, `2e3`) is a number; anything
else is text, kept exactly as typed. A cell's input is at most 1,024 bytes.

## Formulas

After the `=`, spaces may stand between tokens, and letters match in either
case.

```text
formula    = compare
compare    = sum { ("=" | "<>" | "<" | ">" | "<=" | ">=") sum }
sum        = product { ("+" | "-") product }
product    = power { ("*" | "/") power }
power      = unary { "^" unary }            (left to right: 2^3^2 is 64)
unary      = "-" unary | primary            (so -2^2 is 4)
primary    = number | string | range | reference | call | "(" compare ")"
```

References are `A1` to `Z1000`; a range is two of them joined by `:`.

| Function | Arguments | Gives |
| --- | --- | --- |
| `SUM` | 1 to 30 | the sum of the numbers |
| `AVERAGE` | 1 to 30 | their mean; `#DIV/0!` with none |
| `MIN`, `MAX` | 1 to 30 | the least, greatest; 0 with none |
| `COUNT` | 1 to 30 | how many numbers |
| `IF` | 2 or 3 | the second when the first is true, else the third, or 0 with none |

## Value rules

| Case | Rule |
| --- | --- |
| Arithmetic | an empty cell is 0; text gives `#VALUE!` |
| A range outside an aggregate | `#VALUE!` |
| Aggregates | numbers in references and ranges count; text and empty cells are skipped |
| Comparisons | give 1 or 0; texts compare by bytes, case-sensitive |
| `IF`'s condition | true for a number other than 0; text gives `#VALUE!` |

## Errors

| Error | Means |
| --- | --- |
| `#REF!` | a reference outside the sheet |
| `#DIV/0!` | a division by 0, or the mean of nothing |
| `#NAME?` | a name that is not a function or a cell |
| `#VALUE!` | text where a number is needed, or a result that is not a number |
| `#CYCLE!` | the cell depends on itself |
| `#ERROR!` | the formula does not parse |

## Keys

| Key | Does |
| --- | --- |
| Arrows, Tab, Shift+Tab, Enter, Shift+Enter | move the selection |
| any text | start an edit replacing the cell, in the cell editor over it, which grows right with the text |
| F2, a click on the formula bar | edit the cell's contents, in the cell editor or the formula bar (the grid's linked field) |
| Enter, Tab, Up, Down while editing | commit and move |
| Escape while editing | cancel |
| BackSpace, Delete | clear the cell |
| Super+Z, Super+Shift+Z | undo, redo |

## Files

CSV as RFC 4180, with a CR LF at the end of each row. See the
[explanation](explanation.md) for what it forgives when reading.

The Save and Open windows show the pinned folders in their sidebar, and follow
a change made in Files while they are open. They come from the pinned-places
service, which Spreadsheet only reads.

## Messages

Each line goes to standard error, and Spreadsheet carries on after the last
two.

| Line | When |
| --- | --- |
| `spreadsheet: cannot connect to the display` | there is no display; exit 1 |
| `spreadsheet: cannot make the window` | the display refuses the window; exit 1 |
| `spreadsheet: <cause>` | the connection failed for a cause; exit 1, after `Run` |
| `spreadsheet: cannot reach the pinned-places service; keeping the pinned folders in memory` | the service is down, said once; the windows show the folders pinned meanwhile |
| `spreadsheet: cannot watch the pinned-places config` | the event loop refuses the watch; the windows read the pinned folders only when they open |
