# Covers: gate-speed R8

# The gate container: the quick checks run in one container per checkout,
# kept running, replaced when its image or folder isn't the checkout's, with a
# scratch TMPDIR for each command. A fake docker records its calls and answers
# from files the tests write.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  fake="${BATS_TEST_TMPDIR}"
  # shellcheck disable=SC2034 # The gate's functions read them.
  IMAGE=image GATE_CONTAINER=gate
  echo 'sha256:new' >"${fake}/image"
  # shellcheck disable=SC2329 # The gate's functions call this.
  docker() {
    printf '%s\n' "$*" >>"${fake}/calls"
    case "$1 $2" in
      'image inspect') cat "${fake}/image" ;;
      'container inspect') [[ ! -f "${fake}/state" ]] || cat "${fake}/state" ;;
      'run -d') printf 'true %s %s\n' "$(cat "${fake}/image")" "${PWD}" >"${fake}/state" ;;
      'container rm') rm -f "${fake}/state" ;;
      *) ;;
    esac
  }
}

started() {
  grep -c '^run -d' "${fake}/calls" || true
}

@test "a missing container is started, offline, with the checkout at /os" {
  gate_container
  [[ "$(started)" -eq 1 ]]
  grep -q -- "--name gate .*--network none .*-v ${PWD}:/os .*image sleep infinity" \
    "${fake}/calls"
}

@test "with --only, the image is built before the container starts" {
  read_mode --only wanted
  # shellcheck disable=SC2329 # The gate's functions call this.
  build_image() {
    echo build >>"${fake}/calls"
  }
  gate_container
  [[ "$(head -1 "${fake}/calls")" == build ]]
  [[ "$(started)" -eq 1 ]]
}

@test "a running container on the image and folder is kept" {
  printf 'true sha256:new %s\n' "${PWD}" >"${fake}/state"
  gate_container
  [[ "$(started)" -eq 0 ]]
}

@test "a container on an old image is replaced" {
  printf 'true sha256:old %s\n' "${PWD}" >"${fake}/state"
  gate_container
  grep -q '^container rm -f gate' "${fake}/calls"
  [[ "$(started)" -eq 1 ]]
}

@test "a stopped container is replaced" {
  printf 'false sha256:new %s\n' "${PWD}" >"${fake}/state"
  gate_container
  [[ "$(started)" -eq 1 ]]
}

@test "a container on another folder is replaced" {
  printf 'true sha256:new /elsewhere\n' >"${fake}/state"
  gate_container
  [[ "$(started)" -eq 1 ]]
}

@test "once ready it isn't asked again, until the flag is emptied" {
  gate_container
  gate_container
  [[ "$(grep -c '^image inspect' "${fake}/calls")" -eq 1 ]]
  GATE_READY=''
  gate_container
  [[ "$(grep -c '^image inspect' "${fake}/calls")" -eq 2 ]]
}

@test "a start that loses a race to another run uses that run's container" {
  # shellcheck disable=SC2329 # The gate's functions call this.
  docker() {
    printf '%s\n' "$*" >>"${fake}/calls"
    case "$1 $2" in
      'image inspect') cat "${fake}/image" ;;
      'container inspect') [[ ! -f "${fake}/state" ]] || cat "${fake}/state" ;;
      'run -d')
        printf 'true sha256:new %s\n' "${PWD}" >"${fake}/state"
        return 125
        ;;
      *) ;;
    esac
  }
  run gate_container
  [[ "${status}" -eq 0 ]]
}

@test "a start that fails with no container fails" {
  # shellcheck disable=SC2329 # The gate's functions call this.
  docker() {
    case "$1 $2" in
      'image inspect') echo sha256:new ;;
      'run -d') return 125 ;;
      *) ;;
    esac
  }
  run gate_container
  [[ "${status}" -ne 0 ]]
}

@test "dev runs its command by exec in the gate container, with its own TMPDIR" {
  GATE_READY=1
  run dev shellcheck a.sh
  grep -q '^exec -w /os gate sh -c .*cleanup.sh.*cleanup_init.* sh shellcheck a.sh *$' \
    <<<"$(tr '\n' ' ' <"${fake}/calls" | sed 's/  */ /g')"
}

@test "the command's scratch TMPDIR is set, and removed after, and its status kept" {
  # Runs the exec's shell here, as the container would.
  # shellcheck disable=SC2329 # The gate's functions call this.
  docker() {
    case "$1" in
      exec)
        shift 4
        TMPDIR="${fake}" "$@"
        ;;
      *) echo "true sha256:new ${PWD}" ;;
    esac
  }
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_READY=1
  # shellcheck disable=SC2016 # The command's own shell expands these.
  run dev sh -c 'echo "${TMPDIR}" >"$1/seen"; touch "${TMPDIR}/left"; exit 3' sh \
    "${fake}"
  [[ "${status}" -eq 3 ]]
  scratch="$(cat "${fake}/seen")"
  [[ "${scratch}" == "${fake}"/* ]]
  [[ ! -e "${scratch}" ]]
}

# The shell file list comes from shfmt in the gate container, which needs the
# checkout's image: it is taken after the image is built, and a failure to
# take it is reported, never read as an empty list.

@test "a failing shfmt -f stops the shell file list with its message" {
  # shellcheck disable=SC2329 # The function under test calls this.
  dev() {
    echo 'no such image' >&2
    return 1
  }
  local shell_files=()
  run shell_files_listed a.sh
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *'no such image'* ]]
  [[ "${output}" == *'could not list the shell files'* ]]
}

@test "a good shfmt -f fills the shell file list, with the Bash profile" {
  # shellcheck disable=SC2329 # The function under test calls this.
  dev() { printf '%s\n' a.sh b.bats; }
  local shell_files=()
  shell_files_listed a.sh
  [[ "${shell_files[*]}" == 'a.sh b.bats src/org.gnu.bash/profile' ]]
}

@test "the shell files are listed after the image is built" {
  local build listed
  build="$(grep -n "check 'build image'" scripts/check | cut -d: -f1)"
  listed="$(grep -n '  if shell_files_listed ' scripts/check | cut -d: -f1)"
  [[ -n "${build}" && -n "${listed}" ]]
  ((listed > build))
}
