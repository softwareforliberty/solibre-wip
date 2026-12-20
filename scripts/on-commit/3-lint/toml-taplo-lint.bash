# shellcheck shell=bash
#
# Task: lints the TOML files with taplo
#
# taplo lint over the TOML files; it reads what the format check reads
# (TOML_INPUTS).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: toml lint

# Lints the TOML files.
check_toml_lint() {
  (($# > 0)) || return 0
  on_change 'toml lint' check TOML_INPUTS -- dev taplo lint "$@"
}
