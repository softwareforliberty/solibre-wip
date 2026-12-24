# 34. The worker passes a node's enabled state down the tree

Any widget can now be disabled, and its whole subtree then draws and behaves
as disabled (toolkit-polish R1 to R5). Each node carries only its own
setting, a generic `enabled` of the `item` every node message has, and the
scene worker works out whether a node is enabled in its window: it and every
node above it enabled. A linked label is likewise a property of its `text`
node, `label-for`, so the worker dims it with its control and acts on a click
on it. The worker draws, hit-tests and moves focus, so it is where the state
is needed, at once and while the app is busy; disabling a container is one
changed record, however much it holds.

## Considered options

- **The toolkit sends each node's worked-out state:** disabling a container
  re-sends every node under it, and a linked label's look waits for the app,
  so a busy app shows a label bright beside its dimmed control.
- **A per-kind flag on the kinds that lack one** (`set-box`, `set-text`,
  ...): the same property spelled once per kind, against ADR 0032.

## Consequences

- The kinds' own `enabled` fields stay, for the earlier version's
  messages: a node's own setting is its `item`'s and its kind's together,
  read through one function of the worker's scene tree, which the gate's
  `own-enabled` rule keeps the only reader.
- The toolkit still works the state out for itself where it routes input
  (a list's keys, a select's keys), from the same parent chain.
