# Covers: two-instances R1, R8, R9
#
# Seeds (flows 1 and 8): a new work volume is labelled with the seed tree of
# master's head, built in the shared instance when the store lacks it, or with
# `none` and R9's line; an existing volume whose labelled seed is gone has it
# rebuilt before its container's first setup, with the fake docker, which
# keeps the seed trees that a publish makes.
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
  mkdir -p "${checkout}/tools" "${checkout}/scripts"
  printf 'x\n' >"${checkout}/tools/t.py"
  printf 'y\n' >"${checkout}/scripts/s.sh"
  git -C "${checkout}" add tools scripts
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m base
  have_shared
}

# Makes master a commit above the checkout's, with the files the seed build
# reads, and prints nothing. The commit's hash is in ${commit}.
# Arguments:
#   with or without the sandbox labels' inputs, and with or without the
#   Makefile's _seed target.
make_master() {
  local labels="$1" seed="$2"
  git -C "${checkout}" switch -q -c master
  mkdir -p "${checkout}/vendor/kernel/org.a"
  printf 'VERSION=1\n' >"${checkout}/vendor/kernel/org.a/get.sh"
  git -C "${checkout}" add vendor
  if [[ "${labels}" == with ]]; then
    mkdir -p "${checkout}/docker/instance"
    printf 'SYS_ADMIN\n' >"${checkout}/docker/instance/capabilities"
    printf '{}\n' >"${checkout}/docker/instance/seccomp.json"
    git -C "${checkout}" add docker
  fi
  if [[ "${seed}" == with ]]; then
    printf '.PHONY: _seed\n    _seed: _compile\n' >"${checkout}/Makefile"
  else
    printf '.PHONY: build\nbuild:\n' >"${checkout}/Makefile"
  fi
  git -C "${checkout}" add Makefile
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m master
  commit="$(git -C "${checkout}" rev-parse HEAD)"
  git -C "${checkout}" switch -q main
  # The shared container runs master's image, or the tree's under R1's exception.
  [[ "${labels}" != with ]] || have_shared "${FAKE_MASTER_TAG}"
  folder_a="org.a@1-$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
}

# Prints the calls the seed flow makes, in the order they are logged, as one
# line of words.
sequence() {
  grep -oE 'vendor fill|seed list|seed prepare|--kind seed|seed publish|seed abandon|seed prune|volume create|create --init' "${fake}/log" \
    | tr '\n' ',' || true
}

# Prints the label a work volume has for its seed.
seed_of() {
  cat "${fake}/v/$1/label.org.solibre.seed"
}

# Covers: two-instances R9, R10
@test "a new volume's seed tree is built from master's head, offline, in the shared instance, and the volume is labelled with it" {
  make_master with with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == "${commit}" ]]
  [[ "$(sequence)" == 'seed list,vendor fill,seed list,seed prepare,--kind seed,seed publish,volume create,seed prune,create --init,' ]]
}

# Covers: two-instances R9
@test "the seed build archives master's head as it was read, and runs make _seed as one seed step with no network of its own" {
  make_master with with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec -i ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* seed prepare ${commit}$")" ]]
  names="$(for f in "${fake}"/stdin.*; do tar -tf "${f}" 2>/dev/null; done | sort -u)"
  [[ "${names}" == *Makefile* && "${names}" == *docker/instance/capabilities* ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} run --run [0-9.]+ --kind seed --tree shared --os rw --store rw --root memory --vendor vendor/kernel/org.a=${folder_a} -- make _seed$")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ --store-writer -- sh -c .* seed publish ${commit}$")" ]]
}

# Covers: gate-speed-3 R22, R23
@test "the seed step is called with the weight of SOLIBRE_RUN_WEIGHT" {
  make_master with with

  SOLIBRE_RUN_WEIGHT=10 run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} run --run [0-9.]+ --weight 10 --kind seed ")" ]]
}

# Covers: two-instances R7, R9
@test "the commit's vendor folders are filled first, from the commit's own pins" {
  make_master with with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c .* sh vendor/kernel/org.a=${folder_a}$")" ]]
  names="$(for f in "${fake}"/stdin.*; do tar -tf "${f}" 2>/dev/null; done | sort -u)"
  [[ "${names}" == *vendor/kernel/org.a/get.sh* ]]
}

# Covers: two-instances R9
@test "a seed tree the store has is not built again" {
  make_master with with

  FAKE_SEEDS="${commit}" run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == "${commit}" ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
  [[ -z "$(logged 'exec .* --kind seed')" ]]
}

