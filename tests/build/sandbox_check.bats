# Covers: process-identities R18
#
# Needs `make build` first. sandbox-check is an x86-64 program, so this runs
# where one can: the audit runs it in the amd64 image, with the volume of
# intermediate files. Only the usage path is run here: under emulation the
# kernel refuses seccomp, so the cases themselves are the smoke test's.

bats_require_minimum_version 1.5.0

command=build/obj/bundles/org.solibre.sandbox/sandbox-check

setup() {
  [[ "$(uname -m)" == x86_64 ]] || skip "sandbox-check runs only on x86-64"
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

@test "an argument prints the usage line to stderr and exits 2" {
  run --separate-stderr "${command}" --help

  [[ "${status}" -eq 2 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "usage: sandbox-check" ]]
}

@test "any argument is refused, even an empty one" {
  run --separate-stderr "${command}" ""

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == "usage: sandbox-check" ]]
}

@test "the usage path writes no file" {
  cd "${work}"

  run "${OLDPWD}/${command}" x

  [[ "${status}" -eq 2 ]]
  [[ -z "$(ls -A "${work}")" ]]
}

# Covers: seat-helper-split R37
@test "the program holds the names of its seven cases, the path rules' last" {
  run bash -c "strings -n 8 '${command}' | grep -n -x -F -e 'allowed call runs' \
    -e 'listed call fails with its errno' -e 'unlisted call kills the process' \
    -e 'other thread is filtered' -e '32-bit call kills the process' \
    -e 'x32 call kills the process' \
    -e 'path rules refuse what they leave out' | cut -d: -f2-"

  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 7 ]]
  [[ "${lines[6]}" == "path rules refuse what they leave out" ]]
}
