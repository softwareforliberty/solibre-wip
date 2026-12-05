# Covers: two-instances R16, R34
#
# Acceptances of the switched gate, with the fake docker and real processes: a
# script that sources scripts/check and opens its run ends the run's steps on
# an INT or a TERM (R34), and a run started after another's holder was killed
# with kill -9 goes on without waiting (R16). The variables the support file's
# setup makes are read here, and the scripts given to bash are single-quoted,
# to be expanded by its shell.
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
}

# Runs a script in the checkout that has sourced the gate, with its own pid
# and run id written down, as a bats run, stdout and stderr apart.
gate_script() {
  run --separate-stderr bash "$(script_file "set -uo pipefail
cd '${checkout}'
source '${scripts}/check'
$1")"
}

# Starts a gate script in the background that opens its run, writes its pid and
# run id, and waits for the file go. Waits for it to be up.
# Arguments:
#   A name for its files.
gate_holder() {
  local file
  file="$(script_file "set -uo pipefail
source '${scripts}/check'
instance::open run || exit 1
echo \"\$\$\" >'${work}/$1.pid'
echo \"\${INSTANCE_RUN}\" >'${work}/$1.run'
touch '${work}/$1.up'
for _ in {1..600}; do [[ -e '${work}/go' ]] && break; sleep 0.05; done")"
  (cd "${checkout}" && bash "${file}") \
    >"${work}/$1.out" 2>"${work}/$1.err" &
  for _ in {1..600}; do
    [[ -e "${work}/$1.up" ]] && break
    sleep 0.05
  done
}

# Covers: two-instances R34
@test "an INT or a TERM to the gate mid-run ends its steps and leaves nothing of its run, with the status the signal gives" {
  local signal expected
  for signal in INT:130 TERM:143; do
    expected="${signal#*:}"
    : >"${fake}/log"
    rm -f "${work}/run.id" "${work}/up"
    # A background job ignores INT, which a script can't then trap, so the
    # launcher restores it before it starts the script.
    python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.chdir(sys.argv[1])
os.execvp("bash", ["bash", sys.argv[2]])' "${checkout}" "$(script_file "set -uo pipefail
source '${scripts}/check'
instance::open run || exit 1
echo \"\${INSTANCE_RUN}\" >'${work}/run.id'
touch '${work}/up'
sleep 30")" &
    pid=$!
    for _ in {1..600}; do
      [[ -e "${work}/up" ]] && break
      sleep 0.05
    done
    kill -"${signal%:*}" "${pid}"
    status=0
    wait "${pid}" || status=$?
    [[ "${status}" -eq "${expected}" ]]
    [[ -n "$(logged "exec ${container} .*step-sandbox end-run $(cat "${work}/run.id")$")" ]]
  done
}

# Covers: two-instances R16
@test "a gate run started after another's holder was killed with kill -9 goes on without waiting" {
  gate_holder one
  kill -9 "$(cat "${work}/one.pid")"
  wait || true

  gate_script 'instance::open run && echo ran'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == ran ]]
  [[ "${stderr}" != *waiting* ]]
  [[ -n "$(logged "exec ${container} .*end-run $(cat "${work}/one.run")$")" ]]
}
