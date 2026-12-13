# 13. clang-tidy's clean results key on the store's unit records

Extends 0012.

A clean result in `tidy-cache/` is keyed on a source's inputs key: the
hash of the root key of its preprocessing command's unit-record chain
(0012) and the digest of the inputs the walk matched or the trace
recorded. The root key covers the command, the working folder, the root
and the image's id. The digest covers the content of what that
preprocessing read or looked for inside the checkout. The key never
depends on where in the chain the matching record sits. The
source's path, arguments, any `--config` file, clang-tidy's version and
`--dump-config` go in beside it. `scripts/tidy-cached.sh` asks
`python -m tools.store inputs` for the key, and falls back to a key over
the preprocessed text when no record can be made. Every run reads the
cache, full runs included (the user's decision, lint-test-caches).

## Considered options

- **Sizes and times of the files the line markers name** (gate-speed R2):
  a gate copy, a worktree or a regenerated header changes times without
  changing content, so the sources are preprocessed again; and a header
  added where none was found goes unseen.
- **Content hashes of those files:** still blind to a header added where
  the preprocessing looked and found none.
- **Clean results as store entries:** 0006 keeps `tidy-cache/` outside
  the entries, collected by owner lists.

## Consequences

- A unit-record miss traces the preprocessing, several times slower than
  `-E` alone, once for each state of a source's inputs.
- A change to the image misses every clean result once.
- The store's trim may remove a unit record. The next lint traces again
  and records at the chain's first free place, which may be where another
  state's record was. That is safe because the key holds the digest, not
  the place. The re-traced inputs give the old clean result's key only
  when their content is the same, so a changed tree is linted again.
