# scripts/step-log: the summary of the time lines of any file, through its
# command line only.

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
