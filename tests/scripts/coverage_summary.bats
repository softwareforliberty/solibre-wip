# Covers: test-scaffolding R16; gate-speed R13

setup() {
  python=/opt/solibre-python/bin/python
  dir="${BATS_TEST_TMPDIR}/shell"
}

# Writes a kcov coverage.json under the given folder: kcov-merged for the
# report kcov --merge writes, bats.<hash> for one run's.
write_coverage() {
  mkdir -p "${dir}/$1"
  printf '{"percent_covered": "%s", "total_lines": %s}\n' "$2" "$3" \
    >"${dir}/$1/coverage.json"
}

@test "the summary line holds the percent, the lines and the report" {
  write_coverage kcov-merged 87.2 328
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "shell coverage: 87.2% of 328 lines; report: ${dir}/index.html" ]]
}

@test "the percent is shown to one decimal" {
  write_coverage kcov-merged 87.25 4
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${output}" == "shell coverage: 87.2% of 4 lines;"* ]]
}

@test "no merged coverage.json fails and says so" {
  mkdir -p "${dir}"
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "expected kcov-merged/coverage.json under ${dir}" ]]
}

@test "one run's report is not counted, as it is not merged" {
  write_coverage bats.abc 87.2 328
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 1 ]]
}

@test "a call with no folder prints the usage and exits 2" {
  run "${python}" scripts/coverage_summary.py
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: coverage_summary.py DIR" ]]
}
