# Covers: display-core Q4

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

# Writes the text, with backslash escapes expanded, to a file of the given
# name.
write() {
  printf '%b' "$2" >"${work}/$1"
}

@test "a file of code counts every line of it" {
  write a.cc 'int a;\nint b;\nint c;\n'

  run scripts/count-code-lines.sh "${work}/a.cc"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 3 ]]
}

@test "blank lines and lines of white space are not counted" {
  write a.cc 'int a;\n\n   \n\t\nint b;\n'

  run scripts/count-code-lines.sh "${work}/a.cc"

  [[ "${output}" == 2 ]]
}

@test "comment lines are not counted, and a trailing comment does not make a line two" {
  write a.cc '// A comment.\n  // Indented.\nint a;  // Trailing.\n/// Doc.\n'

  run scripts/count-code-lines.sh "${work}/a.cc"

  [[ "${output}" == 1 ]]
}

@test "preprocessor lines are not counted" {
  write a.h '#ifndef X_H_\n#define X_H_\n#include <string>\n  #  include "a.h"\nint a;\n#endif  // X_H_\n'

  run scripts/count-code-lines.sh "${work}/a.h"

  [[ "${output}" == 1 ]]
}

@test "lines of closing braces, brackets and semicolons alone are not counted" {
  write a.cc 'int f() {\n  if (x) {\n    y();\n  }\n}\n};\n  });\n]\n'

  run scripts/count-code-lines.sh "${work}/a.cc"

  [[ "${output}" == 3 ]]
}

@test "a line with code after a closing brace is counted" {
  write a.cc '} else {\n}  // end\n'

  run scripts/count-code-lines.sh "${work}/a.cc"

  [[ "${output}" == 1 ]]
}

@test "the total is over all the files given" {
  write a.cc 'int a;\nint b;\n'
  write b.cc 'int c;\n'

  run scripts/count-code-lines.sh "${work}/a.cc" "${work}/b.cc"

  [[ "${output}" == 3 ]]
}

@test "no file counts nothing" {
  run scripts/count-code-lines.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == 0 ]]
}

@test "a file that cannot be read is an error" {
  run scripts/count-code-lines.sh "${work}/missing.cc"

  [[ "${status}" -eq 2 ]]
}
