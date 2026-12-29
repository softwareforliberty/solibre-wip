#!/usr/bin/env bash
#
# Task: formats and lints the files given, as each one is written
#
# Format and lint the files given, as each one is written: the per-file
# checks of scripts/on-commit/gate.bash, with the same tools and configs, as steps of the
# checkout's instance. Formatting is rewritten rather than reported. A C++
# source or header written is linted with clang-tidy as c++ lint lints it
# (W95), keeping only the findings in the files written. What needs the whole
# project, such as compiling, cppcheck, mypy, the boundary rules, the tests
# and the clang-tidy of every source a header reaches, stays with
# scripts/on-commit/gate.bash, which runs it on every commit.
#
# Usage: scripts/on-file-write/check-one-file.bash <path>...
#
# Each path is from the repository root. A file no check covers passes, and
# so does an ignored one. It prints nothing when every check passes, and
# otherwise each failing check's findings, cut short, and the path of the
# run's log in CHECK_LOG_DIR, which holds its script log and every check's
# whole output. It opens the checkout's instance as any
# command does, which builds the image and creates or starts the instance when
# they are missing, so a file is never passed unchecked: when the instance
# can't be opened it fails with Instance's message.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=/dev/null # The gate's functions, checked with it.
source "$(dirname -- "${BASH_SOURCE[0]}")/../on-commit/gate.bash"

# The seconds a write's check waits for its clang-tidy before it leaves it to
# run on, for the next write's check or --only quick to report: none. A
# builder waits for the whole check, and waiting up to 50 s took a third of
# its time, 37% of it on lints of files it wrote again in the same message,
# whose findings were then out of date (files-app, 2026-12-28). The
# environment may set more.
readonly TIDY_ON_WRITE_SECONDS="${TIDY_ON_WRITE_SECONDS:-0}"

# The folder of each run's log, from the checkout's root, and how many
# minutes a log is kept.
readonly CHECK_LOG_DIR='build/logs/file-check'
readonly CHECK_LOG_MINUTES=1440

# The most lines of a failing check's output shown to the agent; the whole
# output is in the run's log. Every line shown stays in a builder's context:
# the script logs and long outputs of a failing check, 40 lines on each
# write, ran builders out of context after a commit each (2026-12-27).
readonly CHECK_OUTPUT_LINES=20

# Prints, from the checkout's root, the path of a new log for this run, and
# removes the logs older than CHECK_LOG_MINUTES.
new_check_log() {
  mkdir -p -- "${CHECK_LOG_DIR}" || return
  find "${CHECK_LOG_DIR}" -name '*.log' -mmin "+${CHECK_LOG_MINUTES}" \
    -delete 2>/dev/null || true
  printf '%s/%s-%d.log\n' "${CHECK_LOG_DIR}" "$(date +%Y%m%d-%H%M%S)" "$$"
}

# Runs this script again with its script log, every check's whole output and
# its end line in a log of the run's own, and passes on only what it prints
# on stdout: each failing check's findings. A run that fails with none, as
# when the instance can't be opened, shows its log's last lines.
# Arguments:
#   The script's own arguments.
run_logged() {
  local script output status=0
  script="$(cd -- "$(dirname -- "$0")" && pwd)/$(basename -- "$0")"
  cd -- "$(git rev-parse --show-toplevel)" || exit
  CHECK_LOG="$(new_check_log)" || exit
  export CHECK_LOG
  output="$("${script}" "$@" 2>"${CHECK_LOG}")" || status=$?
  [[ -z "${output}" ]] || printf '%s\n' "${output}"
  if ((status != 0)); then
    [[ -n "${output}" ]] || tail -n 5 -- "${CHECK_LOG}" | cut -c 1-300
    printf 'the whole log of this check: %s\n' "${CHECK_LOG}"
  fi
  exit "${status}"
}

# Prints the lines on stdin without the script log's lines: each line that
# starts with its time in brackets, and the detail lines indented under it.
without_log_lines() {
  awk '
    /^ *\[[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9]\] / {
      detail = index($0, "[") + 3
      in_log = 1
      next
    }
    in_log && match($0, /^ */) && RLENGTH >= detail { next }
    { in_log = 0; print }'
}

