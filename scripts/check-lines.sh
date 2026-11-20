#!/usr/bin/env bash
#
# Check the lines of the given files against one rule, printing each match as
# <file>:<line number>:<line>. The patterns live here and nowhere else.
#
# Usage: check-lines.sh r9|r12|class-block|fetch|pid1-only|build-steps|
#            arch-test|nested-include|sys-include|cxx-core-include|
#            program-core-include|seat-core-include|cxx-system-include|
#            device-include|api-include|udev-path-io|render-pure-include|
#            render-layer-include|text-include|devices-include|seat-escape|
#            helper-core-include|device-helper-escape|process-helper-escape|
#            helper-common-escape|device-helper-neighbour|
#            process-helper-neighbour|display-escape|worker-escape|
#            client-escape|program-protocol|sandbox-include [<file>...]
#
# Exit status: 0 when no line matches, 1 when a line does, 2 on a usage error
# or when a file can't be read, whatever else matches.
#
# Guides: languages/BASH
# Test: tests/scripts/check_lines.bats

set -euo pipefail

# The hierarchy paths that the Makefile must not spell out (R9 of the old
# spec). The first and last slash of a path belong to the pattern.
readonly R9_PATHS='(applications|components|library|system|users|virtual|volumes)'

# Prints the extended regex of r12: a recipe line (one that starts with a tab,
# so comments don't count) that needs privilege. The tab is literal because
# \t isn't portable in an extended regex. The optional group lets the word
# open the recipe.
r12_regex() {
  local tab=$'\t'
  local flags='--privileged|--cap-add|--device'
  local words='mount|losetup'
  local not_name='[^a-z_-]'
  printf '^%s(.*(%s)|(.*%s)?(%s)(%s|$))' \
    "${tab}" "${flags}" "${not_name}" "${words}" "${not_name}"
}

# Prints the extended regex of a rule, or fails for an unknown rule.
rule_regex() {
  case "$1" in
    r9)
      printf '/%s([^a-z0-9.-]|$)|(^|[^a-z0-9.-])%s/' \
        "${R9_PATHS}" "${R9_PATHS}"
      ;;
    r12) r12_regex ;;
    class-block) printf 'class/block' ;;
    # A get.sh holds a release's pins and hands them to the helper (R5).
    fetch)
      printf '(^|[[:space:];&|(])'
      printf '(curl|gpg|gpgv|sha256sum|tar|unzip)[[:space:]]'
      ;;
    # Only pid1.c (and sweep.c, which is not among the checked edges) may
    # signal other processes (kill or pidfd_send_signal, also by its syscall
    # number), stop the machine or set the console log level, so the native
    # tests of the other edges can't signal, stop or quiet the test host.
    pid1-only)
      printf '(^|[^a-z_])(kill|reboot|klogctl|pidfd_send_signal)'
      printf '[[:space:]]*\\('
      printf '|(SYS_|__NR_)pidfd_send_signal'
      ;;
    # The recipe lines that build or install the shell components or the
    # image: the expensive steps, a compile, and the components' work
    # folders (the slash keeps build/obj/toybox-applets out).
    build-steps)
      printf 'gen_init_cpio -t|ukify build|sha256sum|mkdisk.sh|mkfs.erofs| -c -o '
      printf '|build/obj/(musl|bash|toybox|kernel-headers|sandbox)/'
      printf '|build/obj/(toolchain|libcxx|libcxx-native|freetype|harfbuzz)/'
      printf '|build/obj/(libevdev|mtdev|udev|libinput|xkbcommon)/'
      printf '|build/obj/(xkeyboard-config|gui-check|fonts|kdl|seat-helper)/'
      printf '|-m tools.identgen'
      ;;
    # Only sandbox.h and sys/arch.h test the architecture.
    arch-test) printf '__(x86_64|aarch64|i386)__' ;;
    # The sandbox bundle names its own headers by a short relative path: a
    # quoted include whose name has a slash. rule_allowed then takes out the
    # names that may.
    nested-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    # The sandbox core includes no edge header.
    sys-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+'
      printf '"[^"]*sys/'
      ;;
    # The C++ cores include standard headers, <fnmatch.h>, <kdl.h> and their
    # own headers: an angle include, or a quoted one with a folder.
    # rule_allowed takes out the angle includes that may. The display's
    # seat-helper core and its renderer have their own rules below.
    cxx-core-include | program-core-include | seat-core-include | \
      helper-core-include | render-pure-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+(<|"[^"]*/)'
      ;;
    # Outside sys/, an angle include names a standard header (no slash, no
    # .h) or one of ours, <solibre/...>.
    cxx-system-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+<[^>]*(/|\\.h)'
      ;;
    # Our libudev's layers include only those below them.
    device-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*device/'
      ;;
    api-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*api/'
      ;;
    # The display core's layers include none beside or above them: each rule
    # names the folder that the files it runs over may not include.
    render-layer-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*render/'
      ;;
    text-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*text/'
      ;;
    devices-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*devices/'
      ;;
    # Each display program includes only the folders of its own layers and
    # shared/ and protocol/: a quoted include with any other folder.
    # rule_allowed takes out the folders that may.
    seat-escape | device-helper-escape | process-helper-escape | \
      helper-common-escape | display-escape | worker-escape | client-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    # Neither helper names the other's folder, in an include or anywhere else.
    device-helper-neighbour) printf 'process-helper/' ;;
    process-helper-neighbour) printf 'device-helper/' ;;
    # A program names only the interfaces it speaks: a quoted include of a
    # protocol/ header. rule_allowed takes out the interfaces of the program
    # whose folder the file is in.
    program-protocol)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*protocol/'
      ;;
    # Only the worker's sandbox edge includes the sandbox bundle's header.
    sandbox-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+<sandbox\\.h>'
      ;;
    # Our libudev opens files only beneath its root descriptor (R26): no call
    # that takes a path from the process's root, and no file stream header.
    udev-path-io)
      printf '(^|[^A-Za-z0-9_])(open|fopen|opendir|readlink|stat|lstat'
      printf '|access|realpath)[[:space:]]*\\('
      printf '|^[[:space:]]*#[[:space:]]*include[[:space:]]+<(filesystem|fstream)>'
      ;;
    *) return 1 ;;
  esac
}

