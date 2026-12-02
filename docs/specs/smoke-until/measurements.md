# Measurements: smoke-until

## `tests/scripts/smoke_test.bats`, whole file (Q1)

| When | Tests | Stop points | Time | How |
| --- | --- | --- | --- | --- |
| 2026-11-24 | 174 | none | 16.5 min | run alone |
| 2026-11-30 | 221 | none | 47 and 70 min | run alone, two runs (from the vibe 6 timing notes) |
| 2026-12-02 | 229 | 149 tests | 31.5 min | `time scripts/test-one tests/scripts/smoke_test.bats`, with a commit gate running alongside |
| 2026-12-02 | 232 | 149 tests | 26 min (1,554 s) | `scripts/test-one tests/scripts/smoke_test.bats`, warm and alone, all passed |

The first 2026-12-02 run isn't warm and alone, as Q1 asks: a gate ran at
the same time. The second is, and replaces it as the file's time.

## Which tests have a stop point (R7)

Of the 229 tests, 134 got `<boot>:<row>`, `<boot>` or `uefi` from the
rows and log checks they assert; the 15 that check a wrong reply through
`wrong_reply_fails_only_after` run the first boot alone; 7 are this
spec's own. The rest run everything: 48 check the fake's records rather
than a row, 6 run no smoke test, and the others check rows of more than
one boot, a row named in more than one boot, or that something is absent.
Four tests first given a row then failed, as they check what later rows
do, and were given their boot alone instead.
