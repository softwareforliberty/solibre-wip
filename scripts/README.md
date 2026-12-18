# scripts

The folder a script is in says when it runs; its name says what it does and
with which tool. Every script starts with a comment block that says what it
does, when it runs, how (run or sourced) and what starts it.

| Folder | When it runs | Started by |
|---|---|---|
| `lib/` | Whenever a script needs it: never on its own | The scripts and Makefile recipes that source or run it |
| `during-make/` | During a `make` goal: the build, the disk image, the boot, the docs | Makefile recipes (the name starts with the goal, or `any-`) |
| `image-build/` | When the dev image must be built, or its apt pins updated | The Makefile, `scripts/check` and the instance; the pins by hand |
| `by-hand/` | Only when a person or an agent asks | A person or an agent |
| `on-audit/` | At the end of a vibe run, in the audit: the boot smoke test and the C mutation tests | `scripts/audit`; the smoke test also `make smoke` |
| top level | See below | vibes, by fixed name |

## Top level

These names are the ones vibes calls, so they stay here until vibes reads
the names from the project:

| Script | When it runs |
|---|---|
| `check` | The commit gate, on every commit; `--all` at the end of each batch |
| `check-file` | After each file an agent writes |
| `test-one` | When an agent or a person runs named tests while working |
| `audit` | At the end of a vibe run: the slow checks, the kernel build and the boot |
| `check-cleanup` | As a gate copy or a worktree is removed |

The other scripts at the top level are moving into folders that say when
they run: the commit gate's steps to `on-commit/`.

## Pinned

`fetch-release.sh` stays where it is: every vendor package's `get.sh` calls
it by this path, and the store names a vendor folder by the hash of its
`get.sh`, so moving it would fetch and rebuild every vendor package again.
