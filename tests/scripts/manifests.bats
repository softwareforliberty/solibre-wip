# Covers: console-shell R19; gui-toolchain R35

readonly PYTHON=/opt/solibre-python/bin/python

# The bundles built here, each of which holds a manifest. A bundle joins this
# list with the component that builds it.
readonly BUNDLES=(org.solibre.init org.libc.musl org.gnu.bash net.landley.toybox
  me.rsms.inter io.github.notofonts.noto-sans com.google.noto-color-emoji
  com.jetbrains.mono org.llvm.libcxx org.solibre.udev org.freedesktop.libinput
  org.freetype io.github.harfbuzz org.freedesktop.libevdev org.bitmath.mtdev
  org.xkbcommon org.solibre.gui-check org.solibre.display org.solibre.config
  io.github.adah1972.libunibreak io.github.tehreer.sheenbidi)

# Parses a manifest as KDL v2 and prints the number of nodes it holds.
node_count() {
  "${PYTHON}" -I -c '
import sys
import ckdl

print(len(ckdl.parse(open(sys.argv[1]).read(), version=2).nodes))
' "$1"
}

@test "every bundle built here has a manifest" {
  local bundle
  for bundle in "${BUNDLES[@]}"; do
    [[ -f "src/${bundle}/manifest.kdl" ]]
  done
}

@test "every manifest is a valid KDL v2 document with no node (R19)" {
  local manifest
  for manifest in src/*/manifest.kdl; do
    run node_count "${manifest}"

    [[ "${status}" -eq 0 ]]
    [[ "${output}" -eq 0 ]]
  done
}

@test "every manifest holds one comment saying the format is designed later (R19)" {
  local manifest
  for manifest in src/*/manifest.kdl; do
    [[ "$(cat "${manifest}")" == "// The manifest format is designed later." ]]
  done
}

@test "a manifest that is not KDL v2 fails the check" {
  printf 'node "unterminated\n' >"${BATS_TEST_TMPDIR}/bad.kdl"

  run node_count "${BATS_TEST_TMPDIR}/bad.kdl"

  [[ "${status}" -ne 0 ]]
}
