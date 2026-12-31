# 44. The smoke flow settles apps with a round trip before it stops one

The smoke flow sends an app SIGSTOP to check what a stopped app's windows
do. It needs every message an app was sent handled before it stops the
app (steadier-speed-checks R13, R14). The failure of `step_demo_frozen`
on 2026-12-30 first suggested a stop landing before the demo had handled
its page switch, but its cause was the worker's caret (R22); the settle
stays before each stop at the user's choice of 2026-12-31. A drawn frame doesn't
show the app is idle, and QMP's return doesn't show the guest has read
the input (steadier-speed-checks research/qmp-input-ordering.md). So the
flow waits on two things the display reports in its window record. First
it waits for the window's `<input>` count, the presses, releases and keys
display-core has sent its worker, to rise by what the flow sent, from a
count it noted on the record line of a settle made just before the input,
so the count is current. Then it
waits for a **settle**, a round trip like Wayland's `wl_display.sync` and
X11's `XSync`. SIGUSR1 to display-core makes it send `settle` to each
worker with a window. The worker sends its app a `ping` behind everything
it has sent the app, and the pong comes back as `settled`, which raises the
window's `<settled>` count (steadier-speed-checks R13, R19, R20; the
user's choices, 2026-12-30).

## Considered options

- **Fixed sleeps,** as the flow had: they are what failed, and a longer
  one only makes the race rarer and every run slower.
- **Waiting for a drawn frame or a screen compare:** the frame comes from
  the worker, which can draw the page before the app has finished with the
  messages that come after it, such as where the caret goes.
- **The not-responding watch's own ping:** its pong would end or start the
  watch's mark, which the stopped-app steps check, so settle pings take a
  serial of the same sequence and leave the watch alone.
- **A new app-protocol message, or a state the app writes:** it would
  change every app and the toolkit, where the ping every app already
  answers in order (toolkit-demo R53) does the job.
- **A control socket on display-core:** a new listener and its access
  rules, for a request a signal from the guest's shell makes without
  either.

## Consequences

- `worker` is version 12, with `settle` from core and `settled` from
  worker. The window record has two more columns, `<input>` and
  `<settled>`, before the title, and every reader of `core/windows` reads
  them.
- SIGUSR1 is display-core's settle request, blocked from `main` on and read
  through a signalfd. It has no other meaning there.
- A stopped app answers no settle, so a settle must come before the stop,
  never after it. The counts of its windows stay where they were until the
  app is continued.
- A settle covers only input display-core has read, so the input-count
  wait always comes first.
