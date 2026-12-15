# Tutorial: a sheet of sums

You will enter three numbers, add them with a formula, change one and watch
the sum follow, then save the sheet and open it again.

1. Start Spreadsheet from its tile in the dock. A window titled `Untitled`
   opens with cell `A1` outlined. The box above the grid on the left shows
   `A1`; the long box beside it, the formula bar, shows what the cell holds.
2. Type `10` and press Enter. The number shows at the right of `A1`, and
   `A2` is selected.
3. Type `20`, Enter, `30`, Enter. The three numbers are in `A1` to `A3`, and
   `A4` is selected.
4. Type `=SUM(A1:A3)` and press Enter. `A4` shows `60`. Press Up to select it
   again: the formula bar shows `=SUM(A1:A3)`, the formula, not its result.
5. Select `A2` with the arrow keys or a click, type `25` and press Enter.
   `A4` now shows `65`: only the cells that depend on `A2` were recalculated.
6. Press Super+Z. `A2` is `20` again and `A4` is `60`.
7. Press Super+S, give the file a name ending in `.csv`, such as `sums.csv`,
   and save. The title shows the name.
8. Close the window and open `sums.csv` from Files: the sheet is as you left
   it, and `A4` still holds its formula.
