# Covers: gate-speed R11, R15

# How the gate runs the bats files it chose: the slow ones first, and the ones
# in BATS_SHARDS as shards at once, each in a container of its own, whose tests
# together are every test of the file, each once.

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
}

@test "the slow files come first, and make_noop_build as two shards" {
  local tree='--tmpfs /tmp:exec,size=2g -e TMPDIR=/var/tmp'
  local name="myfoss-os-check"
  [[ "$(bats_jobs tests/scripts/quick.bats "${noop}" "${smoke}" | tr '\0' '|')" == "--name ${name}-make_noop_build-1of2-p$$ -e BATS_SHARD=1/2 ${tree}|${noop}|--name ${name}-make_noop_build-2of2-p$$ -e BATS_SHARD=2/2 ${tree}|${noop}|--name ${name}-smoke_test-1of1-p$$ -e BATS_SHARD=1/1|${smoke}|--name ${name}-quick-1of1-p$$ -e BATS_SHARD=1/1|tests/scripts/quick.bats|" ]]
}

@test "each job runs its file in a container of its own, with its options" {
  mkdir -p "${BATS_TEST_TMPDIR}/bin"
  # shellcheck disable=SC2016 # The stand-in's shell expands it.
  printf '#!/bin/sh\nprintf "%%s\\n" "$*"\n' >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  # shellcheck disable=SC2030,SC2031 # This test's own PATH.
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
  # shellcheck disable=SC2034 # bats_in_parallel reads it.
  IMAGE=the-image
  local start='run --rm --network none -e PYTHONDONTWRITEBYTECODE=1 --name myfoss-os-check'
  local tree='--tmpfs /tmp:exec,size=2g -e TMPDIR=/var/tmp'
  run bats_in_parallel "${noop}" tests/scripts/quick.bats
  [[ "$(grep '^run ' <<<"${output}" | sort)" == "${start}-make_noop_build-1of2-p$$ -e BATS_SHARD=1/2 ${tree} -v ${PWD}:/os -w /os the-image bats ${noop}
${start}-make_noop_build-2of2-p$$ -e BATS_SHARD=2/2 ${tree} -v ${PWD}:/os -w /os the-image bats ${noop}
${start}-quick-1of1-p$$ -e BATS_SHARD=1/1 -v ${PWD}:/os -w /os the-image bats tests/scripts/quick.bats" ]]
}

@test "each job prints its start and end with its file and shard, and fails as its container does" {
  mkdir -p "${BATS_TEST_TMPDIR}/bin"
  # The second shard's container fails.
  printf '#!/bin/sh\ncase "$*" in *2/2*) exit 1 ;; esac\n' \
    >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  # shellcheck disable=SC2030,SC2031 # This test's own PATH.
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
  # shellcheck disable=SC2034 # bats_in_parallel reads it.
  IMAGE=the-image
  local stamp='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'

  run bats_in_parallel "${noop}"

  [[ "${status}" -ne 0 ]]
  grep -Eq "^${stamp} start: ${noop} 1/2$" <<<"${output}"
  grep -Eq "^${stamp} ok: ${noop} 1/2 \([0-9]+ s\)$" <<<"${output}"
  grep -Eq "^${stamp} ==> ${noop} 2/2 failed \([0-9]+ s\)$" <<<"${output}"
}

@test "a job's options are never expanded as globs" {
  mkdir -p "${BATS_TEST_TMPDIR}/bin" "${BATS_TEST_TMPDIR}/here"
  touch "${BATS_TEST_TMPDIR}/here/-x"
  # shellcheck disable=SC2016 # The stand-in's shell expands it.
  printf '#!/bin/sh\nprintf "%%s\\n" "$*"\n' >"${BATS_TEST_TMPDIR}/bin/docker"
  chmod +x "${BATS_TEST_TMPDIR}/bin/docker"
  # shellcheck disable=SC2030,SC2031 # This test's own PATH.
  PATH="${BATS_TEST_TMPDIR}/bin:${PATH}"
  bats_jobs() { printf -- '-e A=*\0f.bats\0'; }
  # shellcheck disable=SC2034 # bats_in_parallel reads it.
  IMAGE=the-image
  cd "${BATS_TEST_TMPDIR}/here"
  run bats_in_parallel f.bats
  [[ "${output}" == *" -e A=* -v "* ]]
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
