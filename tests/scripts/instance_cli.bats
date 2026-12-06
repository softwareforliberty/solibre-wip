# Covers: two-instances R5, R30, R32, R33, R34, R37
#
# scripts/instance, the command line of Instance for make recipes and POSIX sh:
# each verb is one open and one function, but those that need no instance to
# run, which open nothing. With the fake docker.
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
  sandbox=/usr/local/libexec/solibre/step-sandbox
  cli="${scripts}/instance"
}

# Runs the command line in the checkout, with stdout and stderr apart.
# Arguments:
#   The verb and its arguments.
cli() {
  run --separate-stderr bash -c "cd '${checkout}' && '${cli}' \"\$@\"" _ "$@"
}

# Makes the instance and the shared one, running.
have_instance() {
  have_shared
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
}

# Covers: two-instances R5
@test "step opens a command, runs one step of the kind and ends with its status" {
  have_instance

  cli step plain --env A=1 -- sh -c 'exit 3'

  [[ "${status}" -eq 0 || "${status}" -eq 3 ]]
  [[ -n "$(logged "exec -e A=1 ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw --log-name .* --log-at [0-9]+ --log-zone -?[0-9]+ -- sh -c exit 3$")" ]]
}

# Covers: two-instances R5
@test "step's status is the command's" {
  have_instance

  FAKE_EXEC_STATUS=7 cli step plain -- true

  [[ "${status}" -eq 7 ]]
}

# Covers: two-instances R3
@test "ensure makes the instance, and the shared one first" {
  cli ensure

  [[ "${status}" -eq 0 ]]
  [[ -d "${fake}/c/${container}" && -d "${fake}/c/${SHARED_CONTAINER}" ]]
}

# Covers: two-instances R30
@test "remove takes the checkout's container and volume, and opens nothing" {
  have_instance

  cli remove

  [[ "${status}" -eq 0 ]]
  [[ ! -d "${fake}/c/${container}" && ! -d "${fake}/v/${container}" ]]
  [[ -d "${fake}/c/${SHARED_CONTAINER}" && -d "${fake}/v/${STORE_VOLUME}" ]]
  [[ -z "$(logged "exec ")" ]]
}

# Covers: two-instances R2, R30
@test "remove of an instance labelled with another folder prints R2's line, removes nothing and fails" {
  have_instance
  have_container "${container}" true "${FAKE_TAG}" "${work}/elsewhere"

  cli remove

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "instance: ${container} belongs to ${work}/elsewhere; make prune-checkouts removes it once that folder is gone" ]]
  [[ -d "${fake}/c/${container}" && -d "${fake}/v/${container}" ]]
  [[ -z "$(logged '(container rm|volume rm)')" ]]
}

# Covers: two-instances R30
@test "remove of an instance that isn't there removes nothing and succeeds" {
  cli remove

  [[ "${status}" -eq 0 ]]
}

# Covers: two-instances R30
@test "in a child worktree, remove and empty-view empty its folder of the parent's volume and remove nothing" {
  have_instance
  mkdir -p "${checkout}/.vibes/task"
  git -C "${checkout}" worktree add -q --detach "${checkout}/.vibes/task/audit"

  for verb in remove empty-view; do
    : >"${fake}/log"
    run --separate-stderr bash -c "cd '${checkout}/.vibes/task/audit' && '${cli}' ${verb}"
    [[ "${status}" -eq 0 ]]
    [[ "$(logged 'exec ')" == "exec ${container} ${sandbox} empty /work/audit" ]]
    [[ -z "$(logged '(container rm|volume rm)')" ]]
  done
  [[ -d "${fake}/c/${container}" ]]
}

# Covers: two-instances R33
@test "a verb that is not one prints the usage and fails with 2, and remove-checkout wants a name" {
  cli bogus
  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == usage:* ]]
  cli
  [[ "${status}" -eq 2 ]]
  cli remove-checkout
  [[ "${status}" -eq 2 ]]
}

# Covers: two-instances R11
@test "vendor-in-use asks the running container of the named checkout, or the folder's own, and opens nothing" {
  have_instance
  FAKE_VENDOR_IN_USE=$'pins-1\npins-2\n' cli vendor-in-use "${name}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'pins-1\npins-2' ]]
  [[ "$(logged 'exec ')" == "exec ${container} ${sandbox} vendor-in-use" ]]

  : >"${fake}/log"
  FAKE_VENDOR_IN_USE=$'pins-3\n' cli vendor-in-use
  [[ "${output}" == pins-3 ]]
  [[ "$(logged 'exec ')" == "exec ${container} ${sandbox} vendor-in-use" ]]
}

