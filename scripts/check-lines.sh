#!/usr/bin/env bash
#
# Check the lines of the given files against one rule, printing each match as
# <file>:<line number>:<line>. The patterns live here and nowhere else.
#
# Usage: check-lines.sh r9|r12|class-block|fetch|pid1-only|build-steps|
#            arch-test|nested-include|sys-include|cxx-core-include|
#            program-core-include|cxx-system-include|
#            device-include|api-include|udev-path-io|render-pure-include|
#            render-layer-include|text-include|devices-include|
#            helper-core-include|device-helper-escape|process-helper-escape|
#            helper-common-escape|device-helper-neighbour|
#            process-helper-neighbour|helper-no-kdl|display-escape|
#            worker-escape|client-escape|program-protocol|sandbox-include|
#            config-file-include|config-server-core-include|
#            config-public-include|config-client-escape|config-registry-wire|
#            config-server-escape|kit-escape|config-path-io|config-lib-kdl|
#            config-client-files|scene-include|unicode-include|
#            toolkit-public-include|toolkit-escape|app-include|
#            no-foreign-display|cleanup-trap|image-build-tag|store-writes|store-entry|
#            vendor-folder-name|store-key-pure [<file>...]
#
# Exit status: 0 when no line matches, 1 when a line does, 2 on a usage error
# or when a file can't be read, whatever else matches.
#
# Guides: languages/BASH
# Test: tests/scripts/check_lines.bats

set -euo pipefail

# The usage line, which lists every rule.
USAGE="usage: ${0##*/} r9|r12|class-block|fetch|pid1-only|build-steps|arch-test|"
USAGE+=$'\n\tnested-include|sys-include|cxx-core-include|program-core-include|'
USAGE+=$'helper-core-include|cxx-system-include|\n\tdevice-include|api-include|'
USAGE+=$'udev-path-io|render-pure-include|render-layer-include|\n\ttext-include|'
USAGE+=$'devices-include|device-helper-escape|process-helper-escape|'
USAGE+=$'helper-common-escape|\n\tdevice-helper-neighbour|'
USAGE+=$'process-helper-neighbour|helper-no-kdl|'
USAGE+=$'display-escape|worker-escape|client-escape|'
USAGE+=$'\n\tprogram-protocol|sandbox-include|config-file-include|'
USAGE+=$'config-server-core-include|config-public-include|\n\t'
USAGE+=$'config-client-escape|config-registry-wire|config-server-escape|'
USAGE+=$'kit-escape|\n\tconfig-path-io|config-lib-kdl|config-client-files|scene-include|'
USAGE+=$'\n\tunicode-include|toolkit-public-include|toolkit-escape|app-include|'
USAGE+=$'\n\tno-foreign-display|cleanup-trap|image-build-tag|store-writes|store-entry|vendor-folder-name|store-key-pure'
USAGE+=$' [<file>...]'
readonly USAGE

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

