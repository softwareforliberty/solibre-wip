# shellcheck shell=bash
#
# Task: checks the Python files' types with mypy
#
# mypy, strictly, over the Python files; it reads what the format check reads
# (PYTHON_INPUTS).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# Checks the Python files' types.
check_python_types() {
  (($# > 0)) || return 0
  on_change 'python types' check PYTHON_INPUTS -- \
    dev "${VENV}/mypy" --strict --cache-dir=/dev/null "$@"
}
