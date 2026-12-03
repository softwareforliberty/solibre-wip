# Covers: shared-store R17, R20, R21

# The store's compile command with the real GCC and Clang: one source is
# compiled once into the store however the compiler is asked, and a second
# run, or a second work folder, compiles nothing.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  store="${work}/store"
  mkdir -p "${work}/src" "${work}/inc" "${work}/w1" "${work}/w2"
  printf '#define VALUE 7\n' >"${work}/inc/value.h"
  printf '#include "value.h"\nint value(void) { return VALUE; }\n' \
    >"${work}/src/value.c"
  export PYTHONPATH="${repo}"
  cd "${work}" || return 1
}

teardown() {
  cd "${repo}" || return 1
  rm -rf "${work}"
}

# Runs the store's compile of the unit src/value.c for the compiler, into the
# work folder, with the compiler's other arguments after it.
store_compile() {
  local compiler="$1" folder="$2"
  shift 2
  python3 -m tools.store --store "${store}" compile \
    --unit "${work}/${folder}/value.key" --deps "${work}/${folder}/value.d" \
    -- "${compiler}" "$@" -c -o value.o src/value.c
}

objects() {
  find "${store}/objects" -name '*.o' | wc -l
}

@test "a miss compiles once with gcc and clang, and a hit compiles nothing" {
  local compiler
  for compiler in gcc clang-18; do
    run store_compile "${compiler}" w1 -Iinc -DX=1
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == "${compiler} -Iinc -DX=1 -c -o value.o src/value.c" ]]

    run store_compile "${compiler}" w1 -Iinc -DX=1
    [[ "${status}" -eq 0 ]]
    [[ -z "${output}" ]]
  done
  [[ "$(objects)" -eq 2 ]]
}

@test "the header list names the header, for a miss and for a hit" {
  store_compile gcc w1 -Iinc
  grep -q 'inc/value.h' "${work}/w1/value.d"
  rm "${work}/w1/value.d"

  run store_compile gcc w1 -Iinc

  [[ "${status}" -eq 0 ]]
  grep -q 'inc/value.h' "${work}/w1/value.d"
}

@test "-D and -I spelled differently with the same preprocessed text hit" {
  store_compile clang-18 w1 -Iinc -DUNUSED=1

  run store_compile clang-18 w2 -I inc -D UNUSED=2 -isystem /usr/include

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(cat "${work}/w1/value.key")" == "$(cat "${work}/w2/value.key")" ]]
}

@test "a header whose value changes makes another object" {
  store_compile gcc w1 -Iinc
  printf '#define VALUE 8\n' >"${work}/inc/value.h"

  run store_compile gcc w1 -Iinc

  [[ "${output}" == "gcc -Iinc -c -o value.o src/value.c" ]]
  [[ "$(objects)" -eq 2 ]]
}

@test "a coverage build keeps its notes beside the object" {
  store_compile gcc w1 -Iinc --coverage

  [[ "$(find "${store}/objects" -name '*.gcno' | wc -l)" -eq 1 ]]
}

@test "two compiles at once leave one entry" {
  store_compile gcc w1 -Iinc &
  local first=$!
  store_compile gcc w2 -Iinc &
  local second=$!

  wait "${first}"
  wait "${second}"

  [[ "$(objects)" -eq 1 ]]
  [[ "$(cat "${work}/w1/value.key")" == "$(cat "${work}/w2/value.key")" ]]
}

@test "a source that does not compile publishes nothing" {
  printf 'int value(void) { return missing; }\n' >"${work}/src/value.c"

  run store_compile gcc w1

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${work}/w1/value.key" ]]
  [[ "$(objects)" -eq 0 ]]
}
