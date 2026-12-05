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
  instance_setup
  name="$(instance_context "${checkout}" | sed -n 2p)"
  container="$(instance_container "${name}")"
  have_shared
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  sandbox=/usr/local/libexec/solibre/step-sandbox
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
  printf '%s\n' "${line% -- true}"
}

# Covers: two-instances R5, R20, R21, R22, R23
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
    "amd64|--os rw --obj rw --root amd64:${FAKE_TAG##*:}"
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
  [[ "$(logged "exec ${container} ${sandbox} run --run [0-9.]+ --kind plain --tree checkout --os rw -- sh -c echo hi there$")" != '' ]]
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
