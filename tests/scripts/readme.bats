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
