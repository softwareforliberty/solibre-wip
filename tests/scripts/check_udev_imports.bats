# Covers: gui-toolchain R17

# A stand-in for nm that prints the symbols in the file named by the library
# argument, one per line, in nm's format for undefined symbols, and records its
# arguments.
setup() {
  work="$(mktemp -d)"
  cat >"${work}/nm" <<'NM'
#!/bin/sh
printf '%s\n' "$*" >"$(dirname "$0")/args"
while read -r name; do
  printf '                 U %s\n' "${name}"
done <"$3"
NM
  chmod +x "${work}/nm"
  library="${work}/libudev.so.1"
}

teardown() {
  rm -rf "${work}"
}

# The imports the built library has.
real_imports() {
  printf '%s\n' _ITM_deregisterTMCloneTable _ITM_registerTMCloneTable \
    _ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6appendEPKc \
    _ZNSt3__122__libcpp_verbose_abortEPKcz _ZNSt3__19to_stringEj _ZdlPv _Znwm \
    __cxa_finalize __errno_location bcmp bind close closedir fcntl fdopendir \
    fnmatch fstat fstatat memchr memcmp memcpy memmove memset openat read \
    readdir readlinkat recvmsg socket strcmp strlen
}

check() {
  scripts/check-udev-imports.sh "${work}/nm" "${library}"
}

@test "the imports the built library has pass, saying nothing" {
  real_imports >"${library}"

  run check

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a library that imports nothing passes" {
  : >"${library}"

  run check

  [[ "${status}" -eq 0 ]]
}

@test "only the dynamic undefined symbols are read" {
  real_imports >"${library}"

  run check

  [[ "$(cat "${work}/args")" == "-D --undefined-only ${library}" ]]
}

@test "the allocation operators and libc++'s symbols pass" {
  printf '%s\n' _Znwm _Znam _ZdlPv _ZdaPv _ZdlPvm _ZdaPvm \
    _ZNSt3__16vectorIiNS_9allocatorIiEEE9push_backEOi >"${library}"

  run check

  [[ "${status}" -eq 0 ]]
}

@test "stdio, write, exit and abort fail, each named" {
  local name
  for name in printf puts fprintf fwrite fputs putchar write writev exit \
    _exit abort _Exit quick_exit atexit; do
    printf '%s\n' "${name}" >"${library}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${library}: imports ${name}" ]]
  done
}

@test "a libc function the edges do not need fails" {
  local name
  for name in getenv system fopen malloc free abort2 open stat ioctl; do
    printf '%s\n' "${name}" >"${library}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

@test "libc++'s streams fail, as they write" {
  local name
  for name in _ZNSt3__14coutE _ZNSt3__113basic_ostreamIcNS_11char_traitsIcEEE5writeEPKcl \
    _ZNSt3__18ios_base4InitC1Ev _ZNSt3__14cerrE; do
    printf '%s\n' "${name}" >"${library}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

@test "every import that fails is named" {
  printf '%s\n' memcpy printf write strlen >"${library}"

  run check

  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "${library}: imports printf" ]]
  [[ "${lines[1]}" == "${library}: imports write" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a name that merely contains an allowed one fails" {
  printf '%s\n' xmemcpy memcpy2 my_strlen >"${library}"

  run check

  [[ "${status}" -eq 1 ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

@test "a library nm cannot read fails" {
  printf '#!/bin/sh\nexit 1\n' >"${work}/nm"

  run check

  [[ "${status}" -ne 0 ]]
}

@test "the wrong number of arguments is a usage error" {
  run scripts/check-udev-imports.sh nm

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-udev-imports.sh <nm> <libudev.so.1>" ]]
}

@test "the real nm reads an actual shared library that imports only what is allowed" {
  printf 'int answer(void) { return 42; }\n' >"${work}/a.c"
  cc -shared -nostdlib -o "${work}/libudev.so.1" "${work}/a.c"

  run scripts/check-udev-imports.sh nm "${work}/libudev.so.1"

  [[ "${status}" -eq 0 ]]
}

@test "the real nm finds a forbidden import in an actual shared library" {
  printf 'int puts(const char *);\nint answer(void) { return puts("x"); }\n' >"${work}/a.c"
  cc -shared -nostdlib -o "${work}/libudev.so.1" "${work}/a.c"

  run scripts/check-udev-imports.sh nm "${work}/libudev.so.1"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"imports puts"* ]]
}
