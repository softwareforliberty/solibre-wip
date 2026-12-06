# shellcheck shell=bash
#
# What the Instance tests share: a fake `docker` that keeps containers,
# volumes and images as folders and logs every call, an image builder that
# stands in for scripts/build-image.sh, a repository to be an instance's
# checkout, and a runner for scripts that source scripts/lib/instance.
#
# Guides: languages/BASH

# Makes the fakes and a checkout in the test's own folder, and the variables the
# runner passes on. Call it from setup.
instance_setup() {
  scripts="${BATS_TEST_DIRNAME}/../../scripts"
  INSTANCE_SCRIPTS="${scripts}"
  # shellcheck source=scripts/instance-name.sh
  source "${scripts}/instance-name.sh"
  work="$(cd "${BATS_TEST_TMPDIR}" && pwd -P)"
  fake="${work}/fake"
  mkdir -p "${fake}/c" "${fake}/v" "${fake}/i" "${fake}/bin" "${work}/home" \
    "${work}/state"
  printf '1\n' >"${fake}/next"
  : >"${fake}/log"
  write_fake_docker
  write_fake_builder
  checkout="${work}/checkout"
  git init -q -b main "${checkout}"
  git -C "${checkout}" -c user.name=t -c user.email=t@example.com commit -q \
    --allow-empty -m first
  # The tag the tree's image has, and master's.
  export FAKE_TAG="${NAME_PREFIX}-dev:aaaaaaaaaaaa"
  export FAKE_MASTER_TAG="${NAME_PREFIX}-dev:bbbbbbbbbbbb"
  export FAKE_DOCKER="${fake}" NAME_PREFIX
  export INSTANCE_BUILD_IMAGE="${fake}/build-image"
  export HOME="${work}/home" XDG_STATE_HOME="${work}/state"
  export SOLIBRE_HOLD_POLL=0.1
  export PATH="${fake}/bin:${PATH}"
  unset VIBES_GATE_CHECKOUT SOLIBRE_RUN
}

# Writes the fake docker. It keeps what exists under ${FAKE_DOCKER}: c/<name>/
# (run, image, id, label.<key>), v/<name>/ (label.<key>), i/<tag>/ (label.<key>).
# FAKE_CREATE_RACES makes a create find the container made by another creator;
# FAKE_EXEC_FAILS names a word that fails any exec holding it.
write_fake_docker() {
  cat >"${fake}/bin/docker" <<'DOCKER'
#!/bin/bash
state="${FAKE_DOCKER}"
printf '%s\n' "$*" >>"${state}/log"

# Prints the next id.
next_id() {
  local n
  n="$(cat "${state}/next")"
  printf '%s\n' "$((n + 1))" >"${state}/next"
  printf 'id-%s\n' "${n}"
}

# Prints what a --format asks of a folder of labels, or its other fields.
answer() {
  local folder="$1" format="$2" key image
  case "${format}" in
    '{{.State.Running}} {{.Config.Image}}')
      printf '%s %s\n' "$(cat "${folder}/run")" "$(cat "${folder}/image")"
      ;;
    '{{.Id}}') cat "${folder}/id" ;;
    *'.Labels "'*)
      key="${format#*\"}"
      key="${key%\"*}"
      # A container shows the labels of its image too, as Docker's does.
      image="${state}/i/$(cat "${folder}/image" 2>/dev/null)"
      if [[ -e "${folder}/label.${key}" ]]; then
        cat "${folder}/label.${key}"
      elif [[ "${folder}" == "${state}/c/"* && -e "${image}/label.${key}" ]]; then
        cat "${image}/label.${key}"
      else
        printf '\n'
      fi
      ;;
    *) ;;
  esac
}

# Reads --format and the name that follows an inspect's options.
inspect() {
  local kind="$1" format='' folder
  shift
  [[ "$1" != --format ]] || { format="$2"; shift 2; }
  folder="${state}/${kind}/$1"
  [[ -d "${folder}" ]] || exit 1
  answer "${folder}" "${format}"
}