# Prints the extended regex of the path calls that the server and the library
# make none of, whatever other calls a rule adds.
config_path_io_regex() {
  printf '(^|[^A-Za-z0-9_])(open|fopen|opendir|stat|lstat|access|realpath'
  printf '|chmod|chown|unlink|rename|mkdir)[[:space:]]*\\('
  printf '|^[[:space:]]*#[[:space:]]*include[[:space:]]+<(filesystem|fstream)>'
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
      printf '|build/obj/(libunibreak|libunibreak-native|sheenbidi|sheenbidi-native)/'
      printf '|build/obj/(xkeyboard-config|gui-check|fonts|kdl|device-helper|process-helper)/'
      printf '|-m tools.identgen|build --name '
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
    # helper cores and its renderer have their own rules below.
    cxx-core-include | program-core-include | helper-core-include | \
      render-pure-include)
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
    device-helper-escape | process-helper-escape | helper-common-escape | \
      display-escape | worker-escape | client-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    # The process helper reads no manifest, so it includes no KDL header.
    helper-no-kdl)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*[Kk][Dd][Ll]'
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
    # The config bundle's layers. The pure ones include a standard name,
    # <kdl.h> or a header of the folders below them, so any angle include
    # and any quoted one with a folder is a match, less what rule_allowed
    # lets through.
    config-file-include | config-server-core-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+(<|"[^"]*/)'
      ;;
    # The public header includes a standard name and core/types.h only.
    config-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # Quoted includes with a folder, less the folders each rule allows.
    config-client-escape | config-server-escape | kit-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    # The registry (R59) names no wire header.
    config-registry-wire)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"([^"]*/)?protocol\\.h"'
      ;;
    # The server reaches files by descriptor only (R22): none of the calls
    # that take a path from the process's root, and no file stream header.
    config-path-io) config_path_io_regex ;;
    # The library writes no file (R19): the path calls and the *at calls.
    config-client-files)
      config_path_io_regex
      printf '|(^|[^A-Za-z0-9_])(openat|mkdirat|unlinkat)[[:space:]]*\\('
      printf '|(^|[^A-Za-z0-9_])renameat'
      ;;
    # The library's archive holds no KDL (R59): neither the KDL header nor a
    # header of the file layer, which needs it.
    config-lib-kdl)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+'
      printf '(<kdl\\.h>|"([^"]*/)?file/[^"]*")'
      ;;
    # The scene rules are pure: an angle include or a quoted one with a
    # folder, less the standard names and the app interface.
    scene-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+(<|"[^"]*/)'
      ;;
    # An app's files name the public API and their own bundle. The lines
    # that may be wrong are an angle include, a quoted one with a folder,
    # and a quoted main.cc, main.h or Files' view header, which have none.
    app-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+(<|"[^"]*/'
      printf '|"(main\\.(cc|h)|files_(window|main)\\.h)")'
      ;;
    # Only the worker's Unicode edge includes the headers of libunibreak and
    # SheenBidi, in a path or not.
    unicode-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]([^>"]*/)?'
      printf '(linebreak|graphemebreak|wordbreak|unibreak[a-z]*|SheenBidi'
      printf '|SB[A-Za-z]+)\\.h[>"]'
      ;;
    # A public header of the toolkit includes standard names and its own
    # headers, and names nothing of the protocol or the display.
    toolkit-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '|protocol::|solibre::display'
      ;;
    # The toolkit's layers include a quoted name with a folder or one of our
    # angle names only as the layer's list allows.
    toolkit-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+("[^"]*/|<solibre/)'
      ;;
    # No bundle that draws for itself names a Wayland, X11 or xcb header.
    no-foreign-display)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf '([Ww]ayland|X11|xcb)'
      ;;
    # Only scripts/cleanup.sh sets a trap (shared-store R4): a command that
    # starts a line or follows a list operator, a then or a do.
    cleanup-trap)
      printf '(^|[;&|({]|[[:space:]](then|do))[[:space:]]*'
      printf 'trap[[:space:]]'
      ;;
    # Only scripts/build-image.sh builds an image with a tag (shared-store
    # R7), so every replaced image is removed.
    image-build-tag)
      printf '(^|[;&|({[:space:]])docker[[:space:]]+build[[:space:]]'
      printf '(.*[[:space:]])?(--tag|-t)([[:space:]=]|$)'
      ;;
    # Only tools/store writes the store (shared-store R16): no other line
    # spells its path, or runs a command that changes it.
    store-writes)
      printf '(^|[^[:alnum:]_.-])/store([^[:alnum:]_.-]|$)'
      printf '|(^|[^[:alnum:]_.-])(rm|mv|cp|ln|mkdir|touch|install)'
      printf '[[:space:]].*[$][({]STORE[})]'
      printf '|(^|[^-])>[^|&;]*[$][({]STORE[})]'
      ;;
    # Only the package itself is the store's entry point (shared-store R16):
    # nothing else names one of its modules or files.
    store-entry) printf 'tools[./]store[./][A-Za-z_]' ;;
    # Only scripts/vendor-folders.sh spells a Subpath mount, so a folder's
    # name and mount have one meaning in every script (shared-store R10), and
    # only scripts/migrate-store spells the start of a vendor volume's name,
    # which no checkout keeps now.
    vendor-folder-name) printf 'volume-subpath=|myfoss-os-vendor-' ;;
    # tools/store/key.py is pure (shared-store R17): it imports only what
    # hashes and describes types, so a key can't depend on the machine.
    store-key-pure) printf '^[[:space:]]*(import|from)[[:space:]]' ;;
    *) return 1 ;;
  esac
}

