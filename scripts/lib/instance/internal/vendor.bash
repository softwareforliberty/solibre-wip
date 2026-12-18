# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# Vendor folders (two-instances design, flow 7): a step that sees the vendor
# folders of the tree's pins finds them in the store, or has them filled
# first, in the shared instance, from the files of the tree whose pins name
# them: once a run, which a marker in the run's host folder says.
#
# Guides: languages/BASH

# The name of the marker, in the run's host folder, that a run's vendor
# folders are in the store.
readonly _INSTANCE_VENDOR_MARKER=vendor-filled

#######################################
# Prints the vendor folders of the pins in a tree, one `<package dir>=<folder>`
# a line, as scripts/lib/vendor-folder-names.sh names them.
# Arguments:
#   The tree's folder.
#######################################
_instance::vendor_pairs() {
  local tree="$1" get package folder
  local -a dirs=()
  for get in "${tree}"/vendor/*/*/get.sh; do
    [[ -e "${get}" ]] || continue
    get="${get#"${tree}"/}"
    dirs+=("${get%/get.sh}")
  done
  ((${#dirs[@]} > 0)) || return 0
  while read -r package folder; do
    printf '%s=%s\n' "${package}" "${folder}"
  done < <(cd -- "${tree}" && sh "${INSTANCE_SCRIPTS}/lib/vendor-folder-names.sh" "${dirs[@]}")
}

#######################################
# Sets INSTANCE_VENDOR to the vendor folders of the context's tree's pins. A
# gate copy's or child worktree's own pins are its own (R11).
# Globals:
#   INSTANCE_TREE_DIR, INSTANCE_VENDOR (set)
#######################################
_instance::set_vendor() {
  INSTANCE_VENDOR=()
  mapfile -t INSTANCE_VENDOR < <(_instance::vendor_pairs "${INSTANCE_TREE_DIR}")
}

#######################################
# Fills vendor folders in the shared instance: for each `<package dir>=<folder>`
# given, the Store's fill runs the package's get.sh, in a stage the Store
# renames into place, under the folder's lock. The files are those of the
# context's tree, or of a commit with --commit.
# Arguments:
#   Optionally --commit and the commit, then the pairs.
# Returns:
#   1 when a fill fails.
#######################################
_instance::vendor_fill() {
  local -a source=()
  if [[ "${1:-}" == --commit ]]; then
    source=(--commit "$2")
    shift 2
  fi
  local script _INSTANCE_VENDOR_WRITER=1
  # shellcheck disable=SC2016 # The container's shell expands these.
  script='for pair; do "${PYTHON}" -m tools.store --store "${STORE}" vendor fill "${pair#*=}" -- sh "${pair%%=*}/get.sh" || exit 1; done'
  script="export PYTHON=${_INSTANCE_PYTHON}; STORE=${STORE}; ${script}"
  instance::shared ${source[@]+"${source[@]}"} scripts tools vendor -- \
    sh -c "${script}" sh "$@"
}

#######################################
# Makes sure the vendor folders of the tree's pins are in the store, once a run
# (the marker in the run's host folder, set only after success): a `store` step
# lists the folders the store lacks, and the shared instance fills them.
# Globals:
#   INSTANCE_RUN_DIR, INSTANCE_VENDOR
# Returns:
#   1 when listing or filling fails.
#######################################
_instance::ensure_vendor() {
  local marker="${INSTANCE_RUN_DIR:?}/${_INSTANCE_VENDOR_MARKER}"
  local pair folder missing
  local -a folders=() todo=()
  [[ ! -e "${marker}" ]] || return 0
  if ((${#INSTANCE_VENDOR[@]} > 0)); then
    for pair in "${INSTANCE_VENDOR[@]}"; do
      folders+=("${pair#*=}")
    done
    missing="$(_instance::step store -- "${_INSTANCE_PYTHON}" -m tools.store \
      --store "${STORE}" vendor missing "${folders[@]}")" || return 1
    for folder in ${missing}; do
      for pair in "${INSTANCE_VENDOR[@]}"; do
        [[ "${pair#*=}" != "${folder}" ]] || todo+=("${pair}")
      done
    done
    ((${#todo[@]} == 0)) || _instance::vendor_fill "${todo[@]}" || return 1
  fi
  : >"${marker}"
}