# Records the labels an argument list gives, in a folder.
labels() {
  local folder="$1" arg
  shift
  while (($# > 0)); do
    if [[ "$1" == --label ]]; then
      printf '%s\n' "${2#*=}" >"${folder}/label.${2%%=*}"
      shift
    fi
    shift
  done
}

# Makes a container from the options of a create.
create() {
  local name='' arg image=''
  local -a all=("$@")
  while (($# > 0)); do
    [[ "$1" != --name ]] || name="$2"
    shift
  done
  if [[ -d "${state}/c/${name}" ]]; then
    echo "docker: Conflict. The container name ${name} is already in use" >&2
    exit 1
  fi
  mkdir -p "${state}/c/${name}"
  image="${all[$((${#all[@]} - 3))]}"
  printf '%s\n' "${image}" >"${state}/c/${name}/image"
  printf 'false\n' >"${state}/c/${name}/run"
  next_id >"${state}/c/${name}/id"
  labels "${state}/c/${name}" "${all[@]}"
  printf '%s\n' "${all[*]}" >"${state}/c/${name}/create"
  for arg in "${all[@]}"; do
    [[ "${arg}" != seccomp=* ]] || cp -- "${arg#seccomp=}" "${state}/c/${name}/seccomp"
  done
  if [[ -n "${FAKE_CREATE_RACES:-}" ]]; then
    rm -rf "${state}/c/${name}"
    mkdir -p "${state}/c/${name}"
    printf 'false\n' >"${state}/c/${name}/run"
    printf '%s\n' "${image}" >"${state}/c/${name}/image"
    next_id >"${state}/c/${name}/id"
    echo "docker: Conflict. The container name ${name} is already in use" >&2
    exit 1
  fi
  printf '%s\n' "${name}"
}

# Exits 125 as an older step sandbox does when a step log option or command
# is given to a container whose image has no step-sandbox label. Arguments:
# those of the exec.
refuse_old_sandbox() {
  local word container=''
  shift
  while (($# > 0)); do
    case "$1" in
      -e | -u | -w | --workdir | --user) shift 2 ;;
      -*) shift ;;
      *)
        container="$1"
        break
        ;;
    esac
  done
  [[ -d "${state}/c/${container}" ]] || return 0
  [[ ! -e "${state}/i/$(cat "${state}/c/${container}/image")/label.org.solibre.step-log" ]] || return 0
  for word in "$@"; do
    case "${word}" in
      --log-name | log | log-read)
        echo "step-sandbox: refused option: ${word}" >&2
        exit 125
        ;;
      *) ;;
    esac
  done
}

case "$1" in
  container)
    case "$2" in
      inspect) shift 2; inspect c "$@" ;;
      rm)
        shift 2
        [[ "$1" != -f ]] || shift
        [[ " ${FAKE_RM_FAILS:-} " != *" $1 "* ]] || exit 1
        [[ -d "${state}/c/$1" ]] || exit 1
        rm -rf "${state}/c/$1"
        ;;
      ls)
        for folder in "${state}"/c/*; do
          [[ -d "${folder}" ]] || continue
          if [[ "$*" == *"{{.Image}}"* ]]; then
            cat "${folder}/image"
          else
            printf 'container %s %s\n' "${folder##*/}" "$(cat "${folder}/label.org.solibre.root" 2>/dev/null)"
          fi
        done
        ;;
      *) exit 2 ;;
    esac
    ;;
  volume)
    case "$2" in
      inspect) shift 2; inspect v "$@" ;;
      create)
        shift 2
        args=("$@")
        name="${args[$((${#args[@]} - 1))]}"
        mkdir -p "${state}/v/${name}"
        labels "${state}/v/${name}" "$@"
        printf '%s\n' "${name}"
        ;;
      rm)
        [[ " ${FAKE_RM_FAILS:-} " != *" $3 "* ]] || exit 1
        rm -rf "${state}/v/$3"
        ;;
      ls)
        for folder in "${state}"/v/*; do
          [[ -d "${folder}" ]] || continue
          if [[ "$*" == *"org.solibre.seed"* ]]; then
            printf '%s %s\n' "${folder##*/}" "$(cat "${folder}/label.org.solibre.seed" 2>/dev/null)"
          else
            printf 'volume %s %s\n' "${folder##*/}" "$(cat "${folder}/label.org.solibre.root" 2>/dev/null)"
          fi
        done
        ;;
      *) exit 2 ;;
    esac
    ;;
  image)
    case "$2" in
      inspect) shift 2; inspect i "$@" ;;
      save) printf 'saved %s\n' "$3" ;;
      ls)
        # The tags that match the reference filter, one a line.
        all="$*"
        pattern="${all#*reference=}"
        for folder in "${state}"/i/*; do
          [[ -d "${folder}" ]] || continue
          # shellcheck disable=SC2053 # The filter is a glob.
          [[ "${folder##*/}" == ${pattern%% *} ]] && printf '%s\n' "${folder##*/}"
        done
        ;;
      rm)
        [[ -d "${state}/i/$3" ]] || exit 1
        [[ " ${FAKE_IMAGE_RM_FAILS:-} " != *" $3 "* ]] || exit 1
        rm -rf "${state}/i/$3"
        ;;
      *) exit 2 ;;
    esac
    ;;
  create) shift && create "$@" ;;
  start)
    [[ -d "${state}/c/$2" ]] || exit 1
    printf 'true\n' >"${state}/c/$2/run"
    printf '%s\n' "$2"
    ;;
  exec)
    # A sandbox of an image with no step-sandbox label, from before the step
    # log, refuses its options and commands as the real one does.
    refuse_old_sandbox "$@"
    case " $* " in *" ${FAKE_EXEC_FAILS:-no such words} "*) exit 1 ;; esac
    # FAKE_EXIT_ON="<word>=<status>..." ends any exec holding a word with it.
    for rule in ${FAKE_EXIT_ON:-}; do
      case " $* " in *" ${rule%%=*} "*) exit "${rule#*=}" ;; esac
    done
    # The Store's seed trees: the ones FAKE_SEEDS names and those published.
    # FAKE_ON_SEED_LIST is a command to run when they are listed.
    case " $* " in
      *" seed list "*)
        [[ -z "${FAKE_ON_SEED_LIST:-}" ]] || eval "${FAKE_ON_SEED_LIST}"
        { cat "${state}/seeds" 2>/dev/null; printf '%s\n' ${FAKE_SEEDS:-}; } | sort -u | grep -v '^$' || true
        ;;
      *" seed publish "*) printf '%s\n' "${*##* }" >>"${state}/seeds" ;;
      *" seed prune "*)
        # Prints the seeds no --keep names, as the Store does, and removes them.
        for commit in $(cat "${state}/seeds" 2>/dev/null) ${FAKE_SEEDS:-}; do
          [[ " $* " == *" --keep ${commit} "* ]] || printf 'seed %s\n' "${commit}"
        done
        ;;
      *) ;;
    esac
    # The hold on the dev images, as it is when a root file system is staged.
    if [[ " $* " == *" rootfs stage "* ]]; then
      ls "${XDG_STATE_HOME}/${NAME_PREFIX}/image" >"${state}/image-holds-at-stage" 2>&1 || true
    fi
    # What a step reads on its input is kept, as the stdin of the call.
    if [[ " $* " == *" -i "* ]]; then
      cat >"${state}/stdin.$(next_id)"
    fi
    [[ " $* " != *" vendor-in-use "* ]] || printf '%s' "${FAKE_VENDOR_IN_USE:-}"
    [[ " $* " != *" log-read "* ]] || printf '%s' "${FAKE_LOG_READ:-}"
    [[ " $* " != *" vendor missing "* ]] || printf '%s' "${FAKE_VENDOR_MISSING:-}"
    # A step's own command is read from the log by the tests, not run.
    # FAKE_EXEC_SLEEP is the seconds a step, or a shared call's command, takes.
    if [[ -n "${FAKE_EXEC_SLEEP:-}" && ( " $* " == *" run "* || " $* " == *" sh -c cd "* ) ]]; then
      sleep "${FAKE_EXEC_SLEEP}"
    fi
    if [[ -n "${FAKE_EXEC_STATUS:-}" && " $* " == *" run "* ]]; then exit "${FAKE_EXEC_STATUS}"; fi
    ;;
  *) exit 2 ;;