# Covers: two-instances R11
@test "vendor-in-use of a container that does not run prints nothing and asks nothing" {
  have_shared

  cli vendor-in-use some-other-1a2b3c

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ -z "$(logged 'exec ')" ]]
}

# Covers: two-instances R37
@test "floor-df measures the checkout's container with a plain step, or the shared one's, or says none runs with 3" {
  cli floor-df
  [[ "${status}" -eq 3 ]]
  [[ -z "$(logged '(create|start|volume create) ')" ]]

  have_shared
  : >"${fake}/log"
  cli floor-df
  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- df -Pk /$")" ]]

  have_instance
  : >"${fake}/log"
  cli floor-df
  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw --log-name .* --log-at [0-9]+ --log-zone -?[0-9]+ -- df -Pk /$")" ]]
  [[ -z "$(logged "exec ${SHARED_CONTAINER}")" ]]
}

# Covers: step-log R7
@test "floor-df in a container of an image from before the step log runs its df unlogged and returns 0" {
  have_shared
  have_volume "${container}" "${checkout}"
  have_old_image "${NAME_PREFIX}-dev:stale"
  have_container "${container}" true "${NAME_PREFIX}-dev:stale" "${checkout}"
  : >"${fake}/log"

  cli floor-df

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw -- df -Pk /$")" ]]
  [[ -z "$(logged 'exec .* --log-name ')" ]]
}

# Covers: two-instances R2, R37
@test "floor-df runs no step in a container labelled with another folder, and measures the shared instance's disk" {
  have_instance
  have_container "${container}" true "${FAKE_TAG}" "${work}/elsewhere"
  : >"${fake}/log"

  cli floor-df

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec ${container}")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- df -Pk /$")" ]]
}

# Covers: step-log R13
@test "log prints what the sandbox's log-read prints, and starts and holds nothing" {
  have_instance
  : >"${fake}/log"

  FAKE_LOG_READ=$'previous\ncurrent\n' cli log

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'previous\ncurrent' ]]
  [[ -z "${stderr}" ]]
  [[ "$(logged 'exec ')" == "exec ${container} ${sandbox} log-read" ]]
  [[ -z "$(logged '(create|start|volume create|container rm) ')" ]]
  [[ ! -e "${checkout}/.git/solibre-instance" || -z "$(ls "${checkout}/.git/solibre-instance" 2>/dev/null)" ]]
}

# Covers: step-log R13
@test "log from a gate copy prints the step log of its checkout" {
  have_instance
  git -C "${checkout}" worktree add -q --detach "${work}/gate-copy"
  : >"${fake}/log"
  FAKE_LOG_READ=copy run --separate-stderr bash -c "cd '${work}/gate-copy' && VIBES_GATE_CHECKOUT='${checkout}' '${cli}' log"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == copy ]]
  [[ "$(logged 'exec ')" == "exec ${container} ${sandbox} log-read" ]]
}

# Covers: step-log R13
@test "log says there is no step log to read, with 3, when the container is not running" {
  have_shared
  have_volume "${container}" "${checkout}"

  cli log
  [[ "${status}" -eq 3 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "instance: ${container} is not running; no step log to read" ]]

  have_container "${container}" false "${FAKE_TAG}" "${checkout}"
  : >"${fake}/log"
  cli log
  [[ "${status}" -eq 3 ]]
  [[ "${stderr}" == "instance: ${container} is not running; no step log to read" ]]
  [[ -z "$(logged '(create|start|exec) ')" ]]
}

# Covers: step-log R7, R13
@test "log of a container of an image from before the step log says it has none, with 3, and asks it nothing" {
  have_shared
  have_volume "${container}" "${checkout}"
  have_old_image "${NAME_PREFIX}-dev:stale"
  have_container "${container}" true "${NAME_PREFIX}-dev:stale" "${checkout}"
  : >"${fake}/log"

  cli log

  [[ "${status}" -eq 3 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "instance: ${container}'s image has no step log" ]]
  [[ -z "$(logged 'exec ')" ]]
}

# Covers: step-log R13
@test "log of a container labelled with another folder prints R2's line and fails with 1" {
  have_instance
  have_container "${container}" true "${FAKE_TAG}" "${work}/elsewhere"
  : >"${fake}/log"

  cli log

  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == "instance: ${container} belongs to ${work}/elsewhere; make prune-checkouts removes it once that folder is gone" ]]
  [[ -z "$(logged 'exec ')" ]]
}

# Covers: step-log R13
@test "the usage lists fifteen verbs, log among them" {
  cli
  [[ "${status}" -eq 2 ]]
  verbs="${stderr#usage: instance }"
  [[ "$(tr '|' '\n' <<<"${verbs}" | wc -l)" -eq 15 ]]
  [[ "|${verbs}|" == *'|log|'* ]]
}

