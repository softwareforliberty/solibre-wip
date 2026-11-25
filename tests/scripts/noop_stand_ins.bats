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