esac
DOCKER
  chmod +x "${fake}/bin/docker"
}

# Writes the image builder the tests give Instance in place of
# scripts/build-image.sh: --print-tag prints FAKE_TAG, or FAKE_MASTER_TAG with
# --master; a build makes the image with the sandbox labels, unless
# FAKE_MASTER_BUILD_FAILS says master's does not build, and is logged.
write_fake_builder() {
  cat >"${fake}/build-image" <<'BUILDER'
#!/bin/sh
master=''
for arg; do [ "${arg}" != --master ] || master=1; done
tag="${FAKE_TAG}"
[ -z "${master}" ] || tag="${FAKE_MASTER_TAG}"
case " $* " in
  *" --print-tag "*) printf '%s\n' "${tag}"; exit 0 ;;
  *" --amd64-rootfs "*)
    printf 'build-image %s\n' "$*" >>"${FAKE_DOCKER}/log"
    if [ -n "${FAKE_ROOTFS_BUILD_FAILS:-}" ]; then printf 'partial\n'; exit 1; fi
    printf 'ROOTFS\n'
    exit 0
    ;;
esac
printf 'build-image %s\n' "$*" >>"${FAKE_DOCKER}/log"
if [ -n "${FAKE_BUILD_FAILS:-}" ]; then
  echo 'build failed' >&2
  exit 1
