# Covers: two-instances R9, R10
#
# The Makefile's `_seed` target, which the shared instance runs to build a seed
# tree: it names everything `make build` and `scripts/check --all` build
# before they run a test, so a checkout seeded from it builds nothing more.
# The text of the Makefile is read, as the host's Make can't parse the part
# that runs in the container.

setup() {
  makefile="${BATS_TEST_DIRNAME}/../../Makefile"
  # The rule's prerequisites, its continuation lines joined: the words between
  # `_seed:` and the end of the rule's first lines, order-only ones after `|`.
  rule="$(awk '
    /^    _seed:/ { on = 1 }
    on { line = $0; sub(/^    _seed:/, "", line); sub(/\\$/, "", line); printf "%s ", line }
    on && !/\\$/ { exit }
  ' "${makefile}")"
}

# Covers: two-instances R9
@test "_seed is a target of the container's section, and is not a file" {
  [[ -n "${rule}" ]]
  grep -qE '^    \.PHONY: _seed$' "${makefile}"
}

# Covers: two-instances R9, R10
@test "_seed builds what make build builds, and the gate's prerequisites: the native libraries, headers and generated sources" {
  for word in _compile _libcxx-native _harfbuzz-native _unicode-native \
    _headers _protogen _compile-fail _step-imports; do
    [[ " ${rule} " == *" ${word} "* ]]
  done
}

# Covers: two-instances R10
@test "_seed builds the gate's test programs in the folder every checkout's gate uses" {
  [[ " ${rule} " == *" _c-test-programs "* ]]
  grep -qE '^    TEST_OBJ +\?= \$\(OBJ\)/tests/gate$' "${makefile}"
}

# Covers: two-instances R10
@test "_seed prepares the test folder as the gate's test target does" {
  # shellcheck disable=SC2016 # The Makefile's own text.
  [[ "${rule}" == *'| _prune-tests _references $(TEST_OBJ)/test-data.sum'* ]]
}

# Covers: two-instances R9
@test "_seed is defined once" {
  [[ "$(grep -cE '^ +_seed:' "${makefile}")" -eq 1 ]]
}
