# shellcheck shell=bash
#
# Task: lists the C, C++ and API sources the gate's checks take
#
# The C and C++ sources each kind of check takes: the C ones outside the
# C++ folders, the C++ ones inside them, those the native compile can lint,
# and the headers the API pages are made from.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# Prints the files the api docs check looks at: those changed and those
# deleted since HEAD, so a header deleted or moved away builds the pages too
# (gate-speed-2 R6).
api_docs_files() {
  changed_files
  deleted_files
}

# Lists the project's C files matching the given pathspecs, leaving out the
# C++ folders.
c_sources() {
  local folder exclude=()
  for folder in "${CXX_FOLDERS[@]}"; do
    exclude+=(":(exclude)${folder}")
  done
  files "$@" "${exclude[@]}"
}

# Lists the C sources and headers.
c_format_sources() {
  c_sources '*.c' '*.h'
}

# Lists the C++ sources and headers, which are in the C++ folders, less any
# pathspecs given.
cxx_sources() {
  local folder specs=()
  for folder in "${CXX_FOLDERS[@]}"; do
    specs+=("${folder}/*.cc" "${folder}/*.h")
  done
  files "${specs[@]}" "$@"
}

# Lists the C++ sources and headers the gate can compile natively: all but the
# files of gui-check and the display that read the target's libraries, which
# the audit lints with the target's flags (c++ edges).
cxx_host_sources() {
  local edge excludes=(":(exclude)${GUI_CHECK_DIR}/*"
    ":(exclude)${CONFIG_DIR}/tests/compile-fail/*")
  for edge in "${DISPLAY_EDGES[@]}"; do
    excludes+=(":(exclude)${edge}")
  done
  cxx_sources "${excludes[@]}"
  files "${GUI_CHECK_DIR}/core/*.cc" "${GUI_CHECK_DIR}/core/*.h" \
    "${GUI_CHECK_DIR}/tests/*.cc" "${GUI_CHECK_DIR}/tests/*.h"
}

# Lists gui-check's C++ files that are neither in core/ nor in sys/: the top
# of the program, which may include system headers only through sys/ (R26).
gui_check_top_files() {
  source_files "${GUI_CHECK_DIR}/*.cc" "${GUI_CHECK_DIR}/*.h" \
    ":(exclude)${GUI_CHECK_DIR}/core/*" ":(exclude)${GUI_CHECK_DIR}/sys/*"
}

# Sets the file lists the checks take, in the caller's variables of these
# names (main's locals): what the change touches, or the whole tree, of each
# kind. The lists live here rather than in gate.bash, so a check whose
# inputs they are reruns when they change (GATE_INPUTS).
# Globals:
#   all_files, docs_files, dockerfiles, c_files, c_format_files, cxx_files,
#   cxx_host_files, yaml_files, py_files, toml_files (set)
# shellcheck disable=SC2034 # main passes them to the checks.
list_check_files() {
  mapfile -t all_files < <(files)
  mapfile -t docs_files < <(api_docs_files)
  mapfile -t dockerfiles < <(files '*Dockerfile')
  mapfile -t c_files < <(c_sources '*.c')
  mapfile -t c_format_files < <(c_format_sources)
  mapfile -t cxx_files < <(cxx_sources)
  mapfile -t cxx_host_files < <(cxx_host_sources)
  mapfile -t yaml_files < <(files '*.yaml' '*.yml')
  mapfile -t py_files < <(files '*.py')
  mapfile -t toml_files < <(files '*.toml')
}
