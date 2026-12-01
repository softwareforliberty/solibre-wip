# Covers: seat-helper-split R5, R14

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
  program="${work}/helper"
}

teardown() {
  rm -rf "${work}"
}

# What both helpers' edges call.
common_imports() {
  printf '%s\n' _ITM_deregisterTMCloneTable _ITM_registerTMCloneTable \
    _ZNSt3__112basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE6appendEPKc \
    _ZNSt3__122__libcpp_verbose_abortEPKcz _ZNSt3__19to_stringEj _ZSt7nothrow \
    _ZdlPv _Znwm _ZnwmRKSt9nothrow_t __cxa_finalize __errno_location \
    __libc_start_main accept4 bcmp bind close fcntl fstat fstatat getpeername \
    getsockopt listen memchr memcmp memcpy memmove memset open openat poll \
    prctl pthread_sigmask read recvmsg sendmsg shutdown sigaddset \
    sigemptyset signalfd socket strerror strlen syscall umask unlink \
    unlinkat write
}

# The imports the built process helper has.
process_imports() {
  common_imports
  printf '%s\n' _exit chdir dup2 fork geteuid getdents kill pipe2 setgroups \
    setresgid setresuid setsid sigtimedwait waitid wmemchr
}

# The imports the built device helper has, with the sandbox archive's.
device_imports() {
  common_imports
  printf '%s\n' __stack_chk_fail fchmod fchmodat fchown fchownat ioctl \
    mkdirat readlinkat
}

check() {
  scripts/check-helper-imports.sh "$1" "${work}/nm" "${program}"
}

@test "the imports each built helper has pass, saying nothing" {
  process_imports >"${program}"
  run check process
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]

  device_imports >"${program}"
  run check device
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a program that imports nothing passes both lists" {
  : >"${program}"
  run check device
  [[ "${status}" -eq 0 ]]
  run check process
  [[ "${status}" -eq 0 ]]
}

@test "only the dynamic undefined symbols are read" {
  device_imports >"${program}"
  run check device
  [[ "$(cat "${work}/args")" == "-D --undefined-only ${program}" ]]
}

# Covers: seat-helper-split R14
@test "ioctl and the calls that make a folder or change its owner or mode fail the process list" {
  local name
  for name in ioctl mkdirat fchmod fchmodat fchown fchownat readlinkat; do
    printf '%s\n' "${name}" >"${program}"
    run check process
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${program}: imports ${name}" ]]
  done
}

# Covers: seat-helper-split R5
@test "fork, kill, setresuid and waitid each fail the device list, with the rest of the process calls" {
  local name
  for name in fork kill setresuid waitid _exit setsid setgroups setresgid chdir \
    dup2 pipe2 geteuid getdents sigtimedwait wmemchr; do
    printf '%s\n' "${name}" >"${program}"
    run check device
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${program}: imports ${name}" ]]
  done
}

# Covers: seat-helper-split R5
@test "the device list takes the sandbox archive's stack protector handler, and the process list does not" {
  printf '%s\n' __stack_chk_fail >"${program}"
  run check device
  [[ "${status}" -eq 0 ]]
  run check process
  [[ "${status}" -eq 1 ]]
}

@test "whatever else starts, signals or traces a process fails both lists, each named" {
  local name kind
  for kind in device process; do
    for name in vfork clone clone3 execve execv execvp execl execlp fexecve \
      posix_spawn posix_spawnp system popen killpg raise tgkill tkill \
      ptrace pthread_kill waitpid wait4 prlimit; do
      printf '%s\n' "${name}" >"${program}"
      run check "${kind}"
      [[ "${status}" -eq 1 ]]
      [[ "${output}" == "${program}: imports ${name}" ]]
    done
  done
}

@test "memfd and mapping calls fail both lists, as no helper links sealed memory" {
  local name kind
  for kind in device process; do
    for name in memfd_create mmap munmap ftruncate mremap; do
      printf '%s\n' "${name}" >"${program}"
      run check "${kind}"
      [[ "${status}" -eq 1 ]]
      [[ "${output}" == "${program}: imports ${name}" ]]
    done
  done
}

@test "stdio, the environment and the allocator of the C library fail both lists" {
  local name kind
  for kind in device process; do
    for name in printf puts fprintf fopen fwrite getenv setenv malloc free exit \
      abort atexit strtol sigprocmask; do
      printf '%s\n' "${name}" >"${program}"
      run check "${kind}"
      [[ "${status}" -eq 1 ]]
      [[ "${output}" == *"imports ${name}"* ]]
    done
  done
}

