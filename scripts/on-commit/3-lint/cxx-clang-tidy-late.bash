# shellcheck shell=bash
#
# Task: reports the findings of a write's clang-tidy that ran past its time
#
# scripts/on-file-write/check-one-file.bash gives a write's clang-tidy
# TIDY_ON_WRITE_SECONDS, none by default. A lint that runs longer, which is
# every one then, goes on in the background
# (scripts/on-file-write/lint-in-background.bash) and keeps its findings in a
# record under LATE_LINT_DIR, with each written file's hash. Before, they
# were lost, and the gate found them minutes into c++ lint (W103: two
# refusals in a day). This check prints a record's findings while every file
# it names is as it was linted, and drops a record once one has changed. It
# waits for a lint still running, as the gate would run the same lint, and
# an --only quick run fails when one still runs at the end of its wait. A
# header's other includers, linted in the background too (W105), are
# reported the same way, but never waited for, and never by a write's check.
# An --only quick run also lints each C++ file the change touches that no
# lint has seen as it is now (check_unlinted_lint), as when git or a shell
# changed it rather than a write.
#
# When:    on every commit, and in --all, --static and --only quick runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash, scripts/on-file-write/check-one-file.bash.
#
# Guides: languages/BASH
# Gate check: late c++ lint
# Gate check: unlinted c++ lint

# The folder of the records of lints that ran past their time, from the
# checkout's root: one folder each, holding `files` (each written file's
# SHA-256 and path, as shasum prints them), `inputs` (the same for each
# source linted), `pid`, and once the lint ends, `findings` and then
# `status`.
readonly LATE_LINT_DIR='build/late-lint'

# The most seconds the check waits in all for lints still running: the
# longest write-time lint measured took about 170 s (frame.h's includers,
# W103).
readonly LATE_LINT_WAIT_SECONDS="${LATE_LINT_WAIT_SECONDS:-300}"

# The most lines of a record's findings the check prints; the rest are named
# by the record's path. A long report once buried, in the quick checks' log,
# the one line that said a rule failed (2026-12-26).
readonly LATE_LINT_LINES=60

# The file in LATE_LINT_DIR of the content each C++ file had when a lint last
# found it clean: one line a file, its SHA-256 and path, as shasum prints
# them. A clean lint's record is removed once reported, so without it the
# quick checks could not tell a file linted clean from one no lint has seen.
readonly LATE_LINT_CLEAN='clean'

# Marks files clean as they were linted: reads shasum's lines on stdin, and
# keeps each in place of its file's older mark. Two marking at once may lose
# one's lines, which costs only a lint again.
late_lint_mark_clean() {
  local file="${LATE_LINT_DIR}/${LATE_LINT_CLEAN}" new lines
  lines="$(grep -E '^[0-9a-f]{64}  .' || true)"
  [[ -n "${lines}" ]] || return 0
  mkdir -p -- "${LATE_LINT_DIR}" && new="$(mktemp "${file}.XXXXXX")" \
    || return 1
  {
    # A shasum line's path starts at its 67th character.
    [[ ! -f "${file}" ]] || awk -v marked="${lines}" '
      BEGIN { n = split(marked, list, "\n")
        for (i = 1; i <= n; i++) gone[substr(list[i], 67)] = 1 }
      !(substr($0, 67) in gone)' "${file}"
    printf '%s\n' "${lines}"
  } >"${new}" && mv -f -- "${new}" "${file}"
}

# Succeeds when a write's lint covers the file whose shasum line is given:
# its record names that content and has ended, whose findings the late lint
# reports, or its lint still runs, which it waits for. A record whose lint
# was stopped before it ended covers nothing: the late lint removes it.
# Arguments:
#   The shasum line.
late_lint_covers() {
  local record pid
  for record in "${LATE_LINT_DIR}"/lint.*/; do
    record="${record%/}"
    grep -qxF -- "$1" "${record}/files" 2>/dev/null || continue
    [[ ! -e "${record}/status" ]] || return 0
    pid="$(late_lint_process "${record}")"
    [[ -z "${pid}" ]] || ! kill -0 "${pid}" 2>/dev/null || return 0
  done
  return 1
}

