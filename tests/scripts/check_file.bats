# Covers: gate-check-file; two-instances R5, R19

bats_require_minimum_version 1.5.0

# scripts/check-file formats and lints the files it's given, as each one is
# written: the gate's per-file checks, rewriting the format rather than
# reporting it. Each test works in a scratch repository and runs the build
# image's tools in this container, where the steps would run them.

setup() {
  repo="${PWD}"
  # The script sets the gate's options and exit trap, which would hide a
  # failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check-file
  # Back to bats' own options, which the script's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  calls="${BATS_TEST_TMPDIR}/calls"
  # shellcheck disable=SC2329 # The script's functions call this.
  instance::open() {
    printf 'open %s\n' "$*" >>"${calls}"
    return "${OPEN_STATUS:-0}"
  }
  # shellcheck disable=SC2329 # The script's functions call this.
  dev() {
    printf 'dev %s\n' "$*" >>"${calls}"
    "$@"
  }
  cd "${BATS_TEST_TMPDIR}" || return
  git init -q repo
  cd repo || return
  cp "${repo}/.clang-format" "${repo}/.shellcheckrc" "${repo}/.editorconfig" .
  printf 'build/\n' >.gitignore
  mkdir -p scripts src build
}

# Writes a Bash script that leaves its $1 unquoted, which ShellCheck flags.
unquoted_script() {
  # shellcheck disable=SC2016 # The $1 is the script's, never expanded here.
  printf '#!/usr/bin/env bash\necho $1\n' >"$1"
}

@test "a shell script is formatted in place, and passes quietly" {
  printf '#!/usr/bin/env bash\nif true;  then\necho hi\nfi\n' \
    >scripts/tidy.sh
  run main scripts/tidy.sh
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(cat scripts/tidy.sh)" == $'#!/usr/bin/env bash\nif true; then\n  echo hi\nfi' ]]
}

@test "a shell script with no extension is found by its #! line" {
  unquoted_script scripts/tool
  run main scripts/tool
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> shell lint failed:'*'SC2086'* ]]
}

@test "a file a shell script names in a source directive is linted with it" {
  printf '# shellcheck shell=bash\n# shellcheck disable=SC2034\nlib_value=1\n' \
    >scripts/lib.sh
  # shellcheck disable=SC2016 # The script's own expansion, never done here.
  printf '#!/usr/bin/env bash\n# shellcheck source=scripts/lib.sh\nsource "${0%%/*}/lib.sh"\necho "${lib_value}"\n' \
    >scripts/tool
  run main scripts/tool
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

@test "a lint problem fails, naming the check, and every file is still checked" {
  unquoted_script scripts/bad.sh
  printf 'import os\n' >tool.py
  run main scripts/bad.sh tool.py
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> shell lint failed:'* ]]
  [[ "${output}" == *'==> python lint failed:'*'F401'* ]]
}

@test "a Python file is formatted in place" {
  printf 'x=[1,2]\n' >tool.py
  run main tool.py
  [[ "${status}" -eq 0 ]]
  [[ "$(cat tool.py)" == 'x = [1, 2]' ]]
}

@test "a C file is formatted to .clang-format, and a risky call fails" {
  printf '#include <string.h>\nvoid f(char *d,const char *s){strcpy(d,s);}\n' \
    >src/copy.c
  run main src/copy.c
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> c risky functions failed:'*'strcpy'* ]]
  [[ "$(cat src/copy.c)" == *'void f(char *d, const char *s)'* ]]
}

@test "a TOML file is formatted in place" {
  printf 'a =  1\n' >tool.toml
  run main tool.toml
  [[ "${status}" -eq 0 ]]
  [[ "$(cat tool.toml)" == 'a = 1' ]]
}

@test "a YAML file is linted strictly" {
  printf 'a: 1\n' >tool.yaml
  run main tool.yaml
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> yaml lint failed:'*'document-start'* ]]
}

@test "a Dockerfile is formatted in place" {
  printf 'FROM scratch\ncopy a /a\n' >Dockerfile
  run main Dockerfile
  [[ "${status}" -eq 0 ]]
  [[ "$(cat Dockerfile)" == *'COPY a /a'* ]]
}

@test "the Makefile is linted with checkmake" {
  printf 'build:\n\ttrue\n' >Makefile
  run main Makefile
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'==> make lint failed:'*'phony'* ]]
}

@test "an ignored file and a file no check covers pass untouched" {
  printf '#!/usr/bin/env bash\nif true;  then\necho hi\nfi\n' >build/gen.sh
  printf 'notes\n' >notes.txt
  run main build/gen.sh notes.txt
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(cat build/gen.sh)" == *'if true;  then'* ]]
  [[ "$(cat notes.txt)" == 'notes' ]]
  run ! grep -q 'build/gen.sh' "${calls}"
}

@test "a file whose extension is never shell isn't sent to shfmt to sort" {
  printf '# Notes\n' >notes.md
  printf '{}\n' >data.json
  printf 'notes\n' >notes.txt
  run main notes.md data.json notes.txt
  [[ "${status}" -eq 0 ]]
  run ! grep -q 'shfmt -f' "${calls}"
}

# Covers: two-instances R5
@test "the files are checked as steps of the checkout's instance, opened once as a command" {
  printf '#!/usr/bin/env bash\necho hi\n' >scripts/tidy.sh

  main scripts/tidy.sh

  [[ "$(grep -c '^open ' "${calls}")" -eq 1 ]]
  [[ "$(head -n 1 "${calls}")" == 'open command' ]]
  grep -q '^dev ' "${calls}"
}

# A file is never passed unchecked: an instance that isn't running is made to
# run, as for any command, and one that cannot be opened fails the run.
@test "with no instance running it is opened, not skipped, so no file passes unchecked" {
  run grep -c -e '--if-running' "${repo}"/scripts/check-file
  [[ "${output}" -eq 0 ]]
}

@test "an instance that cannot be opened fails the run with its status, and checks nothing" {
  OPEN_STATUS=7
  unquoted_script scripts/bad.sh
  run main scripts/bad.sh
  [[ "${status}" -eq 7 ]]
  run ! grep -q '^dev ' "${calls}"
}

@test "the checks start no image build and no container: the instance's open does" {
  printf '#!/usr/bin/env bash\necho hi\n' >scripts/tidy.sh
  main scripts/tidy.sh
  run ! grep -q 'docker\|build-image' "${calls}"
}

@test "a file a shell script names in a source directive is linted with the files that file names too" {
  printf '# shellcheck shell=bash\n# shellcheck disable=SC2034\nlib_value=1\n' \
    >scripts/inner.sh
  # shellcheck disable=SC2016 # The script's own expansion, never done here.
  printf '# shellcheck shell=bash\n# shellcheck source=scripts/inner.sh\nsource "${BASH_SOURCE[0]%%/*}/inner.sh"\n' \
    >scripts/lib.sh
  # shellcheck disable=SC2016 # The script's own expansion, never done here.
  printf '#!/usr/bin/env bash\n# shellcheck source=scripts/lib.sh\nsource "${0%%/*}/lib.sh"\necho "${lib_value}"\n' \
    >scripts/tool
  run main scripts/tool
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  [[ "$(directive_sources scripts/tool | tr '\n' ' ')" == 'scripts/lib.sh scripts/inner.sh ' ]]
}
