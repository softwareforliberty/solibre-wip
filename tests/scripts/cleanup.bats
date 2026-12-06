# Covers: shared-store R4, R6; two-instances R5, R35
#
# scripts/cleanup.sh, the library every script that starts a process sources:
# the status each way a script can end, and what it removes, in what order.
# Each case writes a small script that sources the library and runs it with
# sh. A stand-in `docker` logs every call, which there must be none of; the
# scripts log their calls in the same file, with whether CLEANUP_DIR still
# existed.

# Each case exports its variables for the scripts and the stand-in.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="$(mktemp -d)"
  lib="${BATS_TEST_DIRNAME}/../../scripts/cleanup.sh"
  mkdir -p "${work}/bin"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/bin/sh
if [ -d "${CLEANUP_DIR:-/nonexistent}" ]; then dir=yes; else dir=no; fi
printf '%s dir=%s\n' "$*" "${dir}" >>"${DOCKER_LOG}"
DOCKER
  cat >"${work}/bin/rm" <<'RM'
#!/bin/sh
for arg; do
  case "${arg}" in *undeletable*) exit 1 ;; esac
done
exec /bin/rm "$@"
RM
  chmod +x "${work}/bin/docker" "${work}/bin/rm"
  PATH="${work}/bin:${PATH}"
  export DOCKER_LOG="${work}/docker.log"
  export PID_FILE="${work}/pid"
  export WORK="${work}"
  : >"${DOCKER_LOG}"
}

teardown() {
  /bin/rm -rf "${work}"
}

# Runs the script given on stdin, which sources the library first, with the
# shell the project's scripts use.
run_script() {
  {
    printf '. "%s"\n' "${lib}"
    cat
  } >"${work}/script.sh"
  run --separate-stderr "${TEST_SHELL:-sh}" "${work}/script.sh"
}

# Prints the lines of docker's log that removed something, and the calls.
removals() {
  grep -E ' rm |^call ' "${DOCKER_LOG}" || true
}

@test "a script that succeeds ends with status 0" {
  run_script <<'SCRIPT'
cleanup_init
SCRIPT
  [[ "${status}" -eq 0 ]]
}

@test "the status of a script that fails is kept" {
  run_script <<'SCRIPT'
cleanup_init
exit 7
SCRIPT
  [[ "${status}" -eq 7 ]]
}

@test "INT ends a script with 130, TERM with 143 and HUP with 129" {
  local signal expected
  for signal in INT:130 TERM:143 HUP:129; do
    expected="${signal#*:}"
    run_script <<SCRIPT
cleanup_init
kill -${signal%:*} \$\$
sleep 5
SCRIPT
    [[ "${status}" -eq "${expected}" ]]
  done
}

@test "CLEANUP_DIR exists while the script runs and is gone after, whatever the end" {
  local ending
  for ending in 'exit 0' 'exit 3' 'kill -TERM $$; sleep 5'; do
    run_script <<SCRIPT
cleanup_init
printf '%s' "\${CLEANUP_DIR}" >"\${WORK}/dir"
: >"\${CLEANUP_DIR}/temporary"
${ending}
SCRIPT
    [[ -n "$(cat "${work}/dir")" ]]
    [[ ! -e "$(cat "${work}/dir")" ]]
  done
}

@test "sourcing the library twice and initialising twice keeps one trap, so each removal runs once" {
  run_script <<SCRIPT
. "${lib}"
cleanup_init
cleanup_init
note() { printf 'call once dir=yes\n' >>"\${DOCKER_LOG}"; }
cleanup_call note
. "${lib}"
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c '^call once' "${DOCKER_LOG}")" -eq 1 ]]
}

# Covers: two-instances R5, R35
@test "docker is never called, whatever containers and volumes exist and however the script ends" {
  local ending
  export CONTAINERS='softwareforliberty-a-p@PID@'
  for ending in 'exit 0' 'exit 3' 'kill -TERM $$; sleep 5'; do
    run_script <<SCRIPT
cleanup_init
printf '%s' "\$\$" >"\${PID_FILE}"
${ending}
SCRIPT
  done
  [[ ! -s "${DOCKER_LOG}" ]]
}

