# Covers: filesystem-hierarchy R4, gui-toolchain R43, R44

# The Docker names the README gives come from the one file that forms them.
setup() {
  INSTANCE_SCRIPTS=scripts
  # shellcheck source=scripts/instance-name.sh
  source scripts/instance-name.sh
}

# Covers: two-instances R14
@test "the README warns against running gates or steps in the parent while an audit or check-all child runs" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"
  [[ "${text}" == *"Do not run gates or steps in the parent checkout while an audit or check-all child runs"* ]]
}

# Covers: gate-speed-2 R16
@test "the README and the gate say a static run runs the static bats files and no unit test" {
  grep -q 'runs every check and the static bats files, but no' README.md
  grep -q '^unit test and no other bats file' README.md
  grep -q 'STATIC_BATS' README.md
  grep -q '^# STATIC_BATS, the quick ones that most often failed a commit, but no unit$' \
    scripts/check
}

# Covers: gate-speed-2 R16
@test "the docs index lists gate-speed and gate-speed-2 among the specs, in order" {
  run sed -n 's/^- \[\([a-z0-9-]*\)\](specs\/.*/\1/p' docs/README.md
  [[ $'\n'"${output}"$'\n' == *$'\ngate-speed\ngate-speed-2\n'* ]]
  [[ "${output}" == "$(LC_ALL=C sort <<<"${output}")" ]]
}

# Covers: gate-speed-2 R19
@test "the specs gate-speed-2 changes say so, each with a change log row" {
  [[ "$(grep -c '^  Now: gate-speed-2 R2[.;]' docs/specs/gate-speed/spec.md)" -eq 2 ]]
  grep -q '^| 2026-11-30 | R1, R3 | .*gate-speed-2 R2' docs/specs/gate-speed/spec.md
  grep -q '^  Now: gate-speed-2 R6\.$' docs/specs/config-server/spec.md
  grep -q '^| 2026-11-30 | R77 | .*gate-speed-2 R6' docs/specs/config-server/spec.md
}

@test "the README calls the OS Solibre" {
  grep -q 'Solibre' README.md
}

@test "the targets table lists every public target" {
  for target in run run-direct build smoke-test update-references update-fuzz-seeds docs vendor shell \
    docker-build clean distclean trim-store; do
    grep -q "^| \`make ${target}\` |" README.md
  done
}

@test "the targets table has no make test row" {
  [[ "$(grep -c "make test" README.md)" -eq 0 ]]
}

@test "the layout section describes the source, paths and spec folders" {
  grep -q 'src/<bundle-id>/' README.md
  grep -q 'config/paths.kdl' README.md
  grep -q 'docs/specs/filesystem-hierarchy/' README.md
}

# Covers: console-shell R40, display-core R51
@test "the README says make run shows the display's scene in the window and gives a Bash prompt on the serial terminal" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"The window shows the display's"*"scene"* ]]
  [[ "${text}" == *"Bash prompt on the serial terminal"* ]]
  [[ "${text}" != *"Bash prompt in the window"* ]]
}

# Covers: display-core R51
@test "the README says the window falls back to a text shell when the display keeps failing" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"If the display keeps failing"*"falls back to a text shell on tty1"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: display-core R51
@test "the README says the image ships display scale=2 for 2560x1600 and QEMU_RES needs a matching scale" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"2560x1600"*'`display scale=2`'* ]]
  [[ "${text}" == *"/library/settings/machine/org.solibre.display/display.kdl"* ]]
  [[ "${text}" == *'`QEMU_RES`'*"matching \`scale\`"* ]]
}

# Covers: display-core R51, R42
@test "the README names the smoke test's boots and how its reference images are rewritten" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"make smoke-test"*"fresh scratch copies"*"2560x1600"* ]]
  [[ "${text}" == *"UPDATE_REFERENCES=1"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: display-core R51; seat-helper-split R33
@test "the layout section names the display bundle's two helpers, core and theme" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *'`src/org.solibre.display/`'*"device helper"*'`device-helper`'*"process helper"*'`process-helper`'*"display core"*"theme"* ]]
  [[ "${text}" != *"seat helper"* ]]
}

# Covers: console-shell R40, display-core R51
@test "the README says Ctrl-C interrupts the command on the serial terminal and Ctrl-A then X quits QEMU" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"Ctrl-C interrupts the running command"* ]]
  [[ "${text}" == *"Ctrl-A then X quits QEMU"* ]]
  [[ "${text}" != *"Ctrl-C quits QEMU"* ]]
}

# Covers: console-shell R40
@test "the layout section names the three new vendor and src folders" {
  for name in org.libc.musl org.gnu.bash net.landley.toybox; do
    grep -q "vendor/[a-z]*/${name}/" README.md
    grep -q "src/${name}/" README.md
  done
}