# Covers: two-instances R25
@test "sandbox-tests runs the image's sandbox tests in the checkout's container, after opening a command" {
  have_instance

  cli sandbox-tests --filter shared

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} /usr/local/libexec/solibre/sandbox-tests --filter shared$")" ]]
}

# Covers: two-instances R31
@test "project-names lists the project's containers and volumes with their labels, and nothing else" {
  have_instance

  cli project-names

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"container ${container} ${checkout}"* ]]
  [[ "${output}" == *"volume ${container} ${checkout}"* ]]
  [[ "${output}" == *"container ${SHARED_CONTAINER} "* ]]
  [[ "$(logged 'container ls')" == *"--filter name=^${NAME_PREFIX}-"* ]]
  [[ "$(logged 'volume ls')" == *"--filter name=^${NAME_PREFIX}-"* ]]
}

# Covers: two-instances R31, R33
@test "remove-checkout removes a checkout instance's container and volume, never the shared instance's or a name this project does not form" {
  have_instance

  cli remove-checkout shared
  [[ "${status}" -ne 0 ]]
  cli remove-checkout store
  [[ "${status}" -ne 0 ]]
  cli remove-checkout 'Not A Name'
  [[ "${status}" -ne 0 ]]
  cli remove-checkout '../x'
  [[ "${status}" -ne 0 ]]
  [[ -d "${fake}/c/${SHARED_CONTAINER}" && -d "${fake}/v/${STORE_VOLUME}" ]]
  [[ -z "$(logged '(container rm|volume rm)')" ]]

  cli remove-checkout "${name}"

  [[ "${status}" -eq 0 ]]
  [[ ! -d "${fake}/c/${container}" && ! -d "${fake}/v/${container}" ]]
  [[ -d "${fake}/c/${SHARED_CONTAINER}" && -d "${fake}/v/${STORE_VOLUME}" ]]
}

# Covers: two-instances R31, R6
@test "remove-checkout says R6's line for each thing it could not remove, fails, and removes the other" {
  have_instance

  FAKE_RM_FAILS="${container}" cli remove-checkout "${name}"

  [[ "${status}" -ne 0 ]]
  [[ "${stderr}" == "cleanup: could not remove ${container}" ]]
  [[ -d "${fake}/c/${container}" && -d "${fake}/v/${container}" ]]
}

# Covers: two-instances R31
@test "prune-seeds prints and removes each seed tree no work volume is labelled with, and keeps the rest" {
  have_instance
  have_volume "${container}" "${checkout}" 1111111111111111111111111111111111111111
  have_volume "${NAME_PREFIX}-none-abcdef" "${work}/nowhere" none

  FAKE_SEEDS=$'1111111111111111111111111111111111111111\n2222222222222222222222222222222222222222' \
    cli prune-seeds

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'seed 2222222222222222222222222222222222222222' ]]
  [[ -n "$(logged 'exec .* seed prune --keep 1111111111111111111111111111111111111111$')" ]]
}

# Covers: two-instances R34
@test "prune-seeds ends its run in the shared container, though its Store calls ran in subshells" {
  have_instance

  FAKE_SEEDS=2222222222222222222222222222222222222222 cli prune-seeds

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} end-run [0-9.]+$")" ]]
}

# Covers: two-instances R6, R31
@test "collect-images removes the dev images no container uses, with their amd64 images, and keeps the others" {
  have_instance
  have_image
  have_image "${NAME_PREFIX}-dev:cccccccccccc"

  cli collect-images

  [[ "${status}" -eq 0 ]]
  [[ -d "${fake}/i/${FAKE_TAG}" ]]
  [[ ! -d "${fake}/i/${NAME_PREFIX}-dev:cccccccccccc" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} end-run [0-9.]+$")" ]]
}

# Covers: two-instances R31
@test "prune-seeds --dry-run prints the same and removes none" {
  have_instance
  have_volume "${container}" "${checkout}" 1111111111111111111111111111111111111111

  FAKE_SEEDS=$'1111111111111111111111111111111111111111\n2222222222222222222222222222222222222222' \
    cli prune-seeds --dry-run

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 'seed 2222222222222222222222222222222222222222' ]]
  [[ -z "$(logged 'seed prune')" ]]
}

# Covers: two-instances R31
@test "prune-seeds with nothing to remove prints nothing, and a bad option is a usage error" {
  have_instance

  cli prune-seeds

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]

  cli prune-seeds --nope
  [[ "${status}" -eq 2 ]]
}