# Covers: two-instances R35
@test "a container sweep and a volume list are gone: their functions are not defined" {
  run_script <<'SCRIPT'
cleanup_init
for name in cleanup_volume cleanup_containers; do
  ! command -v "${name}" >/dev/null 2>&1 || echo "${name} is defined"
done
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "calls come first, last registered first, then the folder, then the paths" {
  mkdir "${work}/extra"
  run_script <<'SCRIPT'
cleanup_init
note() {
  printf 'call %s dir=%s\n' "$1" \
    "$([ -d "${CLEANUP_DIR}" ] && echo yes || echo no)" >>"${DOCKER_LOG}"
}
first() { note first; }
second() { note second; }
cleanup_call first
cleanup_call second
cleanup_path "${WORK}/extra"
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/extra" ]]
  [[ "$(removals)" == "call second dir=yes
call first dir=yes" ]]
}

# Covers: shared-store R6
@test "a removal that fails says so on stderr, changes no status and stops no other removal" {
  mkdir "${work}/undeletable" "${work}/other"
  run_script <<'SCRIPT'
cleanup_init
cleanup_path "${WORK}/undeletable"
cleanup_path "${WORK}/other"
exit 5
SCRIPT
  [[ "${status}" -eq 5 ]]
  [[ "${stderr}" == "cleanup: could not remove ${work}/undeletable" ]]
  [[ ! -e "${work}/other" ]]
}

@test "a path that was never made is no failure" {
  run_script <<'SCRIPT'
cleanup_init
cleanup_path "${WORK}/ghost"
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ -z "${stderr}" ]]
}

# Covers: step-log R6, R10
@test "cleanup_on_signal calls a function with the signal's status" {
  local signal
  cat >"${work}/ends.sh" <<SCRIPT
. "${lib}"
ended() {
  printf 'ended %s\n' "\$1"
  exit "\$1"
}
cleanup_on_signal ended
kill -"\$1" \$\$
sleep 3
SCRIPT
  for signal in INT:130 TERM:143 HUP:129; do
    run sh "${work}/ends.sh" "${signal%:*}"
    [[ "${status}" -eq "${signal#*:}" ]]
    [[ "${output}" == "ended ${signal#*:}" ]]
  done
}

# Covers: step-log R6, R10
@test "cleanup_ignore_signals outlasts the signals that end a shell" {
  local signal
  cat >"${work}/outlasts.sh" <<SCRIPT
. "${lib}"
cleanup_ignore_signals
kill -"\$1" \$\$
printf 'still here\n'
SCRIPT
  for signal in INT TERM HUP; do
    run sh "${work}/outlasts.sh" "${signal}"
    [[ "${output}" == 'still here' ]]
  done
}

# Covers: step-log R6
@test "cleanup_ignore_pipe makes a write to a closed pipe a failed command, not the end of the shell" {
  # It writes until the reader, which ends at once, is gone: without the
  # trap, the write that finds it gone ends the shell before the last line.
  run_script <<'SCRIPT'
{
  cleanup_ignore_pipe
  count=0
  while [ "${count}" -lt 100 ] && printf 'x\n'; do
    count=$((count + 1))
    sleep 0.05
  done
  printf 'write failed\n' >&2
} | true
SCRIPT
  [[ "${stderr}" == *'write failed' ]]
}

@test "Bash, which the gate and the audit source it into, ends with the same statuses" {
  local signal expected
  for signal in INT:130 TERM:143 HUP:129 EXIT:9; do
    expected="${signal#*:}"
    {
      printf '. "%s"\ncleanup_init\n' "${lib}"
      case "${signal%:*}" in
        EXIT) printf 'exit 9\n' ;;
        *) printf 'kill -%s $$\nsleep 5\n' "${signal%:*}" ;;
      esac
    } >"${work}/bash-script.sh"
    run bash "${work}/bash-script.sh"
    [[ "${status}" -eq "${expected}" ]]
  done
}
