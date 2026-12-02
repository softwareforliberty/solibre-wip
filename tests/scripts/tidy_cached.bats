# Covers: gate-speed R2

# clang-tidy's cache: a source is analysed again only when something its
# result depends on changed, and only a clean result is remembered. Stand-ins
# for clang-tidy and the compiler record each analysis and read what they're
# given from files, so a test can change one input at a time.

setup() {
  repo="${PWD}"
  work="${BATS_TEST_TMPDIR}"
  mkdir -p "${work}/bin"
  export TIDY_CACHE="${work}/cache"
  export CLANG_TIDY="${work}/bin/clang-tidy"
  export CLANG_CXX="${work}/bin/clang++"
  # The "preprocessed source" is the source and the header it names, each
  # after a line marker, as a real preprocessor writes them.
  cat >"${CLANG_CXX}" <<EOF
#!/bin/sh
echo "\$*" >>"${work}/preprocessed"
for a in "\$@"; do last="\$a"; done
header="\$(dirname "\$last")/header.h"
printf '# 1 "%s"\\n' "\$last"
cat "\$last"
printf '# 1 "<built-in>" 1\\n# 1 "%s" 1\\n' "\$header"
cat "\$header"
EOF
  # clang-tidy: --version and --dump-config read files; an analysis is
  # recorded, and prints the source's finding, if it has one.
  cat >"${CLANG_TIDY}" <<EOF
#!/bin/sh
case "\$1" in
  --version) cat "${work}/version" ;;
  --dump-config) cat "${work}/config" ;;
  --quiet)
    echo "\$2" >>"${work}/analysed"
    echo "12 warnings generated." >&2
    if grep -q FINDING "\$2"; then echo "\$2:1:1: error: a finding"; exit 1; fi
    ;;
esac
EOF
  chmod +x "${CLANG_TIDY}" "${CLANG_CXX}"
  echo 'clang-tidy 18' >"${work}/version"
  echo 'Checks: "*"' >"${work}/config"
  echo 'int a;' >"${work}/a.cc"
  echo '#define A 1' >"${work}/header.h"
}

tidy() {
  sh "${repo}/scripts/tidy-cached.sh" "${work}/a.cc" -I. "$@"
}

preprocessings() {
  if [[ -f "${work}/preprocessed" ]]; then wc -l <"${work}/preprocessed"; else echo 0; fi
}

analyses() {
  if [[ -f "${work}/analysed" ]]; then wc -l <"${work}/analysed"; else echo 0; fi
}

@test "a clean source is analysed once, then remembered" {
  tidy
  tidy
  [[ "$(analyses)" -eq 1 ]]
}

@test "the key keeps the comments, so a NOLINT taken out is analysed again" {
  tidy
  grep -q -e '^-E -CC ' "${work}/preprocessed"
}

@test "a clean source whose files are unchanged isn't preprocessed again" {
  tidy
  tidy
  tidy
  [[ "$(preprocessings)" -eq 1 ]]
  [[ "$(analyses)" -eq 1 ]]
}

@test "a header touched but unchanged is preprocessed again, not analysed" {
  tidy
  touch -d '+1 minute' "${work}/header.h"
  tidy
  [[ "$(preprocessings)" -eq 2 ]]
  [[ "$(analyses)" -eq 1 ]]
  tidy
  [[ "$(preprocessings)" -eq 2 ]]
}

@test "a file the source came from that's gone is preprocessed again" {
  echo '#define C 3' >"${work}/other.h"
  tidy
  stat -c '%s %.9Y %n' "${work}/other.h" >>"${TIDY_CACHE}/files/$(ls "${TIDY_CACHE}/files")"
  rm "${work}/other.h"
  tidy
  [[ "$(preprocessings)" -eq 2 ]]
}

@test "a change to the source is analysed again" {
  tidy
  echo 'int b;' >>"${work}/a.cc"
  tidy
  [[ "$(analyses)" -eq 2 ]]
}

@test "a change to a header it includes is analysed again" {
  tidy
  echo '#define B 2' >>"${work}/header.h"
  tidy
  [[ "$(analyses)" -eq 2 ]]
}

@test "a change to the arguments is analysed again" {
  tidy
  tidy -DOTHER
  [[ "$(analyses)" -eq 2 ]]
}

@test "a change to a --config file's contents is analysed again" {
  echo '-Wall' >"${work}/native.cfg"
  tidy "--config=${work}/native.cfg"
  echo '-Wextra' >"${work}/native.cfg"
  tidy "--config=${work}/native.cfg"
  [[ "$(analyses)" -eq 2 ]]
}

@test "a change to clang-tidy's version or configuration is analysed again" {
  tidy
  echo 'clang-tidy 19' >"${work}/version"
  tidy
  echo 'Checks: "-*"' >"${work}/config"
  tidy
  [[ "$(analyses)" -eq 3 ]]
}

@test "a source with a finding fails, and is analysed every time" {
  echo 'FINDING' >>"${work}/a.cc"
  run tidy
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'error: a finding'* ]]
  run tidy
  [[ "${status}" -eq 1 ]]
  [[ "$(analyses)" -eq 2 ]]
}

@test "without a cache folder every source is analysed, and none remembered" {
  unset TIDY_CACHE
  tidy
  tidy
  [[ "$(analyses)" -eq 2 ]]
}

@test "TIDY_READ=0 analyses again but still remembers the clean result" {
  tidy
  TIDY_READ=0 tidy
  [[ "$(analyses)" -eq 2 ]]
  tidy
  [[ "$(analyses)" -eq 2 ]]
}

# Prints the one key the cache holds, a file at its top.
the_key() {
  find "${TIDY_CACHE}" -maxdepth 1 -type f -exec basename {} \;
}

# Covers: shared-tidy-cache R2
@test "with a running list, each clean source adds its key, however it was found clean" {
  # shellcheck disable=SC2030 # This test's own list.
  export TIDY_USED="${work}/used"

  tidy
  [[ "$(<"${TIDY_USED}")" == "$(the_key)" ]]
  # From its record, without preprocessing.
  tidy
  # From its key, preprocessed again.
  touch "${work}/header.h"
  tidy

  [[ "$(sort -u "${TIDY_USED}")" == "$(the_key)" ]]
  [[ "$(wc -l <"${TIDY_USED}")" -eq 3 ]]
}

# Covers: shared-tidy-cache R2
@test "a source with a finding adds no key to the running list" {
  # shellcheck disable=SC2031 # This test's own list.
  export TIDY_USED="${work}/used"
  echo 'FINDING' >"${work}/a.cc"

  run tidy

  [[ ! -s "${TIDY_USED}" ]]
}

# Covers: shared-tidy-cache R3
@test "a clean source's key and record are written whole, by a rename" {
  tidy

  [[ -z "$(find "${TIDY_CACHE}" -name '*.new*')" ]]
}

@test "no source is a usage error" {
  run sh "${repo}/scripts/tidy-cached.sh"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == usage:* ]]
}
