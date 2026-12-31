# shellcheck shell=bash
#
# Task: reads the gate's mode and says which checks a run runs
#
# The gate's modes (commit, --all, --static) and --only <name>, and the
# questions each check asks of them: whether it runs, whether the change is
# only documents, whether the unit tests run.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# The checks `--only quick` runs, with every boundary rule (host_check): those
# that take seconds, each over the change as the commit's gate runs it, so an
# agent that may not run --static, as vibes' builder may not, finds what they
# find before it commits rather than minutes into the gate (W91). `api docs`
# builds the API pages only when a public header or a Doxyfile changed, in a
# second or so; it refused three of one vibe's commits in a day (W103).
# `opengrep` scans the change's files in 1 to 3 s; it refused a commit that
# --only quick had passed (W107). The static analyses take 2 to 19 s with
# cppcheck's build folder; cppcheck's unusedFunction alone refused three of
# one vibe's commits in a day, each after minutes of C++ lint (2026-12-27).
# The Python lint and dead code checks take a second; dead code refused a
# commit --only quick had passed (2026-12-28). `refused c++ lint` lints only
# the sources the gate's lint refused (check_refused_lint), and `unlinted c++
# lint` those changed that no lint has seen as they are now
# (check_unlinted_lint): none most runs.
readonly QUICK_CHECKS=('breaches apply' 'duplication' 'c complexity'
  'python complexity' 'c format' 'c++ format' 'shell format' 'python format'
  'python lint' 'python dead code' 'toml format' 'dockerfile format'
  'make lint' 'yaml lint' 'toml lint' 'step imports' 'sandbox imports'
  'api docs' 'opengrep' 'c static analysis' 'c++ static analysis'
  'refused c++ lint' 'unlinted c++ lint')

# The quick checks that `--only quick` starts in the background, beside the
# others, rather than one after another: those that only read the tree, each
# in a step of its own, and build nothing, so none waits on or changes what
# another reads. The checks that run make (step imports, sandbox imports, api
# docs, make lint) stay in turn. Run in turn, a quick run took 35 s where its
# slowest check took 12 s (files-app, 77 runs, 2026-12-29).
readonly QUICK_IN_BACKGROUND=('c format' 'c++ format' 'shell format'
  'python format' 'python lint' 'toml format' 'dockerfile format' 'yaml lint'
  'toml lint' 'opengrep' 'c static analysis' 'c++ static analysis')

# Sets the run's mode and the check named from the arguments, or prints the
# usage and fails with status 2. The forms are none, --all, --static,
# --only <name>, and --all and --only <name> in either order (R5): --only
# keeps the mode it was given with.
# Globals:
#   GATE_MODE, ONLY_CHECK, ONLY_RAN (set)
read_mode() {
  GATE_MODE=commit
  ONLY_CHECK=''
  ONLY_RAN=''
  case "$#:${1:-}" in
    0:) ;;
    1:--all) GATE_MODE=all ;;
    1:--static) GATE_MODE=static ;;
    2:--only) read_only_name "$2" || return ;;
    3:--only)
      [[ "$3" == --all ]] || {
        read_mode_usage
        return
      }
      read_only_name "$2" || return
      GATE_MODE=all
      ;;
    3:--all)
      [[ "$2" == --only ]] || {
        read_mode_usage
        return
      }
      read_only_name "$3" || return
      GATE_MODE=all
      ;;
    *)
      read_mode_usage
      return
      ;;
  esac
}

# Sets the check --only names, or prints the usage and fails when the name is
# empty or is one of the options.
# Arguments:
#   The name.
# Globals:
#   ONLY_CHECK (set)
read_only_name() {
  if [[ -z "$1" || "$1" == --all || "$1" == --static || "$1" == --only ]]; then
    read_mode_usage
    return
  fi
  ONLY_CHECK="$1"
}

# Prints the usage and fails with status 2.
read_mode_usage() {
  printf 'usage: scripts/on-commit/gate.bash [--all | --static | [--all] --only <name>]\n' >&2
  script_log_reason 'the arguments do not match the usage'
  return 2
}

# Succeeds when no --only was given or it names the check, or it is
# `--only quick` and the check is one of QUICK_CHECKS or a boundary rule: the
# guard of the work only that check needs. It marks nothing as run.
# Globals:
#   ONLY_CHECK, QUICK_CHECKS
# Arguments:
#   The check's name, then "rule" for a boundary rule.
wants() {
  [[ -n "${ONLY_CHECK}" && "$1" != "${ONLY_CHECK}" ]] || return 0
  [[ "${ONLY_CHECK}" == quick ]] || return 1
  is_quick "$@"
}

