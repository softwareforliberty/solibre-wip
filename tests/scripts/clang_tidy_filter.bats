# clang-tidy reports the headers of every C++ bundle and of no other code:
# not the C bundles' (init, sandbox), not the vendored libraries' nor the
# system's. The filter names the two C bundles it leaves out rather than the
# C++ bundles it keeps, so a new bundle needs no change to it, and a change
# to .clang-tidy, which clang-tidy's cache keys on, empties the cache only
# when a check changes. clang-tidy matches it as POSIX extended syntax, as
# grep -E does (gate-speed-2 research/regex-validity.md).

bats_require_minimum_version 1.5.0

setup() {
  filter="$(sed -n 's/^HeaderFilterRegex: //p' .clang-tidy)"
}

# Succeeds when clang-tidy would report the header at the path given.
reported() {
  printf '%s\n' "$1" | LC_ALL=C grep -qE -- "${filter}"
}

@test "every C++ bundle's headers, in src and tests, are reported" {
  local bundle
  for bundle in src/org.solibre.* tests/org.solibre.*; do
    case "${bundle##*.}" in
      init | sandbox) continue ;;
      *) ;;
    esac
    reported "/os/${bundle}/core/a.h"
  done
}

@test "the C bundles' headers are not reported" {
  run ! reported /os/src/org.solibre.init/core/a.h
  run ! reported /os/src/org.solibre.sandbox/sandbox.h
  run ! reported /os/src/org.solibre.sandbox/core/filter.h
  run ! reported /os/tests/org.solibre.init/fakes/a.h
}

@test "a new bundle's headers are reported, whatever its name begins with" {
  local name
  for name in text-editor s sa sandboxes sandbox2 i in ini initial inits x; do
    reported "/os/src/org.solibre.${name}/core/a.h"
  done
}

@test "vendored and system headers are not reported" {
  run ! reported /os/vendor/libraries/org.freetype/src/include/ft2build.h
  run ! reported /usr/include/stdio.h
  run ! reported /os/tests/support/cxx/a.h
  run ! reported /os/src/org.solibre./a.h
}
