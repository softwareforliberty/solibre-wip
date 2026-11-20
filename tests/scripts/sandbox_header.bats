# Covers: process-identities R9

header_dir=src/org.solibre.sandbox
error='"org.solibre.sandbox supports only x86-64 and aarch64"'

# Compiles a program that includes sandbox.h for the given target.
probe() {
  printf '#include "sandbox.h"\nint sandbox_probe(void) { return SANDBOX_MAX_RULES; }\n' \
    | clang-18 --target="$1" -fsyntax-only -Wall -Wextra -Werror -std=c99 \
      -I"${header_dir}" -x c -
}

@test "sandbox.h compiles for x86-64" {
  run probe x86_64-linux-gnu

  [[ "${status}" -eq 0 ]]
}

@test "sandbox.h compiles for aarch64" {
  run probe aarch64-linux-gnu

  [[ "${status}" -eq 0 ]]
}

@test "sandbox.h stops any other architecture with its error" {
  local target
  for target in riscv64-linux-gnu i686-linux-gnu armv7-linux-gnueabihf; do
    run probe "${target}"

    [[ "${status}" -ne 0 ]]
    [[ "${output}" == *"error: ${error}"* ]]
  done
}

# Covers: scene-workers R56
@test "sandbox.h stops a big-endian aarch64 with its own error, since the argument rules read seccomp_data.args as little-endian" {
  run probe aarch64_be-linux-gnu

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *'error: "org.solibre.sandbox reads seccomp_data.args as little-endian"'* ]]
}

@test "sandbox.h declares sandbox_enter unmangled for C++" {
  local repo="${PWD}"
  cd "${BATS_TEST_TMPDIR}"
  printf '#include "sandbox.h"\nint main() { struct sandbox_rule r = {1, 0}; return sandbox_enter(&r, 1); }\n' \
    >probe.cc

  run g++ -std=c++17 -Wall -Wextra -Werror -I"${repo}/${header_dir}" -c probe.cc

  [[ "${status}" -eq 0 ]]
  run nm probe.o
  [[ "${output}" == *" U sandbox_enter" ]]
}

@test "a caller that drops sandbox_enter's result fails under -Werror with unused-result" {
  local repo="${PWD}"
  cd "${BATS_TEST_TMPDIR}"
  printf '#include "sandbox.h"\nvoid f(void);\nvoid f(void) { struct sandbox_rule r = {1, 0}; sandbox_enter(&r, 1); }\n' \
    >probe.c

  run gcc -std=c99 -Wall -Werror -I"${repo}/${header_dir}" -c probe.c

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"unused-result"* ]]
}

# Covers: seat-helper-split R36
@test "sandbox.h declares sandbox_restrict_paths unmangled for C++" {
  local repo="${PWD}"
  cd "${BATS_TEST_TMPDIR}"
  printf '#include "sandbox.h"\nint main() { struct sandbox_path_rule r = {3, SANDBOX_PATH_READ}; return sandbox_restrict_paths(&r, 1); }\n' \
    >probe.cc

  run g++ -std=c++17 -Wall -Wextra -Werror -I"${repo}/${header_dir}" -c probe.cc

  [[ "${status}" -eq 0 ]]
  run nm probe.o
  [[ "${output}" == *" U sandbox_restrict_paths" ]]
}

# Covers: seat-helper-split R36
@test "a caller that drops sandbox_restrict_paths's result fails under -Werror with unused-result" {
  local repo="${PWD}"
  cd "${BATS_TEST_TMPDIR}"
  printf '#include "sandbox.h"\nvoid f(void);\nvoid f(void) { struct sandbox_path_rule r = {3, SANDBOX_PATH_READ}; sandbox_restrict_paths(&r, 1); }\n' \
    >probe.c

  run gcc -std=c99 -Wall -Werror -I"${repo}/${header_dir}" -c probe.c

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"unused-result"* ]]
}
