# shellcheck shell=bash
#
# Task: finds dead Python code with vulture
#
# vulture over the Python sources its settings in pyproject.toml name.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: python dead code

# The files this check reads besides the gate's own: the Python sources and
# pyproject.toml, which holds its settings.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly PYTHON_DEAD_CODE_INPUTS=('*.py' 'pyproject.toml')

# Starts the dead Python code check in the background.
check_python_dead_code() {
  on_change 'python dead code' background PYTHON_DEAD_CODE_INPUTS -- \
    dev "${VENV}/vulture"
}