# Prints the extended regex of the lines a rule lets through, or nothing,
# for the given file. A rule with one can't be written as a single pattern
# without lookahead. The config bundle's escape rules run over several
# folders at once, and a folder may allow a header another does not, so they
# look at where the file is.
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
    # drawing/, one of the interfaces' codecs or kit/unique_fd.h.
    program-core-include)
      printf 'include[[:space:]]+(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"'
      printf '|"drawing/[^"/]*"'
      printf '|"protocol/(worker|app|devices|processes)\\.h"'
      printf '|"scene/[^"/]*"|"kit/unique_fd\\.h")'
      ;;
    # A bare standard name, a quoted name with no folder, one in shared/ or
    # helper-common/core/, the helper's own core/ or a protocol/ header, whose
    # interface program-protocol checks.
    helper-core-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"(shared/|core/)?[^"/]*"'
      printf '|"helper-common/core/[^"/]*"|"protocol/(devices|processes)\\.h"'
      printf '|"kit/unique_fd\\.h")'
      ;;
    # A bare standard name, a quoted name with no folder, or one in drawing/.
    render-pure-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"(drawing/)?[^"/]*")'
      ;;
    # A helper's own core/ or sys/, helper-common/'s core/ or sys/, shared/ or
    # a protocol/ header.
    device-helper-escape | process-helper-escape)
      printf 'include[[:space:]]+"((core|sys|shared|protocol|kit)/'
      printf '|helper-common/(core|sys)/)[^"/]*"'
      ;;
    # helper-common/ names its own two layers by their full path, and shared/.
    helper-common-escape)
      printf 'include[[:space:]]+"(helper-common/(core|sys)|shared|kit)/[^"/]*"'
      ;;
    display-escape)
      printf 'include[[:space:]]+("(core|render|text|sys|devices|shared'
      printf '|drawing|protocol|kit)/[^"/]*"'
      printf '|"scene/(menus|kept_messages)\\.h")'
      ;;
    worker-escape)
      printf 'include[[:space:]]+"(core|sys|shared|protocol|drawing|render'
      printf '|text|scene|kit)/[^"/]*"'
      ;;
    client-escape)
      printf 'include[[:space:]]+"(core|sys|shared|protocol|kit)/[^"/]*"'
      ;;
    # The device helper speaks devices, the process helper processes, and
    # helper-common/ no interface; the core speaks devices, processes and
    # worker; the worker worker and app; the test client app. The match
    # includes the file's name.
    program-protocol)
      printf '(^|/)device-helper/[^:]*:[0-9]+:[^"]*"protocol/devices\\.h"'
      printf '|(^|/)process-helper/[^:]*:[0-9]+:[^"]*"protocol/processes\\.h"'
      printf '|(^|/)display-core/[^:]*:[0-9]+:[^"]*"protocol/'
      printf '(worker|devices|processes)\\.h"'
      printf '|(^|/)display-worker/[^:]*:[0-9]+:[^"]*"protocol/(worker|app)\\.h"'
      printf '|(^|/)test-client/[^:]*:[0-9]+:[^"]*"protocol/app\\.h"'
      printf '|(^|/)org\\.solibre\\.toolkit/[^:]*:[0-9]+:[^"]*"protocol/app\\.h"'
      ;;
    # Our headers anywhere, and any system header in the sys/ of the toolkit,
    # the desktop and Files.
    cxx-system-include)
      case "$2" in
        */org.solibre.toolkit/sys/* | */org.solibre.desktop/sys/* | \
          */org.solibre.files/sys/*)
          printf 'include[[:space:]]+<'
          ;;
        *) printf 'include[[:space:]]+<solibre/' ;;
      esac
      ;;
    scene-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"protocol/app\\.h")'
      ;;
    toolkit-public-include)
      printf '^[^:]*:[0-9]+:[[:space:]]*#[[:space:]]*include[[:space:]]+'
      printf '(<[a-z0-9_]+>|<solibre/toolkit/[^>]*>)'
      ;;
    toolkit-escape) toolkit_allowed "$2" ;;
    app-include) app_allowed "$2" ;;
    # A bare standard name, <kdl.h>, or a quoted name with no folder or the
    # folder core/ (and, for the server's core, file/).
    config-file-include)
      printf 'include[[:space:]]+(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"|"core/[^"/]*")'
      ;;
    config-server-core-include)
      printf 'include[[:space:]]+'
      printf '(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"|"(core|file)/[^"/]*")'
      ;;
    config-public-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"core/types\\.h")'
      ;;
    config-client-escape) config_client_allowed "$2" ;;
    config-server-escape)
      printf 'include[[:space:]]+"(core|file|server/core|server/sys|kit)/[^"/]*"'
      ;;
    kit-escape) printf 'include[[:space:]]+"kit/[^"/]*"' ;;
    # Every line of the cleanup library and of tidy-cached.sh, which gate-speed
    # R5 keeps from sourcing anything.
    cleanup-trap)
      case "$2" in
        */cleanup.sh | */tidy-cached.sh) printf '.' ;;
        *) ;;
      esac
      ;;
    # Every line of the image builder, and a comment anywhere else.
    image-build-tag)
      case "$2" in
        */build-image.sh) printf '.' ;;
        *) printf '^[^:]*:[0-9]+:[[:space:]]*#' ;;
      esac
      ;;
    # Every line of the store's own folder; elsewhere the definitions of the
    # STORE variables, the store's mount and comments.
    store-writes)
      case "$2" in
        tools/store/* | */tools/store/*) printf '.' ;;
        *)
          printf '^[^:]*:[0-9]+:[[:space:]]*#'
          printf '|^[^:]*:[0-9]+:[[:space:]]*(readonly[[:space:]]+|export[[:space:]]+)*'
          printf 'STORE[[:space:]]*(:=|\\?=|=)'
          printf '|myfoss-os-store:/store'
          ;;
      esac
      ;;
    # Every line of the store's own folder, and a comment anywhere else.
    store-entry)
      case "$2" in
        tools/store/* | */tools/store/*) printf '.' ;;
        *) printf '^[^:]*:[0-9]+:[[:space:]]*#' ;;
      esac
      ;;
    # The Subpath mounts of the vendor folders script, the old volumes' names
    # in the migration script, and a comment anywhere else.
    vendor-folder-name)
      case "$2" in
        */vendor-folders.sh) printf '^[^:]*:[0-9]+:.*volume-subpath=' ;;
        */migrate-store) printf '^[^:]*:[0-9]+:.*myfoss-os-vendor-' ;;
        *) printf '^[^:]*:[0-9]+:[[:space:]]*#' ;;
      esac
      ;;
    # The standard modules a key may use, and the future statement.
    store-key-pure)
      printf '^[^:]*:[0-9]+:[[:space:]]*(import[[:space:]]+(hashlib|dataclasses|typing)'
      printf '[[:space:]]*$|from[[:space:]]+(__future__|hashlib|collections\\.abc|dataclasses|typing)'
      printf '[[:space:]]+import[[:space:]])'
      ;;
    *) ;;
  esac
}

