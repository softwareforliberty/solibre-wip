# scripts/step-log: the summary of the time lines of any file, through its
# command line only.

# Each case's `run` sets output in its own subshell.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  log="${BATS_TEST_TMPDIR}/steps.log"
}

# Writes the given lines to the fixture log, one a line.
write_log() {
  printf '%s\n' "$@" >"${log}"
}

# Covers: step-log R14
@test "took lists the ended items of indented and plain time lines" {
  write_log \
    '[2026-12-05 10:00:00] start: a' \
    '[2026-12-05 10:00:03] ok: a (3 s)' \
    '  [2026-12-05 10:00:03] start: b' \
    '  [2026-12-05 10:00:09] ==> b failed (6 s)' \
    'some other line' '[2026-12-05 10:00:09] unrelated: c (9 s)'

  run scripts/step-log "${log}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'took: 6 s b\ntook: 3 s a' ]]
}

# Covers: step-log R14
@test "took lists the ten slowest items, slowest first" {
  local n written=()
  for n in {1..12}; do
    written+=("[2026-12-05 10:00:00] ok: item${n} (${n} s)")
  done
  write_log "${written[@]}"

  run scripts/step-log "${log}"

  [[ "${#lines[@]}" -eq 10 ]]
  [[ "${lines[0]}" == 'took: 12 s item12' ]]
  [[ "${lines[9]}" == 'took: 3 s item3' ]]
}

