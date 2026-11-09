# Covers: test-scaffolding Q3

setup() {
  work="$(mktemp -d)"
  tab=$'\t'
}

teardown() {
  rm -rf "${work}"
}

# Writes the given text, with backslash escapes expanded, to a file of the
# given name.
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

# Covers: test-scaffolding Q3
@test "the audit names a compiler only on MULL_CC's line" {
  run grep -nE 'gcc|clang' scripts/audit
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == *MULL_CC=* ]]
}

# Covers: test-scaffolding Q3
@test "the audit names both Makefile targets for the C test programs" {
  run grep -c -e '_c-test-programs' -e '_print-test-programs' scripts/audit
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -ge 2 ]]
}

# Covers: test-scaffolding R14
@test "the gate and the audit list the same bats files" {
  gate="$(grep '^readonly BATS_PATHSPEC=' scripts/check)"
  audit="$(grep '^readonly BATS_PATHSPEC=' scripts/audit)"
  [[ -n "${gate}" ]]
  [[ "${gate}" == "${audit}" ]]
}

# Covers: test-scaffolding R6
@test "no other script holds the r9 or r12 patterns" {
  run grep -rlF -e 'losetup' -e '(applications|components' scripts \
    --exclude=check-lines.sh
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R6
@test "no other script holds the class/block pattern but the gate's check name" {
  run bash -c "grep -rhF 'class/block' scripts --exclude=check-lines.sh \
    | sed 's|class/block only in blockdev.c||' | grep -F 'class/block'"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R6
@test "the gate has no forbid_ function" {
  run grep -n 'forbid_' scripts/check
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R12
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

# Covers: test-scaffolding R11, R12
@test "a missing file is an error, not a pass" {
  run scripts/check-lines.sh class-block "${work}/missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}/missing" ]]
}

# Covers: test-scaffolding R11, R12
@test "a folder is an error, not a pass" {
  run scripts/check-lines.sh class-block "${work}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}" ]]
}

# Covers: test-scaffolding R11, R12
@test "a match before an unreadable file prints the match and exits 2" {
  write f 'class/block\n'
  run scripts/check-lines.sh class-block "${work}/f" "${work}/missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "${work}/f:1:class/block
check-lines.sh: cannot read ${work}/missing" ]]
}

# Covers: test-scaffolding R11, R12
@test "a match after an unreadable file prints the match and exits 2" {
  write f 'class/block\n'
  run scripts/check-lines.sh class-block "${work}/missing" "${work}/f"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}/missing
${work}/f:1:class/block" ]]
}

# Prints the line to a file and runs the rule over it.
check_line() {
  write f "$2\n"
  run scripts/check-lines.sh "$1" "${work}/f"
}

# Covers: test-scaffolding R8, R12
@test "r9 matches /system/x" {
  check_line r9 '/system/x'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches system/" {
  check_line r9 'system/'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches a make variable before /volumes" {
  check_line r9 "\$(OBJ)/volumes"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches x/users/" {
  check_line r9 'x/users/'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches # see /library/logs" {
  check_line r9 '# see /library/logs'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match /opt/systemd-boot-x64" {
  check_line r9 '/opt/systemd-boot-x64'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match systemd/" {
  check_line r9 'systemd/'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match /usersx" {
  check_line r9 '/usersx'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match my-library/" {
  check_line r9 'my-library/'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match a make variable named after a path" {
  check_line r9 "\$(SOLIBRE_PATH_SYSTEM)"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --privileged x" {
  check_line r12 "${tab}docker run --privileged x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then mount -o loop a b" {
  check_line r12 "${tab}mount -o loop a b"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --cap-add SYS_ADMIN x" {
  check_line r12 "${tab}docker run --cap-add SYS_ADMIN x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --device /dev/loop0 x" {
  check_line r12 "${tab}docker run --device /dev/loop0 x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then losetup -f" {
  check_line r12 "${tab}losetup -f"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then sudo mount a b" {
  check_line r12 "${tab}sudo mount a b"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match # mount in a comment" {
  check_line r12 '# mount in a comment'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match a line led by a space" {
  check_line r12 ' mount'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then umount a" {
  check_line r12 "${tab}umount a"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then foo_mount" {
  check_line r12 "${tab}foo_mount"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then docker run --mount x" {
  check_line r12 "${tab}docker run --mount x"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then a make variable named MOUNT" {
  check_line r12 "${tab}\$(MOUNT)"
  [[ "${status}" -eq 0 ]]
}
