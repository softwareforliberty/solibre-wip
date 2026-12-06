# Covers: display-core Q2, R54, R55, scene-workers Q2, seat-helper-split Q2; config-server Q2, R45
# shellcheck disable=SC2016 # The patterns hold make's variables.
#
# The fuzzers: a private Makefile goal that builds each harness with the
# fuzzer's instrumentation, links it the way libc++ needs, and runs it from a
# fresh copy of its committed corpus. Read from a dry run, without building.

# The harnesses, in the order the audit runs them.
harnesses=(fuzz_devices_from_core fuzz_devices_from_helper fuzz_processes_from_core
  fuzz_processes_from_helper fuzz_worker_from_core fuzz_worker_from_worker
  fuzz_app_from_app fuzz_app_from_worker fuzz_devices_open_path
  fuzz_property_values fuzz_text_layout fuzz_parse fuzz_kdl_round_trip
  fuzz_client_message fuzz_manifest fuzz_icon)

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src tests "${work}/"
}

# The goal's dry run, with the native C++ runtime and the native Unicode
# libraries taken as built: their sources are in the vendor folders, which this
# test has not.
dry_run_fuzz() {
  make -n -C "${work}" -o build/obj/stamps/libcxx-native \
    -o build/obj/stamps/libunibreak-native \
    -o build/obj/stamps/sheenbidi-native \
    -o build/obj/settings/native-cxx.cfg _fuzz "$@"
}

teardown() {
  rm -rf "${work}"
}

@test "_fuzz builds two harnesses over the KDL parser, one over the config server's decoder and none over a hand-written request decoder" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"fuzz_seat_"* ]]
  [[ "${output}" != *"shared/protocol.cc"* ]]
  [[ "${output}" == *"tests/org.solibre.kdl/fuzz/fuzz_parse.cc"* ]]
  [[ "${output}" == *"src/org.solibre.kdl/core/parser.cc"* ]]
  [[ "${output}" == *"tests/org.solibre.kdl/fuzz/fuzz_kdl_round_trip.cc"* ]]
  [[ "${output}" == *"src/org.solibre.kdl/core/writer.cc"* ]]
  [[ "${output}" == *"tests/org.solibre.config/fuzz/fuzz_client_message.cc"* ]]
  [[ "${output}" == *"src/org.solibre.config/core/protocol.cc"* ]]
}

# Covers: scene-workers Q2
@test "_fuzz builds a harness over each generated decoder, with the transport and its codec" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  local harness
  for harness in fuzz_devices_from_core fuzz_devices_from_helper \
    fuzz_processes_from_core fuzz_processes_from_helper \
    fuzz_worker_from_core fuzz_worker_from_worker \
    fuzz_app_from_app fuzz_app_from_worker; do
    [[ "${output}" == *"tests/org.solibre.display/fuzz/${harness}.cc"* ]]
  done
  # And one over the device helper's check of an `open` path, over the devices
  # decoder and the device helper's policy, and none over a seat decoder.
  [[ "${output}" == *"tests/org.solibre.display/fuzz/fuzz_devices_open_path.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/device-helper/core/policy.cc"* ]]
  [[ "${output}" != *"seat-helper/"* ]]
  [[ "${output}" == *"src/org.solibre.display/shared/transport.cc"* ]]
  [[ "${output}" != *"build/obj/protogen/protocol/seat.cc"* ]]
  [[ "${output}" == *"build/obj/protogen/protocol/devices.cc"* ]]
  [[ "${output}" == *"build/obj/protogen/protocol/processes.cc"* ]]
  [[ "${output}" == *"build/obj/protogen/protocol/worker.cc"* ]]
  [[ "${output}" == *"build/obj/protogen/protocol/app.cc"* ]]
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

  [[ "${output}" == *"cp tests/org.solibre.display/fuzz/corpus/fuzz_devices_from_core/"* ]]
  [[ "${output}" == *"cp tests/org.solibre.kdl/fuzz/corpus/fuzz_parse/"* ]]
  [[ "${output}" == *"cp tests/org.solibre.kdl/fuzz/corpus/fuzz_kdl_round_trip/"* ]]
  [[ "${output}" == *"cp tests/org.solibre.config/fuzz/corpus/fuzz_client_message/"* ]]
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
  for harness in kdl/fuzz/corpus/fuzz_parse \
    display/fuzz/corpus/fuzz_devices_from_core display/fuzz/corpus/fuzz_devices_from_helper \
    display/fuzz/corpus/fuzz_processes_from_core \
    display/fuzz/corpus/fuzz_processes_from_helper \
    display/fuzz/corpus/fuzz_worker_from_core display/fuzz/corpus/fuzz_worker_from_worker \
    display/fuzz/corpus/fuzz_app_from_app display/fuzz/corpus/fuzz_app_from_worker \
    display/fuzz/corpus/fuzz_devices_open_path \
    kdl/fuzz/corpus/fuzz_kdl_round_trip config/fuzz/corpus/fuzz_client_message; do
    folder="tests/org.solibre.${harness}"
    [[ -n "$(ls "${folder}")" ]]
  done
}

