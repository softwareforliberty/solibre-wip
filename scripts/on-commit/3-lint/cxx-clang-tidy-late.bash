# shellcheck shell=bash
#
# Task: reports the findings of a write's clang-tidy that ran past its time
#
# scripts/on-file-write/check-one-file.bash gives a write's clang-tidy
# TIDY_ON_WRITE_SECONDS. A lint that runs longer, as a header's through a
# large source does, goes on in the background
# (scripts/on-file-write/lint-in-background.bash) and keeps its findings in a
# record under LATE_LINT_DIR, with each written file's hash. Before, they
# were lost, and the gate found them minutes into c++ lint (W103: two
# refusals in a day). This check prints a record's findings while every file
# it names is as it was linted, and drops a record once one has changed. It
# waits for a lint still running, as the gate would run the same lint. A
# header's other includers, linted in the background too (W105), are
# reported the same way, but never waited for.
#
# When:    on every commit, and in --all, --static and --only quick runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash, scripts/on-file-write/check-one-file.bash.
#
# Guides: languages/BASH
# Gate check: late c++ lint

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

# Succeeds when a record's lint has ended, waiting for it until the deadline
# while its process lives. A record whose process is gone with no status was
# stopped: it is removed.
# Arguments:
#   The record's folder, then the deadline in SECONDS.
late_lint_ended() {
  local record="$1" deadline="$2" pid
  pid="$(cat -- "${record}/pid" 2>/dev/null)" || pid=''
  while [[ ! -e "${record}/status" ]]; do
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
# changed or whose lint was clean. With "once", it skips and then marks the
# records it already printed, as a write's check does.
# Arguments:
#   The seconds to wait for lints still running, then optionally "once".
late_lint_report() {
  local wait_seconds="$1" once="${2:-}" record lines status=0
  local deadline=$((SECONDS + wait_seconds))
  for record in "${LATE_LINT_DIR}"/*/; do
    record="${record%/}"
    [[ -d "${record}" ]] || continue
    # A lint of a file written again since is out of date: never waited for.
    # So is one whose sources linted changed or went since, as when a
    # header's includers were edited or moved after the header was written
    # (2026-12-26). A record from before `inputs` has none to check.
    if ! shasum -a 256 --status -c -- "${record}/files" 2>/dev/null \
      || { [[ -e "${record}/inputs" ]] \
        && ! shasum -a 256 --status -c -- "${record}/inputs" 2>/dev/null; }; then
      rm -rf -- "${record:?}"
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
      [[ ! -d "${record}" ]] \
        || printf 'still linting %s: the gate lints it\n' \
          "$(cut -d ' ' -f 3- -- "${record}/files" | paste -sd ' ' -)"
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
      printf 'clang-tidy of an earlier write, which ran past %s s:\n' \
        "${TIDY_ON_WRITE_SECONDS:-50}"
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

# Reports the findings of every write's lint that ran past its time.
late_lint() {
  late_lint_report "${LATE_LINT_WAIT_SECONDS}"
}

# Checks the late lints' findings, on the host, beside the other checks.
check_late_lint() {
  host_check 'late c++ lint' late_lint
}
