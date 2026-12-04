# Covers: parallel-checkouts R1, R2, R3, R4

bats_require_minimum_version 1.5.0

setup() {
  # A fixed path, so that the known answer below never changes.
  base=/tmp/pc-fixture
  rm -rf "${base}"
  mkdir -p "${base}"
  helper="${PWD}/scripts/checkout-suffix.sh"
  # The CRC of "/tmp/pc-fixture/one" and a newline, modulo 2^24, as hex:
  # worked out by hand with `cksum` on the macOS host and in the container,
  # which agree.
  known_one=06aa24
}

teardown() {
  rm -rf "${base}"
}

# Makes a folder of the given name under the fixture, with a .git file.
linked_folder() {
  mkdir -p "${base}/$1"
  printf 'gitdir: elsewhere\n' >"${base}/$1/.git"
}

# Covers: parallel-checkouts R1
@test "a folder whose .git is a folder prints nothing" {
  mkdir -p "${base}/main/.git"

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/main"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: parallel-checkouts R1
@test "a folder with no .git prints nothing" {
  mkdir "${base}/plain"

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/plain"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: parallel-checkouts R1
@test "the path defaults to the current folder" {
  linked_folder here
  cd "${base}/here"

  run "${TEST_SHELL:-sh}" "${helper}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "$("${TEST_SHELL:-sh}" "${helper}" "${base}/here")" ]]
  [[ "${output}" == -here-* ]]
}

# Covers: parallel-checkouts R2
@test "a linked folder prints its name and the hash of its path" {
  linked_folder one

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/one"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "-one-${known_one}" ]]
}

# Covers: parallel-checkouts R2
@test "a name with spaces and dots becomes one dash for each run" {
  linked_folder 'Config Server.v2'

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/Config Server.v2"

  [[ "${output}" =~ ^-config-server-v2-[0-9a-f]{6}$ ]]
}

# Covers: parallel-checkouts R2
@test "a long name is cut to its first 20 characters" {
  linked_folder a_very_long_worktree_name_2026

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/a_very_long_worktree_name_2026"

  [[ "${output}" =~ ^-a-very-long-worktree-[0-9a-f]{6}$ ]]
}

# Covers: parallel-checkouts R2
@test "dashes at the ends of a name stay" {
  linked_folder --Feature--

  run "${TEST_SHELL:-sh}" "${helper}" "${base}/--Feature--"

  [[ "${output}" =~ ^--feature--[0-9a-f]{6}$ ]]
}

# Covers: parallel-checkouts R2
@test "the output ends in one newline" {
  linked_folder one

  out="$(
    "${TEST_SHELL:-sh}" "${helper}" "${base}/one"
    echo x
  )"

  [[ "${out}" == "-one-${known_one}"$'\nx' ]]
}

# Covers: parallel-checkouts R3
@test "a link to a folder gives the output of the folder" {
  linked_folder one
  ln -s "${base}/one" "${base}/link"

  [[ "$("${TEST_SHELL:-sh}" "${helper}" "${base}/link")" == "-one-${known_one}" ]]
}

# Covers: parallel-checkouts R3
@test "two folders of one name under different parents differ in the hash" {
  linked_folder one
  linked_folder other/one

  first="$("${TEST_SHELL:-sh}" "${helper}" "${base}/one")"
  second="$("${TEST_SHELL:-sh}" "${helper}" "${base}/other/one")"

  [[ "${second}" == -one-* ]]
  [[ "${first}" != "${second}" ]]
}

# Covers: parallel-checkouts R4
@test "two arguments print the usage line and exit 2" {
  run --separate-stderr "${TEST_SHELL:-sh}" "${helper}" one two

  [[ "${status}" -eq 2 ]]
  [[ -z "${output}" ]]
  [[ "${stderr}" == 'usage: checkout-suffix.sh [--hash] [path]' ]]
}

# Covers: parallel-checkouts R1, R4
@test "a path that cannot be resolved prints nothing and fails" {
  run --separate-stderr "${TEST_SHELL:-sh}" "${helper}" "${base}/missing"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
}

# Covers: parallel-checkouts R1, R4
@test "a path that is a file prints nothing and fails" {
  touch "${base}/afile"

  run --separate-stderr "${TEST_SHELL:-sh}" "${helper}" "${base}/afile"

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
}

# Covers: two-instances R2
@test "--hash prints the six hex digits of a folder's hash, as the suffix has them" {
  linked_folder one

  run "${TEST_SHELL:-sh}" "${helper}" --hash "${base}/one"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${known_one}" ]]
}

# Covers: two-instances R2
@test "--hash prints a hash for a main checkout, which has no suffix" {
  mkdir -p "${base}/main/.git"

  run "${TEST_SHELL:-sh}" "${helper}" --hash "${base}/main"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" =~ ^[0-9a-f]{6}$ ]]
  [[ -z "$("${TEST_SHELL:-sh}" "${helper}" "${base}/main")" ]]
}

# Covers: two-instances R2
@test "--hash gives a path the hash its suffix ends in" {
  linked_folder main

  hash="$("${TEST_SHELL:-sh}" "${helper}" --hash "${base}/main")"
  suffix="$("${TEST_SHELL:-sh}" "${helper}" "${base}/main")"

  [[ "${suffix}" == "-main-${hash}" ]]
}

# Covers: two-instances R2
@test "--hash resolves a link, so a symlinked folder has the folder's hash" {
  mkdir -p "${base}/main/.git"
  ln -s "${base}/main" "${base}/link"

  [[ "$("${TEST_SHELL:-sh}" "${helper}" --hash "${base}/link")" == "$("${TEST_SHELL:-sh}" "${helper}" --hash "${base}/main")" ]]
}

# Covers: two-instances R2
@test "--hash defaults to the current folder and fails for one that is missing" {
  mkdir -p "${base}/main"
  cd "${base}/main"

  run "${TEST_SHELL:-sh}" "${helper}" --hash
  [[ "${output}" == "$("${TEST_SHELL:-sh}" "${helper}" --hash "${base}/main")" ]]

  run --separate-stderr "${TEST_SHELL:-sh}" "${helper}" --hash "${base}/missing"
  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
}
