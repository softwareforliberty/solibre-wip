# Covers: gate-speed R3

# make_noop_build's paths in the gate's SLOW_BATS table leave out what its
# stand-ins replace. Its setup_file copies src/ and runs the stand-ins on the
# copy, and each test works in a copy of that, so no test reads those files
# from the checkout. These tests check each part of that: the stand-ins that
# work on src/, taken from make_noop_build.bats itself, are all run, and leave
# nothing of the files under the left-out paths, and the tests reach the
# checkout only for its scripts.

setup() {
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  local noop=tests/scripts/make_noop_build.bats entry
  read -ra entries <<<"${SLOW_BATS[${noop}]//$'\n'/ }"
  left_out=()
  for entry in "${entries[@]}"; do
    [[ "${entry}" != ':(exclude'* ]] || left_out+=("${entry#*)}")
  done
}

# Prints the stand-in functions of make_noop_build.bats, or with "outside"
# its other lines. A here-document's lines never end a function.
stand_ins() {
  awk -v outside="${1:-}" '
    /^stand_in_[a-z_]*\(\) \{/ { f = 1 }
    (f && outside == "") || (!f && outside != "") { print }
    f && t != "" && $0 == t { t = ""; next }
    f && t == "" && match($0, /<<-?'"'"'?[A-Za-z_]+'"'"'?/) {
      t = substr($0, RSTART, RLENGTH); gsub(/[<'"'"'-]/, "", t); next
    }
    f && t == "" && /^}/ { f = 0 }
  ' tests/scripts/make_noop_build.bats
}

# Prints the files of src/, relative to the checkout, under a left-out path:
# a folder, a file, or a glob whose * matches within one folder.
files_under() {
  local path="$1" file
  while read -r file; do
    case "${path}" in
      *'*'*)
        # shellcheck disable=SC2053 # The path is a glob.
        [[ "${file%/*}" == "${path%/*}" && "${file##*/}" == ${path##*/} ]] \
          && printf '%s\n' "${file}"
        ;;
      *)
        [[ "${file}" == "${path}" || "${file}" == "${path}/"* ]] \
          && printf '%s\n' "${file}"
        ;;
    esac
  done < <(find src -type f)
  true
}

# Prints the names of the stand-ins that work on src/, once they are sourced
# from "${BATS_TEST_TMPDIR}/stand-ins.sh".
src_stand_ins() {
  local name
  grep -o '^stand_in_[a-z_]*' "${BATS_TEST_TMPDIR}/stand-ins.sh" \
    | while read -r name; do
      # shellcheck disable=SC2016 # The stand-in's own $1.
      if declare -f "${name}" | grep -q '"$1/src/'; then
        printf '%s\n' "${name}"
      fi
    done
}

# Runs each stand-in that works on src/ on the tree given.
run_stand_ins() {
  local name
  while read -r name; do
    "${name}" "$1"
  done < <(src_stand_ins)
}

@test "make_noop_build leaves out some paths" {
  ((${#left_out[@]} > 0))
}

@test "each path make_noop_build leaves out has a file of src/" {
  local path problems=()
  for path in "${left_out[@]}"; do
    [[ -n "$(files_under "${path}")" ]] || problems+=("${path}")
  done
  printf '%s has no file\n' "${problems[@]}"
  ((${#problems[@]} == 0))
}

@test "make_noop_build's setup_file runs every stand-in that works on src/" {
  local name missing=()
  stand_ins >"${BATS_TEST_TMPDIR}/stand-ins.sh"
  # shellcheck source=/dev/null
  source "${BATS_TEST_TMPDIR}/stand-ins.sh"
  awk '/^setup_file\(\) \{/,/^}/' tests/scripts/make_noop_build.bats \
    >"${BATS_TEST_TMPDIR}/setup_file"
  while read -r name; do
    grep -qE "^ *${name} \"[$][{]template[}]\"$" \
      "${BATS_TEST_TMPDIR}/setup_file" || missing+=("${name}")
  done < <(src_stand_ins)
  [[ -n "$(src_stand_ins)" ]]
  printf '%s is not run\n' "${missing[@]}"
  ((${#missing[@]} == 0))
}

@test "make_noop_build's tests reach the checkout only for its scripts" {
  run grep -n 'BATS_TEST_DIRNAME' tests/scripts/make_noop_build.bats
  run grep -v 'BATS_TEST_DIRNAME}/[.][.]/[.][.]/scripts/' <<<"${output}"
  [[ "${status}" -eq 1 ]]
}

@test "the stand-ins leave nothing of the files under the left-out paths" {
  local copy path file
  stand_ins >"${BATS_TEST_TMPDIR}/stand-ins.sh"
  # shellcheck source=/dev/null
  source "${BATS_TEST_TMPDIR}/stand-ins.sh"
  for copy in real other; do
    mkdir -p "${BATS_TEST_TMPDIR}/${copy}/tests"
    cp -R src "${BATS_TEST_TMPDIR}/${copy}/"
  done
  for path in "${left_out[@]}"; do
    while read -r file; do
      printf 'not the checkout'"'"'s\n' >"${BATS_TEST_TMPDIR}/other/${file}"
    done < <(files_under "${path}")
  done
  run_stand_ins "${BATS_TEST_TMPDIR}/real"
  run_stand_ins "${BATS_TEST_TMPDIR}/other"
  diff -r "${BATS_TEST_TMPDIR}/real" "${BATS_TEST_TMPDIR}/other"
}

# Makes the folder given a copy of src/, with the tests/ folder the stand-ins
# write beside it, replacing any copy already there.
fresh_copy() {
  rm -rf "$1"
  mkdir -p "$1/tests"
  cp -R src "$1/"
}

# Succeeds when the given files of src/ are replaced whole: overwriting them
# in a fresh copy, then running the stand-ins, gives the same tree as the
# stand-ins give the checkout's, in "${BATS_TEST_TMPDIR}/real".
replaced_whole() {
  local copy="$1" file
  shift
  fresh_copy "${copy}"
  for file; do
    printf 'not the checkout'"'"'s\n' >"${copy}/${file}"
  done
  run_stand_ins "${copy}"
  diff -r -q "${BATS_TEST_TMPDIR}/real" "${copy}" >/dev/null
}

# Covers: gate-speed-2 R10
@test "every file of src/ the stand-ins replace whole is under a left-out path" {
  local file path copy="${BATS_TEST_TMPDIR}/copy" candidates=() missing=()
  local -A left=()
  stand_ins >"${BATS_TEST_TMPDIR}/stand-ins.sh"
  # shellcheck source=/dev/null
  source "${BATS_TEST_TMPDIR}/stand-ins.sh"
  for path in "${left_out[@]}"; do
    while read -r file; do
      left[${file}]=1
    done < <(files_under "${path}")
  done
  fresh_copy "${BATS_TEST_TMPDIR}/real"
  run_stand_ins "${BATS_TEST_TMPDIR}/real"
  # A candidate is a file outside the left-out paths that the stand-ins
  # removed or changed.
  while read -r file; do
    [[ -z "${left[${file}]+set}" ]] || continue
    cmp -s "${file}" "${BATS_TEST_TMPDIR}/real/${file}" \
      || candidates+=("${file}")
  done < <(find src -type f)
  ((${#candidates[@]} > 0)) || return 0
  if replaced_whole "${copy}" "${candidates[@]}"; then
    missing=("${candidates[@]}")
  else
    for file in "${candidates[@]}"; do
      if replaced_whole "${copy}" "${file}"; then
        missing+=("${file}")
      fi
    done
  fi
  printf '%s is replaced whole but not left out\n' "${missing[@]}"
  ((${#missing[@]} == 0))
}
