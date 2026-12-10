# Covers: gate-speed-3 R1

# make_noop_build's setup_file copies src/ and runs the stand-ins on the copy,
# and each test works in a copy of that, so no test reads those files from the
# checkout. These tests check the isolation: the stand-ins that work on src/,
# taken from make_noop_build.bats itself, are all run, and the tests reach the
# checkout only for its scripts. A heavy bats file, run only in a full run.

# Prints the stand-in functions of make_noop_build.bats. A here-document's
# lines never end a function.
stand_ins() {
  awk '
    /^stand_in_[a-z_]*\(\) \{/ { f = 1 }
    f { print }
    f && t != "" && $0 == t { t = ""; next }
    f && t == "" && match($0, /<<-?'"'"'?[A-Za-z_]+'"'"'?/) {
      t = substr($0, RSTART, RLENGTH); gsub(/[<'"'"'-]/, "", t); next
    }
    f && t == "" && /^}/ { f = 0 }
  ' tests/scripts/make_noop_build.bats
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
