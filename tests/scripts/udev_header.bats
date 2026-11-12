# Covers: gui-toolchain R1, R17

header_dir=src/org.solibre.udev

# The names libudev.map exports, one per line.
exports() {
  sed -n 's/^[[:space:]]*\(udev_[a-z_]*\);$/\1/p' "${header_dir}/libudev.map"
}

# The names libudev.h declares, one per line: the identifier before the "(" of
# each declaration marked for export, which the preprocessor shows as the
# attribute the marker stands for.
declared() {
  clang-18 -E -P -x c "${header_dir}/libudev.h" \
    | tr '\n' ' ' | grep -oE 'visibility\("default"\)\)\) [^;]*;' \
    | sed -E 's/^visibility\("default"\)\)\) //; s/^[^(]*[ *]([a-z_]+)\(.*$/\1/'
}

@test "libudev.h compiles as C99 with every warning an error" {
  printf '#include "libudev.h"\nint probe(void);\nint probe(void) { return 0; }\n' \
    >"${BATS_TEST_TMPDIR}/probe.c"

  run clang-18 -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only \
    -I"${header_dir}" "${BATS_TEST_TMPDIR}/probe.c"

  [[ "${status}" -eq 0 ]]
}

@test "libudev.h compiles with GCC as C99 too, and the list macro walks a list" {
  cat >"${BATS_TEST_TMPDIR}/probe.c" <<'C'
#include "libudev.h"

int probe(struct udev_list_entry *first);
int probe(struct udev_list_entry *first)
{
	struct udev_list_entry *entry;
	int count = 0;

	udev_list_entry_foreach(entry, first)
		count++;
	return count;
}
C

  run gcc -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only \
    -I"${header_dir}" "${BATS_TEST_TMPDIR}/probe.c"

  [[ "${status}" -eq 0 ]]
}

@test "libudev.h declares every function unmangled for C++" {
  local name
  {
    printf '#include "libudev.h"\nextern const void *const probe[];\n'
    printf 'const void *const probe[] = {\n'
    while read -r name; do
      printf '  reinterpret_cast<const void *>(&%s),\n' "${name}"
    done < <(declared)
    printf '};\n'
  } >"${BATS_TEST_TMPDIR}/probe.cc"

  run g++ -std=c++17 -Wall -Wextra -Werror -I"${header_dir}" \
    -c -o "${BATS_TEST_TMPDIR}/probe.o" "${BATS_TEST_TMPDIR}/probe.cc"

  [[ "${status}" -eq 0 ]]
  run nm "${BATS_TEST_TMPDIR}/probe.o"
  [[ "${output}" == *" U udev_new"* ]]
  [[ "${output}" != *" U _Z"*udev* ]]
  [[ "$(grep -c ' U udev_' <<<"${output}")" -eq "$(declared | wc -l)" ]]
}

@test "libudev.h declares exactly the functions the version script exports" {
  run diff <(exports | sort) <(declared | sort)

  [[ "${status}" -eq 0 ]]
  [[ -n "$(exports)" ]]
}

@test "the version script exports only those names and hides the rest" {
  run grep -E '^[[:space:]]*(local:|\*;)' "${header_dir}/libudev.map"

  [[ "${lines[0]}" == *"local:" ]]
  [[ "${lines[1]}" == *"*;" ]]
}
