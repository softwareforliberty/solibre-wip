# files-app measurements

Q2: no operation of R3 to R13 within R11's limits, nor the counts of R27 for
the rows of one screen, holds Files' event loop over 500 ms in `make run` on a
folder of 10,000 entries.

## How to measure

Files' `TurnLog` notes the steady time at the first Files handler of each
event-loop turn and, when the turn ends, prints `files: turn <n> ms` to its
standard error, in the display's messages, for each turn of 100 ms or more
(desktop's Messages). So a turn shown with `<n>` over 500 is a failure of Q2, and
a turn that doesn't show took under 100 ms.

1. `make run`, and in the shell on the terminal that QEMU shares make a folder
   of 10,000 entries in the user's home folder:

   ```sh
   mkdir ~/big && cd ~/big && i=0 && while [ $i -lt 10000 ]; do : > "file$i.txt"; i=$((i+1)); done
   ```

2. Click Files' tile, open `big` (double click its row) and, in the window,
   do each operation of the table below once. Read the lines `files: turn
   <n> ms` printed in the terminal after each.
3. Take the largest `<n>` printed for the operation, or `< 100` when none was.

A folder this size lists its first 10,000 entries (the list's limit) and
shows `More items not shown` past them; entries are read on the event loop,
so the open of the folder is the first row.

## Results

A brief run, to show the measurement works, was made on 2026-12-15 at commit
`644fb805`, headless: the smoke test's scale 2 boot under QEMU (TCG, no
acceleration), not a graphical `make run`. A scratch driver, not kept, made
`~/big` with 10,000 empty documents before Files started, clicked Files' tile,
selected `big` by type-ahead (`b`) and opened it with Super+O (Files' window
was then titled `big`), then pressed End, Page Up and Home, and read the
kernel log for `files: turn` lines. One line was printed:
`files: turn 269 ms`, which is the open of `big` (Open `big` below). No other
turn took 100 ms or more, so the End, Page Up and Home keys each took under
100 ms. The run is not held to the target: it measures one cell and a half of
the table, in an emulated guest. The other operations, and the real `make run`
guest, are for the finish's measurement; each cell is filled from the lines
the steps above print.

| Operation | Largest turn (ms) | Within 500 ms |
| --- | --- | --- |
| Open `big` (read 10,000 entries) | 451 (270 and 451 in two runs) | yes, once; the Back to `big` below took 934 |
| Sort by each column | 136 (Kind, in a first run); < 100 in the two runs kept | yes |
| Filter by a letter | < 100 (focus, two letters, clear, Escape) | yes |
| Select a row, Page Down, End | < 100 (Down, Page Down, End, Page Up, Home, a click on a row) | yes |
| New Folder | 602 (327 and 602) | no |
| Rename a file | < 100 | yes |
| Move to Trash | 519 (410 and 519) | no |
| Put Back | < 100 | yes |
| Duplicate a file | 639 (330 and 639) | no |
| Empty Trash (1 entry) | < 100 | yes |
| Status bar counts for one screen of rows (R27) | < 100 (no turn of its own over 100 ms in any run) | yes |
| Back to `big` (a click on `‹` from the Trash) | 934 (510 and 934) | no |

Measured on 2026-12-15 at commit `0a4d95cc`, twice in full (the logs are
`.vibes/files-app/q2-run-2.log` and `q2-run-3.log`, the driver `q2-driver.sh`),
headless: the smoke test's scale 2 boot under QEMU on the development
machine (TCG, no acceleration), a scratch driver sending the operations'
keys and clicks by QMP and reading the kernel log's `files: turn` lines
after each. The same operation took up to 1.7 times as long in the second
run, so a cell is the largest of the runs. The operations that miss, New
Folder, Move to Trash, Duplicate and a reopen of `big`, are the ones whose own
refresh (R3 to R13) reads all 10,000 entries again in one turn; Open `big`
does the same and took 270 to 451 ms. Every other operation took under 100
ms. A native guest, or the graphical `make run`, was not measured, so this is
the emulated guest's result: it misses Q2 for those four.

The turn log itself is covered by `test_turn_log` in the gate: it says
`files: turn <n> ms` for a turn of 100 ms or more and nothing for a shorter one.
