# Covers: display-core R8; scene-workers R15

# A stand-in for nm that prints the symbols in the file named by the program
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
  program="${work}/seat-helper"
}

teardown() {
  rm -rf "${work}"
}

# The imports the built helper has.
real_imports() {
  printf '%s\n' _ITM_deregisterTMCloneTable _ITM_registerTMCloneTable \
    _ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6appendEPKc \
    _ZNSt3__122__libcpp_verbose_abortEPKcz _ZNSt3__19to_stringEj _ZSt7nothrow \
    _ZdlPv _Znwm _ZnwmRKSt9nothrow_t __cxa_finalize __errno_location \
    __libc_start_main _exit accept4 bcmp bind chdir close dup2 fchmod fchmodat \
    fchown fchownat fcntl fork fstat fstatat getdents geteuid getpeername \
    getsockopt ioctl kill listen memchr memcmp memcpy memmove memset mkdirat \
    open openat pipe2 poll prctl pthread_sigmask read readlinkat recvmsg sendmsg \
    setgroups setresgid setresuid setsid shutdown sigaddset sigemptyset \
    signalfd sigtimedwait socket strerror strlen syscall umask unlink unlinkat \
    waitid write
}

check() {
  scripts/check-seat-imports.sh "${work}/nm" "${program}"
}

@test "the imports the built helper has pass, saying nothing" {
  real_imports >"${program}"

  run check

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a program that imports nothing passes" {
  : >"${program}"

  run check

  [[ "${status}" -eq 0 ]]
}

@test "only the dynamic undefined symbols are read" {
  real_imports >"${program}"

  run check

  [[ "$(cat "${work}/args")" == "-D --undefined-only ${program}" ]]
}

@test "capset's system call and prctl are allowed" {
  printf '%s\n' prctl syscall >"${program}"

  run check

  [[ "${status}" -eq 0 ]]
}

@test "libc++'s symbols and the allocation operators pass" {
  printf '%s\n' _Znwm _Znam _ZdlPv _ZdaPv _ZdlPvm _ZdaPvm _ZnwmRKSt9nothrow_t \
    _ZSt7nothrow _ZNSt3__16vectorIiNS_9allocatorIiEEE9push_backEOi \
    >"${program}"

  run check

  [[ "${status}" -eq 0 ]]
}

@test "whatever starts, signals or traces a process fails, each named" {
  local name
  for name in vfork clone clone3 execve execv execvp execl execlp fexecve \
    posix_spawn posix_spawnp system popen killpg raise tgkill tkill \
    ptrace pthread_kill waitpid wait4 prlimit; do
    printf '%s\n' "${name}" >"${program}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${program}: imports ${name}" ]]
  done
}

# Covers: scene-workers R15
@test "the process side's calls pass: starting, the child's identity and the sweep" {
  printf '%s\n' fork _exit setsid setgroups setresuid setresgid umask chdir \
    dup2 fcntl waitid read getdents pipe2 geteuid getpeername sigtimedwait \
    kill >"${program}"

  run check

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: scene-workers R15
@test "memfd and mapping calls fail, as the helper links no sealed memory" {
  local name
  for name in memfd_create mmap munmap ftruncate mremap; do
    printf '%s\n' "${name}" >"${program}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${program}: imports ${name}" ]]
  done
}

@test "stdio, the environment and the allocator of the C library fail" {
  local name
  for name in printf puts fprintf fopen fwrite getenv setenv malloc free exit \
    abort atexit strtol sigprocmask; do
    printf '%s\n' "${name}" >"${program}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

@test "libc++'s streams fail, as they write" {
  local name
  for name in _ZNSt3__14coutE _ZNSt3__113basic_ostreamIcNS_11char_traitsIcEEE5writeEPKcl \
    _ZNSt3__18ios_base4InitC1Ev _ZNSt3__14cerrE; do
    printf '%s\n' "${name}" >"${program}"

    run check

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

@test "every import that fails is named" {
  printf '%s\n' memcpy vfork write ptrace strlen >"${program}"

  run check

  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "${program}: imports vfork" ]]
  [[ "${lines[1]}" == "${program}: imports ptrace" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a name that merely contains an allowed one fails" {
  printf '%s\n' xmemcpy memcpy2 my_strlen >"${program}"

  run check

  [[ "${status}" -eq 1 ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

@test "a program nm cannot read fails" {
  printf '#!/bin/sh\nexit 1\n' >"${work}/nm"

  run check

  [[ "${status}" -ne 0 ]]
}

@test "the wrong number of arguments is a usage error" {
  run scripts/check-seat-imports.sh nm

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-seat-imports.sh <nm> <seat-helper>" ]]
}

@test "the real nm reads an actual program that imports only what is allowed" {
  printf 'int main(void) { return 0; }\n' >"${work}/a.c"
  cc -nostdlib -Wl,-e,main -o "${work}/seat-helper" "${work}/a.c"

  run scripts/check-seat-imports.sh nm "${work}/seat-helper"

  [[ "${status}" -eq 0 ]]
}

@test "the real nm finds a forbidden import in an actual shared library" {
  printf 'int vfork(void);\nint answer(void) { return vfork(); }\n' >"${work}/a.c"
  cc -shared -nostdlib -o "${work}/seat-helper" "${work}/a.c"

  run scripts/check-seat-imports.sh nm "${work}/seat-helper"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"imports vfork"* ]]
}
