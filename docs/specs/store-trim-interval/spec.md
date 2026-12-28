# Spec: store-trim-interval

## Summary

Every run that uses the store's steps trims the store when it ends
(shared-store R34): a gate's tests, a `test-one` and the like. A trim scans
every entry's folder and its use stamp. That is 5 to 12 s on a quiet
machine, but 37 s after a single named test while an audit ran (2026-12-19).
Several runs in a few minutes each paid for a scan that the last one had
just done.

## Requirements

- **R1:** `python -m tools.store trim --unless-recent` does nothing, and says
  nothing, when the last full trim ended less than an hour ago and left
  the store's entries at most 90% of the cap. Every full trim records when it
  ended and the size it left in the store's `last-trim` file. When that file
  is missing or can't be read, the trim runs. A trim without the option
  always runs.
- **R2:** The trim at the end of a run (`trim_store` in
  `scripts/on-commit/lib/run.bash`) passes `--unless-recent`. The audit's
  trim after the mutation tests, which may have built hundreds of programs,
  doesn't.
- **R3:** A full trim that finds the store's entries over 90% of the cap,
  under it or not, removes them in order of last use, oldest first, until
  they are at most 80% of it, by shared-store R33's other rules.

Why 10% of the cap, and 20% left by a trim: a trim had left the store at
90% and the runs that followed grew it past that within minutes, so it sat
between 90% and the cap, where no trim stood in for the next, and every gate
scanned it (2026-12-28). A trim now leaves 50 GB at the default 250 GB, more
than the runs of an hour other than whole-tree builds write. The cap is a
soft limit, and the next full trim brings the store back under it.

## Out of scope

- Making the scan itself cheaper.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-28 | R1, R3 | A trim stands in for an hour, and one over 90% trims to 80% | The store sat between 90% and its cap, so every gate scanned it, 5 to 9 s (the user approved, 2026-12-28) |
