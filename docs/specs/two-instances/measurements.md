# two-instances: measurements

Measured on 2026-12-05, Docker Desktop on macOS (Apple silicon), Docker
29.9.3, on the task's head `bbfc7933` unless a row says otherwise. Raw logs
are kept in the run's `.vibes/two-instances/` folder, which git ignores.

## Q1: no container or volume is created

`scripts/check --all` through vibes' `check-all`, in
`.vibes/two-instances/check-all` (a child worktree, R13), with the shared
instance up and only this checkout's instance, at `3206d703`:

| | |
| --- | --- |
| Result | PASSED, 4,332 s |
| Containers of the project after | 2: `softwareforliberty-solibre-os-shared` and `softwareforliberty-solibre-os-better-infra-ef764d` |
| Volumes of the project after | 2: `softwareforliberty-solibre-os-store` and `softwareforliberty-solibre-os-better-infra-ef764d` |
| `docker events` | 41 events in the first 7 s of the live stream, then the stream delivered nothing for the rest of the run (it stalled in both runs); the daemon's replay of 09:24:55 to 10:33:57 (`--since`, `--until`) holds 83 `exec_create`, 83 `exec_start` and 90 `exec_die` events and no other action |

Neither the live stream nor the replay covers 09:21:53 to 09:24:55, so the
events over that window are not shown; the container and volume counts after
the run are exact. The audit half of Q1 is taken from the review phase's audit
run, not from this batch.

Review round 1 (spec-reviewer 1): the replay above is not the whole run. The
daemon keeps only its last 256 events, and the replay holds exactly 256, so it
starts three minutes after the run did; the stalled live stream covers 7
seconds. Q1's "no creation event" is therefore shown for part of the run only,
and for the audit half not yet. Before Q1 is closed, the next `check --all`
and the audit each run, from before they start until they end, a stream that
the daemon filters, so that it carries almost nothing and no buffer or slow
reader matters:

```text
docker events --filter type=container --filter type=volume \
  --filter event=create --filter event=destroy
```

and record the `.Created` of the two containers and the `CreatedAt` of the two
volumes before and after. That is a measurement over a whole run, which a
builder cannot take from a commit; it is left to the main agent.

## Q2 and R9, R10 (a scratch clone)

A scratch clone of this repository whose `master` is the task's head
(`bbfc7933`), two linked worktrees, the clone deleted after.

| | Measured | Limit |
| --- | --- | --- |
| Seed tree of `bbfc7933` (`du -sm /store/seed/<commit>`) | 162 MB | none |
| First worktree: `make build` builds and publishes the seed tree offline in the shared instance, then runs its own build | seed published, volume label `org.solibre.seed=bbfc7933…` | R9 |
| Creating the second worktree's instance (`scripts/instance ensure`): Docker's disk, by `Docker.raw`'s allocated blocks | +424 blocks of 512 bytes (about 217 KB); `docker system df` shows its container and volume at 41 B | 50 MB |
| Its first `make build` on the seed's commit: work volume | 48.13 MB (`docker system df -v`), in 15 s | 500 MB |

Other projects' containers ran on the same Docker, so the first figure is
noisy but only upward.

R10, on the second worktree:

- `make build` printed no compile line (no `CC`, `CXX`, `LD`, `HOSTCC`, `AR`)
  and the store's `objects`, `builds`, `programs` and `records` folders held
  255, 24, 231 and 256 entries before and after.
- `scripts/check --all` passed in 3,067 s, the first run on the instance, with
  the same four counts and no compile line.
- A gate copy's first `scripts/check` (`VIBES_GATE_CHECKOUT` naming the
  worktree) passed with the same four counts and no compile line.
- `display-worker/sys/unicode.cc` includes libunibreak and SheenBidi; its
  `unicode.key` has the same SHA-256 in the seed
  (`6e69f22e031671007b651782a2c963a5dbe57a1ae5960c8d44fba09edb81160e`) and in
  the worktree, and so has the same unit's key in `tests/gate/demo-render.objs`
  (`8151f925…`).
- `amd64/6b984da61b98/` keeps `usr/bin/su` as `-rwsr-xr-x 0:0`,
  `usr/bin/chage` as `-rwxr-sr-x 0:42`, and `usr/bin/perl` and
  `usr/bin/perl5.38.2` as one file (link count 2, inode 775139).

After: `make clean` in both worktrees, `scripts/instance prune-seeds` (the seed
went; `make prune-checkouts` was not run, as the scratch clone knows none of
this repository's other worktrees), and the clone deleted. The shared instance
and this checkout's instance run the same image, `6b984da61b98`.

## Smoke test shards (R49)

`tests/scripts/smoke_test.bats`, 236 tests:

| | Wall time |
| --- | --- |
| One slot (`scripts/check --all` at `3206d703`) | 3,260 s |
| Six shards (`scripts/check --all` at `bbfc7933`) | 486 to 638 s each, 1,083 s from the first to the last |
| The whole `scripts/check --all` | 4,332 s, then 3,067 s |

## Q3 and Q4

Not measured in this batch: Q3 (three warm no-change gate-copy runs against
the 167 to 180 s baseline) is measured at the end of the review phase, after
its last fix, and Q4 (the audit's wall time against 2,276 s) is taken from the
review phase's audit run.
