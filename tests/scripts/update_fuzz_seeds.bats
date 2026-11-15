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
  cp scripts/checkout-suffix.sh "${work}/scripts/"
  # Folders that make writes its flag files in while it reads the Makefile,
  # which a dry run doesn't make.
  mkdir -p "${work}/build/obj/settings" \
    "${work}/build/obj/tests/fuzz-seeds/display-protocol"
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