# Succeeds when `--only quick` runs the check: one of QUICK_CHECKS or a
# boundary rule.
# Globals:
#   QUICK_CHECKS
# Arguments:
#   wants'.
is_quick() {
  local name
  [[ "${2:-}" != rule ]] || return 0
  for name in "${QUICK_CHECKS[@]}"; do
    [[ "$1" != "${name}" ]] || return 0
  done
  return 1
}

# Set to 1 by note_quick_passed when `--only quick` has just passed on the
# tree this commit's run checks.
QUICK_PASSED=''

# Notes whether vibes' quick run passed this very tree: when every heavy slot
# was taken, vibes ran `--only quick` first and, on a pass, names the tree it
# checked (git write-tree of what is staged) in VIBES_GATE_QUICK_PASSED
# (vibes 0.18.0). A commit's run then skips those checks rather than run
# them again, about 50 s. Only a commit's run with no --only skips them:
# --all and --static check more than the change.
# So does one the agent ran itself, as CLAUDE.md has it do before every
# commit: an `--only quick` that passes records the HEAD it ran on and the
# tree of every file it saw (record_quick_pass), and a commit's run on the
# same HEAD whose files are that tree skips them as well. So does an
# `--only quick` run on the files of a tree that passed: vibes' light gate
# (gate-light, vibes 0.21.0) runs right after the builder's own quick run.
# The tree compared is every file the run sees, staged or not, so a change
# no quick run saw never skips them. A rules-bite proof never does: its
# copy holds the breach unstaged, and the checks must run to catch it (a
# full gate in one took the checkout's quick pass and missed
# library-reach-undo, 2026-12-29).
# Globals:
#   VIBES_GATE_QUICK_PASSED, VIBES_GATE_CHECKOUT (optional), GATE_MODE,
#   ONLY_CHECK, QUICK_PASSED (set), VIBES_RULES_BITE (optional)
note_quick_passed() {
  QUICK_PASSED=''
  [[ -z "${VIBES_RULES_BITE:-}" ]] || return 0
  [[ "${GATE_MODE}" == commit &&
    (-z "${ONLY_CHECK}" || "${ONLY_CHECK}" == quick) ]] || return 0
  local tree who
  tree="$(seen_tree)" || return 0
  if [[ -n "${VIBES_GATE_QUICK_PASSED:-}" &&
    "${tree}" == "${VIBES_GATE_QUICK_PASSED}" ]]; then
    who="vibes' quick run"
  elif [[ "$(cat -- "${VIBES_GATE_CHECKOUT:-.}/${QUICK_PASS_FILE}" \
    2>/dev/null)" == "$(git rev-parse HEAD 2>/dev/null) ${tree}" ]]; then
    who='--only quick'
  else
    return 0
  fi
  QUICK_PASSED=1
  printf '%s\n' "${who} passed this tree: its checks and the" \
    'boundary rules are skipped.'
}

# The file, in the checkout's build tree, of the last `--only quick` that
# passed: the HEAD it ran on, and the tree of every file it saw.
readonly QUICK_PASS_FILE='build/quick-passed'

# Prints the tree of every file in the checkout, tracked or not, but the
# ignored ones, as git would write it were they all staged; the index is
# left as it is.
seen_tree() {
  local index status=0
  index="$(mktemp)" || return
  cp -- "$(git rev-parse --git-path index)" "${index}" 2>/dev/null || true
  GIT_INDEX_FILE="${index}" git add -A >/dev/null 2>&1 \
    && GIT_INDEX_FILE="${index}" git write-tree || status=$?
  rm -f -- "${index}"
  return "${status}"
}

# Notes, for record_quick_pass, the HEAD and the tree an `--only quick` run
# outside a gate copy starts on.
# Globals:
#   ONLY_CHECK, VIBES_GATE_CHECKOUT (optional), QUICK_START (set)
note_quick_start() {
  QUICK_START=''
  [[ "${ONLY_CHECK}" == quick && -z "${VIBES_GATE_CHECKOUT:-}" ]] || return 0
  QUICK_START="$(git rev-parse HEAD) $(seen_tree)" || QUICK_START=''
}

