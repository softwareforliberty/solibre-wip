# Covers: test-scaffolding Q3

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

# Writes the given text, a printf format, to a file of the given name.
write() {
  printf '%b' "$2" >"${work}/$1"
}

@test "the gate names neither kcov nor mull" {
  run grep -nE 'kcov|mull' scripts/check
  [[ "${status}" -eq 1 ]]
}

@test "the audit never names the init's sources" {
  run grep -n 'src/org.solibre.init' scripts/audit
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R10, R12
@test "a call with no rule prints the usage line and exits 2" {
  run scripts/check-lines.sh
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'usage: check-lines.sh r9|r12|class-block [<file>...]' ]]
}

# Covers: test-scaffolding R12
@test "an unknown rule prints the usage line and exits 2" {
  run scripts/check-lines.sh r99 "${work}/f"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == 'usage: check-lines.sh r9|r12|class-block [<file>...]' ]]
}

# Covers: test-scaffolding R12
@test "no file exits 0 and prints nothing" {
  run scripts/check-lines.sh class-block
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: test-scaffolding R10, R12
@test "class-block matches a path through class/block" {
  write f '"/class/block"\n'
  run scripts/check-lines.sh class-block "${work}/f"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R10, R12
@test "class-block does not match class_block" {
  write f 'class_block\n'
  run scripts/check-lines.sh class-block "${work}/f"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R12
@test "matches print as file, line number and line, in file then line order" {
  write a 'x\nclass/block one\ny\nclass/block two\n'
  write b 'class/block three\n'
  run scripts/check-lines.sh class-block "${work}/a" "${work}/b"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "${work}/a:2:class/block one
${work}/a:4:class/block two
${work}/b:1:class/block three" ]]
}