# Runs one check, printing its output only when it fails: unlike the gate's
# check, a pass prints nothing. A failing check's output is shown without
# the script log's lines and cut at CHECK_OUTPUT_LINES; all of it goes to
# stderr, the run's log.
# Globals:
#   failed (appended), CHECK_LOG
quiet_check() {
  local name="$1" output shown lines count started="${SECONDS}"
  shift
  count="$(count_files "$@")"
  if ! output="$("$@" 2>&1)"; then
    printf '%s found problems:\n%s\n' "${name}" "${output}" >&2
    shown="$(without_log_lines <<<"${output}")"
    printf '==> %s failed:\n' "${name}"
    lines=0
    [[ -z "${shown}" ]] || lines="$(wc -l <<<"${shown}")"
    if ((lines == 0)); then
      printf 'no findings printed: see %s\n' "${CHECK_LOG:-its log}"
    else
      head -n "${CHECK_OUTPUT_LINES}" <<<"${shown}"
      ((lines <= CHECK_OUTPUT_LINES)) \
        || printf '... %d more lines in %s\n' \
          "$((lines - CHECK_OUTPUT_LINES))" "${CHECK_LOG:-its log}"
    fi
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

# Prints a path from the checkout's root with each "folder/.." taken out and
# the instance's /os/ in front taken off, as clang-tidy names a header it
# reached through a relative include.
# Arguments:
#   The path.
plain_path() {
  local part parts=()
  local -a words
  IFS=/ read -ra words <<<"${1#/os/}"
  for part in "${words[@]}"; do
    case "${part}" in
      '' | .) ;;
      ..) ((${#parts[@]} == 0)) || unset 'parts[-1]' ;;
      *) parts+=("${part}") ;;
    esac
  done
  (IFS=/ && printf '%s\n' "${parts[*]}")
}

# Prints the findings of clang-tidy's output on stdin that are in one of the
# files given, each with the lines that follow it up to the next finding.
# Arguments:
#   The files, as paths from the checkout's root.
findings_in() {
  local line path finding keep=0
  local -A wanted=() seen=()
  for path; do
    wanted[${path}]=1
  done
  local -r finding_re='^([^ :]+):([0-9]+:[0-9]+: (warning|error): .*)'
  # A finding's own lines after it: clang's excerpt of the code, its caret
  # and fix-it lines, and its notes. Anything else, such as a step's log
  # line or the next group's output, ends it: kept, those once made the
  # quick checks' log 67,000 lines long, and hid a rule's failure under
  # them (2026-12-26).
  local -r part_re='^( +[0-9]* \||[^ :]+:[0-9]+:[0-9]+: note: )'
  while IFS= read -r line; do
    if [[ "${line}" =~ ${finding_re} ]]; then
      path="$(plain_path "${BASH_REMATCH[1]}")"
      keep="${wanted[${path}]:-0}"
      # The same finding in a header comes once for each source that
      # includes it: it is printed once.
      if ((keep == 1)); then
        finding="${path}:${BASH_REMATCH[2]}"
        [[ -z "${seen[${finding}]+set}" ]] || keep=0
        seen["${finding}"]=1
      fi
    elif ! [[ "${line}" =~ ${part_re} ]]; then
      keep=0
    fi
    ((keep == 0)) || printf '%s\n' "${line}"
  done
}

# The most clang-tidy jobs an includers' lint takes, beside the builder's
# own work (W105).
readonly INCLUDERS_LINT_JOBS=2

# The CPU weight of a write's lint in the background, out of the default
# 100, as the audit's (SOLIBRE_RUN_WEIGHT): the commit gate a vibe waits on
# takes the processors first. A builder's 41 writes in a gate's first three
# minutes started lints at the gate's own weight, beside its clang-tidy and
# compiles on a machine of 4 fast and 6 slow cores, where that lint took
# 82 s a source, 12 s alone (files-app, 2026-12-28).
readonly WRITE_LINT_CPU_WEIGHT=10

# Lints in the background the sources given, the other includers of the
# headers written: a header's change can break a source nobody wrote, as
# moving a declaration to another header fails an includer's include check,
# which only the gate's lint of every includer found (W105: two refusals in
# two days). The record is marked `whole`: it keeps every finding, in
# whichever file, and `late c++ lint` reports it without waiting for it. Its
# clean sources go into the tidy cache, so the gate's c++ lint skips them. A
# gate's run of every check stops it, and lints them itself
# (late_lint_stop_for_gate); while one runs, none starts.
#
# One runs at a time: a new one takes over those still running, their
# headers and sources with its own. Four at once, one for each header a
# builder wrote, ran beside a gate and left its compiles too little memory:
# the kernel killed them and the gate refused the commit (files-app,
# 2026-12-27).
# Globals:
#   LATE_LINT_DIR, INCLUDERS_LINT_JOBS
# Arguments:
#   The headers written, then "--", then the sources to lint.
lint_includers_later() {
  local headers=() sources=() record kind path
  while (($# > 0)) && [[ "$1" != -- ]]; do
    headers+=("$1")
    shift
  done
  shift
  (($# > 0 && ${#headers[@]} > 0)) || return 0
  ! late_lint_gate_runs "${PWD}" || return 0
  mkdir -p -- "${LATE_LINT_DIR}" || return 1
  # Those of earlier writes of these headers lint what has changed since.
  late_lint_stop_includers "${PWD}" "${headers[@]}"
  sources=("$@")
  while read -r kind path; do
    [[ -f "${path}" ]] || continue
    case "${kind}" in
      header) headers+=("${path}") ;;
      source) sources+=("${path}") ;;
      *) ;;
    esac
  done < <(late_lint_take_running "${PWD}")
  mapfile -t headers < <(printf '%s\n' "${headers[@]}" | LC_ALL=C sort -u)
  mapfile -t sources < <(printf '%s\n' "${sources[@]}" | LC_ALL=C sort -u)
  record="$(mktemp -d "${LATE_LINT_DIR}/includers.XXXXXX")" || return 1
  printf '%s\n' "${sources[@]}" >"${record}/sources"
  shasum -a 256 -- "${headers[@]}" >"${record}/files" || return 1
  shasum -a 256 -- "${sources[@]}" >"${record}/inputs" || return 1
  : >"${record}/whole"
  env -u SOLIBRE_RUN TIDY_JOBS_MAX="${INCLUDERS_LINT_JOBS}" \
    SOLIBRE_RUN_WEIGHT="${WRITE_LINT_CPU_WEIGHT}" nohup \
    "$(dirname -- "${BASH_SOURCE[0]}")/lint-in-background.bash" \
    "${record}" </dev/null >/dev/null 2>&1 &
  printf '%s\n' "$!" >"${record}/pid"
}

# Prints the includer of a header to lint it through: the source of its own
# name beside it, else its test, else the shortest of the others, whose lint
# is likely the quickest. The first by name had been an app's integration
# test: 80% of header writes ran into the time a write's lint is given, at
# 52 to 62 s, where the header's own source took 22 s (2026-12-28).
# Arguments:
#   The header, then its includers.
nearest_includer() {
  local header="$1" base includer
  shift
  base="${header##*/}"
  base="${base%.h}"
  for includer; do
    [[ "${includer}" != "${header%.h}.cc" ]] || {
      printf '%s\n' "${includer}"
      return
    }
  done
  for includer; do
    [[ "${includer##*/}" != "test_${base}.cc" ]] || {
      printf '%s\n' "${includer}"
      return
    }
  done
  for includer; do
    [[ ! -f "${includer}" ]] || printf '%s %s\n' \
      "$(wc -c <"${includer}")" "${includer}"
  done | LC_ALL=C sort -n | sed -n '1s/^ *[0-9]* //p' | grep . \
    || printf '%s\n' "$1"
}

# Lints the C++ files written as c++ lint does (W95), so a finding shows soon
# after the file is written rather than minutes into the gate: a source
# itself, and a header through one source whose last build read it
# (nearest_includer), a source outside the render tests first, as those take
# the most time and memory (W93). It prints only the findings in the files
# given. A source c++ lint doesn't lint natively, and a header no build has
# read yet, are left to the gate. The lint runs apart
# (lint-in-background.bash) with a record in LATE_LINT_DIR: one over
# TIDY_ON_WRITE_SECONDS, which is every one by default, goes on after this
# returns, and the next write's check, or the gate's `late c++ lint` check,
# which --only quick runs, reports its findings (W103). A header's nearest
# other includers are linted in the background (lint_includers_later, W105),
# those the gate lints (cxx_includers_by_names --nearest); the audit lints
# the rest. Every includer had been, 132 sources for one toolkit header,
# beside the builder's work and again at the header's next write.
# Globals:
#   LATE_LINT_DIR
# Arguments:
#   The C++ sources and headers written, as paths from the checkout's root.
cxx_lint_written() {
  local file sources=() includers=() lint=() light=() headers=() others=()
  local reaching=() nearest=()
  for file; do
    case "${file}" in
      *.cc) sources+=("${file}") ;;
      *.h)
        mapfile -t includers < <(cxx_includers_of "${file}")
        # A header no build has read yet, by the sources that name it (W108).
        ((${#includers[@]} > 0)) \
          || mapfile -t includers < <(cxx_includers_by_name "${file}")
        mapfile -t includers < <(cxx_host_only "${includers[@]}")
        ((${#includers[@]} == 0)) || headers+=("${file}")
        reaching+=("${includers[@]}")
        mapfile -t nearest < <(cxx_includers_by_names --nearest "${file}")
        mapfile -t nearest < <(cxx_host_only "${nearest[@]}")
        others+=("${nearest[@]}")
        mapfile -t light < <(printf '%s\n' "${includers[@]}" | grep -v '/render/')
        ((${#light[@]} == 0)) || includers=("${light[@]}")
        ((${#includers[@]} == 0)) \
          || sources+=("$(nearest_includer "${file}" "${includers[@]}")")
        ;;
      *) ;;
    esac
  done
  # The lints of earlier writes of the header's includers are out of date,
  # and so is every earlier write's lint of a file changed since: stopped
  # before this one starts, rather than left to use the CPU it needs.
  late_lint_drop_reaching "${PWD}" "${reaching[@]}"
  late_lint_drop_stale "${PWD}"
  mapfile -t lint < <(cxx_host_only "${sources[@]}")
  ((${#lint[@]} > 0)) || return 0
  # Every other includer, in the background: none is linted twice.
  mapfile -t others < <(LC_ALL=C comm -23 \
    <(printf '%s\n' "${others[@]}" | LC_ALL=C sort -u) \
    <(printf '%s\n' "${lint[@]}" | LC_ALL=C sort -u) | grep -v '^$')
  lint_includers_later "${headers[@]}" -- "${others[@]}" || return 1
  local record deadline=$((SECONDS + TIDY_ON_WRITE_SECONDS))
  mkdir -p -- "${LATE_LINT_DIR}" || return 1
  record="$(mktemp -d "${LATE_LINT_DIR}/lint.XXXXXX")" || return 1
  printf '%s\n' "${lint[@]}" >"${record}/sources"
  shasum -a 256 -- "$@" >"${record}/files" || return 1
  # The sources linted too, a header's includer among them: their findings
  # go out of date when they change, though the files written didn't.
  shasum -a 256 -- "${lint[@]}" >"${record}/inputs" || return 1
  # Apart from this check's files and output, so it outlives the check; and
  # in a run of its own, as this check's close ends every step of its run.
  env -u SOLIBRE_RUN SOLIBRE_RUN_WEIGHT="${WRITE_LINT_CPU_WEIGHT}" nohup \
    "$(dirname -- "${BASH_SOURCE[0]}")/lint-in-background.bash" \
    "${record}" </dev/null >/dev/null 2>&1 &
  printf '%s\n' "$!" >"${record}/pid"
  while [[ ! -e "${record}/status" ]] && kill -0 "$!" 2>/dev/null \
    && ((SECONDS < deadline)); do
    sleep 0.5
  done
  if [[ ! -e "${record}/status" ]] && kill -0 "$!" 2>/dev/null; then
    # quiet_check keeps a passing check's output to itself, so main notes it.
    : >"${CLEANUP_DIR}/tidy-written.left"
    return 0
  fi
  if [[ ! -e "${record}/status" ]]; then
    printf 'the lint stopped before it ended: see %s\n' "${record}"
    return 1
  fi
  # Empty after a clean lint, and when the findings are only in other
  # files, which are the gate's to report.
  local findings
  findings="$(cat -- "${record}/findings")" || return 1
  rm -rf -- "${record:?}"
  [[ -n "${findings}" ]] || return 0
  printf '%s\n' "${findings}"
  return 1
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
  local other_files=() checked=() cxx_files=()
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
            cxx_files+=("${path}")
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
  # After the format, which may have rewritten them.
  ((${#cxx_files[@]} == 0)) \
    || quiet_check 'c++ lint' cxx_lint_written "${cxx_files[@]}"
  [[ ! -e "${CLEANUP_DIR}/tidy-written.left" ]] \
    || script_log_note "c++ lint: running on past ${TIDY_ON_WRITE_SECONDS} s;" \
      'the next write or --only quick reports it'
  # What an earlier write's lint found after its check returned, once.
  quiet_check 'late c++ lint' late_lint_report 0 once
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
  [[ -n "${CHECK_LOG:-}" ]] || run_logged "$@"
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
