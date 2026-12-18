#!/bin/sh
#
# Task: builds the dev image, the one place that runs docker build --tag
#
# Build the dev image (two-instances R6, R38): the one place that runs
# `docker build --tag`, and the only `docker build --output`. The image is
# tagged as docker-names.sh names the dev image, with <h> the first 12 hex
# digits of the SHA-256 of the Dockerfile and docker/, so checkouts whose
# inputs match share one image, and a build that finds the tag already there
# does nothing.
#
# When:    whenever a command needs the dev image and the Dockerfile or docker/
#          changed.
# How:     run (sh) on the Mac.
# Started: the Makefile, the gate's dockerfile build checks
#          (scripts/on-commit/4-compile/dockerfile-docker-build-check.bash), lib/instance.
#
# The inputs are the tracked files only, with their working-tree content,
# copied into a scratch folder that is the build's context, so an untracked
# file neither changes <h> nor reaches the image. With --master the scratch
# folder holds what `git archive master` has of them instead, never the
# checkout's files (R1). The image carries the labels org.solibre.capabilities
# and org.solibre.seccomp, the content of docker/instance/capabilities and of
# docker/instance/seccomp.json from the same inputs, so what a container is
# created with comes from its image; an image of inputs without those files
# has none. It carries org.solibre.step-log too, the content of
# docker/instance/step-log, which says what its step sandbox takes.
#
# Prints the tag last on stdout, and docker's own output on stderr (--quiet
# silences it). With --amd64 the amd64 image of the same <h> is built too.
# With --amd64-rootfs nothing is tagged: the amd64 image's root file system is
# written to stdout as one tar, which the build cache answers. With
# --print-tag nothing is built: it prints the tag the inputs would have, which
# Instance needs to know whether a container runs the image before it builds
# one under its image hold. With --check nothing is built or tagged either:
# docker's build checks, which lint the Dockerfile, run on the context, and
# the status is theirs.
#
# Each docker build it runs prints a start and an end line on stderr (step-log
# R11), named build <tag>, build <amd64 tag> root filesystem or check
# Dockerfile, whether or not --quiet is given. A build it skips, and
# --print-tag, print none.
#
# Usage: build-dev-image.sh [--master] [--amd64] [--quiet]
#        build-dev-image.sh [--master] --amd64-rootfs
#        build-dev-image.sh [--master] --print-tag
#        build-dev-image.sh [--master] --check
#
# Guides: languages/SH

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly ROOT="${HERE}/../.."
readonly USAGE='usage: build-dev-image.sh [--master] [--amd64] [--quiet] | [--master] --amd64-rootfs | [--master] --print-tag | [--master] --check'
# The files the image is built from, as git names them.
readonly INPUTS='Dockerfile docker'
INSTANCE_SCRIPTS="${HERE}/.."
# shellcheck source=scripts/lib/docker-names.sh
. "${HERE}/../lib/docker-names.sh"
# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/../lib/remove-what-a-run-made.sh"
# shellcheck source=scripts/lib/time-lines-for-sh.sh
. "${HERE}/../lib/time-lines-for-sh.sh"

# Prints the SHA-256 of the file on stdin, as 64 hex digits.
sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum | cut -d' ' -f1
  else
    shasum -a 256 | cut -d' ' -f1
  fi
}

# Fills the context folder with the inputs: the tracked files with their
# working-tree content, or with master those of master's head. Arguments:
# the folder, then master or nothing.
fill_context() {
  if [ "${2:-}" = master ]; then
    git -C "${ROOT}" rev-parse --verify --quiet master >/dev/null || {
      printf 'build-image: no master branch\n' >&2
      return 1
    }
    # shellcheck disable=SC2086 # INPUTS holds the paths.
    git -C "${ROOT}" archive master -- ${INPUTS} | tar -x -C "$1"
    return
  fi
  # shellcheck disable=SC2086 # INPUTS holds the paths.
  git -C "${ROOT}" ls-files -z -- ${INPUTS} \
    | (cd -- "${ROOT}" && COPYFILE_DISABLE=1 tar -cf - --null -T -) \
    | tar -x -C "$1"
}

