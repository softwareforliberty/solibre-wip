# shellcheck shell=bash
#
# Task: checks the C, C++ and Python complexity with lizard
#
# lizard over the sources under src/, but for their tests, and over the tools,
# against the audit's limits.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: c complexity
# Gate check: python complexity

# The files this check reads besides the gate's own: the C and C++ sources under
# src/.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly C_COMPLEXITY_INPUTS=('src/*.c' 'src/*.h' 'src/*.cc')

# Starts the C and C++ complexity check in the background.
check_c_complexity() {
  on_change 'c complexity' background C_COMPLEXITY_INPUTS -- \
    dev lizard -l cpp -C 10 -L 60 -w src -x 'src/*/*/tests/*'
}

# The files this check reads besides the gate's own: the tools' Python sources.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly PYTHON_COMPLEXITY_INPUTS=('tools/*.py')

# Starts the Python complexity check in the background.
check_python_complexity() {
  on_change 'python complexity' background PYTHON_COMPLEXITY_INPUTS -- \
    dev lizard -l python -C 10 -L 60 -w tools
}
