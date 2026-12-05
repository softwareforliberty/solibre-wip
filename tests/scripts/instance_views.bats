# Covers: two-instances R2, R12, R13, R14, R15, R26
#
# Gate copies and child worktrees: a copy's files are streamed into the work
# volume by its first step, which is every step's /os; the build tree is seen
# through the run's view; a child worktree uses its parent's instance; other
# commands in either hold their view shared. With the fake docker.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  name="$(instance_context "${checkout}" | sed -n 2p)"
  container="$(instance_container "${name}")"
  have_shared
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  sandbox=/usr/local/libexec/solibre/step-sandbox
  locks="$(git -C "${checkout}" rev-parse --absolute-git-dir)/solibre-instance"
  printf 'tracked\n' >"${checkout}/tracked.txt"
  git -C "${checkout}" add tracked.txt
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q -m files
  gate="${work}/gate-copy"
  git -C "${checkout}" worktree add -q --detach "${gate}"
  printf 'copy only\n' >"${gate}/copy-only.txt"
  git -C "${gate}" add copy-only.txt
  printf 'untracked\n' >"${gate}/untracked.txt"
}

# Runs a script in a folder as a gate copy of the checkout: the checkout is
# named by VIBES_GATE_CHECKOUT.
# Arguments:
#   The folder, the script.
in_copy() {
  printf '%s\n' "source '${scripts}/lib/instance/instance.bash'" "$2" \
    >"${work}/script.bash"
  run --separate-stderr bash -c "cd '$1' && VIBES_GATE_CHECKOUT='${checkout}' bash '${work}/script.bash'"
}

# Makes a child worktree of the checkout. Arguments: its kind, audit or
# check-all.
make_child() {
  mkdir -p "${checkout}/.vibes/task"
  git -C "${checkout}" worktree add -q --detach "${checkout}/.vibes/task/$1"
  child="${checkout}/.vibes/task/$1"
}

# Runs a script in a folder, as inst does in the checkout. Arguments: the
# folder, the script.
in_folder() {
  printf '%s\n' "source '${scripts}/lib/instance/instance.bash'" "$2" \
    >"${work}/script.bash"
  run --separate-stderr bash -c "cd '$1' && bash '${work}/script.bash'"
}

# Covers: two-instances R12
@test "a gate copy's run streams its tracked files in by its first step, which is every step's /os, and mounts the gate view" {
  in_copy "${gate}" 'instance::open run && instance::step plain -- true'

  [[ "${status}" -eq 0 ]]
  mapfile -t steps < <(logged "exec .*${sandbox} run ")
  [[ "${#steps[@]}" -eq 2 ]]
  [[ "${steps[0]}" == "exec -i ${container} ${sandbox} run --run "*" --kind receive --tree copy:/work/scratch/gate/os --os rw --view gate -- tar -x -f - -C /os" ]]
  [[ "${steps[1]}" == *"--kind plain --tree copy:/work/scratch/gate/os --os rw --view gate --work-bind cppcheck=/os/build/cppcheck -- true" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} open-view gate$")" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} empty /work/scratch/gate/os$")" ]]
}

# Covers: two-instances R12
@test "what a gate copy's run streams in is its tracked files and no other" {
  in_copy "${gate}" 'instance::open run'

  [[ "${status}" -eq 0 ]]
  stream="$(find "${fake}" -name "stdin.*" | head -n 1)"
  [[ "$(tar -tf "${stream}" | sort)" == $'copy-only.txt\ntracked.txt' ]]
}

# Covers: two-instances R2, R12
@test "a copy's /os is never the checkout's: no step of a gate copy uses the checkout's tree" {
  in_copy "${gate}" 'instance::open run && instance::step plain -- true && instance::step make -- true'

  [[ "${status}" -eq 0 ]]
  [[ "$(logged "exec .*${sandbox} run " | grep -c -- '--tree checkout')" -eq 0 ]]
  [[ "$(logged "exec .*${sandbox} run " | grep -c -- '--tree copy:/work/scratch/gate/os')" -eq 3 ]]
}

# Covers: two-instances R12, R26
@test "a gate copy's run holds the gate view and its scratch exclusively, and a gate run in the checkout's own tree does not" {
  in_copy "${gate}" 'instance::open run
    ls "'"${locks}"'/gate" "'"${locks}"'/scratch-gate"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *.exclusive*.exclusive* ]]
  [[ ! -d "${locks}/scratch-checkout" ]]
}