fi
if [ -n "${master}" ] && [ -n "${FAKE_MASTER_BUILD_FAILS:-}" ]; then
  echo 'build failed' >&2
  exit 1
fi
mkdir -p "${FAKE_DOCKER}/i/${tag}"
printf 'SYS_ADMIN,NET_ADMIN\n' >"${FAKE_DOCKER}/i/${tag}/label.org.solibre.capabilities"
printf '{"defaultAction":"SCMP_ACT_ERRNO"}\n' >"${FAKE_DOCKER}/i/${tag}/label.org.solibre.seccomp"
printf '1\n' >"${FAKE_DOCKER}/i/${tag}/label.org.solibre.step-log"
printf '%s\n' "${tag}"
BUILDER
  chmod +x "${fake}/build-image"
}

# Runs a script of Bash in the checkout, after sourcing Instance, with the
# fakes, as a process of its own, so the traps of the cleanup library end it
# and not the test. The script's own output and status are the test's.
# Arguments:
#   The script's text.
inst() {
  local file
  file="$(script_file "set -uo pipefail
source '${scripts}/lib/instance/instance.bash'
$1")"
  (cd "${checkout}" && bash "${file}")
}

# Writes a script of Bash to a file in the test's work folder and prints its
# path. A script run from a file, not from bash -c, has a BASH_SOURCE, which
# kcov's trace reads at each line and which set -u refuses when it is unset.
# The file is called bash, as a script of bash -c is by its $0, which a hold
# records as the name of its holder.
# Arguments:
#   The script's text.
script_file() {
  local file
  file="$(mktemp -d "${work}/script.XXXXXX")/bash"
  printf '%s\n' "$1" >"${file}"
  printf '%s\n' "${file}"
}

# Runs a script as inst does, as a bats run, with stdout and stderr apart.
run_inst() {
  run --separate-stderr inst "$1"
}

