# Covers: two-instances R2, R13, R42
#
# Docker names: the names the project forms, and the context of a folder, with
# real git folders and worktrees. Nothing here runs docker.

setup() {
  scripts="${BATS_TEST_DIRNAME}/../../scripts"
  export INSTANCE_SCRIPTS="${scripts}"
  # shellcheck source=scripts/instance-name.sh
  source "${scripts}/instance-name.sh"
  # The folders are made under the resolved test folder, as a script run in
  # one resolves its own.
  base="$(cd "${BATS_TEST_TMPDIR}" && pwd -P)"
  unset VIBES_GATE_CHECKOUT
}

# Makes a repository with one commit at the folder given.
make_repo() {
  git init -q "$1"
  git -C "$1" -c user.name=t -c user.email=t@example.com commit -q \
    --allow-empty -m first
}

# Adds a linked worktree of a repository. Arguments: the repository, the new
# folder, a branch name.
add_worktree() {
  git -C "$1" worktree add -q -b "$3" "$2"
}

# Prints the context fields of a folder, one a line.
context_of() {
  instance_context "$1"
}

# Covers: two-instances R42
@test "the names of the shared instance, the store and the images carry the project's prefix" {
  [[ "${SHARED_CONTAINER}" == "${NAME_PREFIX}-shared" ]]
  [[ "${STORE_VOLUME}" == "${NAME_PREFIX}-store" ]]
  [[ "$(dev_image abc123def456)" == "${NAME_PREFIX}-dev:abc123def456" ]]
  [[ "$(amd64_image abc123def456)" == "${NAME_PREFIX}-dev-amd64:abc123def456" ]]
}

# Covers: two-instances R2
@test "a checkout instance's container and work volume have one name" {
  [[ "$(instance_container better-infra-1a2b3c)" == "${NAME_PREFIX}-better-infra-1a2b3c" ]]
  [[ "$(instance_volume better-infra-1a2b3c)" == "$(instance_container better-infra-1a2b3c)" ]]
}

# Covers: two-instances R2
@test "a main checkout is named main- and the hash of its path" {
  make_repo "${base}/clone"

  mapfile -t ctx < <(context_of "${base}/clone")

  hash="$(sh "${scripts}/checkout-suffix.sh" --hash "${base}/clone")"
  [[ "${ctx[0]}" == "${base}/clone" ]]
  [[ "${ctx[1]}" == "main-${hash}" ]]
  [[ "${ctx[2]}" == checkout ]]
  [[ "${ctx[3]}" == "${base}/clone" ]]
}

# Covers: two-instances R2
@test "a linked worktree is named by its suffix without the dash" {
  make_repo "${base}/clone"
  add_worktree "${base}/clone" "${base}/feature" feature

  mapfile -t ctx < <(context_of "${base}/feature")

  suffix="$(sh "${scripts}/checkout-suffix.sh" "${base}/feature")"
  [[ "${ctx[0]}" == "${base}/feature" ]]
  [[ "${ctx[1]}" == "${suffix#-}" ]]
  [[ "${ctx[1]}" =~ ^feature-[0-9a-f]{6}$ ]]
  [[ "${ctx[2]}" == checkout ]]
}

# Covers: two-instances R2
@test "a main checkout and a linked worktree at one path have the same hash" {
  make_repo "${base}/other"
  make_repo "${base}/same"
  main_name="$(context_of "${base}/same" | sed -n 2p)"
  rm -rf "${base}/same"
  add_worktree "${base}/other" "${base}/same" same

  linked_name="$(context_of "${base}/same" | sed -n 2p)"

  [[ "${main_name}" == main-* ]]
  [[ "${main_name#main-}" == "${linked_name##*-}" ]]
}

# Covers: two-instances R2
@test "a subfolder of a worktree gets its worktree's context, never its own" {
  make_repo "${base}/clone"
  add_worktree "${base}/clone" "${base}/feature" feature
  mkdir -p "${base}/feature/sub/deeper"

  [[ "$(context_of "${base}/feature/sub/deeper")" == "$(context_of "${base}/feature")" ]]
}

# Covers: two-instances R2
@test "a checkout reached through a link gets the name and the root of its resolved path" {
  make_repo "${base}/clone"
  ln -s "${base}/clone" "${base}/link"

  [[ "$(context_of "${base}/link")" == "$(context_of "${base}/clone")" ]]
  [[ "$(context_of "${base}/link" | sed -n 1p)" == "${base}/clone" ]]
}

# Covers: two-instances R12
@test "a gate copy has its checkout as root and the copy as its tree" {
  make_repo "${base}/clone"
  mkdir -p "${base}/copy"
  export VIBES_GATE_CHECKOUT="${base}/clone"

  mapfile -t ctx < <(context_of "${base}/copy")

  [[ "${ctx[0]}" == "${base}/clone" ]]
  [[ "${ctx[1]}" == "$(context_of "${base}/clone" | sed -n 2p)" ]]
  [[ "${ctx[2]}" == gate ]]
  [[ "${ctx[3]}" == "${base}/copy" ]]
}

# Covers: two-instances R13
@test "an audit or check-all worktree of a checkout is a child with its parent's instance" {
  make_repo "${base}/clone"
  mkdir -p "${base}/clone/.vibes/task"
  add_worktree "${base}/clone" "${base}/clone/.vibes/task/audit" audit-branch
  add_worktree "${base}/clone" "${base}/clone/.vibes/task/check-all" all-branch

  mapfile -t audit < <(context_of "${base}/clone/.vibes/task/audit")
  mapfile -t all < <(context_of "${base}/clone/.vibes/task/check-all")

  parent="$(context_of "${base}/clone")"
  [[ "${audit[0]}" == "${base}/clone" ]]
  [[ "${audit[1]}" == "$(sed -n 2p <<<"${parent}")" ]]
  [[ "${audit[2]}" == audit ]]
  [[ "${audit[3]}" == .vibes/task/audit ]]
  [[ "${all[2]}" == check-all ]]
  [[ "${all[3]}" == .vibes/task/check-all ]]
}