# Prints the C++ files the change touches that no lint has seen as they are
# now: none marked clean with this content (LATE_LINT_CLEAN), and no write's
# lint covers it (late_lint_covers). A file changed by anything but a write,
# as git or a shell does, starts no lint, and the late lint drops its old
# record unreported: the quick checks passed such a commit, and the batch's
# full gate refused it at a missing include 452 s in (files-app, 2026-12-30).
# Globals:
#   LATE_LINT_DIR, LATE_LINT_CLEAN
late_lint_unlinted() {
  local file line
  while IFS= read -r file; do
    case "${file}" in
      *.cc | *.h) ;;
      *) continue ;;
    esac
    [[ -f "${file}" ]] || continue
    line="$(shasum -a 256 -- "${file}")" || continue
    ! grep -qxF -- "${line}" "${LATE_LINT_DIR}/${LATE_LINT_CLEAN}" \
      2>/dev/null || continue
    late_lint_covers "${line}" || printf '%s\n' "${file}"
  done < <(changed_files)
}

# Prints the process that lints a record: the one whose lint took it into its
# own (`leader`, scripts/on-file-write/lint-in-background.bash), or else its
# own.
# Arguments:
#   The record's folder.
late_lint_process() {
  cat -- "$1/leader" 2>/dev/null || cat -- "$1/pid" 2>/dev/null || true
}

# Succeeds when a record's lint has ended, waiting for it until the deadline
# while the process that lints it lives (late_lint_process). A record whose
# process is gone with no status was stopped: it is removed.
# Arguments:
#   The record's folder, then the deadline in SECONDS.
late_lint_ended() {
  local record="$1" deadline="$2" pid
  while [[ ! -e "${record}/status" ]]; do
    # Read again each time: another lint may take the record meanwhile.
    pid="$(late_lint_process "${record}")"
    if [[ -z "${pid}" ]] || ! kill -0 "${pid}" 2>/dev/null; then
      [[ -e "${record}/status" ]] || rm -rf -- "${record:?}"
      return 1
    fi
    ((SECONDS < deadline)) || return 1
    sleep 1
  done
}

