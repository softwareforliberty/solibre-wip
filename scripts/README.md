# scripts

The folder a script is in says when it runs; its name says what it does and
with which tool. Every script starts with a comment block that says what it
does, when it runs, how (run or sourced) and what starts it.

| Folder | When it runs | Started by |
|---|---|---|
| `lib/` | Whenever a script needs it: never on its own | The scripts and Makefile recipes that source or run it |
| `during-make/` | During a `make` goal: the build, the disk image, the boot, the docs | Makefile recipes (the name starts with the goal, or `any-`) |
| `image-build/` | When the dev image must be built, or its apt pins updated | The Makefile, `scripts/on-commit/gate.bash` and the instance; the pins by hand |
| `by-hand/` | Only when a person or an agent asks | A person or an agent |
| `on-commit/` | On every commit, as the vibes commit gate: `gate.bash`; `--all` at the end of each batch. `gate.bash` holds the order of the checks and the rules; its machinery and settings are in `lib/`, the rules' helpers in `1-rules/lib/`, and each other check in the folder of its phase: `2-format/`, `3-lint/`, `4-compile/`, `5-test/` | vibes' git hook, through `.vibes-entry-points` |
| `on-file-write/` | After each file an agent writes: `check-one-file.bash` | vibes' file-check hook |
| `on-audit/` | At the end of a vibe run, in the audit (`audit.bash`): the slow checks, the kernel build, the boot smoke test and the C mutation tests | vibes' audit; the smoke test also `make smoke` |
| `on-worktree-removal/` | As a gate copy or a worktree is removed: `remove-instance-and-views.bash` | vibes |
| top level | `fetch-release.sh`, which every vendor `get.sh` calls by this path (the vendor folders' names hash `get.sh`), and `instance`, the command scripts and recipes reach the checkout's instance through | The vendor fetches; the Makefile and the scripts |

vibes finds the scripts it runs through `.vibes-entry-points` at the
repository's root, which also names the folders that make up the gate
(`gate-tree`): a change to them re-proves every breach.
`by-hand/run-named-tests.bash` is the test-one job.

Each check of the gate but the rules is a function in a file of its
phase's folder, sourced by `gate.bash`, which runs them in order. A check
that names its inputs, an array of path patterns, runs through `on_change`
(`lib/run.bash`): on a commit that touches none of them, nor its own step
file, nor the gate's machinery and image (`GATE_INPUTS`), it prints
`skipped:` and opens no container. `--all`, `--only` and the audit run
every check.

The rules stay in `gate.bash` itself. vibes' rules-bite reads a change to
the gate's own file check by check and proves again only the breaches of
the rules it changes; a change to a `gate-tree` file in
`.vibes-entry-points` proves all 119 again.

## What a script prints about its run

Every script that runs, but for the vendor `get.sh` files, prints on stderr
the lines of `lib/script-log.sh`, so a person or an agent reading any log
can see which script ran, why, called by which, for how long, and how it
ended:

```
[2026-12-18 04:40:01] script start: scripts/on-commit/1-rules/lib/check-lines.sh: checks the lines of the files given against one boundary rule
    args (3): api-include src/a.c src/b.c | pid 812 | called by scripts/on-commit/gate.bash (pid 640)
  [2026-12-18 04:40:01] script start: scripts/lib/checkout-suffix.sh: prints the suffix that names a checkout's Docker images and volumes
  [2026-12-18 04:40:01] script end: scripts/lib/checkout-suffix.sh: exit 0 after 0 s: skipped: /os is a main checkout, which has no suffix
[2026-12-18 04:40:04] script end: scripts/on-commit/1-rules/lib/check-lines.sh: exit 1 after 3 s: lines of the files given match the rule api-include
```

A script called by another is indented two spaces more, in a step too: the
instance passes the caller into the container. The entry points (the jobs in
`.vibes-entry-points`: `gate`, `file-check`, `test-one`, `audit`, `cleanup`) also print where they
run: the checkout, its branch and commit, whether it is a gate copy, and
the change. `script note:` lines say what a script is doing: the sandbox
commands the instance runs, containers made or replaced, each per-file
check.

To write a script:

- Say what it does in one line of its header, `# Task: <what it does>`;
  the start line prints it.
- Just before its run begins, source `lib/script-log.sh` and call
  `script_log_start "$@"` (`--top` for an entry point).
- End early with `script_skip "<why there is nothing to do>"`, and fail
  with `script_fail "<why>" [<status>]`. An error function of its own that
  must keep its message calls `script_log_reason "<why>"` before it exits.
  A bash script that fails with no reason given ends with the last command
  that failed, its file and line.
- Never print a line of the form `==> <name> failed` for anything but a
  check of the gate: vibes reads it as a failed check.

`SCRIPT_LOG=off` prints nothing, for a value the Makefile looks up as it
reads itself. The vendor `get.sh` files print nothing of their own, as
changing one would fetch its package again: `fetch-release.sh`, which each
runs, prints the package, version and outcome.

## Pinned

`fetch-release.sh` stays where it is: every vendor package's `get.sh` calls
it by this path, and the store names a vendor folder by the hash of its
`get.sh`, so moving it would fetch and rebuild every vendor package again.