# Covers: two-instances R13
@test "a child of a linked worktree has the linked worktree's instance" {
  make_repo "${base}/clone"
  add_worktree "${base}/clone" "${base}/feature" feature
  mkdir -p "${base}/feature/.vibes/task"
  add_worktree "${base}/clone" "${base}/feature/.vibes/task/audit" audit-branch

  mapfile -t ctx < <(context_of "${base}/feature/.vibes/task/audit")

  [[ "${ctx[0]}" == "${base}/feature" ]]
  [[ "${ctx[1]}" == "$(context_of "${base}/feature" | sed -n 2p)" ]]
  [[ "${ctx[2]}" == audit ]]
}

# Covers: two-instances R13
@test "any other worktree under .vibes is a checkout of its own" {
  make_repo "${base}/clone"
  mkdir -p "${base}/clone/.vibes/workers" "${base}/clone/.vibes/task"
  add_worktree "${base}/clone" "${base}/clone/.vibes/workers/2" worker
  add_worktree "${base}/clone" "${base}/clone/.vibes/task/base" base-branch

  for folder in .vibes/workers/2 .vibes/task/base; do
    mapfile -t ctx < <(context_of "${base}/clone/${folder}")
    [[ "${ctx[0]}" == "${base}/clone/${folder}" ]]
    [[ "${ctx[2]}" == checkout ]]
    [[ "${ctx[1]}" != "$(context_of "${base}/clone" | sed -n 2p)" ]]
  done
}

# Covers: two-instances R13
@test "an audit folder of another repository is a checkout of its own" {
  make_repo "${base}/clone"
  mkdir -p "${base}/clone/.vibes/task"
  make_repo "${base}/clone/.vibes/task/audit"

  mapfile -t ctx < <(context_of "${base}/clone/.vibes/task/audit")

  [[ "${ctx[0]}" == "${base}/clone/.vibes/task/audit" ]]
  [[ "${ctx[2]}" == checkout ]]
}

# Covers: two-instances R13
@test "a worktree under another child worktree is a checkout of its own" {
  make_repo "${base}/clone"
  mkdir -p "${base}/clone/.vibes/task"
  add_worktree "${base}/clone" "${base}/clone/.vibes/task/audit" audit-branch
  mkdir -p "${base}/clone/.vibes/task/audit/.vibes/inner"
  add_worktree "${base}/clone" \
    "${base}/clone/.vibes/task/audit/.vibes/inner/audit" inner-branch

  mapfile -t ctx < <(context_of \
    "${base}/clone/.vibes/task/audit/.vibes/inner/audit")

  [[ "${ctx[2]}" == checkout ]]
  [[ "${ctx[0]}" == "${base}/clone/.vibes/task/audit/.vibes/inner/audit" ]]
}

# Covers: two-instances R2, R31
@test "every name checkout-suffix.sh forms is a checkout name, even one that starts or ends with a dash" {
  make_repo "${base}/clone"
  for folder in two-instances-fixes-2 .scratch _tmp UPPER.Case.Folder-with-a-very-long-name x; do
    add_worktree "${base}/clone" "${base}/${folder}" "b-${RANDOM}"
    name="$(context_of "${base}/${folder}" | sed -n 2p)"

    instance_is_checkout_name "$(instance_container "${name}")"
  done
  name="$(context_of "${base}/clone" | sed -n 2p)"
  instance_is_checkout_name "$(instance_container "${name}")"
}

# Covers: two-instances R2, R31
@test "a name that is not a checkout instance's is no checkout name" {
  for thing in "${SHARED_CONTAINER}" "${STORE_VOLUME}" "${NAME_PREFIX}-main" \
    "${NAME_PREFIX}-x-1a2b3c-extra" "${NAME_PREFIX}-X-1a2b3c" "${NAME_PREFIX}--1a2b3c" \
    "other-x-1a2b3c" "$(dev_image 0123456789ab)"; do
    if instance_is_checkout_name "${thing}"; then
      echo "taken for a checkout name: ${thing}" >&2
      return 1
    fi
  done
}

# Covers: two-instances R31
@test "the patterns match each name the project forms and no other" {
  make_repo "${base}/clone"
  name="$(context_of "${base}/clone" | sed -n 2p)"
  known=(
    "shared ${SHARED_CONTAINER}"
    "store ${STORE_VOLUME}"
    "checkout $(instance_container "${name}")"
    "image $(dev_image 0123456789ab)"
    "image $(amd64_image 0123456789ab)"
  )
  others=(
    "${NAME_PREFIX}"
    "${NAME_PREFIX}-main"
    "other-${NAME_PREFIX}-shared"
    "${NAME_PREFIX}-dev:latest"
    "${NAME_PREFIX}-store-extra"
  )

  for entry in "${known[@]}"; do
    kind="${entry%% *}"
    thing="${entry#* }"
    count=0
    while read -r pattern_kind pattern; do
      if [[ "${pattern_kind}" == "${kind}" ]] && [[ "${thing}" =~ ${pattern} ]]; then
        count=$((count + 1))
      fi
    done < <(instance_patterns)
    [[ "${count}" -eq 1 ]]
  done
  for thing in "${others[@]}"; do
    while read -r pattern_kind pattern; do
      [[ ! "${thing}" =~ ${pattern} ]]
    done < <(instance_patterns)
  done
}
