# files-whole-filesystem measurements

Q1: files-app Q2 holds: in `make run`, no event-loop turn of Files takes over
500 ms while it shows `/virtual/processes`, `/virtual/kernel`,
`/virtual/devices` or a folder of 10,000 entries.

## How to measure

Files' `TurnLog` notes the steady time at the first Files handler of each
event-loop turn and, when the turn ends, prints `files: turn <n> ms` to its
standard error, in the display's messages, for each turn of 100 ms or more
(desktop's Messages). So a turn shown with `<n>` over 500 is a failure of Q1,
and a turn that doesn't show took under 100 ms.

1. `make run`, and in the shell on the terminal that QEMU shares make a folder
   of 10,000 entries in the user's home folder, as
   [files-app's measurements](../files-app/measurements.md) do:

   ```sh
   mkdir ~/big && cd ~/big && i=0 && while [ $i -lt 10000 ]; do : > "file$i.txt"; i=$((i+1)); done
   ```

2. In a Files window press Super+Shift+G, select the field's text with Super+A,
   type the path and press Enter, for each of `/virtual/processes`,
   `/virtual/kernel`, `/virtual/devices` and `~/big`. Read the lines `files:
   turn <n> ms` printed in the display's messages after each.
3. Take the largest `<n>` printed for the folder, or `< 100` when none was.

The smoke flow's `step_files_go_to` reaches `/system/current` and
`/virtual/devices` the same way, with no timing. A headless run may read the
kernel log, `/virtual/devices/kmsg`, for the `files: turn` lines instead of the
terminal.

## Results

Measured once on commit `24f0a58a`, in a headless QEMU boot (TCG, scale 2)
driven by QMP, with `~/big` holding 10,000 entries. The log of the run is the
kernel log's `files: turn` lines; none printed for the four folders, so each
turn took under 100 ms. A New Folder in `~/big` in the same run printed
`files: turn 130 ms`, which shows the log records a turn of 100 ms or more.

| Folder shown | Largest turn (ms) | Within 500 ms |
| --- | --- | --- |
| `/virtual/processes` | < 100 | yes |
| `/virtual/kernel` | < 100 | yes |
| `/virtual/devices` | < 100 | yes |
| `~/big` (10,000 entries) | < 100 | yes |
