# Covers: two-instances R7, R11
#
# Vendor folders (flow 7): before a step that sees them, a `store` step lists
# the folders of the tree's pins the store lacks, the shared instance fills
# them from the tree's own get.sh files, once a run, with the fake docker.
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
  have_shared
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  mkdir -p "${checkout}/vendor/kernel/org.a" "${checkout}/vendor/libs/org.b" \
    "${checkout}/scripts" "${checkout}/tools"
  printf 'VERSION=1\n' | tee "${checkout}/vendor/kernel/org.a/get.sh" \
    >"${checkout}/vendor/libs/org.b/get.sh"
  printf 'x\n' >"${checkout}/tools/t.py"
  printf 'y\n' >"${checkout}/scripts/s.sh"
  git -C "${checkout}" add vendor tools scripts
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m pins
  folder_a="org.a@1-$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
  folder_b="org.b@1-$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
  python=/opt/solibre-python/bin/python
}

# Prints the logged `store` steps that list the missing folders.
listings() {
  logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind store "
}

# Prints the logged fills, which run in the shared container.
fills() {
  logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c "
}

# Covers: two-instances R7, R11
@test "a step that sees the vendor folders first lists the ones the store lacks, with a store step" {
  run_inst 'instance::open command && instance::step make -- true'

  [[ "${status}" -eq 0 ]]
  [[ "$(listings)" == *"--os ro --store rw --log-name "*" --log-at "*" --log-zone "*" -- ${python} -m tools.store --store /store vendor missing ${folder_a} ${folder_b}" ]]
  # The listing is before the step itself.
  [[ "$(grep -n -E 'run --run [0-9.]+ --kind (store|make) ' "${fake}/log" | sed -E 's/.*--kind ([a-z]+) .*/\1/' | tr '\n' ' ')" == 'store make ' ]]
}

# Covers: two-instances R7
@test "with every folder in the store nothing is filled" {
  run_inst 'instance::open command && instance::step make -- true'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(fills)" ]]
  [[ -z "$(logged "exec -i ${SHARED_CONTAINER}")" ]]
}

# Covers: two-instances R7, R11
@test "a missing folder is filled in the shared instance from the tree's own get.sh files, then the step runs" {
  FAKE_VENDOR_MISSING="${folder_a}" run_inst 'instance::open command && instance::step make -- true'

  [[ "${status}" -eq 0 ]]
  [[ "$(fills | wc -l)" -eq 1 ]]
  fill="$(fills)"
  [[ "${fill}" == *" sh vendor/kernel/org.a=${folder_a}" ]]
  [[ "${fill}" != *"${folder_b}"* ]]
  names="$(for f in "${fake}"/stdin.*; do tar -tf "${f}" 2>/dev/null; done | grep -v '/$' | sort)"
  [[ "${names}" == *'vendor/kernel/org.a/get.sh'* && "${names}" == *'tools/t.py'* && "${names}" == *'scripts/s.sh'* ]]
  [[ "$(grep -n -E 'kind (store|make) |drop --run [0-9.]+ -- sh -c' "${fake}/log" | sed -E 's/.*(kind ([a-z]+) |-- sh -c).*/\2/' | tr '\n' ' ')" == 'store  make ' ]]
}

# Covers: two-instances R7
@test "the fill runs each folder's get.sh through the Store's fill, one after another, and ends at the first failure" {
  FAKE_VENDOR_MISSING="${folder_a} ${folder_b}" run_inst 'instance::open command && instance::step make -- true'

  [[ "${status}" -eq 0 ]]
  fill="$(fills)"
  [[ "${fill}" == *" sh vendor/kernel/org.a=${folder_a} vendor/libs/org.b=${folder_b}" ]]
  [[ "${fill}" == *"vendor fill"* ]]
}

# Covers: two-instances R7
@test "the listing and the fill are once a run: a second step asks nothing" {
  FAKE_VENDOR_MISSING="${folder_a}" run_inst 'instance::open command
instance::step make -- true
instance::step obj -- true'

  [[ "${status}" -eq 0 ]]
  [[ "$(listings | wc -l)" -eq 1 ]]
  [[ "$(fills | wc -l)" -eq 1 ]]
}

# Covers: two-instances R7
@test "a failed fill fails the step without running it, and the next step tries again" {
  FAKE_VENDOR_MISSING="${folder_a}" FAKE_EXEC_FAILS="vendor/kernel/org.a=${folder_a}" \
    run_inst 'instance::open command
instance::step make -- true
printf "%s\n" "$?"
instance::step make -- true
printf "%s\n" "$?"'

  [[ "${lines[0]}" -eq 1 && "${lines[1]}" -eq 1 ]]
  [[ "$(listings | wc -l)" -eq 2 ]]
  [[ -z "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind make ")" ]]
}

# Covers: two-instances R7
@test "a command started under a run joins its once-a-run marker" {
  FAKE_VENDOR_MISSING="${folder_a}" run_inst "instance::open command
instance::step make -- true
bash -c 'source ${scripts}/lib/instance/instance.bash
instance::open command
instance::step make -- true'"

  [[ "${status}" -eq 0 ]]
  [[ "$(listings | wc -l)" -eq 1 ]]
  [[ "$(fills | wc -l)" -eq 1 ]]
}

# Covers: two-instances R11
@test "a step of a kind that sees no vendor folders lists nothing" {
  run_inst 'instance::open command && instance::step plain -- true'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(listings)" ]]
}
