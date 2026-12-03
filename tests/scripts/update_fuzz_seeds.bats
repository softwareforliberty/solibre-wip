# Covers: scene-workers Q2
# shellcheck disable=SC2016 # The expressions in single quotes are make's.
#
# The goal that rewrites the fuzzers' seed corpora, read without running it: it
# builds the codecs' test, runs it with WRITE_SEEDS, and replaces the corpus of
# each generated decoder's harness with what it wrote. It is not part of the
# gate or the audit.

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src tests "${work}/"
  mkdir "${work}/scripts"
  cp scripts/checkout-suffix.sh scripts/checkout-id.sh scripts/gate-folder.sh "${work}/scripts/"
  # Folders that make writes its flag files in while it reads the Makefile,
  # which a dry run doesn't make.
  mkdir -p "${work}/build/obj/settings" \
    "${work}/build/obj/tests/gate/display-protocol"
  local pin
  for pin in vendor/*/*/; do
    mkdir -p "${work}/${pin}src"
    touch "${work}/${pin}src/.get-version"
  done
}

teardown() {
  rm -rf "${work}"
}

@test "update-fuzz-seeds runs the codecs' test with a folder to write the seeds in" {
  run make -n -C "${work}" _update-fuzz-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"WRITE_SEEDS=build/obj/fuzz-seeds-new "* ]]
  [[ "${output}" == *"display-protocol/test_codecs"* ]]
}

@test "update-fuzz-seeds replaces the corpus of each harness the test wrote" {
  run make -n -C "${work}" _update-fuzz-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/org.solibre.display/fuzz/corpus"* ]]
  [[ "${output}" == *'cp -R $harness '* || "${output}" == *'cp -R "$harness"'* ]]
}

@test "update-fuzz-seeds leaves the other harnesses' corpora alone" {
  run bash -c "grep -n 'rm -rf .*SEEDS_CORPORA' ${work}/Makefile"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'/$$(basename $$harness)'* ]]
}

@test "the host's update-fuzz-seeds runs the container's goal" {
  run make -n -C "${work}" update-fuzz-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"_update-fuzz-seeds"* ]]
}

@test "only the seeds goal writes seeds" {
  run bash -c "grep -n 'WRITE_SEEDS' Makefile | grep -v ':[[:space:]]*#'"

  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 1 ]]
}

@test "update-fuzz-seeds deletes no corpus when the test wrote no seeds" {
  run make -n -C "${work}" _update-fuzz-seeds
  [[ "${status}" -eq 0 ]]
  # The recipe's loops, run by hand over a folder of seeds that is empty.
  local loops=()
  while IFS= read -r line; do
    [[ "${line}" == *"no seeds were written"* ]] && loops+=("${line}")
  done <<<"${output}"
  [[ "${#loops[@]}" -eq 1 ]]
  mkdir -p "${work}/build/obj/fuzz-seeds-new"
  run bash -c "cd '${work}' && ${loops[0]}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"no seeds were written"* ]]
  [[ -n "$(ls "${work}/tests/org.solibre.display/fuzz/corpus/fuzz_devices_from_core")" ]]
}

@test "update-fuzz-seeds gives the open-path harness the seeds of the devices decoder's" {
  run make -n -C "${work}" _update-fuzz-seeds
  [[ "${status}" -eq 0 ]]
  local loop
  while IFS= read -r line; do
    [[ "${line}" == *"no seeds were written"* ]] && loop="${line}"
  done <<<"${output}"
  # The recipe's loops, run by hand over a folder of fresh seeds.
  local fresh="${work}/build/obj/fuzz-seeds-new/fuzz_devices_from_core"
  local corpus="${work}/tests/org.solibre.display/fuzz/corpus"
  mkdir -p "${fresh}"
  printf 'a' >"${fresh}/seed-a"
  printf 'b' >"${fresh}/seed-b"
  run bash -c "cd '${work}' && ${loop}"

  [[ "${status}" -eq 0 ]]
  [[ "$(ls "${corpus}/fuzz_devices_from_core")" == $'seed-a\nseed-b' ]]
  [[ "$(ls "${corpus}/fuzz_devices_open_path")" == $'seed-a\nseed-b' ]]
}

# Covers: desktop Q2
@test "update-fuzz-seeds leaves the manifest and icon harnesses' corpora, which are kept by hand, alone" {
  local loop before icons
  run make -n -C "${work}" _update-fuzz-seeds
  [[ "${status}" -eq 0 ]]
  while IFS= read -r line; do
    [[ "${line}" == *"no seeds were written"* ]] && loop="${line}"
  done <<<"${output}"
  # The recipe's loops, run by hand over fresh seeds of one decoder only.
  local fresh="${work}/build/obj/fuzz-seeds-new/fuzz_app_from_app"
  mkdir -p "${fresh}"
  printf 'a' >"${fresh}/seed-a"
  before="$(cat "${work}"/tests/org.solibre.display/fuzz/corpus/fuzz_manifest/*)"
  icons="$(cat "${work}"/tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon/* | wc -c)"
  run bash -c "cd '${work}' && ${loop}"

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${work}"/tests/org.solibre.display/fuzz/corpus/fuzz_manifest/*)" == "${before}" ]]
  [[ "$(cat "${work}"/tests/org.solibre.toolkit/fuzz/corpus/fuzz_icon/* | wc -c)" -eq "${icons}" ]]
}

# Covers: shared-store R9
@test "update-fuzz-seeds removes its new folder when it succeeds" {
  mkdir -p "${work}/t"
  cp scripts/cleanup.sh "${work}/scripts/"
  printf '#!/bin/sh\nmkdir -p "${WRITE_SEEDS}/fuzz_app_from_app" && : >"${WRITE_SEEDS}/fuzz_app_from_app/seed"\n' \
    >"${work}/build/obj/tests/gate/display-protocol/test_codecs"
  chmod +x "${work}/build/obj/tests/gate/display-protocol/test_codecs"

  run make -C "${work}" _update-fuzz-seeds -o _libcxx-native MAKE=true \
    TESTDIR="${work}/t"

  [[ "${status}" -eq 0 ]]
  [[ -e "${work}/tests/org.solibre.display/fuzz/corpus/fuzz_app_from_app/seed" ]]
  [[ ! -e "${work}/build/obj/fuzz-seeds-new" ]]
}

# Covers: shared-store R9
@test "update-fuzz-seeds removes its new folder when the test writes no seeds" {
  mkdir -p "${work}/t"
  cp scripts/cleanup.sh "${work}/scripts/"
  printf '#!/bin/sh\nexit 0\n' \
    >"${work}/build/obj/tests/gate/display-protocol/test_codecs"
  chmod +x "${work}/build/obj/tests/gate/display-protocol/test_codecs"

  run make -C "${work}" _update-fuzz-seeds -o _libcxx-native MAKE=true \
    TESTDIR="${work}/t"

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${work}/build/obj/fuzz-seeds-new" ]]
}

# Covers: shared-store R25
@test "update-fuzz-seeds builds in the test folder it is given, with no tree of its own" {
  run make -n -C "${work}" _update-fuzz-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"tests/references"* ]]
  [[ "${output}" != *"tests/fuzz-seeds"* ]]
  [[ "${output}" != *"TEST_OBJ="* ]]
}

# Covers: shared-store R25
@test "the host's update-fuzz-seeds names the gate folder as the test folder" {
  run make -n -C "${work}" update-fuzz-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"_update-fuzz-seeds TEST_OBJ=build/obj/tests/gate"* ]]
}