# Records an `--only quick` run that passed, when the checkout's files and
# HEAD were the same at its end as at its start (note_quick_start).
# Globals:
#   QUICK_START
# Arguments:
#   How many of the run's checks failed.
record_quick_pass() {
  [[ -n "${QUICK_START}" && "$1" == 0 ]] || return 0
  [[ "$(git rev-parse HEAD) $(seen_tree)" == "${QUICK_START}" ]] || return 0
  mkdir -p -- "${QUICK_PASS_FILE%/*}" \
    && printf '%s\n' "${QUICK_START}" >"${QUICK_PASS_FILE}" || true
}

# Set by note_quick_start for an `--only quick` run: its HEAD and tree.
QUICK_START=''

# Succeeds when an `--only quick` run starts the check named in the
# background (QUICK_IN_BACKGROUND).
# Globals:
#   ONLY_CHECK
# Arguments:
#   The check's name.
quick_in_background() {
  [[ "${ONLY_CHECK}" == quick ]] || return 1
  local name
  for name in "${QUICK_IN_BACKGROUND[@]}"; do
    [[ "${name}" != "$1" ]] || return 0
  done
  return 1
}

# Succeeds when this run runs the check named: every check does, or with
# --only the one named, or those of `--only quick`, which are then recorded
# as run. A check vibes' quick run has just passed on this tree does not run
# (note_quick_passed).
# Globals:
#   ONLY_CHECK, ONLY_RAN (set), QUICK_PASSED
# Arguments:
#   wants'.
runs_check() {
  wants "$@" || return 1
  if [[ -n "${QUICK_PASSED}" ]] && is_quick "$@"; then
    [[ "${2:-}" == rule ]] \
      || printf 'skipped: %s: a quick run passed this tree\n' "$1"
    [[ -z "${ONLY_CHECK}" ]] || ONLY_RAN=1
    return 1
  fi
  [[ -z "${ONLY_CHECK}" ]] || ONLY_RAN=1
}

# With --only, fails with status 2 when no check had the name, which tells
# vibes' rules-bite to run every check instead (R8).
# Globals:
#   ONLY_CHECK, ONLY_RAN
only_check_ran() {
  if [[ -n "${ONLY_CHECK}" && -z "${ONLY_RAN}" ]]; then
    printf 'no check named %s\n' "${ONLY_CHECK}" >&2
    return 2
  fi
}

# Succeeds when a commit or --static run changes or deletes Markdown files,
# or the Claude Code settings in .claude/, and nothing else, as vibes' gate
# does for a commit of documents, which it checks with --static. Markdown in a
# tests/ folder may be test data, so it counts as code. Of the checks, only
# the secrets scan and the host checks, the boundary rules among them, read
# these files; the container checks' tools, opengrep's rules, jscpd's formats,
# the build and the tests' inputs leave them out.
# Globals:
#   GATE_MODE
docs_only() {
  local file found='' other=''
  [[ "${GATE_MODE}" != all ]] || return 1
  # Reads the whole list, as leaving it at the first other file broke the
  # pipe of changed_files, which then printed a write error in the gate.
  while IFS= read -r file; do
    [[ ("${file}" == *.md && "/${file}" != */tests/*) ||
      "${file}" == .claude/* ]] || other=1
    found=1
  done < <(
    changed_files
    deleted_files
  )
  [[ -n "${found}" && -z "${other}" ]]
}

# Succeeds when a docs-only commit run leaves out the boundary rule given as
# its command: a rule of check-lines.sh over files of which none changed. A
# line rule finds only lines in its files, so it finds nothing new where the
# change left them alone, and a deleted file takes lines away; every rule ran
# for commits of Markdown alone, 18 to 34 s of a light gate (2026-12-30).
# A rule over a changed file, the old-names scan of a document among them,
# and any other host check still run. Arguments: the rule's command.
# Globals:
#   DOCS_ONLY
rule_reads_no_change() {
  local file rule_file
  [[ -n "${DOCS_ONLY}" &&
    "$1" == scripts/on-commit/1-rules/lib/check-lines.sh ]] || return 1
  shift 2
  while IFS= read -r file; do
    [[ -n "${file}" ]] || continue
    for rule_file in "$@"; do
      [[ "${rule_file}" != "${file}" ]] || return 1
    done
  done < <(changed_files)
}

# Succeeds when a docs-only commit run leaves out the check named: every
# container check but the secrets scan, unless --only names it.
# Globals:
#   DOCS_ONLY, ONLY_CHECK
skipped_for_docs() {
  [[ -n "${DOCS_ONLY}" && -z "${ONLY_CHECK}" && "$1" != secrets ]]
}

# Succeeds when this run runs the unit test programs: every run but a
# --static one (gate-speed-2 R2).
runs_unit_tests() {
  [[ "${GATE_MODE}" != static ]]
}
