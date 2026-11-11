# Covers: filesystem-hierarchy R4

@test "the README calls the OS Solibre" {
  grep -q 'Solibre' README.md
}

@test "the targets table lists every public target" {
  for target in run run-direct build smoke-test vendor shell docker-build \
    clean distclean; do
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

# Covers: console-shell R40
@test "the README says make run gives a Bash prompt in the window and on the serial terminal" {
  grep -q 'Bash prompt in the window' README.md
  grep -q 'serial terminal' README.md
}

# Covers: console-shell R40
@test "the README says Ctrl-C quits QEMU on the serial terminal" {
  grep -q 'Ctrl-C quits QEMU' README.md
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
# Covers: process-identities R24
@test "gui.md gives the core's root powers to the seat helper and keeps what's left open" {
  local design items
  design="$(sed -n '/^## Isolation/,/^## Protocol/p' docs/architecture/gui.md)"
  items="$(sed -n '/^## Open items/,$p' docs/architecture/gui.md)"

  for need in 'seat helper' 'as root' 'input devices' 'plugged in later' \
    'as `display-worker`' 'apps as `app`' 'kills' \
    '/virtual/runtime/machine/org.solibre.display/'; do
    [[ "${design}" == *"${need}"* ]]
  done
  for need in 'owners and modes' 'CONFIG_IA32_EMULATION' '`display-core`' \
    '`scene-workers`'; do
    [[ "${items}" == *"${need}"* ]]
  done
}
