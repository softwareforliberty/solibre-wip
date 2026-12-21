# Solibre: notes for agents

## Before each commit

The commit gate is the first check that runs clang-tidy and the
duplication check: the file check on each file you write runs neither. A
finding there costs a refused gate and a second run, 2 to 12 minutes, and
longer while an audit holds the heavy slot. Run both checks below yourself
first; each takes seconds to about a minute.

1. **Lint the changed C++:** run
   `scripts/by-hand/run-clang-tidy-on-files.sh` from the checkout's root,
   with no arguments. It lints the C++ files changed since `HEAD`, as the
   gate's `c++ lint` does; `README.md` says how.
2. **Check duplication:** run
   `scripts/on-commit/gate.bash --only duplication`.
3. **Fix what they report** and run them again. Done when both pass; then
   commit.

Run them only while no gate of this checkout runs: they share its build
folders.

## Mutation tests

Run `scripts/by-hand/run-mutation-tests.sh` only when the user asks for
mutation tests by name: it takes hours. Nothing else runs them, and a vibe
finishes without them.
