# Covers: process-identities R9, R20

# Each case copies what the Makefile reads into a scratch tree, so a probe
# source there never touches the repository.

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp scripts/install-if-changed.sh "${work}/scripts/"
  cp -R Makefile tools config src tests "${work}/"
  mkdir -p "${work}/src/org.solibre.sandbox/core"
  printf '#include "../sandbox.h"\nint sandbox_probe(void) { return SANDBOX_MAX_RULES; }\n' \
    >"${work}/src/org.solibre.sandbox/core/probe.c"
  object=build/obj/sandbox/core/probe.o
}

teardown() {
  rm -rf "${work}"
}

@test "a source of the bundle compiles into an object in its own folder" {
  run make -C "${work}" _headers "${object}"

  [[ "${status}" -eq 0 ]]
  [[ -f "${work}/${object}" ]]
  [[ "${output}" == *"-O2 -D_DEFAULT_SOURCE"* ]]
}

@test "the object is for x86-64" {
  make -C "${work}" _headers "${object}"

  run x86_64-linux-gnu-objdump -f "${work}/${object}"

  [[ "${output}" == *"elf64-x86-64"* ]]
}

@test "an edited header recompiles the object, and a second build does not" {
  make -C "${work}" _headers "${object}"

  run make -C "${work}" _headers "${object}"
  [[ "${output}" != *" -c -o "* ]]

  touch -d 2030-01-01 "${work}/src/org.solibre.sandbox/sandbox.h"
  run make -C "${work}" _headers "${object}"
  [[ "${output}" == *" -c -o ${object} "* ]]
}