# Prints each ended record's findings while its files are as they were
# linted, and fails when there were any. It removes a record whose files
# changed or whose lint was clean. With "once", as a write's check runs it,
# it skips and then marks the records it already printed, and leaves the
# includers' records to the gate: their findings are in files the builder
# didn't write, and printed on every write after, they filled builders'
# context (2026-12-27). With "strict", as an --only quick run runs it, a
# write's lint still running at the deadline fails it too.
# Arguments:
#   The seconds to wait for lints still running, then optionally "once" or
#   "strict".
late_lint_report() {
  local wait_seconds="$1" once='' strict='' record lines status=0
  case "${2:-}" in
    once) once=1 ;;
    strict) strict=1 ;;
    *) ;;
  esac
  local deadline=$((SECONDS + wait_seconds))
  # Records only: the write lints' lock (WRITE_LINT_LOCK) is a folder here
  # too, which, read as a stale record, had its holder stopped, and the
  # findings of every source it linted lost: a quick run that waited out
  # its time and the next write's check each stopped the running lint, and
  # three of files-app's full gates were refused at findings it had dropped
  # (2026-12-29).
  for record in "${LATE_LINT_DIR}"/{lint,includers}.*/; do
    record="${record%/}"
    [[ -d "${record}" ]] || continue
    [[ -z "${once}" || ! -e "${record}/whole" ]] || continue
    # A lint out of date (late_lint_stale) is never waited for. Its lint
    # is stopped with it: left running with no record, nothing could stop it
    # later, and three such lints ran on beside the gate that would have
    # stopped them (files-app, 2026-12-27).
    if late_lint_stale "${record}"; then
      late_lint_drop "${record}"
      continue
    fi
    # An includers' lint can take many minutes: never waited for (W105).
    if [[ -e "${record}/whole" ]]; then
      if ! late_lint_ended "${record}" 0; then
        [[ ! -d "${record}" ]] \
          || printf 'still linting the other includers of %s: the gate lints them\n' \
            "$(cut -d ' ' -f 3- -- "${record}/files" | paste -sd ' ' -)"
        continue
      fi
    elif ! late_lint_ended "${record}" "${deadline}"; then
      [[ -d "${record}" ]] || continue
      if [[ -n "${strict}" ]]; then
        printf 'still linting %s after %d s: run this again once it ends\n' \
          "$(cut -d ' ' -f 3- -- "${record}/files" | paste -sd ' ' -)" \
          "${wait_seconds}"
        status=1
      else
        printf 'still linting %s: the gate lints it\n' \
          "$(cut -d ' ' -f 3- -- "${record}/files" | paste -sd ' ' -)"
      fi
      continue
    fi
    if [[ ! -s "${record}/findings" ]]; then
      rm -rf -- "${record:?}"
      continue
    fi
    [[ -z "${once}" || ! -e "${record}/reported" ]] || continue
    if [[ -e "${record}/whole" ]]; then
      printf 'clang-tidy of the other includers of %s, written earlier:\n' \
        "$(cut -d ' ' -f 3- -- "${record}/files" | paste -sd ' ' -)"
    else
      printf 'clang-tidy of an earlier write, which its check left running:\n'
    fi
    head -n "${LATE_LINT_LINES}" -- "${record}/findings"
    lines="$(wc -l <"${record}/findings")"
    if ((lines > LATE_LINT_LINES)); then
      printf '... %d more lines in %s/findings\n' \
        "$((lines - LATE_LINT_LINES))" "${record}"
    fi
    [[ -z "${once}" ]] || : >"${record}/reported"
    status=1
  done
  return "${status}"
}

# Sends TERM to a process and to every process under it, the deepest first:
# a shell waiting on a step takes its TERM only once the step ends, and the
# step's own process ends at once.
# Arguments:
#   The process's id.
late_lint_stop_tree() {
  local child
  for child in $(pgrep -P "$1" 2>/dev/null); do
    late_lint_stop_tree "${child}"
  done
  kill "$1" 2>/dev/null || true
}

# Succeeds when a record's lint is out of date: a file written has changed
# since, or a source linted has changed or gone, as when a header's includers
# were edited or moved after the header was written (2026-12-26). A record
# from before `inputs` has none to check.
# Arguments:
#   The record's folder.
late_lint_stale() {
  ! shasum -a 256 --status -c -- "$1/files" 2>/dev/null \
    || { [[ -e "$1/inputs" ]] \
      && ! shasum -a 256 --status -c -- "$1/inputs" 2>/dev/null; }
}

# Drops every write's lint under the checkout's root given that is out of
# date (late_lint_stale), stopping it when it still runs. A builder's edits
# to one file in a row each start a lint, and a write's check no longer
# waits for its own: those of the earlier edits would run on for nothing.
# Arguments:
#   The checkout's root.
late_lint_drop_stale() {
  local record
  for record in "$1/${LATE_LINT_DIR}"/lint.*/; do
    record="${record%/}"
    [[ -d "${record}" ]] || continue
    ! late_lint_stale "${record}" || late_lint_drop "${record}"
  done
}

