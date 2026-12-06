# Measurements: fuzz memory

Taken at commit `d2628d99` (`d2628d9974e3`), 2026-12-06, in the audit's own
run, on a store with no fuzz corpora and no pass records beforehand.

## First audit (explores every harness)

The audit's `fuzz` check passed in 1002 s, building the harnesses included.
Every one of the 16 harnesses was explored for 60 s (no pass record existed, so
all 16 shared the default budget: `max(60, 600 / 16)` is 60 s each), e.g.
`fuzz_devices_from_core: fuzzed 60 s, 58 inputs, 55 new` and
`fuzz_manifest: fuzzed 60 s, 821 inputs, 815 new`. No line ended `over 16
MiB`. The rest of that audit was stopped on the main agent's decision, since
its other checks measure nothing here.

## Second audit, nothing changed (Q1)

The `build` check and the `fuzz` check were run again, as `scripts/audit`'s
`main` runs them, in a fresh audit worktree at the same commit. All 16
harnesses printed `replayed <n> inputs, unchanged since it passed at
d2628d9974e3`, with the same input counts as the first audit's. `build` took
16 s and `fuzz` took 17 s, against the 120 s Q1 allows. The 17 s holds the
make step that links each harness (found already built) as well as the
replays, so the replays alone are under that.

## Fuzz corpus sizes after the merges (Q2)

`du -sb` of each harness's version folder in the store (bytes, as the
version folder holds them), against the 16 MiB (16,777,216 byte) cap:

| Harness | Bytes |
| --- | --- |
| fuzz_client_message | 140,253 |
| fuzz_text_layout | 81,359 |
| fuzz_manifest | 67,271 |
| fuzz_parse | 63,575 |
| fuzz_kdl_round_trip | 47,985 |
| fuzz_app_from_app | 19,418 |
| fuzz_app_from_worker | 5,652 |
| fuzz_worker_from_worker | 5,578 |
| fuzz_worker_from_core | 4,380 |
| fuzz_processes_from_core | 2,556 |
| fuzz_icon | 2,358 |
| fuzz_devices_open_path | 1,632 |
| fuzz_property_values | 1,359 |
| fuzz_devices_from_core | 1,313 |
| fuzz_processes_from_helper | 1,112 |
| fuzz_devices_from_helper | 1,109 |
| all of `fuzz-corpus/` | 447,583 |

The largest is under 1% of the cap, so no corpus was minimised.
