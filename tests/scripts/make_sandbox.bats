# Covers: process-identities R9, R20

# Each case copies what the Makefile reads into a scratch tree, so a probe
# source there never touches the repository.

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/scripts"
  cp scripts/install-if-changed.sh scripts/cleanup.sh scripts/check-sandbox-imports.sh \
    scripts/check-step-imports.sh scripts/checkout-suffix.sh "${work}/scripts/"
  cp -R Makefile tools config src tests "${work}/"
  mkdir -p "${work}/src/org.solibre.sandbox/core"
  printf '#include "../sandbox.h"\nint sandbox_probe(void) { return SANDBOX_MAX_RULES; }\n' \
    >"${work}/src/org.solibre.sandbox/core/probe.c"
  object=build/obj/sandbox/core/probe.key
  object_file=build/obj/sandbox/core/probe.o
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
  stored="$(cd "${work}" && /opt/solibre-python/bin/python -m tools.store --store /store objects "${object}")"

  run x86_64-linux-gnu-objdump -f "${stored}"

  [[ "${output}" == *"elf64-x86-64"* ]]
}

@test "an edited header recompiles the object, and a second build does not" {
  make -C "${work}" _headers "${object}"

  run make -C "${work}" _headers "${object}"
  [[ "${output}" != *" -c -o "* ]]

  touch -d 2030-01-01 "${work}/src/org.solibre.sandbox/sandbox.h"
  run make -C "${work}" _headers "${object}"
  [[ "${output}" == *" -c -o ${object_file} "* ]]
}

# Covers: process-identities R15
@test "the library holds the core and the edge alone, two of each, and passes the imports check" {
  run make -C "${work}" _headers _sandbox-imports

  [[ "${status}" -eq 0 ]]
  run ar t "${work}/build/obj/sandbox/libsandbox.a"
  [[ "$(wc -l <<<"${output}")" -eq 4 ]]
}

# Covers: process-identities R15
@test "the imports check fails for a core that prints" {
  printf '#include <stdio.h>\nvoid sandbox_noise(void) { puts("x"); }\n' \
    >>"${work}/src/org.solibre.sandbox/core/filter.c"

  run make -C "${work}" _headers _sandbox-imports

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"puts"* ]]
}

# Covers: process-identities R20
@test "a comment edit to the core gives a byte-identical library" {
  make -C "${work}" _headers _sandbox-imports
  before="$(sha256sum "${work}/build/obj/sandbox/libsandbox.a")"

  printf '/* an edit that changes no code */\n' \
    >>"${work}/src/org.solibre.sandbox/core/filter.c"
  make -C "${work}" _headers _sandbox-imports

  [[ "$(sha256sum "${work}/build/obj/sandbox/libsandbox.a")" == "${before}" ]]
}

# Covers: scene-workers R56; shared-store R19
@test "the sandbox's native archive is built with its own compiler, not the test programs'" {
  run make -n -C "${work}" _headers _sandbox-native TEST_CC=clang TEST_CXX=clang++ \
    STORE=/store

  [[ "${status}" -eq 0 ]]
  local recipe
  recipe="--name sandbox-native${output#*--name sandbox-native}"
  # It is made by gcc, and none of it is Clang's.
  [[ "${recipe}" == *"gcc src/org.solibre.sandbox/"* ]]
  [[ "${recipe}" == *"--tool gcc"* ]]
  [[ "${recipe}" != *clang* ]]
}