# Covers: scene-workers Q2
@test "each generated decoder's corpus holds a seed for every message the side sends" {
  # The codecs' test writes an id_<n> file for each message a side sends, and
  # for `hello`: the counts are those of the schemas' tables.
  local expected=(devices_from_core:3
    devices_from_helper:4 processes_from_core:7 processes_from_helper:4
    worker_from_core:24
    worker_from_worker:20 app_from_app:28 app_from_worker:23)
  local entry harness count seeds
  for entry in "${expected[@]}"; do
    harness="${entry%%:*}"
    count="${entry##*:}"
    seeds=("tests/org.solibre.display/fuzz/corpus/fuzz_${harness}"/*)
    [[ "${#seeds[@]}" -eq "${count}" ]]
  done
}

# Covers: seat-helper-split Q2
@test "the seat helper's harnesses and corpora are gone, and the device helper's remain" {
  [[ ! -e tests/org.solibre.display/fuzz/fuzz_seat_open_path.cc ]]
  [[ ! -e tests/org.solibre.display/fuzz/fuzz_seat_from_core.cc ]]
  [[ ! -e tests/org.solibre.display/fuzz/fuzz_seat_from_helper.cc ]]
  [[ ! -e tests/org.solibre.display/fuzz/corpus/fuzz_seat_from_core ]]
  [[ ! -e tests/org.solibre.display/fuzz/corpus/fuzz_seat_from_helper ]]
  [[ ! -e tests/org.solibre.display/fuzz/corpus/fuzz_seat_open_path ]]
  [[ ! -e tests/org.solibre.display/fuzz/fuzz_open_path.cc ]]
  [[ ! -e tests/org.solibre.display/fuzz/corpus/fuzz_open_path ]]
  grep -q 'devices::DecodeFromCore' tests/org.solibre.display/fuzz/fuzz_devices_open_path.cc
  grep -q 'device-helper/core/policy.h' tests/org.solibre.display/fuzz/fuzz_devices_open_path.cc
  run grep -c 'seat' tests/org.solibre.display/fuzz/fuzz_devices_open_path.cc
  [[ "${output}" -eq 0 ]]
}

# Covers: toolkit-demo Q2
@test "_fuzz builds a harness over the scene's value parsers, from a committed corpus" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.display/fuzz/fuzz_property_values.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/scene/values.cc"* ]]
  [[ "${output}" == *"cp tests/org.solibre.display/fuzz/corpus/fuzz_property_values/"* ]]
  [[ -n "$(ls tests/org.solibre.display/fuzz/corpus/fuzz_property_values)" ]]
}

# Covers: toolkit-demo Q2
@test "_fuzz builds a harness over the text layouter and the Unicode edge, from a committed corpus" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.display/display-worker/fuzz/fuzz_text_layout.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-worker/core/text_layout.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-worker/core/text_paragraph.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-worker/sys/unicode.cc"* ]]
  [[ "${output}" == *"cp tests/org.solibre.display/fuzz/corpus/fuzz_text_layout/"* ]]
  [[ -n "$(ls tests/org.solibre.display/fuzz/corpus/fuzz_text_layout)" ]]
}

# Covers: toolkit-demo Q2, audit-fixes R2
@test "the text layouter's harness links the native libunibreak and SheenBidi" {
  run dry_run_fuzz _fuzz-fuzz_text_layout

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-fsanitize=address,undefined "*"libunibreak-native/prefix/lib/libunibreak.a"*"libSheenBidi.a"* ]]
}

# Covers: desktop Q2
@test "_fuzz builds a harness over the manifest parser, from a committed corpus" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.display/fuzz/fuzz_manifest.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-core/core/manifest.cc"* ]]
  [[ "${output}" == *"src/org.solibre.kdl/core/parser.cc"* ]]
  [[ "${output}" == *"cp tests/org.solibre.display/fuzz/corpus/fuzz_manifest/"* ]]
  [[ -n "$(ls tests/org.solibre.display/fuzz/corpus/fuzz_manifest)" ]]
}

# Covers: desktop Q2
@test "_fuzz builds a harness over the icon decoder, from a committed corpus" {
  run dry_run_fuzz

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.toolkit/fuzz/fuzz_icon.cc"* ]]
  [[ "${output}" == *"src/org.solibre.toolkit/core/icons.cc"* ]]
  [[ "${output}" == *"cp tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon/"* ]]
  [[ -n "$(ls tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon)" ]]
}

# Covers: desktop Q2
@test "the manifest and icon harnesses read at most 4 KiB and 40 KiB, and each corpus holds a seed that is accepted and three that are not" {
  grep -q 'kMaxManifestBytes' tests/org.solibre.display/fuzz/fuzz_manifest.cc
  grep -q 'kMaxIconBytes' tests/org.solibre.toolkit/fuzz/fuzz_icon.cc
  grep -lq 'app id=' tests/org.solibre.display/fuzz/corpus/fuzz_manifest/*
  [[ "$(grep -L 'app id=' tests/org.solibre.display/fuzz/corpus/fuzz_manifest/* | wc -l)" -ge 3 ]]
  grep -lq 'TUPLTYPE RGB_ALPHA' tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon/*
  [[ "$(grep -L 'TUPLTYPE RGB_ALPHA' tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon/* | wc -l)" -ge 3 ]]
}

# Covers: fuzz-memory R16, R22
@test "_fuzz-programs builds every harness and lists each one it built, in the file FUZZ_BUILT names" {
  run dry_run_fuzz _fuzz-programs FUZZ_BUILT=/tmp/built-list

  [[ "${status}" -eq 0 ]]
  local harness
  for harness in "${harnesses[@]}"; do
    [[ "${output}" == *"echo ${harness} >> /tmp/built-list"* ]]
  done
}

# Covers: fuzz-memory R16, R22
@test "_print-fuzz-harnesses prints each harness, program, key file and seed folder, one a line, in the order they run" {
  run make -s -C "${work}" -o build/obj/stamps/libcxx-native \
    -o build/obj/stamps/libunibreak-native -o build/obj/stamps/sheenbidi-native \
    -o build/obj/settings/native-cxx.cfg _print-fuzz-harnesses

  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq "${#harnesses[@]}" ]]
  local index name fields
  for index in "${!harnesses[@]}"; do
    name="${harnesses[index]}"
    read -r -a fields <<<"${lines[index]}"
    [[ "${#fields[@]}" -eq 4 ]]
    [[ "${fields[0]}" == "${name}" ]]
    [[ "${fields[1]}" == */"${name}" ]]
    [[ "${fields[2]}" == *"fuzz-${name}.key" ]]
    [[ "${fields[3]}" == tests/org.solibre.*/fuzz/corpus/"${name}" ]]
  done
}
