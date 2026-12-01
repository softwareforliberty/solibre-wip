# Covers: console-shell R19; gui-toolchain R35; toolkit-demo R3, R4; desktop R5, R52, R57

readonly PYTHON=/opt/solibre-python/bin/python

# The bundles built here, each of which holds a manifest. A bundle joins this
# list with the component that builds it.
readonly BUNDLES=(org.solibre.init org.libc.musl org.gnu.bash net.landley.toybox
  me.rsms.inter io.github.notofonts.noto-sans com.google.noto-color-emoji
  com.jetbrains.mono org.llvm.libcxx org.solibre.udev org.freedesktop.libinput
  org.freetype io.github.harfbuzz org.freedesktop.libevdev org.bitmath.mtdev
  org.xkbcommon org.solibre.gui-check org.solibre.display org.solibre.config
  io.github.adah1972.libunibreak io.github.tehreer.sheenbidi
  org.solibre.toolkit org.solibre.demo org.solibre.desktop org.solibre.files)

# The apps' manifests each hold one node, as the specs say; every other is
# empty.
readonly DEMO_MANIFEST=src/org.solibre.demo/manifest.kdl
readonly FILES_MANIFEST=src/org.solibre.files/manifest.kdl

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
    [[ "${manifest}" != "${DEMO_MANIFEST}" && "${manifest}" != "${FILES_MANIFEST}" ]] || continue
    run node_count "${manifest}"

    [[ "${status}" -eq 0 ]]
    [[ "${output}" -eq 0 ]]
  done
}

@test "every manifest holds one comment saying the format is designed later (R19)" {
  local manifest
  for manifest in src/*/manifest.kdl; do
    [[ "${manifest}" != "${DEMO_MANIFEST}" && "${manifest}" != "${FILES_MANIFEST}" ]] || continue
    [[ "$(cat "${manifest}")" == "// The manifest format is designed later." ]]
  done
}

# Covers: toolkit-demo R4; desktop R57
# jscpd:ignore-start (each case sets itself up, so that it reads alone)
@test "the demo's manifest is one app node naming its id, its name, its program and its icon" {
  run "${PYTHON}" -I -c '
import sys
import ckdl

nodes = ckdl.parse(open(sys.argv[1]).read(), version=2).nodes
assert len(nodes) == 1, nodes
node = nodes[0]
assert node.name == "app" and not node.args
props = {key: value.value if hasattr(value, "value") else value for key, value in node.properties.items()}
assert props == {"id": "org.solibre.demo", "name": "Toolkit Demo", "entry": "demo", "icon": "demo"}, props
# jscpd:ignore-end
' "${DEMO_MANIFEST}"

  [[ "${status}" -eq 0 ]]
}

# Covers: desktop R52
@test "Files' manifest is one app node naming its id, its name, its program and its icon" {
  run "${PYTHON}" -I -c '
import sys
import ckdl

nodes = ckdl.parse(open(sys.argv[1]).read(), version=2).nodes
assert len(nodes) == 1, nodes
node = nodes[0]
assert node.name == "app" and not node.args
props = {key: value.value if hasattr(value, "value") else value for key, value in node.properties.items()}
assert props == {"id": "org.solibre.files", "name": "Files", "entry": "files", "icon": "files"}, props
' "${FILES_MANIFEST}"

  [[ "${status}" -eq 0 ]]
}

@test "a manifest that is not KDL v2 fails the check" {
  printf 'node "unterminated\n' >"${BATS_TEST_TMPDIR}/bad.kdl"

  run node_count "${BATS_TEST_TMPDIR}/bad.kdl"

  [[ "${status}" -ne 0 ]]
}