# Prints the extended regex of the lines a rule lets through, or nothing.
# A rule with one can't be written as a single pattern without lookahead.
rule_allowed() {
  case "$1" in
    # A name that is ../, core/, sys/, ../core/ or ../sys/ then a file.
    nested-include)
      printf 'include[[:space:]]+"(\\.\\./)?((core|sys)/)?[^"/]*"'
      ;;
    # A bare standard name, <fnmatch.h>, <kdl.h>, or a quoted name with no
    # folder.
    cxx-core-include)
      printf 'include[[:space:]]+(<([a-z0-9_]+|fnmatch\\.h|kdl\\.h)>|"[^"/]*")'
      ;;
    # A bare standard name, <kdl.h>, a quoted name with no folder, or one in
    # drawing/, one of the interfaces' codecs or shared/unique_fd.h.
    program-core-include)
      printf 'include[[:space:]]+(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"'
      printf '|"drawing/[^"/]*"'
      printf '|"protocol/(seat|worker|app|devices|processes)\\.h"'
      printf '|"shared/unique_fd\\.h")'
      ;;
    # A bare standard name, a quoted name with no folder, one in shared/, or
    # the seat interface's codec.
    seat-core-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"(shared/)?[^"/]*"'
      printf '|"protocol/seat\\.h")'
      ;;
    # A bare standard name, a quoted name with no folder, one in shared/ or
    # helper-common/core/, the helper's own core/ or a protocol/ header, whose
    # interface program-protocol checks.
    helper-core-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"(shared/|core/)?[^"/]*"'
      printf '|"helper-common/core/[^"/]*"|"protocol/(devices|processes)\\.h")'
      ;;
    # A bare standard name, a quoted name with no folder, or one in drawing/.
    render-pure-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"(drawing/)?[^"/]*")'
      ;;
    seat-escape)
      printf 'include[[:space:]]+"(core|sys|shared|protocol)/[^"/]*"'
      ;;
    # A helper's own core/ or sys/, helper-common/'s core/ or sys/, shared/ or
    # a protocol/ header.
    device-helper-escape | process-helper-escape)
      printf 'include[[:space:]]+"((core|sys|shared|protocol)/'
      printf '|helper-common/(core|sys)/)[^"/]*"'
      ;;
    # helper-common/ names its own two layers by their full path, and shared/.
    helper-common-escape)
      printf 'include[[:space:]]+"(helper-common/(core|sys)|shared)/[^"/]*"'
      ;;
    display-escape)
      printf 'include[[:space:]]+"(core|render|text|sys|devices|shared'
      printf '|drawing|protocol)/[^"/]*"'
      ;;
    worker-escape)
      printf 'include[[:space:]]+"(core|sys|shared|protocol|drawing|render'
      printf '|text)/[^"/]*"'
      ;;
    client-escape)
      printf 'include[[:space:]]+"(core|sys|shared|protocol)/[^"/]*"'
      ;;
    # The device helper speaks devices, the process helper processes, and
    # helper-common/ no interface; the core speaks devices, processes and
    # worker (and seat, until the seat helper goes); the worker worker and
    # app; the test client app. The match includes the file's name.
    program-protocol)
      printf '(^|/)seat-helper/[^:]*:[0-9]+:[^"]*"protocol/seat\\.h"'
      printf '|(^|/)device-helper/[^:]*:[0-9]+:[^"]*"protocol/devices\\.h"'
      printf '|(^|/)process-helper/[^:]*:[0-9]+:[^"]*"protocol/processes\\.h"'
      printf '|(^|/)display-core/[^:]*:[0-9]+:[^"]*"protocol/'
      printf '(seat|worker|devices|processes)\\.h"'
      printf '|(^|/)display-worker/[^:]*:[0-9]+:[^"]*"protocol/(worker|app)\\.h"'
      printf '|(^|/)test-client/[^:]*:[0-9]+:[^"]*"protocol/app\\.h"'
      ;;
    cxx-system-include) printf 'include[[:space:]]+<solibre/' ;;
    *) ;;
  esac
}

