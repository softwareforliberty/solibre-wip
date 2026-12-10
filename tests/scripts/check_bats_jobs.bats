# Covers: gate-speed R11, R15; gate-speed-3 R2; two-instances R5, R19, R43

# How the gate runs the bats files it chose: the slow ones first, and the ones
# in BATS_SHARDS as shards at once, each a step of the run, whose tests
# together are every test of the file, each once. A stand-in for the command
# line of Instance prints each step it is asked for.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  noop=tests/scripts/make_noop_build.bats
  smoke=tests/scripts/smoke_test.bats
  tree='--tmp 2147483648,exec --env TMPDIR=/var/tmp'
}

# Makes a stand-in for scripts/instance that prints the words of each step it
# is asked for, then runs the given shell commands, and points the gate at it.
stand_in_instance() {
  mkdir -p "${BATS_TEST_TMPDIR}/bin"
  printf '#!/bin/sh\nprintf "%%s\\n" "$*"\n%s\n' "$1" \
    >"${BATS_TEST_TMPDIR}/bin/instance"
  chmod +x "${BATS_TEST_TMPDIR}/bin/instance"
  # shellcheck disable=SC2034 # bats_in_parallel reads it.
  INSTANCE_CLI="${BATS_TEST_TMPDIR}/bin/instance"
}

# Covers: two-instances R49
@test "the heavy files come first, make_noop_build as two shards and the smoke test as six" {
  local expected="--env BATS_SHARD=1/2 ${tree}|${noop}|--env BATS_SHARD=2/2 ${tree}|${noop}|"
  local shard
  for shard in 1 2 3 4 5 6; do
    expected+="--env BATS_SHARD=${shard}/6|${smoke}|"
  done
  expected+="--env BATS_SHARD=1/1|tests/scripts/quick.bats|"
  [[ "$(bats_jobs tests/scripts/quick.bats "${noop}" "${smoke}" | tr '\0' '|')" == "${expected}" ]]
}

# Covers: gate-speed-3 R2
@test "every heavy file's jobs start before any other file's, noop_stand_ins among them" {
  local stand=tests/scripts/noop_stand_ins.bats cache=tests/scripts/make_test_cache.bats
  local jobs first_other
  jobs="$(bats_jobs tests/scripts/quick.bats "${stand}" tests/scripts/other.bats \
    "${cache}" | tr '\0' '\n' | grep '\.bats$')"
  [[ "${jobs}" == "${stand}
${cache}
tests/scripts/quick.bats
tests/scripts/other.bats" || "${jobs}" == "${cache}
${stand}
tests/scripts/quick.bats
tests/scripts/other.bats" ]]
  first_other="$(grep -n 'quick' <<<"${jobs}" | cut -d: -f1)"
  ((first_other == 3))
}

@test "each job runs its file as a plain step of the run, with its options" {
  stand_in_instance ''
  run bats_in_parallel "${noop}" tests/scripts/quick.bats
  [[ "$(grep '^step ' <<<"${output}" | sort)" == "step plain --env BATS_SHARD=1/1 -- bats tests/scripts/quick.bats
step plain --env BATS_SHARD=1/2 ${tree} -- bats ${noop}
step plain --env BATS_SHARD=2/2 ${tree} -- bats ${noop}" ]]
}

@test "no job starts a container or names an image" {
  stand_in_instance ''
  run bats_in_parallel "${noop}" tests/scripts/quick.bats
  [[ "${output}" != *docker* ]]
  [[ "${output}" != *--name* ]]
}

@test "each job prints its start and end with its file and shard, and fails as its step does" {
  # The second shard's step fails.
  stand_in_instance 'case "$*" in *2/2*) exit 1 ;; esac'
  local stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'

  run bats_in_parallel "${noop}"

  [[ "${status}" -ne 0 ]]
  grep -Eq "^${stamp} start: ${noop} 1/2$" <<<"${output}"
  grep -Eq "^${stamp} ok: ${noop} 1/2 \([0-9]+ s\)$" <<<"${output}"
  grep -Eq "^${stamp} ==> ${noop} 2/2 failed \([0-9]+ s\)$" <<<"${output}"
}

@test "a job's options are never expanded as globs" {
  mkdir -p "${BATS_TEST_TMPDIR}/here"
  touch "${BATS_TEST_TMPDIR}/here/-x"
  stand_in_instance ''
  bats_jobs() { printf -- '--env A=*\0f.bats\0'; }
  cd "${BATS_TEST_TMPDIR}/here"
  run bats_in_parallel f.bats
  [[ "${output}" == *" --env A=* -- bats f.bats"* ]]
}

# Writes a bats file of five tests that loads the shard helper and records the
# number of each test that runs.
five_tests() {
  local dir="${BATS_TEST_TMPDIR}/five" n
  mkdir -p "${dir}"
  cp tests/scripts/shard.bash "${dir}/"
  {
    printf 'load shard\n\nsetup() {\n  skip_outside_shard\n'
    # shellcheck disable=SC2016 # The written test expands it.
    printf '  echo "${BATS_TEST_NUMBER}" >>"%s/ran"\n}\n' "${dir}"
    for n in 1 2 3 4 5; do
      printf '\n@test "test %d" {\n  true\n}\n' "${n}"
    done
  } >"${dir}/five.bats"
}

@test "the shards of a file run each of its tests once" {
  five_tests
  local shard
  for shard in 1/2 2/2; do
    BATS_SHARD="${shard}" bats "${BATS_TEST_TMPDIR}/five/five.bats"
  done
  [[ "$(sort -n "${BATS_TEST_TMPDIR}/five/ran" | tr '\n' ' ')" == "1 2 3 4 5 " ]]
}

@test "a shard runs every Nth test from the kth" {
  five_tests
  BATS_SHARD=2/3 bats "${BATS_TEST_TMPDIR}/five/five.bats"
  [[ "$(tr '\n' ' ' <"${BATS_TEST_TMPDIR}/five/ran")" == "2 5 " ]]
}

@test "with no shard, or the whole file as one, every test runs" {
  five_tests
  bats "${BATS_TEST_TMPDIR}/five/five.bats"
  BATS_SHARD=1/1 bats "${BATS_TEST_TMPDIR}/five/five.bats"
  [[ "$(tr '\n' ' ' <"${BATS_TEST_TMPDIR}/five/ran")" == "1 2 3 4 5 1 2 3 4 5 " ]]
}

@test "a shard that isn't k/N with k from 1 to N fails every test" {
  five_tests
  local shard
  for shard in 3/2 0/2 2 a/b; do
    BATS_SHARD="${shard}" run bats "${BATS_TEST_TMPDIR}/five/five.bats"
    [[ "${status}" -ne 0 ]]
    [[ "$(grep -c '^not ok' <<<"${output}")" -eq 5 ]]
    [[ "${output}" == *"BATS_SHARD is ${shard}, not k/N"* ]]
  done
  [[ ! -e "${BATS_TEST_TMPDIR}/five/ran" ]]
}

@test "make_noop_build loads the helper and calls it first in setup" {
  grep -qx 'load shard' "${noop}"
  awk '/^setup\(\) \{/ { getline; getline; print; exit }' "${noop}" \
    | grep -qx '  skip_outside_shard'
}
