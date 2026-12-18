#!/usr/bin/env bash
#
# Task: formats and lints the files given, as each one is written
#
# Format and lint the files given, as each one is written: the per-file
# checks of scripts/on-commit/gate.bash, with the same tools and configs, as steps of the
# checkout's instance. Formatting is rewritten rather than reported. What
# needs the whole project, such as compiling, clang-tidy, cppcheck, mypy, the
# boundary rules and the tests, stays with scripts/on-commit/gate.bash, which runs it on
# every commit.
#
# Usage: scripts/on-file-write/check-one-file.bash <path>...
#
# Each path is from the repository root. A file no check covers passes, and
# so does an ignored one. It prints nothing when every check passes, and each
# failing check's output otherwise. It opens the checkout's instance as any
# command does, which builds the image and creates or starts the instance when
# they are missing, so a file is never passed unchecked: when the instance
# can't be opened it fails with Instance's message.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The gate's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-commit/gate.bash"

# Runs one check, printing its output only when it fails: unlike the gate's
# check, a pass prints nothing.
# Globals:
#   failed (appended)
quiet_check() {
  local name="$1" output count started="${SECONDS}"
  shift
  count="$(count_files "$@")"
  if ! output="$("$@" 2>&1)"; then
    printf '==> %s failed:\n%s\n' "${name}" "${output}"
    failed+=("${name}")
    script_log_note "${name}: found problems in ${count} files," \
      "$((SECONDS - started)) s"
  elif ((count > 0)); then
    script_log_note "${name}: ok on ${count} files, $((SECONDS - started)) s"
  fi
}

# Prints how many files a check's command is given: those after its "--", or
# else every argument after the command's own name.
count_files() {
  local arg all=$#
  for arg; do
    shift
    if [[ "${arg}" == -- ]]; then
      echo "$#"
      return
    fi
  done
  echo $((all > 0 ? all - 1 : 0))
}

