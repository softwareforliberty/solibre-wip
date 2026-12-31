# shellcheck shell=bash
#
# Task: lints the C++ sources with clang-tidy, through its shared cache
#
# clang-tidy over the C++ sources the native compile can build, each with
# its program's flags, skipping a source clean before with the same inputs;
# and, in --only quick runs, the sources it refused, until they lint clean.
#
# When:    on every commit, and in --all, --static and --only quick runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash, scripts/by-hand/run-clang-tidy-on-files.sh.
#
# Guides: languages/BASH
# Gate check: c++ lint
# Gate check: refused c++ lint

# The lock the lints of one checkout take while make prints their flags
# (lint_flags_locked).
readonly LINT_FLAGS_LOCK='build/lint-flags.lock'

# Prints the name of this checkout as an owner of the shared clang-tidy
# cache: its suffix without the leading "-", or main for a main checkout.
# Globals:
#   CHECKOUT_SUFFIX
tidy_owner() {
  printf '%s\n' "${CHECKOUT_SUFFIX:+${CHECKOUT_SUFFIX#-}}" | sed 's/^$/main/'
}

# Lints the given C++ sources with clang-tidy, each with the include folders
# and macros the Makefile compiles it with (lint-flags R1): make prints them
# (_print-lint-flags) for every kind of test program, fuzz harness and speed
# program, with their sources. A source several of them compile takes the
# narrowest, the one of fewest flags; one none compiles, such as a program's
# main.cc, takes the widest of the nearest folder that holds one, with the
# gate's own include folders and macros after them (CXX_INCLUDES), as the
# programs' own builds give them more (lint-flags R2).
# Every source also takes the native runtime's config and the language and
# warning flags the Makefile gives every C++ file. A header is linted through
# the sources that include it. The gate's step (check_cxx_lint) skips it when
# the change touches none of CXX_LINT_INPUTS;
# scripts/by-hand/run-clang-tidy-on-files.sh lints the files it is given.
cxx_lint_files() {
  local flags=()
  local -A group_flags=() group_sources=()
  cxx_lint_prepare "$@" || return 1
  [[ -z "${LINT_SCOPE}" ]] || printf 'c++ lint: looks up %s\n' "${LINT_SCOPE}"
  cxx_lint_run
}

# The first part of cxx_lint_files: builds what the flags name, which runs
# make in the build tree, and plans the groups. Sets the caller's flags,
# group_flags and group_sources, and TIDY_IMAGE_ID; leaves no group when no
# C++ source is given.
# Arguments:
#   cxx_lint_files'.
cxx_lint_prepare() {
  local sources=() file flags_line plan
  LINT_RECORD_NEW=''
  LINT_WHOLE=1
  LINT_SCOPE=''
  for file; do
    [[ "${file}" != *.cc ]] || sources+=("${file}")
  done
  ((${#sources[@]} > 0)) || return 0
  plan="$(mktemp "${CLEANUP_DIR}/lint-flags.XXXXXX")" || return 1
  lint_flags_locked lint_flags "${plan}" || return 1
  read -ra flags <<<"${flags_line}"
  lint_plan "${plan}" "${sources[@]}" || return 1
  rm -f -- "${plan}"
  [[ -z "${TIDY_OWNER}" ]] || lint_since_record
}

# The record of this checkout's last c++ lint that found nothing, from the
# gate: the image's packages, the tree it linted and each source's flags
# (lint-test-caches R28). Its lines are tab-separated: "t" and the tree,
# "i" and the packages' id, "c" and the flags every source takes, "g", a
# group and its flags, and "s", a source and its group.
lint_record_path() {
  printf '%s\n' "${VIBES_GATE_CHECKOUT:-.}/build/lint-passed"
}

# The lint's inputs under src/ and tests/ that a source's .d file doesn't
# name, as they change every source's settings or the headers the build
# makes from them (R28): a change to one looks up every source. Markdown
# and Doxyfiles no compile reads.
readonly LINT_WHOLE_INPUTS=('*.kdl' '*.svg' '*.mk' '*.py' '*/.clang-tidy'
  '*/.clang-format')
readonly LINT_UNREAD=('*.md' '*/Doxyfile')
# The lint's inputs that only run its jobs and keep its cache's owners,
# which change no finding: a change to one runs the lint, of the sources a
# commit reaches, not every source's. A change to the pool once had a
# commit look up all 911 sources and lint 230 again, beside its tests, for
# a 56-minute gate (files-app, 2026-12-28).
readonly LINT_TOOLING=('scripts/lib/clang-tidy-pool.bash'
  'scripts/lib/run-in-a-job-slot.sh' 'scripts/lib/clang-tidy-cache-owners.sh')

# Writes what the record holds for this run's plan and the tree given.
# Globals:
#   flags, group_flags, group_sources (the caller's), TIDY_IMAGE_ID
lint_record() {
  local name source
  printf 't\t%s\ni\t%s\nc\t%s\n' "$1" "${TIDY_IMAGE_ID}" "${flags[*]}"
  for name in "${!group_sources[@]}"; do
    printf 'g\t%s\t%s\n' "${name}" "${group_flags[${name}]}"
    for source in ${group_sources[${name}]}; do
      printf 's\t%s\t%s\n' "${source}" "${name}"
    done
  done
}

# Writes the record a clean run keeps (LINT_RECORD_NEW), then, in a
# commit's run, narrows the caller's groups to the sources whose result can
# differ from the last record's tree (lint_narrow), unless a change reaches
# them all (R28). Says which in LINT_SCOPE.
# Globals:
#   group_flags, group_sources (the caller's, changed), GATE_MODE,
#   CLEANUP_DIR, LINT_RECORD_NEW, LINT_WHOLE, LINT_SCOPE (set)
lint_since_record() {
  local tree record kind key value old_tree='' old_image='' old_common=''
  local -A old_group=() old_flags=()
  tree="$(seen_tree)" || return 0
  LINT_RECORD_NEW="$(mktemp "${CLEANUP_DIR}/lint-passed.XXXXXX")" || return 1
  lint_record "${tree}" >"${LINT_RECORD_NEW}" || return 1
  [[ "${GATE_MODE}" == commit ]] || return 0
  record="$(lint_record_path)"
  if [[ ! -f "${record}" ]]; then
    LINT_SCOPE='every source: no clean lint of this checkout is recorded'
    return 0
  fi
  # shellcheck disable=SC2034 # lint_narrow reads the arrays by name.
  while IFS=$'\t' read -r kind key value; do
    case "${kind}" in
      t) old_tree="${key}" ;;
      i) old_image="${key}" ;;
      c) old_common="${key}" ;;
      g) old_flags[${key}]="${value}" ;;
      s) old_group[${key}]="${value}" ;;
      *) ;;
    esac
  done <"${record}"
  if [[ "${old_image}" != "${TIDY_IMAGE_ID}" ]]; then
    LINT_SCOPE='every source: the packages changed since its last clean lint'
  elif [[ "${old_common}" != "${flags[*]}" ]]; then
    LINT_SCOPE='every source: the flags every source takes changed'
  else
    lint_narrow "${old_tree}" "${tree}" old_group old_flags
  fi
}

