# shellcheck shell=bash
#
# Task: lints the C++ sources with clang-tidy, through its shared cache
#
# clang-tidy over the C++ sources the native compile can build, each with
# its program's flags, skipping a source clean before with the same inputs.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash, scripts/by-hand/run-clang-tidy-on-files.sh.
#
# Guides: languages/BASH

# Prints the name of this checkout as an owner of the shared clang-tidy
# cache: its suffix without the leading "-", or main for a main checkout.
# Globals:
#   CHECKOUT_SUFFIX
tidy_owner() {
  printf '%s\n' "${CHECKOUT_SUFFIX:+${CHECKOUT_SUFFIX#-}}" | sed 's/^$/main/'
}

# Lints the given C++ sources with clang-tidy, compiled as the native test
# programs are: the native runtime's config and the language and warning flags
# the Makefile gives every C++ file. A header is linted through the sources
# that include it. The files of each display program (and its tests) are
# linted with that program's folder as an include folder, as the Makefile
# compiles them, since both programs have a core/ and a sys/. So are the
# config bundle's and the toolkit's (which also takes its include/ folder),
# which name their layers from their own folder too. The gate's step
# (check_cxx_lint) skips it when the change touches none of CXX_LINT_INPUTS;
# scripts/by-hand/run-clang-tidy-on-files.sh lints the files it is given.
cxx_lint_files() {
  local sources=() file flags_line flags
  for file; do
    [[ "${file}" != *.cc ]] || sources+=("${file}")
  done
  ((${#sources[@]} > 0)) || return 0
  dev_obj make -s _libcxx-native _headers _protogen >/dev/null || return 1
  flags_line="$(dev_obj make -s _print-cxx-flags)" || return 1
  read -ra flags <<<"${flags_line}"
  # The display's text layer and renderer, the display core, the worker, and
  # the tests of them, read the native FreeType's, HarfBuzz's, libunibreak's
  # and SheenBidi's headers. A library that is built first prints its progress
  # before the line of folders, which is the last.
  local text_line text_flags=()
  text_line="$(dev_obj make -s _harfbuzz-native _unicode-native \
    _print-text-includes | tail -n 1)" || return 1
  read -ra text_flags <<<"${text_line}"
  # A full lint's running list of the clean keys, which cxx_lint_group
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
  local program group status=0 index
  TIDY_JOBS="$(dev_obj sh scripts/lib/jobs-by-memory.sh tidy)" || return 1
  TIDY_SLOTS="build/obj/.tidy-slots.$$"
  lint_pids=()
  lint_outs=()
  for program in '' "${DISPLAY_CORE_DIR}" "${DEVICE_DIR}" "${PROCESS_DIR}" \
    "${WORKER_DIR}" "${CLIENT_DIR}" "${CONFIG_DIR}" "${TOOLKIT_DIR}" \
    "${DEMO_DIR}" "${DESKTOP_DIR}" "${FILES_DIR}" "${TEXT_EDITOR_DIR}" \
    "${SYSTEM_SETTINGS_DIR}" "${SPEED_DIR}" "${SPREADSHEET_DIR}"; do
    group=()
    for file in "${sources[@]}"; do
      if [[ -z "${program}" ]]; then
        [[ "${file}" != */display-core/* && "${file}" != */device-helper/* &&
          "${file}" != */process-helper/* && "${file}" != */display-worker/* &&
          "${file}" != */test-client/* && "${file}" != */"${TOOLKIT_DIR##*/}"/* &&
          "${file}" != */"${CONFIG_DIR##*/}"/* &&
          "${file}" != */"${DEMO_DIR##*/}"/* &&
          "${file}" != */"${DESKTOP_DIR##*/}"/* &&
          "${file}" != */"${FILES_DIR##*/}"/* &&
          "${file}" != */"${TEXT_EDITOR_DIR##*/}"/* &&
          "${file}" != */"${SYSTEM_SETTINGS_DIR##*/}"/* &&
          "${file}" != */"${SPEED_DIR##*/}"/* &&
          "${file}" != */"${SPREADSHEET_DIR##*/}"/* ]] && group+=("${file}")
      elif [[ "${file}" == */"${program##*/}"/* ]]; then
        group+=("${file}")
      fi
    done
    ((${#group[@]} == 0)) && continue
    if [[ "${program}" == "${DISPLAY_CORE_DIR}" ]]; then
      # The core's edge reads the config library's headers (system-settings
      # R2), and its tests the library's protocol.
      cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" \
        "-I${CONFIG_DIR}" -- "${group[@]}"
    elif [[ -z "${program}" || "${program}" == "${WORKER_DIR}" ]]; then
      cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" -- \
        "${group[@]}"
    elif [[ "${program}" == "${TOOLKIT_DIR}" ]]; then
      # The integration tests run the toolkit under the worker's scene, so
      # they read the worker's folder, after the toolkit's, and the text flags.
      toolkit_group=()
      integration_group=()
      for file in "${group[@]}"; do
        if [[ "${file}" == */tests/integration/* ]]; then
          integration_group+=("${file}")
        else
          toolkit_group+=("${file}")
        fi
      done
      if ((${#toolkit_group[@]} > 0)); then
        cxx_lint_start "${program}" "${flags[@]}" "-I${TOOLKIT_DIR}/include" -- \
          "${toolkit_group[@]}"
      fi
      if ((${#integration_group[@]} > 0)); then
        cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" \
          "-I${TOOLKIT_DIR}/include" "-I${TOOLKIT_DIR}" "-I${WORKER_DIR}" -- \
          "${integration_group[@]}"
      fi
    elif [[ "${program}" == "${FILES_DIR}" ]] && {
      browse_group=()
      rest_group=()
      for file in "${group[@]}"; do
        if [[ "${file}" == */tests/browse/* || "${file}" == */browse/sys/* ||
          "${file}" == */tests/sys/* || "${file}" == */"${FILES_DIR##*/}"/sys/* ]]; then
          browse_group+=("${file}")
        else
          rest_group+=("${file}")
        fi
      done
      ((${#browse_group[@]} > 0))
    }; then
      # Files' folder list and system tests and their edges name the config
      # library's, the KDL library's and the service kit's headers, and of the
      # toolkit's only its public include/ folder (the owned descriptor), not
      # its own folder, whose core/ would hide the library's core/values.h.
      cxx_lint_start "${program}" "${flags[@]}" "-I${FILES_DIR}" \
        "-I${FILES_DIR}/browse" "-I${CONFIG_DIR}" "-I${KDL_DIR}" "-I${KIT_DIR}" \
        "-I${TOOLKIT_DIR}/include" -- \
        "${browse_group[@]}"
      if ((${#rest_group[@]} > 0)); then
        cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" \
          "-I${TOOLKIT_DIR}/include" "-I${TOOLKIT_DIR}" "-I${WORKER_DIR}" \
          "-I${FILES_DIR}" "-I${TEXT_EDITOR_DIR}" "-I${SYSTEM_SETTINGS_DIR}" \
          "-I${FILES_DIR}/browse" "-I${TOOLKIT_DIR}/tests" \
          "-I${TOOLKIT_DIR}/tests/api" "-I${DISPLAY_DIR}/tests/render" \
          -- "${rest_group[@]}"
      fi
    elif [[ "${program}" == "${DEMO_DIR}" || "${program}" == "${DESKTOP_DIR}" ||
      "${program}" == "${FILES_DIR}" || "${program}" == "${TEXT_EDITOR_DIR}" ||
      "${program}" == "${SYSTEM_SETTINGS_DIR}" || "${program}" == "${SPEED_DIR}" ]]; then
      # The demo's, the desktop's, Files' and Text Editor's render tests read the toolkit's
      # test fakes, which name the toolkit's layers from its folder, and run
      # the whole worker, whose folder comes after the toolkit's as both have
      # a core/, and their programs include the toolkit's public headers. The
      # desktop's `desktop scale 2` case also draws Files' window.
      cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" \
        "-I${TOOLKIT_DIR}/include" "-I${TOOLKIT_DIR}" "-I${WORKER_DIR}" \
        "-I${FILES_DIR}" "-I${TEXT_EDITOR_DIR}" "-I${SYSTEM_SETTINGS_DIR}" \
        "-I${FILES_DIR}/browse" "-I${SPREADSHEET_DIR}" \
        "-I${TOOLKIT_DIR}/tests" "-I${TOOLKIT_DIR}/tests/api" \
        "-I${FILES_DIR}/tests/render" "-I${DISPLAY_DIR}/tests/render" -- \
        "${group[@]}"
    elif [[ "${program}" == "${SPREADSHEET_DIR}" ]]; then
      # Spreadsheet's views, run and render tests read the toolkit's public
      # headers and its test helpers (named without a folder), Files' folder
      # list and its fakes, and the display's reference helpers; its grid-loop
      # test reads the worker's grid editor.
      cxx_lint_start "${program}" "${flags[@]}" "${text_flags[@]}" \
        "-I${TOOLKIT_DIR}/include" "-I${TOOLKIT_DIR}" "-I${WORKER_DIR}" \
        "-I${FILES_DIR}" "-I${FILES_DIR}/browse" \
        "-I${FILES_DIR}/tests/render" "-I${TOOLKIT_DIR}/tests" \
        "-I${TOOLKIT_DIR}/tests/api" "-I${DISPLAY_DIR}/tests/render" \
        "-I${DISPLAY_DIR}" "-I${program}/tests/core" -- \
        "${group[@]}"
    else
      cxx_lint_start "${program}" "${flags[@]}" -- "${group[@]}"
    fi
  done
  # Each group's findings are printed in the groups' order, once all ended.
  for index in "${!lint_pids[@]}"; do
    wait "${lint_pids[index]}" || status=1
    cat -- "${lint_outs[index]}"
    rm -f -- "${lint_outs[index]}"
  done
  dev_obj rm -rf -- "${TIDY_SLOTS}" || status=1
  if [[ -n "${TIDY_OWNER}" ]]; then
    dev_obj env TIDY_CACHE="${TIDY_CACHE}" sh scripts/lib/clang-tidy-cache-owners.sh \
      record "${TIDY_OWNER}"
  fi
  return "${status}"
}

# Starts linting one group in the background, its findings going to a file of
# their own; cxx_lint_files waits for it and prints them.
# Globals:
#   lint_pids, lint_outs (changed), CLEANUP_DIR
# Arguments:
#   cxx_lint_group's.
cxx_lint_start() {
  local out
  out="$(mktemp "${CLEANUP_DIR}/tidy-group.XXXXXX")" || return 1
  cxx_lint_group "$@" >"${out}" &
  lint_pids+=("$!")
  lint_outs+=("${out}")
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
  'scripts/lib/clang-tidy-cache-owners.sh' 'tools/kdlnodes/*'
  'tools/pathgen/*' 'tools/identgen/*' 'tools/protogen/*' 'tools/icongen/*'
  'tools/store/*' 'tools/inputtrace/*'
)

# Runs clang-tidy over the files after the "--", with the flags before it and
# the program's folder, when there is one, as one more include folder. One
# clang-tidy per file, in one of the TIDY_JOBS slots that every group shares
# (scripts/lib/run-in-a-job-slot.sh; cxx_lint_files counts them from the
# processors and the free memory), each
# through scripts/lib/clang-tidy-with-cache.sh, which skips a file that was
# clean before with the same inputs, by content, in every run (lint-test-caches
# R1).
cxx_lint_group() {
  local program="$1" flags=() sources
  shift
  while [[ "$1" != -- ]]; do
    flags+=("$1")
    shift
  done
  shift
  sources=("$@")
  [[ -z "${program}" ]] || flags+=("-I${program}")
  # The inputs key stands for what the source reads outside the checkout by
  # SOLIBRE_IMAGE_ID. Those are the system headers, which only the image's
  # packages install, so the key takes the packages and their versions in
  # place of the image's id: an image that changes only its scripts or tools,
  # such as the Step sandbox, keeps every clean result.
  # shellcheck disable=SC2016 # The container's shell expands these.
  local -r tidy_all='SOLIBRE_IMAGE_ID="packages:$(dpkg-query -W \
      -f "\${Package} \${Version} \${Architecture}\n" | LC_ALL=C sort |
      sha256sum | cut -d " " -f 1)" || exit
    export SOLIBRE_IMAGE_ID
    printf "%s\n" ${SOURCES} |
    xargs -P "${TIDY_JOBS}" -I{} \
      sh scripts/lib/run-in-a-job-slot.sh "${TIDY_SLOTS}" "${TIDY_JOBS}" \
      sh scripts/lib/clang-tidy-with-cache.sh {} "$@"'
  # A bundle's findings, which clang-tidy prints on stdout, are printed at
  # once as a failure of their own (step::report_now), so the gate's watch
  # hears of them while the other bundles are linted. tidy_used is
  # cxx_lint_files': the full lint's running list, or empty.
  local findings started="${SECONDS}" status=0
  findings="$(mktemp "${CLEANUP_DIR}/tidy.XXXXXX")" || return 1
  dev_obj env SOURCES="${sources[*]}" TIDY_CACHE="${TIDY_CACHE}" \
    STORE="${STORE}" TIDY_JOBS="${TIDY_JOBS}" TIDY_SLOTS="${TIDY_SLOTS}" \
    TIDY_USED="${tidy_used:-}" sh -c "${tidy_all}" sh \
    --config="${NATIVE_CXX_CFG}" "${flags[@]}" "${CXX_INCLUDES[@]}" \
    >"${findings}" || status=$?
  cat -- "${findings}"
  if ((status != 0)); then
    step::report_now 'c++ lint' \
      "in ${program:+${program##*/}}${program:-the other sources}, $((SECONDS - started)) s" \
      "$(<"${findings}")"
  fi
  rm -f -- "${findings}"
  return "${status}"
}

# Lints the C++ sources the native compile builds, when the change touches one
# of CXX_LINT_INPUTS.
check_cxx_lint() {
  on_change 'c++ lint' check CXX_LINT_INPUTS -- \
    cxx_lint_files "$@"
}