# Removes a record, first stopping its lint when it still runs, with every
# process under it, so its shell, waiting on none, ends its run, which ends
# its steps in the container. Its pid is trusted only while the record has
# no status and the process is lint-in-background.bash. A record another
# lint took into its own (`leader`) is only removed: that lint goes on for
# the others it took, and skips this one.
# Arguments:
#   The record's folder.
late_lint_drop() {
  local record="$1" pid
  pid="$(cat -- "${record}/pid" 2>/dev/null)" || pid=''
  if [[ -n "${pid}" && ! -e "${record}/status" && ! -e "${record}/leader" ]] \
    && [[ "$(ps -o command= -p "${pid}" 2>/dev/null)" == *lint-in-background.bash* ]]; then
    late_lint_stop_tree "${pid}"
  fi
  rm -rf -- "${record:?}"
}

# Stops the includers' lints (W105) of a checkout and removes their records
# (late_lint_drop): every one, or those of the headers given.
# Globals:
#   LATE_LINT_DIR
# Arguments:
#   The checkout's root, then the headers, as paths from its root, or none
#   for every record.
late_lint_stop_includers() {
  local root="$1" record
  shift
  for record in "${root}/${LATE_LINT_DIR}"/includers.*/; do
    record="${record%/}"
    [[ -d "${record}" ]] || continue
    if (($# > 0)); then
      [[ -f "${record}/files" ]] || continue
      cut -d ' ' -f 3- -- "${record}/files" \
        | grep -qxF -f <(printf '%s\n' "$@") || continue
    fi
    late_lint_drop "${record}"
  done
}

# Stops the lints of earlier writes (lint.*) that linted one of the sources
# given and removes their records (late_lint_drop): a header those sources
# include was written since, so their findings may no longer hold. Their
# own `inputs` hold only the sources, not what the sources include: a test
# written first, red on a member its header did not have yet, kept failing
# the quick checks after the header gained it (files-app, 2026-12-27).
# Globals:
#   LATE_LINT_DIR
# Arguments:
#   The checkout's root, then the sources, as paths from its root.
late_lint_drop_reaching() {
  local root="$1" record
  shift
  (($# > 0)) || return 0
  for record in "${root}/${LATE_LINT_DIR}"/lint.*/; do
    record="${record%/}"
    [[ -f "${record}/sources" ]] || continue
    grep -qxF -f <(printf '%s\n' "$@") -- "${record}/sources" || continue
    late_lint_drop "${record}"
  done
}

# Prints the headers and sources of a checkout's includers' lints that have
# not ended, as "header <path>" and "source <path>" lines, and stops and
# removes them (late_lint_drop), for a new one to lint them all.
# Globals:
#   LATE_LINT_DIR
# Arguments:
#   The checkout's root.
late_lint_take_running() {
  local root="$1" record
  for record in "${root}/${LATE_LINT_DIR}"/includers.*/; do
    record="${record%/}"
    [[ -d "${record}" && ! -e "${record}/status" ]] || continue
    cut -d ' ' -f 3- -- "${record}/files" 2>/dev/null | sed 's/^/header /' \
      || true
    # macOS sed takes "--" for a file: the sources come on stdin.
    sed 's/^/source /' <"${record}/sources" 2>/dev/null || true
    late_lint_drop "${record}"
  done
}

# The file in LATE_LINT_DIR naming the process of the gate's run of every
# check that runs in the checkout, if one does.
readonly LATE_LINT_GATE_FILE='gate'

# Succeeds while a gate's run of every check runs in a checkout: the process
# its gate file names lives and is gate.bash.
# Globals:
#   LATE_LINT_DIR, LATE_LINT_GATE_FILE
# Arguments:
#   The checkout's root.
late_lint_gate_runs() {
  local pid
  pid="$(cat -- "$1/${LATE_LINT_DIR}/${LATE_LINT_GATE_FILE}" 2>/dev/null)" \
    || return 1
  [[ -n "${pid}" ]] \
    && [[ "$(ps -o command= -p "${pid}" 2>/dev/null)" == *gate.bash* ]]
}

# Stops the checkout's includers' lints as a run of every check starts, and
# names the run in the gate file, so a write starts none while it runs: the
# run lints every source they would, and beside it, in the same container,
# they took the memory that sets its jobs. A gate at one job a group lint
# for 77 min, where 18 min was usual, and four started during another gate
# had the kernel kill its test compiles (files-app, 2026-12-27). A gate copy
# names the checkout it copies.
# Globals:
#   VIBES_GATE_CHECKOUT, VIBES_RULES_BITE (optional), ONLY_CHECK,
#   LATE_LINT_DIR, LATE_LINT_GATE_FILE
late_lint_stop_for_gate() {
  [[ -z "${ONLY_CHECK}" && -z "${VIBES_RULES_BITE:-}" ]] || return 0
  local root="${VIBES_GATE_CHECKOUT:-${PWD}}"
  mkdir -p -- "${root}/${LATE_LINT_DIR}" \
    && printf '%s\n' "$$" >"${root}/${LATE_LINT_DIR}/${LATE_LINT_GATE_FILE}" \
    || true
  late_lint_stop_includers "${root}" || true
}

# Reports the findings of every write's lint that ran past its time. An
# --only quick run fails when one still runs at the deadline, naming it.
# Passing then, as it did for a day, it let a builder that read only its
# failures commit, and the commit's c++ lint refused at the same finding up
# to 44 minutes in (files-app, 2026-12-28). It once sat at the deadline
# behind a builder's queued lints (I2a, 2026-12-28), which now run as one
# (scripts/on-file-write/lint-in-background.bash).
# Globals:
#   ONLY_CHECK, LATE_LINT_WAIT_SECONDS
late_lint() {
  if [[ "${ONLY_CHECK:-}" == quick ]]; then
    late_lint_report "${LATE_LINT_WAIT_SECONDS}" strict
  else
    late_lint_report "${LATE_LINT_WAIT_SECONDS}"
  fi
}

# Checks the late lints' findings, on the host, beside the other checks.
check_late_lint() {
  host_check 'late c++ lint' late_lint
}

# Lints, in an --only quick run, the C++ files the change touches that no
# lint has seen as they are now (late_lint_unlinted): a source itself, and a
# header through one includer (cxx_lint_through), as a write's lint would
# have. Nothing unlinted, as when every change came by a write, it runs no
# container. A run of every check lints them as c++ lint.
# Globals:
#   ONLY_CHECK
check_unlinted_lint() {
  [[ "${ONLY_CHECK}" == quick ]] && runs_check 'unlinted c++ lint' || return 0
  local file files=() sources=() includers=()
  mapfile -t files < <(late_lint_unlinted)
  ((${#files[@]} > 0)) || return 0
  for file in "${files[@]}"; do
    case "${file}" in
      *.cc) sources+=("${file}") ;;
      *)
        mapfile -t includers < <(cxx_header_includers "${file}")
        ((${#includers[@]} == 0)) \
          || sources+=("$(cxx_lint_through "${file}" "${includers[@]}")")
        ;;
    esac
  done
  mapfile -t sources < <(cxx_host_only "${sources[@]}")
  ((${#sources[@]} > 0)) || return 0
  check 'unlinted c++ lint' unlinted_lint "${files[@]}" -- "${sources[@]}"
}

# Lints the sources given after "--" as check_unlinted_lint does, keeping
# those it refuses for the next quick runs (lint_note_refused), and marks
# the files given before it clean as they are now when it finds nothing.
# Arguments:
#   The files no lint had seen, "--", then the sources to lint.
unlinted_lint() {
  local files=()
  while (($# > 0)) && [[ "$1" != -- ]]; do
    files+=("$1")
    shift
  done
  shift
  # shellcheck disable=SC2034 # cxx_lint_files and lint_note_refused read them.
  local TIDY_OWNER='' LINT_NOTES_REFUSED=1
  printf 'unlinted c++ lint: %s\n' \
    "no lint has seen these as they are now: ${files[*]}"
  cxx_lint_files "$@" || return 1
  shasum -a 256 -- "${files[@]}" | late_lint_mark_clean
}
