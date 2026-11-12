# Covers: gui-toolchain R1, R2, R3, R4, R5, R42, R46
#
# Compiles small programs with the toolchain's flags, as the build does, into
# a temporary folder. Needs `make build` first and the volume of intermediate
# files. The programs run only where the container is x86-64, the amd64 image
# on any host, through musl's loader.

setup_file() {
  work="$(mktemp -d)"
  bundles=build/obj/bundles
  make -s _print-cxx-flags >"${work}/cxx-flags"
  make -s _print-target-link-flags >"${work}/link-flags"
  export work bundles
  # The native runtime is built on demand where its source is, as the native
  # test programs' build does; elsewhere it is whatever an earlier run made.
  if [[ -f vendor/libraries/org.llvm.libcxx/src/.get-version ]]; then
    make -s _libcxx-native >/dev/null 2>&1 || true
  fi
  cat >"${work}/at.cc" <<'SOURCE'
#include <cstddef>
#include <vector>

int main() {
  std::vector<int> empty;
  return empty.at(0);
}
SOURCE
  cat >"${work}/index.cc" <<'SOURCE'
#include <cstddef>
#include <vector>

int main() {
  std::vector<int> three(3);
  volatile std::size_t index = 5;
  return three[index];
}
SOURCE
}

teardown_file() {
  rm -rf "${work}"
}

# Compiles a source with the target's flags and ends in the compiler's status.
# Usage: target_cxx <flags>... <source> [-o <program>]
target_cxx() {
  local cxx_flags
  read -r -a cxx_flags <"${work}/cxx-flags"
  clang++-18 --config=build/obj/settings/target-cxx.cfg "${cxx_flags[@]}" -O2 "$@"
}

# Reads the link flags into the array of that name.
read_link_flags() {
  read -r -a link_flags <"${work}/link-flags"
}

# Links a program with the target's link flags and the runtime.
link_program() {
  local link_flags
  read_link_flags
  target_cxx "${work}/$1.cc" -o "${work}/$1" "${link_flags[@]}" -nostdlib++ -lc++
}

# Where an amd64 program can run: x86-64 containers only.
require_x86_64() {
  [[ "$(uname -m)" == x86_64 ]] || skip "needs an x86-64 container"
}

# Runs a program of the work folder through musl's loader, with the runtime's
# bundle folder as its library path.
run_program() {
  run "${bundles}/org.libc.musl/libc.so" \
    --library-path "${bundles}/org.llvm.libcxx" "${work}/$1"
}

# Fails when the symbol is a whole word of the last command's output.
has_symbol() {
  grep -qw -- "$1" <<<"${output}"
}

# Writes a source and checks it fails to compile with the message.
rejects() {
  printf '%s\n' "$1" >"${work}/reject.cc"
  run target_cxx -fsyntax-only "${work}/reject.cc"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"$2"* ]]
}

# Writes a source and checks the native compiler refuses it with the message.
native_rejects() {
  printf '%s\n' "$1" >"${work}/reject.cc"
  run native_cxx -fsyntax-only "${work}/reject.cc"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"$2"* ]]
}

@test "throw fails to compile" {
  rejects 'int main() { throw 1; }' "cannot use 'throw' with exceptions disabled"
}

@test "try and catch fail to compile" {
  rejects 'int main() { try { return 1; } catch (...) { return 2; } }' \
    "cannot use 'try' with exceptions disabled"
}

@test "typeid fails to compile" {
  rejects '#include <typeinfo>
int main() { return typeid(int).name() == nullptr; }' "requires -frtti"
}

@test "a downcast with dynamic_cast fails to compile" {
  rejects 'struct A { virtual ~A() = default; };
struct B : A {};
B* Down(A* a) { return dynamic_cast<B*>(a); }' "requires -frtti"
}

@test "an upcast with dynamic_cast compiles" {
  printf '%s\n' 'struct A { virtual ~A() = default; };
struct B : A {};
A* Up(B* b) { return dynamic_cast<A*>(b); }' >"${work}/upcast.cc"

  run target_cxx -fsyntax-only "${work}/upcast.cc"

  [[ "${status}" -eq 0 ]]
}

@test "a program links against the runtime, with the loader as its interpreter" {
  run link_program at
  [[ "${status}" -eq 0 ]]

  run readelf -l "${work}/at"
  [[ "${output}" =~ Requesting\ program\ interpreter:\ ([^]]+)\] ]]
  interpreter="${BASH_REMATCH[1]}"
  [[ "${interpreter}" == */org.libc.musl/1/ld-musl-x86_64.so.1 ]]
  read_link_flags
  [[ " ${link_flags[*]} " == *" -Wl,--dynamic-linker=${interpreter} "* ]]

  run readelf -d "${work}/at"
  [[ "${output}" == *"(NEEDED)"*"[libc++.so.1]"* ]]
  [[ "${output}" == *"[libc.so]"* ]]
  [[ "${output}" != *libstdc++* && "${output}" != *libc++abi* ]]
  [[ "${output}" =~ \(RUNPATH\)[^[]*\[([^]]+)\] ]]
  [[ "${BASH_REMATCH[1]}" == */org.llvm.libcxx/1 ]]
}

