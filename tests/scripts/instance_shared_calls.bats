# Covers: two-instances R1, R5, R17
#
# What runs in the shared instance (flow 7's and flow 15's carriers):
# instance::shared and instance::scan_image make a shared scratch folder of
# their own per call, stream files into it, run the command in it under the
# sandbox's drop, and remove it on every exit path, with the fake docker.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  sandbox=/usr/local/libexec/solibre/step-sandbox
  mkdir -p "${checkout}/tools/store" "${checkout}/scripts" "${checkout}/other"
  printf 'x\n' >"${checkout}/tools/store/a.py"
  printf 'y\n' >"${checkout}/scripts/b.sh"
  printf 'z\n' >"${checkout}/other/c.txt"
  git -C "${checkout}" add tools scripts other
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m files
  printf 'untracked\n' >"${checkout}/note.json"
  have_shared
}

# Prints the names of the files of the tar a call streamed in, one a line,
# sorted: the fake keeps what each `docker exec -i` read.
streamed_names() {
  local file
  for file in "${fake}"/stdin.*; do
    tar -tf "${file}" 2>/dev/null || true
  done | grep -v '/$' | sort
}

# Covers: two-instances R1, R5
@test "shared streams the tracked files under the paths into a folder of its own and runs the command there under drop" {
  run_inst 'instance::shared tools scripts -- ls'

  [[ "${status}" -eq 0 ]]
  [[ "$(streamed_names)" == $'scripts/b.sh\ntools/store/a.py' ]]
  [[ -n "$(logged "exec -i ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- tar -x --no-same-owner -C /var/tmp/solibre/[0-9.]+/1$")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c cd .* sh /var/tmp/solibre/[0-9.]+/1 ls$")" ]]
}

# Makes the checkout's instance, running, and sets container for the test.
checkout_runs() {
  container="$(instance_container "$(instance_context "${checkout}" | sed -n 2p)")"
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" "${1:-true}" "${FAKE_TAG}" "${2:-${checkout}}"
}

# Covers: step-log R1, R4
@test "a shared call logs its start and end to the checkout's container, around its command only" {
  checkout_runs
  run_inst 'instance::shared tools -- echo hi there'

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}${stderr}" ]]
  [[ "$(logged "exec ${SHARED_CONTAINER} ${sandbox} log ")" == '' ]]
  start="$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] start: step [0-9]+\.[0-9]+ [0-9]+-[0-9]+ shared echo hi there$")"
  end="$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ok: step [0-9]+\.[0-9]+ [0-9]+-[0-9]+ shared echo hi there \([0-9]+ s\)$")"
  [[ -n "${start}" && -n "${end}" ]]
  # In the log's order: the folder is made and filled before the start line,
  # and removed after the end line.
  order="$(grep -n -E "(drop .* -- mkdir|drop .* -- tar|drop .* sh -c cd|log \[.*(start|ok): step|drop .* -- rm)" "${fake}/log" | sed -E 's/^[0-9]+://; s/^exec (-i )?[^ ]+ [^ ]+ //; s/ .*//' | tr '\n' ' ')"
  [[ "${order}" == 'drop drop log drop log drop ' ]]
}

# Covers: step-log R4
@test "nothing is logged when the checkout's container is stopped, absent, or another folder's" {
  run_inst 'instance::shared tools -- true'
  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec .* ${sandbox} log ")" ]]

  checkout_runs false
  run_inst 'instance::shared tools -- true'
  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec .* ${sandbox} log ")" ]]

  checkout_runs true "${work}/elsewhere"
  run_inst 'instance::shared tools -- true'
  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec .* ${sandbox} log ")" ]]
}

# Covers: step-log R7
@test "a log line that can't be written changes no status and prints nothing" {
  checkout_runs
  FAKE_EXEC_FAILS=log run_inst 'instance::shared tools -- true'
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}${stderr}" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} log ")" ]]
  FAKE_EXEC_FAILS=log FAKE_EXIT_ON='sh=7' run_inst 'instance::shared tools -- true'
  [[ "${status}" -eq 7 ]]
}

# Covers: two-instances R1, R5
@test "shared removes the call's folder when the command has ended, whatever its status" {
  FAKE_EXEC_FAILS=failing run_inst 'instance::shared tools -- failing'

  [[ "${status}" -eq 1 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- rm -rf -- /var/tmp/solibre/[0-9.]+/1$")" ]]
}