# Narrows the caller's groups to the sources whose result can differ from
# the tree given first's, now the tree given second (R28): a changed
# source, the nearest sources that include a changed file
# (cxx_includers_by_names --nearest), and those whose flags changed; or
# leaves every source, saying why in LINT_SCOPE, when the old tree is gone
# or a change reaches every source. The sources that include a changed file
# only further away are the audit's: its run of every check lints every
# source, and the cache knows them changed by their inputs.
# Globals:
#   group_flags, group_sources (the caller's, changed), CXX_LINT_INPUTS,
#   LINT_WHOLE, LINT_SCOPE (set)
# Arguments:
#   The old tree, the new tree, then the names of the record's arrays of
#   each source's group and each group's flags.
lint_narrow() {
  local -n was_group="$3" was_flags="$4"
  local list file name source kept total=0 count=0
  local -a reach=()
  local -A wanted=() planned=()
  if ! list="$(git -c core.quotePath=false diff --name-only --no-renames \
    "$1" "$2" -- 2>/dev/null)"; then
    LINT_SCOPE='every source: the tree of its last clean lint is gone'
    return 0
  fi
  while IFS= read -r file; do
    [[ -n "${file}" ]] || continue
    case "${file}" in
      src/* | tests/*)
        ! path_matches "${file}" "${LINT_UNREAD[@]}" || continue
        if path_matches "${file}" "${LINT_WHOLE_INPUTS[@]}"; then
          LINT_SCOPE="every source: ${file} changed"
          return 0
        fi
        reach+=("${file}")
        ;;
      *)
        if path_matches "${file}" "${CXX_LINT_INPUTS[@]}" \
          && ! path_matches "${file}" "${LINT_TOOLING[@]}"; then
          LINT_SCOPE="every source: ${file} changed"
          return 0
        fi
        ;;
    esac
  done <<<"${list}"
  for name in "${!group_sources[@]}"; do
    for source in ${group_sources[${name}]}; do
      planned[${source}]="${name}"
      total=$((total + 1))
      if [[ "${was_group[${source}]:-}" != "${name}" ||
        "${was_flags[${name}]-unset}" != "${group_flags[${name}]}" ]]; then
        wanted[${source}]=1
      fi
    done
  done
  if ((${#reach[@]} > 0)); then
    while IFS= read -r source; do
      [[ -z "${source}" || -z "${planned[${source}]:-}" ]] \
        || wanted[${source}]=1
    done < <(
      printf '%s\n' "${reach[@]}"
      cxx_includers_by_names --nearest "${reach[@]}"
    )
  fi
  for name in "${!group_sources[@]}"; do
    kept=''
    for source in ${group_sources[${name}]}; do
      [[ -z "${wanted[${source}]:-}" ]] || kept+="${kept:+ }${source}"
    done
    if [[ -n "${kept}" ]]; then
      group_sources[${name}]="${kept}"
    else
      unset 'group_sources[${name}]' 'group_flags[${name}]'
    fi
  done
  count="${#wanted[@]}"
  LINT_WHOLE=0
  LINT_SCOPE="${count} of ${total} sources: those the changes since its last"
  LINT_SCOPE+=' clean lint reach nearest; the audit lints the rest'
}

# Keeps the record of a run that found nothing (lint-test-caches R28).
# Globals:
#   LINT_RECORD_NEW
lint_keep_record() {
  local record
  [[ -n "${LINT_RECORD_NEW:-}" && -f "${LINT_RECORD_NEW}" ]] || return 0
  record="$(lint_record_path)"
  mkdir -p -- "${record%/*}" && mv -f -- "${LINT_RECORD_NEW}" "${record}"
}

# The second part of cxx_lint_files: lints the groups cxx_lint_prepare
# planned, which runs no make, so it can run beside the gate's later checks.
# Globals:
#   flags, group_flags, group_sources (the caller's), TIDY_OWNER
cxx_lint_run() {
  if ((${#group_sources[@]} == 0)); then
    lint_keep_record
    return 0
  fi
  # A full lint's running list of the clean keys, which cxx_lint_groups
  # passes on, and which becomes TIDY_OWNER's list at the end.
  local tidy_used=''
  if [[ -n "${TIDY_OWNER}" ]]; then
    tidy_used="${TIDY_CACHE}/owners/${TIDY_OWNER}.run"
    # shellcheck disable=SC2016 # The container's shell expands these.
    dev_obj sh -c 'mkdir -p -- "${1%/*}" && : >"$1"' sh "${tidy_used}" \
      || return 1
  fi
  # The groups are linted side by side, each its own pool of clang-tidy jobs,
  # sharing TIDY_JOBS slots, so one group's slow sources don't leave the
  # processors idle while the next group waits (lint-groups R1).
  local status=0 kills
  kills="$(dev_obj sh scripts/lib/again-if-killed-for-memory.sh --count)" \
    || return 1
  TIDY_JOBS="$(dev_obj sh scripts/lib/jobs-by-memory.sh tidy)" || return 1
  # A lint in the background beside the builder's work takes fewer
  # (TIDY_JOBS_MAX, W105).
  if [[ -n "${TIDY_JOBS_MAX:-}" ]] && ((TIDY_JOBS > TIDY_JOBS_MAX)); then
    TIDY_JOBS="${TIDY_JOBS_MAX}"
  fi
  TIDY_SLOTS="build/obj/.tidy-slots.$$"
  cxx_lint_groups "${flags[@]}" || status=1
  # A clang-tidy the kernel killed for memory says nothing of the code: the
  # groups run again, one clang-tidy at a time, the cache skipping each
  # source found clean (W85).
  if ((status != 0)) && (($(dev_obj sh \
    scripts/lib/again-if-killed-for-memory.sh --count) > kills)); then
    printf '%s\n' 'The kernel killed a clang-tidy for memory: linting again,' \
      'one at a time.'
    TIDY_JOBS=1
    status=0
    cxx_lint_groups "${flags[@]}" || status=1
  fi
  dev_obj rm -rf -- "${TIDY_SLOTS}" || status=1
  if [[ -n "${TIDY_OWNER}" ]]; then
    # A lint of only the sources a change reaches adds its keys to the
    # owner's list, whose others it took as clean (lint-test-caches R28).
    local owners=record
    [[ "${LINT_WHOLE:-1}" == 1 ]] || owners=add
    dev_obj env TIDY_CACHE="${TIDY_CACHE}" sh scripts/lib/clang-tidy-cache-owners.sh \
      "${owners}" "${TIDY_OWNER}"
  fi
  ((status != 0)) || lint_keep_record
  return "${status}"
}

# Prints the sources whose last compile read one of the headers given, from
# the .d files in the checkout's build tree: the first .cc a .d file names is
# its source. A header no build has read yet has none.
# Arguments:
#   The headers, as paths from the checkout's root.
cxx_includers_of() {
  # shellcheck disable=SC2016 # awk expands these.
  local -r find_sources='BEGIN { split(headers, list, " ")
      for (i in list) wanted[list[i]] = 1 }
    FNR == 1 { source = "" }
    {
      for (i = 1; i <= NF; i++) {
        if (source == "" && $i ~ /\.cc$/) source = $i
        else if ($i in wanted) { if (source != "") print source; nextfile }
      }
    }'
  dev_obj find build/obj -name '*.d' ! -name '*.entry.d' -exec \
    awk -v headers="$*" "${find_sources}" {} + | LC_ALL=C sort -u
}

# Prints the sources that include the header given by name, tracked or new:
# those whose #include path, its leading ../ and ./ taken off, is the end of
# the header's path. For a header no build has read yet, which
# cxx_includers_of can't see (W108): a new header written after the sources
# that include it was linted through none of them. A header of the same name
# included the same way elsewhere is linted for nothing, never missed.
# Arguments:
#   The header, as a path from the checkout's root.
cxx_includers_by_name() {
  local -r header="$1"
  local name="${header##*/}" file include
  name="${name//./[.]}"
  while IFS=: read -r file include; do
    include="${include#*\"}"
    include="${include%\"}"
    while [[ "${include}" == ../* || "${include}" == ./* ]]; do
      include="${include#*/}"
    done
    if [[ "${header}" == "${include}" || "${header}" == */"${include}" ]]; then
      printf '%s\n' "${file}"
    fi
  done < <(git grep --untracked -I -o -E "#include \"([^\"]*/)?${name}\"" \
    -- 'src/*.cc' 'tests/*.cc') | LC_ALL=C sort -u
}