# Prints the regex of the includes a file of the toolkit may make, by its
# layer: core/ names the scene rules, the app interface and the two plain
# public headers, api/ names core/ and the public headers, and sys/ adds to
# core's list core/, three shared headers, the kit's descriptor owner (which
# the shared transport's own types are made of) and the paths header. A file in
# no layer may make none.
toolkit_allowed() {
  local core='"scene/[^"/]*"|"protocol/app\.h"|<solibre/toolkit/(error|types)\.h>'
  case "$1" in
    */core/*) printf 'include[[:space:]]+(%s)' "${core}" ;;
    */api/*)
      printf 'include[[:space:]]+("core/[^"/]*"|<solibre/toolkit/[^>/]*>)'
      ;;
    */sys/*)
      printf 'include[[:space:]]+(%s|"core/[^"/]*"' "${core}"
      printf '|"shared/(transport|sealed|runtime_layout)\.h"'
      printf '|"kit/unique_fd\.h"|<solibre/paths\.h>)'
      ;;
    *) ;;
  esac
}

# Prints the regex of the includes a file of an app (the demo, the desktop or
# Files) may make, by where it is. A test names anything its bundle may,
# and app_denied takes out main.cc. A source file in core/ names standard
# headers; one in sys/ also system headers, <solibre/paths.h> and core/;
# main.cc the public API, core/ and sys/; any other the public API and core/.
# A quoted name with no folder is the bundle's own.
app_allowed() {
  local std='<[a-z0-9_]+>' own='"[^"/]*"' toolkit='<solibre/toolkit/[^>]*>'
  case "$1" in
    */tests/* | tests/*) printf 'include[[:space:]]+(<|")' ;;
    */core/*) printf 'include[[:space:]]+(%s|%s)' "${std}" "${own}" ;;
    */sys/*)
      printf 'include[[:space:]]+(%s|%s|<solibre/paths\\.h>|"core/[^"/]*"' \
        "${std}" "${own}"
      printf '|<(sys|linux)/[^>]*>|<[a-z0-9_]+\\.h>)'
      ;;
    */main.cc)
      printf 'include[[:space:]]+(%s|%s|%s|"(core|sys)/[^"/]*")' \
        "${std}" "${own}" "${toolkit}"
      ;;
    *)
      printf 'include[[:space:]]+(%s|%s|%s|"core/[^"/]*")' \
        "${std}" "${own}" "${toolkit}"
      ;;
  esac
}

