# shellcheck shell=bash
#
# Task: scans the changed files with the project's opengrep rules
#
# opengrep over the change's files, or the whole tree, with the rules in
# .opengrep/, which cover shell, C, C++, Dockerfiles, Python and YAML.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: opengrep

# The files of every language the rules cover.
readonly OPENGREP_SOURCES=(':shell' '*.c' '*.h' '*.cc' '*Dockerfile' '*.py'
  '*.yaml' '*.yml')

# The files this check reads besides the gate's own: its rules and the files of
# every language they cover.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly OPENGREP_INPUTS=('.opengrep/*' "${OPENGREP_SOURCES[@]}")

# Scans with the project's rules: the whole tree in a full run, or when the
# change touches the rules, this file or the gate's machinery; else only the
# files of the change, as each rule reads one file at a time. What git
# ignores is left out: the vendor sources, the pinned releases no check of
# ours reads; build/; and the copies of the tree that vibes and agent
# sessions keep in .vibes/ and .claude/worktrees/, whose findings are not
# this tree's (W92).
check_opengrep() {
  local -a targets=(.)
  if ! change_touches '.opengrep/*' "${GATE_INPUTS[@]}" \
    scripts/on-commit/3-lint/opengrep.bash; then
    mapfile -t targets < <(changed_matching "${OPENGREP_SOURCES[@]}")
  fi
  # A change of deleted files only has none left to scan.
  ((${#targets[@]} > 0)) || targets=(.)
  on_change 'opengrep' check OPENGREP_INPUTS -- \
    dev opengrep scan --config .opengrep/ --error --quiet \
    --exclude 'vendor/*/*/src' --exclude build --exclude .vibes \
    --exclude .claude/worktrees "${targets[@]}"
}