# Covers: two-instances R14, R15
@test "a child worktree's steps see its own folder through the parent's instance, with a view of its own kind" {
  make_child audit

  in_folder "${child}" 'instance::open run && instance::step make -- true && echo "${INSTANCE_CONTAINER}"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${container}" ]]
  [[ "$(logged "exec ${container} ${sandbox} run .* --tree child:.vibes/task/audit .* --view audit " | wc -l)" -eq 1 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} open-view audit$")" ]]
  [[ -z "$(logged 'create ')" ]]
}

# Covers: two-instances R13, R14
@test "a check-all worktree has its own view, and its holds, and never the parent's obj/" {
  make_child check-all

  in_folder "${child}" 'instance::open run
    ls "'"${locks}"'/check-all" "'"${locks}"'/scratch-check-all"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *.exclusive*.exclusive* ]]
  [[ -n "$(logged "exec ${container} ${sandbox} open-view check-all$")" ]]
  [[ -z "$(logged "exec .*${sandbox} empty /work/obj")" ]]
}

# Covers: two-instances R15
@test "a child worktree's run creates no container, volume or image when its parent's instance runs its image" {
  make_child audit

  in_folder "${child}" 'instance::open run'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged '(create|start|container rm|volume create) ')" ]]
  [[ -z "$(logged 'build-image')" ]]
}

# Covers: two-instances R26
@test "another command in a copy streams its files into a folder of its own and holds the view shared, mounted as it is" {
  in_copy "${gate}" 'instance::open command
    echo "${INSTANCE_TREE_ARG}"
    ls "'"${locks}"'/gate"'

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == copy:/work/scratch/own/*/os ]]
  [[ "${lines[1]}" == *.shared ]]
  [[ -n "$(logged "exec ${container} ${sandbox} open-view --keep gate$")" ]]
  [[ -z "$(logged "exec ${container} ${sandbox} open-view gate$")" ]]
}

# Covers: two-instances R26
@test "another command in a child worktree holds its view shared, and a run waits for it" {
  make_child audit
  (cd "${child}" && bash -c "source '${scripts}/lib/instance/instance.bash'
    instance::open command
    touch '${work}/shell.up'
    for _ in {1..600}; do [[ -e '${work}/go' ]] && break; sleep 0.05; done" >/dev/null 2>&1) &
  for _ in {1..600}; do
    [[ -e "${work}/shell.up" ]] && break
    sleep 0.05
  done
  (
    cd "${child}" && bash -c "source '${scripts}/lib/instance/instance.bash'
    instance::open run; echo ran" >"${work}/run.out" 2>"${work}/run.err"
    echo $? >"${work}/run.status"
  ) &
  sleep 1
  [[ ! -e "${work}/run.status" ]]

  touch "${work}/go"
  wait

  [[ "$(cat "${work}/run.out")" == ran ]]
  grep -q '^waiting for /work/audit: in use by bash (pid [0-9]*)$' "${work}/run.err"
}

# Covers: two-instances R14, R26
@test "emptying a view waits for the command that holds it, and empties it after" {
  make_child audit
  (cd "${child}" && bash -c "source '${scripts}/lib/instance/instance.bash'
    instance::open command
    touch '${work}/shell.up'
    for _ in {1..600}; do [[ -e '${work}/go' ]] && break; sleep 0.05; done" >/dev/null 2>&1) &
  for _ in {1..600}; do
    [[ -e "${work}/shell.up" ]] && break
    sleep 0.05
  done
  : >"${fake}/log"
  (
    cd "${child}" && bash -c "source '${scripts}/lib/instance/instance.bash'
    instance::empty_view" >"${work}/empty.out" 2>"${work}/empty.err"
    echo $? >"${work}/empty.status"
  ) &
  sleep 1
  [[ ! -e "${work}/empty.status" ]]
  [[ -z "$(logged "exec ${container} ${sandbox} empty /work/audit$")" ]]

  touch "${work}/go"
  wait

  [[ "$(cat "${work}/empty.status")" -eq 0 ]]
  grep -q '^waiting for /work/audit: in use by bash (pid [0-9]*)$' "${work}/empty.err"
  [[ -n "$(logged "exec ${container} ${sandbox} empty /work/audit$")" ]]
}

# Covers: two-instances R14
@test "emptying a child worktree's view empties its folder in the parent's volume and removes nothing" {
  make_child audit

  in_folder "${child}" 'instance::empty_view'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} empty /work/audit$")" ]]
  [[ -z "$(logged '(container rm|volume rm)')" ]]
}