# Covers: process-identities R22
@test "the layout section names the identities file, the sandbox bundle and sandbox-check" {
  grep -q 'config/identities.kdl' README.md
  grep -q 'src/org.solibre.sandbox/' README.md
  grep -q 'sandbox-check' README.md
  grep -qi 'booted system' README.md
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: process-identities R24; seat-helper-split R31
@test "gui.md gives the core's root powers to the two helpers and keeps what's left open" {
  local design items
  design="$(sed -n '/^## Isolation/,/^## Protocol/p' docs/architecture/gui.md)"
  items="$(sed -n '/^## Open items/,$p' docs/architecture/gui.md)"

  for need in 'device helper' 'process helper' 'as root' 'input devices' \
    'plugged in later' 'as `display-worker`' 'apps as `app`' 'kills' \
    'in effect do anything root can' 'one helper with both jobs' \
    'private mount namespace' '/virtual/devices/dri' \
    '/virtual/devices/input' 'remove a file in `seat/`' \
    '/virtual/runtime/machine/org.solibre.display/'; do
    [[ "${design}" == *"${need}"* ]]
  done
  for need in 'owners and modes' 'CONFIG_IA32_EMULATION' '`display-core`' \
    '`scene-workers`'; do
    [[ "${items}" == *"${need}"* ]]
  done
}

# Covers: gui-toolchain R43
@test "the layout section names every folder under src/ and every vendor package" {
  local folder get package

  for folder in src/*/; do
    grep -qF "${folder}" README.md || {
      printf 'the README does not name %s\n' "${folder}" >&2
      return 1
    }
  done
  for get in vendor/*/*/get.sh; do
    package="${get%get.sh}"
    grep -qF "${package}" README.md || {
      printf 'the README does not name %s\n' "${package}" >&2
      return 1
    }
  done
}

# Covers: gui-toolchain R43
@test "the README says gui-check lists input devices and shapes text in the booted system" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"gui-check"*"lists input devices and shapes text in the booted system"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: gui-toolchain R45
@test "console-shell's spec lists the GUI toolchain's edition entries, its smoke test rows and the change" {
  local spec=docs/specs/console-shell/spec.md layout row

  grep -qE '^commands/org.solibre.gui-check/ +dir 0755 .*gui-check file 0755, manifest.kdl file 0644' "${spec}"
  grep -qE '^fonts/ +dir 0755 .*each font bundle.s folder with its files and manifest.kdl' "${spec}"
  grep -qE '^libraries/<bundle>/<abi>/ +dir 0755 .*FreeType, HarfBuzz, libevdev, mtdev, our libudev, libinput, xkbcommon, libunibreak and SheenBidi' "${spec}"
  row="$(grep -F '| `gui` |' "${spec}")"
  [[ "${row}" == *"gui-toolchain's [Smoke test]"*"after \`sandbox\`"* ]]
  grep -qE '^\| 2026-11-12 \| Edition layout, Smoke test \|.*\| gui-toolchain R45 \|$' "${spec}"
  row="$(grep -F '| `root listing after gui` |' "${spec}")"
  [[ "${row}" == *"after \`gui\`"*"gui-toolchain R39, R41"* ]]
  grep -qE '^\| 2026-11-12 \| Smoke test \|.*root listing after gui.*\| gui-toolchain R39, R41 \|$' "${spec}"
  layout="$(grep -c 'gui-toolchain R45' "${spec}")"
  [[ "${layout}" -ge 5 ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: gui-toolchain R44
@test "gui.md gives the settled runtime, RTTI and library build in the language bullet, and the task row names libc++" {
  local language row
  language="$(sed -n '/^## Language and code/,/^## Testing and quality bars/p' docs/architecture/gui.md \
    | tr '\n' ' ' | tr -s ' ')"
  row="$(grep '^| 2 | `gui-toolchain`' docs/architecture/gui.md)"

  [[ "${language}" == *"libc++"* && "${language}" == *"RTTI is off"* ]]
  [[ "${language}" == *"RUNPATH"* && "${language}" == *"built from source"* ]]
  [[ "${language}" != *"libstdc++"* && "${language}" != *"For the specs to settle"* ]]
  [[ "${row}" == *"libc++ on musl"* && "${row}" != *libstdc++* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: config-server R73
@test "the README's layout names the config bundle, its docs folder and the docs index" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *'`src/org.solibre.config/` is the config server'* ]]
  [[ "${text}" == *'usage docs for app authors are in `src/org.solibre.config/docs/`'* ]]
  [[ "${text}" == *'`docs/README.md` indexes the docs'* ]]
  [[ "${text}" == *'`make docs` builds the API pages'* ]]
}

# Covers: config-server R70
@test "the config bundle's docs are the four kinds and a README, and the old guide is gone" {
  local page
  for page in README tutorial how-to reference explanation; do
    [[ -s "src/org.solibre.config/docs/${page}.md" ]]
  done
  [[ ! -e docs/guides/config.md ]]
}

# Covers: config-server R70
@test "the config docs README links the other four pages, the spec and the index" {
  local page
  for page in tutorial how-to reference explanation; do
    grep -q "(${page}.md)" src/org.solibre.config/docs/README.md
  done
  grep -q '(../../../docs/specs/config-server/spec.md)' src/org.solibre.config/docs/README.md
  grep -q '(../../../docs/README.md)' src/org.solibre.config/docs/README.md
}

# Covers: config-server R78
@test "docs/README.md indexes the config bundle's docs, the architecture and the specs" {
  [[ -s docs/README.md ]]
  grep -q '(../src/org.solibre.config/docs/README.md)' docs/README.md
  grep -q '(architecture/gui.md)' docs/README.md
  grep -q '(specs/config-server/)' docs/README.md
}

# Covers: scene-workers R61; config-server R69
@test "gui.md's Protocol section names no parser of untrusted data outside the generator but the config server's" {
  local protocol
  protocol="$(sed -n '/^## Protocol/,/^## Input and output/p' docs/architecture/gui.md \
    | tr '\n' ' ' | tr -s ' ')"

  [[ "${protocol}" == *"Every parser of untrusted data comes from the one generator"* ]]
  [[ "${protocol}" != *"seat helper"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: config-server R69
@test "gui.md names the config server's protocol as the one exception, hand-written and fuzzed until a later task" {
  local protocol
  protocol="$(sed -n '/^## Protocol/,/^## Input and output/p' docs/architecture/gui.md \
    | tr '\n' ' ' | tr -s ' ')"

  [[ "${protocol}" == *"config server's protocol"* ]]
  [[ "${protocol}" == *"one exception"*"hand-written"*"fuzzed"*"until a later task moves it onto the generator"* ]]
}

# Covers: display-core R53, scene-workers R61
@test "gui.md's Open items line on the runtime folder says what display-core and scene-workers settled" {
  local items
  items="$(sed -n '/^## Open items/,$p' docs/architecture/gui.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${items}" == *"\`org.solibre.display/\` (root, 0755)"* ]]
  [[ "${items}" == *"\`seat/\` (root:display, 2750"*"both helpers' sockets"* ]]
  [[ "${items}" == *"\`core/\` (display:display, 0755"* ]]
  [[ "${items}" == *"\`apps/\` (display:app, 2750)"*"app socket"* ]]
  [[ "${items}" == *"\`workers/\` (display-worker:display, 2770)"*"reconnect socket"* ]]
  [[ "${items}" != *"for \`scene-workers\` to settle"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: parallel-checkouts R26, two-instances R39
@test "the targets table has rows for stop and prune-checkouts, and clean says the instance goes too" {
  grep -q '^| `make stop` |' README.md
  grep -q '^| `make prune-checkouts` |' README.md
  grep -q '^| `make clean` |.*instance' README.md
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: two-instances R39
@test "the README has a section on working in several checkouts at once" {
  local section
  section="$(sed -n '/^## Several checkouts at once/,/^## /p' README.md | tr '\n' ' ' | tr -s ' ')"

  [[ -n "${section}" ]]
  [[ "${section}" == *"${SHARED_CONTAINER}"* ]]
  [[ "${section}" == *"${STORE_VOLUME}"* ]]
  [[ "${section}" == *"$(instance_container '<checkout name>')"* ]]
  [[ "${section}" == *"$(dev_image '<hash>')"* ]]
  [[ "${section}" == *"$(amd64_image '<hash>')"* ]]
  [[ "${section}" == *"vendor/<pkg>@<VERSION>-<hash>/"* ]]
  [[ "${section}" == *"tidy-cache/"* ]]
  [[ "${section}" == *'`obj/`'*'`scratch/`'*'`mutants/`'*'`coverage/`'*'`reports/`'*'`gate/`'*'`audit/`'*'`check-all/`'* ]]
  [[ "${section}" == *'gate copy'*'child worktree'* ]]
  [[ "${section}" == *'build/obj/tests/gate'* ]]
  [[ "${section}" == *"Docker's layer cache"* ]]
  [[ "${section}" == *"CPU and memory"* ]]
  [[ "${section}" == *"make stop"* ]]
  [[ "${section}" == *"make clean"*"make distclean"* ]]
  [[ "${section}" == *"make prune-checkouts DRY_RUN=1"* ]]
  [[ "${section}" == *"JOBS=2"* ]]
  [[ "${section}" == *"2 GB"*"memory"* ]]
}

# Covers: two-instances R39
@test "the README names no run, tree or short-lived container, and no migrate-store" {
  run grep -cE '[$]S|-run-<|-tree-<|-build-obj|run volume|tree volume|migrate-store|short-lived' README.md
  [[ "${output}" -eq 0 ]]
}

# Covers: two-instances R39
@test "the README lists bats-core 1.14.0 among the host prerequisites" {
  sed -n '/^\*\*Prerequisites (host):\*\*/,/^$/p' README.md | tr '\n' ' ' | grep -q 'bats-core 1.14.0'
}

# Covers: two-instances R44
@test "the README says every checkout builds the gate's tests in build/obj/tests/gate" {
  # shellcheck disable=SC2016 # The backticks are Markdown.
  tr '\n' ' ' <README.md | tr -s ' ' | grep -qF "Every checkout's gate test folder is \`build/obj/tests/gate\`"
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: shared-store R41, two-instances R39
@test "the several-checkouts section names the store, the floor, the cap and make trim-store, and drops ccache, seeding of the old layout and migrate-store" {
  local section
  section="$(sed -n '/^## Several checkouts at once/,/^## /p' README.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${section}" == *"${STORE_VOLUME}"* ]]
  [[ "${section}" == *'60 GB'* && "${section}" == *'SOLIBRE_DISK_FLOOR_GB'* ]]
  [[ "${section}" == *'50 GB'* && "${section}" == *'SOLIBRE_STORE_CAP_GB'* ]]
  [[ "${section}" == *'make trim-store'* ]]
  [[ "${section}" != *'migrate-store'* ]]
  [[ "${section}" != *ccache* ]]
  [[ "${section}" != *'3.8 GB'* ]]
  [[ "${section}" != *'4.8 GB'* ]]
}

# Covers: two-instances R43
@test "each earlier spec two-instances replaces a requirement of has a change log row naming it" {
  local spec
  for spec in gate-speed gate-speed-2 filesystem-hierarchy parallel-checkouts \
    test-scaffolding dev-image-scan; do
    grep -qE '^\| [0-9-]+ \|.*\|.*\|.*two-instances R43' "docs/specs/${spec}/spec.md" || {
      printf '%s has no change log row naming two-instances R43\n' "${spec}" >&2
      return 1
    }
  done
}

# Covers: two-instances R41
@test "the docs index lists the spec and the records 0007 to 0009, marks 0005 superseded and fewer-audit-containers overtaken" {
  grep -qF '(specs/two-instances/)' docs/README.md
  for record in 0007 0008 0009; do
    grep -qF "(adr/${record}-" docs/README.md
  done
  grep -qE '^- \[0005 .*\(superseded by 0008\)$' docs/README.md
  grep -qE '^- \[fewer-audit-containers\]\(specs/fewer-audit-containers/\) \(overtaken by two-instances\)$' docs/README.md
  grep -q '^Status: superseded by 0008$' docs/adr/0005-a-gate-copy-overlays-its-checkouts-work-volume.md
}

# Covers: scene-workers R62
@test "the README says make run shows the desktop over the card, and names the schemas and the generator" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"under the desktop"* ]]
  [[ "${text}" != *"the demo's window, \`Demo\`, over it"* ]]
  grep -qF 'src/org.solibre.display/protocol/' README.md
  grep -qF 'tools/protogen/' README.md
}

# Covers: text-editor R34, R35
@test "the README says how to open and edit a text file" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"To open a text file, double click it in Files"* ]]
  [[ "${text}" == *"Super+S saves it"* ]]
  [[ "${text}" == *"a file that is not UTF-8 text is not opened"* ]]
}

# Covers: desktop R63
@test "the README says how to launch the apps, what Command is, when it reaches Solibre and what Cmd+Q does" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"a dock along the bottom with a tile for Files, for Text Editor and for Toolkit Demo"* ]]
  [[ "${text}" == *"Click a tile to start the app"* ]]
  [[ "${text}" == *"On a Mac, Command is Super"* ]]
  [[ "${text}" == *"only once the pointer is in QEMU's window or has clicked in it"* ]]
  [[ "${text}" == *"Cmd+Q asks to quit QEMU"* ]]
}

