# shellcheck shell=bash
#
# Task: checks the shell files' format with shfmt, and starts their lint
#
# The shell files, as shfmt finds them by name or #! line, and the Bash bundle's
# profile: their format, then ShellCheck over them in the background
# (3-lint/shell-shellcheck.bash).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: shell format
# Gate check: shell lint
# Gate check: shell files

# The files this check reads besides the gate's own: the shell files, the Bash
# profile, which has no #! line, and the settings of shfmt and ShellCheck.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly SHELL_INPUTS=(':shell' 'src/commands/org.gnu.bash/profile'
  '.editorconfig' '.shellcheckrc')

# Lists the shell files, checks their format and starts their lint, when either
# check runs and the change touches their inputs. shfmt with no files reads
# standard input, so a failed listing skips both.
# Globals:
#   failed, ONLY_RAN (set)
check_shell_files() {
  { wants 'shell format' || wants 'shell lint'; } || return 0
  ! skipped_for_docs 'shell format' || return 0
  if ! change_touches "${SHELL_INPUTS[@]}" "${GATE_INPUTS[@]}"; then
    printf 'skipped: shell format, shell lint: %s\n' \
      'the change touches none of their inputs'
    return 0
  fi
  open_run
  local shell_files=() lint_files=()
  if shell_files_listed "$@"; then
    check 'shell format' dev shfmt -d "${shell_files[@]}"
    mapfile -t lint_files < <(shell_lint_files "${shell_files[@]}")
    # ShellCheck takes a minute or more on the gate's scripts alone.
    background 'shell lint' shell_lint "${lint_files[@]}"
  else
    # The shell checks were named, and failed with their listing.
    ONLY_RAN="${ONLY_CHECK:+1}"
    failed+=('shell files')
  fi
}
