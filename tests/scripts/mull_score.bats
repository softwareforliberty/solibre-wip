# Covers: test-scaffolding R19, R28

setup() {
  python=/opt/solibre-python/bin/python
  report="${BATS_TEST_TMPDIR}/report.json"
  list="${BATS_TEST_TMPDIR}/equivalent-mutants.txt"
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

# Writes the list from the given lines.
write_list() {
  printf '%s\n' "$@" >"${list}"
}

# Scores the report of core/test_x with the given minimum, against the list
# (a missing file when none is written).
score() {
  run "${python}" scripts/mull_score.py score "${report}" core/test_x \
    "${list}" "${1:-80}" "${src}"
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
  # 399 of 499 is 79.96%, which rounding would print as 80.0.
  local specs=() i
  for ((i = 1; i <= 399; i++)); do specs+=("${i}:1:a:Killed"); done
  for ((i = 400; i <= 499; i++)); do specs+=("${i}:1:a:Survived"); done
  write_report "${specs[@]}"
  score
  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "core/test_x: 79.9% of 499 mutants (0 excluded)" ]]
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

@test "a malformed line fails with its number and the expected form" {
  write_report "1:1:cxx_a:Killed"
  write_list "# fine" "${src}:3:4: cxx_a: why" "${src}:3:4 cxx_a"
  score
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "equivalent-mutants.txt:3: expected <source>:<line>:<column>: <mutator>: <reason>" ]]
}

@test "a line with no reason is malformed" {
  write_report "1:1:cxx_a:Killed"
  write_list "${src}:3:4: cxx_a: "
  score
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "equivalent-mutants.txt:1: expected "* ]]
}

@test "blank lines and comments are ignored" {
  write_report "1:1:cxx_a:Killed"
  write_list "" "# a note" "  "
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 1 mutants (0 excluded)" ]]
}

@test "a listed survivor is excluded" {
  write_report "1:1:cxx_a:Killed" "2:3:cxx_b:Survived"
  write_list "${src}:2:3: cxx_b: no behaviour changes"
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 1 mutants (1 excluded)" ]]
}

@test "a listed killed mutant is an unused exclusion and still counts" {
  write_report "1:1:cxx_a:Killed" "2:3:cxx_b:Survived"
  write_list "${src}:1:1: cxx_a: reason"
  score
  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "core/test_x: 50.0% of 2 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:2:3: cxx_b" ]]
  [[ "${lines[2]}" == "unused exclusion: ${src}:1:1: cxx_a" ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

@test "a repeated line is an unused exclusion" {
  write_report "2:3:cxx_b:Survived"
  write_list "${src}:2:3: cxx_b: reason" "${src}:2:3: cxx_b: again"
  score
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 100.0% of 0 mutants (1 excluded)" ]]
  [[ "${lines[1]}" == "unused exclusion: ${src}:2:3: cxx_b" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a line for another source is no unused exclusion of this one" {
  write_report "2:3:cxx_b:Survived"
  write_list "src/other.c:1:1: cxx_c: reason"
  score 0
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 0.0% of 1 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:2:3: cxx_b" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "the unused lines follow the survivors in file order" {
  write_report "3:2:cxx_c:Survived"
  write_list "${src}:5:5: cxx_q: reason" "${src}:1:1: cxx_p: reason"
  score 0
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == "${src}:3:2: cxx_c" ]]
  [[ "${lines[2]}" == "unused exclusion: ${src}:5:5: cxx_q" ]]
  [[ "${lines[3]}" == "unused exclusion: ${src}:1:1: cxx_p" ]]
}

@test "a missing list excludes nothing" {
  write_report "2:3:cxx_b:Survived"
  score
  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "core/test_x: 0.0% of 1 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:2:3: cxx_b" ]]
}

@test "check-list names the unused lines of none of the sources" {
  write_list "${src}:1:1: cxx_a: reason" "src/other.c:1:1: cxx_c: reason"
  run "${python}" scripts/mull_score.py check-list "${list}" "${src}" src/more.c
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "unused exclusion: src/other.c:1:1: cxx_c" ]]
}

@test "check-list fails on a malformed line" {
  write_list "nonsense"
  run "${python}" scripts/mull_score.py check-list "${list}" "${src}"
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "equivalent-mutants.txt:1: expected "* ]]
}

@test "check-list prints nothing for a missing list" {
  run "${python}" scripts/mull_score.py check-list "${list}" "${src}"
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a call with a missing argument prints the usage, not a traceback" {
  run "${python}" scripts/mull_score.py score "${report}" core/test_x
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"usage: mull_score.py"* ]]
  [[ "${output}" != *Traceback* ]]
}

@test "check-list with no source prints the usage" {
  run "${python}" scripts/mull_score.py check-list "${list}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"usage: mull_score.py"* ]]
}

# Writes a report of two sources, each with the mutants of "line:column:mutator:
# status" words given before the "--" (the first source) and after it.
write_two_reports() {
  local specs=() spec comma json="" file="${src}" other="src/org.solibre.x/y.cc"
  for spec in "$@"; do
    if [[ "${spec}" == -- ]]; then
      json+="]},\"/os/${other}\":{\"mutants\":["
      comma=""
      continue
    fi
    IFS=: read -r line column mutator status <<<"${spec}"
    json+="${comma}{\"mutatorName\":\"${mutator}\",\"location\":{\"start\":"
    json+="{\"line\":${line},\"column\":${column}}},\"status\":\"${status}\"}"
    comma=","
  done
  printf '{"files":{"/os/%s":{"mutants":[%s]}}}\n' "${file}" "${json}" \
    >"${report}"
}

@test "the mutants of every source a program names are scored together" {
  write_two_reports "1:1:cxx_a:Killed" "2:2:cxx_b:Survived" -- \
    "3:3:cxx_c:Killed" "4:4:cxx_d:Killed"
  run "${python}" scripts/mull_score.py score "${report}" core/test_x \
    "${list}" 70 "${src},src/org.solibre.x/y.cc"
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "core/test_x: 75.0% of 4 mutants (0 excluded)" ]]
  [[ "${lines[1]}" == "${src}:2:2: cxx_b" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a source the program does not name is left out of the scores" {
  write_two_reports "1:1:cxx_a:Killed" -- "3:3:cxx_c:Survived"
  score
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 1 mutants (0 excluded)" ]]
}

@test "each source of a program has its own exclusions" {
  write_two_reports "1:1:cxx_a:Survived" -- "3:3:cxx_c:Survived"
  write_list "${src}:1:1: cxx_a: reason" \
    "src/org.solibre.x/y.cc:3:3: cxx_c: reason"
  run "${python}" scripts/mull_score.py score "${report}" core/test_x \
    "${list}" 80 "${src},src/org.solibre.x/y.cc"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "core/test_x: 100.0% of 0 mutants (2 excluded)" ]]
}

@test "check-list reads the sources of a comma-separated argument" {
  write_list "${src}:1:1: cxx_a: reason" "src/other.c:1:1: cxx_c: reason"
  run "${python}" scripts/mull_score.py check-list "${list}" \
    "${src},src/other.c"
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}
