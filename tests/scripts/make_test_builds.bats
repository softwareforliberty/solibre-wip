# Covers: mutation-build-reuse R1, R2

# The audit plans a program's build from the commands the Makefile prints, so
# those must be exactly the commands a build runs. Each case copies what the
# Makefile reads into a scratch tree and puts a stand-in for the store's
# command in its place, which records every call's arguments.

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts" "${work}/calls"
  cp scripts/install-if-changed.sh scripts/cleanup.sh "${work}/scripts/"
  cp -R Makefile tools config src tests "${work}/"
  stub="${work}/stub-store"
  cat >"${stub}" <<'STUB'
#!/bin/sh
# Records one call's arguments, each ending in a NUL, and makes the key file
# a compile or link names, as the real command does.
call="$(mktemp "$(dirname "$0")/calls/call.XXXXXX")"
printf '%s\0' "$@" >"${call}"
case "$1 $3" in
  "--store compile" | "--store link")
    mkdir -p "$(dirname "$5")"
    echo "key-$$" >"$5"
    ;;
  *) ;;
esac
STUB
  chmod +x "${stub}"
  export STORE="${work}/store"
}

teardown() {
  rm -rf "${work}"
}

# Runs make in the scratch tree with the stand-in as the store's command.
run_make() {
  make -s -C "${work}" TESTDIR="${work}/t" "STORE_TOOL=${stub} --store ${STORE}" "$@"
}

# Prints the words as one line, each followed by a unit separator, so that a
# word holding a space or a newline stays one.
as_line() {
  printf '%s\x1f' "$@"
  printf '\n'
}

# Prints the units and links the builds' calls received, as lines, sorted:
# a unit's key file and the compiler command, and a link's command.
built_lines() {
  local file i key
  local -a words
  for file in "${work}"/calls/call.*; do
    mapfile -d '' words <"${file}"
    for i in "${!words[@]}"; do
      [[ "${words[i]}" == -- ]] && break
    done
    case "${words[2]}" in
      compile)
        for key in "${!words[@]}"; do
          [[ "${words[key]}" == --unit ]] && break
        done
        as_line unit "${words[key + 1]}" "${words[@]:i+1}"
        ;;
      link) as_line link "${words[@]:i+1}" ;;
      *) ;;
    esac
  done | sort -u
}

# Prints the units and links a file of descriptions holds, as built_lines does.
described_lines() {
  local -a all
  local i=0 count
  mapfile -d '' all <"$1"
  while ((i < ${#all[@]})); do
    case "${all[i]}" in
      program) i=$((i + 2)) ;;
      unit)
        count="${all[i + 2]}"
        as_line unit "${all[i + 1]}" "${all[@]:i+3:count}"
        i=$((i + 3 + count))
        ;;
      link)
        count="${all[i + 1]}"
        as_line link "${all[@]:i+2:count}"
        i=$((i + 2 + count))
        ;;
      *) return 1 ;;
    esac
  done | sort -u
}

# Builds the programs with the stand-in, and prints their descriptions to a
# file, then checks the two agree.
assert_descriptions_match_the_build() {
  run_make _c-test-programs "TEST_PROGRAMS=$1" "${@:2}"
  run_make _print-test-builds "TEST_PROGRAMS=$1" "${@:2}" >"${work}/descriptions"
  [[ "$(described_lines "${work}/descriptions" | wc -l)" -ge 2 ]]
  [[ "$(described_lines "${work}/descriptions")" == "$(built_lines)" ]]
}

# Prints each compile call's words before its `--`, one call a line.
compile_options() {
  local file
  local -a words
  for file in "${work}"/calls/call.*; do
    mapfile -d '' words <"${file}"
    [[ "${words[2]}" == compile ]] || continue
    as_line "${words[@]:3}"
  done
}

@test "a C program's descriptions are the commands its build runs" {
  assert_descriptions_match_the_build core/test_path
}

@test "a C++ program's descriptions are the commands its build runs" {
  assert_descriptions_match_the_build kdl-core/test_utf8 \
    -o build/obj/stamps/libcxx-native
}

@test "every program is printed with its name, in order" {
  run_make _print-test-builds "TEST_PROGRAMS=core/test_words core/test_path" \
    >"${work}/descriptions"

  [[ "$(tr '\0' ' ' <"${work}/descriptions" | grep -o 'program [^ ]*' | tr '\n' ' ')" == "program core/test_words program core/test_path " ]]
}

@test "the gate's compile has no record options" {
  run_make _c-test-programs TEST_PROGRAMS=core/test_path

  [[ -n "$(compile_options)" ]]
  [[ "$(compile_options)" != *--image* ]]
  [[ "$(compile_options)" != *--root* ]]
}

@test "the audit's compile names the image and the checkout's root" {
  run_make _c-test-programs TEST_PROGRAMS=core/test_path UNIT_RECORDS_IMAGE=sha256:abc

  [[ -n "$(compile_options)" ]]
  while IFS= read -r line; do
    [[ "${line}" == *$'\x1f--image\x1fsha256:abc\x1f--root\x1f'"${work}"$'\x1f--\x1f'* ]]
  done < <(compile_options)
}

@test "a program of many units is described, though its units' commands are over a shell's limit on one argument" {
  # A shell command is one argument of at most 131072 bytes, and this program's
  # units have more words than that together.
  run_make _print-test-builds TEST_PROGRAMS=desktop-render/test_desktop_views \
    -o build/obj/stamps/libcxx-native -o build/obj/stamps/freetype-native \
    -o build/obj/stamps/harfbuzz-native -o build/obj/stamps/libunibreak-native \
    -o build/obj/stamps/sheenbidi-native >"${work}/descriptions"

  [[ "$(described_lines "${work}/descriptions" | wc -l)" -gt 20 ]]
}

@test "the record options leave the compile command after the -- as it was" {
  assert_descriptions_match_the_build core/test_path UNIT_RECORDS_IMAGE=sha256:abc
}

# Covers: mutation-build-reuse R7
@test "the descriptions wait for the reference images and the protocol headers" {
  run run_make -n _print-test-builds TEST_PROGRAMS=core/test_path

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tools.imagecmp decode"* ]]
  [[ "${output}" == *"tools.protogen"* ]]
}

# Covers: mutation-build-reuse R10
@test "the descriptions mark the native builds' stamps used" {
  run run_make -n _print-test-builds TEST_PROGRAMS=core/test_path

  [[ "${output}" == *"${stub} --store ${STORE} use build/obj/stamps"* ]]
}
