# Solibre: notes for agents

## Editing files

Change the checkout's files with the Edit and Write tools, never with a
script, `sed -i`, `perl -pi` or a heredoc in Bash. The file check that
formats and lints each file runs only on Edit and Write: a change made from
Bash skips it, and its finding waits for the commit gate, which costs a
refused gate and a second run. Of 1,232 such changes in one vibe, one
Makefile lint finding alone cost a refused gate (2026-12-22). For a C++
file the check formats it and starts clang-tidy in the background; its
findings come at your next write's check or at the quick checks.

## Before each commit

The commit gate refuses a commit for any finding. It runs its fastest
checks first and stops at the first refusal: a format or rule finding
refuses in about a minute and a half; clang-tidy lints the files you
changed and the nearest sources that include a header you changed, and
stops at its first finding; a test failure refuses 18 to 27 minutes in;
and a passing run takes up to 38 minutes (files-app, 2026-12-28), longer
while an audit holds the heavy slot. The audit lints every other source a
change reaches and builds the fuzz harnesses, which a commit leaves out.
On a vibe/ branch a commit runs only the quick checks (vibes' gate-light),
and the whole gate runs once each batch's last entry lands (vibes'
bin/full-gate); the audit covers the review rounds.

1. **Run the quick checks:** run `scripts/on-commit/gate.bash --only quick`
   from the checkout's root, after your last edit and before every commit,
   a retry after a refused gate included. In under a minute it runs
   format, the Python, Makefile, YAML and TOML linters, duplication,
   complexity, static analysis, the rules and whether every breach in
   `scripts/breaches/` still applies, over everything that differs from
   `HEAD`, staged or not. It also reports the clang-tidy findings of the
   C++ files you wrote, waiting up to five minutes for lints still running;
   it fails naming any that run longer, so run it again once they end. It
   lints again each source the gate's last C++ lint refused, until it
   lints clean: fix those even in files you never opened.
   vibes lets its builder run it, unlike `--static`.
2. **Fix what it reports** and run it again. Done when it passes; then
   commit.

Stage what you will commit before the last run, and leave nothing else
changed or untracked: when the commit's staged tree is the tree a passing
quick run saw, on the same `HEAD`, its gate skips those checks.

Run it only while no gate of this checkout runs: they share its build
folders. `--static` runs every check but the unit tests, clang-tidy over
every source a changed header reaches included: 5 to 30 minutes after a
widely included header changes.

## QEMU and Docker

Several checkouts of this repository run side by side, each with its own
QEMU and Docker instance, beside one shared instance.

- **Stop before you run:** run `make stop` before `make run`. It ends only
  this checkout's QEMU, so the window left open is the latest build's. Stop
  QEMU with nothing wider, such as `pkill qemu` or `killall`.
- **Remove only this checkout's instance:** `make clean` removes it. In a
  linked worktree, run
  `scripts/on-worktree-removal/remove-instance-and-views.bash` before
  `git worktree remove`. `make prune-checkouts DRY_RUN=1` lists the
  instances of checkouts that are gone; run it without `DRY_RUN` to remove
  them.
- **Leave the rest alone:** never remove the shared instance,
  `softwareforliberty-solibre-os-shared`, or another checkout's, and never
  run `docker system prune`, `docker volume prune` or `docker image prune`.

## Spelling

Write American spelling, such as color, gray, center, behavior and
license, in code, docs, UI text and commit messages. Vendor sources keep
their own.

## Ideas for later

Write an idea for later to `.vibes/ideas/<name>.md`, which git ignores,
never to `docs/`, a spec or a commit.

## Mutation tests

Run `scripts/by-hand/run-mutation-tests.sh` only when the user asks for
mutation tests by name: it takes hours. Nothing else runs them, and a vibe
finishes without them.