# Covers: desktop R63
@test "the README's layout section names the desktop and Files bundles and their docs" {
  grep -qF "\`src/org.solibre.desktop/\`" README.md
  grep -qF "\`src/org.solibre.files/\`" README.md
  grep -qF 'src/org.solibre.desktop/docs/' README.md
  grep -qF 'src/org.solibre.files/docs/' README.md
}

# Covers: desktop R2
@test "gui.md settles the desktop's layer, the app lifecycle, the built-in user, the desktop worker's one exception, the apps file and the deferred list" {
  local text
  text="$(tr '\n' ' ' <docs/architecture/gui.md | tr -s ' ')"

  [[ "${text}" == *"one client with extra rights"* ]]
  [[ "${text}" == *"The menu bar and the dock"* ]]
  [[ "${text}" == *"The core finds them at its start, starts them through the process helper"* ]]
  [[ "${text}" == *"There is one built-in user, \`user\`"* ]]
  [[ "${text}" == *"The desktop's worker is the one exception to \"no other app's data\""* ]]
  [[ "${text}" == *"beside the core's \`apps\` file"* ]]
  [[ "${text}" == *"\`display-worker\`, \`app\` and \`desktop\` process"* ]]
  [[ "${text}" == *"Logins, accounts, more than one user"* ]]
  [[ "${text}" == *"Minimising and hiding apps"* ]]
  [[ "${text}" == *"Arranging, pinning or removing tiles"* ]]
  [[ "${text}" == *"In Files: dates, live updates"* ]]
  [[ "${text}" != *"In Files: opening files"* ]]
  [[ "${text}" != *"there's no login and no home folder"* ]]
}

