# Solibre

Solibre is an operating system built on the Linux kernel, with a userland designed for
everyday people.

## Building and running

**Prerequisites (host):** Docker, QEMU (`brew install qemu`), Bash 4.4 or
later (`brew install bash`; macOS ships 3.2).

```sh
make run
```

That command builds the build image, fetches vendor sources, compiles the
kernel, the initramfs, the edition image and the disk image inside Docker, and
boots `build/solibre.img` under UEFI (OVMF, systemd-boot) in a native QEMU
window. Kernel messages also stream to the terminal over serial.
The window shows the desktop over its plain background: a menu bar along the
top, whose first menu, `Solibre`, has About, and whose next shows the focused
app's menus, and a dock along the bottom with a tile for Files, for
Spreadsheet, for System Settings, for Text Editor and for Toolkit Demo. To switch to dark mode, click
System Settings' tile and the `Dark mode` switch in its window (or Tab to it
and press Space): the whole system changes at once, and the choice is kept, so
the next `make run` starts dark, until `make build` replaces the image. Click a
tile to start the app, or to bring it back; a blue tile runs, a green one is
the focused app. Files manages your folders. To open a text file, double click
it in Files (or select it and press Super+O): Text Editor starts if it is not
running and shows the file in a window. Type to edit; Super+S saves it,
Super+Shift+S asks for a name, Super+O opens another file, Super+N starts a new
document and Super+Z undoes and Super+Shift+Z redoes (the `File` menu has New,
Open, Save and Save As). Text Editor
keeps the file's line endings, and a file that is not UTF-8 text is not opened.
To open a CSV file, double click it in Files: Spreadsheet starts if it is not
running and shows its cells in a grid of 1,000 rows and 26 columns. Click a
cell, or move with the arrow keys, and type: Enter ends the entry and moves
down, Escape drops it, and a text starting with `=` is a formula, such as
`=SUM(A1:A3)`, which shows its value and follows the cells it reads. Super+S
saves the file (Super+Shift+S asks for a name), and Super+Z undoes.
Toolkit Demo has a title bar with
a close button, a heading, a paragraph, two fields, a button that counts
clicks, a button that freezes it for 10 seconds (its window is then marked not
responding but still works), a progress bar and a list of 1,000 rows. An app
keeps running when its last window closes, and quits from its app menu or with
Super+Q. On a Mac, Command is Super, and it reaches Solibre only once the
pointer is in QEMU's window or has clicked in it; before that, Cmd+Q asks to
quit QEMU. You can resize windows. The cursor follows the host pointer, which
QEMU hides while the window is focused, and you get a Bash prompt on the serial
terminal as
the administrator (uid 0), with the toybox commands. On the serial terminal
Ctrl-C interrupts the running command, and Ctrl-A then X quits QEMU (closing the
window does too); `poweroff`, `reboot` and `halt` work in it. If the display
keeps failing, init gives up on it and the window falls back to a text shell on
tty1.
The guest display defaults to 2560x1600, sized for a 2x Retina screen, and the
image ships `display scale=2` for it
(`/library/settings/machine/org.solibre.display/display.kdl`). On other screens,
pick another size with `make run QEMU_RES=1920x1200`; a different `QEMU_RES`
needs a matching `scale` in that file.

| Command | Description |
|---|---|
| `make run` | Build in Docker, boot `build/solibre.img` under UEFI in a QEMU window |
| `make run-direct` | Build, boot the kernel and initramfs directly, for kernel work |
| `make build` | Build only; `build/bzImage`, `build/initramfs.cpio` and `build/solibre.img` land in `build/` |
| `make smoke-test` | Build, boot fresh scratch copies of the image headless (UEFI with a typed Bash session and the display's steps, UEFI again at 2560x1600 for the frame times and the demo's, the desktop's and Files' rows, then direct), and check the logs; `UPDATE_REFERENCES=1 make smoke-test` rewrites its reference images from the screen |
| `make update-references` | Rewrite the display's offline reference images and the smoke test's boxes (the scene's, the demo's, the desktop's and Files') from the renderer as it is now |
| `make update-fuzz-seeds` | Rewrite the harnesses' seed corpora for the generated decoders from the codecs' test, one real message per id |
| `make docs` | Build the API pages of each bundle that has a `docs/Doxyfile` into `build/docs/<bundle-id>/html/`; it fails on a public declaration with no doc comment |
| `make vendor` | Fetch the vendor sources the store lacks, one folder per pin (nothing is fetched when another checkout already has them) |
| `make shell` | Interactive shell, a sandboxed step in this checkout's instance, vendor sources mounted read-only |
| `make docker-build` | Rebuild the build image, when its inputs changed |
| `make stop` | End this checkout's QEMU (the one booted from its `build/solibre.img`), and no other checkout's |
| `make prune-checkouts` | Remove the instances (container and volume) of worktrees that no longer exist, the seed trees no instance uses, the images no instance runs, the vendor folders no checkout pins and the scratch folders killed runs left in `$TMPDIR`, and report what it doesn't know, the throwaway worktrees left and the store's size; `DRY_RUN=1` only lists |
| `make trim-store` | Trim the store to its cap now, oldest use first (it skips pass records and removes those unused for 14 days), and print its size; `SOLIBRE_STORE_CAP_GB` sets the cap |
| `make clean` | Remove `build/` and this checkout's instance, its container and work volume; in a child worktree, empty its folder in the parent's work volume |
| `make distclean` | What `clean` removes, and never the store, which every checkout shares |

