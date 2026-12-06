# Covers: two-instances R2, R3, R4, R6, R15, R17
#
# Ensuring a checkout's instance (flow 1, without its seeds): what it creates,
# starts and replaces, with the fake docker, which keeps containers and
# volumes as folders and logs every call. The shared instance is there, as
# instance_shared.bats covers making it.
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
}

# Covers: two-instances R2, R3, R17
@test "a missing instance is made: its volume, then its container with the sandbox's options, started and set up" {
  run_inst 'instance::open command && echo "${INSTANCE_TAG}"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${FAKE_TAG}" ]]
  [[ "$(cat "${fake}/v/${container}/label.org.solibre.root")" == "${checkout}" ]]
  [[ "$(cat "${fake}/v/${container}/label.org.solibre.seed")" == none ]]
  create="$(cat "${fake}/c/${container}/create")"
  [[ "${create}" == *"--init --name ${container} "* ]]
  [[ "${create}" == *"--cap-add SYS_ADMIN --cap-add NET_ADMIN "* ]]
  [[ "${create}" == *"--security-opt no-new-privileges "* ]]
  [[ "${create}" == *"--network none "* ]]
  [[ "${create}" == *"--label org.solibre.root=${checkout} "* ]]
  [[ "${create}" == *"-v ${checkout}:/checkout -v ${container}:/work -v ${STORE_VOLUME}:/store ${FAKE_TAG} sleep infinity" ]]
  [[ "$(cat "${fake}/c/${container}/run")" == true ]]
  [[ "$(cat "${fake}/c/${container}/label.org.solibre.root")" == "${checkout}" ]]
  [[ -n "$(logged "exec ${container} /usr/local/libexec/solibre/step-sandbox init --seed none")" ]]
}

# Covers: step-log R3
@test "an image build is a timed item in the running checkout's step log, ok when it builds and failed when it fails" {
  local sandbox=/usr/local/libexec/solibre/step-sandbox
  have_volume "${container}" "${checkout}"
  have_image "${NAME_PREFIX}-dev:stale"
  have_container "${container}" true "${NAME_PREFIX}-dev:stale" "${checkout}"
  rm -rf "${fake}/i/${FAKE_TAG}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] start: build [0-9]+\.[0-9]+ [0-9]+-[0-9]+ --quiet$")" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ok: build [0-9]+\.[0-9]+ [0-9]+-[0-9]+ --quiet \([0-9]+ s\)$")" ]]
  # A call that only prints the tag is no item.
  [[ -z "$(logged "exec .* log .*--print-tag")" ]]

  : >"${fake}/log"
  have_image "${NAME_PREFIX}-dev:stale"
  have_container "${container}" true "${NAME_PREFIX}-dev:stale" "${checkout}"
  rm -rf "${fake}/i/${FAKE_TAG}"
  FAKE_BUILD_FAILS=1 run_inst 'instance::open command'

  [[ "${status}" -ne 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ==> build [0-9]+\.[0-9]+ [0-9]+-[0-9]+ --quiet failed \([0-9]+ s\)$")" ]]
}

# Covers: step-log R4
@test "a run that creates its checkout's instance logs nothing before its container runs" {
  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged 'create ')" ]]
  [[ -z "$(logged 'exec .* log ')" ]]
}

# Covers: two-instances R17
@test "the container's capabilities and profile come from its image's labels alone" {
  have_image "${FAKE_TAG}"
  printf 'CHOWN\n' >"${fake}/i/${FAKE_TAG}/label.org.solibre.capabilities"
  printf '{"labelled":true}\n' >"${fake}/i/${FAKE_TAG}/label.org.solibre.seccomp"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  create="$(cat "${fake}/c/${container}/create")"
  [[ "${create}" == *"--cap-add CHOWN "* ]]
  [[ "${create}" != *SYS_ADMIN* ]]
  [[ "$(cat "${fake}/c/${container}/seccomp")" == '{"labelled":true}' ]]
}

# Covers: two-instances R17
@test "an image without the sandbox's labels makes no container" {
  have_image "${FAKE_TAG}"
  rm "${fake}/i/${FAKE_TAG}/label.org.solibre.capabilities"

  run_inst 'instance::open command'

  [[ "${status}" -eq 1 ]]
  [[ ! -d "${fake}/c/${container}" ]]
}

# Covers: two-instances R6
@test "the image of the tree's inputs is built, when it is missing, before the container is made" {
  rm -rf "${fake}/i/${FAKE_TAG}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -d "${fake}/i/${FAKE_TAG}" ]]
  [[ "$(logged 'build-image --quiet')" == 'build-image --quiet' ]]
  [[ "$(grep -n 'build-image' "${fake}/log" | head -n 1 | cut -d: -f1)" -lt "$(grep -n '^create ' "${fake}/log" | head -n 1 | cut -d: -f1)" ]]
}

# Covers: two-instances R3
@test "a running container of the tree's image is used as it is, with nothing created, started or removed" {
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged '(create|start|container rm|volume (create|rm)) ')" ]]
  [[ -z "$(logged 'build-image')" ]]
}

