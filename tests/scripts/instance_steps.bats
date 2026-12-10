# Covers: two-instances R5, R11, R19, R20, R21, R22, R23
#
# Steps: each is one `docker exec` of the step sandbox, whose options are those
# of its kind in the Kinds table, with the fake docker, which logs every call.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_with_container
  kept='chown,setuid,setgid,dac_override,fowner,net_admin,mknod,setpcap,kill'
  mkdir -p "${checkout}/config"
  printf 'identity "display" uid=100 gid=100\nidentity "app" uid=102 gid=102\n' \
    >"${checkout}/config/identities.kdl"
}

# Runs a step of the kind given in an opened command, and prints the options
# between the tree and the command of the one docker exec it logged.
# Arguments:
#   The kind, then the step's own options.
options_of() {
  local kind="$1"
  shift
  : >"${fake}/log"
  run_inst "instance::open command && instance::step ${kind} $* -- true"
  [[ "${status}" -eq 0 ]]
  exec_line="$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind ${kind} ")"
  [[ "$(wc -l <<<"${exec_line}")" -eq 1 ]]
  line="${exec_line#*--tree checkout }"
  line="${line% -- true}"
  printf '%s\n' "${line%% --log-name *}"
}

# Runs a script and prints the logged exec of the sandbox's run, the first
# line of it: a command with a newline in it logs more.
# Arguments:
#   The script.
run_logged() {
  : >"${fake}/log"
  run_inst "$1"
  [[ "${status}" -eq 0 ]]
  logged "exec ${container} ${sandbox} run " | head -n 1
}

# Covers: two-instances R5, R20, R21, R22, R23, R28
# Covers: audit-fixes R3
@test "each kind is one exec of the sandbox with the kind's mounts, capabilities, user and limits" {
  local -a want=(
    "plain|--os rw"
    "obj|--os rw --obj rw --store rw --tidy --caps default+net_admin"
    "make|--os rw --obj rw --store rw"
    "vendor|--os rw"
    "tree|--os ro --obj rw"
    "store|--os ro --store rw"
    "read-only|--os ro --caps ${kept} --no-new-privs"
    "scorer|--os ro --obj rw --store rw --work-bind reports=/report --caps ${kept} --no-new-privs"
    "mutation|--os ro --obj rw --store rw --work-bind reports=/report --work-bind mutants=/os/build/obj/tests/mull --caps ${kept} --no-new-privs --pids 4096 --cpus 4"
    "mutmut|--os ro --work-bind mutants=/os/mutants"
    "coverage|--os rw --root memory --work-bind coverage=/os/build/coverage/shell-parts"
    "helper|--os ro --obj ro --store ro --caps setuid,setgid,setpcap"
    "device|--os ro --obj ro --store ro --caps chown"
    "display|--os ro --obj ro --store ro --caps none --no-new-privs --user 100:100"
    "amd64|--os rw --obj rw --store ro --root amd64:${FAKE_TAG##*:}"
    "compare|--os ro --tree-bind build/smoke/scratch=/scratch"
    "receive|--os rw"
  )
  for entry in "${want[@]}"; do
    kind="${entry%%|*}"
    options="$(options_of "${kind}")"
    [[ "${options}" == "${entry#*|}" ]] || {
      echo "kind ${kind}: ${options}" >&2
      false
    }
  done
}