# Prints the lines of a file that match the regex and not the allowed regex
# (when there is one), with grep's status of the first search: 0 when a line
# remains, 1 when none does, 2 when it can't read the file. The filter runs
# only when the first search found lines, so its status never hides an error.
match_lines() {
  local regex="$1" allowed="$2" file="$3" lines status=0
  lines="$(LC_ALL=C grep -nHE -e "${regex}" -- "${file}" 2>/dev/null)" \
    || status=$?
  if ((status == 0)) && [[ -n "${allowed}" ]]; then
    lines="$(LC_ALL=C grep -vE -e "${allowed}" <<<"${lines}")" || status=$?
  fi
  if ((status == 0)); then
    printf '%s\n' "${lines}"
  fi
  return "${status}"
}

main() {
  local regex allowed
  if (($# < 1)) || ! regex="$(rule_regex "$1")"; then
    printf 'usage: %s r9|r12|class-block|fetch|pid1-only|build-steps|arch-test|\n\tnested-include|sys-include|cxx-core-include|program-core-include|seat-core-include|\n\thelper-core-include|cxx-system-include|device-include|api-include|udev-path-io|\n\trender-pure-include|render-layer-include|text-include|devices-include|seat-escape|\n\tdevice-helper-escape|process-helper-escape|helper-common-escape|\n\tdevice-helper-neighbour|process-helper-neighbour|display-escape|worker-escape|\n\tclient-escape|program-protocol|sandbox-include [<file>...]\n' \
      "${0##*/}" >&2
    return 2
  fi
  allowed="$(rule_allowed "$1")"
  shift

  local file matched=0 failed=0 status
  for file in "$@"; do
    status=0
    if [[ -f "${file}" ]]; then
      match_lines "${regex}" "${allowed}" "${file}" || status=$?
    else
      status=2
    fi
    case "${status}" in
      0) matched=1 ;;
      1) ;;
      *)
        printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
        failed=1
        ;;
    esac
  done
  ((failed == 0)) || return 2
  return "${matched}"
}

main "$@"
