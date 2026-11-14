# Covers: display-core Q2, R54, R55
# shellcheck disable=SC2016 # The patterns hold make's variables.
#
# The fuzzers: a private Makefile goal that builds each harness with the
# fuzzer's instrumentation, links it the way libc++ needs, and runs it from a
# fresh copy of its committed corpus. Read from a dry run, without building.

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src tests "${work}/"
}

# The goal's dry run, with the native C++ runtime taken as built: its sources
# are in the vendor volumes, which this test has not.
dry_run_fuzz() {
  make -n -C "${work}" -o build/obj/stamps/libcxx-native \
    -o build/obj/settings/native-cxx.cfg _fuzz "$@"
}

teardown() {
  rm -rf "${work}"
}

@test "_fuzz builds a harness over the helper's request decoder and one over the KDL parser" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.display/fuzz/fuzz_seat_request.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/shared/protocol.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/seat-helper/core/policy.cc"* ]]
  [[ "${output}" == *"tests/org.solibre.kdl/fuzz/fuzz_parse.cc"* ]]
  [[ "${output}" == *"src/org.solibre.kdl/core/parser.cc"* ]]
}

@test "_fuzz compiles with the fuzzer's instrumentation and the sanitizers, and links the fuzzer archive then libstdc++" {
  run dry_run_fuzz

  [[ "${output}" == *"--config="*"native-cxx.cfg"* ]]
  [[ "${output}" == *"-fsanitize=fuzzer-no-link,address,undefined"* ]]
  [[ "${output}" == *"-fno-sanitize-recover=undefined"* ]]
  [[ "${output}" == *" -fsanitize=address,undefined -stdlib=libc++ "* ]]
  [[ "${output}" =~ libclang_rt\.fuzzer-[a-z0-9_]+\.a\ /usr/lib/[a-z0-9_]+-linux-gnu/libstdc\+\+\.so\.6 ]]
}

@test "_fuzz runs each harness for 60 seconds from a fresh copy of its corpus" {
  run dry_run_fuzz

  [[ "${output}" == *"cp tests/org.solibre.display/fuzz/corpus/fuzz_seat_request/"* ]]
  [[ "${output}" == *"cp tests/org.solibre.kdl/fuzz/corpus/fuzz_parse/"* ]]
  [[ "${output}" == *"-max_total_time=60 -timeout=10 "* ]]
}

@test "the time each harness runs can be given" {
  run dry_run_fuzz FUZZ_TIME=5

  [[ "${output}" == *"-max_total_time=5 "* ]]
}

# Covers: display-core Q2
@test "the Makefile has no public fuzz or display test target" {
  run grep -nE '^(fuzz|test-display|\.PHONY: (fuzz|test-display))' "${work}/Makefile"

  [[ "${status}" -eq 1 ]]
}

@test "each harness has a committed seed corpus that the fuzzer can start from" {
  local harness folder
  for harness in display/fuzz/corpus/fuzz_seat_request kdl/fuzz/corpus/fuzz_parse; do
    folder="tests/org.solibre.${harness}"
    [[ -n "$(ls "${folder}")" ]]
  done
}