Builds are incremental. A `make build` with nothing changed runs only the
kernel's own up-to-date check and compares a few small generated files; an
edit recompiles the objects that depend on it, and the initramfs, the UKI and
the disk image are rebuilt only if their content changes. The commit gate, the
audit and `scripts/by-hand/run-named-tests.bash` keep the test programs' objects in the store, each
compiled once for every checkout, as the kernel and the libraries are, so they
recompile only what no checkout has compiled; a checkout's own work volume
holds small key files and links to the store's entries.

## The commit gate

`scripts/on-commit/gate.bash` runs before every commit. It takes only what the change
could affect, so a typical commit's run takes minutes:

- **clang-tidy** skips a C++ source that was clean before with the same
  inputs, in every run, a full run too: what its preprocessing read or looked
  for and didn't find, by content (the store's unit records give the key, so
  a file's time, the folder the checkout is in and a `Makefile` change that
  alters no flag count for nothing); its flags; clang-tidy's version and its
  configuration. A **clean result** is that remembered key, in the store's
  `tidy-cache/` folder, which every checkout shares, as a record holds in
  any checkout, so a new worktree's first run doesn't lint everything
  again. Each checkout lists the records its last full lint used, and
  `scripts/on-worktree-removal/remove-instance-and-views.bash`, run as a worktree is removed, or
  `make prune-checkouts`, for a worktree already gone, drops its list and
  every record no other list holds, so the volume doesn't grow as worktrees
  come and go.
- **cppcheck** keeps what it found in each file in `build/cppcheck/`, so it
  analyses again only the files that changed, and its whole-program checks
  still see every file. GCC's analyzer compiles the C files several at once.