# Covers: toolkit-demo R64
@test "the README names the toolkit, the demo and the display's docs folders" {
  grep -qF "\`src/org.solibre.toolkit/\`" README.md
  grep -qF "\`src/org.solibre.demo/\`" README.md
  grep -qF 'src/org.solibre.toolkit/docs/' README.md
  grep -qF 'vendor/libraries/io.github.adah1972.libunibreak/' README.md
  grep -qF 'vendor/libraries/io.github.tehreer.sheenbidi/' README.md
  [[ "$(grep -c 'are being built' README.md)" -eq 0 ]]
}

# Covers: toolkit-demo R66
@test "the toolkit, demo and display bundles each hold a README and the four kinds of docs" {
  local bundle page
  for bundle in toolkit demo display; do
    for page in README tutorial how-to reference explanation; do
      [[ -s "src/org.solibre.${bundle}/docs/${page}.md" ]]
    done
  done
}

# Covers: toolkit-demo R66
@test "each of those READMEs links the other four pages, the spec, the design and the index" {
  local bundle page
  for bundle in toolkit demo display; do
    for page in tutorial how-to reference explanation; do
      grep -q "(${page}.md)" "src/org.solibre.${bundle}/docs/README.md"
    done
    grep -q '(../../../docs/specs/toolkit-demo/spec.md)' "src/org.solibre.${bundle}/docs/README.md"
    grep -q '(../../../docs/specs/toolkit-demo/design.md)' "src/org.solibre.${bundle}/docs/README.md"
    grep -q '(../../../docs/README.md)' "src/org.solibre.${bundle}/docs/README.md"
  done
}

