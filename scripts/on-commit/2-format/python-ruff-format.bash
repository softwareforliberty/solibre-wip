# shellcheck shell=bash
#
# Task: checks the Python files' format with ruff
#
# ruff format over the Python files, to pyproject.toml.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: python format
# Gate check: python lint
# Gate check: python types

# The files this check reads besides the gate's own: the Python files and
# pyproject.toml, which holds ruff's and mypy's settings. The lint and the type
# check read the same.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly PYTHON_INPUTS=('*.py' 'pyproject.toml')

# Checks the Python files' format.
check_python_format() {
  (($# > 0)) || return 0
  on_change 'python format' check PYTHON_INPUTS -- \
    dev "${VENV}/ruff" format --no-cache --check "$@"
}
