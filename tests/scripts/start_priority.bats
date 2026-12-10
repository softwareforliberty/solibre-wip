# The start priority component: scripts/start-priority.sh runs a command at its
# front's niceness on behalf of a body started below it, and ends the body, the
# server and every served command on every exit.

bats_require_minimum_version 1.5.0

# Covers: gate-speed-3 R21
@test "only scripts/audit sources start-priority.sh" {
  # The tests run in a step, where there is no git: search the files.
  run grep -rlE '(^|[;&|[:space:]])(source|\.)[[:space:]].*start-priority\.sh' \
    Makefile scripts tests tools docker \
    --exclude=audit --exclude=start-priority.sh --exclude=start_priority.bats

  # grep finds nothing, status 1, when no other file sources it.
  [[ "${status}" -eq 1 ]]
  [[ -z "${output}" ]]
}

setup() {
  # shellcheck source=/dev/null
  source scripts/start-priority.sh
  work="$(mktemp -d)"
  export START_PRIORITY_DIR="${work}"
  mkfifo "${work}/requests"
  # The server holds no descriptor of bats's own, which would hold its run.
  (start_priority::serve) 3>&- &
  server=$!
  printf '%s\n' "${server}" >"${work}/server.pid"
}

teardown() {
  kill "${server}" 2>/dev/null || true
  wait "${server}" 2>/dev/null || true
  rm -rf "${work}"
}

# Covers: gate-speed-3 R32
@test "a served command's stdout and stderr come back each on its own stream" {
  run --separate-stderr start_priority::run sh -c 'echo out; echo err >&2'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == out ]]
  [[ "${stderr}" == err ]]
}

# Covers: gate-speed-3 R32
@test "a served command's status is the run's status" {
  run start_priority::run sh -c 'exit 7'

  [[ "${status}" -eq 7 ]]
}

# Covers: gate-speed-3 R32
@test "a command that can't start is status 127" {
  run -127 --separate-stderr start_priority::run /nonexistent/command

  [[ "${status}" -eq 127 ]]
  [[ -z "${output}" ]]
}

# Covers: gate-speed-3 R32
@test "a served command runs in the caller's folder with the caller's SOLIBRE_RUN" {
  mkdir "${work}/there"
  cd "${work}/there"

  # shellcheck disable=SC2016 # The step's shell expands it.
  SOLIBRE_RUN=run-42 run start_priority::run sh -c 'pwd -P; echo "${SOLIBRE_RUN}"'

  [[ "${output}" == "$(pwd -P)"$'\n'run-42 ]]
}

# Covers: gate-speed-3 R32
@test "requests are served one after another" {
  run start_priority::run echo first
  [[ "${output}" == first ]]

  run start_priority::run echo second
  [[ "${output}" == second ]]
}

# Covers: gate-speed-3 R32
@test "output arrives while the command still runs" {
  # shellcheck disable=SC2016 # The step's shell expands it.
  start_priority::run sh -c 'echo first; while [ ! -e "$1" ]; do sleep 0.1; done' \
    sh "${work}/go" >"${work}/out" &
  local client=$!
  local tries=0
  until [[ -s "${work}/out" ]] || ((++tries > 100)); do sleep 0.1; done

  [[ "$(cat "${work}/out")" == first ]]
  touch "${work}/go"
  wait "${client}"
}

# Covers: gate-speed-3 R32
@test "a gone server fails the run at once, before it opens any FIFO" {
  kill "${server}"
  wait "${server}" || true
  local before
  before="$(ls "${work}")"

  run --separate-stderr start_priority::run echo hi

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == "start priority: server ${server} is gone" ]]
  [[ "$(ls "${work}")" == "${before}" ]]
}

# Covers: gate-speed-3 R32
@test "a server that ends mid-request is no status" {
  # The command ends the server, and the job around it, before any status.
  # shellcheck disable=SC2016 # The step's shell expands it.
  run --separate-stderr start_priority::run sh -c \
    'kill -9 "$(cat "$1/server.pid")" "$PPID"' sh "${work}"

  [[ "${status}" -eq 1 ]]
  [[ "${stderr}" == *"start priority: no status for sh -c "* ]]
}

# Covers: gate-speed-3 R32
@test "a TERM to the server ends the running command's whole process group" {
  # shellcheck disable=SC2016 # The step's shell expands it.
  start_priority::run sh -c 'sleep 60 & echo $! >"$1"; wait' sh "${work}/sleeper" \
    >/dev/null 2>&1 &
  local client=$! tries=0
  until [[ -s "${work}/sleeper" ]] || ((++tries > 100)); do sleep 0.1; done
  local sleeper
  sleeper="$(cat "${work}/sleeper")"

  kill "${server}"
  wait "${server}" || true
  wait "${client}" || true

  run ! kill -0 "${sleeper}"
}
