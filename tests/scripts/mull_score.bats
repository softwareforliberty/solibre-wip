# Covers: test-scaffolding R19

setup() {
  python=/opt/solibre-python/bin/python
  report="${BATS_TEST_TMPDIR}/report.json"
  src="src/org.solibre.init/core/x.c"
}

# Writes an Elements report for $src from "line:column:mutator:status" words.
write_report() {
  local spec comma="" json=""
  for spec in "$@"; do
    IFS=: read -r line column mutator status <<<"${spec}"
    json+="${comma}{\"mutatorName\":\"${mutator}\",\"location\":{\"start\":"
    json+="{\"line\":${line},\"column\":${column}}},\"status\":\"${status}\"}"
    comma=","
  done
  printf '{"files":{"/os/%s":{"mutants":[%s]}}}\n' "${src}" "${json}" \
    >"${report}"
}

# Scores the report of core/test_x with the given minimum, against no list.
score() {
  run "${python}" scripts/mull_score.py "${report}" core/test_x \
    "${BATS_TEST_TMPDIR}/none.txt" "${1:-80}" "${src}"
}

@test "a missing report file scores as no mutants" {
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 0 mutants (0 excluded)" ]]
}

@test "100.0 when no mutant is counted" {
  write_report
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 0 mutants (0 excluded)" ]]
}

@test "80.0 passes" {
  write_report "1:1:a:Killed" "2:1:a:Timeout" "3:1:a:Killed" "4:1:a:Killed" \
    "5:1:a:Survived"
  score
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 80.0% of 5 mutants (0 excluded)" ]]
}

@test "79.9 fails, the score floored" {
  local specs=() i
  for i in $(seq 1 163); do specs+=("${i}:1:a:Killed"); done
  for i in $(seq 164 204); do specs+=("${i}:1:a:Survived"); done
  write_report "${specs[@]}"
  score
  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "core/test_x: 79.9% of 204 mutants (0 excluded)" ]]
}

@test "a survived mutant is a survivor" {
  write_report "1:1:a:Killed" "2:1:a:Survived"
  score 50
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 50.0% of 2 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:2:1: a" ]]
}

@test "a not covered mutant is a survivor" {
  write_report "1:1:a:Killed" "2:1:a:NoCoverage"
  score 50
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "${src}:2:1: a" ]]
}

@test "any other status counts as killed" {
  write_report "1:1:a:Killed" "2:1:a:Timeout" "3:1:a:Crashed" "4:1:a:Error"
  score 100
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 4 mutants (0 excluded)" ]]
}

@test "the survivors come sorted by line, column then mutator" {
  write_report "9:1:cxx_b:Survived" "3:7:cxx_a:Survived" \
    "3:2:cxx_z:Survived" "3:2:cxx_c:Survived"
  score 0
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 0.0% of 4 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:3:2: cxx_c" ]]
  [[ "${lines[2]}" == "${src}:3:2: cxx_z" ]]
  [[ "${lines[3]}" == "${src}:3:7: cxx_a" ]]
  [[ "${lines[4]}" == "${src}:9:1: cxx_b" ]]
  [[ "${#lines[@]}" -eq 5 ]]
}

@test "only the program's source is scored" {
  printf '{"files":{"/os/%s":{"mutants":[]},"/os/src/other.c":{"mutants":[{"mutatorName":"a","location":{"start":{"line":1,"column":1}},"status":"Survived"}]}}}\n' \
    "${src}" >"${report}"
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 0 mutants (0 excluded)" ]]
}
