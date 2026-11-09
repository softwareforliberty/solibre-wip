# Covers: filesystem-hierarchy R8

setup() {
  work="$(mktemp -d)"
  printf '#include <fcntl.h>\nint run(void) { return open("x", 0); }\n' \
    >"${work}/opens.c"
  printf '#include <string.h>\nint run(const char *s) { return (int)strlen(s); }\n' \
    >"${work}/measures.c"
  cc -O0 -fno-builtin -fno-stack-protector -c -o "${work}/opens.o" \
    "${work}/opens.c"
  cc -O0 -fno-builtin -fno-stack-protector -c -o "${work}/measures.o" \
    "${work}/measures.c"
}

teardown() {
  rm -rf "${work}"
}

@test "fails and names a call outside the allowlist" {
  run scripts/check-step-imports.sh nm '^(strlen|memcpy)$' \
    "${work}/opens.o" --
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"opens.o: calls open"* ]]
}

@test "passes when every call is on the allowlist" {
  run scripts/check-step-imports.sh nm '^(strlen|memcpy)$' \
    "${work}/measures.o" --
  [[ "${status}" -eq 0 ]]
}

@test "passes a call that a library object defines" {
  printf 'int open(const char *p, int f) { return p[0] + f; }\n' \
    >"${work}/defines.c"
  cc -O0 -fno-stack-protector -c -o "${work}/defines.o" "${work}/defines.c"
  run scripts/check-step-imports.sh nm '^strlen$' \
    "${work}/opens.o" -- "${work}/defines.o"
  [[ "${status}" -eq 0 ]]
}
