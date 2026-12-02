# Covers: gate-copy

# The gate runs in a throwaway copy of what's staged, a linked worktree that
# vibes makes, with VIBES_GATE_CHECKOUT naming the checkout. The copy builds
# with the checkout's image, volumes and gate test folder, which are warm,
# and starts containers of its own, which scripts/check-cleanup removes; its
# files take the checkout's times where they're the same there, so make
# rebuilds only what differs. Each test works in a scratch repository and
# its linked worktree.

setup() {
  repo="${PWD}"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  checkout="${BATS_TEST_TMPDIR}/main"
  git init -q "${checkout}"
  mkdir "${checkout}/scripts"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/checkout-id.sh" \
    "${repo}/scripts/gate-folder.sh" "${checkout}/scripts/"
  printf 'int a;\n' >"${checkout}/a.c"
  printf 'int b;\n' >"${checkout}/b.c"
  git -C "${checkout}" add .
  git -C "${checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m files
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  git -C "${checkout}" worktree add -q --detach "${copy}"
  own="$(sh scripts/checkout-suffix.sh "${copy}")"
}

@test "in the gate's copy, the image and volumes are the checkout's, the containers the copy's" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "${IMAGE}" == myfoss-os-dev ]]
  [[ "${OBJ_VOLUME}" == myfoss-os-build-obj ]]
  [[ -z "${CHECKOUT_SUFFIX}" ]]
  [[ "${GATE_CONTAINER}" == "myfoss-os-gate${own}" ]]
  [[ "$(run_name)" == "myfoss-os-check-p$$${own}" ]]
}

@test "outside the gate's copy, every name has the checkout's own suffix" {
  cd "${copy}"
  set_names
  [[ "${IMAGE}" == "myfoss-os-dev${own}" ]]
  [[ "${OBJ_VOLUME}" == "myfoss-os-build-obj${own}" ]]
  [[ "${GATE_CONTAINER}" == "myfoss-os-gate${own}" ]]
  [[ "$(run_name)" == "myfoss-os-check-p$$${own}" ]]
}

@test "the gate's copy of a main checkout builds its tests in the checkout's folder" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "$(gate_test_folder)" == "build/obj/tests/gate-$(cd "${checkout}" && sh scripts/checkout-id.sh)" ]]
}

@test "the copy's files take the checkout's times, but not those changed there since" {
  printf 'int b2;\n' >"${checkout}/b.c"
  touch -t 202001010000 "${checkout}/a.c" "${checkout}/b.c"
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ ! a.c -nt "${checkout}/a.c" && ! a.c -ot "${checkout}/a.c" ]]
  [[ b.c -nt "${checkout}/b.c" ]]
}

# Stages the content given for a.c in the checkout and the copy, as when a
# commit's file was edited while an earlier commit's gate built the old one.
stage_a() {
  printf '%s\n' "$1" >"${checkout}/a.c"
  git -C "${checkout}" add a.c
  printf '%s\n' "$1" >"${copy}/a.c"
  git -C "${copy}" add a.c
  touch -t 202001010000 "${checkout}/a.c"
}

@test "a file whose content changed since the last copy's run keeps the copy's time, so it is rebuilt" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times

  stage_a 'int a2;'
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ a.c -nt "${checkout}/a.c" ]]

  stage_a 'int a2;'
  touch b.c
  VIBES_GATE_CHECKOUT="${checkout}" take_checkout_times
  [[ ! a.c -nt "${checkout}/a.c" && ! a.c -ot "${checkout}/a.c" ]]
}

@test "outside the gate's copy, no file's time changes" {
  touch -t 202001010000 "${checkout}/a.c"
  cd "${copy}"
  take_checkout_times
  [[ a.c -nt "${checkout}/a.c" ]]
}
