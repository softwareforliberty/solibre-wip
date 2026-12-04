# 5. A gate copy overlays its checkout's work volume

Status: superseded by 0008

vibes' gate checks what's staged in a throwaway copy while the checkout
goes on changing. The copy used to build in its checkout's work volume,
writing files built from the staged content, with fresh times, into the
checkout's tree. Now it reads that volume through an overlay, a Docker
`local` volume of type `overlay` whose lower folder is the work volume and
whose upper folder is in the copy's run volume, so the checkout's tree is
never changed and the copy's writes go when the run ends. The store isn't
overlaid: its entries never change, so sharing it needs no isolation.

## Considered options

- **overlayfs mounted inside the container:** needs `CAP_SYS_ADMIN` in
  every container that builds, which the gate otherwise never grants.
- **A second, persistent work volume per checkout for its gate copies:**
  isolated and warm, but another per-checkout copy of a build tree.
- **A fresh empty tree for each copy:** every gate run would preprocess
  every unit again to find its keys, about a minute.

## Consequences

- The work volume may change while a copy's overlay is mounted, which
  overlayfs leaves undefined though never a crash: a copy may see a file
  the checkout is rewriting, as it could when it shared the volume.
- The copy's builds no longer warm the checkout's tree; what is slow to
  build (objects, programs, native builds) is in the store instead.
