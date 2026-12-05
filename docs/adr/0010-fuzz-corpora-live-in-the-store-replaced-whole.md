# 10. Fuzz corpora live in the store, replaced whole on each merge

Extends 0006 and 0009.

Each audit fuzzed from the seed corpora and threw away what it found, so no
run built on another. Each harness now has a fuzz corpus in the store,
`fuzz-corpus/<harness>/`, that every audit starts from and merges its new
inputs into. Unlike everything else 0006 and 0009 put in the store, a fuzz
corpus changes: on each merge `tools/store`, the only writer, publishes the
merged corpus as a new folder, `fuzz-corpus/.versions/<harness>.<id>/`,
and moves the link `fuzz-corpus/<harness>` to it by one rename, under a
lock per harness, so a reader sees one whole corpus and a merge builds on
the one before it. A superseded folder stays an hour, for readers that
resolved the link before the move. Fuzz corpora aren't entries: the cap, the trim and the store's
sizes don't count them, nothing removes them, and a 16 MiB cap on each,
kept by minimising, bounds them.

## Considered options

- **A corpus per build key, written once as an entry:** a changed parser
  would start from its seeds again, losing old inputs that still exercise
  the new code, and the trim could drop a corpus any day.
- **A corpus per checkout, in its work volume:** a new checkout or child
  worktree would start from nothing, and each checkout would search the
  same space again.
- **Committing the inputs back to the seed corpora:** grows the
  repository with every audit and needs a person to review each change.

## Consequences

- `fuzz-corpus/` is the one folder of the store that `tools/store` changes
  after publishing: each version is still staged, renamed into place and
  never rewritten, but the link to the current one moves.
- Every checkout shares one corpus per harness name, whatever its code, so
  an input another branch found can fail a harness here; that is a real
  find by this harness's own rules.
- A harness no checkout defines any more keeps its corpus until someone
  removes it by hand.
