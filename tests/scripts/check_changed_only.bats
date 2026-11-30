# Covers: gate-speed R5, R6

# The checks a commit run narrows to the changed files: the secrets scan, and
# ShellCheck, which also takes the files joined to a changed one by source
# lines. Each test works in a scratch repository with one commit, and runs the
# build image's tools in this container.

setup() {
  repo="${PWD}"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  # shellcheck disable=SC2329 # The gate's functions call this.
  dev() { "$@"; }
  cd "${BATS_TEST_TMPDIR}" || return
  git init -q repo
  cd repo || return
  git config user.email test@example.invalid
  git config user.name test
  cp "${repo}/.gitleaks.toml" .
  mkdir -p scripts lib tests
  printf '#!/bin/sh\necho clean\n' >scripts/clean.sh
  printf '#!/bin/sh\n# shellcheck source=lib/lib.sh\n. lib/lib.sh\nlib_hello\n' \
    >scripts/caller.sh
  printf '#!/bin/sh\nlib_hello() { echo hello; }\n' >lib/lib.sh
  printf '#!/bin/sh\necho alone\n' >scripts/alone.sh
  printf 'notes\n' >notes.txt
  git add -A
  git commit -qm start
  GATE_MODE=commit
}

# A token gitleaks' default rules find, made here so no file holds one.
token() {
  printf 'ghp_%s' "$(printf 'x7Kq2Lm9Pz4Rt6Vw1Ys3Bn8Cd5Fg0Hj2Kl4' | tr 'x' 'A')"
}

lint_files() {
  shell_lint_files scripts/clean.sh scripts/caller.sh lib/lib.sh \
    scripts/alone.sh
}

@test "a token in a changed file fails the scan" {
  printf 'key = "%s"\n' "$(token)" >>notes.txt
  run secrets_scan
  [[ "${status}" -ne 0 ]]
}

@test "a token in a new untracked file fails the scan" {
  printf 'key = "%s"\n' "$(token)" >new.txt
  run secrets_scan
  [[ "${status}" -ne 0 ]]
}

@test "a committed token is left to the full run, which finds it" {
  printf 'key = "%s"\n' "$(token)" >>notes.txt
  git commit -qam token
  echo more >>scripts/clean.sh
  run secrets_scan
  [[ "${status}" -eq 0 ]]
  GATE_MODE=all
  run secrets_scan
  [[ "${status}" -ne 0 ]]
}

@test "no change scans nothing and passes" {
  run secrets_scan
  [[ "${status}" -eq 0 ]]
}

@test "the scan reads the allowlist with the files' own paths" {
  mkdir -p build
  printf 'key = "%s"\n' "$(token)" >build/out.txt
  git add -f build/out.txt
  run secrets_scan
  [[ "${status}" -eq 0 ]]
}

@test "with no change ShellCheck checks nothing" {
  run lint_files
  [[ -z "${output}" ]]
}

@test "a changed script is checked alone when no source line joins it" {
  echo 'echo more' >>scripts/alone.sh
  run lint_files
  [[ "${output}" == scripts/alone.sh ]]
}

@test "a changed library is checked with the scripts that source it" {
  echo '# more' >>lib/lib.sh
  run lint_files
  [[ "${output}" == *lib/lib.sh* ]]
  [[ "${output}" == *scripts/caller.sh* ]]
  [[ "${output}" != *clean.sh* ]]
}

@test "a changed script is checked with the library it sources" {
  echo '# more' >>scripts/caller.sh
  run lint_files
  [[ "${output}" == *lib/lib.sh* ]]
  [[ "${output}" == *scripts/caller.sh* ]]
}

@test "a full run checks every shell file" {
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run lint_files
  [[ "$(wc -l <<<"${output}")" -eq 4 ]]
}

@test "a breach in a library's caller fails the lint of the changed library" {
  # shellcheck disable=SC2016 # The script under test holds the expansion.
  printf 'echo $undefined_var_with_no_quotes\n' >>scripts/caller.sh
  git commit -qam breach
  echo '# more' >>lib/lib.sh
  mapfile -t files < <(lint_files)
  run shell_lint "${files[@]}"
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *caller.sh* ]]
}

# Covers: gate-speed-2 R5
@test "the gate's shell files are every bats file under tests/ and the Bash profile" {
  mkdir -p tests/scripts tests/org.solibre.x/deep
  printf '@test "a" {\n  true\n}\n' >tests/scripts/a.bats
  printf '@test "b" {\n  true\n}\n' >tests/org.solibre.x/deep/b.bats
  local -a all
  mapfile -t all < <(files)
  run gate_shell_files "${all[@]}"
  [[ "${output}" == *tests/scripts/a.bats* ]]
  [[ "${output}" == *tests/org.solibre.x/deep/b.bats* ]]
  [[ "${output}" == *src/org.gnu.bash/profile* ]]
}

# Covers: gate-speed-2 R5
@test "a static run fails shell format on a bats file shfmt would reformat" {
  mkdir -p tests/scripts
  printf '@test "a" {\n  if true;  then\n    true\n  fi\n}\n' \
    >tests/scripts/a.bats
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=static
  run dev shfmt -d tests/scripts/a.bats
  [[ "${status}" -ne 0 ]]
}

# Covers: gate-speed-2 R5
@test "a static run lints a changed bats file and fails it on SC2016" {
  mkdir -p tests/scripts
  # shellcheck disable=SC2016 # The bats file holds the expansion.
  printf '@test "a" {\n  echo '"'"'$(date)'"'"'\n}\n' >tests/scripts/a.bats
  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=static
  run shell_lint_files scripts/clean.sh tests/scripts/a.bats
  [[ "${output}" == tests/scripts/a.bats ]]
  run shell_lint tests/scripts/a.bats
  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *SC2016* ]]
}

@test "no shell file to check passes" {
  run shell_lint
  [[ "${status}" -eq 0 ]]
}
