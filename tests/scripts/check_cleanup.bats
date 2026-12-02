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
      'container ls' | 'volume ls' | 'image ls') cat "${names}" ;;
      *) printf '%s\n' "$*" >>"${calls}" ;;
    esac
  }
  main_checkout="${BATS_TEST_TMPDIR}/main"
  git init -q "${main_checkout}"
  mkdir "${main_checkout}/scripts"
  cp "${repo}/scripts/checkout-suffix.sh" "${main_checkout}/scripts/"
  git -C "${main_checkout}" add scripts
  git -C "${main_checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m scripts
  git -C "${main_checkout}" worktree add -q --detach \
    "${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  own="$(sh scripts/checkout-suffix.sh "${copy}")"
}

@test "a copy's own containers, volumes and image are removed, and nothing else" {
  printf '%s\n' "myfoss-os-gate${own}" "myfoss-os-check-x-p1${own}" \
    "myfoss-os-build-obj${own}" "myfoss-os-dev${own}" \
    myfoss-os-gate myfoss-os-dev myfoss-os-gate-other-123456 \
    "other${own}" >"${names}"
  cd "${copy}"
  run main
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c -e " rm .*${own}" "${calls}")" -eq 3 ]]
  grep -q "^container rm -f myfoss-os-gate${own} myfoss-os-check-x-p1${own} myfoss-os-build-obj${own} myfoss-os-dev${own}$" \
    "${calls}"
  grep -q "^volume rm myfoss-os-gate${own} " "${calls}"
  grep -q "^image rm myfoss-os-gate${own} " "${calls}"
  run ! grep -q -e 'myfoss-os-gate \|myfoss-os-dev$\|-123456\|^other' "${calls}"
}

# Covers: shared-tidy-cache R4
@test "a copy's list in the shared clang-tidy cache is dropped, with its image, before the image goes" {
  printf '%s\n' "myfoss-os-dev${own}" >"${names}"
  cd "${copy}"

  run main

  [[ "${status}" -eq 0 ]]
  mapfile -t lines <"${calls}"
  [[ "${lines[0]}" == "run --rm --network none --name myfoss-os-check-cleanup-p"*"${own} -v myfoss-os-tidy-cache:/tidy-cache -v ${copy}:/os:ro -w /os myfoss-os-dev${own} sh scripts/tidy-cache-owners.sh drop ${own#-}" ]]
  [[ "${lines[-1]}" == "image rm myfoss-os-dev${own}" ]]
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