# Runs the command before the "--" in the build image on the files after it,
# or nothing when there are none.
on_files() {
  local command=()
  while [[ "$1" != -- ]]; do
    command+=("$1")
    shift
  done
  shift
  (($# > 0)) || return 0
  dev "${command[@]}" "$@"
}

# Waits until the container sees each file given as it is here, or fails
# after about 5 s. Docker's file sharing can keep a file's old size for a
# moment after it is written here: a formatter that read the file then would
# write it back cut at that size, losing its end, and a lint would report
# the cut. So no check runs until the bytes match. Listing a file's folder
# makes the sharing look again at once: without it, the old copy was seen
# for 3 to over 10 s after about half of the writes measured.
wait_for_same_view() {
  local here
  here="$(shasum -a 256 -- "$@" | cut -d ' ' -f 1)" || return
  # shellcheck disable=SC2016 # The container's shell expands these.
  dev env HERE="${here}" sh -c 'tries=0
    while [ "${tries}" -lt 50 ]; do
      for file; do
        case "${file}" in
          */*) ls -a -- "${file%/*}" >/dev/null 2>&1 || true ;;
          *) ls -a . >/dev/null 2>&1 || true ;;
        esac
      done
      there="$(sha256sum -- "$@" | cut -d " " -f 1)"
      [ "${there}" != "${HERE}" ] || exit 0
      tries=$((tries + 1))
      sleep 0.1
    done
    exit 1' sh "$@"
}

# Succeeds when a path is a file of the project's own: one that exists,
# tracked or not, and isn't ignored.
own_file() {
  [[ -f "$1" ]] \
    && [[ -n "$(git ls-files --cached --others --exclude-standard \
      -- ":(literal)$1")" ]]
}

# Succeeds when a path is in one of the C++ folders.
in_cxx_folder() {
  local folder
  for folder in "${CXX_FOLDERS[@]}"; do
    [[ "$1" != "${folder}/"* ]] || return 0
  done
  return 1
}

main() {
  cd -- "$(git rev-parse --show-toplevel)"

  # The files of each kind, as the gate sorts them (scripts/on-commit/lib/sources.bash): clang-format takes
  # C sources and headers outside the C++ folders and C++ ones inside them,
  # and flawfinder C sources outside them and every C++ file inside them.
  local path dockerfiles=() clang_files=() risky_files=() yaml_files=()
  local py_files=() toml_files=() make_files=() shell_files=()
  local other_files=() checked=()
  for path; do
    own_file "${path}" || continue
    checked+=("${path}")
    case "${path}" in
      Dockerfile | */Dockerfile) dockerfiles+=("${path}") ;;
      Makefile) make_files+=("${path}") ;;
      *.c | *.h | *.cc)
        if in_cxx_folder "${path}"; then
          if [[ "${path}" != *.c ]]; then
            clang_files+=("${path}")
            risky_files+=("${path}")
          fi
        elif [[ "${path}" != *.cc ]]; then
          clang_files+=("${path}")
          [[ "${path}" != *.c ]] || risky_files+=("${path}")
        fi
        ;;
      *.yaml | *.yml) yaml_files+=("${path}") ;;
      *.py) py_files+=("${path}") ;;
      *.toml) toml_files+=("${path}") ;;
      # The Bash bundle's profile has no extension and no #! line. shfmt
      # takes these extensions as shell too, without reading the file.
      *.sh | *.bash | src/commands/org.gnu.bash/profile)
        shell_files+=("${path}")
        ;;
      # Never shell and no check's, so not worth a trip to the instance.
      *.md | *.txt | *.json | *.svg | *.png | *.patch | *.diff | *.css | \
        *.html | *.cfg | *.conf | *.ld | *.S)
        unset 'checked[-1]'
        ;;
      *) other_files+=("${path}") ;;
    esac
  done
  ((${#checked[@]} > 0)) \
    || script_skip 'no file given is a project file that a check reads'
  script_log_note "files by kind: ${#shell_files[@]} shell," \
    "${#clang_files[@]} C/C++, ${#py_files[@]} Python, ${#yaml_files[@]} YAML," \
    "${#toml_files[@]} TOML, ${#make_files[@]} Makefile," \
    "${#dockerfiles[@]} Dockerfile, ${#other_files[@]} to look at by content"
  instance::open command || return
  # shellcheck disable=SC2034 # The gate's dev, sourced above, reads it.
  RUN_OPENED=1
  wait_for_same_view "${checked[@]}" \
    || script_fail 'the container still sees an older copy of a file given'

  # shfmt finds the shell files, by extension or #! line, as the gate does.
  if ((${#other_files[@]} > 0)); then
    mapfile -t -O "${#shell_files[@]}" shell_files \
      < <(dev shfmt -f "${other_files[@]}")
  fi
  quiet_check 'dockerfile format' on_files dockerfmt --write -- \
    "${dockerfiles[@]}"
  quiet_check 'dockerfile lint' on_files hadolint -- "${dockerfiles[@]}"
  quiet_check 'make lint' on_files checkmake -- "${make_files[@]}"
  quiet_check 'shell format' on_files shfmt -w -- "${shell_files[@]}"
  # The gate's own shell lint, through its cache: each file written, with
  # the files it sources read as ShellCheck's -x reads them, and skipped when
  # it was clean before with the same inputs.
  quiet_check 'shell lint' shell_lint "${shell_files[@]}"
  quiet_check 'c and c++ format' on_files clang-format -i -- \
    "${clang_files[@]}"
  quiet_check 'c risky functions' risky_functions "${risky_files[@]}"
  quiet_check 'yaml lint' on_files yamllint --strict -- "${yaml_files[@]}"
  quiet_check 'python format' on_files "${VENV}/ruff" format --no-cache \
    --quiet -- "${py_files[@]}"
  quiet_check 'python lint' on_files "${VENV}/ruff" check --no-cache \
    --quiet -- "${py_files[@]}"
  quiet_check 'toml format' on_files taplo fmt -- "${toml_files[@]}"
  quiet_check 'toml lint' on_files taplo lint -- "${toml_files[@]}"
  ((${#failed[@]} == 0)) \
    || script_fail "${#failed[@]} checks failed: ${failed[*]}"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