# Covers: two-instances R5
@test "the step is the run's: its id, its tree, and the command after --" {
  run_inst 'instance::open command && instance::step plain -- sh -c "echo hi there"'

  [[ "${status}" -eq 0 ]]
  [[ "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw --log-name .* --log-at [0-9]+ --log-zone -?[0-9]+ -- sh -c echo hi there$")" != '' ]]
}

# Covers: step-log R1
@test "a step carries its name, and the host's clock, for the sandbox to log" {
  local line at zone re
  line="$(run_logged 'instance::open command && instance::step make -- make build')"
  re=' --run ([0-9.]+) .* --log-name step ([0-9.]+) ([0-9]+)-([0-9]{8,}) make make build --log-at ([0-9]+) --log-zone (-?[0-9]+) -- make build$'
  [[ "${line}" =~ ${re} ]]
  [[ "${BASH_REMATCH[1]}" == "${BASH_REMATCH[2]}" ]]
  at="${BASH_REMATCH[5]}"
  zone="${BASH_REMATCH[6]}"
  (($(date +%s) - at < 60))
  # The zone is the host's UTC offset in seconds.
  local sign=1 hhmm
  hhmm="$(date +%z)"
  [[ "${hhmm}" != -* ]] || sign=-1
  hhmm="${hhmm#[+-]}"
  [[ "${zone}" -eq $((sign * (10#${hhmm:0:2} * 3600 + 10#${hhmm:2:2} * 60))) ]]
}

# Covers: step-log R10
@test "a long step prints its start line when it passes the limit and its end line when it ends, on stderr only" {
  SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=2 run_inst 'instance::open command && instance::step make -- make build'

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" =~ \[[0-9]{4}-[0-9-]+\ [0-9:]+\]\ start:\ make\ build$'\n'\[[0-9-]+\ [0-9:]+\]\ ok:\ make\ build\ \([2-3]\ s\) ]]
}

# Covers: step-log R10
@test "a step that ends before the limit prints no time line" {
  SOLIBRE_LONG_STEP=3 FAKE_EXEC_SLEEP=0 run_inst 'instance::open command && instance::step make -- make build'
  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" != *'start: make build'* && "${stderr}" != *'ok: make build'* ]]
}

# Covers: step-log R10
@test "a step with --tty prints no time line, however long it takes" {
  SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=2 run_inst 'instance::open command && instance::step make --tty -- make build'
  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" != *'start: make build'* && "${stderr}" != *'ok: make build'* ]]
}

# Covers: step-log R10
@test "a long step's start line carries the time the step started, not the time of the limit" {
  local start end
  SOLIBRE_LONG_STEP=2 FAKE_EXEC_SLEEP=3 run_inst 'instance::open command && instance::step make -- make build'
  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" =~ \[[0-9-]+\ ([0-9:]+)\]\ start:\ make\ build$'\n'\[[0-9-]+\ ([0-9:]+)\]\ ok:\ make\ build\ \(([0-9]+)\ s\) ]]
  start="${BASH_REMATCH[1]}" end="${BASH_REMATCH[2]}"
  # The seconds of the day (a step does not run over midnight).
  start=$((10#${start:0:2} * 3600 + 10#${start:3:2} * 60 + 10#${start:6:2}))
  end=$((10#${end:0:2} * 3600 + 10#${end:3:2} * 60 + 10#${end:6:2}))
  # A start stamped at the limit (2 s) would be at most 2 s before the end line.
  [[ $((end - start)) -ge 3 ]]
}

# Covers: step-log R10
@test "a shell killed with SIGKILL during a long step has its failed line printed once the step's exec ends" {
  SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=3 inst_bg one 'instance::open command && instance::step make -- make build'
  wait_for_text one.err 'start: make build'

  # The shell alone: its step's docker exec runs on, holding the timer's pipe.
  kill -KILL "$(cat "${work}/one.pid")"

  wait_for_text one.err '==> make build failed ('
  [[ "$(cat "${work}/one.err")" == *'start: make build'*'==> make build failed ('*' s)'* ]]
}

# Covers: step-log R10
@test "a long step that fails ends with a failed line, and no process is left behind" {
  SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=2 FAKE_EXEC_STATUS=3 run_inst 'instance::open command
    instance::step make -- make build
    echo "status $?"
    pgrep -P $$ >'"${work}"'/left || true'

  [[ "${output}" == 'status 3' ]]
  [[ "${stderr}" =~ \]\ start:\ make\ build$'\n'\[[0-9-]+\ [0-9:]+\]\ ==\>\ make\ build\ failed\ \([2-3]\ s\) ]]
  [[ ! -s "${work}/left" ]]
}

# Covers: step-log R6, R10
@test "a run ended by a signal during a long step prints the step's failed line before it exits, and ends its run" {
  SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=5 inst_bg one 'instance::open command && instance::step make -- make build'
  wait_for_text one.err 'start: make build'

  interrupt one TERM
  wait_for_end one

  [[ "$(cat "${work}/one.status")" -eq 143 ]]
  [[ "$(cat "${work}/one.err")" == *'start: make build'*'==> make build failed ('*' s)'* ]]
  [[ -n "$(logged "exec ${container} ${sandbox} end-run [0-9.]+$")" ]]
}

# Covers: step-log R6, R10
@test "a shared call ended by a signal in a command substitution writes its failed end line once, from its own traps" {
  FAKE_EXEC_SLEEP=5 inst_bg one 'instance::open command
    # The pid of the substitution'"'"'s shell is its BASHPID, written for the test.
    out="$(echo "${BASHPID}" >'"'${work}/sub.pid'"'; instance::shared tools -- sleepy)"
    echo "returned $?"'
  for _ in {1..100}; do
    [[ -s "${work}/sub.pid" ]] && break
    sleep 0.1
  done
  for _ in {1..100}; do
    [[ -n "$(logged "exec ${container} ${sandbox} log .* start: step .* shared sleepy$")" ]] && break
    sleep 0.1
  done

  kill -TERM "$(cat "${work}/sub.pid")"
  pkill -TERM -P "$(cat "${work}/sub.pid")" || true
  wait_for_end one

  [[ "$(logged "exec ${container} ${sandbox} log .* ==> step .* shared sleepy failed \([0-9]+ s\)$" | wc -l)" -eq 1 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} end-run [0-9.]+$")" ]]
}

# Covers: step-log R6, R10
@test "a command that joined a run, ended by a signal, prints its long step's failed line and ends no run" {
  run_inst 'instance::open command
    SOLIBRE_LONG_STEP=1 FAKE_EXEC_SLEEP=5 bash -c "source \"'"${scripts}"'/lib/instance/instance.bash\"
      echo \$\$ >\"'"${work}"'/joined.pid\"
      instance::open command && instance::step make -- make build" 2>"'"${work}"'/joined.err" &
    for _ in {1..100}; do grep -q "start: make build" "'"${work}"'/joined.err" && break; sleep 0.1; done
    pid="$(cat "'"${work}"'/joined.pid")"
    kill -TERM "${pid}"
    pkill -TERM -P "${pid}" || true
    wait "${pid}"
    echo "joined $?"
    grep -c "end-run" "${FAKE_DOCKER}/log" || true'

  [[ "${output}" == $'joined 143\n0' ]]
  [[ "$(cat "${work}/joined.err")" == *'==> make build failed ('* ]]
}

# Covers: step-log R1
@test "steps get different item ids, in a shell and in subshells that run at once" {
  local ids
  : >"${fake}/log"
  run_inst 'instance::open command
    instance::step plain -- true
    instance::step plain -- true
    (instance::step plain -- true) &
    (instance::step plain -- true) &
    wait'
  [[ "${status}" -eq 0 ]]
  ids="$(logged "exec ${container} ${sandbox} run " | sed -E 's/.* --log-name step [0-9.]+ ([0-9]+-[0-9]+) .*/\1/')"
  [[ "$(wc -l <<<"${ids}")" -eq 4 ]]
  [[ "$(sort -u <<<"${ids}" | wc -l)" -eq 4 ]]
}

# Covers: step-log R1
@test "a command's tabs, newlines and carriage returns are spaces in its name, and one over 300 characters ends in ..." {
  local line long
  line="$(run_logged $'instance::open command && instance::step plain -- printf "a\tb\nc\rd"')"
  [[ "${line}" == *' --log-name step '*' plain printf a b c d --log-at '* ]]
  printf -v long '%*s' 400 ''
  long="${long// /x}"
  line="$(run_logged "instance::open command && instance::step plain -- printf ${long}")"
  line="${line#* --log-name step * plain }"
  line="${line%% --log-at *}"
  [[ "${#line}" -eq 300 ]]
  [[ "${line}" == "printf ${long:0:290}..." ]]
}

# Covers: two-instances R5
@test "an unknown kind fails and never runs as a default step" {
  run_inst 'instance::open command && instance::step bogus -- true'

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == *'no step kind bogus'* ]]
  [[ -z "$(logged "exec ${container} ${sandbox} run ")" ]]
}

# Covers: two-instances R5
@test "a step with no command fails, and so does an unknown option" {
  run_inst 'instance::open command && instance::step plain --'
  [[ "${status}" -eq 2 ]]
  run_inst 'instance::open command && instance::step plain --bogus -- true'
  [[ "${status}" -eq 2 ]]
  [[ -z "$(logged "exec ${container} ${sandbox} run ")" ]]
}

# Covers: two-instances R5
@test "the command's exit status is the step's, whatever it is" {
  for code in 0 1 7 125 137; do
    FAKE_EXEC_STATUS="${code}" run_inst 'instance::open command; instance::step plain -- true'
    [[ "${status}" -eq "${code}" ]]
  done
}

# Covers: two-instances R19
@test "a tmp size goes to the sandbox as given, with its ,exec when it has one, and a kind alone has none" {
  [[ "$(options_of plain)" == '--os rw' ]]
  [[ "$(options_of plain --tmp 2147483648,exec)" == '--os rw --tmp 2147483648,exec' ]]
  [[ "$(options_of plain --tmp 1048576)" == '--os rw --tmp 1048576' ]]
}

# Covers: two-instances R5
@test "--env goes to docker exec as -e, --tty as -i -t and --stdin as -i" {
  run_inst 'instance::open command && instance::step plain --env A=1 --env B=two -- true'
  [[ -n "$(logged "exec -e A=1 -e B=two ${container} ")" ]]
  : >"${fake}/log"
  run_inst 'instance::open command && instance::step plain --tty -- true'
  [[ -n "$(logged "exec -i -t ${container} ")" ]]
  : >"${fake}/log"
  run_inst 'instance::open command && instance::step plain --stdin -- true'
  [[ -n "$(logged "exec -i ${container} ")" ]]
}

# Covers: two-instances R11
@test "the kinds that see vendor folders get each package's, with an @ in a folder's name, and the others none" {
  mkdir -p "${checkout}/vendor/kernel/org.a" "${checkout}/vendor/libs/org.b"
  printf 'VERSION=1.2\n' | tee "${checkout}/vendor/kernel/org.a/get.sh" >"${checkout}/vendor/libs/org.b/get.sh"
  folders="$(cd "${checkout}" && sh "${scripts}/vendor-folders.sh" vendor/kernel/org.a vendor/libs/org.b)"
  [[ "${folders}" == *'org.a@1.2-'* ]]
  first="$(sed -n 1p <<<"${folders}")"
  second="$(sed -n 2p <<<"${folders}")"

  for kind in obj make vendor scorer mutation; do
    options="$(options_of "${kind}")"
    [[ "${options}" == *" --vendor ${first% *}=${first#* } --vendor ${second% *}=${second#* }" ]]
  done
  for kind in plain tree store read-only mutmut coverage helper device display compare; do
    [[ "$(options_of "${kind}")" != *--vendor* ]]
  done
}

# Covers: two-instances R22
@test "the display kind's user is the display identity's uid and gid from config/identities.kdl" {
  printf 'identity "display" uid=211 gid=212\n' >"${checkout}/config/identities.kdl"

  [[ "$(options_of display)" == *' --user 211:212' ]]
}

# Covers: two-instances R12
@test "in a gate copy every step but the one that receives its files also sees cppcheck/" {
  run_inst 'instance::open command'
  gate="${work}/gate-copy"
  git -C "${checkout}" worktree add -q --detach "${gate}"

  : >"${fake}/log"
  run bash -c "cd '${gate}' && VIBES_GATE_CHECKOUT='${checkout}' bash -c \"source '${scripts}/lib/instance/instance.bash'; instance::open command && instance::step plain -- true && instance::step receive -- true\""

  [[ "${status}" -eq 0 ]]
  [[ "$(logged "exec ${container} ${sandbox} run .* --kind plain " | grep -c -- '--work-bind cppcheck=/os/build/cppcheck')" -eq 1 ]]
  [[ "$(logged "exec ${container} ${sandbox} run .* --kind receive " | grep -c cppcheck)" -eq 0 ]]
}

# Covers: two-instances R5
@test "a command that joins a run steps in that run, in the same container, with no more ensuring" {
  run_inst 'instance::open run
    : >"${FAKE_DOCKER}/log"
    bash -c "source \"'"${scripts}"'/lib/instance/instance.bash\"; instance::open command; instance::step plain -- true; echo \"\${INSTANCE_RUN}\"" >"'"${work}"'/joined.run"
    echo "${INSTANCE_RUN}"'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${work}/joined.run")" == "${output}" ]]
  # The one step, and the end of the outer run: nothing was inspected,
  # created, started or set up again.
  [[ "$(logged '' | grep -vc "^exec ${container} ${sandbox} \(run --run ${output} \|end-run ${output}$\)")" -eq 0 ]]
}

# Covers: step-log R7
@test "a step under open --if-running in a container of an image from before the step log runs unlogged, with its own status" {
  have_old_image "${NAME_PREFIX}-dev:stale"
  have_container "${container}" true "${NAME_PREFIX}-dev:stale" "${checkout}"
  : >"${fake}/log"

  FAKE_EXEC_STATUS=3 run_inst 'instance::open command --if-running
    instance::step plain -- false'

  [[ "${status}" -eq 3 ]]
  [[ -z "${stderr}" ]]
  [[ -n "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw -- false$")" ]]
  [[ -z "$(logged 'exec .* (--log-name|log|log-read) ')" ]]
}

# Commits a script into the checkout, for a shared call to stream.
track_scripts() {
  mkdir -p "${checkout}/scripts"
  printf 'y\n' >"${checkout}/scripts/b.sh"
  git -C "${checkout}" add scripts
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    -m scripts
}

# Covers: gate-speed-3 R22, R23
@test "no setup call carries a weight unless SOLIBRE_RUN_WEIGHT is set" {
  track_scripts
  : >"${fake}/log"

  run_inst 'instance::open command && instance::step plain -- true
    instance::shared scripts -- ls'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} run ")" ]]
  [[ -n "$(logged "exec .*${SHARED_CONTAINER} ${sandbox} drop ")" ]]
  [[ -z "$(logged '.*--weight')" ]]
}

# Covers: gate-speed-3 R22
@test "with SOLIBRE_RUN_WEIGHT every step is called with its weight, and no shared call is" {
  track_scripts
  : >"${fake}/log"

  SOLIBRE_RUN_WEIGHT=10 run_inst 'instance::open command && instance::step plain -- true
    instance::shared scripts -- ls'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --weight 10 --kind plain ")" ]]
  # The shared instance runs master's image until this one is master's, which
  # would refuse the option (Unattended decision D15).
  [[ -n "$(logged "exec .*${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- ")" ]]
  [[ -z "$(logged "exec .*${SHARED_CONTAINER} ${sandbox} .*--weight")" ]]
}

# Covers: gate-speed-3 R22
@test "the disk floor's drop in the shared instance carries no weight" {
  # With no container of the checkout's, it runs in the shared instance's.
  rm -rf "${fake}/c/${container}"
  : >"${fake}/log"

  SOLIBRE_RUN_WEIGHT=10 run_inst 'instance::floor_df'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${SHARED_CONTAINER} ${sandbox} drop --run [0-9.]+ -- df -Pk /$")" ]]
}

# Covers: gate-speed-3 R22
@test "a weight that is not a whole number from 1 to 10000 fails the call before it runs" {
  local value
  for value in 0 10001 -3 1.5 ten ''; do
    : >"${fake}/log"

    SOLIBRE_RUN_WEIGHT="${value}" run_inst 'instance::open command && instance::step plain -- true'

    [[ "${status}" -ne 0 ]]
    [[ "${stderr}" == *"instance: SOLIBRE_RUN_WEIGHT must be a whole number from 1 to 10000"* ]]
    [[ -z "$(logged "exec ${container} ${sandbox} run ")" ]]
  done
}

# Covers: gate-speed-3 R22
@test "the limits of the weight, 1 and 10000, are accepted" {
  local value
  for value in 1 10000; do
    SOLIBRE_RUN_WEIGHT="${value}" run_inst 'instance::open command && instance::step plain -- true'

    [[ "${status}" -eq 0 ]]
  done
}

# Covers: gate-speed-3 R32
@test "run_weight sets the weight of this run's cgroup in the checkout's container" {
  : >"${fake}/log"

  run_inst 'instance::open command && instance::run_weight 100 && echo "${INSTANCE_RUN}"'

  [[ "${status}" -eq 0 ]]
  [[ -n "$(logged "exec ${container} ${sandbox} weight --run ${output} 100$")" ]]
}