# Covers: two-instances R1, R5
@test "each call has a folder of its own, and the global names the one the call made" {
  run_inst 'instance::shared tools -- true
first="${INSTANCE_SHARED_DIR}"
instance::shared tools -- true
printf "%s\n%s\n" "${first}" "${INSTANCE_SHARED_DIR}"'

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == /var/tmp/solibre/*/1 ]]
  [[ "${lines[1]}" == /var/tmp/solibre/*/2 ]]
}

# Covers: two-instances R1, R5
@test "with --with, an untracked file is streamed too" {
  run_inst 'instance::shared --with note.json tools -- true'

  [[ "${status}" -eq 0 ]]
  [[ "$(streamed_names)" == $'note.json\ntools/store/a.py' ]]
}

# Covers: two-instances R1, R7
@test "with --commit, the files are those of the commit, not the tree's" {
  printf 'changed\n' >"${checkout}/tools/store/a.py"
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -am later
  first="$(git -C "${checkout}" rev-parse HEAD~1)"

  run_inst "instance::shared --commit ${first} tools -- true"

  [[ "${status}" -eq 0 ]]
  [[ "$(streamed_names)" == 'tools/store/a.py' ]]
  [[ "$(for f in "${fake}"/stdin.*; do tar -xOf "${f}" tools/store/a.py 2>/dev/null; done)" == x ]]
}

# Covers: two-instances R1
@test "a commit that is not there fails the call and runs nothing" {
  run_inst 'instance::shared --commit deadbeef tools -- true'

  [[ "${status}" -ne 0 ]]
  [[ -z "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c")" ]]
}

# Covers: two-instances R1
@test "--stdin gives the command the caller's input" {
  run_inst 'printf data | instance::shared --stdin tools -- cat'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec -i ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c")" ]]
  grep -lx data "${fake}"/stdin.*
}

# Covers: two-instances R17
@test "no option lets a shared command write the store's seeds and root file systems" {
  run_inst 'instance::shared --store-writer tools -- true'

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == *'unknown option --store-writer'* ]]
  [[ -z "$(logged "exec .*--store-writer")" ]]
}

# Covers: two-instances R5, R17
@test "every exec into the shared container runs the sandbox" {
  run_inst 'instance::shared tools scripts -- true'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec .*${SHARED_CONTAINER}")" ]]
  while read -r line; do
    [[ "${line}" == *"${sandbox}"* ]]
  done < <(logged "exec .*${SHARED_CONTAINER}")
}

# Covers: two-instances R1, R34
@test "close ends the run in the shared container, which removes the run's folder" {
  run_inst 'instance::shared tools -- true'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} end-run [0-9.]+$")" ]]
}

# Covers: two-instances R34; shared-store R6
@test "close says R6's line when it could not remove the shared call's folders, and keeps the status" {
  FAKE_EXIT_ON='end-run=1' run_inst 'instance::shared tools -- true'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" == "cleanup: could not remove the scratch folders of run "*" in ${SHARED_CONTAINER}" ]]
}

# Covers: two-instances R1, R34
@test "a shell that made no shared call has nothing to end in the shared container" {
  run_inst 'instance::open shared'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec ${SHARED_CONTAINER} ${sandbox} end-run")" ]]
}

# Covers: two-instances R46
@test "scan_image streams the saved image into image.tar of the folder and names it to the command" {
  run_inst "instance::scan_image ${FAKE_TAG} tools -- trivy"

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "image save ${FAKE_TAG}$")" ]]
  [[ -n "$(logged "exec -i ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- tee -- /var/tmp/solibre/[0-9.]+/1/image.tar$")" ]]
  [[ -n "$(logged "exec -e SOLIBRE_IMAGE_ARCHIVE=/var/tmp/solibre/[0-9.]+/1/image.tar ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c")" ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- rm -rf -- /var/tmp/solibre/[0-9.]+/1$")" ]]
}

# Covers: two-instances R5
@test "the command line's shared and scan-image verbs are the functions" {
  run --separate-stderr bash -c "cd '${checkout}' && '${scripts}/instance' shared tools -- true"
  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- sh -c")" ]]

  run --separate-stderr bash -c "cd '${checkout}' && '${scripts}/instance' scan-image ${FAKE_TAG} tools -- true"
  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "image save ${FAKE_TAG}$")" ]]
}
