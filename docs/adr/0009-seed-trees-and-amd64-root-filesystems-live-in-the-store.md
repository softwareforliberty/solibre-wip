# 9. Seed trees and amd64 root filesystems live in the store, not as entries

Extends 0006.

Two more things every checkout shares now live in the store: each seed
tree, `seed/<commit>/`, a build tree of one `master` commit that is the
lower layer of each checkout's build tree (0008), and each amd64 root
filesystem, `amd64/<h>/`, the amd64 image's root filesystem as BuildKit
exports it (`docker build --output type=tar`), so the checkout's
container runs its x86-64 programs without a container of its own. As with
entries and vendor folders, only `tools/store` writes them, to a stage then
by one rename, and never changes them; a seed tree is built before that
offline, as a sandboxed step of the shared instance (0007). They aren't entries: the cap, the
trim and the store's sizes don't count them. A seed tree goes when no
instance uses it, when another is published or by prune; an amd64 root
filesystem goes with its image.

It also changes how vendor folders reach a step. 0006 mounts them
read-only into each container by Docker's `volume-subpath`; with steps in
one long-lived container (0007), each step's sandbox binds them read-only
from the store's `vendor/` instead, and nothing spells `volume-subpath`.
So 0006's consequence that Docker won't start a container whose subpath
folder is missing no longer applies. A run still fills its checkout's
pins before its first step that sees them.

## Considered options

- **A seed tree as an entry under a key:** the trim could remove it while
  overlays over it are mounted.
- **A volume per seed tree or root filesystem:** more names to create,
  prune and keep apart, and a creation event for each.
- **A `--platform linux/amd64` container for the amd64 tools:** a container
  outside the instances, created and destroyed every audit.

## Consequences

- The store's reported size leaves them out, so only the disk floor guards
  the space they take.
- Which seed trees are in use is read from the work volumes' labels, so a
  volume made outside the project's scripts could lose its lower layer to a
  prune.
