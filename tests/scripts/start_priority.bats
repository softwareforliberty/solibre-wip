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
  # Where the bodies of the front's tests say their pids and folder.
  export PIDS="${work}"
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

# The front as a script of its own, since it owns the traps of its shell.
front='source scripts/start-priority.sh; start_priority::launch "$@"'

# A body that reports where it runs, and what a served command's niceness is.
# shellcheck disable=SC2016 # The body's own shell expands it.
body_report='
source scripts/start-priority.sh
echo "inherited=${START_PRIORITY_DIR-unset}"
export START_PRIORITY_DIR="${!#}"
[[ -p "${START_PRIORITY_DIR}/requests" ]] && echo "fifo=yes"
[[ -s "${START_PRIORITY_DIR}/server.pid" ]] && echo "pid=yes"
echo "body-nice=$(ps -o nice= -p $$ | tr -d " ")"
start_priority::run sh -c "echo served-nice=\$(ps -o nice= -p \$\$ | tr -d \" \")"
exit 5
'

# Covers: gate-speed-3 R21, R32
@test "the body runs 10 above the front, a served command at the front's niceness" {
  run -5 nice -n 2 bash -c "${front}" front 10 -- bash -c "${body_report}" body

  [[ "${output}" == *"inherited=unset"* ]]
  [[ "${output}" == *"fifo=yes"* ]]
  [[ "${output}" == *"pid=yes"* ]]
  [[ "${output}" == *"body-nice=12"* ]]
  [[ "${output}" == *"served-nice=2"* ]]
}

# Covers: gate-speed-3 R21
@test "the body's niceness stops at 19" {
  run -5 nice -n 15 bash -c "${front}" front 10 -- bash -c "${body_report}" body

  [[ "${output}" == *"body-nice=19"* ]]
  [[ "${output}" == *"served-nice=15"* ]]
}

# Covers: gate-speed-3 R21
@test "an inherited START_PRIORITY_DIR is ignored" {
  START_PRIORITY_DIR=/nonexistent run -5 bash -c "${front}" front 0 -- \
    bash -c "${body_report}" body

  [[ "${output}" == *"inherited=unset"* ]]
  [[ "${output}" == *"served-nice="* ]]
}

# Covers: gate-speed-3 R21
@test "the front's status is the body's" {
  run -5 bash -c "${front}" front 0 -- bash -c "${body_report}" body

  [[ "${status}" -eq 5 ]]
}

# A body that starts a served command, which sleeps, and says where its
# processes and folder are.
# shellcheck disable=SC2016 # The body's own shell expands it.
body_sleep='
source scripts/start-priority.sh
export START_PRIORITY_DIR="${!#}"
echo "$$" >"${PIDS}/body"
echo "${START_PRIORITY_DIR}" >"${PIDS}/folder"
start_priority::run sh -c "echo \$\$ >\"\${PIDS}/served\"; sleep 60"
'

# Covers: gate-speed-3 R21
@test "a normal end leaves no server and no folder" {
  # shellcheck disable=SC2016 # The body's own shell expands it.
  run -0 bash -c "${front}" front 0 -- \
    bash -c 'echo "${!#}" >"${PIDS}/folder"; cp "${!#}/server.pid" "${PIDS}/server"' body
  local folder server_pid
  folder="$(cat "${work}/folder")"
  server_pid="$(cat "${work}/server")"

  [[ ! -e "${folder}" ]]
  run ! kill -0 "${server_pid}"
}

# Covers: gate-speed-3 R21
@test "a TERM to the front ends the body, the server and the served command" {
  bash -c "${front}" front 0 -- bash -c "${body_sleep}" body 3>&- &
  local front_pid=$! tries=0
  until [[ -s "${work}/served" ]] || ((++tries > 100)); do sleep 0.1; done
  local folder served body_pid server_pid
  folder="$(cat "${work}/folder")"
  served="$(cat "${work}/served")"
  body_pid="$(cat "${work}/body")"
  server_pid="$(cat "${folder}/server.pid")"

  kill -TERM "${front_pid}"
  local status=0
  wait "${front_pid}" || status=$?

  [[ "${status}" -eq 143 ]]
  run ! kill -0 "${served}"
  run ! kill -0 "${body_pid}"
  run ! kill -0 "${server_pid}"
  [[ ! -e "${folder}" ]]
}

# A body whose TERM trap waits for its foreground command, as the audit's does.
# shellcheck disable=SC2016 # The body's own shell expands it.
body_trap='
trap "exit 143" TERM
echo "$$" >"${PIDS}/body"
sleep 60
'

# Covers: gate-speed-3 R21
@test "a TERM to the front ends what a trapping body waits on" {
  bash -c "${front}" front 0 -- bash -c "${body_trap}" body 3>&- &
  local front_pid=$! tries=0
  until [[ -s "${work}/body" ]] || ((++tries > 100)); do sleep 0.1; done
  local body_pid sleeper
  body_pid="$(cat "${work}/body")"
  # The body has written its pid before it starts sleeping: wait for the sleep.
  tries=0
  until sleeper="$(pgrep -P "${body_pid}" sleep)" || ((++tries > 100)); do
    sleep 0.1
  done
  [[ -n "${sleeper}" ]]

  kill -TERM "${front_pid}"
  wait "${front_pid}" || true

  tries=0
  while kill -0 "${sleeper}" 2>/dev/null && ((++tries <= 20)); do sleep 0.1; done
  run ! kill -0 "${sleeper}"
  run ! kill -0 "${body_pid}"
}