- **Shell scripts have no test files.** The checks that ran them (`shell
  tests`, `sandbox`, and the audit's `build outputs` and `amd64 tools`) are
  gone. The build, the C and C++ unit tests, the Python tests, every line rule
  and the audit's smoke boot stay.
- **A unit test program** runs only when no **pass record** holds its build
  (its objects, its link and the libraries it links) and the test data, in
  every run, a full run too, so a `Makefile` edit that changes no program's
  build runs none. The smoke references (`tests/smoke/references/`) count
  as test data only for the programs whose tests include `reference.h`, so
  a new reference reruns those 22, not all 405. Each one writes its coverage to a file of
  its own when it runs, and the coverage report merges them, so the floors
  still count the programs that didn't run, and only the ones that did are
  read again. The programs are built in two passes: the first writes each
  one's key without building what the store has no entry for, then only the
  programs with no pass record are built, so a program that passed before is
  not built again after a trim took it.
- **The test objects** are entries of the store, keyed by their source, the
  headers it includes, the flags and the compiler, so a new worktree compiles
  nothing that another checkout compiled. A linked worktree's gate tests are
  built in `build/obj/tests/gate`, named the same in each, so even the
  coverage objects, which name their folder, are the same entries. The gate
  ends by trimming the store to its cap. vibes' gate copy keeps what it
  built in its view from one run to the next when the run before ended
  having built every test program, whether its tests then passed or not
  (`build/gate-copy-view` marks it), so make builds again only what changed
  since; after a run killed or failed before its build ended, the next one
  starts from the checkout's own build. `scripts/on-commit/gate.bash --only` and vibes'
  rules-bite, whose copies hold a breach, use a view of their own instead,
  so what they build never reaches the gate's.
- **The secrets scan** reads the changed files, and **ShellCheck** checks the
  changed shell files and the shell files that source them, through any
  number of files, reading the files each sources; a full run checks every
  shell file.
- **The quick checks** (the formatters and linters) run as steps in the
  checkout's instance, whose container is kept running between runs and
  replaced when the build image changes.

While you work, `scripts/by-hand/run-named-tests.bash <test>...` runs only the tests you name,
in seconds: a Python test file or folder,
a test program such as `udev-core/test_input_id`, or a C or C++ file. A source stands for every
test program that compiles it, and a header for every one whose objects
include it in the gate's last build. Its programs build in a folder of
their own, so a run never meets the gate's.

`scripts/on-file-write/check-one-file.bash <path>...` formats and lints the files you name in under
a second, as a step in the checkout's instance: the formatters rewrite each file, and
the linters report what they find, with the gate's tools and configs. The
vibes hook runs it on each file an agent writes. It runs clang-tidy on a
C++ source written, and on a header through one source that includes it,
for up to 50 s: one the build's `.d` files name, or, for a header no build
has read yet, one that names it in an `#include`. A longer lint goes on in the background, and `--only quick`
reports what it found (the gate's `late c++ lint`) while the file is as it
was linted; the next file check shows it once too. A header's other
includers are linted in the background as well, two clang-tidy jobs at a
time, and `--only quick` reports what they found when they are done, never
waiting for them. `--only quick` also lints again each source the gate's
`c++ lint` refused, written or not, until one of its lints finds it clean
(the gate's `refused c++ lint`, kept in `build/lint-refused`), and each
changed C++ file no lint has seen as it is now, as one changed by git or a
shell rather than written (the gate's `unlinted c++ lint`, with the clean
content kept in `build/late-lint/clean`). What needs the whole project, such as compiling, cppcheck,
mypy, the boundary rules and the tests, is left to
`scripts/on-commit/gate.bash`.

`scripts/by-hand/run-clang-tidy-on-files.sh [<file.cc|file.h>...]` runs clang-tidy on C++
files as the gate's `c++ lint` does: with each source's program's flags,
skipping one that was clean before with the same inputs, or with the same
code when only comments changed and a compile finds nothing in them
(`scripts/lib/clang-tidy-with-cache.sh`). A header stands for
the sources the last build compiled with it, read from the build's `.d`
files, since clang-tidy reports a header's findings only through a source
that includes it. With no file named, it lints the C++ files changed since
`HEAD`, staged, unstaged or new. Run it before committing, so a finding shows
in about a minute rather than at the end of a gate run or of an 18-minute
`scripts/on-commit/gate.bash --only "c++ lint"`. It took 8 s on `button.cc`
when the cache had it, and 23 s when it didn't (2026-12-02), too slow for the
file check (`scripts/on-file-write/check-one-file.bash`); `dialog.h`, which
4 sources include, took 53 s (2026-12-19).

The vibes gate runs `scripts/on-commit/gate.bash` in a throwaway copy of what's staged
(its `# Gate: copy` line), so you can keep working while a commit's checks
run; only staging something refuses the commit. The copy builds with the
checkout's instance, work volume and gate test folder (`build/obj/tests/gate`,
the same in every checkout), which are warm, and its files take the checkout's
times wherever they match it, so make rebuilds only what the commit changed.
It makes no container or volume of its own.

`scripts/on-worktree-removal/remove-instance-and-views.bash` removes what `scripts/on-commit/gate.bash` started for a
throwaway tree: in a gate copy or a child worktree it empties the folder the
run used in the checkout's work volume (a gate copy's test key files stay, for
the next gate), and in a linked worktree that is
neither it removes the worktree's instance. vibes runs it in rules-bite's
copies and the gate's, just before removing each. In a main checkout it
removes nothing.

`scripts/on-commit/gate.bash --all` runs every check on every file, as the audit does. Every
run of `scripts/on-commit/gate.bash`, the commit's too, runs four quick checks over the whole
tree: `duplication`, `c complexity`, `python complexity` and `python dead
code`, which the audit gets from its gate step. The boundary rules, the
`scripts/on-commit/1-rules/lib/check-lines.sh` checks, run four at a time in the background beside
the checks after them, the tests included, so their end lines come near the
end of the log. A commit or `--static` run that changes or deletes only
Markdown, outside any `tests/` folder, or the Claude Code settings in
`.claude/`, runs only the secrets scan and the host checks, as no container
check, build or test reads them; vibes' gate checks a Markdown-only commit
with `--static`. Two steps name the files they read and skip themselves on a
commit or `--static` run that touches none of them, printing `skipped:` in
their output: `c++ lint` (`CXX_LINT_INPUTS` in `scripts/on-commit/gate.bash`) and, within
the tests step, the tools' Python tests (`PYTHON_TEST_INPUTS`, the files the
inputs recorder saw them read). So a commit of C++ alone runs no pytest, and
one of a Python tool alone no clang-tidy. `--all` and `--only` skip neither.
`scripts/on-commit/gate.bash --static` runs
every check but no unit test. A changed file is
one that differs from `HEAD`: staged, unstaged, or new and not ignored.

