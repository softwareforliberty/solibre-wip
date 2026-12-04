# 8. Build trees are overlays mounted in the checkout's container

Supersedes 0005.

A new checkout rebuilt everything into a work volume of its own, and every
audit or slow-test worktree made, filled and deleted another, 37 to 86 GB
each. Now a checkout's build tree is an overlay mounted inside its
container: a seed tree of the store, built once from `master`, as the
read-only lower layer, and the work volume's `obj/` as the upper. A gate
copy or a child worktree sees an overlay over that tree whose upper is a
fixed folder of the work volume (`gate/`, `audit/`, `check-all/`), emptied
when its run starts. The step sandbox's setup mounts each overlay once in
the container, the checkout's when the container first needs it and the
others when their run starts, and binds it into each step.

0005 turned down overlayfs inside the container because it needs
`CAP_SYS_ADMIN` in every container that builds. The checkout's container
now holds it for the sandbox (0007), and no step does: only the setup,
code of the image, mounts.

## Considered options

- **Docker `local` overlay volumes** (0005): a new run and tree volume for
  every gate run, each a creation event, and the lower layer must be a
  volume's whole folder, not a seed tree inside the store.
- **Copying the seed tree into each work volume:** many GB written for
  every checkout, the wear this replaces.
- **An overlay per step:** two mounts of one upper folder at once are
  undefined in overlayfs, and the gate runs six steps at once.

## Consequences

- A checkout keeps the seed tree it was made on until its instance goes;
  an upper layer is only meaningful over its own lower.
- The checkout's tree may change while a gate copy's or child's overlay is
  mounted over it, which overlayfs leaves undefined though never a crash,
  as with 0005. Holding the checkout's tree for a gate run would make the
  checkout wait on its gate. Each run empties its view's upper and mounts
  it afresh, so nothing undefined outlives the run.
- Every overlay is mounted with `redirect_dir=on`, so a build's directory
  rename is a rename, not a copy of the tree; the seed tree under it is
  therefore never changed once a checkout's overlay has used it.
- A view of a gate copy or child worktree is one overlay whose lower
  layers are the checkout's upper and its seed tree, not an overlay
  stacked on the checkout's, so a lookup crosses one overlay and the
  kernel's limit of two stacked overlays is left for a step's private
  root.
- A container that restarts has lost its mounts, and its next step mounts
  them again.
