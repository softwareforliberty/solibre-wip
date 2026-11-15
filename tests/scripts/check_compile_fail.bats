# Covers: config-server R2, R62

# A stand-in compiler: it fails, saying `unmet: <name>`, for a file that has an
# `unmet` line, and compiles any other.
setup() {
  work="$(mktemp -d)"
  mkdir "${work}/cases"
  cat >"${work}/cc" <<'COMPILER'
#!/bin/sh
for file; do :; done
name="$(sed -n 's|^unmet ||p' "${file}")"
if [ -z "${name}" ]; then
  exit 0
fi
echo "error: constraints not satisfied, ${name} evaluated to false" >&2
exit 1
COMPILER
  chmod +x "${work}/cc"
}

teardown() {
  rm -rf "${work}"
}

@test "passes when each file fails with a diagnostic naming what it expects" {
  printf '// expect: ConfigMember\nunmet ConfigMember\n' \
    >"${work}/cases/one.cc"
  printf '// expect: EnumHasOneOf\nunmet EnumHasOneOf\n' \
    >"${work}/cases/two.cc"

  run sh scripts/check-compile-fail.sh "${work}/cases" "${work}/cc" -O2

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "fails and names a file that compiles" {
  printf '// expect: ConfigMember\n' >"${work}/cases/fine.cc"

  run sh scripts/check-compile-fail.sh "${work}/cases" "${work}/cc"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"fine.cc compiled"* ]]
}

@test "fails and names a file whose diagnostic leaves out what it expects" {
  printf '// expect: ConfigMember\nunmet Another\n' >"${work}/cases/wrong.cc"

  run sh scripts/check-compile-fail.sh "${work}/cases" "${work}/cc"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"wrong.cc fails without naming ConfigMember"* ]]
}

@test "fails for a file with no expect line, even one that fails to compile" {
  printf 'unmet Anything\n' >"${work}/cases/bare.cc"

  run sh scripts/check-compile-fail.sh "${work}/cases" "${work}/cc"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"bare.cc has no expect line"* ]]
}

@test "gives the compiler the flags and the file, with -fsyntax-only" {
  printf '#!/bin/sh\nprintf "%%s\\n" "$*" >&2\nexit 1\n' >"${work}/echo-cc"
  chmod +x "${work}/echo-cc"
  printf '// expect: -fsyntax-only\n' >"${work}/cases/flags.cc"

  run sh scripts/check-compile-fail.sh "${work}/cases" "${work}/echo-cc" -O2 -Ix

  [[ "${status}" -eq 0 ]]
}

@test "each real case says what it expects" {
  for file in tests/org.solibre.config/compile-fail/*.cc; do
    grep -q '^// expect: [A-Za-z]' "${file}"
  done
}
