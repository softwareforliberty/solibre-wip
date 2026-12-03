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


## F3: Subpath mounts (entry 52), 2026-12-03, Docker 29.9.3

Run by hand with a scratch volume `myfoss-os-run-f3-p<pid>$S` (removed after), image `alpine:3`. All of F3 holds.

- (a) `--mount type=volume,src=V,dst=/m,volume-subpath=vendor/org.kernel.linux@6.1.2-0123456789ab,readonly`: `cat /m/f` printed `hello`; `echo w > /m/g` failed with `can't create /m/g: Read-only file system`.
- (b) A writable mount of `tidy-cache`: a write of `/t/r` was read back from the volume (`rec`).
- (c) 24 read-only mounts (23 `pkg<i>@1-0123456789ab` plus the kernel folder) started: all 24 present (`ls -d /m*` printed 26: it also counts /media and /mnt). Timed twice each: one mount 0 s and 0 s, 24 mounts 0 s and 1 s (whole seconds).
- (d) A missing folder: `docker: Error response from daemon: cannot access path /var/lib/docker/volumes/<volume>/_data/vendor/nope: lstat ...: no such file or directory`, exit 127.
- (e) `docker inspect` of a running container with the 24 mounts: `{{len .HostConfig.Mounts}}` is 24, and each has `.Source` the volume's name and `.VolumeOptions.Subpath` the folder (`vendor/pkg1@1-0123456789ab`, ...), `.ReadOnly` true.

## One volume: vendor folders and the tidy cache (entries 56 and 57), 2026-12-03

