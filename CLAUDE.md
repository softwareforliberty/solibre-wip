# Solibre: notes for agents

## Editing files

Change the checkout's files with the Edit and Write tools, never with a
script, `sed -i`, `perl -pi` or a heredoc in Bash. The file check that formats and lints each
file runs only on Edit and Write: a change made from Bash skips it, and its
finding waits for the commit gate, which costs a refused gate and a second
run, 3 to 12 minutes. Of 1,232 such changes in one vibe, one Makefile lint
finding alone cost a refused gate (2026-12-22).

## Before each commit

The commit gate refuses a commit for any finding, and each refusal costs a
full run, 3 to 12 minutes, longer while an audit holds the heavy slot.
Most findings are in checks a static run finds in under two minutes.

1. **Run the quick checks:** run `scripts/on-commit/gate.bash --only quick`
   from the checkout's root, after your last edit and before every commit,
   a retry after a refused gate included. In seconds it runs format,
   duplication, complexity, the rules and whether every breach in
   `scripts/breaches/` still applies, over everything that differs from
   `HEAD`, staged or not. vibes lets its builder run it, unlike `--static`.
   The file check has already run clang-tidy on each C++ file you wrote.
2. **Fix what it reports** and run it again. Done when it passes; then
   commit.

Run it only while no gate of this checkout runs: they share its build
folders. `--static` runs every check but the unit tests, clang-tidy over
every source a changed header reaches included: 5 to 30 minutes after a
widely included header changes.

## Mutation tests

Run `scripts/by-hand/run-mutation-tests.sh` only when the user asks for
mutation tests by name: it takes hours. Nothing else runs them, and a vibe
finishes without them.
