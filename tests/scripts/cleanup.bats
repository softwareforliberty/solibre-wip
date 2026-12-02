# Covers: shared-store R4, R6
#
# scripts/cleanup.sh, the library every script that starts a process sources:
# the status each way a script can end, and what it removes, in what order.
# Each case writes a small script that sources the library, runs it with sh,
# and reads the log of a stand-in `docker`, which also notes whether
# CLEANUP_DIR still existed at each call, and which lists the containers in
# CONTAINERS, with @PID@ standing for the script's own pid (PID_FILE).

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
case "$1 $2" in
  "container ls")
    pid=$(cat "${PID_FILE}" 2>/dev/null || true)
    printf '%s\n' "${CONTAINERS:-}" | sed "s/@PID@/${pid}/g" ;;
  "volume inspect")
    case " ${VOLUMES_MISSING:-} " in *" $3 "*) exit 1 ;; esac ;;
  "volume rm")
    case " ${VOLUME_RM_FAILS:-} " in *" $3 "*) exit 1 ;; esac ;;
  *) ;;
esac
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
cleanup_init -sfx
SCRIPT
  [[ "${status}" -eq 0 ]]
}

@test "the status of a script that fails is kept" {
  run_script <<'SCRIPT'
cleanup_init -sfx
exit 7
SCRIPT
  [[ "${status}" -eq 7 ]]
}

@test "INT ends a script with 130, TERM with 143 and HUP with 129" {
  local signal expected
  for signal in INT:130 TERM:143 HUP:129; do
    expected="${signal#*:}"
    run_script <<SCRIPT
cleanup_init -sfx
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

@test "calls come first, last registered first, then containers, volumes last first, then the folder" {
  mkdir "${work}/extra"
  run_script <<'SCRIPT'
cleanup_init -sfx
printf '%s' "$$" >"${PID_FILE}"
note() {
  printf 'call %s dir=%s\n' "$1" \
    "$([ -d "${CLEANUP_DIR}" ] && echo yes || echo no)" >>"${DOCKER_LOG}"
}
first() { note first; }
second() { note second; }
cleanup_call first
cleanup_call second
cleanup_volume vol1
cleanup_volume vol2
cleanup_path "${WORK}/extra"
export CONTAINERS='myfoss-os-a-p@PID@-sfx'
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/extra" ]]
  [[ "$(removals)" == "call second dir=yes
call first dir=yes
container rm -f myfoss-os-a-p$(cat "${work}/pid")-sfx dir=yes
volume rm vol2 dir=yes
volume rm vol1 dir=yes" ]]
}

@test "only the containers of this pid and this suffix are removed, exactly" {
  run_script <<'SCRIPT'
cleanup_init -sfx
printf '%s' "$$" >"${PID_FILE}"
export CONTAINERS='myfoss-os-a-b-p@PID@-sfx
myfoss-os-a-p@PID@3-sfx
myfoss-os-a-p9@PID@-sfx
myfoss-os-a-p@PID@-other
myfoss-os-a-p@PID@
other-a-p@PID@-sfx'
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ "$(removals)" == "container rm -f myfoss-os-a-b-p$(cat "${work}/pid")-sfx dir=yes" ]]
}

@test "with an empty suffix, only the main checkout's names of this pid go" {
  run_script <<'SCRIPT'
cleanup_init ''
printf '%s' "$$" >"${PID_FILE}"
export CONTAINERS='myfoss-os-a-p@PID@
myfoss-os-a-p@PID@-wt-abc123
myfoss-os-a-p@PID@7'
SCRIPT
  [[ "$(removals)" == "container rm -f myfoss-os-a-p$(cat "${work}/pid") dir=yes" ]]
}

@test "with no suffix at all, Docker is never called" {
  run_script <<'SCRIPT'
cleanup_init
printf '%s' "$$" >"${PID_FILE}"
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ ! -s "${DOCKER_LOG}" ]]
}

@test "a removal that fails says so on stderr, changes no status and stops no other removal" {
  mkdir "${work}/undeletable" "${work}/other"
  export VOLUME_RM_FAILS=stuck
  run_script <<'SCRIPT'
cleanup_init -sfx
cleanup_volume good
cleanup_volume stuck
cleanup_path "${WORK}/undeletable"
cleanup_path "${WORK}/other"
exit 5
SCRIPT
  [[ "${status}" -eq 5 ]]
  [[ "${stderr}" == "cleanup: could not remove stuck
cleanup: could not remove ${work}/undeletable" ]]
  [[ "$(removals)" == *"volume rm good"* ]]
  [[ ! -e "${work}/other" ]]
}

@test "a volume that was never made is no failure" {
  export VOLUME_RM_FAILS=ghost VOLUMES_MISSING=ghost
  run_script <<'SCRIPT'
cleanup_init -sfx
cleanup_volume ghost
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ -z "${stderr}" ]]
}

@test "sourcing the library twice and initialising twice keeps one trap, so each removal runs once" {
  run_script <<SCRIPT
. "${lib}"
cleanup_init -sfx
cleanup_init -sfx
note() { printf 'call once dir=yes\n' >>"\${DOCKER_LOG}"; }
cleanup_call note
. "${lib}"
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c '^call once' "${DOCKER_LOG}")" -eq 1 ]]
}

@test "a later call with a suffix, as a script learns it after it starts, turns on the removal of containers" {
  run_script <<'SCRIPT'
cleanup_init
printf '%s' "$$" >"${PID_FILE}"
export CONTAINERS='myfoss-os-a-p@PID@-sfx'
cleanup_init -sfx
SCRIPT
  [[ "${status}" -eq 0 ]]
  [[ "$(removals)" == "container rm -f myfoss-os-a-p$(cat "${work}/pid")-sfx dir=yes" ]]
}

@test "Bash, which the gate and the audit source it into, ends with the same statuses" {
  local signal expected
  for signal in INT:130 TERM:143 HUP:129 EXIT:9; do
    expected="${signal#*:}"
    {
      printf '. "%s"\ncleanup_init -sfx\n' "${lib}"
      case "${signal%:*}" in
        EXIT) printf 'exit 9\n' ;;
        *) printf 'kill -%s $$\nsleep 5\n' "${signal%:*}" ;;
      esac
    } >"${work}/bash-script.sh"
    run bash "${work}/bash-script.sh"
    [[ "${status}" -eq "${expected}" ]]
  done
}
