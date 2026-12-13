# Covers: mutation-scope R2, R3

# The scope tool reads what each test program is made from out of the
# Makefile's `_print-mutation-inputs` goal, run with a scratch OBJ as the
# audit's program listing is.

setup_file() {
  work="$(mktemp -d)"
  make -s _paths "OBJ=${work}" >&2
  make -s _print-mutation-inputs "OBJ=${work}" >"${work}/inputs"
  echo "${work}" >"${BATS_FILE_TMPDIR}/obj"
}

teardown_file() {
  rm -rf "$(<"${BATS_FILE_TMPDIR}/obj")"
}

setup() {
  obj="$(<"${BATS_FILE_TMPDIR}/obj")"
  inputs="${obj}/inputs"
}

@test "a program has its test source, sources and include folders" {
  run grep -E '^(program|source|include) core/test_path( |$)' "${inputs}"
  [[ "${lines[0]}" == "program core/test_path tests/org.solibre.init/core/test_path.c" ]]
  [[ "${output}" == *$'\nsource core/test_path tests/org.solibre.init/core/test_path.c'* ]]
  [[ "${output}" == *$'\nsource core/test_path src/org.solibre.init/core/path.c'* ]]
}

@test "a C++ program has its include folders, the build tree's as the scratch folder" {
  run grep '^include config-core/test_backoff ' "${inputs}"
  [[ "${output}" == *" src/org.solibre.config"* ]]
  [[ "${output}" == *" ${obj}/include"* ]]
}

@test "the paths header is generated from the paths file and the generator" {
  run grep -F "generated ${obj}/include/solibre/paths.h " "${inputs}"
  [[ "${output}" == *"generated ${obj}/include/solibre/paths.h config/paths.kdl"* ]]
  [[ "${output}" == *" tools/pathgen/"* ]]
}

@test "the reference images are decoded from the images and the decoder" {
  run grep '^decoded ' "${inputs}"
  [[ "${output}" == *"decoded tests/org.solibre.display/references/ tests/org.solibre.display/references/"*.png* ]]
  [[ "${output}" == *"decoded tests/org.solibre.display/references/ tools/imagecmp/"* ]]
}

@test "every generated header a header list names has a generated line" {
  local lists=() header
  mapfile -t lists < <(
    find build/obj/tests/gate -name '*.d' -path '*.objs/*' 2>/dev/null
  )
  ((${#lists[@]} > 0)) || skip "the gate has not built any unit here"
  for header in $(cat -- "${lists[@]}" | sed -e 's/\\$//' | tr -s ' ' '\n' \
    | grep -E '^(/os/)?build/obj/.*\.(h|hh|hpp)$' | sort -u); do
    header="${header#/os/}"
    header="${header#build/obj/}"
    run grep -F -e "generated ${obj}/${header} " "${inputs}"
    [[ "${status}" -eq 0 ]] || {
      echo "no generated line for ${header}"
      return 1
    }
  done
}