# Covers: two-instances R9
@test "with no master the volume is labelled none, and R9's line is printed once" {
  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == none ]]
  [[ "${stderr}" == *'no seed tree of master: there is no master; starting empty'* ]]
  [[ "$(grep -c 'no seed tree of master' <<<"${stderr}")" -eq 1 ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
}

# Covers: two-instances R9
@test "a master whose Makefile has no _seed target gives none, with R9's line, and no seed is prepared" {
  make_master with without

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == none ]]
  [[ "${stderr}" == *"no seed tree of master: master's Makefile has no _seed target; starting empty"* ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
}

# Covers: two-instances R1, R9
@test "under R1's exception the volume is none, the tree's image is the shared container's, master's image is not built and nothing is prepared" {
  make_master without with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == none ]]
  [[ "${stderr}" == *"shared instance: master's image predates instances; using ${FAKE_TAG}"* ]]
  [[ "${stderr}" == *"no seed tree of master: master's image predates instances; starting empty"* ]]
  [[ -z "$(logged 'build-image --master')" ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
  [[ "$(cat "${fake}/c/${SHARED_CONTAINER}/image")" == "${FAKE_TAG}" ]]
}

# Covers: two-instances R9
@test "a build that fails gives none with R9's line, abandons the seed and goes on" {
  make_master with with

  FAKE_EXIT_ON='_seed=1' run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(seed_of "${container}")" == none ]]
  [[ "${stderr}" == *'no seed tree of master: its build failed; starting empty'* ]]
  [[ -n "$(logged 'exec .* seed abandon')" ]]
  [[ -z "$(logged 'exec .* seed publish')" ]]
  [[ -z "$(logged 'exec .* seed prune')" ]]
  [[ -d "${fake}/c/${container}" ]]
}

# Covers: two-instances R9
@test "master moving after it was read changes nothing: the seed is built and labelled for the commit read" {
  make_master with with

  FAKE_ON_SEED_LIST="git -C '${checkout}' branch -f master main" \
    run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(git -C "${checkout}" rev-parse master)" != "${commit}" ]]
  [[ "$(seed_of "${container}")" == "${commit}" ]]
  [[ -n "$(logged "exec .* seed prepare ${commit}$")" ]]
  [[ -n "$(logged "exec .* seed publish ${commit}$")" ]]
}

# Covers: two-instances R9
@test "after a seed was built, prune seeds keeps every seed a work volume is labelled with" {
  make_master with with
  have_volume "${NAME_PREFIX}-other-abcdef" "${work}/elsewhere" ffffffffffffffffffffffffffffffffffffffff
  have_volume "${NAME_PREFIX}-empty-abcdef" "${work}/nowhere" none

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec .* seed prune --keep ffffffffffffffffffffffffffffffffffffffff --keep ${commit}$")" ||
  -n "$(logged "exec .* seed prune --keep ${commit} --keep ffffffffffffffffffffffffffffffffffffffff$")" ]]
  [[ -z "$(logged 'exec .* --keep none')" ]]
}

# Covers: two-instances R9
@test "an existing volume whose labelled seed is gone has it built again before its container is made" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(sequence)" == 'seed list,vendor fill,seed list,seed prepare,--kind seed,seed publish,create --init,' ]]
  [[ "$(seed_of "${container}")" == "${commit}" ]]
}

# Covers: two-instances R9
@test "an existing volume whose labelled seed the store has needs nothing built" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"

  FAKE_SEEDS="${commit}" run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
}

# Covers: two-instances R9
@test "an existing volume labelled none asks the store nothing" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" none

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged 'exec .* seed list')" ]]
}

# Covers: two-instances R1, R9
@test "under R1's exception a missing labelled seed fails the run with the named line, builds nothing and makes no container" {
  make_master without with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"instance: seed tree ${commit} could not be rebuilt; make clean recreates the instance"* ]]
  [[ -z "$(logged 'exec .* seed prepare')" ]]
  [[ ! -d "${fake}/c/${container}" ]]
}

# Covers: two-instances R9
@test "a rebuild that fails fails the run with the same line" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"

  FAKE_EXIT_ON='_seed=1' run_inst 'instance::open command'

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"instance: seed tree ${commit} could not be rebuilt; make clean recreates the instance"* ]]
  [[ ! -d "${fake}/c/${container}" ]]
}

# Covers: two-instances R4, R9
@test "a replaced container's first setup gets the same seed check as a stopped one's" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"
  have_container "${container}" true "${NAME_PREFIX}-dev:cccccccccccc" "${checkout}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged 'container rm -f')" ]]
  [[ -n "$(logged 'exec .* seed prepare')" ]]
}

# Covers: step-log R1, R4
@test "the seed step is a step of the checkout's log, written by the host while its container runs" {
  make_master with with
  have_image
  have_image "${NAME_PREFIX}-dev:cccccccccccc"
  have_volume "${container}" "${checkout}" "${commit}"
  have_container "${container}" true "${NAME_PREFIX}-dev:cccccccccccc" "${checkout}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] start: step [0-9]+\.[0-9]+ [0-9]+-[0-9]+ seed make _seed$")" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ok: step [0-9]+\.[0-9]+ [0-9]+-[0-9]+ seed make _seed \([0-9]+ s\)$")" ]]
}

# Covers: two-instances R9
@test "a stopped container's first setup gets the seed check too" {
  make_master with with
  have_image
  have_volume "${container}" "${checkout}" "${commit}"
  have_container "${container}" false "${FAKE_TAG}" "${checkout}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged 'exec .* seed prepare')" ]]
}

# Covers: two-instances R9, R16
@test "holds the seed flow took are let go: no seed-build or seeds record is left" {
  make_master with with

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  for hold in seed-build seeds image shared; do
    [[ -z "$(ls "${XDG_STATE_HOME}/${NAME_PREFIX}/${hold}" 2>/dev/null)" ]]
  done
}

# Covers: two-instances R16
@test "a seed build waits for another's seed-build hold, printing R16's line with the seed tree" {
  make_master with with
  mkdir -p "${XDG_STATE_HOME}/${NAME_PREFIX}/seed-build"
  sleep 3 &
  holder_pid=$!
  start="$(ps -o lstart= -p "${holder_pid}" | tr -s ' ' | sed -e 's/^ //' -e 's/ $//')"
  printf 'other %s %s\n' "${holder_pid}" "${start}" \
    >"${XDG_STATE_HOME}/${NAME_PREFIX}/seed-build/99.1.exclusive"

  run_inst 'instance::open command'
  wait "${holder_pid}" || true

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == *"waiting for seed tree ${commit}: in use by other (pid ${holder_pid})"* ]]
}