`scripts/on-commit/gate.bash --only <name>` runs only the
check of that name, on the files a commit run would give it, and
`scripts/on-commit/gate.bash --all --only <name>` on every file, as a full run would, such as
the check a boundary rule's breach fails; a host check needs no Docker, and a
name no check has exits 2 with `no check named <name>`. A child worktree's
full run, like any run, takes clang-tidy's clean results and the test
programs' pass records by content, so a change that leaves a source's or
program's inputs as they were re-lints and reruns nothing.

The audit skips its `gate` step, printing `ok: gate (already passed on this
tree)`, when a full-run pass for its tree is in the store: a passing
`scripts/on-commit/gate.bash --all` on a clean checkout leaves one, in any checkout. The
audit runs at lower priority: its host processes at a niceness 10 above its
own and its runs' CPU weight 10, so a commit's gate in the same instance gets
about ten times its share. Its timed checks, `text area speed` and `smoke
test`, run at the default priority so contention doesn't fail them.

No C mutation test runs in the commit gate, `check-all` or the audit, nor
anywhere in a vibe: a first audit spent one to six hours in them. Run
`scripts/by-hand/run-mutation-tests.sh` only when the user asks for mutation
tests. It mutation-tests every C test program, or with `--changed` only those
whose inputs the branch changed against `master`.

While Solibre is in early development, no vulnerability (CVE) check runs
in the commit gate or the audit: their verdict changes whenever a CVE is
published, with no change to the code. Run `scripts/by-hand/scan-dev-image-for-cves.sh` when
you import a package into the project, or to check the whole project. It
needs the network.

It scans the development image, the tools the build runs in, for known
vulnerabilities that have a fixed version: its file system with Trivy
(`trivy.yaml`, `.trivyignore`) and its Python tools with pip-audit. None of
these tools ships in `solibre.img`; fix what it finds by bumping the
image's pins.

To bump the pins, run `scripts/image-build/print-apt-pins.sh`. It prints each apt
package the Dockerfile pins with its pinned version and the version the
base image's archive offers now, in a few seconds, with the network.
Change each pin whose two versions differ, rebuild, and commit through the
gate. A `-` means this architecture's archive has no such package, as for
the other architecture's cross compilers.

`scripts/by-hand/scan-dev-image-for-cves.sh` also scans what ships. `python -m tools.sbom`
writes a parts list of the image, `build/sbom.cdx.json` in CycloneDX,
from each `vendor/*/*/get.sh`'s pin and the CPE name its `CPE` line gives
(a package NVD has no CPE for says so on a `# No CPE:` line instead).
Grype matches it against NVD and fails on every finding, as NVD gives no
fixed version to tell them apart. Fix a finding by bumping the package's
`get.sh` to a release that fixes it, or, when it can't affect the image,
add a rule to `.grype.yaml`'s `ignore` with the reason and a date to look
again. The kernel isn't matched by CVE, as NVD lists thousands against
any version, mostly for code the config leaves out: the scan fails
instead when the pinned release isn't the latest of its series on
kernel.org.

The target is x86_64. The build container runs at the host's native
architecture and uses the `x86_64-linux-gnu` toolchain, so builds aren't
emulated on Apple Silicon.

## Several checkouts at once

Every checkout has its own Docker instance and its own QEMU window, so
sessions in parallel worktrees never clash. A checkout's name is its folder's
name and a six-character hash of its path (`sh scripts/lib/checkout-suffix.sh`
prints the suffix; the main checkout's is `main-<hash>`). The project has two
kinds of instance, each one container and one volume, and no other
container, volume or run-time Docker name ever exists. Every step, a check, a
test, a build or an audit run, is a `docker exec` into an instance, sandboxed
for that step alone:

| Resource | Name |
|---|---|
| The shared instance's container, the only one with a network: it fetches vendor sources, builds the seed tree and writes the store | `softwareforliberty-solibre-os-shared` |
| The store, one for every checkout: its entries, the vendor sources in `vendor/<pkg>@<VERSION>-<hash>/`, one folder per package and pin, clang-tidy's cache in `tidy-cache/`, the seed trees and the amd64 root filesystems | `softwareforliberty-solibre-os-store` |
| A checkout instance's container, which has no network and mounts the checkout's folder, its work volume and the store | `softwareforliberty-solibre-os-<checkout name>` |
| The work volume, of the same name | `softwareforliberty-solibre-os-<checkout name>` |
| The build image, shared by every checkout whose `Dockerfile` and `docker/` match | `softwareforliberty-solibre-os-dev:<hash>` |
| The audit's amd64 image | `softwareforliberty-solibre-os-dev-amd64:<hash>` |

A checkout's build tree is an overlay of a seed tree (a build of `master`'s
head, made once in the store) over the work volume's `obj/`, so a new checkout
compiles nothing the store has. The work volume has fixed folders that a run
empties when it starts and holds until it ends: `obj/`, `scratch/`,
`mutants/`, `reports/`, `gate/`, `only/`, `audit/`, `check-all/` and
`cppcheck/`. Two runs that need the same folder, or a container another is
replacing, print `waiting for <what>: in use by <script> (pid <n>)` and go on
when the other ends.

