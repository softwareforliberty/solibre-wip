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
@test "gui.md's Open items name what the non-root display core needs, each for a later task" {
  local items
  items="$(sed -n '/^## Open items/,$p' docs/architecture/gui.md)"

  for need in 'display-worker' 'CAP_SETUID' 'CAP_SETGID' 'CAP_KILL' \
    'launcher starting apps as `app`' 'DRM and input device nodes' \
    '/virtual/runtime/machine/org.solibre.display/' 'CONFIG_IA32_EMULATION'; do
    [[ "${items}" == *"${need}"* ]]
  done
  [[ "$(grep -c 'to settle' <<<"${items}")" -ge 5 ]]
  [[ "${items}" == *'`display-core`'* && "${items}" == *'`scene-workers`'* ]]
}
