# shellcheck shell=sh
#
# Docker names (two-instances R2, R13, R42): the one place that forms or
# matches a Docker name of the project, and that maps a folder to its
# instance. A script sources this file, with INSTANCE_SCRIPTS set to the
# scripts folder. It runs no docker command.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: lib/instance/instance.bash, scripts/image-build/build-dev-image.sh,
#          scripts/on-commit/gate.bash, scripts/on-worktree-removal/remove-instance-and-views.bash,
#          scripts/by-hand/prune-gone-checkout-instances.sh.
#
# Guides: languages/SH

readonly NAME_PREFIX='softwareforliberty-solibre-os'
readonly SHARED_CONTAINER="${NAME_PREFIX}-shared"
readonly STORE_VOLUME="${NAME_PREFIX}-store"

#######################################
# Prints the container name of a checkout instance, which is its work
# volume's name too.
# Arguments:
#   The checkout name.
#######################################
instance_container() {
  printf '%s-%s\n' "${NAME_PREFIX}" "$1"
}

# Prints the dev image's tag. Arguments: the inputs' hash.
dev_image() {
  printf '%s-dev:%s\n' "${NAME_PREFIX}" "$1"
}

# Prints the amd64 image's tag. Arguments: the inputs' hash.
amd64_image() {
  printf '%s-dev-amd64:%s\n' "${NAME_PREFIX}" "$1"
}

# Prints the extended regular expression of a checkout instance's container
# and volume name. checkout-suffix.sh turns each run of characters outside
# [a-z0-9] into a dash and cuts the name to 20 characters, so the name can
# start or end with a dash.
_name_checkout_pattern() {
  printf '^%s-[a-z0-9-]{1,20}-[0-9a-f]{6}$' "${NAME_PREFIX}"
}

# Succeeds when a name is a checkout instance's container or volume name.
# Arguments: the name.
instance_is_checkout_name() {
  printf '%s\n' "$1" | grep -qE "$(_name_checkout_pattern)"
}

#######################################
# Prints what prune matches each known name of the project against, one a
# line: the kind of thing, a space, and an extended regular expression.
# Kinds: shared (the shared container), store (its volume), checkout (a
# checkout instance's container and work volume) and image.
#######################################
instance_patterns() {
  printf 'shared ^%s$\n' "${SHARED_CONTAINER}"
  printf 'store ^%s$\n' "${STORE_VOLUME}"
  printf 'checkout %s\n' "$(_name_checkout_pattern)"
  printf 'image ^%s-dev(-amd64)?:[0-9a-f]{12}$\n' "${NAME_PREFIX}"
}

# Prints the resolved path of a folder, or fails. Arguments: the folder.
_name_resolve() {
  (cd -- "$1" && pwd -P)
}

# Prints the resolved top of the git worktree a folder is in, or the
# resolved folder itself when it is in none, so that a script run from a
# subfolder names its checkout. Arguments: the folder.
_name_top() {
  _name_top_dir=$(git -C "$1" rev-parse --show-toplevel 2>/dev/null) \
    || _name_top_dir=$1
  _name_resolve "${_name_top_dir}"
}

# Prints the resolved git common dir of a folder, which every worktree of one
# repository shares. Arguments: the folder.
_name_common() {
  _name_common_dir=$(git -C "$1" rev-parse --git-common-dir 2>/dev/null) \
    || return 1
  case "${_name_common_dir}" in
    /*) _name_resolve "${_name_common_dir}" ;;
    *) _name_resolve "$1/${_name_common_dir}" ;;
  esac
}

#######################################
# Prints the checkout name of a checkout's root: its suffix without the
# dash, or for the main checkout, which has none, main- and the hash of its
# path. Arguments: the resolved root.
#######################################
instance_checkout_name() {
  _name_suffix=$(sh "${INSTANCE_SCRIPTS:?}/lib/checkout-suffix.sh" "$1") \
    || return 1
  if [ -n "${_name_suffix}" ]; then
    printf '%s\n' "${_name_suffix#-}"
    return 0
  fi
  _name_hash=$(sh "${INSTANCE_SCRIPTS}/lib/checkout-suffix.sh" --hash "$1") \
    || return 1
  printf 'main-%s\n' "${_name_hash}"
}

# Succeeds when a path is a child worktree's: <P>/.vibes/<name>/audit,
# check-all or base (a tree of the base commit, to compare a failure
# against). Arguments: the path.
_name_is_child() {
  case "$1" in
    */.vibes/*/audit | */.vibes/*/check-all | */.vibes/*/base) return 0 ;;
    *) return 1 ;;
  esac
}

#######################################
# Succeeds when a folder is the checkout a child worktree belongs to: the
# top of a git worktree of the same repository, and not itself a child.
# Arguments:
#   The candidate, then the child's resolved common dir.
#######################################
_name_is_parent() {
  [ -d "$1" ] || return 1
  _name_is_child "$1" && return 1
  [ "$(_name_top "$1")" = "$1" ] || return 1
  [ "$(_name_common "$1" || printf 'none')" = "$2" ]
}

#######################################
# Prints the context of a folder, one field a line: the checkout root, the
# checkout name, the tree kind (checkout, gate, audit, check-all or base) and the
# tree path.
#
# A gate copy (VIBES_GATE_CHECKOUT set) has the checkout the variable names
# as its root and the copy as its tree path. A child worktree, whose folder
# is <P>/.vibes/<name>/audit, check-all or base with <P> a checkout of the same
# repository (R13), has <P> as its root and its path under <P> as its tree
# path. Anything else is a checkout of its own. Every path is resolved, the
# top of its worktree first, so the name, the label and the hash agree.
# Arguments:
#   The folder.
#######################################
instance_context() {
  _ctx_folder=$(_name_top "$1") || return 1
  if [ -n "${VIBES_GATE_CHECKOUT:-}" ]; then
    _ctx_root=$(_name_top "${VIBES_GATE_CHECKOUT}") || return 1
    printf '%s\n%s\ngate\n%s\n' "${_ctx_root}" \
      "$(instance_checkout_name "${_ctx_root}")" "${_ctx_folder}"
    return 0
  fi
  if _name_is_child "${_ctx_folder}"; then
    _ctx_kind=${_ctx_folder##*/}
    _ctx_root=${_ctx_folder%/.vibes/*}
    if _name_is_parent "${_ctx_root}" "$(_name_common "${_ctx_folder}")"; then
      printf '%s\n%s\n%s\n%s\n' "${_ctx_root}" \
        "$(instance_checkout_name "${_ctx_root}")" "${_ctx_kind}" \
        "${_ctx_folder#"${_ctx_root}"/}"
      return 0
    fi
  fi
  printf '%s\n%s\ncheckout\n%s\n' "${_ctx_folder}" \
    "$(instance_checkout_name "${_ctx_folder}")" "${_ctx_folder}"
}