A **gate copy**, the throwaway copy of the staged files that the vibes gate
checks, runs its steps in its checkout's instance: it sees its own files and
the checkout's build tree through an overlay whose upper layer is the work
volume's `gate/` folder, which the next gate copy reuses when the last one
built all it had to. `scripts/on-commit/gate.bash --only` and vibes' rules-bite, in a gate
copy, use `only/` instead. A **child worktree**, a folder named
`<checkout>/.vibes/<name>/audit` or `<checkout>/.vibes/<name>/check-all`,
uses its parent checkout's instance the same way, with the `audit/` or
`check-all/` folder. Do not run gates or steps in the parent checkout while an
audit or check-all child runs: the child's view of the parent's `obj/` goes
stale when that changes underneath it. Any other worktree, such as
`.vibes/workers/<k>`, is a checkout with an instance of its own. Every checkout's gate test folder is
`build/obj/tests/gate`.

A checkout's container may use every CPU of Docker's machine. To keep some for
the desktop and QEMU, name the CPUs it may use in the checkout's
`build/instance-cpus`, as `0-2`: the container is then made on those alone,
at a low CPU share, and `make` runs as many jobs as they are. The file is read
when the container is made; for one already running, also run
`docker update --cpuset-cpus 0-2 --cpu-shares 128 <container>`.

Docker's layer cache, and the Docker daemon's CPU and memory, are still shared by
every checkout.

- **Vendor sources.** Each package has one folder per pin in the store,
  shared by every checkout whose `get.sh` is the same, so a new worktree
  downloads nothing another checkout has already fetched. `make vendor` fills
  only the folders the store lacks, in a stage it renames into place, and
  every step sees them read-only.
- **`make run` and `make run-direct`** title the window `QEMU Solibre -
  <folder>`, and **`make stop`** ends only the QEMU that this checkout booted.
- **`make clean` and `make distclean`** remove `build/` and this checkout's
  container and work volume, and no other checkout's; in a child worktree they
  empty its folder in the parent's work volume and remove nothing on Docker.
  When a worktree is deleted its instance stays behind;
  `make prune-checkouts` removes the container and volume of every checkout
  whose folder is gone, in any clone, and the seed trees no instance uses, and
  `make prune-checkouts DRY_RUN=1` lists them first. It never removes the
  shared instance or a live checkout's instance.
- **Measuring in a worktree.** A worktree made to time something, such as a
  spike's baseline, has an instance of its own, so the checkout's
  builds never skew its timings. Warm it before the first timing: run
  `make vendor`, which fills only what no checkout has, then each command to be
  timed once, untimed. Compiles come from the store's entries, and
  clang-tidy's results from the store's `tidy-cache/`, though a
  source not clean in any checkout yet is linted. Run `make distclean` in
  it before
  `git worktree remove`, or `make prune-checkouts` after.
- **Jobs.** `make build JOBS=4` (also `JOBS=4 scripts/on-commit/gate.bash`) sets the job
  count; give each checkout a lower one, such as `JOBS=2`, when several build at
  once.