@test "libc++'s symbols and the allocation operators pass, and its streams fail" {
  printf '%s\n' _Znwm _Znam _ZdlPv _ZdaPv _ZdlPvm _ZdaPvm _ZnwmRKSt9nothrow_t \
    _ZSt7nothrow _ZNSt3__16vectorIiNS_9allocatorIiEEE9push_backEOi \
    >"${program}"
  run check device
  [[ "${status}" -eq 0 ]]

  local name
  for name in _ZNSt3__14coutE _ZNSt3__113basic_ostreamIcNS_11char_traitsIcEEE5writeEPKcl \
    _ZNSt3__18ios_base4InitC1Ev _ZNSt3__14cerrE; do
    printf '%s\n' "${name}" >"${program}"
    run check process
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

# Covers: desktop R10, Q6
@test "libc++'s std::filesystem, used through its error_code overloads, passes" {
  printf '%s\n' \
    _ZNSt3__14__fs10filesystem18directory_iteratorC1ERKNS1_4pathERNS_10error_codeENS1_17directory_optionsE \
    _ZNSt3__14__fs10filesystem18directory_iterator11__incrementEPNS_10error_codeE \
    _ZNSt3__14__fs10filesystem4path9__filenameEv \
    _ZNKSt3__14__fs10filesystem18directory_iterator13__dereferenceEv \
    _ZNKSt3__14__fs10filesystem4path10__filenameEv \
    >"${program}"
  local kind
  for kind in device process; do
    run check "${kind}"
    [[ "${status}" -eq 0 ]]
    [[ -z "${output}" ]]
  done
}

# Covers: desktop R10, Q6
@test "send and socketpair, the process helper's start gate, pass its list and fail the device's" {
  local name
  for name in send socketpair; do
    printf '%s\n' "${name}" >"${program}"
    run check process
    [[ "${status}" -eq 0 ]]
    run check device
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${program}: imports ${name}" ]]
  done
}

# Covers: desktop R10, Q6
@test "the file streams fail as the other streams do" {
  local name
  for name in _ZNSt3__114basic_ifstreamIcNS_11char_traitsIcEEEC1EPKcj \
    _ZNSt3__114basic_ofstreamIcNS_11char_traitsIcEEEC1EPKcj \
    _ZNSt3__113basic_fstreamIcNS_11char_traitsIcEEEC1Ev \
    _ZNSt3__119basic_istringstreamIcNS_11char_traitsIcEENS_9allocatorIcEEEC1Ej; do
    printf '%s\n' "${name}" >"${program}"
    run check process
    [[ "${status}" -eq 1 ]]
    [[ "${output}" == *"imports ${name}"* ]]
  done
}

@test "every import that fails is named" {
  printf '%s\n' memcpy vfork write ptrace strlen >"${program}"
  run check process
  [[ "${status}" -eq 1 ]]
  [[ "${lines[0]}" == "${program}: imports vfork" ]]
  [[ "${lines[1]}" == "${program}: imports ptrace" ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

@test "a name that merely contains an allowed one fails" {
  printf '%s\n' xmemcpy memcpy2 my_strlen >"${program}"
  run check device
  [[ "${status}" -eq 1 ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

@test "a program nm cannot read fails" {
  printf '#!/bin/sh\nexit 1\n' >"${work}/nm"
  run check process
  [[ "${status}" -ne 0 ]]
}

@test "a wrong argument count prints the usage and exits 2" {
  run scripts/check-helper-imports.sh device nm
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-helper-imports.sh <device|process> <nm> <program>" ]]

  run scripts/check-helper-imports.sh
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-helper-imports.sh <device|process> <nm> <program>" ]]

  run scripts/check-helper-imports.sh both nm "${program}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: check-helper-imports.sh <device|process> <nm> <program>" ]]

  run scripts/check-helper-imports.sh device nm "${program}" extra
  [[ "${status}" -eq 2 ]]
}

@test "the real nm reads an actual program that imports only what is allowed" {
  printf 'int main(void) { return 0; }\n' >"${work}/a.c"
  cc -nostdlib -Wl,-e,main -o "${work}/helper" "${work}/a.c"
  run scripts/check-helper-imports.sh device nm "${work}/helper"
  [[ "${status}" -eq 0 ]]
  run scripts/check-helper-imports.sh process nm "${work}/helper"
  [[ "${status}" -eq 0 ]]
}

@test "the real nm finds a forbidden import in an actual shared library" {
  printf 'int vfork(void);\nint answer(void) { return vfork(); }\n' >"${work}/a.c"
  cc -shared -nostdlib -o "${work}/helper" "${work}/a.c"
  run scripts/check-helper-imports.sh device nm "${work}/helper"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"imports vfork"* ]]
}