# Covers: step-log R18
@test "input with no time line prints nothing and exits 0" {
  write_log 'nothing here' 'nor here'

  run scripts/step-log "${log}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: step-log R14
@test "a dash reads standard input" {
  run scripts/step-log - <<<'[2026-12-05 10:00:09] ok: x (4 s)'

  [[ "${output}" == 'took: 4 s x' ]]
}

# Covers: step-log R14
@test "files are read in turn" {
  write_log '[2026-12-05 10:00:09] ok: one (1 s)'
  printf '%s\n' '[2026-12-05 10:00:09] ok: two (2 s)' >"${log}.2"

  run scripts/step-log "${log}" "${log}.2"

  [[ "${output}" == $'took: 2 s two\ntook: 1 s one' ]]
}

# Covers: step-log R14, R15
@test "a start with no end line is listed under no end with its time, oldest first" {
  write_log \
    '[2026-12-05 10:00:00] start: step 1.2 3-4 make one' \
    '[2026-12-05 10:00:01] start: step 1.2 3-5 make two' \
    '[2026-12-05 10:00:02] start: wait 1.2 3-6 /work/gate held by x pid 9' \
    '[2026-12-05 10:00:03] ok: step 1.2 3-5 make two (2 s)'

  run scripts/step-log "${log}"

  [[ "${output}" == $'no end: [2026-12-05 10:00:00] step 1.2 3-4 make one\nno end: [2026-12-05 10:00:02] wait 1.2 3-6 /work/gate held by x pid 9\ntook: 2 s step 1.2 3-5 make two\ncommand: 1 x, 2 s, at most 2 s: make two' ]]
}

# Covers: step-log R15
@test "step-log names pair by item id, whatever the command" {
  write_log \
    '[2026-12-05 10:00:00] start: step 1.2 3-4 make same' \
    '[2026-12-05 10:00:01] start: step 1.2 3-5 make same' \
    '[2026-12-05 10:00:03] ok: step 1.2 3-5 make same (2 s)'

  run scripts/step-log "${log}"

  [[ "${lines[0]}" == 'no end: [2026-12-05 10:00:00] step 1.2 3-4 make same' ]]
  [[ "${lines[2]}" == 'command: 1 x, 2 s, at most 2 s: make same' ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

# Covers: step-log R15
@test "other names pair by name, the earliest start first" {
  local name='build the-dev-amd64:0123456789ab root filesystem'
  write_log \
    "[2026-12-05 10:00:00] start: ${name}" \
    "[2026-12-05 10:00:05] start: ${name}" \
    "[2026-12-05 10:00:07] ok: ${name} (7 s)"

  run scripts/step-log "${log}"

  [[ "${lines[0]}" == "no end: [2026-12-05 10:00:05] ${name}" ]]
  [[ "${lines[1]}" == "took: 7 s ${name}" ]]
}

# Covers: step-log R15
@test "a name of the wrong shape has no id and pairs by name" {
  write_log \
    '[2026-12-05 10:00:00] start: step x.y 3-4 make one' \
    '[2026-12-05 10:00:01] start: step 1.2 3-4 make one' \
    '[2026-12-05 10:00:02] ok: step x.y 3-4 make one (2 s)'

  run scripts/step-log "${log}"

  [[ "${lines[0]}" == 'no end: [2026-12-05 10:00:01] step 1.2 3-4 make one' ]]
  [[ "${lines[1]}" == 'took: 2 s step x.y 3-4 make one' ]]
}

# Covers: step-log R15
@test "an end line with no start line still counts under took and command" {
  write_log '[2026-12-05 10:00:09] ok: step 1.2 3-4 make lost (9 s)'

  run scripts/step-log "${log}"

  [[ "${output}" == $'took: 9 s step 1.2 3-4 make lost\ncommand: 1 x, 9 s, at most 9 s: make lost' ]]
}

# Covers: step-log R14
@test "a failed check's end line ending in a colon counts under took, not no end" {
  write_log \
    '[2026-12-05 10:00:00] start: c++ lint' \
    '[2026-12-05 10:01:00] ==> c++ lint failed (60 s):' \
    'its output'

  run scripts/step-log "${log}"

  [[ "${output}" == 'took: 60 s c++ lint' ]]
}

# Prints the lines of the last run's output that start with the given section.
section() {
  grep "^$1: " <<<"${output}" || true
}

# Covers: step-log R14
@test "command groups ended steps by kind and command, most total seconds first" {
  write_log \
    '[2026-12-05 10:00:07] ok: step 1.2 3-1 make make build (7 s)' \
    '[2026-12-05 10:00:10] ==> step 1.2 3-2 make make build failed (3 s)' \
    '[2026-12-05 10:00:14] ok: step 1.2 3-3 make make test (4 s)' \
    '[2026-12-05 10:00:15] ok: step 1.2 3-4 shared ls /store (1 s)' \
    '[2026-12-05 10:00:16] start: step 1.2 3-5 make make never-ended' \
    '[2026-12-05 10:00:17] ok: build 1.2 3-6 --amd64 (50 s)' \
    '[2026-12-05 10:00:18] ok: wait 1.2 3-7 /work/gate held by x pid 9 (60 s)'

  run scripts/step-log "${log}"

  [[ "$(section command)" == $'command: 2 x, 10 s, at most 7 s: make make build\ncommand: 1 x, 4 s, at most 4 s: make make test\ncommand: 1 x, 1 s, at most 1 s: shared ls /store' ]]
}

# Covers: step-log R14
@test "command lists the ten with the most total seconds and breaks ties by name" {
  local n written=()
  for n in {1..12}; do
    written+=("[2026-12-05 10:00:00] ok: step 1.2 3-${n} make c$(printf '%02d' "${n}") (5 s)")
  done
  write_log "${written[@]}"

  run scripts/step-log "${log}"

  mapfile -t lines <<<"$(section command)"
  [[ "${#lines[@]}" -eq 10 ]]
  [[ "${lines[0]}" == 'command: 1 x, 5 s, at most 5 s: make c01' ]]
  [[ "${lines[9]}" == 'command: 1 x, 5 s, at most 5 s: make c10' ]]
}

# Covers: step-log R14
@test "waited groups ended hold waits by what they waited for" {
  write_log \
    '[2026-12-05 10:00:07] ok: wait 1.2 3-1 /work/gate held by a pid 9 (7 s)' \
    '[2026-12-05 10:00:10] ==> wait 1.2 3-2 /work/gate held by b pid 8 failed (2 s)' \
    '[2026-12-05 10:00:11] ok: wait 1.2 3-3 the image held by c pid 5 (30 s)' \
    '[2026-12-05 10:00:12] start: wait 1.2 3-4 /work/gate held by c pid 6'

  run scripts/step-log "${log}"

  [[ "$(section waited)" == $'waited: 1 x, 30 s: the image\nwaited: 2 x, 9 s: /work/gate' ]]
}

# Covers: step-log R14
@test "an empty section is left out" {
  write_log '[2026-12-05 10:00:07] ok: step 1.2 3-1 make x (7 s)'

  run scripts/step-log "${log}"

  [[ -z "$(section waited)" ]]
  [[ -z "$(section 'no end')" ]]
  [[ -n "$(section command)" ]]
}

# Covers: step-log R16
@test "--run counts only the timed items of that run" {
  write_log \
    '[2026-12-05 10:00:00] start: step 1.2 3-1 make one' \
    '[2026-12-05 10:00:01] start: step 9.9 3-2 make other' \
    '[2026-12-05 10:00:02] ok: step 9.9 3-2 make other (1 s)' \
    '[2026-12-05 10:00:03] ok: step 1.2 3-4 make mine (3 s)' \
    '[2026-12-05 10:00:04] start: c++ lint' \
    '[2026-12-05 10:00:05] ok: c++ lint (60 s)' \
    '[2026-12-05 10:00:06] ok: wait 1.2 3-5 /work/gate held by x pid 9 (5 s)'

  run scripts/step-log --run 1.2 "${log}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'no end: [2026-12-05 10:00:00] step 1.2 3-1 make one\ntook: 5 s wait 1.2 3-5 /work/gate held by x pid 9\ntook: 3 s step 1.2 3-4 make mine\ncommand: 1 x, 3 s, at most 3 s: make mine\nwaited: 1 x, 5 s: /work/gate' ]]
}

# Covers: step-log R16
@test "--run with a run that has no item prints nothing" {
  write_log '[2026-12-05 10:00:03] ok: step 1.2 3-4 make mine (3 s)'

  run scripts/step-log --run 7.7 "${log}"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: step-log R17
@test "an unknown option prints the usage line and exits 2" {
  run --separate-stderr scripts/step-log --bogus "${log}"

  [[ "${status}" -eq 2 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == 'usage: step-log [--run <id>] [<file>...]' ]]
}

# Covers: step-log R17
@test "--run with no value prints the usage line and exits 2" {
  run --separate-stderr scripts/step-log --run

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == 'usage: step-log [--run <id>] [<file>...]' ]]
}

# Covers: step-log R17
@test "unreadable files name the first one, exit 1 and print nothing on stdout" {
  write_log '[2026-12-05 10:00:09] ok: x (4 s)'

  run --separate-stderr scripts/step-log "${log}" "${log}.no1" "${log}.no2"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "step-log: cannot read ${log}.no1" ]]
}

# Covers: step-log R17
@test "a folder named as a file is unreadable, as a missing file is" {
  write_log '[2026-12-05 10:00:09] ok: x (4 s)'

  run --separate-stderr scripts/step-log "${log}" "${BATS_TEST_TMPDIR}"

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "step-log: cannot read ${BATS_TEST_TMPDIR}" ]]
}

