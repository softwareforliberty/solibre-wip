# 6. Everything shared lives in one volume

Each checkout kept its own copies of the same compiled objects, test
programs and vendor sources, and filled a 926 GB disk. So every built thing
whose inputs can be named lives once in one store all checkouts share, the
volume `myfoss-os-store`, under the SHA-256 of those inputs, written once
to a stage folder and put in place by a rename, never changed: each vendor
package's target build, each object of our own sources and of the tests,
each program and test record. The same volume holds everything else every
checkout shares: the vendor sources, one folder per pin,
`vendor/<pkg>@<VERSION>-<hash>/`, filled once the same way and mounted
read-only into containers by Docker's `volume-subpath`; and clang-tidy's
cache, `tidy-cache/`. A checkout keeps only references into the store and
what it assembles from the entries: its bundle folders, edition and images.

This replaces 0004, which kept the vendor sources in one volume per pin
because mounting a folder of a volume needed a newer Docker than the
project assumed. The Docker here, 29.9.3, has it, and one volume is one
name to share, cap, prune and migrate instead of one per pin.

## Considered options

- **One volume per vendor pin** (0004): 23 names per set of pins, each
  outside the store, so pruning, migration and the prune report each deal
  in names of their own.
- **ccache with hard links** into each checkout's tree: the compiler writes
  its output in place (`O_TRUNC`), so a later compile through a link would
  rewrite the shared copy, and make would read the cache's times.
- **A store keyed by the object's content:** every checkout must compile
  (or hit a cache) before it knows the key, so nothing is saved but disk.

## Consequences

- Nothing but `tools/store` writes entries or vendor folders, so their
  rules (stage, rename, never rewrite) hold in one place. `tidy-cache/` is
  the one folder of the store written by others, clang-tidy's scripts, as
  before; the store never reads it.
- The cap counts and trims only entries: a vendor folder goes when no live
  checkout pins it, and `tidy-cache/` by its owners' lists.
- Docker won't start a container whose `volume-subpath` folder is missing,
  so every run fills the checkout's pins before its first container that
  mounts them.
- A pass of a test program is a fact about its key, so it holds in every
  checkout: a program passed anywhere isn't run again on the same inputs.
- Trimming may remove an entry a checkout's tree names; the tree then
  builds it again, so a missing entry is only ever a miss.
- A target build is built from empty on a miss, so the kernel has no
  incremental builds: a change of its config builds it whole, once for
  every checkout.