# Prints the regex of the includes of an app's file that fail whatever the
# file may include: main.cc and main.h, and Files' view headers outside Files'
# own files and the desktop-render tests.
app_denied() {
  local denied='"([^"]*/)?main\.(cc|h)"'
  case "$1" in
    */org.solibre.files/* | tests/org.solibre.desktop/render/* | \
      */tests/org.solibre.desktop/render/*) ;;
    *) denied+='|"([^"]*/)?files_(window|main)\.h"' ;;
  esac
  printf 'include[[:space:]]+(%s)' "${denied}"
}

# Prints the regex of the includes of a file of the config library or the
# probe: the folders of the client's side, the file layer for the probe, and
# the library's internal header for the probe's own edge.
config_client_allowed() {
  local names='(core|kit|probe/core|probe/sys)/[^"/]*'
  case "$1" in
    */probe/sys/*) names+='|file/[^"/]*|sys/internal\.h' ;;
    */probe/*) names+='|file/[^"/]*' ;;
    *) ;;
  esac
  printf 'include[[:space:]]+"(%s)"' "${names}"
}

# Prints the extended regex of the lines a rule fails whatever it lets
# through, or nothing.
rule_denied() {
  case "$1" in
    # The server includes the core's files but the client's session.
    config-server-escape) printf 'include[[:space:]]+"core/client\\.h"' ;;
    app-include) app_denied "$2" ;;
    *) ;;
  esac
}

# Prints the lines of a file that match the regex and not the allowed regex
# (when there is one), and the lines that match the denied regex (when there
# is one) whatever the allowed regex says, with grep's status of the first
# search: 0 when a line remains, 1 when none does, 2 when it can't read the
# file. The filters run only when the first search found lines, so their
# status never hides an error.
match_lines() {
  local regex="$1" allowed="$2" denied="$3" file="$4" lines status=0
  lines="$(LC_ALL=C grep -nHE -e "${regex}" -- "${file}" 2>/dev/null)" \
    || status=$?
  if ((status == 0)) && [[ -n "${allowed}" ]]; then
    lines="$(filter_lines "${allowed}" "${denied}" "${lines}")" || status=$?
  fi
  if ((status == 0)); then
    printf '%s\n' "${lines}"
  fi
  return "${status}"
}

# Prints the lines that don't match the allowed regex, and those that match
# the denied one, in line order. Fails when it prints none.
filter_lines() {
  local allowed="$1" denied="$2" lines="$3" kept status=0
  kept="$(LC_ALL=C grep -vE -e "${allowed}" <<<"${lines}")" || status=$?
  if [[ -n "${denied}" ]]; then
    kept+=$'\n'"$(LC_ALL=C grep -E -e "${denied}" <<<"${lines}" || true)"
    kept="$(sed '/^$/d' <<<"${kept}" | sort -t: -k2,2n -u)"
    status=0
    [[ -n "${kept}" ]] || status=1
  fi
  ((status == 0)) || return "${status}"
  printf '%s\n' "${kept}"
}

main() {
  local regex
  if (($# < 1)) || ! regex="$(rule_regex "$1")"; then
    printf '%s\n' "${USAGE}" >&2
    return 2
  fi
  local rule="$1"
  shift

  local file allowed denied matched=0 failed=0 status
  for file in "$@"; do
    status=0
    if [[ -f "${file}" ]]; then
      allowed="$(rule_allowed "${rule}" "${file}")"
      denied="$(rule_denied "${rule}" "${file}")"
      match_lines "${regex}" "${allowed}" "${denied}" "${file}" || status=$?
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
