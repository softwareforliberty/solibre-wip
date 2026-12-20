# shellcheck shell=bash
#
# Task: lints the Makefile with checkmake
#
# checkmake over the Makefile, to checkmake.ini.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: make lint

# The files this check reads besides the gate's own: the Makefile and
# checkmake's config.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly MAKE_LINT_INPUTS=('Makefile' 'checkmake.ini')

# Lints the Makefile.
check_make_lint() {
  on_change 'make lint' check MAKE_LINT_INPUTS -- dev checkmake Makefile
}