# Covers: two-instances R3
@test "a stopped container is started again, with its volume as it was" {
  have_image
  have_volume "${container}" "${checkout}" some-seed
  have_container "${container}" false "${FAKE_TAG}" "${checkout}"

  FAKE_SEEDS=some-seed run_inst 'instance::open command && echo "${INSTANCE_SEED}"'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == some-seed ]]
  [[ "$(cat "${fake}/c/${container}/run")" == true ]]
  [[ -z "$(logged '(create|container rm|volume (create|rm)) ')" ]]
  [[ -n "$(logged "start ${container}")" ]]
  [[ -n "$(logged "exec ${container} .* init --seed some-seed")" ]]
}

# Covers: two-instances R4
@test "a container of another image is replaced by one of the tree's, keeping its volume" {
  have_image
  have_image "${NAME_PREFIX}-dev:cccccccccccc"
  have_volume "${container}" "${checkout}" some-seed
  have_container "${container}" true "${NAME_PREFIX}-dev:cccccccccccc" "${checkout}"

  FAKE_SEEDS=some-seed run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${fake}/c/${container}/image")" == "${FAKE_TAG}" ]]
  [[ "$(cat "${fake}/c/${container}/run")" == true ]]
  [[ -n "$(logged "container rm -f ${container}")" ]]
  [[ -z "$(logged 'volume (create|rm) ')" ]]
  [[ -n "$(logged "exec ${container} .* init --seed some-seed")" ]]
}

# Covers: two-instances R2
@test "a container labelled with another folder is refused, with nothing used, created or removed" {
  have_image
  have_container "${container}" true "${FAKE_TAG}" "${work}/elsewhere"

  run_inst 'instance::open command'

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "instance: ${container} belongs to ${work}/elsewhere; make prune-checkouts removes it once that folder is gone" ]]
  [[ -z "$(logged '(create|start|exec|container rm|volume (create|rm)) ')" ]]
}

# Covers: two-instances R2
@test "a work volume labelled with another folder is refused the same way, and its container is left" {
  have_image
  have_volume "${container}" "${work}/elsewhere"

  run_inst 'instance::open command'

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"belongs to ${work}/elsewhere; make prune-checkouts removes it once that folder is gone" ]]
  [[ ! -d "${fake}/c/${container}" ]]
  [[ -z "$(logged '(create|start|exec|container rm|volume (create|rm)) ')" ]]
}

# Covers: two-instances R2
@test "a container and a volume of this folder, however its path was spelled, are its own" {
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  ln -s "${checkout}" "${work}/link"

  run bash -c "cd '${work}/link' && source '${scripts}/lib/instance/instance.bash' && instance::open command"

  [[ "${status}" -eq 0 ]]
}

# Covers: two-instances R3
@test "three runs that need a missing instance at once go on, with one container" {
  for i in 1 2 3; do
    (
      inst 'instance::open command' >"${work}/out.${i}" 2>&1
      echo $? >"${work}/status.${i}"
    ) &
  done
  wait

  cat "${work}"/out.* >&2
  for i in 1 2 3; do
    [[ "$(cat "${work}/status.${i}")" -eq 0 ]]
  done
  [[ "$(logged 'create ' | wc -l)" -eq 1 ]]
  [[ "$(logged 'volume create ' | wc -l)" -eq 1 ]]
}

# Covers: two-instances R3
@test "a container another creator made first is theirs and ours, with no failure" {
  FAKE_CREATE_RACES=1 run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ "$(logged 'create ' | wc -l)" -eq 1 ]]
}

# Covers: two-instances R4, R16
@test "a replacement waits for a run that uses the container, with R16's line once, and then both end" {
  have_image
  have_image "${NAME_PREFIX}-dev:cccccccccccc"
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${NAME_PREFIX}-dev:cccccccccccc" "${checkout}"
  # The other run uses the old image's container, as one made it, until told.
  (
    inst "FAKE_TAG='${NAME_PREFIX}-dev:cccccccccccc'; instance::open command
      echo up >'${work}/user-up'
      for _ in {1..600}; do [[ -e '${work}/user-go' ]] && break; sleep 0.05; done" \
      >"${work}/user.out" 2>&1
  ) &
  user=$!
  for _ in {1..600}; do
    [[ -e "${work}/user-up" ]] && break
    sleep 0.05
  done

  (
    inst 'instance::open command; echo replaced' >"${work}/new.out" 2>"${work}/new.err"
    echo $? >"${work}/new.status"
  ) &
  new=$!
  sleep 1
  [[ ! -e "${work}/new.status" ]]
  [[ -z "$(logged 'container rm')" ]]
  touch "${work}/user-go"
  wait "${user}" "${new}"

  [[ "$(cat "${work}/new.status")" -eq 0 ]]
  [[ "$(cat "${work}/new.out")" == replaced ]]
  [[ "$(grep -c '^waiting for ' "${work}/new.err")" -eq 1 ]]
  grep -q "^waiting for ${container}: in use by bash (pid [0-9]*)$" "${work}/new.err"
  [[ "$(cat "${fake}/c/${container}/image")" == "${FAKE_TAG}" ]]
}
