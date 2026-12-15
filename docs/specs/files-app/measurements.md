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

Not yet measured for the full table: the build's unattended run could not drive
a graphical `make run`. The table is for the finish's measurement; each cell is
filled from the lines the steps above print.

| Operation | Largest turn (ms) | Within 500 ms |
| --- | --- | --- |
| Open `big` (read 10,000 entries) | | |
| Sort by each column | | |
| Filter by a letter | | |
| Select a row, Page Down, End | | |
| New Folder | | |
| Rename a file | | |
| Move to Trash | | |
| Put Back | | |
| Duplicate a file | | |
| Empty Trash (1 entry) | | |
| Status bar counts for one screen of rows (R27) | | |

The turn log itself is covered by `test_turn_log` in the gate: it says
`files: turn <n> ms` for a turn of 100 ms or more and nothing for a shorter one.