# Starts a script as inst does, in the background, with its pid in
# ${work}/<name>.pid, its output and errors in <name>.out and <name>.err, and
# its status in <name>.status once it ends. Arguments: the name, the script.
inst_bg() {
  local name="$1" script="$2"
  (
    local status=0
    inst "echo \"\$\$\" >'${work}/${name}.pid'
${script}" >"${work}/${name}.out" 2>"${work}/${name}.err" || status=$?
    echo "${status}" >"${work}/${name}.status"
  ) &
}

# Waits, up to 10 seconds, for a file to hold a text. Arguments: the file name
# in ${work}, the text.
wait_for_text() {
  local _
  for _ in {1..100}; do
    grep -qF -- "$2" "${work}/$1" 2>/dev/null && return 0
    sleep 0.1
  done
  return 1
}

# Waits, up to 10 seconds, for a script of inst_bg to end. Arguments: its name.
wait_for_end() {
  local _
  for _ in {1..100}; do
    [[ -e "${work}/$1.status" ]] && return 0
    sleep 0.1
  done
  return 1
}

# Ends a script of inst_bg as its group's signal would: the signal to it, then
# its children, which are the processes a step waits for. Arguments: its name,
# the signal's name.
interrupt() {
  local pid
  pid="$(cat "${work}/$1.pid")"
  kill -"$2" "${pid}"
  pkill -"$2" -P "${pid}" || true
}

# Prints the lines the fake docker logged that start with the words given.
logged() {
  grep -E "^$1" "${fake}/log" || true
}

# Makes an image of the tree's tag, as a build would have.
have_image() {
  local tag="${1:-${FAKE_TAG}}"
  mkdir -p "${fake}/i/${tag}"
  printf 'SYS_ADMIN,NET_ADMIN\n' >"${fake}/i/${tag}/label.org.solibre.capabilities"
  printf '{"defaultAction":"SCMP_ACT_ERRNO"}\n' >"${fake}/i/${tag}/label.org.solibre.seccomp"
  printf '1\n' >"${fake}/i/${tag}/label.org.solibre.step-log"
}

# Makes an image of a tag from before the step log: its sandbox has no label.
have_old_image() {
  have_image "$1"
  rm -f "${fake}/i/$1/label.org.solibre.step-log"
}

# Makes a container, running or not, of an image, with labels.
have_container() {
  local name="$1" running="$2" image="$3" root="${4:-}"
  mkdir -p "${fake}/c/${name}"
  printf '%s\n' "${running}" >"${fake}/c/${name}/run"
  printf '%s\n' "${image}" >"${fake}/c/${name}/image"
  printf 'id-%s\n' "${name}" >"${fake}/c/${name}/id"
  [[ -z "${root}" ]] || printf '%s\n' "${root}" >"${fake}/c/${name}/label.org.solibre.root"
}

# Makes a work volume with labels.
have_volume() {
  local name="$1" root="${2:-}" seed="${3:-none}"
  mkdir -p "${fake}/v/${name}"
  [[ -z "${root}" ]] || printf '%s\n' "${root}" >"${fake}/v/${name}/label.org.solibre.root"
  printf '%s\n' "${seed}" >"${fake}/v/${name}/label.org.solibre.seed"
}

# Makes the shared instance's container and the store, running the image.
have_shared() {
  have_image "${1:-${FAKE_TAG}}"
  have_container "${SHARED_CONTAINER}" true "${1:-${FAKE_TAG}}"
  have_volume "${STORE_VOLUME}"
}

# Makes the fakes and the checkout, as instance_setup does, then the shared
# instance, the image, and the checkout's running container and volume, and
# sets name, container and sandbox for the test.
instance_with_container() {
  instance_setup
  name="$(instance_context "${checkout}" | sed -n 2p)"
  container="$(instance_container "${name}")"
  have_shared
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  # shellcheck disable=SC2034 # The tests that call this read it.
  sandbox=/usr/local/libexec/solibre/step-sandbox
}
