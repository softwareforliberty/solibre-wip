# 18. The scene worker fits a number to its cell

A number shows rounded to the most significant digits whose text fits its
cell (spreadsheet R15), which needs the width of text in `font.body` at
the window's scale; only the scene worker has fonts. So a number cell is
its own kind on the wire, carrying the value's shortest round-trip digits,
and the worker rounds them to fit as it draws.

## Considered options

- **The app measuring text:** apps have no fonts, and a metrics API would
  send every font's advances to each app and re-send every number at each
  change of scale.
- **A fixed width per digit:** wrong for a proportional font, and for `.`,
  `E` and the signs in any font.

## Consequences

- R15's rounding and the `###` rule live in the display service, in
  `display-worker/core/number_fit`; number formats, when they come, change
  it there.
- A number's text in the toolkit's `Grid` is its digits, not what is
  drawn.
