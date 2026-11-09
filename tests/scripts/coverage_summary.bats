# Covers: test-scaffolding R16

setup() {
  python=/opt/solibre-python/bin/python
  dir="${BATS_TEST_TMPDIR}/shell"
}

# Writes a kcov coverage.json under the given bats.<hash> folder.
write_coverage() {
  mkdir -p "${dir}/$1"
  printf '{"percent_covered": "%s", "total_lines": %s}\n' "$2" "$3" \
    >"${dir}/$1/coverage.json"
}

@test "the summary line holds the percent, the lines and the report" {
  write_coverage bats.abc 87.2 328
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "shell coverage: 87.2% of 328 lines; report: ${dir}/index.html" ]]
}

@test "the percent is shown to one decimal" {
  write_coverage bats.abc 87.25 4
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${output}" == "shell coverage: 87.2% of 4 lines;"* ]]
}

@test "no coverage.json fails and says so" {
  mkdir -p "${dir}"
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "expected one coverage.json under ${dir}, found 0" ]]
}

@test "two coverage.json files fail and say so" {
  write_coverage bats.abc 87.2 328
  write_coverage bats.def 50.0 10
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "expected one coverage.json under ${dir}, found 2" ]]
}

@test "a coverage.json outside a bats folder is not counted" {
  write_coverage other 87.2 328
  run "${python}" scripts/coverage_summary.py "${dir}"
  [[ "${status}" -eq 1 ]]
}

@test "a call with no folder prints the usage and exits 2" {
  run "${python}" scripts/coverage_summary.py
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: coverage_summary.py DIR" ]]
}