@test "a program imports and defines none of the exception symbols" {
  link_program at

  run llvm-nm-18 "${work}/at"
  [[ "${status}" -eq 0 ]]
  for symbol in __cxa_throw __cxa_allocate_exception __cxa_begin_catch \
    __gxx_personality_v0 _Unwind_Resume; do
    ! has_symbol "${symbol}" || return 1
  done
}

@test "the runtime is one shared library without the exception symbols" {
  run llvm-nm-18 -D --defined-only "${bundles}/org.llvm.libcxx/libc++.so.1"
  [[ "${status}" -eq 0 ]]
  has_symbol __cxa_pure_virtual
  for symbol in __cxa_throw __cxa_allocate_exception __cxa_begin_catch \
    __gxx_personality_v0 _Unwind_Resume; do
    ! has_symbol "${symbol}" || return 1
  done
  [[ ! -e "${bundles}/org.llvm.libcxx/libc++abi.so.1" ]]
  [[ ! -e build/obj/libcxx/prefix/lib/libc++.a ]]
  [[ ! -e build/obj/libcxx/prefix/lib/libc++abi.a ]]
}

@test "a call the library reports by throwing ends the process with SIGABRT" {
  require_x86_64
  link_program at

  run_program at

  [[ "${status}" -eq 134 ]]
}

@test "a failed hardening check ends the process with SIGILL" {
  require_x86_64
  link_program index

  run_program index

  [[ "${status}" -eq 132 ]]
}

# Native programs (R46): the same sources, the flags of _print-cxx-flags and
# the runtime built for the container's own architecture, with no sanitizer.

native_runtime=build/obj/libcxx-native/prefix/lib/libc++.so.1

# Skips unless the native runtime exists and was built for this container's
# architecture, as the amd64 image shares the volume with the host's.
require_native() {
  [[ -f "${native_runtime}" ]] || skip "the native runtime is not built"
  local machine
  case "$(uname -m)" in
    x86_64) machine="X86-64" ;;
    aarch64) machine="AArch64" ;;
    *) skip "unknown architecture" ;;
  esac
  readelf -h "${native_runtime}" | grep -q "Machine:.*${machine}" \
    || skip "the native runtime is for another architecture"
}

native_cxx() {
  local cxx_flags
  read -r -a cxx_flags <"${work}/cxx-flags"
  clang++-18 --config=build/obj/settings/native-cxx.cfg "${cxx_flags[@]}" -O2 "$@"
}

native_link() {
  native_cxx "${work}/$1.cc" -o "${work}/native-$1" -nostdlib++ -lc++
}

# The signal a failed hardening check raises: the architecture's trap.
trap_status() {
  case "$(uname -m)" in
    x86_64) echo 132 ;; # SIGILL
    *) echo 133 ;;      # SIGTRAP
  esac
}

# Covers: gui-toolchain R46, R2
@test "native: throw, try, typeid and a downcast fail to compile" {
  require_native
  native_rejects 'int main() { throw 1; }' \
    "cannot use 'throw' with exceptions disabled"
  native_rejects 'int main() { try { return 1; } catch (...) { return 2; } }' \
    "cannot use 'try' with exceptions disabled"
  native_rejects '#include <typeinfo>
int main() { return typeid(int).name() == nullptr; }' "requires -frtti"
  native_rejects 'struct A { virtual ~A() = default; };
struct B : A {};
B* Down(A* a) { return dynamic_cast<B*>(a); }' "requires -frtti"
}

# Covers: gui-toolchain R46, R3
@test "native: a program imports and defines none of the exception symbols" {
  require_native
  native_link at

  run llvm-nm-18 "${work}/native-at"
  [[ "${status}" -eq 0 ]]
  for symbol in __cxa_throw __cxa_allocate_exception __cxa_begin_catch \
    __gxx_personality_v0 _Unwind_Resume; do
    ! has_symbol "${symbol}" || return 1
  done
}

# Covers: gui-toolchain R46, R4
@test "native: a call the library reports by throwing ends the process with SIGABRT" {
  require_native
  native_link at

  run "${work}/native-at"

  [[ "${status}" -eq 134 ]]
}

# Covers: gui-toolchain R46, R4
@test "native: a failed hardening check ends the process with the architecture's trap" {
  require_native
  native_link index

  run "${work}/native-index"

  [[ "${status}" -eq "$(trap_status)" ]]
}
