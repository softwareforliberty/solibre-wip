# shellcheck shell=bash
#
# Task: lints the shell files with ShellCheck, through its cache
#
# The shell files, as shfmt finds them, and ShellCheck over them with the
# files each sources, skipping a file clean before with the same inputs.
# A commit run lints the files it changes and those that source them.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash, scripts/on-file-write/check-one-file.bash.
#
# Guides: languages/BASH
# Gate check: shell lint
# Gate check: shell format
# Gate check: shell files

# Prints where a source line of the file may mean its path: the top of the
# checkout when the path exists there, else the file's folder, else both, so a
# deleted file is found.
sourced_candidates() {
  local top beside
  top="$(normalized_path "$2")"
  beside="$(normalized_path "$(dirname -- "$1")/$2")"
  if [[ -e "${top}" ]]; then
    printf '%s\n' "${top}"
  elif [[ -e "${beside}" ]]; then
    printf '%s\n' "${beside}"
  else
    printf '%s\n%s\n' "${top}" "${beside}"
  fi
}

# Prints the paths the given shell file sources (lint-test-caches R14): the
# path each of its `# shellcheck source=` directives names, other than
# /dev/null, and, on a source or . line under no directive, its path when it
# is a constant string. A path built at run time sources nothing.
sourced_paths() {
  local file="$1" line word path named=() lines=()
  local -a words
  local -r source_line='^[[:space:]]*(source|\.)[[:space:]]+([^[:space:];|&]+)'
  mapfile -t lines <"$1"
  for line in "${lines[@]}"; do
    if [[ "${line}" =~ ^[[:space:]]*#[[:space:]]*shellcheck[[:space:]] ]]; then
      read -ra words <<<"${line}"
      for word in "${words[@]}"; do
        [[ "${word}" != source=* ]] || named+=("${word#source=}")
      done
    elif [[ "${line}" =~ ${source_line} ]]; then
      if ((${#named[@]} == 0)); then
        word="${BASH_REMATCH[2]}"
        word="${word#[\"\']}"
        word="${word%[\"\']}"
        [[ "${word}" == *[\$\`*?\(\)]* ]] || named+=("${word}")
      fi
      for path in "${named[@]}"; do
        [[ "${path}" == /dev/null ]] || sourced_candidates "${file}" "${path}"
      done
      named=()
    elif [[ ! "${line}" =~ ^[[:space:]]*(#|$) ]]; then
      named=()
    fi
  done
}

# Prints the given shell files that ShellCheck checks in this run: every one in
# a full run, and otherwise the changed ones and every shell file that sources,
# directly or through any number of files, a changed shell file or a path the
# commit deletes, not the files a changed file sources (R14). ShellCheck's
# result for a file doesn't depend on what else it is given (R15).
# Globals:
#   GATE_MODE
shell_lint_files() {
  if [[ "${GATE_MODE}" == all ]]; then
    printf '%s\n' "$@"
    return
  fi
  local -A picked=() sourced_by=() targets=()
  local file path grown=1
  while IFS= read -r file; do
    [[ -z "${file}" ]] || targets[${file}]=1
  done < <(
    changed_files
    deleted_files
  )
  for file; do
    [[ -z "${targets[${file}]+set}" ]] || picked[${file}]=1
    sourced_by[${file}]="$(sourced_paths "${file}")"
  done
  while ((grown)); do
    grown=0
    for file; do
      [[ -z "${picked[${file}]+set}" ]] || continue
      while IFS= read -r path; do
        [[ -n "${path}" && -n "${targets[${path}]+set}" ]] || continue
        picked[${file}]=1
        targets[${file}]=1
        grown=1
        break
      done <<<"${sourced_by[${file}]}"
    done
  done
  for file; do
    [[ -z "${picked[${file}]+set}" ]] || printf '%s\n' "${file}"
  done
}

# Prints the shell files shell format checks among the given files: those
# shfmt finds by extension or #! line, then the
# Bash bundle's profile, which has neither (gate-speed-2 R5).
gate_shell_files() {
  dev shfmt -f "$@" || return
  printf '%s\n' "${BASH_DIR}/profile"
}

# Fills the caller's shell_files with the shell files among the given files.
# Needs the gate container, so it runs after the image is built; a failure to
# list them says so and fails, rather than leaving a list that checks nothing.
# Only stdout is the list: the step's stderr, such as a long-step line, goes
# straight to the terminal.
shell_files_listed() {
  local listing
  if ! listing="$(gate_shell_files "$@")"; then
    printf 'could not list the shell files\n' >&2
    return 1
  fi
  # shellcheck disable=SC2034 # The caller's list, which it reads.
  mapfile -t shell_files <<<"${listing}"
}

# Prints the given shell file and, after it on the same line, every file it
# sources, directly or through any number of others, as sourced_paths finds
# them, so a missing one is named too.
# Globals:
#   sourced_by (the caller's: what each file read so far sources)
sourced_closure_line() {
  local -A seen=()
  local -a queue=("$1") line=("$1")
  local file path
  while ((${#queue[@]} > 0)); do
    file="${queue[0]}"
    queue=("${queue[@]:1}")
    if [[ -z "${sourced_by[${file}]+set}" ]]; then
      sourced_by[${file}]=''
      [[ ! -f "${file}" ]] || sourced_by[${file}]="$(sourced_paths "${file}")"
    fi
    while IFS= read -r path; do
      [[ -n "${path}" && -z "${seen[${path}]+set}" ]] || continue
      seen[${path}]=1
      line+=("${path}")
      queue+=("${path}")
    done <<<"${sourced_by[${file}]}"
  done
  printf '%s\n' "${line[*]}"
}

# Lints the given shell files with ShellCheck, which reads the files each
# sources (-x), so its result for a file is the full run's (lint-test-caches
# R15); none passes. Each file is linted on its own, several at once, through
# scripts/lib/shellcheck-with-cache.sh, which skips one found clean before with
# the same contents, sourced files and settings.
# Globals:
#   SHELLCHECK_CACHE
shell_lint() {
  (($# > 0)) || return 0
  local -A sourced_by=()
  local -a lines=()
  local file
  for file; do
    lines+=("$(sourced_closure_line "${file}")")
  done
  # xargs -L1 splits each line on blanks, which no shell file's path holds.
  # shellcheck disable=SC2016 # The step's shell expands these.
  dev_lint env SHELLCHECK_CACHE="${SHELLCHECK_CACHE}" sh -c '
    printf "%s\n" "$@" | xargs -P "$(nproc)" -L 1 sh scripts/lib/shellcheck-with-cache.sh' \
    sh "${lines[@]}"
}