- **Disk.** The store holds what every checkout builds, once: its entries,
  and the vendor sources, about 4.3 GB for all of them. A worktree's own build
  volume holds only small key files, links and what `make build` assembles, so
  it needs far less than it did. Every script that starts a build first checks
  the free space of the host disk and of Docker's, and refuses, with `disk
  floor: <n> GB free on <place>, under the floor of <m> GB`, below a floor of
  60 GB; `SOLIBRE_DISK_FLOOR_GB` sets it in whole GB and `0` turns it off.
  `make clean`, `make prune-checkouts` and `make trim-store` never check it,
  so space can always be freed.
- **The store's cap.** The store's entries are capped at 250 GB, set in whole
  GB by `SOLIBRE_STORE_CAP_GB`, so a whole-tree mutation run's ~28 GB of
  builds fits beside the gates', and a gate's test programs (~94 GB of
  linked programs across the checkouts) aren't trimmed away before the next
  gate needs them. The gate's tests,
  `scripts/by-hand/run-named-tests.bash`'s programs,
  `scripts/by-hand/run-mutation-tests.sh` and `make trim-store` trim an over-full store to
  90% of its cap, oldest use first, never an entry used in the last hour and
  never a pass record (the audit's and the gate's records of what passed): a
  pass record goes once it has gone unused for 14 days. A mutation run's trim
  also keeps every entry the run used, however long ago it started. The
  vendor folders, `tidy-cache/` and `fuzz-corpus/` are neither counted nor
  trimmed; `make prune-checkouts` removes a vendor folder once no checkout
  pins it.
- **The audit's fuzz check.** The audit explores a fuzz harness, searching for
  new inputs, when the store has no pass record for its pass key (its sources
  and the files they include from the checkout, the pins of the vendor
  libraries it links, its seed corpus, its options and the ISO week, not its
  build), and replays every other harness over its seed corpus and its fuzz
  corpus, which is quick. A toolchain or image change only replays, and
  `FUZZ_ALL=1` gives a deep pass after one. An
  explored harness merges its new inputs into its fuzz corpus, the store's
  `fuzz-corpus/<harness>/`, which every checkout shares and no trim removes;
  a corpus over 16 MiB is minimised. `FUZZ_ALL` set to `1` explores every
  harness; `FUZZ_BUDGET` is the seconds the explored harnesses share (600 by
  default, 60 each at the least); `FUZZ_TIME` sets the seconds each explored
  harness runs, and a run under 60 seconds records no pass. A failing input is
  saved in `build/fuzz-finds/`, in a folder for its harness that is emptied
  before the harness runs.
- **The mutation check.** `scripts/by-hand/run-mutation-tests.sh --changed`
  runs the `c mutation tests` check over only the C test programs whose inputs the branch changed against `master`
  (a program's sources, the headers its units included, the data of its test
  bundle, and what the check's own scripts change for every program), and
  mutates only those. A `Makefile` change takes up only the programs whose
  build commands, sources or what they are made from it changes (it makes
  each program's build description under the base's `Makefile` and the
  branch's, and compares them), and says so in the line `the Makefile's
  change reaches <n> of <t> programs`; when it can't compare them, the line
  `could not compare the programs' build descriptions: every program taken up`
  says every program was taken up. The next-to-last result line, `left out
  <l> of <t> programs, unchanged on this branch`, says how many it left out.
  Without `--changed`, it runs the check over every program, with the same
  reuse, minimum and result lines. The check ends with its last result lines. A program whose build inputs are unchanged
  since a mutation run built it, in any checkout, is taken from the store and not
  built again, and the first of those lines is `built <b> of <m> programs,
  the rest unchanged since they were built`. Then come each C test program
  whose inputs are unknown, which is mutated on every run, with the
  reason, then their count, then how many programs it reused, unchanged
  since they passed.
- **The step log.** Each checkout instance keeps a log of its steps, hold
  waits and image builds, one time line at each start and end, in its work
  volume's `logs/steps.log`, which no run empties. It is capped at two parts
  of 4 MiB (`steps.log.1` is the previous one), so it holds at most 8 MiB.
  Lines are written only while the instance's container runs. A step still
  running after 5 seconds prints its start and end lines on stderr, named by
  its command (not for `make shell`). `scripts/instance log` prints the log,
  and `scripts/by-hand/show-step-log.sh [--run <id>] [<file>...]` summarises it, or any saved
  gate or audit output: the items with no end, the ten slowest, the commands
  that took the most time and what waited longest.
- **What is running.** Each run of `scripts/on-commit/gate.bash`, `scripts/by-hand/run-named-tests.bash` and
  `scripts/on-file-write/check-one-file.bash` keeps a file in `build/activity/`, named by its process
  id: its command, when it started, and the step it started last, touched at
  least once a minute while it runs and removed when it ends. A gate's copy
  writes its file into the checkout. `cat build/activity/*` shows what is
  running in a checkout, though its steps run in the container. A run starts
  by printing `also running here:` for each other one, and waits for one with
  the same command line to end first.
- **Memory.** Several kernel builds, or several QEMU guests of 2 GB each, at
  once can exhaust the memory of Docker Desktop's VM.

## Layout

- `src/<kind>/<bundle-id>/` holds our own system components, one
  self-contained folder per bundle, under the kind (`applications`,
  `services`, `commands`, `libraries`, `fonts` or `icons`) it installs as in
  `/system/current/`, e.g. `src/commands/org.solibre.init/`.
  `src/internal/<bundle-id>/` holds our own source that is compiled into
  several of our programs at build time and is never installed.
  `config/kind-map.txt` lists every folder.
- Each bundle's tests are in its own `tests/` folder, e.g.
  `src/commands/org.solibre.init/tests/`, and each tool's are in
  `tools/<tool>/tests/`. The root `tests/` holds only `smoke/`, the test that
  boots the OS, and `support/`, the helpers shared by tests.
- `docs/README.md` indexes the docs. Each bundle's usage docs are in its own
  `docs/` folder, such as `src/services/org.solibre.config/docs/`, and `make docs` builds
  the API pages from its public header.