# Prints the first 12 hex digits of the hash of a context's files: each
# file's path, whether it is executable and the SHA-256 of its content,
# sorted by path. Arguments: the context folder.
inputs_hash() {
  (
    cd -- "$1"
    find . -type f | LC_ALL=C sort | while IFS= read -r _hash_file; do
      _hash_mode=-
      [ ! -x "${_hash_file}" ] || _hash_mode=x
      printf '%s %s %s\n' "${_hash_file}" "${_hash_mode}" \
        "$(sha256_of <"${_hash_file}")"
    done | sha256_of | cut -c1-12
  )
}

# Succeeds when an image of the tag exists. Arguments: the tag.
has_image() {
  docker image inspect "$1" >/dev/null 2>&1
}

# Builds the dev image of a context. The labels come from the context's own
# docker/instance/ files, and a context without them gets none. Arguments:
# the context, the tag, then the docker build flags.
build_dev() {
  _dev_context=$1
  _dev_tag=$2
  shift 2
  _dev_caps="${_dev_context}/docker/instance/capabilities"
  _dev_seccomp="${_dev_context}/docker/instance/seccomp.json"
  # The sandbox's interface tells Instance what its step sandbox takes (the
  # step-log design, Sandbox label); an image of inputs without one has none.
  _dev_interface="${_dev_context}/docker/instance/step-log"
  if [ -f "${_dev_interface}" ]; then
    _dev_value=$(tr -d '\n' <"${_dev_interface}")
    set -- "$@" --label "org.solibre.step-log=${_dev_value}"
  fi
  if [ -f "${_dev_caps}" ] && [ -f "${_dev_seccomp}" ]; then
    _dev_caps_value=$(tr '\n' ',' <"${_dev_caps}" | sed 's/,$//')
    _dev_seccomp_value=$(sed 's/^[[:space:]]*//' "${_dev_seccomp}" \
      | tr -d '\n')
    docker build "$@" \
      --label "org.solibre.capabilities=${_dev_caps_value}" \
      --label "org.solibre.seccomp=${_dev_seccomp_value}" \
      --tag "${_dev_tag}" "${_dev_context}" >&2
  else
    docker build "$@" --tag "${_dev_tag}" "${_dev_context}" >&2
  fi
}

main() {
  master='' amd64='' quiet='' rootfs='' print_tag='' check=''
  for arg in "$@"; do
    case "${arg}" in
      --master) master=master ;;
      --amd64) amd64=1 ;;
      --quiet) quiet=1 ;;
      --amd64-rootfs) rootfs=1 ;;
      --print-tag) print_tag=1 ;;
      --check) check=1 ;;
      *)
        printf '%s\n' "${USAGE}" >&2
        script_log_reason 'the arguments do not match the usage'
        exit 2
        ;;
    esac
  done
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  context=$(mktemp -d "${CLEANUP_DIR}/context.XXXXXX")
  fill_context "${context}" "${master}"
  hash=$(inputs_hash "${context}")
  if [ -n "${print_tag}" ]; then
    dev_image "${hash}"
    return
  fi
  if [ -n "${check}" ]; then
    step_timed 'check Dockerfile' \
      docker build --provenance=false --quiet --check "${context}" >&2
    return
  fi
  # No provenance record: BuildKit's gives each build a new image id, which
  # keys the test pass records (shared-store R26).
  flags='--provenance=false'
  [ -z "${quiet}" ] || flags="${flags} --quiet"
  if [ -n "${rootfs}" ]; then
    step_timed "build $(amd64_image "${hash}") root filesystem" \
      docker build --platform linux/amd64 --provenance=false \
      --output type=tar,dest=- "${context}"
    return
  fi
  tag=$(dev_image "${hash}")
  # shellcheck disable=SC2086 # The flags are words.
  has_image "${tag}" \
    || step_timed "build ${tag}" build_dev "${context}" "${tag}" ${flags}
  amd64_tag=$(amd64_image "${hash}")
  if [ -n "${amd64}" ] && ! has_image "${amd64_tag}"; then
    # shellcheck disable=SC2086 # The flags are words.
    step_timed "build ${amd64_tag}" \
      docker build ${flags} --platform linux/amd64 --tag "${amd64_tag}" \
      "${context}" >&2
  fi
  printf '%s\n' "${tag}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
