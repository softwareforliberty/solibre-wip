# Covers: shared-store R23

# Where a test program's coverage counters go (fact F2 of the design): an
# object the store compiles with --coverage names its counters after the
# stage it was compiled in, and GCOV_PREFIX_STRIP=3 turns that name into one
# in the run's own folder, where the program writes them and gcov reads them
# beside a link to the object's notes.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  store="${work}/store"
  strip="$(awk -F/ -v s="${store}/stage/x" 'BEGIN { print split(s, a, "/") - 1 }')"
  mkdir -p "${work}/src" "${work}/counters" "${work}/w"
  printf 'int twice(int x) { if (x > 1) { return x * 2; } return x; }\n' \
    >"${work}/src/twice.c"
  printf 'int twice(int);\nint main(void) { return twice(3) == 6 ? 0 : 1; }\n' \
    >"${work}/src/main.c"
  printf 'int twice(int x) { if (x > 1) { return x * 2; } return x; }\n' \
    >"${work}/src/twice.cc"
  printf 'int twice(int);\nint main() { return twice(3) == 6 ? 0 : 1; }\n' \
    >"${work}/src/main.cc"
  export PYTHONPATH="${repo}"
  cd "${work}" || return 1
}

teardown() {
  cd "${repo}" || return 1
  rm -rf "${work}"
}

store() {
  python3 -m tools.store --store "${store}" "$@"
}

# Builds the program of the two sources with the compiler, under coverage,
# through the store, and runs it with its counters in the counters folder.
build_and_run() {
  local compiler="$1" ext="$2" source
  for source in twice main; do
    store compile --unit "w/${source}.key" --deps "w/${source}.d" \
      -- "${compiler}" --coverage -c -o "${source}.o" "src/${source}.${ext}" \
      >/dev/null || return 1
  done
  store link --program w/prog.key --exe w/prog \
    -- "${compiler}" --coverage -o w/prog w/main.key w/twice.key || return 1
  GCOV_PREFIX="${work}/counters" GCOV_PREFIX_STRIP="${strip}" w/prog
}

@test "gcc's counters are written in the run's folder, named for the object's key" {
  build_and_run gcc c
  key="$(cat w/twice.key)"

  [[ -f "counters/${key}.gcda" ]]
  [[ -f "store/objects/${key:0:2}/${key}/${key}.gcno" ]]
}

@test "clang's counters are written in the run's folder, named for the object's key" {
  build_and_run clang++-18 cc
  key="$(cat w/twice.key)"

  [[ -f "counters/${key}.gcda" ]]
  [[ -f "store/objects/${key:0:2}/${key}/${key}.gcno" ]]
}

@test "gcov reads the counters beside a link to the notes" {
  build_and_run gcc c
  key="$(cat w/twice.key)"
  ln -s "${work}/store/objects/${key:0:2}/${key}/${key}.gcno" "counters/${key}.gcno"

  run gcov --branch-probabilities "counters/${key}.gcda"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"twice.c"* ]]
  [[ "${output}" == *"Lines executed:"* ]]
}

@test "llvm-cov's gcov reads clang's counters beside a link to the notes" {
  build_and_run clang++-18 cc
  key="$(cat w/twice.key)"
  ln -s "${work}/store/objects/${key:0:2}/${key}/${key}.gcno" "counters/${key}.gcno"

  run llvm-cov-18 gcov "counters/${key}.gcda"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"twice.cc"* ]]
  [[ "${output}" == *"Lines executed:"* ]]
}
