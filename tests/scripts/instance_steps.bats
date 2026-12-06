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

# Covers: step-log R1
@test "steps get different item ids, in a shell and in subshells that run at once" {
  local line ids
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
