# shellcheck shell=bash
#
# Task: checks that no test names a file the test data sum leaves out
#
# The Makefile's _check-test-reads: no test source names a file the test
# data sum leaves out, such as a bundle's manifest.kdl, since a test reading
# one would not run again when it changes. The tests' own build checks it
# too; this runs it alone, in seconds, so the rule's breach is proved without
# a run of every test (W86).
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: test data reads

# The files this check reads besides the gate's own: the test sources and the
# Makefile, which holds the list it checks against.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly TEST_READS_INPUTS=('src/*' 'tests/*' 'Makefile')

# Checks no test names a file the test data sum leaves out.
check_test_data_reads() {
  on_change 'test data reads' check TEST_READS_INPUTS -- \
    dev make -s _check-test-reads
}
