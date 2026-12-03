# 4. Built things are shared by key, never copied per checkout

Status: superseded by 0006

Each checkout kept its own copies of the same compiled objects, test
programs and vendor sources, and filled a 926 GB disk. So every built thing
whose inputs can be named lives once in one store all checkouts share,
under the SHA-256 of those inputs, written once to a stage folder and put in
place by a rename, never changed; vendor sources live in one volume per
pin. This holds for the OS's own builds as well as the tests': each
vendor package's target build is one entry, and each object of our own
sources one more. A checkout keeps only references into the store and
what it assembles from the entries: its bundle folders, edition and
images.

## Considered options

- **ccache with hard links** into each checkout's tree: the compiler writes
  its output in place (`O_TRUNC`), so a later compile through a link would
  rewrite the shared copy, and make would read the cache's times.
- **A store keyed by the object's content:** every checkout must compile
  (or hit a cache) before it knows the key, so nothing is saved but disk.
- **One vendor folder per pin inside the store,** mounted by subpath: needs
  a newer Docker than the project assumes, where a volume per pin mounts
  exactly as the sources are mounted today.

## Consequences

- Nothing but `tools/store` writes in the store, so its rules (stage,
  rename, never rewrite) hold in one place.
- A pass of a test program is a fact about its key, so it holds in every
  checkout: a program passed anywhere isn't run again on the same inputs.
- Trimming may remove an entry a checkout's tree names; the tree then
  builds it again, so a missing entry is only ever a miss.
- A target build is built from empty on a miss, so the kernel has no
  incremental builds: a change of its config builds it whole, once for
  every checkout.
