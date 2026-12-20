# shellcheck shell=bash
#
# Task: lints the Python files with ruff
#
# ruff check over the Python files, to pyproject.toml; it reads what the format
# check reads (PYTHON_INPUTS).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: python lint

# Lints the Python files.
check_python_lint() {
  (($# > 0)) || return 0
  on_change 'python lint' check PYTHON_INPUTS -- \
    dev "${VENV}/ruff" check --no-cache "$@"
}