- `config/paths.kdl` declares every path of the Solibre filesystem hierarchy
  once. The build generates the C header and the make fragment from it.
- `docs/specs/filesystem-hierarchy/` holds the hierarchy standard (the spec)
  and the design of the first boot; `docs/specs/console-shell/` holds the
  console shell's.
- `config/identities.kdl` declares the system users the GUI runs under (the
  display core, the scene workers and apps): one uid and gid each. The build
  compiles it into a C header, and the edition init can start a program as
  one of them.
- `src/commands/org.solibre.sandbox/` is the seccomp sandbox helper that a process
  links to drop to a fixed allow-list of system calls. Its `sandbox-check`
  command checks the sandbox in the booted system.
- `src/libraries/org.solibre.udev/` is our `libudev`-compatible library (C++23 behind a C
  interface) that libinput runs on, and `src/commands/org.solibre.gui-check/` is the
  `gui-check` command, which lists input devices and shapes text in the booted
  system. `src/libraries/org.llvm.libcxx/` holds the build settings of the C++ runtime,
  and `src/libraries/org.freetype/`, `src/libraries/io.github.harfbuzz/`,
  `src/libraries/org.freedesktop.libevdev/`, `src/libraries/org.bitmath.mtdev/`,
  `src/libraries/org.freedesktop.libinput/`, `src/libraries/org.xkbcommon/`,
  `src/libraries/io.github.adah1972.libunibreak/` and `src/libraries/io.github.tehreer.sheenbidi/`
  those of the vendored libraries. The font bundles are `src/fonts/me.rsms.inter/`,
  `src/fonts/io.github.notofonts.noto-sans/`, `src/fonts/com.google.noto-color-emoji/` and
  `src/fonts/com.jetbrains.mono/`.
- `src/services/org.solibre.display/` is the display bundle: two helpers, each
  root and with a socket of its own, the device helper (`device-helper`, which
  opens the screen and input devices for the core and makes the runtime
  folder) and the process helper (`process-helper`, which starts, signals and
  sweeps the workers, the test clients and the demo),
  the display core (`display-core`, running as `display`, which draws the
  scene and reads input), the scene worker (`display-worker`, running as
  `display-worker`, one for each app, which holds the app's scene and draws its
  windows), the test client (`test-client`, an app), the theme and the settings,
  and the protocol schemas in `src/services/org.solibre.display/protocol/`;
  `src/internal/org.solibre.kdl/` is our KDL parser (C++23), which the core reads its
  theme and settings with. `tools/protogen/` generates the C++ encoders and
  decoders from the schemas.
- `src/services/org.solibre.config/` is the config service (`config-service`, running as
  `config`, which owns every app's and component's settings and watches
  their files), the C++23 client library apps link (`config.h`, namespace
  `solibre::config`) and `config-probe`, the test client; its usage docs for app
  authors are in `src/services/org.solibre.config/docs/`. `src/internal/org.solibre.service-kit/`
  holds the edges the services share.
- `src/services/org.solibre.pinned-places/` is the pinned-places service
  (`pinned-places-service`, running as `pinned-places`, which alone owns the
  pinned folders and sends every change to every client), the C++23 client
  library apps link (`pinned_places.h`, namespace `solibre::pinned_places`) and
  `pinned-places-probe`, the test client; its usage docs for app authors are in
  `src/services/org.solibre.pinned-places/docs/`.
- `src/libraries/org.solibre.toolkit/` is the app toolkit (C++23, namespace
  `solibre::toolkit`) that builds windows and widgets on the app interface, and
  `src/applications/org.solibre.demo/` is the demo app built on it, which the dock starts;
  their usage docs are in `src/libraries/org.solibre.toolkit/docs/`,
  `src/applications/org.solibre.demo/docs/` and `src/services/org.solibre.display/docs/` (the
  toolkit-demo spec in `docs/specs/toolkit-demo/`).
- `src/services/org.solibre.desktop/` is the desktop, the menu bar and the dock, which
  the display's startup file starts, and `src/applications/org.solibre.files/` is Files, the
  browser of your folders; both are built on the toolkit, and their usage docs
  are in `src/services/org.solibre.desktop/docs/` and `src/applications/org.solibre.files/docs/` (the
  desktop spec in `docs/specs/desktop/`, and `docs/adr/` for its decisions).
  Their app icons, and the demo's, are SVG files in `icons/`, which the build
  rasterises on the host with `rsvg-convert` and `tools/icongen/` into the PAM
  files the toolkit reads.
- `src/libraries/org.solibre.memory/` (namespace `solibre::memory`, one header)
  holds the memory port and the containers that report when memory runs out,
  which the toolkit and the apps allocate through; ADR 0036 says why it is a
  library of its own.