# Prints the sources c++ lint lints natively that include the header given:
# those whose last build read it, or, for a header no build has read yet,
# those that name it (W108).
# Arguments:
#   The header, as a path from the checkout's root.
cxx_header_includers() {
  local includers=()
  mapfile -t includers < <(cxx_includers_of "$1")
  ((${#includers[@]} > 0)) \
    || mapfile -t includers < <(cxx_includers_by_name "$1")
  cxx_host_only "${includers[@]}"
}

# Prints the one source to lint a header through, of its includers given
# (cxx_header_includers): one outside the render tests, as those take the
# most time and memory (W93), and of those the source of the header's own
# name beside it, else its test, else the shortest, whose lint is likely the
# quickest. The first by name had been an app's integration test: 80% of
# header writes ran into the time a write's lint is given, at 52 to 62 s,
# where the header's own source took 22 s (2026-12-28).
# Arguments:
#   The header, then its includers.
cxx_lint_through() {
  local header="$1" base includer light=()
  shift
  mapfile -t light < <(printf '%s\n' "$@" | grep -v '/render/')
  ((${#light[@]} == 0)) || set -- "${light[@]}"
  base="${header##*/}"
  base="${base%.h}"
  for includer; do
    [[ "${includer}" != "${header%.h}.cc" ]] || {
      printf '%s\n' "${includer}"
      return
    }
  done
  for includer; do
    [[ "${includer##*/}" != "test_${base}.cc" ]] || {
      printf '%s\n' "${includer}"
      return
    }
  done
  for includer; do
    [[ ! -f "${includer}" ]] || printf '%s %s\n' \
      "$(wc -c <"${includer}")" "${includer}"
  done | LC_ALL=C sort -n | sed -n '1s/^ *[0-9]* //p' | grep . \
    || printf '%s\n' "$1"
}

# Prints the relative path given with its "." and "dir/.." parts folded
# away, as the compiler finds the file.
# Arguments:
#   The path.
path_folded() {
  local part
  local -a parts=()
  local IFS=/
  for part in $1; do
    case "${part}" in
      '' | .) ;;
      ..)
        if ((${#parts[@]} > 0)) && [[ "${parts[-1]}" != .. ]]; then
          unset 'parts[-1]'
        else
          parts+=(..)
        fi
        ;;
      *) parts+=("${part}") ;;
    esac
  done
  printf '%s\n' "${parts[*]}"
}

# Prints the file a quoted include names, when it is beside the includer
# or under one of its folders: the compiler looks beside it first, and the
# Makefile's include folders are a bundle's own top and include/. A header
# of the same name elsewhere, such as each bundle's client.h, isn't it.
# Prints nothing when no such folder holds it.
# Arguments:
#   The includer, then its #include line.
quoted_include_of() {
  local folder="${1%/*}" name="${2#*\"}" found
  name="${name%\"}"
  while [[ -n "${folder}" ]]; do
    found="$(path_folded "${folder}/${name}")"
    if [[ -f "${found}" ]]; then
      printf '%s\n' "${found}"
      return 0
    fi
    [[ "${folder}" == */* ]] || return 0
    folder="${folder%/*}"
  done
}

# Prints the C and C++ files that include one of the files given by name,
# in quotes or angle brackets, or include a file that does, however deep,
# once each: cxx_includers_by_name's test, for many files in one git grep a
# round (lint-test-caches R28). A file of the same name included the same
# way elsewhere is looked up for nothing, never missed. With --nearest, it
# goes deeper from a file given only while no C++ source includes it yet:
# a commit's lint lints those nearest sources, which hold most of the
# findings a change brings (include-cleaner's), and leaves the rest of the
# sources that include it, however deep, to the audit's lint of every
# source.
# Arguments:
#   --nearest (optional), then the files, as paths from the checkout's root.
cxx_includers_by_names() {
  local nearest=''
  if [[ "${1:-}" == --nearest ]]; then
    nearest=1
    shift
  fi
  local file include name names target beside
  local -a round=("$@") next
  local -A seen=() by_name=() root=() reached=()
  for file; do
    seen[${file}]=1
    root[${file}]="${file}"
  done
  while ((${#round[@]} > 0)); do
    by_name=()
    for file in "${round[@]}"; do
      by_name[${file##*/}]+=" ${file}"
    done
    names="$(printf '%s\n' "${!by_name[@]}" \
      | sed 's/[][\.*^$+?(){}|]/\\&/g' | paste -sd '|' -)"
    next=()
    while IFS=: read -r file include; do
      beside=''
      [[ "${include}" != *\"* ]] || beside="$(quoted_include_of "${file}" \
        "${include}")"
      include="${include#*[\"<]}"
      include="${include%[\">]}"
      while [[ "${include}" == ../* || "${include}" == ./* ]]; do
        include="${include#*/}"
      done
      name="${include##*/}"
      for target in ${by_name[${name}]:-}; do
        if [[ -n "${beside}" ]]; then
          [[ "${target}" == "${beside}" ]] || continue
        else
          [[ "${target}" == "${include}" || "${target}" == */"${include}" ]] \
            || continue
        fi
        [[ -z "${seen[${file}]:-}" ]] || break
        seen[${file}]=1
        root[${file}]="${root[${target}]}"
        [[ "${file}" != *.cc ]] || reached[${root[${file}]}]=1
        printf '%s\n' "${file}"
        next+=("${file}")
        break
      done
    done < <(git grep --untracked -I -o -E \
      "#include [\"<]([^\">]*/)?(${names})[\">]" \
      -- 'src/*.cc' 'src/*.h' 'src/*.c' 'tests/*.cc' 'tests/*.h' 'tests/*.c')
    round=()
    for file in ${next[@]+"${next[@]}"}; do
      [[ -n "${nearest}" && -n "${reached[${root[${file}]}]:-}" ]] \
        || round+=("${file}")
    done
  done
}

# Prints those of the sources given that c++ lint lints natively
# (cxx_host_sources), sorted: a .d file can name a source the audit lints
# with the target's flags.
# Arguments:
#   The sources, as paths from the checkout's root.
cxx_host_only() {
  (($# > 0)) || return 0
  LC_ALL=C comm -12 <(printf '%s\n' "$@" | LC_ALL=C sort -u) \
    <(cxx_host_sources | LC_ALL=C sort -u)
}

# Prints, with a shell in the container, the hash of the packages, and their
# versions, that clang-tidy's results depend on outside the checkout: those
# with files under the system's include folder, clang-tidy's LLVM's and GCC's,
# and the one of clang-tidy itself (W50).
# shellcheck disable=SC2016 # The container's shell expands these.
readonly TIDY_PACKAGES='tidy="$(command -v clang-tidy-23)" || exit
  {
    dpkg -S /usr/include /usr/lib/llvm-23 /usr/lib/gcc | sed "s/: .*//" |
      tr "," "\n"
    dpkg -S "${tidy}" "$(readlink -f "${tidy}")" | sed "s/: .*//"
  } | tr -d " " | LC_ALL=C sort -u |
    xargs dpkg-query -W -f "\${Package} \${Version} \${Architecture}\n" |
    LC_ALL=C sort | sha256sum | cut -d " " -f 1'

# Sets the caller's group_flags and group_sources from make's plan: for each
# group the plan names, its flags, joined by the unit separator, and the
# sources given that it lints, joined by spaces. A source the plan names in
# several groups goes to the one of fewest flags, a program's own build
# (build-<prefix>) only when no other names it. One the plan doesn't name
# goes to a group of its own: the flags of the widest group with a source in
# the nearest folder that holds one, then CXX_INCLUDES, or CXX_INCLUDES
# alone when no folder up to src/ has one (lint-flags R2).
# Globals:
#   group_flags, group_sources (the caller's, changed)
# Arguments:
#   The plan, as _print-lint-flags prints it, then the sources.
lint_plan() {
  local plan="$1" word name count index flag_words source folder generic nearest
  shift
  local -A best_count=() best_group=() all_flags=() all_counts=() widest=()
  while IFS= read -r -d '' word; do
    [[ "${word}" == group ]] || return 1
    IFS= read -r -d '' name && IFS= read -r -d '' count || return 1
    flag_words=()
    for ((index = 0; index < count; index++)); do
      IFS= read -r -d '' word || return 1
      flag_words+=("${word}")
    done
    all_flags[${name}]="$(IFS=$'\x1f' && printf '%s' "${flag_words[*]}")"
    all_counts[${name}]="${count}"
    while IFS= read -r -d '' source && [[ "${source}" != end ]]; do
      # A program's own build only fills in for the sources no test, fuzz
      # harness or speed program compiles, which come first.
      [[ "${name}" != build-* || -z "${best_count[${source}]:-}" ]] || continue
      if [[ -z "${best_count[${source}]:-}" ]] \
        || ((count < best_count[${source}])); then
        best_count[${source}]="${count}"
        best_group[${source}]="${name}"
      fi
      folder="${source%/*}"
      while [[ "${folder}" == */* ]]; do
        if [[ -z "${widest[${folder}]:-}" ]] \
          || ((count > all_counts[${widest[${folder}]}])); then
          widest[${folder}]="${name}"
        fi
        folder="${folder%/*}"
      done
    done
  done <"${plan}"
  generic="$(IFS=$'\x1f' && printf '%s' "${CXX_INCLUDES[*]}")"
  for source; do
    name="${best_group[${source}]:-}"
    if [[ -n "${name}" ]]; then
      group_flags[${name}]="${all_flags[${name}]}"
    else
      folder="${source%/*}"
      while [[ -z "${name}" && "${folder}" == */* ]]; do
        name="${widest[${folder}]:-}"
        folder="${folder%/*}"
      done
      nearest="${name:+${all_flags[${name}]}$'\x1f'}"
      name="${name:-src}+gate"
      group_flags[${name}]="${nearest}${generic}"
    fi
    group_sources[${name}]+="${group_sources[${name}]:+ }${source}"
  done
}

# Lints every group of the caller's group_flags and group_sources, with the
# flags given before each group's own, in one pool in the container
# (scripts/lib/clang-tidy-pool.bash), and prints each group's findings in
# the groups' order once all ended, a group with findings as a failure of
# its own too (step::report_now). One scripts/lib/clang-tidy-with-cache.sh
# a source skips one that was clean before with the same inputs, by content,
# in every run (lint-test-caches R1), and runs clang-tidy on the rest in one
# of the TIDY_JOBS slots (scripts/lib/run-in-a-job-slot.sh; cxx_lint_files
# counts them from the processors and the free memory), so a lint whose
# sources are clean isn't held to the memory's count (W85). The pool keeps
# the key checks and the clang-tidys together to the machine's processors:
# a pool a group started 3,000 processes (files-app, 2026-12-27).
# TIDY_IMAGE_ID, which cxx_lint_files sets, keys what the sources read
# outside the checkout; tidy_used is cxx_lint_files': the full lint's
# running list, or empty. Fails when any group did. A commit's lint
# (lint_stops_at_finding) lints first the sources lint_first_sources names,
# and stops at its first finding.
# Globals:
#   group_flags, group_sources (the caller's), TIDY_JOBS, TIDY_SLOTS,
#   CLEANUP_DIR
# Arguments:
#   The flags every group takes.
cxx_lint_groups() {
  local name number=0 jobs='' jobs_first='' source output status=0 stop=0
  local first_count=0
  local -a names=() pool_env=()
  local -A first=()
  # Each source's status, which report_lint_groups sets by name.
  # shellcheck disable=SC2034 # lint_note_refused reads it by name.
  local -A source_status=()
  if lint_stops_at_finding; then
    stop=1
    while IFS= read -r source; do
      [[ -z "${source}" ]] || first[${source}]=1
    done < <(lint_first_sources)
  fi
  for name in $(printf '%s\n' "${!group_sources[@]}" | LC_ALL=C sort); do
    number=$((number + 1))
    # shellcheck disable=SC2034 # report_lint_groups reads it by name.
    names[number]="${name}"
    pool_env+=("TIDY_POOL_FLAGS_${number}=${group_flags[${name}]}")
    for source in ${group_sources[${name}]}; do
      if [[ -n "${first[${source}]:-}" ]]; then
        jobs_first+="${number}"$'\t'"${source}"$'\n'
        first_count=$((first_count + 1))
      else
        jobs+="${number}"$'\t'"${source}"$'\n'
      fi
    done
  done
  jobs="${jobs_first}${jobs}"
  output="$(mktemp "${CLEANUP_DIR}/tidy-pool.XXXXXX")" || return 1
  ((stop == 0)) || pool_env+=("TIDY_POOL_FIRST=${first_count}")
  dev_obj env TIDY_POOL_JOBS="${jobs}" TIDY_POOL_STOP="${stop}" \
    "${pool_env[@]}" \
    TIDY_CACHE="${TIDY_CACHE}" STORE="${STORE}" TIDY_JOBS="${TIDY_JOBS}" \
    TIDY_SLOTS="${TIDY_SLOTS}" SOLIBRE_IMAGE_ID="packages:${TIDY_IMAGE_ID}" \
    TIDY_USED="${tidy_used:-}" bash scripts/lib/clang-tidy-pool.bash \
    --config="${NATIVE_CXX_CFG}" "$@" >"${output}" || status=1
  report_lint_groups names source_status <"${output}" || status=1
  rm -f -- "${output}"
  lint_note_refused source_status || true
  return "${status}"
}

# The file, in the checkout's build tree, of the C++ sources the gate's lint
# refused and no lint of the gate has found clean since, one a line. vibes'
# handoff gate lints every source a batch reaches, while its builders' quick
# runs lint only the files they write: a fixer left one of the 24 findings
# of a handoff gate's lint in a file it never opened, and the next handoff
# gate refused at it 27 minutes in (files-app, 2026-12-29). The quick checks
# lint them again (check_refused_lint).
lint_refused_path() {
  printf '%s\n' "${VIBES_GATE_CHECKOUT:-.}/build/lint-refused"
}

# Keeps the list of refused sources (lint_refused_path) after a lint of the
# gate's c++ lint or its quick checks, which set LINT_NOTES_REFUSED: adds
# each source that failed, and takes away each found clean and each the
# checkout no longer holds. A source the pool left unlinted stays as it
# was. A write's lint keeps none, as the quick checks report it
# (late c++ lint); nor does a rules-bite proof, whose breaches are no
# checkout's.
# Globals:
#   LINT_NOTES_REFUSED, VIBES_RULES_BITE, VIBES_GATE_CHECKOUT (optional)
# Arguments:
#   The name of the array of each source's status.
lint_note_refused() {
  [[ -n "${LINT_NOTES_REFUSED:-}" && -z "${VIBES_RULES_BITE:-}" ]] || return 0
  local -n statuses="$1"
  local path new source checkout="${VIBES_GATE_CHECKOUT:-.}"
  local -A still_refused=()
  path="$(lint_refused_path)"
  if [[ -f "${path}" ]]; then
    while IFS= read -r source; do
      [[ -z "${source}" ]] || still_refused[${source}]=1
    done <"${path}"
  fi
  for source in "${!statuses[@]}"; do
    case "${statuses[${source}]}" in
      0) unset 'still_refused[${source}]' ;;
      75) ;;
      *) still_refused[${source}]=1 ;;
    esac
  done
  mkdir -p -- "${path%/*}" && new="$(mktemp "${path}.XXXXXX")" || return 1
  for source in "${!still_refused[@]}"; do
    [[ ! -f "${checkout}/${source}" ]] || printf '%s\n' "${source}"
  done | LC_ALL=C sort >"${new}"
  mv -f -- "${new}" "${path}"
}

# Prints the sources the gate's lint refused (lint_refused_path) that the
# checkout still holds.
lint_refused_sources() {
  local source path
  path="$(lint_refused_path)"
  [[ -f "${path}" ]] || return 0
  while IFS= read -r source; do
    [[ -z "${source}" || ! -f "${source}" ]] || printf '%s\n' "${source}"
  done <"${path}"
}

# Lints, in an --only quick run, the sources the gate's lint refused and has
# not found clean since (lint_refused_path), unchanged ones too: a builder's
# quick run then fails at a finding it left, in seconds, rather than the
# next handoff gate in half an hour. Each is linted whole, with no record
# of the last clean lint to narrow it, and the cache skips one found clean
# with the same inputs, as a write's lint of the fix leaves it. Nothing to
# lint, it runs no container. A run of every check lints them as c++ lint.
# Globals:
#   ONLY_CHECK
check_refused_lint() {
  [[ -n "${ONLY_CHECK}" ]] && runs_check 'refused c++ lint' || return 0
  local sources=()
  mapfile -t sources < <(lint_refused_sources)
  ((${#sources[@]} > 0)) || return 0
  check 'refused c++ lint' refused_lint "${sources[@]}"
}

# Lints the sources given as check_refused_lint does: with no owner of the
# shared cache, so no record of a clean lint, and keeping the list.
refused_lint() {
  # shellcheck disable=SC2034 # cxx_lint_files and lint_note_refused read them.
  local TIDY_OWNER='' LINT_NOTES_REFUSED=1
  printf 'refused c++ lint: %s\n' \
    "the gate's lint refused these, and has not found them clean since: $*"
  cxx_lint_files "$@"
}

# Succeeds in a commit's run of the gate, whose lint stops at its first
# finding (TIDY_POOL_STOP, scripts/lib/clang-tidy-pool.bash): the gate
# refuses the commit at it, and the gate's other runs, a write's lint and
# the by-hand lint report every finding. So does the run of every check on a
# vibe/ branch, whose commits run only the quick checks (vibes' gate-light):
# that run is vibes' handoff gate, once a batch, and a finding it left
# unreported costs the batch another run of 16 to 23 minutes: two files'
# findings the 14:33 run stopped before refused the 15:56 one (files-app,
# 2026-12-29).
# Globals:
#   GATE_MODE, ONLY_CHECK (both unset outside the gate),
#   VIBES_GATE_CHECKOUT (optional)
lint_stops_at_finding() {
  [[ "${GATE_MODE:-}" == commit && -z "${ONLY_CHECK:-}" ]] || return 1
  [[ "$(git -C "${VIBES_GATE_CHECKOUT:-.}" branch --show-current 2>/dev/null)" != vibe/* ]]
}

# Prints the sources a commit's lint lints first, as most likely to fail:
# those the change touches, and those that include a header it touches by
# name, the ones its moves and deletions leave with an unused include or
# with none for a name (misc-include-cleaner): each of the five of twelve
# lint refusals in a day that were read had one (files-app, 2026-12-28).
# Globals:
#   CHANGED_LIST (changed_files, scripts/on-commit/lib/changes.bash)
lint_first_sources() {
  local file
  while IFS= read -r file; do
    case "${file}" in
      *.cc) printf '%s\n' "${file}" ;;
      *.h) cxx_includers_by_name "${file}" ;;
      *) ;;
    esac
  done < <(changed_files) | LC_ALL=C sort -u
}

# Prints the pool's report (scripts/lib/clang-tidy-pool.bash) on stdin
# group by group: each group's findings, and a group that failed as a
# failure of its own (step::report_now), so the gate's watch hears of it,
# and sets each source's status in the array named second. Fails when any
# group did.
# Arguments:
#   The name of the array of the groups' names, by number, then of the
#   associative array of each source's status.
report_lint_groups() {
  local -n group_names="$1" statuses="$2"
  local line number group_status seconds findings='' current='' status=0 source
  local -r group_re='^@@group ([0-9]+) ([0-9]+) ([0-9]+)$'
  local -r source_re='^@@source ([0-9]+) (.+)$'
  while IFS= read -r line || [[ -n "${line}" ]]; do
    if [[ "${line}" =~ ${source_re} ]]; then
      source="${BASH_REMATCH[2]}"
      statuses["${source}"]="${BASH_REMATCH[1]}"
      continue
    fi
    if [[ "${line}" =~ ${group_re} ]]; then
      report_lint_group "${current}" "${group_status:-0}" "${seconds:-0}" \
        "${findings}" || status=1
      number="${BASH_REMATCH[1]}"
      group_status="${BASH_REMATCH[2]}"
      seconds="${BASH_REMATCH[3]}"
      current="${group_names[number]}"
      findings=''
      continue
    fi
    findings+="${line}"$'\n'
  done
  report_lint_group "${current}" "${group_status:-0}" "${seconds:-0}" \
    "${findings}" || status=1
  return "${status}"
}

# Prints one group's findings, and reports them as a failure when the group
# failed. Nothing for no group.
# Arguments:
#   The group's name, its status, its seconds, its findings.
report_lint_group() {
  [[ -n "$1" ]] || return 0
  printf '%s' "$4"
  [[ "$2" != 0 ]] || return 0
  step::report_now 'c++ lint' "in $1, $3 s" "${4%$'\n'}"
  return 1
}

# What c++ lint reads: the C++ sources and headers, those the build generates
# from the KDL files, the generators and the store tool that keys the cached
# results, the build's flags and clang-tidy's configs, the vendor libraries'
# headers, and the scripts that key its cache. on_change adds this file and
# the gate's machinery and image (GATE_INPUTS).
# shellcheck disable=SC2034 # check_cxx_lint names it to on_change.
readonly CXX_LINT_INPUTS=(
  'src/*' 'vendor/*' 'config/*' 'tests/support/*' 'Makefile' '.clang-tidy'
  '.clang-format' 'scripts/lib/clang-tidy-with-cache.sh'
  'scripts/lib/clang-tidy-pool.bash' 'scripts/lib/run-in-a-job-slot.sh'
  'scripts/lib/clang-tidy-cache-owners.sh' 'tools/kdlnodes/*'
  'tools/pathgen/*' 'tools/identgen/*' 'tools/protogen/*' 'tools/icongen/*'
  'tools/store/*' 'tools/inputtrace/*'
)

# Builds what the lint's flags name and prints them: sets flags_line, the
# flags every C++ file takes, and TIDY_IMAGE_ID, and writes the plan of each
# kind's flags (_print-lint-flags) to the file given. They are kept in the
# build tree under lint_flags_key, and taken from there while it holds: four
# makes, each reading the whole Makefile, took a median 8 s of every write's
# lint, 23 s at p90 (2026-12-28), for flags that change only with the build.
# The key of each source's inputs stands for what it reads outside the
# checkout by the versions of the packages that install the system headers
# and the toolchain, TIDY_IMAGE_ID (W50), so an apt pin bump elsewhere keeps
# every clean result.
# Arguments:
#   The plan's file.
# Globals:
#   flags_line (set; cxx_lint_files' local), TIDY_IMAGE_ID (set),
#   LINT_FLAGS_CACHE
lint_flags() {
  local key status
  key="$(lint_flags_key)" || key=none
  lint_flags_cached "${key}" "$1" && return 0
  # The native FreeType, HarfBuzz, libunibreak and SheenBidi, whose headers
  # some kinds name, are built before the plan is printed.
  # shellcheck disable=SC2016 # The step's shell expands these.
  dev_obj sh -c 'set -e
    folder="$1"
    mkdir -p -- "${folder}"
    rm -f -- "${folder}/key"
    make -s _libcxx-native _headers _protogen >/dev/null
    make -s _print-cxx-flags >"${folder}/flags"
    make -s _harfbuzz-native _unicode-native >/dev/null
    make -s _print-lint-flags >"${folder}/plan"
    sh -c "$3" >"${folder}/packages"
    [ "$2" = none ] || printf "%s\n" "$2" >"${folder}/key"' \
    sh "${LINT_FLAGS_CACHE}" "${key}" "${TIDY_PACKAGES}" || return 1
  lint_flags_cached "${key}" "$1"
  status=$?
  ((status == 0)) || echo 'the lint flags just made could not be read' >&2
  return "${status}"
}

# Where lint_flags keeps what it made, in the build tree its makes build in,
# so a build tree emptied takes it away with what they built.
readonly LINT_FLAGS_CACHE='build/obj/lint-flags'

# Prints the key of what lint_flags makes: the instance's image, and every
# file the checkout's build may read but the C++ sources' and headers'
# contents (the Makefile, the build's configs, the KDL files the headers are
# generated from, the vendor folders' files), each by its time and size; and
# the C++ files' names, which say what each kind builds. A file changed in
# place in the same second, to the same size, is missed: the makes run again
# whenever any of these changes otherwise. Run in the checkout's root.
lint_flags_key() {
  {
    instance::image_id || return
    git ls-files -co --exclude-standard -z -- ':!:*.cc' ':!:*.h' ':!:*.md' \
      | perl -0 -ne 'chomp; my @s = stat($_); print "$s[9] $s[7] $_\n"' \
      || return
    git ls-files -co --exclude-standard -- '*.cc' '*.h' || return
  } | shasum -a 256 | cut -d ' ' -f 1
}

# Sets flags_line and TIDY_IMAGE_ID, and writes the plan to the file given,
# from what lint_flags kept under the key given; fails when it kept none.
# Arguments:
#   The key, and the plan's file.
lint_flags_cached() {
  local answer packages
  [[ "$1" != none ]] || return 1
  # shellcheck disable=SC2016 # The step's shell expands these.
  {
    IFS= read -r answer && [[ "${answer}" == kept ]] || return 1
    IFS= read -r flags_line && IFS= read -r packages || return 1
    cat >"$2" || return 1
  } < <(dev_obj sh -c 'folder="$1"
    if [ "$(cat -- "${folder}/key" 2>/dev/null)" != "$2" ]; then
      echo none
      exit 0
    fi
    echo kept
    cat -- "${folder}/flags" "${folder}/packages" "${folder}/plan"' \
    sh "${LINT_FLAGS_CACHE}" "$1")
  [[ -n "${flags_line}" && -n "${packages}" ]] || return 1
  TIDY_IMAGE_ID="${packages}"
}

# Runs a command holding LINT_FLAGS_LOCK, a folder made as a lock: the write
# check's lints run in the checkout's own build tree side by side (W105), and
# two makes there rewrite the same settings files, one failing when the other
# moved the file away (2026-12-26). Takes over a lock older than 10 minutes,
# which a lint that died holding it left.
# Arguments:
#   The command and its arguments.
lint_flags_locked() {
  local status=0
  mkdir -p -- "${LINT_FLAGS_LOCK%/*}" || return 1
  until mkdir -- "${LINT_FLAGS_LOCK}" 2>/dev/null; do
    if [[ -n "$(find "${LINT_FLAGS_LOCK}" -maxdepth 0 -mmin +10 2>/dev/null)" ]]; then
      rmdir -- "${LINT_FLAGS_LOCK}" 2>/dev/null || true
    fi
    sleep 1
  done
  "$@" || status=$?
  rmdir -- "${LINT_FLAGS_LOCK}" 2>/dev/null || true
  return "${status}"
}

# Lints the C++ sources the native compile builds, when the change touches one
# of CXX_LINT_INPUTS. In a commit's run its clang-tidys run beside the later
# checks, the test build among them (lint_beside); a run that gives turns
# (gate_gives_turns) lints first, alone, as its turns let other gates run.
# It keeps the list of the sources it refused (lint_note_refused).
check_cxx_lint() {
  # shellcheck disable=SC2034 # lint_note_refused reads it.
  local how=lint_beside LINT_NOTES_REFUSED=1
  ! gate_gives_turns || how=check
  on_change 'c++ lint' "${how}" CXX_LINT_INPUTS -- cxx_lint_files "$@"
}

# Runs c++ lint's setup, which runs make in the build tree, now, and its
# clang-tidys in the background (start_background) beside the checks after
# it: lint and the test build, each 6 to 12 minutes, ran one after the
# other, neither using every processor (files-app, 2026-12-27). Each sizes
# its jobs by the memory left (scripts/lib/jobs-by-memory.sh), which counts
# the other's running jobs. The setup comes first so its make and the later
# checks' never rewrite the same settings at once (2026-12-26). A setup that
# fails fails the check, with its output.
# Globals:
#   failed (set), CLEANUP_DIR
# Arguments:
#   The check's name, "cxx_lint_files", then the files.
lint_beside() {
  local name="$1" started="${SECONDS}" output status=0
  shift 2
  local flags=()
  local -A group_flags=() group_sources=()
  open_run
  output="$(mktemp "${CLEANUP_DIR}/lint-setup.XXXXXX")" || return 1
  cxx_lint_prepare "$@" >"${output}" 2>&1 || status=$?
  if ((status != 0)); then
    step::start "${name}"
    step::report "${name}" "${status}" "${started}" "$(<"${output}")"
    failed+=("${name}")
    return 0
  fi
  [[ -z "${LINT_SCOPE}" ]] || printf '%s: looks up %s\n' "${name}" "${LINT_SCOPE}"
  start_background "${name}" cxx_lint_run
}
