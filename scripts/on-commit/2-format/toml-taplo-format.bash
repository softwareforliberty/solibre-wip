# shellcheck shell=bash
#
# Task: checks the TOML files' format with taplo
#
# taplo over the TOML files, to .taplo.toml.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: toml format
# Gate check: toml lint

# The files this check reads besides the gate's own: the TOML files and taplo's
# config. The lint reads the same.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly TOML_INPUTS=('*.toml' '.taplo.toml')

# Checks the TOML files' format.
check_toml_format() {
  (($# > 0)) || return 0
  on_change 'toml format' check TOML_INPUTS -- \
    dev taplo fmt --check "$@"
}