- `src/libraries/org.solibre.undo/` (namespace `solibre::undo`, no UI) holds
  the undo stack, which the toolkit is built over and any app may use alone,
  with its docs in its `docs/`; ADR 0034 says why it is a library of its own.
- `src/libraries/org.solibre.app-framework/` (namespace `solibre::appframework`)
  holds the document layer, following each document's file and its recent
  documents, and the Save and Open windows' bridge to the
  file-chooser library, which Text Editor and Spreadsheet link instead of the
  two file libraries; it is public, with its docs in its `docs/` (the spec in
  `docs/specs/app-framework/`).
- `src/libraries/org.solibre.file-operations/` (namespace
  `solibre::fileoperations`, no toolkit) holds what works on files: reading a
  folder, an entry's texts, numbered names, path rules, the file watcher and
  the operations with the Trash, and `src/libraries/org.solibre.file-chooser/` (namespace
  `solibre::filechooser`) the folder list, path bar, sidebar, Go to Folder and
  the Save and Open windows over them and the toolkit; both are public, so any
  app may link them directly; their usage docs are in
  their `docs/` folders and ADR 0030 says why the chooser is not part of the
  toolkit. `src/icons/org.solibre.icons/` is the default icon theme, the kind
  icons the toolkit's stock icons show, with its docs in its `docs/`.
- `src/applications/org.solibre.text-editor/` is Text Editor, which edits text files in
  windows of the toolkit's multi-line text area and shows the file-chooser library's
  folder list in its Save and Open windows (the spec in `docs/specs/text-editor/`).
- `src/applications/org.solibre.spreadsheet/` is Spreadsheet, which edits CSV files in
  a grid of the toolkit and evaluates their formulas in its pure core; its usage
  docs are in `src/applications/org.solibre.spreadsheet/docs/` (the spec in
  `docs/specs/spreadsheet/`, and `docs/adr/` for its decisions).
- `src/applications/org.solibre.system-settings/` is System Settings, whose one window holds
  the `Dark mode` switch, built on the toolkit's public API alone (the spec in
  `docs/specs/system-settings/`).
- `config/kernel.config` is our kernel config fragment, merged over the
  upstream x86_64 defconfig.
- `vendor/<category>/<reverse-domain-name>/` holds third-party dependencies,
  e.g. `vendor/kernel/org.kernel.linux/`. Each package has a committed `get.sh`
  that fetches a pinned, checksummed release into the package's `src/`
  directory, which is never committed. The shell comes from three of them:
  `vendor/libraries/org.libc.musl/` (the C library), `vendor/commands/org.gnu.bash/`
  (Bash 5.3) and `vendor/commands/net.landley.toybox/` (the commands). Their
  settings, profile and terminal description are `src/libraries/org.libc.musl/`,
  `src/commands/org.gnu.bash/` and `src/commands/net.landley.toybox/`. The GUI toolchain's
  libraries are `vendor/libraries/org.llvm.libcxx/` (the C++ runtime),
  `vendor/libraries/org.freetype/`, `vendor/libraries/io.github.harfbuzz/`,
  `vendor/libraries/org.freedesktop.libevdev/`,
  `vendor/libraries/org.bitmath.mtdev/`,
  `vendor/libraries/org.freedesktop.libinput/`,
  `vendor/libraries/org.xkbcommon/`,
  `vendor/libraries/io.github.adah1972.libunibreak/` (line, grapheme and word
  breaks) and `vendor/libraries/io.github.tehreer.sheenbidi/` (bidirectional
  text), with the keymap data in
  `vendor/libraries/org.freedesktop.xkeyboard-config/`. Its fonts are
  `vendor/fonts/me.rsms.inter/`, `vendor/fonts/com.google.noto-color-emoji/`,
  `vendor/fonts/com.jetbrains.mono/` and Noto Sans, whose Latin, Greek and
  Cyrillic files are in `vendor/fonts/io.github.notofonts.noto-sans/` and its
  Arabic, Hebrew, Devanagari and Thai files in
  `vendor/fonts/io.github.notofonts.noto-sans-arabic/`,
  `vendor/fonts/io.github.notofonts.noto-sans-hebrew/`,
  `vendor/fonts/io.github.notofonts.noto-sans-devanagari/` and
  `vendor/fonts/io.github.notofonts.noto-sans-thai/`. The KDL parser's
  conformance data is `vendor/test-data/dev.kdl.spec/`, kdl-org's test cases,
  which is only ever read by the tests.

Vendor `src/` directories and intermediate build trees live in Docker volumes,
not on the host filesystem. The kernel tree contains filenames that differ only
in case, which macOS's default case-insensitive filesystem would silently
merge. Volumes also build much faster than the host bind mount. On the host,
those `src/` directories show up empty; use `make shell` to browse them.
