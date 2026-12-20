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
  nothing, when the last full trim ended less than 10 minutes ago and left
  the store's entries at most 90% of the cap. Every full trim records when it
  ended and the size it left in the store's `last-trim` file. When that file
  is missing or can't be read, the trim runs. A trim without the option
  always runs.
- **R2:** The trim at the end of a run (`trim_store` in
  `scripts/on-commit/lib/run.bash`) passes `--unless-recent`. The audit's
  trim after the mutation tests, which may have built hundreds of programs,
  doesn't.

Why 10% of the cap: at the default 250 GB that is 25 GB, more than any run
other than a whole-tree build writes in ten minutes. The cap is a soft limit,
and the next full trim brings the store back under it.

## Out of scope

- Making the scan itself cheaper.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
