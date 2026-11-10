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
