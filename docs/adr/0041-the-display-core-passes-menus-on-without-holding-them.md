# 41. The display core passes menus on without holding them

Menus hold any number of items, bound only by memory (file-tracking R42,
the user's choice on 2026-12-25, as macOS sets no count), but the display
core's allocations must stay bounded so no app can kill it
(`docs/architecture/gui.md`, Bounded core). So the core holds no menu.
An app's menus stay in its scene worker, which gathers and checks them;
the core passes each batch on to the desktop's worker as it comes,
checking that batch alone and counting it against its list's count. It
keeps of each app only what it acts on itself: the Settings flag and the
shortcuts of its enabled items, at most 70. When focus moves, it asks
the newly focused app's worker to send its menus again (`send-menus`),
which the worker does without its app. A `pick` goes to the app's
worker, which checks the item is held and enabled before telling the
app.

## Considered options

- **The core gathering each app's menus under a per-worker byte budget:**
  a budget large enough never to limit a real menu is still a cap, which
  the user ruled out.
- **The core gathering menus through whatever memory it can get:** any
  app could make the core allocate without bound, and the out-of-memory
  killer might then end the core and every window.

## Consequences

- The worker interface gains `send-menus`, and the item checks and a
  pick's check move from the core to each app's worker; an app's worker
  that lies about its menus only misleads its own app.
- The menu bar shows a newly focused app's menus one round trip to its
  worker later, never waiting on the app.
- A rule (`core-no-menus`) keeps menu types out of the core.
