# Covers: process-identities Q4, R15

# Compiles stand-in objects with the helper's shape: a core that calls memset
# and an edge that calls its core, prctl, syscall and errno's location, both
# built into an archive.
setup() {
  work="$(mktemp -d)"
  cc=(cc -O0 -fno-builtin -fno-stack-protector -c)
  nm="nm"
  cat >"${work}/filter.c" <<'C'
#include <string.h>
int sandbox_filter_build(char *p) { memset(p, 0, 1); return 0; }
C
  cat >"${work}/sandbox.c" <<'C'
#include <errno.h>
#include <sys/prctl.h>
#include <unistd.h>
int sandbox_filter_build(char *p);
int sandbox_enter(void)
{
  char p[1];
  (void)sandbox_filter_build(p);
  (void)prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
  return (int)syscall(1) + errno;
}
C
  "${cc[@]}" -o "${work}/filter.o" "${work}/filter.c"
  "${cc[@]}" -o "${work}/sandbox.o" "${work}/sandbox.c"
  ar rcsD "${work}/lib.a" "${work}/filter.o" "${work}/sandbox.o"
}

teardown() {
  rm -rf "${work}"
}

# Compiles the given source text into the named object of the work folder.
compile() {
  printf '%s\n' "$2" >"${work}/$1.c"
  "${cc[@]}" -o "${work}/$1.o" "${work}/$1.c"
}

@test "objects with the helper's shape pass" {
  run scripts/check-sandbox-imports.sh "${nm}" "${work}/filter.o" \
    "${work}/sandbox.o" "${work}/lib.a"

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a core that prints fails" {
  compile x '#include <stdio.h>
int sandbox_filter_build(char *p)
{
  (void)p;
  puts("x");
  return 0;
}'
  mv "${work}/x.o" "${work}/filter.o"

  run scripts/check-sandbox-imports.sh "${nm}" "${work}/filter.o" \
    "${work}/sandbox.o" "${work}/lib.a"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"filter.o: calls puts"* ]]
}

@test "an edge that allocates fails" {
  compile y '#include <stdlib.h>
int sandbox_filter_build(char *p);
void sandbox_y(void) { free(malloc(1)); }'
  mv "${work}/y.o" "${work}/sandbox.o"

  run scripts/check-sandbox-imports.sh "${nm}" "${work}/filter.o" \
    "${work}/sandbox.o" "${work}/lib.a"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"sandbox.o: calls malloc"* ]]
}

@test "a core that calls the stack protector's handler passes" {
  compile s 'void __stack_chk_fail(void);
int sandbox_filter_build(char *p)
{
  (void)p;
  __stack_chk_fail();
  return 0;
}'
  mv "${work}/s.o" "${work}/filter.o"

  run scripts/check-sandbox-imports.sh "${nm}" "${work}/filter.o" \
    "${work}/sandbox.o" "${work}/lib.a"

  [[ "${status}" -eq 0 ]]
}

@test "a library symbol without the prefix fails" {
  compile z 'int helper(void) { return 1; }'
  ar rcsD "${work}/lib.a" "${work}/z.o"

  run scripts/check-sandbox-imports.sh "${nm}" "${work}/filter.o" \
    "${work}/sandbox.o" "${work}/lib.a"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"defines helper"* ]]
}

@test "the wrong number of arguments prints usage and exits 2" {
  run scripts/check-sandbox-imports.sh x

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-sandbox-imports.sh <nm> <core.o> <edge.o> <library.a>" ]]
}
