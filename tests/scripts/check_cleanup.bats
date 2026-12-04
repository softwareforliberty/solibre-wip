# Covers: gate-copy

bats_require_minimum_version 1.5.0

# scripts/check-cleanup runs in a throwaway copy of the checkout, just before
# vibes' gate or rules-bite removes it, and removes what scripts/check started
# for the copy: every container, volume and image named with the copy's own
# suffix. Each test works in a scratch repository and its linked worktree,
# with a docker that lists the names the test gives and records what it's
# asked to remove.

setup() {
  repo="${PWD}"
  # The script sets its own options, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check-cleanup
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  names="${BATS_TEST_TMPDIR}/names"
  : >"${names}"
  # shellcheck disable=SC2329 # The script's functions call this.
  docker() {
    case "$1 $2" in
      'container ls' | 'volume ls') cat "${names}" ;;
      *) printf '%s\n' "$*" >>"${calls}" ;;
    esac
  }
  # The image of the copy's inputs, which the image builder names.
  # shellcheck disable=SC2329 # The script's functions call this.
  image_builder() { printf 'the-copys-image\n'; }
  main_checkout="${BATS_TEST_TMPDIR}/main"
  git init -q "${main_checkout}"
  mkdir "${main_checkout}/scripts"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/vendor-folders.sh" \
    "${main_checkout}/scripts/"
  git -C "${main_checkout}" add scripts
  git -C "${main_checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m scripts
  git -C "${main_checkout}" worktree add -q --detach \
    "${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  own="$(sh scripts/checkout-suffix.sh "${copy}")"
}

@test "a copy's own containers and volumes are removed, no image, and nothing else" {
  printf '%s\n' "myfoss-os-gate${own}" "myfoss-os-check-x-p1${own}" \
    "myfoss-os-build-obj${own}" \
    myfoss-os-gate myfoss-os-dev myfoss-os-gate-other-123456 \
    "other${own}" >"${names}"
  cd "${copy}"
  run main
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c -e " rm .*${own}" "${calls}")" -eq 2 ]]
  grep -q "^container rm -f myfoss-os-gate${own} myfoss-os-check-x-p1${own} myfoss-os-build-obj${own}$" \
    "${calls}"
  grep -q "^volume rm myfoss-os-gate${own} " "${calls}"
  run ! grep -q -e '^image rm\|myfoss-os-gate \|-123456\|^other' "${calls}"
}

# Covers: shared-tidy-cache R4; shared-store R48
@test "a copy's list in the store's tidy-cache is dropped in the image of its inputs, after the store's folders are made" {
  printf '%s\n' myfoss-os-store >"${names}"
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  mapfile -t lines <"${calls}"
  [[ "${lines[0]}" == "run --rm --network none --name myfoss-os-check-cleanup-p"*"${own} -v myfoss-os-store:/store -v ${copy}:/os:ro -w /os the-copys-image /opt/solibre-python/bin/python -m tools.store --store /store init" ]]
  [[ "${lines[1]}" == "run --rm --network none --name myfoss-os-check-cleanup-p"*"${own} --mount type=volume,src=myfoss-os-store,dst=/tidy-cache,volume-subpath=tidy-cache -v ${copy}:/os:ro -w /os the-copys-image sh scripts/tidy-cache-owners.sh drop ${own#-}" ]]
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${output}" != *myfoss-os-tidy-cache* ]]
}

# Covers: shared-store R48
@test "with no store volume the tidy step is skipped, and nothing is said about it" {
  : >"${names}"
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ ! -e "${calls}" ]]
}

# Covers: shared-tidy-cache R4, two-instances R6
@test "an image the builder cannot name drops no list" {
  printf '%s\n' myfoss-os-store >"${names}"
  # shellcheck disable=SC2329 # The script's functions call this.
  image_builder() { return 1; }
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

# Covers: shared-store R8, R48
@test "the store is never removed, and a store with nothing of the copy's leaves only the store's own steps" {
  printf '%s\n' myfoss-os-store >"${names}"
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  run ! grep -v '^run ' "${calls}"
}

# Covers: shared-tidy-cache R4
@test "a gate copy, which lints for its checkout, drops no list" {
  printf '%s\n' "myfoss-os-dev${own}" >"${names}"
  cd "${copy}"

  VIBES_GATE_CHECKOUT="${main_checkout}" run main

  run ! grep -q 'tidy-cache-owners' "${calls}"
}

@test "in a gate copy, the copy's own names are still the ones removed" {
  printf '%s\n' "myfoss-os-gate${own}" myfoss-os-gate >"${names}"
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${main_checkout}" run main
  [[ "${status}" -eq 0 ]]
  grep -q "^container rm -f myfoss-os-gate${own}$" "${calls}"
}

@test "in the main checkout nothing is removed" {
  printf '%s\n' myfoss-os-gate myfoss-os-dev myfoss-os-build-obj >"${names}"
  cd "${main_checkout}"
  run main
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

@test "a copy that names itself as its checkout removes nothing" {
  printf '%s\n' "myfoss-os-gate${own}" >"${names}"
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${copy}" run main
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

@test "with nothing of the copy's left, nothing is removed" {
  printf '%s\n' myfoss-os-gate >"${names}"
  cd "${copy}"
  run main
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

# Covers: shared-store R8
@test "a gate copy's run volume and tree volume, named with the copy's suffix, are removed; the store and the checkout's work volume are kept" {
  printf '%s\n' "myfoss-os-run-check-p5${own}" "myfoss-os-tree-check-p5${own}" \
    "myfoss-os-run-check-p6-other-123456" "myfoss-os-tree-check-p6-other-123456" \
    myfoss-os-store myfoss-os-build-obj >"${names}"
  cd "${copy}"

  VIBES_GATE_CHECKOUT="${main_checkout}" run main

  [[ "${status}" -eq 0 ]]
  grep -qx "volume rm myfoss-os-run-check-p5${own} myfoss-os-tree-check-p5${own}" "${calls}"
  [[ "$(grep -c '^volume rm' "${calls}")" -eq 1 ]]
  run ! grep -q -e 'myfoss-os-store' -e 'myfoss-os-build-obj' -e '-other-123456' "${calls}"
}

# Covers: shared-store R8
@test "a rules-bite copy's run, tree and work volumes go with it, the store stays" {
  printf '%s\n' "myfoss-os-build-obj${own}" "myfoss-os-run-audit-p5${own}" \
    "myfoss-os-tree-audit-p5${own}" myfoss-os-store >"${names}"
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  grep -qx "volume rm myfoss-os-build-obj${own} myfoss-os-run-audit-p5${own} myfoss-os-tree-audit-p5${own}" "${calls}"
  run ! grep -q 'volume rm .*myfoss-os-store' "${calls}"
}
