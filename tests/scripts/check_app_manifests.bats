# Covers: desktop R5, text-editor R13

# A tree of one bundle whose Makefile builds the command `thing`, and a
# manifest in it; the script reads the Makefile from where it runs.
setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/src/org.example.thing/icons"
  printf '    THING_COMMAND := thing\n' >"${work}/Makefile"
  : >"${work}/src/org.example.thing/icons/thing.svg"
  script="${BATS_TEST_DIRNAME}/../../scripts/check-app-manifests.sh"
}

teardown() {
  rm -rf "${work}"
}

# Runs the script on a manifest holding the text.
check() {
  printf '%s\n' "$1" >"${work}/src/org.example.thing/manifest.kdl"
  run bash -c 'cd "$1" && "$2" "$3"' _ "${work}" "${script}" \
    src/org.example.thing/manifest.kdl
}

@test "a manifest with its three properties and an icon passes" {
  check 'app id="org.example.thing" name="Thing" entry="thing" icon="thing"'

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a manifest that is only a comment is not an app's and is left alone" {
  check '// The manifest format is designed later.'

  [[ "${status}" -eq 0 ]]
}

@test "the repository's own app manifests pass" {
  run bash -c 'cd "$1" && scripts/check-app-manifests.sh src/*/manifest.kdl' \
    _ "${BATS_TEST_DIRNAME}/../.."

  [[ "${status}" -eq 0 ]]
}

@test "a manifest without an entry fails, saying so" {
  check 'app id="org.example.thing" name="Thing"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "src/org.example.thing/manifest.kdl: missing entry" ]]
}

@test "a manifest without an id or a name says each is missing" {
  check 'app entry="thing"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": missing id"* ]]
  [[ "${output}" == *": missing name"* ]]
}

@test "an unknown property fails" {
  check 'app id="org.example.thing" name="Thing" entry="thing" colour="red"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": unknown property colour" ]]
}

@test "an id that is not a bundle id fails" {
  check 'app id="Thing" name="Thing" entry="thing"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": invalid id" ]]
}

@test "an entry with a slash, and one that is a dot, fail" {
  check 'app id="org.example.thing" name="Thing" entry="a/b"'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": invalid entry"* ]]

  check 'app id="org.example.thing" name="Thing" entry=".."'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": invalid entry"* ]]
}

@test "a name over 64 bytes fails" {
  check "app id=\"org.example.thing\" name=\"$(printf 'n%.0s' {1..65})\" entry=\"thing\""

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": invalid name" ]]
}

@test "an entry that the Makefile does not build fails" {
  check 'app id="org.example.thing" name="Thing" entry="other"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": entry other is not built by the Makefile" ]]
}

@test "an icon with no SVG in the bundle fails" {
  check 'app id="org.example.thing" name="Thing" entry="thing" icon="missing"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": icon missing has no SVG in src/org.example.thing/icons" ]]
}

@test "a manifest of two nodes, or one with an argument, is malformed" {
  check 'app id="org.example.thing" name="Thing" entry="thing"
app id="org.example.other" name="Other" entry="thing"'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": malformed node" ]]

  check 'app "thing" id="org.example.thing" name="Thing" entry="thing"'
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": malformed node" ]]
}

@test "opens=\"text\" passes" {
  check 'app id="org.example.thing" name="Thing" entry="thing" opens="text"'

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "any other value of opens is invalid" {
  check 'app id="org.example.thing" name="Thing" entry="thing" opens="image"'

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *": invalid opens" ]]
}
