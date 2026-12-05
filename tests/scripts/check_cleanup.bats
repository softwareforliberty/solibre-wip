# Covers: gate-copy; two-instances R32

bats_require_minimum_version 1.5.0

# scripts/check-cleanup runs in a throwaway copy of the checkout, just before
# vibes' gate or rules-bite removes it, and in a worktree vibes removes (the
# audit's, the slow tests', a linked checkout). In a gate copy or a child
# worktree it empties the folder its run used and removes nothing on Docker; in
# a linked worktree it drops its list from the clang-tidy cache and removes its
# instance; in the main checkout it does nothing (R32). Each test works in a
# scratch repository and its linked worktree, with a stand-in for Instance's
# command line that records what it is asked.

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
  # shellcheck disable=SC2329 # The script's functions call this.
  instance_command() {
    printf '%s\n' "$*" >>"${calls}"
    return "${INSTANCE_STATUS:-0}"
  }
  main_checkout="${BATS_TEST_TMPDIR}/main"
  git init -q "${main_checkout}"
  mkdir "${main_checkout}/scripts"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/instance-name.sh" \
    "${main_checkout}/scripts/"
  git -C "${main_checkout}" add scripts
  git -C "${main_checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m scripts
  git -C "${main_checkout}" worktree add -q --detach \
    "${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  own="$(sh scripts/checkout-suffix.sh "${copy}")"
}

@test "a gate copy's run folder is emptied, and no list is dropped and no instance removed" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${main_checkout}" run main
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${calls}")" == empty-view ]]
}

@test "a copy that names itself as its checkout does nothing" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${copy}" run main
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

@test "in the main checkout nothing is done" {
  cd "${main_checkout}"
  run main
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${calls}" ]]
}

# Covers: shared-tidy-cache R4; shared-store R48
@test "a linked worktree's list in the store's tidy-cache is dropped in the shared instance, then its instance is removed" {
  cd "${copy}"
  run main
  [[ "${status}" -eq 0 ]]
  mapfile -t lines <"${calls}"
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == "shared scripts -- env TIDY_CACHE=${STORE}/tidy-cache sh scripts/tidy-cache-owners.sh drop ${own#-}" ]]
  [[ "${lines[1]}" == remove ]]
}

# Covers: two-instances R32
@test "in an audit or check-all child worktree its view is emptied, and nothing is asked of the shared instance, which could build an image" {
  local kind
  mkdir -p "${main_checkout}/.vibes/task"
  for kind in audit check-all; do
    git -C "${main_checkout}" worktree add -q --detach \
      "${main_checkout}/.vibes/task/${kind}"
    cd "${main_checkout}/.vibes/task/${kind}"
    rm -f "${calls}"

    run main

    [[ "${status}" -eq 0 ]]
    [[ "$(cat "${calls}")" == empty-view ]]
  done
}

# Covers: two-instances R32
@test "a child worktree whose view cannot be emptied fails the cleanup" {
  mkdir -p "${main_checkout}/.vibes/task"
  git -C "${main_checkout}" worktree add -q --detach \
    "${main_checkout}/.vibes/task/audit"
  cd "${main_checkout}/.vibes/task/audit"

  INSTANCE_STATUS=1 run main

  [[ "${status}" -ne 0 ]]
  [[ "$(cat "${calls}")" == empty-view ]]
}

# Covers: two-instances R32
@test "a failure to remove the instance fails the cleanup" {
  cd "${copy}"
  INSTANCE_STATUS=1 run main
  [[ "${status}" -ne 0 ]]
}

# Covers: two-instances R5
@test "the cleanup runs no docker command and names no image, container or volume itself (rules docker-name and old-names hold the names)" {
  run declare -F docker image_builder named_with remove_named
  [[ "${status}" -ne 0 ]]
  run grep -cE '^[^#]*docker' "${repo}/scripts/check-cleanup"
  [[ "${output}" -eq 0 ]]
}
