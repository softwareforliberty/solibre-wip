# 32. New widgets compose from generic node properties

Status: amended by 0048

Each interactive widget so far brought the scene worker a node kind of its
own, bundling behaviors the toolkit can't reuse (the drift the
composable-worker-behaviours idea describes). From toolkit-showcase on, a
new widget is built in the toolkit from existing node kinds and generic
node properties any widget can use (a tooltip, a box that is one Tab stop,
a box that reports its size, a scroll to a node, the focused control on a
key); a new node kind comes only for state the worker itself must change
while the app is busy, which no property can hold. So the sidebar list,
split view panes, page stack, stack sidebar and select are compositions,
and the worker gains two kinds: `choice` (a checkbox's box, a radio
group's option) and `divider` (a split view's divider). The gate's
`node-kinds` rule lists the kinds, so a new one is a decision, not a
side effect.

## Considered options

- **A node kind per widget** (`sidebar`, `checkbox`, `radio-group`,
  `select`): the drift goes on, and each kind's behavior stays closed to
  other widgets.
- **The full composable-behaviours redesign now:** a protocol rework of
  every existing kind, larger than this task; it can still come later, and
  the generic properties added here are its first behaviors.

## Consequences

- `Switch` keeps its own `switch` kind; folding it into `choice` waits for
  the composable-behaviours redesign.
- Behavior that must survive a hung app and isn't a kind's state (the
  tooltip's delay and drawing) is a node property the worker runs.