- **`make vendor`, first fill into the store.** The first real run of `scripts/fill-vendor.sh` (started by the gate's `vendor_ready` through `scripts/test-one`) filled the 23 folders from empty: from 08:01:31 (first folder renamed in) to 08:04:25 (last) is 2 min 54 s of downloads and extraction, against 3 min 19 s for the 23 volumes by pin of batch 2.
- **`make vendor` second run:** 1.46 s in all (`time make vendor`: the floor, the image builder's no-op and one offline container; no second container, nothing downloaded or written, R11 and R47).
- **Size of `vendor/` in the store:** 4,463,172 KB (4.26 GB) for the 23 folders, once for every checkout (the base kept about 4.3 GB a checkout).
- **Pristine and read-only:** one container with the 23 folders mounted by `vendor-folders.sh --mounts`: `python -m tools.vendortree check vendor/*/*/src` exit 0, and `touch vendor/kernel/org.kernel.linux/src/x` fails with `Read-only file system`.
- **Tidy cache:** one container copied each file of `myfoss-os-tidy-cache` (read-only) that `tidy-cache/` lacked into it: 983 files, 33 MB on both sides, none missing after. The old volume stays for `scripts/migrate-store`.

## Target builds and our bundles (entries 33 to 39), 2026-12-03

By hand, `make build` in this worktree's work volume, against the store the gate had warmed:

- **First `make build` with every target build and every bundle object keyed:** 20 `store build` runs (kernel, kernel-headers, musl, toolchain, libc++, bash, toybox, FreeType, HarfBuzz, libevdev, xkbcommon, mtdev, libinput, libunibreak, SheenBidi, xkeyboard-config, four font bundles), about 8 minutes in all; `build/bzImage` kept its time, as its bytes were the same (R45).
- **Second `make build`, nothing changed:** 3.2 s, no `store` command run, no file under `build/` rewritten (`build/solibre.img` kept its time).
- **One line added to `config/kernel.config`:** `make build` ran `store build --name kernel` and no other: 4 min 12 s (the whole kernel from an empty build tree, R44).
- **That line removed again:** 4.2 s, the first entry hit (`store build --name kernel` ran, built nothing).

## F1: an overlay volume (entry 41), 2026-12-03, Docker Desktop

By hand, with scratch volumes `myfoss-os-build-obj-f1lower-p<pid>$S` (the lower), `myfoss-os-run-f1-p<pid>$S` (the run volume) and `myfoss-os-tree-f1-p<pid>$S` (the tree volume), image `myfoss-os-dev$S`, all removed after. F1 holds.

- The lower held `a` ("old"); the run volume got `upper/` and `work/` from one container.
- `docker volume create --driver local --opt type=overlay --opt device=overlay --opt o=lowerdir=<lower Mountpoint>,upperdir=<run Mountpoint>/upper,workdir=<run Mountpoint>/work <tree>`, the Mountpoints from `docker volume inspect -f '{{.Mountpoint}}'` (`/var/lib/docker/volumes/<name>/_data`).
- A plain container (no added capability) mounting the tree volume read `a` as `old`, wrote `b` and changed `a`, and listed `a b`.
- Afterwards the lower still held only `a` = `old`; the run volume's `upper/` held `a` = `changed` and `b` = `new`.

## Gate copies on a tree volume (entry 43), 2026-12-03

By hand, during the commit's own gate (a real copy):

- The checkout's work volume `myfoss-os-build-obj-desktop-environment-307b33` was unchanged across 21,758 paths, comparing names, sizes and mtimes (not contents), before and after the gate.
- The copy's run volume peaked at 1,316 KB (12 samples, one every 20 s), against Q5's 50 MB limit.
- The run and tree volumes were gone after the gate.

## A new worktree on a warm store (entries 32 and 40, Q2, Q4, Q8), 2026-12-03

A scratch worktree `.vibes/shared-store/check-all` of `13a286a8` (suffix `-check-all-43d796`, its own empty work volume), with the store `myfoss-os-store` warm from this checkout's earlier gate runs and `make build`. Entries counted by a read-only container: the folders `objects`, `builds` and `programs`, two levels down.

| Store, at | `objects` | `builds` | `programs` | `records` | Size |
| --- | --- | --- | --- | --- | --- |
| Before the worktree's first run | 1,399 | 27 | 566 | 4,801 | 24.66 GB |
| After its `scripts/check --all` | 1,399 | 27 | 566 | 5,290 | 24.93 GB |
| After its `make build` | 1,399 | 27 | 566 | 5,290 | 24.93 GB |

- **`check-all --tree` (its first run in the worktree, which is also the run's final check-all):** `scripts/check --all` took 3,560 s (13:17 to 14:16) and ended `PASSED 9c52bceb9d105dc38791d8d40c59500aab940208`. The store gained no object, build or program entry: every compile and native build was a hit (Q2 holds). The 489 new `records` are the tests' pass records of this tree's own key, not objects.
- **Q4:** the store's 1,399 object entries are no more than the 1,568 distinct unit keys of that run (3,394 key files under `build/obj/tests/`), and this second checkout's `scripts/check --all` added no entry. Q4 holds.
- **Entry 40, `make build` in the worktree (Q8):** 31 s, `exit 0`. It ran 20 `store build` commands (the same 20 as the first build) and several `store compile` and `store link` commands; each hit, and the store's counts did not change. No target build was built and no object compiled. Q8 holds.
- The work volume after both runs, read-only: 189,652 KB in 12,467 files.
- `scripts/check-cleanup` ran in `remove-worktree` (2 s); the worktree is gone.

## Q1: the test objects in the work volume (entry 51), 2026-12-03

After the `scripts/check --all` above, `build/obj/tests/` in the new worktree's work volume (`du -sk`): 50,908 KB (49.7 MB), against Q1's 100 MB. Q1 holds. (`gate` and `gate-cov` hold key files, dependency files and links; the objects are in the store.)

## Q3: the gate's time (entry 51)

Not measured as the spec words it. Three warm runs with nothing changed, in a gate copy, need a builder to run `scripts/check` bare, which the vibes hook refuses, and the base, `7eeeb30f`, has been left behind by the branch. What `.vibes/commit-gate/runs.log` recorded, which are full copy runs with changes in them, not a warm run of nothing:

| Where | Passed copy-full runs | Time |
| --- | --- | --- |
| Base, `vibe/desktop`, 2026-12-02 15:10 | 1 | 2,496 s |
| `shared-store`, 2026-12-03 07:26 to 12:50 | 4 (batches 4, 4b+5, 6+7, 8+9) | 1,220 s, 1,253 s, 1,558 s, 1,487 s (median 1,370 s) |

Each run of the branch took less than the base's one run, but the evidence is indirect: Q3's median of three warm runs is still open for the main agent.

### Q3: three warm gate copy runs with nothing changed

Made by `.vibes/shared-store/q3-measure.sh`, which copies the vibes gate's copy mode.

| Commit | Runs | Median | Limit (+10% of base) | Result |
| --- | --- | --- | --- | --- |
| Base `7eeeb30f` | 212 s, 206 s, 204 s | 206 s | 227 s | the base |
| First head `5261e1b3` | 1,036 s, 1,053 s, 1,083 s | 1,053 s | 227 s | failed |
| Fixed head `547fb549` | 224 s, 221 s, 213 s | 221 s | 227 s | met |

- **First head:** the build image's id changed on every build, from BuildKit's provenance attestation, so no pass record matched and every run did the tests again. The diagnosis is in `.vibes/shared-store/debug-q3-tests/diagnosis.md`. `3b07d3eb` and `547fb549` fixed it.
- **Fixed head:** the tests step took 14 s per run, against about 850 s before. Run 1 failed on a flake in `tests/scripts/audit.bats` (the fake docker's log lines interleaved; fixed in `06d306d0`); runs 2 and 3 passed. The median holds without the failed run: the two passing runs, 221 s and 213 s, are both within the limit of 227 s.
- **Margin:** 221 s against 227 s, 2.7%. The time over the base is mainly shell tests and C++ lint, from the checks this task added.
- Logs: `.vibes/shared-store/q3-base.log*` and `q3-head2.log*`.

## The migrate-store listing (entry 51)

`scripts/migrate-store` with no option (the listing only, nothing removed): 90 volumes, 20.79 GB, in `.vibes/shared-store/migrate-list.txt`.
