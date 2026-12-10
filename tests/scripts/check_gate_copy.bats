# Covers: gate-copy; two-instances R12, R44

# The gate runs in a throwaway copy of what's staged, a linked worktree that
# vibes makes, with VIBES_GATE_CHECKOUT naming the checkout. The copy's steps
# are the checkout's instance's, which has the checkout's work volume, warm,
# and its files reach it by a receive step; before that its files take the
# checkout's times where they're the same there, so make rebuilds only what
# differs. Each test works in a scratch repository and its linked worktree.

bats_require_minimum_version 1.5.0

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
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/gate-folder.sh" \
    "${repo}/scripts/instance-name.sh" "${checkout}/scripts/"
  printf 'int a;\n' >"${checkout}/a.c"
  printf 'int b;\n' >"${checkout}/b.c"
  git -C "${checkout}" add .
  git -C "${checkout}" -c user.name=t -c user.email=t@t.invalid \
    -c commit.gpgsign=false commit -q -m files
  copy="${BATS_TEST_TMPDIR}/vibes-gate-abc123"
  git -C "${checkout}" worktree add -q --detach "${copy}"
}

# Covers: two-instances R12
@test "in the gate's copy, the instance is the checkout's and the tree is the copy's" {
  cd "${copy}"
  local context
  mapfile -t context < <(VIBES_GATE_CHECKOUT="${checkout}" instance_context "${PWD}")
  [[ "${context[0]}" == "$(cd "${checkout}" && pwd -P)" ]]
  [[ "${context[1]}" == main-* ]]
  [[ "${context[2]}" == gate ]]
  [[ "${context[3]}" == "$(pwd -P)" ]]
}

@test "in the gate's copy, the checkout's suffix names the owner of the clang-tidy cache" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ -z "${CHECKOUT_SUFFIX}" ]]
  [[ "$(tidy_owner)" == main ]]
}

# Covers: shared-tidy-cache R4; two-instances R32
@test "in an audit or check-all child, the parent checkout names the owner, so the child leaves no list to drop" {
  local kind
  mkdir -p "${checkout}/.vibes/task"
  for kind in audit check-all; do
    git -C "${checkout}" worktree add -q --detach "${checkout}/.vibes/task/${kind}"
    cd "${checkout}/.vibes/task/${kind}"
    set_names_in_subshell() { (set_names && tidy_owner); }
    [[ "$(set_names_in_subshell)" == main ]]
  done
}

@test "outside the gate's copy, the suffix is the checkout's own" {
  cd "${copy}"
  set_names
  [[ "${CHECKOUT_SUFFIX}" == "$(sh scripts/checkout-suffix.sh "${copy}")" ]]
}

# Covers: two-instances R44
@test "the gate's copy of a main checkout builds its tests in the same folder as every checkout" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  [[ "$(gate_test_folder)" == build/obj/tests/gate ]]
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

# Covers: two-instances R5, R12
@test "the gate's copy makes no volume of its own and registers none for removal" {
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  run declare -F make_tree_volume tree_volume
  [[ "${status}" -ne 0 ]]
  [[ -z "${RUN_VOLUME+set}" && -z "${TREE_VOLUME+set}" ]]
  [[ -z "${_CLEANUP_VOLUMES-}" ]]
}

# Covers: two-instances R12
@test "a build step of the gate's copy names no volume: Instance mounts the checkout's" {
  # shellcheck disable=SC2329 # dev_obj calls it.
  instance::step() { printf '%s\n' "$*"; }
  # shellcheck disable=SC2034 # The gate's steps read it.
  RUN_OPENED=1
  cd "${copy}"
  VIBES_GATE_CHECKOUT="${checkout}" set_names
  run dev_obj true
  [[ "${output}" == 'obj -- true' ]]
}
