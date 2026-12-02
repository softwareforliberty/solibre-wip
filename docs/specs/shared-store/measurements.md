# Measurements: shared-store

Measured on the `desktop-environment` checkout (suffix
`-desktop-environment-307b33`), 2026-12-02, with read-only mounts of the
checkout's work volume (`docker run --rm -v <volume>:/o:ro <image> du -sk`).
The sizes of the spec's Survey come from here.

## Survey sizes (entry 1)

Work volume `myfoss-os-build-obj-desktop-environment-307b33`: 58.8 GB
(Docker reports 60.04 GB).

| Thing | Size |
| --- | --- |
| `tests/gate` | 19.5 GB |
| `tests/gate-cov` | 16.9 GB |
| `tests/one-3878714163` | 16.7 GB |
| `tests/references` | 1.4 GB |
| `tests/fuzz-seeds` | 82 MB |
| `tests/mull-*`, `mull-passed-*`, `mull-report-*` | none on this Docker |
| `references-new`, `fuzz-seeds-new` | 37 MB, 0.5 MB |
| Native build folders (six) | 41 MB (`libcxx-native` 27 MB) |
| Target builds of vendor packages | 1.2 GB (`kernel` 1.1 GB, `kernel-headers` 24 MB, `libcxx` 27 MB) |
| Builds of our bundles and `fuzz` | 28 MB (`fuzz` 13 MB, `config` 3 MB, `display-worker` 2 MB, `init` 2 MB) |
| What our bundles assemble (`bundles`, `edition`, `editions`, `boot`, `include`, `protogen`, `settings`, `digests`, `stamps`, `icons`) | 92 MB |
| `build/` (host) | 683 MB (`solibre.img` 640 MB, `bzImage` 15 MB, `cppcheck` 11 MB) |
| `build/coverage/shell-parts`, `mutants/` | not present |
| Volume `myfoss-os-ccache` | 5.3 GB |
| Volume `myfoss-os-tidy-cache` | 33 MB |
| This checkout's 23 vendor volumes | about 3.9 GB (`kernel` 1.65 GB, `libcxx` 1.6 GB) |
| Docker's build cache | 44 GB, 19 GB reclaimable |

Docker's whole disk at the time: 227 GB of local volumes, 99% of it
reclaimable, in 221 volumes.

## Q3: the base's gate time (entry 1)

The builder could not run three warm full gate runs at `7eeeb30f`: the
vibes hook refuses a bare `scripts/check` from a builder ("run only the
ones you're changing"), and the task forbids a new worktree for a gate copy.
What the commit gate itself recorded at the base, in
`.vibes/commit-gate/runs.log`:

| When | Branch | Mode | Time |
| --- | --- | --- | --- |
| 2026-12-02 12:30 | `vibe/desktop` | copy, static | 123 s |
| 2026-12-02 15:10 | `vibe/desktop` | copy, full | 2,496 s |
| 2026-12-02 18:00 | `shared-store` | copy, static (the spec's documents) | 108 s |

The three warm full runs, whose median Q3 needs, are left to the main
agent (a gate copy of `7eeeb30f`, run by vibes, not by a builder).

## Vendor volumes by pin (entry 14)

`make vendor` in this checkout, on 2026-12-02, with none of the new
volumes yet: 3 min 19 s, one fill container. It downloaded all 23
packages' sources (the 22 of the survey and `dev.kdl.spec`) into 23 new
volumes `myfoss-os-vendor-<group>-<pkg>-<VERSION>-<hash>`, about 4.3 GB
in all (the kernel 1.65 GB, LLVM 1.60 GB, toybox 214 MB). A second
`make vendor` right after took 1.7 s: no fill container, nothing
downloaded, nothing written (R11).