# Covers: step-log R14
@test "-- ends the options, so a file may be named like one" {
  write_log '[2026-12-05 10:00:00] start: x'
  cp "${log}" "${BATS_TEST_TMPDIR}/-odd"

  run --separate-stderr scripts/step-log -- "${BATS_TEST_TMPDIR}/-odd"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'no end: [2026-12-05 10:00:00] x'* ]]
}

# Writes an instance command that prints time lines, or fails, in place of
# scripts/instance, and makes step-log use it.
fake_instance() {
  # shellcheck disable=SC2016 # The fake's own shell expands the $1.
  printf '%s\n' '#!/bin/sh' '[ "$1" = log ] || exit 64' "$1" >"${BATS_TEST_TMPDIR}/instance"
  chmod +x "${BATS_TEST_TMPDIR}/instance"
  export INSTANCE_CLI="${BATS_TEST_TMPDIR}/instance"
}

# Covers: step-log R14
@test "with no file it reads what scripts/instance log prints" {
  fake_instance 'echo "[2026-12-05 10:00:09] ok: viaInstance (4 s)"'

  run scripts/step-log

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'took: 4 s viaInstance' ]]
}

# Covers: step-log R17
@test "when scripts/instance log fails it prints nothing on stdout and exits with its status" {
  fake_instance 'echo "[2026-12-05 10:00:09] ok: partial (4 s)"; echo "instance: not running" >&2; exit 3'

  run --separate-stderr scripts/step-log

  [[ "${status}" -eq 3 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == 'instance: not running' ]]
}

# Covers: step-log Q2
@test "an 8 MiB step log is summarised in at most 10 seconds" {
  awk 'BEGIN {
    for (i = 1; i <= 50000; i++) {
      printf "[2026-12-05 10:00:00] start: step 1.2 %d-%d make make target%d with some arguments\n", i, i, i % 97
      printf "[2026-12-05 10:00:01] ok: step 1.2 %d-%d make make target%d with some arguments (%d s)\n", i, i, i % 97, i % 13
    }
  }' >"${log}"
  [[ "$(stat -c %s "${log}" 2>/dev/null || stat -f %z "${log}")" -ge 8388608 ]]
  local began="${SECONDS}"

  run scripts/step-log "${log}"

  [[ "${status}" -eq 0 ]]
  ((SECONDS - began <= 10))
}