# Covers: toolkit-demo R66, R76
@test "the toolkit's reference says make docs builds the API pages" {
  grep -qF "\`make docs\`" src/org.solibre.toolkit/docs/reference.md
  grep -qF 'build/docs/org.solibre.toolkit/html/' src/org.solibre.toolkit/docs/reference.md
}

# Covers: toolkit-demo R66
@test "docs/README.md links the three bundles' docs, this spec folder and the two missing specs" {
  local bundle
  for bundle in toolkit demo display; do
    grep -q "(../src/org.solibre.${bundle}/docs/README.md)" docs/README.md
  done
  grep -q '(specs/toolkit-demo/)' docs/README.md
  grep -q '(specs/scene-workers/)' docs/README.md
  grep -q '(specs/seat-helper-split/)' docs/README.md
}

# Covers: toolkit-demo R2
@test "gui.md says the 5 second timeout and its mark, names the text libraries, lists the demo's parts and says layout follows flexbox" {
  grep -qF 'The timeout is 5 seconds' docs/architecture/gui.md
  [[ "$(grep -c 'The timeout after which an app counts as not responding' docs/architecture/gui.md)" -eq 0 ]]
  grep -qF 'libunibreak for line,' docs/architecture/gui.md
  grep -qF 'SheenBidi for bidi' docs/architecture/gui.md
  grep -qF 'in a resizable' docs/architecture/gui.md
  grep -qF 'list of 1,000 rows' docs/architecture/gui.md
  grep -qF '**Layout:** the worker lays a window out as CSS flexbox does' docs/architecture/gui.md
}

# The text of a requirement or a section of a spec, from its heading line to
# the next one.
spec_part() {
  awk -v id="$2" '
    $0 ~ "^- \\*\\*" id ":\\*\\*" { on = 1; print; next }
    on && /^(- \*\*[RQ][0-9]+:\*\*|##+ )/ { exit }
    $0 ~ "^##+ " id "$" { on = 1; next }
    on { print }
  ' "$1"
}

# Covers: toolkit-demo R68
@test "every earlier requirement and section R68 names has a Now line for toolkit-demo" {
  local id
  for id in R1 R6 R10 R20 R25 R28 R29 R31 R38 R42 R44 R47 R49 R50 R57 R59 R62 R63 R66 Q3 \
    Assumptions "Interfaces and messages" "Scene nodes" "Tree rules" Tokens Limits \
    Decorations Damage "Startup file" "Window record" Messages; do
    spec_part docs/specs/scene-workers/spec.md "${id}" | tr '\n' ' ' | grep -qE 'Now:.*toolkit-demo'
  done
  for id in R9 R12 R14 R19 R26 R34 "Interfaces and messages"; do
    spec_part docs/specs/seat-helper-split/spec.md "${id}" | tr '\n' ' ' | grep -qE 'Now:.*toolkit-demo'
  done
  for id in R16 R42 R43 "Theme file" "The scene" Damage "Frame times" "Smoke test"; do
    spec_part docs/specs/display-core/spec.md "${id}" | tr '\n' ' ' | grep -qE 'Now:.*toolkit-demo'
  done
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: shared-store R41
@test "the commit gate says the test objects are in the store, and ccache is gone" {
  local section
  section="$(sed -n '/^## The commit gate/,/^## /p' README.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${section}" == *"tidy-cache/"* ]]
  [[ "${section}" == *"test objects"*"store"* ]]
  [[ "${section}" != *ccache* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: fuzz-memory R19
@test "the README says what the audit explores and replays, its three settings, the fuzz corpora and the finds folder" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *"explores"*"pass record"*"replays"* ]]
  [[ "${text}" == *'`FUZZ_ALL`'*'`FUZZ_BUDGET`'*'`FUZZ_TIME`'* ]]
  [[ "${text}" == *'`fuzz-corpus/`'* ]]
  [[ "${text}" == *'`build/fuzz-finds/`'* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: audit-unknown-inputs R7
@test "the README says the mutation check's last lines count the programs it reused and name those with unknown inputs" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *'`c mutation tests`'*"last result lines"*"inputs are unknown"*"every audit"*"reason"*"reused"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: mutation-build-reuse R14
@test "the README says a program with unchanged build inputs is taken from the store, in any checkout, and names the built line" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"

  [[ "${text}" == *'`c mutation tests`'*"build inputs are unchanged"*"any checkout"*"from the store"*'`built <b> of <m> programs, the rest unchanged since they were built`'*"inputs are unknown"* ]]
}

# Covers: mutation-build-reuse R15
@test "the docs index lists the mutation-build-reuse spec and record 0012" {
  grep -qxF -- '- [mutation-build-reuse](specs/mutation-build-reuse/)' docs/README.md
  grep -qF -- '(adr/0012-' docs/README.md
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: fuzz-memory R19
@test "the store's cap bullet leaves fuzz-corpus/ out of what it counts and trims" {
  local bullet
  bullet="$(sed -n '/^- \*\*The store.s cap\.\*\*/,/^- \*\*Memory/p' README.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${bullet}" == *'`fuzz-corpus/`'*"neither counted nor trimmed"* ]]
}

# Covers: fuzz-memory R19
@test "the update-fuzz-seeds row says the harnesses' seed corpora" {
  grep -q "^| \`make update-fuzz-seeds\` | Rewrite the harnesses' seed corpora" README.md
  [[ "$(grep -c "the fuzzers' seed corpora" README.md)" -eq 0 ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: shared-store R41
@test "building and running says where the test programs' objects are, and distclean never removes the store" {
  local section
  section="$(sed -n '/^## Building and running/,/^## /p' README.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${section}" == *"test programs' objects"*"in the store"* ]]
  grep -q '^| `make distclean` |.*never the store' README.md
  grep -q '^| `make trim-store` |' README.md
}

# Covers: gate-speed-3 R24
@test "the README says the heavy bats files, named, run only in a full run, and how to run one alone" {
  local text file
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"
  for file in smoke_test make_noop_build make_test_cache noop_stand_ins; do
    [[ "${text}" == *"${file}.bats"* ]]
  done
  [[ "${text}" == *"run only in a full run"*"scripts/test-one"* ]]
  [[ "${text}" != *SLOW_BATS* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: gate-speed-3 R24
@test "the README gives --only's two forms, says a host check needs no Docker and a child's full run takes clang-tidy's remembered results" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"
  [[ "${text}" == *'`scripts/check --only <name>`'* ]]
  [[ "${text}" == *'`scripts/check --all --only <name>`'* ]]
  [[ "${text}" == *"host check"*"needs no Docker"* ]]
  [[ "${text}" == *"child worktree's full run takes clang-tidy's remembered"* ]]
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: gate-speed-3 R24
@test "the README says the audit skips its gate step after a full-run pass and runs at lower priority but for its timed checks" {
  local text
  text="$(tr '\n' ' ' <README.md | tr -s ' ')"
  [[ "${text}" == *"audit skips its \`gate\` step"*"full-run pass"* ]]
  [[ "${text}" == *"audit runs at lower priority"*"timed checks"*"default priority"* ]]
}

# Covers: gate-speed-3 R24
@test "scripts/check and scripts/audit say the same of themselves in their opening comments" {
  local top
  top="$(sed -n '/^set -e/q;p' scripts/check | tr '#\n' '  ' | tr -s ' ')"
  [[ "${top}" == *"heavy bats files"*"only in a full run"* ]]
  [[ "${top}" == *"host check"*"needs no Docker"* ]]
  [[ "${top}" == *"child worktree's full run takes clang-tidy's remembered"* ]]
  top="$(sed -n '/^set -e/q;p' scripts/audit | tr '#\n' '  ' | tr -s ' ')"
  [[ "${top}" == *"skips its gate step"*"full-run pass"* ]]
  [[ "${top}" == *"lower priority"*"timed checks"*"default priority"* ]]
}

# Covers: gate-speed-3 R25
@test "docs/README.md lists the gate-speed-3 spec, and the glossary holds Heavy bats file and Full-run pass" {
  grep -q '^- \[gate-speed-3\](specs/gate-speed-3/)$' docs/README.md
  grep -q '^\*\*Heavy bats file:\*\*$' GLOSSARY.md
  grep -q '^\*\*Full-run pass:\*\*$' GLOSSARY.md
}

# Covers: gate-speed-3 R26
@test "each requirement gate-speed-3 changes names it on a Now line, and each of the three specs has a change log row" {
  local entry spec id now
  for entry in gate-speed:R1:R5 gate-speed:R2:R16 gate-speed:R3:R1 \
    gate-speed:R11:R2 gate-speed:R12:R12 gate-speed:R14:R19 \
    gate-speed:Q2:R1 gate-speed-2:R4:R1 gate-speed-2:R9:R1 \
    gate-speed-2:R10:R1 gate-speed-2:R11:R1 gate-speed-2:R15:R16 \
    shared-store:R28:R12 'shared-store:R33:R33, R34'; do
    IFS=: read -r spec id now <<<"${entry}"
    # The requirement's lines, up to the next bullet, heading or blank line.
    run sed -n "/^- \*\*${id}:\*\*/,/^\(- \|#\|$\)/p" \
      "docs/specs/${spec}/spec.md"
    [[ "${output}" == *"gate-speed-3 ${now}."* ]] \
      || {
        echo "${spec} ${id} lacks gate-speed-3 ${now}"
        return 1
      }
  done
  for spec in gate-speed gate-speed-2 shared-store; do
    grep -q 'gate-speed-3 R26\. |$' "docs/specs/${spec}/spec.md"
  done
}

# shellcheck disable=SC2016 # The backticks are Markdown, not command substitution.
# Covers: gate-speed-3 R36
@test "the README's cap bullet and trim-store row, and the glossary's Store, say records are never trimmed by size and expire after 14 days" {
  local bullet row store
  bullet="$(sed -n '/^- \*\*The store.s cap\.\*\*/,/^- \*\*The audit.s fuzz/p' README.md | tr '\n' ' ' | tr -s ' ')"
  row="$(grep '^| `make trim-store` |' README.md)"
  store="$(sed -n '/^\*\*Store:\*\*/,/^$/p' GLOSSARY.md | tr '\n' ' ' | tr -s ' ')"

  [[ "${bullet}" == *"never a pass record"*"unused for 14 days"* ]]
  [[ "${row}" == *"skips pass records"*"unused for 14 days"* ]]
  [[ "${store}" == *"never a pass record"*"unused for 14"*"days"* ]]
}

# Prints the README as one line, its lines' breaks and runs of spaces as one.
readme_text() {
  tr '\n' ' ' <README.md | tr -s ' '
}

# Covers: mutation-scope R19
@test "the README's mutation bullet says the audit takes up only the changed programs, and scripts/mutation does every program" {
  local text
  text="$(readme_text)"
  [[ "${text}" == *"takes up only the C test programs whose inputs the branch changed against \`master\`"* ]]
  [[ "${text}" == *"\`left out <l> of <t> programs, unchanged on this branch\`"* ]]
  [[ "${text}" == *"\`scripts/mutation\` runs the check over every program by hand, with the same reuse, minimum and result lines"* ]]
  [[ "${text}" == *"whole-tree C mutation moved there and was not removed"* ]]
}

# Covers: mutation-scope R21
@test "the README says when to run scripts/mutation, and that it trims the store and the audit's C mutation takes up changed programs only" {
  local text
  text="$(readme_text)"
  [[ "${text}" == *"Run \`scripts/mutation\` before merging a task the audit took up few programs for, or to check the whole tree."* ]]
  [[ "${text}" == *"the audit's mutation tests, \`scripts/mutation\` and \`make trim-store\` trim an over-full store"* ]]
  [[ "${text}" == *"as the audit does, though the audit's C mutation takes up only the programs the branch changed"* ]]
}

# Covers: mutation-scope R20
@test "the audit's and scripts/mutation's opening comments say which programs each mutates" {
  run sed -n '1,/^set -euo/p' scripts/audit
  local audit_text="${output//$'\n# '/ }"
  [[ "${audit_text}" == *"of the C test programs the branch changed, which scripts/mutation mutates all of"* ]]
  run sed -n '1,/^set -euo/p' scripts/mutation
  local mutation_text="${output//$'\n# '/ }"
  [[ "${mutation_text}" == *"audit runs only the programs the branch changed"* ]]
  [[ "${mutation_text}" == *"the audit's \`c mutation tests\` check run over the whole tree"* ]]
}

# Prints how many lines of a spec match a pattern.
spec_count() {
  grep -c -E -- "$2" "docs/specs/$1/spec.md" || true
}

# Covers: mutation-scope R22
@test "the docs index lists mutation-scope among the specs, in order" {
  run sed -n 's/^- \[\([a-z0-9-]*\)\](specs\/.*/\1/p' docs/README.md
  [[ $'\n'"${output}"$'\n' == *$'\nmutation-build-reuse\nmutation-scope\n'* ]]
  [[ "${output}" == "$(LC_ALL=C sort <<<"${output}")" ]]
}

# Covers: mutation-scope R23
@test "the earlier specs R23 names say Now: mutation-scope, each with a change log row" {
  [[ "$(spec_count test-scaffolding '^ *Now: .*mutation-scope R1, R13')" -eq 3 ]]
  [[ "$(spec_count two-instances '^ *Now: .*mutation-scope R18\.')" -eq 1 ]]
  [[ "$(spec_count two-instances '^ *Now: .*mutation-scope R8, R13')" -eq 1 ]]
  [[ "$(spec_count gate-speed-3 '^ *Now: .*mutation-scope R11, R12')" -eq 1 ]]
  [[ "$(spec_count gate-speed-3 '^ *Now: .*mutation-scope R11\.')" -eq 1 ]]
  [[ "$(spec_count gate-speed-3 '^ *Now: mutation-scope R13[,.]')" -eq 2 ]]
  [[ "$(spec_count audit-unknown-inputs '^ *Now: .*mutation-scope R12')" -eq 1 ]]
  [[ "$(spec_count audit-unknown-inputs '^ *Now: .*mutation-scope R1\.')" -eq 1 ]]
  [[ "$(spec_count mutation-build-reuse '^ *Now: .*mutation-scope R11')" -eq 1 ]]
  local spec
  for spec in test-scaffolding two-instances gate-speed-3 \
    audit-unknown-inputs mutation-build-reuse; do
    [[ "$(spec_count "${spec}" '^\| 2026-12-12 \|.*mutation-scope R23 \|$')" -eq 1 ]]
  done
}

# Covers: mutation-scope R23
@test "gate-speed-3's design says scripts/mutation reaches start-priority.sh through scripts/audit, with a change log row" {
  local text
  text="$(tr '\n' ' ' <docs/specs/gate-speed-3/design.md | tr -s ' ')"
  [[ "${text}" == *"Now: mutation-scope (design, Boundary rules): \`scripts/mutation\` reaches \`start-priority.sh\` only through \`scripts/audit\`"* ]]
  # shellcheck disable=SC2016 # The backticks are the row's.
  grep -q '^| 2026-12-12 | Boundary rules | Now: mutation-scope (design, Boundary rules): `scripts/mutation` reaches `start-priority.sh` ' \
    docs/specs/gate-speed-3/design.md
}
