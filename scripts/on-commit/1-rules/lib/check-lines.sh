#!/usr/bin/env bash
#
# Task: checks the lines of the files given against one boundary rule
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
#            worker-escape|client-escape|display-config-include|
#            program-protocol|sandbox-include|
#            config-file-include|config-service-core-include|
#            config-public-include|config-client-escape|config-registry-wire|
#            config-service-escape|kit-escape|config-path-io|config-lib-kdl|
#            config-client-files|scene-include|unicode-include|
#            toolkit-public-include|toolkit-escape|app-include|node-kinds|
#            toolkit-below|unique-fd-copies|app-modifiers|focus-color|
#            window-kind-frame|worker-no-editing|core-no-menus|own-enabled|
#            toolkit-own-enabled|
#            disabled-color|cross-tests|
#            files-config-include|files-kdl-include|card-layout-copies|
#            no-foreign-display|cleanup-trap|image-build-tag|store-writes|store-entry|
#            vendor-folder-name|store-key-pure|docker-create|docker-call|
#            docker-exec|shared-drop|instance-entry|
#            rootfs-export|sandbox-privilege|docker-name|old-names|store-writer|
#            fuzz-run|fuzz-core-pure|fuzz-check-pure|fuzz-entry|
#            step-log-file|time-line-format|step-log-entry|
#            cpu-weight|pass-tag|inputs-entry|inputs-core-pure|inputs-leaf|
#            mutation-steps-home|mutation-steps-entry|scope-core-pure|
#            scope-entry|pass-library-entry|native-prefix-in-checkout|
#            compare-step|comparer-entry|kmsg-scan|mutation-describe-entry|
#            kind-map-reader|kind-map-entry|bundle-folder|bundle-glob|
#            make-filter-pattern|
#            service-path|service-line|make-reader-entry|
#            pinned-places-core-include|pinned-places-reach|
#            pinned-places-include|config-app-id|
#            pinned-places-public-include|pinned-places-client-escape|
#            pinned-places-probe-include|pinned-places-service-escape|
#            pinned-places-chooser-include|
#            file-operations-no-toolkit|file-chooser-no-services|
#            library-core-include|file-chooser-views-include|
#            library-public-include|worker-no-slider|box-pointer-no-seen|
#            slider-value-home|worker-box-press-home|
#            toolkit-box-presses-home
#            [<file>...]
#
# Exit status: 0 when no line matches, 1 when a line does, 2 on a usage error
# or when a file can't be read, whatever else matches.
#
# Guides: languages/BASH

set -euo pipefail

# The usage line, which lists every rule.
USAGE="usage: ${0##*/} r9|r12|class-block|fetch|pid1-only|build-steps|arch-test|"
USAGE+=$'\n\tnested-include|sys-include|cxx-core-include|program-core-include|'
USAGE+=$'helper-core-include|cxx-system-include|\n\tdevice-include|api-include|'
USAGE+=$'udev-path-io|render-pure-include|render-layer-include|\n\ttext-include|'
USAGE+=$'devices-include|device-helper-escape|process-helper-escape|'
USAGE+=$'helper-common-escape|\n\tdevice-helper-neighbour|'
USAGE+=$'process-helper-neighbour|helper-no-kdl|'
USAGE+=$'display-escape|worker-escape|client-escape|display-config-include|'
USAGE+=$'\n\tprogram-protocol|sandbox-include|config-file-include|'
USAGE+=$'config-service-core-include|config-public-include|\n\t'
USAGE+=$'config-client-escape|config-registry-wire|config-service-escape|'
USAGE+=$'kit-escape|\n\tconfig-path-io|config-lib-kdl|config-client-files|scene-include|'
USAGE+=$'\n\tunicode-include|toolkit-public-include|toolkit-escape|app-include|'
USAGE+=$'node-kinds|\n\ttoolkit-below|unique-fd-copies|app-modifiers|'
USAGE+=$'focus-color|window-kind-frame|worker-no-editing|core-no-menus|'
USAGE+=$'own-enabled|toolkit-own-enabled|disabled-color|'
USAGE+=$'cross-tests|'
USAGE+=$'\n\tfiles-config-include|files-kdl-include|card-layout-copies|'
USAGE+=$'\n\tno-foreign-display|cleanup-trap|image-build-tag|store-writes|store-entry|vendor-folder-name|store-key-pure'
USAGE+=$'|\n\tdocker-create|docker-call|docker-exec|shared-drop|instance-entry|'
USAGE+=$'rootfs-export|sandbox-privilege|docker-name|old-names|'
USAGE+='store-writer|fuzz-run|fuzz-core-pure|fuzz-check-pure|fuzz-entry|'
USAGE+='step-log-file|time-line-format|step-log-entry|'
USAGE+=$'\n\tcpu-weight|pass-tag|inputs-entry|inputs-core-pure|inputs-leaf|'
USAGE+=$'\n\tmutation-steps-home|mutation-steps-entry|scope-core-pure|scope-entry|'
USAGE+=$'\n\tpass-library-entry|native-prefix-in-checkout|compare-step|'
USAGE+='comparer-entry|kmsg-scan|mutation-describe-entry|'
USAGE+=$'\n\tkind-map-reader|kind-map-entry|bundle-folder|bundle-glob|'
USAGE+=$'make-filter-pattern'
USAGE+=$'|\n\tservice-path|service-line|make-reader-entry|'
USAGE+=$'pinned-places-core-include|pinned-places-reach|'
USAGE+=$'\n\tpinned-places-include|config-app-id|'
USAGE+=$'pinned-places-public-include|\n\tpinned-places-client-escape|'
USAGE+=$'pinned-places-probe-include|pinned-places-service-escape|'
USAGE+=$'\n\tpinned-places-chooser-include'
USAGE+=$'|\n\tfile-operations-no-toolkit|file-chooser-no-services|'
USAGE+=$'library-core-include|file-chooser-views-include|'
USAGE+=$'library-public-include|\n\tworker-no-slider|box-pointer-no-seen|'
USAGE+=$'slider-value-home|worker-box-press-home|\n\t'
USAGE+=$'toolkit-box-presses-home'
USAGE+=$' [<file>...]'
readonly USAGE

# The hierarchy paths that the Makefile must not spell out (R9 of the old
# spec). The first and last slash of a path belong to the pattern.
readonly R9_PATHS='(applications|components|library|system|users|virtual|volumes)'

# A line that is a comment, in the `<file>:<line>:<text>` form grep prints.
readonly COMMENT_LINE='^[^:]*:[0-9]+:[[:space:]]*#'

# A line that runs docker with a subcommand (the design's docker-call).
readonly DOCKER_CALL='(^|[^[:alnum:]_./-])docker[[:space:]]+(run|create|start|stop|restart|kill|rm|rmi|ps|exec|volume|inspect|image|images|network|container|build|buildx|load|save|pull|push|tag|cp|logs|info|version|system|wait|events|commit|diff|export|import|history|login|top|stats|rename|update|pause|unpause|port|attach|manifest|context|compose|builder|plugin)([^[:alnum:]_-]|$)'

# A line of the Step sandbox that runs a program by a path under the folders
# it mounts, and one that sources a file.
readonly SANDBOX_RUN='(^|[;&|({]|[[:space:]](then|do|exec))[[:space:]]*(\.|source|exec)?[[:space:]]*"?/(checkout|work|store|os)/'
readonly SANDBOX_SOURCE='(^|[;&|({]|[[:space:]](then|do))[[:space:]]*(\.|source)[[:space:]]'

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

# Prints the extended regex of the path calls that the service and the library
# make none of, whatever other calls a rule adds.
config_path_io_regex() {
  printf '(^|[^A-Za-z0-9_])(open|fopen|opendir|stat|lstat|access|realpath'
  printf '|chmod|chown|unlink|rename|mkdir)[[:space:]]*\\('
  printf '|^[[:space:]]*#[[:space:]]*include[[:space:]]+<(filesystem|fstream)>'
}

# True for the Step sandbox's files, which may spell SYS_ADMIN but run and
# source nothing under the checkout, the work folder, the store or the tree.
is_sandbox_file() {
  case "$1" in
    docker/step-sandbox/* | */docker/step-sandbox/*) return 0 ;;
    *) return 1 ;;
  esac
}

# Prints the regex sandbox-privilege holds a file to: a program run by a path
# under the folders the sandbox mounts, and any sourcing, for the sandbox;
# SYS_ADMIN for any other file.
sandbox_privilege_regex() {
  if is_sandbox_file "$1"; then
    printf '%s|%s' "${SANDBOX_RUN}" "${SANDBOX_SOURCE}"
  else
    printf 'SYS_ADMIN'
  fi
}

# Prints the extended regex of a name that begins with the prefix and is none
# of the given names, the entry points of a reader: a name that leaves one of
# them at a letter it doesn't have, that stops short of one, or that goes on
# past one. The letters of a name are a-z and _. A node of the names' trie is
# a prefix of a name, written `n<prefix>` to let the empty one be a key.
entry_regex() {
  local prefix="$1" name node letter other alternatives='' i
  local -A nodes=([n]=1) complete=()
  shift
  for name in "$@"; do
    complete["n${name}"]=1
    for ((i = 1; i <= ${#name}; i++)); do
      nodes["n${name:0:i}"]=1
    done
  done
  for node in "${!nodes[@]}"; do
    other=''
    for letter in {a..z} _; do
      [[ -n "${nodes[${node}${letter}]:-}" ]] || other+="${letter}"
    done
    other="[${other}]"
    alternatives+="|${node#n}${other}"
    [[ -n "${complete[${node}]:-}" ]] || alternatives+="|${node#n}([^a-z_]|\$)"
  done
  printf '%s(%s)' "${prefix}" "${alternatives#|}"
}

# Prints the extended regex of a rule, or fails for an unknown rule. The
# second argument, the file, matters only to the rule whose pattern depends
# on it.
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
      printf 'gen_init_cpio -t|ukify build|sha256sum|disk-build-gpt-image.sh|mkfs.erofs| -c -o '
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
    # Only the core's edge names the config library: a quoted or angle include
    # of config.h, or of sys/internal.h, which rule_allowed takes out for the
    # two files that may.
    display-config-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?(config|internal)\\.h[>"]'
      ;;
    # Only the app edits text, through the toolkit (file-tracking): the worker
    # and its tests include none of the editors, which live in the toolkit's
    # core, whatever folder the include names.
    worker-no-editing)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"([^"]*/)?'
      printf '(field_editor|area_editor|grid_editor|text_keys'
      printf '|press_counter)\\.h"'
      ;;
    # The display core holds no menu (file-tracking R42): it counts a set's
    # batches and keeps shortcuts, so it names none of the scene's menu
    # holders, whatever header would give them.
    core-no-menus)
      printf '\\b(AppMenus|MenuSpec|ItemList)\\b'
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
    config-file-include | config-service-core-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+(<|"[^"]*/)'
      ;;
    # The public header includes a standard name and core/types.h only.
    config-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # Quoted includes with a folder, less the folders each rule allows.
    config-client-escape | config-service-escape | kit-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    # The registry (R59) names no wire header.
    config-registry-wire)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"([^"]*/)?protocol\\.h"'
      ;;
    # The service reaches files by descriptor only (R22): none of the calls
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
    # Only the config edges name the config library (files-app R33): an
    # include of config.h or sys/internal.h, or of the loop watch helper's,
    # which rule_allowed takes out for the files that may.
    # sys/internal.h is allowed in none: the tests reach a scripted service
    # through Options::socket_path in config.h (config R5, R6).
    files-config-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?(config|internal|config_watch)\\.h[>"]'
      ;;
    # No app copies the card layout (adoption R10): no source line of the
    # apps, the desktop or the file-chooser library names the theme's
    # card.padding, which the toolkit's SetCardContent reads for them.
    card-layout-copies) printf 'card\\.padding' ;;
    # Only the record edge names the KDL parser (files-app R33).
    files-kdl-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?kdl\\.h[>"]'
      ;;
    # The worker's node kinds are the thirteen (toolkit-showcase, ADR 0032):
    # the names a `value` of the `node-kind` enum may hold, which node_kinds
    # reads.
    node-kinds)
      printf 'box|text|surface|region|button|field|scroll|list|text-area'
      printf '|switch|grid|choice|divider'
      ;;
    # Only the display's Unicode edge includes the headers of libunibreak and
    # SheenBidi, in a path or not.
    unicode-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]([^>"]*/)?'
      printf '(linebreak|graphemebreak|wordbreak|unibreak[a-z]*|SheenBidi'
      printf '|SB[A-Za-z]+)\\.h[>"]'
      ;;
    # A public header of the toolkit includes standard names and its own
    # headers, and names nothing of the protocol or the display; the memory
    # and undo libraries' entry headers are the only other libraries' headers
    # it names.
    # A text's rope, which the display's scene rules own, is named by no public
    # header: AreaText holds it through a detail:: declaration.
    toolkit-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '|protocol::|solibre::display|scene::|TextRope'
      ;;
    # The toolkit's layers include a quoted name with a folder or one of our
    # angle names only as the layer's list allows.
    toolkit-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+("[^"]*/|<solibre/)'
      ;;
    # Nothing below the toolkit names it (toolkit-parts R68): an include of a
    # toolkit header by its public name or by a relative path into its folder.
    toolkit-below)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf '(solibre/toolkit/|org\\.solibre\\.toolkit/)'
      ;;
    # One owned descriptor below the toolkit (toolkit-parts R59): a class
    # that takes one of the descriptor owners' names. rule_allowed takes out
    # the two that may.
    unique-fd-copies)
      printf '(class|struct)[[:space:]]+(UniqueFd|OwnedFd|Descriptor|Fd)'
      printf '[[:space:]]*(final[[:space:]]*)?(:|\\{|$)'
      ;;
    # No app tracks the modifier keys (toolkit-parts R5): the keysym of the
    # left Super key, and the tracker class.
    app-modifiers) printf '0x[fF][fF][eE][bB]|ModifierKeys' ;;
    # One focus color (toolkit-showcase R45): no source line holds both a
    # name with "focus" in it and a color literal, so a ring's or a focused
    # border's color comes from the theme's `focus` token alone.
    focus-color)
      local literal='Colour[{]|0x[0-9a-fA-F]{6}|"#[0-9a-fA-F]{6}'
      printf '[Ff]ocus.*(%s)|(%s).*[Ff]ocus' "${literal}" "${literal}"
      ;;
    # One disabled color (toolkit-polish R11): no source line holds both a
    # name with "disabled" in it and a color literal, so a disabled text's
    # color comes from the theme's `ink-disabled` token alone.
    disabled-color)
      local literal='Colour[{]|[{][[:space:]]*0x[0-9a-fA-F]{2}[[:space:]]*,'
      literal+='|0x[0-9a-fA-F]{6}|"#[0-9a-fA-F]{6}'
      printf '[Dd]isabled.*(%s)|(%s).*[Dd]isabled' "${literal}" "${literal}"
      ;;
    # The worker holds no value of a slider and never learns what one is, so
    # its sources, the wire and the scene rules don't name it, in any case
    # (canvas-slider R1). rule_allowed takes out the role's name.
    worker-no-slider) printf '[Ss][Ll][Ii][Dd][Ee][Rr]' ;;
    # The fields a box's pointer message never carries; main reads that one
    # message apart from the other rules.
    box-pointer-no-seen) printf 'seen|value' ;;
    # One home each for the slider model, the worker's box press and the
    # toolkit's box presses: rule_allowed takes out their own files.
    slider-value-home)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?slider_model\\.h[>"]'
      ;;
    worker-box-press-home)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?box_press\\.h[>"]'
      ;;
    toolkit-box-presses-home)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?box_presses\\.h[>"]'
      ;;
    # One reader of a node's own enabled setting in the worker (ADR 0037):
    # the item part's `enabled`, after `.` or `->`; a menu record named
    # `item` is not one. rule_allowed takes out scene_tree.cc, which reads it
    # once for everyone else.
    own-enabled)
      printf '(\\.|->)item(\\.|->)enabled([^[:alnum:]_]|$)'
      ;;
    # One reader of a node's own enabled setting in the toolkit (ADR 0037):
    # the item part of its `Properties`, written `.item.enabled` or
    # `->item.enabled`. A menu record named `item` is not one. rule_allowed
    # takes out the files that may.
    toolkit-own-enabled)
      printf '(\\.|->)item\\.enabled([^[:alnum:]_]|$)'
      ;;
    # One frame predicate (toolkit-parts R10): a comparison of a window's
    # kind with the display core's `WindowKind::kNormal`, which the worker
    # protocol's own `worker::WindowKind` is not.
    window-kind-frame)
      printf '[=!]=[[:space:]]*WindowKind::kNormal'
      printf '|(^|[^:[:alnum:]_])WindowKind::kNormal[[:space:]]*[=!]='
      ;;
    # The Makefile's cross tests (toolkit-parts design, Boundary rules); the
    # rule reads logical lines, so main runs it apart from the others.
    cross-tests) printf 'CXX_(INCLUDES|ALSO)_' ;;
    # A config library open names its own bundle's app id (R50, ADR 0029): a
    # line that assigns an Options' app, or begins an Options.
    config-app-id) printf '\\.app[[:space:]]*=|Options' ;;
    # No bundle that draws for itself names a Wayland, X11 or xcb header.
    no-foreign-display)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf '([Ww]ayland|X11|xcb)'
      ;;
    # Only scripts/lib/remove-what-a-run-made.sh sets a trap (shared-store R4),
    # and scripts/lib/script-log.sh, whose trap prints a script's end line: a
    # command that starts a line or follows a list operator, a then or a do.
    cleanup-trap)
      printf '(^|[;&|({]|[[:space:]](then|do))[[:space:]]*'
      printf 'trap[[:space:]]'
      ;;
    # Only scripts/image-build/build-dev-image.sh builds an image with a tag
    # (shared-store R7), so every replaced image is removed.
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
    # No script spells a Subpath mount, as Instance gives the steps their vendor
    # folders (two-instances R11), and only scripts/lib/vendor-folder-names.sh
    # forms a folder's name (shared-store R10); no file spells the start of a
    # vendor volume's name, which no checkout keeps now.
    vendor-folder-name) printf 'volume-subpath=|myfoss-os-vendor-' ;;
    # tools/store/key.py is pure (shared-store R17): it imports only what
    # hashes and describes types, so a key can't depend on the machine.
    store-key-pure) printf '^[[:space:]]*(import|from)[[:space:]]' ;;
    # Only Instance's lifecycle file creates or starts a container or a
    # volume (two-instances R5).
    docker-create)
      printf '(^|[^[:alnum:]_./-])docker[[:space:]]+'
      printf '(run|create|start|volume[[:space:]]+create)([^[:alnum:]_-]|$)'
      ;;
    # Docker with any subcommand is Instance's or the image builder's.
    docker-call) printf '%s' "${DOCKER_CALL}" ;;
    # Docker exec and the Step sandbox's name are Instance's.
    docker-exec)
      printf '(^|[^[:alnum:]_./-])docker[[:space:]]+exec([^[:alnum:]_-]|$)'
      printf '|step-sandbox'
      ;;
    # A docker exec into the shared container runs the sandbox.
    shared-drop)
      printf '(^|[^[:alnum:]_./-])docker[[:space:]]+exec[^#]*'
      printf '[Ss][Hh][Aa][Rr][Ee][Dd]'
      ;;
    # Instance's folder is entered by its one file and its one script.
    instance-entry)
      printf 'instance/internal/|internal/[[:alnum:]_.-]+\\.bash'
      printf '|(^|[^[:alnum:]_])_instance::'
      ;;
    # A root filesystem is exported by the image builder alone.
    rootfs-export)
      printf '(^|[^[:alnum:]_./-])docker[[:space:]]+(buildx[[:space:]]+)?build'
      printf '[[:space:]].*--output|^[[:space:]]*--output([[:space:]=]|$)'
      ;;
    sandbox-privilege) sandbox_privilege_regex "${2:-}" ;;
    # One owner of the project's name, and none of the old name.
    docker-name) printf 'softwareforliberty-solibre-os' ;;
    old-names) printf 'myfoss-os' ;;
    # Only Instance's own seed and root file system calls let a command write
    # the store's seed trees and amd64 roots (two-instances R20), and only its
    # vendor fill and prune the vendor folders.
    store-writer) printf -- '--store-writer|--vendor-writer' ;;
    # The options that run, replay or merge a fuzz corpus (fuzz-memory R10,
    # R11, R16).
    fuzz-run) printf -- '-max_total_time|-runs=0|-merge=1' ;;
    # The runner's core and check import only what they may (fuzz-memory
    # design, boundary rules), and only the package is its entry point.
    fuzz-core-pure | fuzz-check-pure) printf '^[[:space:]]*(import|from)[[:space:]]' ;;
    fuzz-entry) printf 'tools[./]fuzzcheck[./][A-Za-z_]' ;;
    # Only the Step sandbox spells the step log's file or folder (step-log
    # R20).
    step-log-file) printf 'steps[.]log|/work/logs' ;;
    # Only the time line libraries and the Step sandbox spell a time line's
    # printf (step-log R12): a printf line holding a start line's or a failed
    # end line's text.
    time-line-format) printf 'printf.*(\] start: |failed \(%%)' ;;
    # Only scripts/by-hand/show-step-log.sh spells the summariser's awk program.
    step-log-entry) printf 'summary[.]awk' ;;
    # Only the Step sandbox writes a cgroup's CPU weight (gate-speed-3 R22),
    # only scripts/lib/passed-full-run-record.sh spells the pass's tag (R18),
    # only the audit and the recorder's own tests run the recorder (R27), and
    # the recorder's core imports only pure modules (R30).
    cpu-weight) printf 'cpu[.]weight' ;;
    pass-tag) printf 'full-run-pass([^.]|$)' ;;
    inputs-entry)
      printf 'tools[./]inputtrace[./]|-m[[:space:]]+tools[.]inputtrace|'
      printf '(from|import)[[:space:]]+tools[.]inputtrace([[:space:]]|$)'
      ;;
    inputs-core-pure | scope-core-pure)
      printf '^[[:space:]]*(import|from)[[:space:]]'
      ;;
    # Outside the scope tool, code names only its package (mutation-scope
    # design, boundary rules).
    scope-entry) printf 'tools[./]mutationscope[./][A-Za-z_]' ;;
    # Only the audit runs the description file, and the scope tool names its
    # path (mutation-scope-narrow R4).
    mutation-describe-entry) printf 'describe-test-programs[.]mk' ;;
    # Only the three kind map readers open the map, and outside each reader's
    # file only its entry points are named (source-layout design, boundary
    # rules).
    kind-map-reader) printf 'kind-map[.]txt' ;;
    kind-map-entry) entry_regex 'kind_map::' folder entries ;;
    make-reader-entry)
      printf '(^|[[:space:];&|(])(source|[.])[[:space:]]+[^#]*make-reader'
      printf '[.]bash|'
      entry_regex 'make_reader::' load value edition rules links
      ;;
    # The Makefile spells no bundle's folder: a path word that begins with
    # src/, at the line's start or after a space, =, :, (, , or -I, but a
    # vendor path's inner src/, which follows a slash (R8).
    bundle-folder) printf '(^|[[:space:]=:(,]|-I)src/' ;;
    # A glob that puts a wildcard folder directly under a folder reference
    # leaves out tests with src_wildcard, which the reference then follows (R10).
    bundle-glob)
      printf '(^|[[:space:]])[$][(][A-Z_]*_SRC_DIR[)]/[*]/'
      ;;
    # GNU make's filter and filter-out honor one % in a pattern word, the
    # first, so a word with two never matches what it reads as matching: a
    # word with a second % after its first, in any word of the pattern list.
    make-filter-pattern)
      printf '[$][(]filter(-out)?[[:space:]]+([^,%%[:space:]]*%%?[^,%%[:space:]]*'
      printf '[[:space:]]+)*[^,%%[:space:]]*%%[^,%%[:space:]]*%%'
      ;;
    # The recorder never names the store (mutation-build-reuse design).
    inputs-leaf) printf 'tools[./]store' ;;
    # Only scripts/on-audit/mutation/steps-and-settings.sh assigns the check's
    # settings and step scripts, and only scripts/on-audit/audit.bash sources it
    # (mutation-scope R4, R23).
    mutation-steps-home)
      printf '^[[:space:]]*(readonly[[:space:]]+)?(MUTATION_MIN|MULL_TIMEOUT_MS|'
      printf 'MULL_CC|MULL_CXX|EQUIVALENT_MUTANTS|MULL_KEY|MULL_PROGRAM|'
      printf 'PLAN_BUILDS|MULL_SCORE|PRINT_PROGRAMS)='
      ;;
    mutation-steps-entry)
      printf '(^|[;&|({[:space:]])(source|[.])[[:space:]]+[^#]*steps-and-settings[.]sh'
      ;;
    # Only scripts/on-commit/gate.bash and scripts/on-audit/audit.bash source passed-full-run-record.sh
    # (gate-speed-3 R18).
    pass-library-entry)
      printf '(^|[;&|({[:space:]])(source|[.])[[:space:]]+[^#]*passed-full-run-record[.]sh'
      ;;
    # Every native prefix the Makefile sets names a folder inside the
    # checkout, so a library a test program loads counts in its key
    # (gate-speed-3 R30).
    native-prefix-in-checkout)
      printf '_NATIVE_PREFIX[[:space:]]*:?='
      ;;
    # Only scripts/on-audit/boot-smoke/compare-screendumps.sh runs a compare
    # step, and names its private functions and globals (smoke-speed design,
    # boundary rules).
    compare-step) printf 'instance::step[[:space:]]+compare([^[:alnum:]_-]|$)' ;;
    comparer-entry) printf '_smoke_comparer::|_SMOKE_COMPARER_' ;;
    # Only scripts/on-audit/boot-smoke/scan-kernel-log.sh reads the kernel log
    # in a guest line; a line that only names the path is no read (smoke-speed
    # design).
    kmsg-scan)
      printf '<[[:space:]]*/virtual/devices/kmsg'
      printf '|cat[[:space:]][^|;#]*/virtual/devices/kmsg'
      ;;
    # The pinned-places bundle's pure layers include a standard name or a
    # header of their own folders (pinned-folders design, Boundary rules): any
    # include, less what rule_allowed lets through.
    pinned-places-core-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # No file outside the bundle names it by its folder (R42).
    pinned-places-reach)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf 'org\\.solibre\\.pinned-places/'
      ;;
    # No app file names the client library's header: the adapter in
    # file_chooser/ is the apps' door (R42, file-libraries R11).
    pinned-places-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?pinned_places\\.h[>"]'
      ;;
    # The public header names only standard headers and the vocabulary (R42):
    # any include, less what rule_allowed lets through.
    pinned-places-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # The client library, the probe's edge and the service name the folders of
    # their own side only (R42): a quoted include with a folder, less what
    # rule_allowed lets through. The probe's files name any quoted include.
    pinned-places-client-escape | pinned-places-service-escape)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"[^"]*/'
      ;;
    pinned-places-probe-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+"'
      ;;
    # The file-chooser adapter names standard headers, its own folder's, the
    # front door, the vocabulary and the library's port (file-libraries R11):
    # any include, less what rule_allowed lets through.
    pinned-places-chooser-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # The file-operations library names no toolkit or app framework header
    # (file-libraries R2, R23, file-tracking R1): an include of one, by its
    # public name or by a path into its folder.
    file-operations-no-toolkit)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf '(solibre/toolkit/|org\\.solibre\\.toolkit/'
      printf '|solibre/app-framework/|org\\.solibre\\.app-framework/)'
      ;;
    # The file-chooser library names no config or pinned-places header
    # (R4, R23): config.h, config_watch.h, pinned_places.h, or a path into
    # either bundle.
    file-chooser-no-services)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '([^>"]*/)?(config|config_watch|pinned_places)\\.h[>"]'
      printf '|^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"][^>"]*'
      printf 'org\\.solibre\\.(config|pinned-places)/'
      ;;
    # The libraries' layers include only what their layer allows (design,
    # Boundary rules): any include, less what rule_allowed lets through.
    library-core-include | file-chooser-views-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      ;;
    # An entry-point header includes what its layer allows, and none says
    # IWYU pragma: export (R19).
    library-public-include)
      printf '^[[:space:]]*#[[:space:]]*include[[:space:]]+[<"]'
      printf '|IWYU[[:space:]]+pragma:[[:space:]]*export'
      ;;
    # The words the service naming check refuses, in any case and inside a
    # word. A path or line has `jobserver` and `NBD_SERVER` taken out first
    # (source-layout R24).
    service-path | service-line) printf 'server|daemon' ;;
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
    # The core's stored variant and its test name config.h alone: the
    # library's internal header is refused everywhere (config R6, R17).
    display-config-include)
      case "$2" in
        */display-core/sys/stored_variant.cc | \
          */display-core/sys/test_stored_variant.cc)
          printf 'include[[:space:]]+[<"]([^>"]*/)?config\\.h[>"]'
          ;;
        *) ;;
      esac
      ;;
    # config.h in the windows config's edge alone; sys/internal.h in none.
    files-config-include)
      case "$2" in
        */sys/windows_config.cc)
          printf 'include[[:space:]]+[<"]([^>"]*/)?config\\.h[>"]'
          ;;
        # The loop watch helper's header: the two apps' run files and main.cc,
        # and the tests of the run files and of the helper.
        */org.solibre.files/run_files.* | */org.solibre.files/main.cc | \
          */org.solibre.text-editor/run_text_editor.* | \
          */org.solibre.text-editor/main.cc | \
          */org.solibre.spreadsheet/run_spreadsheet.* | \
          */org.solibre.spreadsheet/main.cc | \
          */org.solibre.demo/run_demo.* | */org.solibre.demo/main.cc | \
          */tests/*/test_run_files.cc | */tests/*/test_run_text_editor.cc | \
          */tests/*/test_run_spreadsheet.cc | */tests/*/test_demo_window.cc | \
          */tests/*/test_config_watch.cc)
          printf 'include[[:space:]]+[<"]([^>"]*/)?config_watch\\.h[>"]'
          ;;
        *) ;;
      esac
      ;;
    # <kdl.h> in the record edge and its test.
    files-kdl-include)
      case "$2" in
        */sys/trash_records.cc | */tests/*/test_trash_records.cc)
          printf 'include[[:space:]]+[<"]([^>"]*/)?kdl\\.h[>"]'
          ;;
        *) ;;
      esac
      ;;
    # A bare standard name, a quoted name with no folder, the bundle's core/
    # (the probe's core only its vocabulary header), the folder's own, and the
    # generated header of the protocol in wire.* alone.
    pinned-places-core-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"[^"/]*"'
      case "$2" in
        */service/core/*) printf '|"(core|service/core)/[^"/]*"' ;;
        */probe/core/*) printf '|"core/pin_types\\.h"|"probe/core/[^"/]*"' ;;
        */core/wire.*) printf '|"core/[^"/]*"|"protocol/pins\\.h"' ;;
        *) printf '|"core/[^"/]*"' ;;
      esac
      printf ')'
      ;;
    # The front door and the vocabulary header, the library's port, the
    # bundle's own file_chooser/ and a standard name.
    pinned-places-chooser-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"[^"/]*"|"core/pin_types\\.h"'
      printf '|"file_chooser/[^"/]*"|<solibre/file-chooser/pins_port\\.h>)'
      ;;
    # The vocabulary header, and a standard name.
    pinned-places-public-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"core/pin_types\\.h")'
      ;;
    # The library's own core/ and sys/, and the service kit.
    pinned-places-client-escape)
      printf 'include[[:space:]]+"(core|sys|kit)/[^"/]*"'
      ;;
    # The front door, the vocabulary header and the probe's own layers.
    pinned-places-probe-include)
      printf 'include[[:space:]]+("pinned_places\\.h"|"core/pin_types\\.h"'
      printf '|"probe/(core|sys)/[^"/]*")'
      ;;
    # The service's own layers, the shared core and the service kit.
    pinned-places-service-escape)
      printf 'include[[:space:]]+"(core|service/(core|sys|config)|kit)/[^"/]*"'
      ;;
    # The libraries' pure cores: a bare standard name, a quoted name with no
    # folder, their own core/, the pure entry points of file-operations
    # (never system.h, which rule_denied takes out) and, in the file-chooser,
    # its own core entry points.
    library-core-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"[^"/]*"|"core/[^"/]*"'
      case "$2" in
        # The undo library's core names the memory library's entry header and
        # its own error type alone (app-framework R3, R21).
        */org.solibre.undo/*)
          printf '|<solibre/memory/memory\\.h>|<solibre/undo/error\\.h>'
          ;;
        # The app framework's core names its own entry headers, the toolkit's
        # error type, the memory library's header and, in text_bytes.cc, the
        # display's text validator (app-framework R8, R21).
        */org.solibre.app-framework/*)
          printf '|<solibre/app-framework/[a-z_]+\\.h>'
          printf '|<solibre/toolkit/error\\.h>|<solibre/memory/memory\\.h>'
          case "$2" in
            */core/text_bytes.cc) printf '|"scene/text_check\\.h"' ;;
            # The recent file's parser is the one core file that reads KDL
            # (file-tracking R26).
            */core/recent_file.cc) printf '|<kdl\\.h>' ;;
            *) ;;
          esac
          ;;
        *) printf '|<solibre/file-operations/[a-z_]+\\.h>' ;;
      esac
      case "$2" in
        */org.solibre.file-chooser/*)
          printf '|<solibre/file-chooser/%s\\.h>' "${CHOOSER_CORE_HEADERS}"
          # The one toolkit header its keys name (adoption R4).
          printf '|<solibre/toolkit/modifiers\\.h>'
          ;;
        *) ;;
      esac
      printf ')'
      ;;
    # The chooser's views: standard names, their own folders, the toolkit's
    # public headers and both libraries' entry points but system.h.
    file-chooser-views-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"[^"/]*"|"(core|views)/[^"/]*"'
      printf '|<solibre/toolkit/[^>]*>'
      printf '|<solibre/(file-operations|file-chooser)/[a-z_]+\\.h>)'
      ;;
    library-public-include) library_public_allowed "$2" ;;
    # The one script that sources the Makefile reader.
    make-reader-entry)
      case "$2" in
        scripts/on-commit/1-rules/lib/check-bundles.sh | */scripts/on-commit/1-rules/lib/check-bundles.sh)
          printf '^[^:]*:[0-9]+:[[:space:]]*source[[:space:]]'
          ;;
        *) ;;
      esac
      ;;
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
      printf '|"scene/(menus|item_list|kept_messages)\\.h")'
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
          */org.solibre.files/sys/* | */org.solibre.file-operations/sys/* | \
          */org.solibre.app-framework/sys/*)
          printf 'include[[:space:]]+<'
          ;;
        # The public owned descriptor closes with unistd.h, as its kit twin.
        */org.solibre.toolkit/include/solibre/toolkit/owned_fd.h)
          printf 'include[[:space:]]+<(solibre/|unistd\\.h>)'
          ;;
        *) printf 'include[[:space:]]+<solibre/' ;;
      esac
      ;;
    # Standard names, the app interface, and, in text_check.cc alone, the
    # compiler's own intrinsic headers for the text validator's vector paths.
    # The layout the app and the worker share (file-tracking R44) also names
    # the drawing's glyph and geometry types, and, in theme_fonts alone, its
    # theme.
    scene-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"protocol/app\\.h"'
      printf '|"drawing/(glyphs|geometry)\\.h"'
      case "$2" in
        */scene/theme_fonts.*) printf '|"drawing/theme\\.h"' ;;
        *) ;;
      esac
      case "$2" in
        */scene/text_check.cc) printf '|<(arm_neon|tmmintrin|cpuid)\\.h>' ;;
        *) ;;
      esac
      printf ')'
      ;;
    toolkit-public-include)
      printf '^[^:]*:[0-9]+:[[:space:]]*#[[:space:]]*include[[:space:]]+'
      case "$2" in
        # The owned descriptor names standard and system headers alone (R59),
        # so any code may take it.
        */include/solibre/toolkit/owned_fd.h)
          printf '(<[a-z0-9_]+>|<(sys|linux)/[^>]*>|<[a-z0-9_]+\\.h>)'
          ;;
        # The memory library's entry header is the one other library's the
        # toolkit's headers name (app-framework R3, R31).
        *)
          printf '(<[a-z0-9_]+>|<solibre/toolkit/[^>]*>'
          printf '|<solibre/memory/memory\\.h>'
          printf '|<solibre/undo/(undo_stack|error)\\.h>)'
          ;;
      esac
      ;;
    toolkit-escape) toolkit_allowed "$2" ;;
    app-include) app_allowed "$2" ;;
    # The two files that own a descriptor; no copy is left to list.
    unique-fd-copies)
      case "$2" in
        */org.solibre.service-kit/kit/unique_fd.h | \
          */org.solibre.toolkit/include/solibre/toolkit/owned_fd.h)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # scene_tree.cc owns the reader of a node's own setting (ADR 0037).
    own-enabled)
      case "$2" in
        */display-worker/core/scene_tree.cc)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # node_state owns the toolkit's reader of the own setting, and the two
    # files that write it or send it (ADR 0037).
    toolkit-own-enabled)
      case "$2" in
        */core/node_state.h | */core/node_state.cc | */core/edits.cc | \
          */core/window_model.cc)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # The role list of scene/rules.cc alone names the slider: a line of
    # nothing but role names (canvas-slider R1).
    worker-no-slider)
      case "$2" in
        */scene/rules.cc)
          local name='"[a-z-]+"'
          printf '^[^:]*:[0-9]+:[[:space:]]*(%s,[[:space:]]*)*' "${name}"
          printf '"slider"(,[[:space:]]*%s)*(\\};|,)?$' "${name}"
          ;;
        *) ;;
      esac
      ;;
    # The slider's widget and its model alone include the model.
    slider-value-home)
      case "$2" in
        */api/slider.cc | */core/slider_model.cc | */core/slider_model.h)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # The worker's input, which drives the box press, alone includes it.
    worker-box-press-home)
      case "$2" in
        */display-worker/core/box_press.cc | \
          */display-worker/core/box_press.h | \
          */display-worker/core/interaction.cc | \
          */display-worker/core/interaction.h)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # The toolkit's event path alone includes the box presses.
    toolkit-box-presses-home)
      case "$2" in
        */core/box_presses.cc | */core/box_presses.h | */core/dispatch.cc | \
          */core/dispatch.h | */core/toolkit_core.cc | */core/toolkit_core.h)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # windows.cc owns the frame predicate (R10).
    window-kind-frame)
      case "$2" in
        */display-core/core/windows.cc)
          printf '.'
          ;;
        *) ;;
      esac
      ;;
    # A bare standard name, <kdl.h>, or a quoted name with no folder or the
    # folder core/ (and, for the service's core, file/).
    config-file-include)
      printf 'include[[:space:]]+(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"|"core/[^"/]*")'
      ;;
    config-service-core-include)
      printf 'include[[:space:]]+'
      printf '(<([a-z0-9_]+|kdl\\.h)>|"[^"/]*"|"(core|file)/[^"/]*")'
      ;;
    config-public-include)
      printf 'include[[:space:]]+(<[a-z0-9_]+>|"core/types\\.h")'
      ;;
    config-client-escape) config_client_allowed "$2" ;;
    config-service-escape)
      printf 'include[[:space:]]+"(core|file|service/core|service/sys|kit)/[^"/]*"'
      ;;
    # The kit's files name the kit; the app framework's edge names the
    # edition reader alone (file-tracking R27).
    kit-escape)
      case "$2" in
        */org.solibre.app-framework/sys/*)
          printf 'include[[:space:]]+("kit/edition\\.h"|"core/[^"/]*")'
          ;;
        *) printf 'include[[:space:]]+"kit/[^"/]*"' ;;
      esac
      ;;
    # Every line of the cleanup library and of the script log's library.
    cleanup-trap)
      case "$2" in
        */remove-what-a-run-made.sh | */script-log.sh) printf '.' ;;
        *) ;;
      esac
      ;;
    # Every line of the image builder, and a comment anywhere else.
    image-build-tag)
      case "$2" in
        */build-dev-image.sh) printf '.' ;;
        *) printf '^[^:]*:[0-9]+:[[:space:]]*#' ;;
      esac
      ;;
    # Every line of the store's own folder and of the Step sandbox, which
    # spells /store in its binds; elsewhere the definitions of the STORE
    # variables, the store's mount and comments.
    store-writes)
      case "$2" in
        tools/store/* | */tools/store/* | docker/step-sandbox/* | \
          */docker/step-sandbox/*) printf '.' ;;
        *)
          printf '^[^:]*:[0-9]+:[[:space:]]*#'
          printf '|^[^:]*:[0-9]+:[[:space:]]*(readonly[[:space:]]+|export[[:space:]]+)*'
          printf 'STORE[[:space:]]*(:=|\\?=|=)'
          # Instance's mount of the store volume, which writes nothing.
          printf '|-v "[$][{]STORE_VOLUME[}]:/store"'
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
    # A comment anywhere: no file spells a Subpath mount.
    vendor-folder-name) printf '%s' "${COMMENT_LINE}" ;;
    # Instance's lifecycle file, and a comment anywhere else.
    docker-create)
      case "$2" in
        scripts/lib/instance/internal/lifecycle.bash | \
          */scripts/lib/instance/internal/lifecycle.bash) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # Instance's private files and the image builder, and a comment elsewhere.
    docker-call)
      case "$2" in
        scripts/lib/instance/internal/* | */scripts/lib/instance/internal/* | \
          scripts/image-build/build-dev-image.sh | */scripts/image-build/build-dev-image.sh) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # Instance's private files, and a comment elsewhere.
    docker-exec)
      case "$2" in
        scripts/lib/instance/internal/* | */scripts/lib/instance/internal/*)
          printf '.'
          ;;
        # A list of files that leaves the sandbox's own folder out names it
        # without running it; the tail may not hold a word starting "do".
        *)
          printf '%s|' "${COMMENT_LINE}"
          printf "^[^:]*:[0-9]+:[[:space:]]*('[^']*'[[:space:]]+)*"
          printf "':!docker/step-sandbox/[^']*'([^d]|d[^o])*\$"
          ;;
      esac
      ;;
    # A line that runs the sandbox as its command, and a comment.
    shared-drop)
      printf '_INSTANCE_SANDBOX|step-sandbox|%s' "${COMMENT_LINE}"
      ;;
    # A comment anywhere, and every line of Instance's own folder.
    store-writer)
      case "$2" in
        scripts/lib/instance/* | */scripts/lib/instance/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # A comment anywhere, every line of the fuzz runner and its tests, and the
    # store's corpora module and its test for -merge=1.
    fuzz-run)
      case "$2" in
        tools/fuzzcheck/* | */tools/fuzzcheck/*) printf '.' ;;
        tools/store/corpora.py | */tools/store/corpora.py | \
          tools/store/tests/test_corpora.py | */tools/store/tests/test_corpora.py)
          printf '%s|-merge=1' "${COMMENT_LINE}"
          ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # A comment.
    instance-entry) printf '%s' "${COMMENT_LINE}" ;;
    # The image builder's lines, and a comment elsewhere.
    rootfs-export)
      case "$2" in
        scripts/image-build/build-dev-image.sh | */scripts/image-build/build-dev-image.sh) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The capabilities file, the sandbox and its tests, and a comment
    # elsewhere.
    sandbox-privilege)
      case "$2" in
        docker/instance/capabilities | */docker/instance/capabilities | \
          docker/instance/seccomp.json | */docker/instance/seccomp.json)
          printf '.'
          ;;
        *) is_sandbox_file "$2" || printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The name's owner, and the Dockerfile's title label.
    docker-name)
      case "$2" in
        scripts/lib/docker-names.sh | */scripts/lib/docker-names.sh) printf '.' ;;
        Dockerfile | */Dockerfile)
          printf '^[^:]*:[0-9]+:[[:space:]]*(LABEL[[:space:]]+)?'
          printf 'org\\.opencontainers\\.image\\.title='
          ;;
        *) ;;
      esac
      ;;
    # The standard modules a key may use, and the future statement.
    store-key-pure)
      printf '^[^:]*:[0-9]+:[[:space:]]*(import[[:space:]]+(hashlib|dataclasses|typing)'
      printf '[[:space:]]*$|from[[:space:]]+(__future__|hashlib|collections\\.abc|dataclasses|typing)'
      printf '[[:space:]]+import[[:space:]])'
      ;;
    # The standard modules that only describe types and values.
    fuzz-core-pure)
      printf '^[^:]*:[0-9]+:[[:space:]]*(import[[:space:]]+(dataclasses|datetime|enum|typing)'
      printf '[[:space:]]*$|from[[:space:]]+(__future__|collections\\.abc|dataclasses|datetime|enum|typing)'
      printf '[[:space:]]+import[[:space:]])'
      ;;
    # Those, pathlib for the Path type, and the core.
    fuzz-check-pure)
      printf '^[^:]*:[0-9]+:[[:space:]]*(import[[:space:]]+(dataclasses|datetime|enum|pathlib|typing)'
      printf '[[:space:]]*$|from[[:space:]]+(__future__|collections\\.abc|dataclasses|datetime|enum|pathlib|typing'
      printf '|tools\\.fuzzcheck\\.core)[[:space:]]+import[[:space:]])'
      ;;
    # Every line of the runner and its tests, and a comment elsewhere.
    fuzz-entry)
      case "$2" in
        tools/fuzzcheck/* | */tools/fuzzcheck/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The Step sandbox's own files and every comment.
    step-log-file)
      case "$2" in
        docker/step-sandbox/* | */docker/step-sandbox/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The time line libraries and the Step sandbox, and every comment.
    # Out of step-log's scope, so disabled for boot-smoke-test-qemu.sh alone.
    # Fix: boot-smoke-test-qemu.sh prints its boot lines through
    # step-timing-and-reports.sh.
    time-line-format)
      case "$2" in
        scripts/lib/step-timing-and-reports.sh | */scripts/lib/step-timing-and-reports.sh | \
          scripts/lib/time-lines-for-sh.sh | */scripts/lib/time-lines-for-sh.sh | \
          scripts/on-audit/boot-smoke-test-qemu.sh | */scripts/on-audit/boot-smoke-test-qemu.sh | \
          docker/step-sandbox/* | */docker/step-sandbox/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # A comment: the files the gate scans leave out the owners.
    cpu-weight | pass-tag | inputs-leaf | mutation-steps-home | \
      pass-library-entry)
      printf '%s' "${COMMENT_LINE}"
      ;;
    # The comparer's own file, and every comment.
    compare-step | comparer-entry)
      case "$2" in
        scripts/on-audit/boot-smoke/compare-screendumps.sh | */scripts/on-audit/boot-smoke/compare-screendumps.sh) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The scan builders' file, and every comment.
    kmsg-scan)
      case "$2" in
        scripts/on-audit/boot-smoke/scan-kernel-log.sh | */scripts/on-audit/boot-smoke/scan-kernel-log.sh) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # A comment, and a prefix that starts inside the checkout.
    native-prefix-in-checkout)
      printf '%s' "${COMMENT_LINE}"
      printf '|_NATIVE_PREFIX[[:space:]]*:?=[[:space:]]*[$][$]?[(]CURDIR[)]/'
      ;;
    # Every line of the scope tool and its tests, and a comment elsewhere.
    scope-entry)
      case "$2" in
        tools/mutationscope/* | */tools/mutationscope/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The audit's own file, the scope tool and its tests, and every comment.
    mutation-describe-entry)
      case "$2" in
        scripts/on-audit/audit.bash | */scripts/on-audit/audit.bash | tools/mutationscope/* | \
          */tools/mutationscope/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # The Makefile's one line that names the map's file, and every comment of
    # the files this rule reads.
    kind-map-reader)
      case "$2" in
        Makefile | */Makefile)
          printf '^[^:]*:[0-9]+:[[:space:]]*KIND_MAP_FILE[[:space:]]*:='
          printf '[[:space:]]*config/kind-map[.]txt[[:space:]]*$'
          ;;
        *) ;;
      esac
      ;;
    # The definition of src_dir, and every comment.
    bundle-folder)
      printf '%s' "${COMMENT_LINE}"
      printf '|^[^:]*:[0-9]+:[[:space:]]*src_dir[[:space:]]*=[[:space:]]*src/'
      ;;
    # Every comment.
    bundle-glob | make-filter-pattern) printf '%s' "${COMMENT_LINE}" ;;
    # The audit's own file, and every comment.
    mutation-steps-entry)
      case "$2" in
        scripts/on-audit/audit.bash | */scripts/on-audit/audit.bash) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    # A comment, and in the store's unit records, the one line that imports
    # the recorder's library.
    inputs-entry)
      printf '%s' "${COMMENT_LINE}"
      case "$2" in
        tools/store/unit_records.py | */tools/store/unit_records.py)
          printf '|^[^:]*:[0-9]+:from tools[.]inputtrace import library[[:space:]]*$'
          ;;
        *) ;;
      esac
      ;;
    # The standard modules that only describe types and values.
    inputs-core-pure | scope-core-pure)
      printf '^[^:]*:[0-9]+:[[:space:]]*(import[[:space:]]+(dataclasses|enum|typing)'
      printf '[[:space:]]*$|from[[:space:]]+(__future__|collections\\.abc|dataclasses|enum|typing)'
      printf '[[:space:]]+import[[:space:]])'
      ;;
    # The summariser's own command and folder, and every comment.
    step-log-entry)
      case "$2" in
        scripts/by-hand/show-step-log.sh | */scripts/by-hand/show-step-log.sh | scripts/lib/step-log/* | \
          */scripts/lib/step-log/*) printf '.' ;;
        *) printf '%s' "${COMMENT_LINE}" ;;
      esac
      ;;
    *) ;;
  esac
}

# Prints the regex of the includes a file of the toolkit may make, by its
# layer: core/ names the scene rules, the app interface and the two plain
# public headers, api/ names core/ and the public headers, and sys/ adds to
# core's list core/, three shared headers, the kit's descriptor owner (which
# the shared transport's own types are made of) and the paths header. A file
# in no layer may make none.
toolkit_allowed() {
  local core='"scene/[^"/]*"|"protocol/app\.h"'
  core+='|<solibre/toolkit/(error|modifiers|stock_icon|types)\.h>'
  core+='|<solibre/memory/memory\.h>'
  # The text layout the shared layout files are made of (file-tracking R44).
  core+='|"drawing/(glyphs|geometry|theme)\.h"|"kit/unique_fd\.h"'
  # The Typing steps stand in the undo library's stack (app-framework R5).
  core+='|<solibre/undo/(undo_stack|stand_ins|error)\.h>'
  case "$1" in
    # The sidebar's cores are pure (toolkit-showcase design, Boundary rules):
    # standard headers and core/ alone, not the scene and protocol headers
    # the rest of core/ may name.
    */core/sidebar_rows* | */core/sidebar_modes*)
      printf 'include[[:space:]]+("core/[^"/]*")'
      ;;
    */core/*) printf 'include[[:space:]]+(%s)' "${core}" ;;
    */api/*)
      printf 'include[[:space:]]+("core/[^"/]*"|<solibre/toolkit/[^>/]*>'
      printf '|<solibre/memory/memory\\.h>'
      printf '|<solibre/undo/(undo_stack|stand_ins|error)\\.h>)'
      ;;
    */sys/*)
      printf 'include[[:space:]]+(%s|"core/[^"/]*"' "${core}"
      printf '|"shared/(transport|sealed|runtime_layout)\.h"'
      printf '|"kit/unique_fd\.h"|<solibre/paths\.h>'
      # FreeType and the Unicode libraries stay in the edge, behind the text
      # layer's headers (file-tracking R44).
      printf '|"text/(fonts|unicode|descriptor_fonts)\.h"|"drawing/theme\.h"'
      printf ')'
      ;;
    *) ;;
  esac
}

# Prints the regex of the includes a file of an app (the demo, the desktop,
# Files, Text Editor or Spreadsheet) may make, by where it is. A test names
# anything its bundle may, and app_denied takes out main.cc. A source file in
# core/ names standard headers; one in sys/ also system headers,
# <solibre/paths.h> and core/ (Files' own core also the file-operations and
# file-chooser libraries' pure entry headers, its sys/ the same); main.cc the
# public API, core/, sys/, the libraries' entry headers and the pin store's; any
# other the public API, core/ and the libraries' pure entry headers
# (file-libraries design, Boundary rules): only main.cc names system.h. A
# quoted name with no folder is the bundle's own. System Settings has no core/
# or sys/ (system-settings R16): its files name standard headers, their own
# files and the public API, and its tests name anything but core/, sys/ and
# main.cc, app_denied taking those out. Spreadsheet has its own list
# (spreadsheet_allowed).
app_allowed() {
  local std='<[a-z0-9_]+>' own='"[^"/]*"' toolkit='<solibre/toolkit/[^>]*>'
  local fo='<solibre/file-operations/[^>]*>' fc='<solibre/file-chooser/[^>]*>'
  local pins_store='"file_chooser/pinned_places_store\.h"'
  local fo_pure='<solibre/file-operations/(entry_names|entry_texts|failure|'
  fo_pure+='operations|path_text|places|ports|trash)\.h>'
  local fc_pure="<solibre/file-chooser/${CHOOSER_CORE_HEADERS}\\.h>"
  local memory='<solibre/memory/memory\.h>'
  # The undo library's entry headers: any app may keep steps on a stack
  # (app-framework R21), but a core/ names none.
  local undo='<solibre/undo/(undo_stack|error)\.h>'
  # The app framework's entry headers: the document layer and the Save and
  # Open windows of an app that edits documents (app-framework R16).
  local app_framework='<solibre/app-framework/[a-z_]+\.h>'
  # The desktop's core and edge read the edition id through the service kit's
  # one reader (file-tracking R27).
  local edition=''
  case "$1" in
    */org.solibre.desktop/core/* | */org.solibre.desktop/sys/*)
      edition='|"kit/edition\.h"'
      ;;
    *) ;;
  esac
  case "$1" in
    */org.solibre.system-settings/*)
      case "$1" in
        */tests/* | tests/*) printf 'include[[:space:]]+(<|")' ;;
        *)
          printf 'include[[:space:]]+(%s|%s|%s)' "${std}" "${own}" "${toolkit}"
          ;;
      esac
      ;;
    */org.solibre.spreadsheet/*) spreadsheet_allowed "$1" ;;
    */tests/* | tests/*) printf 'include[[:space:]]+(<|")' ;;
    */org.solibre.files/core/*)
      printf 'include[[:space:]]+(%s|%s|%s|%s' "${std}" "${own}" \
        "${fo_pure}" "${fc_pure}"
      # The one toolkit header its keys name (adoption R4).
      printf '|<solibre/toolkit/modifiers\\.h>)'
      ;;
    */core/*) printf 'include[[:space:]]+(%s|%s%s)' "${std}" "${own}" "${edition}" ;;
    */org.solibre.files/sys/*)
      # The toolkit's owned descriptor is the one toolkit header the edge may
      # name (toolkit-parts R59).
      printf 'include[[:space:]]+(%s|%s|<solibre/paths\\.h>|"core/[^"/]*"' \
        "${std}" "${own}"
      printf '|<solibre/toolkit/owned_fd\\.h>'
      printf '|%s|%s|<(sys|linux)/[^>]*>|<[a-z0-9_]+\\.h>' "${fo_pure}" \
        "${fc_pure}"
      printf ')'
      ;;
    */sys/*)
      printf 'include[[:space:]]+(%s|%s|<solibre/paths\\.h>|"core/[^"/]*"' \
        "${std}" "${own}"
      printf '|<(sys|linux)/[^>]*>|<[a-z0-9_]+\\.h>%s)' "${edition}"
      ;;
    */org.solibre.text-editor/main.cc)
      # The app framework's entry headers, the memory and undo libraries', and
      # the pin store's two doors: no file library's but the pin port
      # (app-framework R16).
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s|%s|%s|%s)' \
        "${std}" "${own}" "${toolkit}" "${app_framework}" "${memory}" \
        "${undo}" "${pins_store}" '<solibre/file-chooser/pins_port\.h>'
      ;;
    */main.cc)
      printf 'include[[:space:]]+(%s|%s|%s|"(core|sys)/[^"/]*"|%s|%s|%s|%s|%s)' \
        "${std}" "${own}" "${toolkit}" "${pins_store}" "${fo}" "${fc}" \
        "${memory}" "${undo}"
      ;;
    */org.solibre.demo/*)
      # The demo's other files name the toolkit's public headers and core/;
      # its window and pages also pages/; its run alone the two libraries'
      # entry headers it opens a chooser and a file operation with
      # (toolkit-showcase design, Boundary rules).
      printf 'include[[:space:]]+(%s|%s|%s|"core/[^"/]*"|%s' "${std}" \
        "${own}" "${toolkit}" "${undo}"
      case "$1" in
        */demo_window.* | */pages/*)
          # The File chooser section answers the library's own types
          # (app-framework R17, R30).
          printf '|"pages/[^"/]*"|<solibre/file-chooser/chooser\\.h>'
          ;;
        */run_demo.*)
          printf '|"pages/chooser_maker\\.h"'
          printf '|<solibre/file-chooser/(chooser|folder_chooser)\\.h>'
          printf '|<solibre/file-chooser/pins_port\\.h>'
          printf '|<solibre/file-operations/ports\\.h>'
          ;;
        *) ;;
      esac
      printf ')'
      ;;
    */org.solibre.text-editor/*)
      # The app framework's, the memory and the undo libraries' entry headers,
      # and no header of the two file libraries (app-framework R16, R21): the
      # run's Save and Open windows are the app framework's.
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s|%s|"core/[^"/]*")' \
        "${std}" "${own}" "${toolkit}" "${app_framework}" "${memory}" \
        "${undo}"
      ;;
    *)
      printf 'include[[:space:]]+(%s|%s|%s|"core/[^"/]*"|%s|%s|%s|%s)' \
        "${std}" "${own}" "${toolkit}" "${fo_pure}" "${fc}" "${memory}" \
        "${undo}"
      ;;
  esac
}

# Prints the regex of the includes of a file of Spreadsheet (design, Boundary
# rules): its core names standard headers and its own; its views and main.cc
# also the toolkit's public headers, the app framework's and core/; only
# main.cc also the pin port; its tests also the shared test helpers. Its
# sources have no sys/. Only tests/grid-loop/ also names the scene's
# grid_keys.h and grid_geometry.h.
spreadsheet_allowed() {
  local std='<[a-z0-9_]+>' own='"[^"/]*"'
  local memory='<solibre/memory/memory\.h>'
  # The library headers every file but the core names: the toolkit's, the
  # memory library's and the undo library's entry headers, and the app
  # framework's (app-framework R16, R21, R31), and none of the two file
  # libraries' outside its tests.
  local library_headers="<solibre/toolkit/[^>]*>|${memory}"
  library_headers+='|<solibre/undo/(undo_stack|error)\.h>'
  library_headers+='|<solibre/app-framework/[a-z_]+\.h>'
  local core='"core/[^"/]*"'
  # The project's test harness, as every bundle's tests include it.
  local harness='"(\.\./)+tests/support/(check\.h|cxx/(expect|failing_memory)\.h)"'
  # The file-chooser library's fakes and rig, and the app framework's fake
  # files, which the run's test shares.
  harness+='|"(\.\./)+libraries/org\.solibre\.file-chooser/tests/support/(fakes|chooser_rig)\.h"'
  harness+='|"(\.\./)+libraries/org\.solibre\.app-framework/tests/support/fake_document_files\.h"'
  case "$1" in
    */tests/grid-loop/*)
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s' "${std}" "${own}" \
        "${library_headers}" "${core}" "${harness}"
      printf '|"scene/grid_(geometry|keys)\\.h")'
      ;;
    # The run's test also drives the loop's watch with a pipe and reads what the
    # app sent (adoption R1), as Text Editor's run test does.
    */tests/*/test_run_spreadsheet.cc)
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s' "${std}" "${own}" \
        "${library_headers}" "${core}" "${harness}"
      printf '|"(\\.\\./)+tests/support/cxx/pipe\\.h"|"protocol/app\\.h")'
      ;;
    # The reload test drives a document over the toolkit's fake platform, as
    # Text Editor's does (file-tracking R33).
    */tests/*/test_sheet_reload.cc)
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s' "${std}" "${own}" \
        "${library_headers}" "${core}" "${harness}"
      printf '|"(\\.\\./)+libraries/org\\.solibre\\.app-framework/tests/support/documents_rig\\.h"'
      printf '|"(\\.\\./)+libraries/org\\.solibre\\.toolkit/tests/api/harness\\.h")'
      ;;
    */tests/*)
      printf 'include[[:space:]]+(%s|%s|%s|%s|%s)' "${std}" "${own}" \
        "${library_headers}" "${core}" "${harness}"
      ;;
    */core/*)
      printf 'include[[:space:]]+(%s|%s|%s)' "${std}" "${own}" "${memory}"
      ;;
    */main.cc)
      printf 'include[[:space:]]+(%s|%s|%s|%s' "${std}" "${own}" \
        "${library_headers}" "${core}"
      # The pin port the app hands the windows, and the pinned-places client's
      # adapter header (adoption R3).
      printf '|<solibre/file-chooser/pins_port\\.h>'
      printf '|"file_chooser/pinned_places_store\\.h")'
      ;;
    *)
      printf 'include[[:space:]]+(%s|%s|%s|%s)' "${std}" "${own}" \
        "${library_headers}" "${core}"
      ;;
  esac
}

# Prints the regex of the includes of an app's file that fail whatever the
# file may include: main.cc and main.h, and Files' view headers outside Files'
# own files and the desktop-render tests.
app_denied() {
  local denied='"([^"]*/)?main\.(cc|h)"'
  case "$1" in
    */org.solibre.system-settings/*)
      denied+='|"(core|sys)/[^"/]*"'
      ;;
    */org.solibre.files/* | */org.solibre.desktop/tests/render/*) ;;
    *) denied+='|"([^"]*/)?files_(window|main)\.h"' ;;
  esac
  case "$1" in
    */org.solibre.files/* | */org.solibre.text-editor/* | \
      */org.solibre.spreadsheet/* | */org.solibre.demo/*)
      denied+="${PINNED_PLACES_DENIED-$(pinned_places_denied)}"
      ;;
    *) ;;
  esac
  case "$1" in
    */org.solibre.spreadsheet/tests/grid-loop/*) denied+="$(worker_core_denied)" ;;
    */org.solibre.spreadsheet/*) denied+='|"core/grid_editor\.h"' ;;
    *) ;;
  esac
  printf 'include[[:space:]]+(%s)' "${denied}"
}

# Prints, as a regex alternative, every header of the worker's core/, which
# Spreadsheet's own core/ cannot be mistaken for: the folder name is the same.
# Prints nothing when the worker has none.
worker_core_denied() {
  local names
  names="$(git ls-files 'src/services/org.solibre.display/display-worker/core/*.h' \
    | sed -e 's|.*/||' -e 's|[.]|\\.|g' \
    | paste -sd '|' - || true)"
  [[ -z "${names}" ]] || printf '|"core/(%s)"' "${names}"
}

# Prints, as a regex alternative, what Files and Text Editor may not include of
# the pinned-places bundle (pinned-folders R42): every header of its service/
# and probe/ folders, the generated protocol header, and each header of its
# core/ and sys/ folders by name, listed from git as worker_core_denied lists
# the worker's. Only pinned_places.h and file_chooser/pinned_places_store.h are
# the library's doors, and apps name the second alone.
pinned_places_denied() {
  local names
  printf '|"(service|probe)/[^"]*"|"protocol/pins\\.h"'
  names="$(git ls-files 'src/services/org.solibre.pinned-places/core/*.h' \
    'src/services/org.solibre.pinned-places/sys/*.h' \
    | sed -e 's|.*/||' -e 's|[.]|\\.|g' | sort -u | paste -sd '|' - || true)"
  [[ -z "${names}" ]] || printf '|"(core|sys)/(%s)"' "${names}"
  # The client library's second public header is the adapter's; no other
  # header of file_chooser/ is public (file-libraries R11).
  names="$(git ls-files 'src/services/org.solibre.pinned-places/file_chooser/*.h' \
    | sed -e 's|.*/||' -e 's|[.]|\\.|g' | grep -vxF 'pinned_places_store\.h' \
    | sort -u | paste -sd '|' - || true)"
  [[ -z "${names}" ]] || printf '|"file_chooser/(%s)"' "${names}"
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

# The file-chooser's entry headers of the pure core (design, File-chooser
# core), which the library's pure layers and its entry headers may name.
readonly CHOOSER_CORE_HEADERS='(pins_port|listing|sidebar|browser|reach|go_to|navigation_keys)'

# Prints the regex of the includes an entry-point header of the libraries
# lets through (design, Boundary rules): a pure header, standard names and
# pure entry headers; system.h, the same; a chooser view header, also the
# toolkit's public headers and the chooser's other entry headers. rule_denied
# takes system.h out of every list.
library_public_allowed() {
  local std='<[a-z0-9_]+>' operations='<solibre/file-operations/[a-z_]+\.h>'
  local core="<solibre/file-chooser/${CHOOSER_CORE_HEADERS}\\.h>"
  case "$1" in
    # The memory library's entry header names standard headers alone.
    */include/solibre/memory/*) printf 'include[[:space:]]+(%s)' "${std}" ;;
    # The undo library's also name its own and the memory library's.
    */include/solibre/undo/*)
      printf 'include[[:space:]]+(%s|<solibre/undo/[a-z_]+\\.h>' "${std}"
      printf '|<solibre/memory/memory\\.h>)'
      ;;
    # The recent store's header names standard headers, its own folder and
    # application.h alone (file-tracking R26).
    */include/solibre/app-framework/recent_store.h)
      printf 'include[[:space:]]+(%s|<solibre/app-framework/[a-z_]+\\.h>' "${std}"
      printf '|<solibre/toolkit/application\\.h>)'
      ;;
    # The app framework's name its own, the toolkit's, undo's and memory's,
    # and of the file libraries the pin store's and the folder source's
    # headers alone (app-framework R10, R21).
    */include/solibre/app-framework/*)
      printf 'include[[:space:]]+(%s|<solibre/app-framework/[a-z_]+\\.h>' "${std}"
      # Only the document's header names the file watcher (file-tracking R8).
      case "$1" in
        */include/solibre/app-framework/document.h)
          printf '|<solibre/file-operations/watcher\\.h>'
          ;;
        *) ;;
      esac
      printf '|<solibre/toolkit/[^>]*>|<solibre/undo/[a-z_]+\\.h>'
      printf '|<solibre/memory/memory\\.h>|<solibre/file-chooser/pins_port\\.h>'
      printf '|<solibre/file-operations/ports\\.h>)'
      ;;
    # The watcher's header names standard headers and ports.h alone
    # (file-tracking R1).
    */include/solibre/file-operations/watcher.h)
      printf 'include[[:space:]]+(%s|<solibre/file-operations/ports\\.h>)' "${std}"
      ;;
    */include/solibre/file-operations/*)
      printf 'include[[:space:]]+(%s|%s)' "${std}" "${operations}"
      ;;
    # The chooser types name standard headers alone, so no app that uses them
    # needs a toolkit or an app framework header (app-framework R30).
    */include/solibre/file-chooser/chooser.h)
      printf 'include[[:space:]]+(%s)' "${std}"
      ;;
    */include/solibre/file-chooser/pins_port.h | \
      */include/solibre/file-chooser/listing.h | \
      */include/solibre/file-chooser/sidebar.h | \
      */include/solibre/file-chooser/browser.h | \
      */include/solibre/file-chooser/reach.h | \
      */include/solibre/file-chooser/go_to.h | \
      */include/solibre/file-chooser/navigation_keys.h)
      # navigation_keys.h also names the toolkit's modifiers (adoption R4).
      printf 'include[[:space:]]+(%s|%s|%s' "${std}" "${operations}" "${core}"
      printf '|<solibre/toolkit/modifiers\\.h>)'
      ;;
    *)
      printf 'include[[:space:]]+(%s|%s|<solibre/toolkit/[^>]*>' "${std}" \
        "${operations}"
      printf '|<solibre/file-chooser/[a-z_]+\\.h>)'
      ;;
  esac
}

# Prints the extended regex of the lines a rule fails whatever it lets
# through, or nothing.
rule_denied() {
  case "$1" in
    # The service includes the core's files but the client's session.
    config-service-escape) printf 'include[[:space:]]+"core/client\\.h"' ;;
    # The service never includes the client's session.
    pinned-places-service-escape)
      printf 'include[[:space:]]+"core/client_session\\.h"'
      ;;
    app-include) app_denied "$2" ;;
    # system.h is no pure entry point: no core and no entry header names it.
    library-core-include)
      printf 'include[[:space:]]+<solibre/file-operations/system\\.h>'
      ;;
    file-chooser-views-include)
      printf 'include[[:space:]]+<solibre/file-operations/system\\.h>'
      ;;
    library-public-include)
      printf 'include[[:space:]]+<solibre/file-operations/system\\.h>'
      printf '|IWYU[[:space:]]+pragma:[[:space:]]*export'
      ;;
    *) ;;
  esac
}

# Prints the lines of the files that match the regex and not the allowed regex
# (when there is one), and the lines that match the denied regex (when there
# is one) whatever the allowed regex says, with grep's status of the first
# search: 0 when a line remains, 1 when none does, 2 when it can't read the
# file. The filters run only when the first search found lines, so their
# status never hides an error.
match_lines() {
  local regex="$1" allowed="$2" denied="$3" lines status=0
  shift 3
  lines="$(LC_ALL=C grep -nHE -e "${regex}" -- "$@" 2>/dev/null)" \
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
# the denied one, in file and line order. Fails when it prints none.
filter_lines() {
  local allowed="$1" denied="$2" lines="$3" kept status=0
  kept="$(LC_ALL=C grep -vE -e "${allowed}" <<<"${lines}")" || status=$?
  if [[ -n "${denied}" ]]; then
    kept+=$'\n'"$(LC_ALL=C grep -E -e "${denied}" <<<"${lines}" || true)"
    kept="$(sed '/^$/d' <<<"${kept}" | sort -t: -k1,1 -k2,2n -u)"
    status=0
    [[ -n "${kept}" ]] || status=1
  fi
  ((status == 0)) || return "${status}"
  printf '%s\n' "${kept}"
}

# Prints the patterns a rule holds each file given to, one line a file:
# `<regex> <allowed> <denied>`, separated by the unit separator, which no
# pattern holds. All in the one shell, since a subshell for each pattern of
# each file cost most of a run.
rule_patterns() {
  local rule="$1" file
  shift
  for file; do
    rule_regex "${rule}" "${file}"
    printf '\037'
    rule_allowed "${rule}" "${file}"
    printf '\037'
    rule_denied "${rule}" "${file}"
    printf '\n'
  done
}

# Prints the lines of the files that break a rule, one grep for each set of
# files the rule holds to the same patterns, and fails with 1 when none
# does or 2 when a file can't be read, after naming it.
scan_files() {
  local rule="$1" file key i status matched=0 failed=0
  shift
  local -a patterns keys=() group fields
  local -A files_of=()
  mapfile -t patterns < <(rule_patterns "${rule}" "$@")
  if ((${#patterns[@]} != $#)); then
    printf '%s: no patterns for some files of %s\n' "${0##*/}" "${rule}" >&2
    return 2
  fi
  i=0
  for file; do
    key="${patterns[i]}"
    i=$((i + 1))
    if [[ ! -f "${file}" || ! -r "${file}" ]]; then
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      failed=1
      continue
    fi
    [[ -n "${files_of[${key}]+set}" ]] || keys+=("${key}")
    files_of[${key}]+="${file}"$'\n'
  done
  for key in ${keys[@]+"${keys[@]}"}; do
    mapfile -t group <<<"${files_of[${key}]%$'\n'}"
    IFS=$'\037' read -r -a fields <<<"${key}"$'\037'
    status=0
    match_lines "${fields[0]}" "${fields[1]:-}" "${fields[2]:-}" \
      "${group[@]}" || status=$?
    case "${status}" in
      0) matched=1 ;;
      1) ;;
      *)
        printf '%s: cannot read one of %s\n' "${0##*/}" "${group[*]}" >&2
        failed=1
        ;;
    esac
  done
  ((failed == 0)) || return 2
  ((matched == 1)) || return 1
}

# Prints each given path that names server or daemon, as `<path>: names
# server or daemon`, reading no file: the rule is given paths, not files.
# Fails with status 1 when it prints one and 0 when it prints none, as main
# does.
service_paths() {
  local words path name status=0
  words="$(rule_regex service-path)"
  for path in "$@"; do
    name="${path//jobserver/}"
    name="${name//NBD_SERVER/}"
    if [[ "${name,,}" =~ ${words} ]]; then
      printf '%s: names server or daemon\n' "${path}"
      status=1
    fi
  done
  return "${status}"
}

# Prints each line of the given files that names server or daemon, as
# `<file>:<line number>:<line>`, once `jobserver` and `NBD_SERVER` are taken
# out of the line. Fails with status 1 when it prints one and 0 when it prints
# none, as main does; 2 for a file it can't read. grep can't take a name out
# of a line before it matches, so awk does, once for all the files, since a
# process for each of thousands costs seconds (source-layout Q3).
service_lines() {
  local file
  for file in "$@"; do
    [[ -f "${file}" && -r "${file}" ]] || {
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      return 2
    }
  done
  ((${#} > 0)) || return 0
  LC_ALL=C awk -v words="$(rule_regex service-line)" '
    {
      text = $0
      gsub(/jobserver/, "", text)
      gsub(/NBD_SERVER/, "", text)
      if (tolower(text) ~ words) {
        printf "%s:%d:%s\n", FILENAME, FNR, $0
        found = 1
      }
    }
    END { exit found ? 1 : 0 }
  ' "$@"
}

#######################################
# Prints each line of one kind of KDL block whose quoted name is, or is not,
# one of the names, as `<file>:<line>:<text>`. A block ends at its first `}`.
# Arguments:
#   The regex of the block's opening line, the keyword that starts a line to
#   read, the regex of the names, 1 to print the names that match it or 0 for
#   those that don't, and the KDL files.
# Returns:
#   1 when it prints a line, 0 when none, 2 when a file can't be read.
#######################################
kdl_block_lines() {
  local block="$1" keyword="$2" names="$3" matching="$4" file
  shift 4
  for file in "$@"; do
    [[ -f "${file}" && -r "${file}" ]] || {
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      return 2
    }
  done
  ((${#} > 0)) || return 0
  LC_ALL=C awk -v block="${block}" -v names="^(${names})$" \
    -v line="^[[:space:]]*${keyword}[[:space:]]+\"" -v matching="${matching}" '
    FNR == 1 { inside = 0 }
    $0 ~ block { inside = 1; next }
    inside && /^[[:space:]]*}/ { inside = 0; next }
    inside && match($0, line "[^\"]*\"") {
      name = substr($0, RSTART, RLENGTH)
      sub(line, "", name)
      sub(/"$/, "", name)
      if ((name ~ names) == matching) {
        printf "%s:%d:%s\n", FILENAME, FNR, $0
        found = 1
      }
    }
    END { exit found ? 1 : 0 }
  ' "$@"
}

# Fails when an enum "node-kind" of the given KDL files has a value that is
# none of the thirteen kinds (toolkit-showcase design, Boundary rules). Other
# enums' values are not read.
node_kinds() {
  kdl_block_lines '^[[:space:]]*enum[[:space:]]+"node-kind"' value \
    "$(rule_regex node-kinds)" 0 "$@"
}

# Fails when the message "box-pointer" of the given KDL files has a `seen` or
# a `value` field: the app holds every value and counts no version of one
# (canvas-slider R1). A file without the message passes.
box_pointer_no_seen() {
  kdl_block_lines '^[[:space:]]*message[[:space:]]+"box-pointer"' field \
    "$(rule_regex box-pointer-no-seen)" 1 "$@"
}

# Prints each flag assignment of the given Makefiles that breaks the cross
# tests' rule (toolkit-parts design, Boundary rules), as
# `<file>:<line>:<assignment's text>`, and fails with status 1 when it prints
# one and 0 when it prints none. The rule reads each assignment of
# CXX_INCLUDES_<kind> and CXX_ALSO_<kind> after the kinds' own variables in it
# are replaced by their text (a `$(NAME)` that isn't one of theirs stays), and
# holds that (a name in capitals is a list the kinds share, not a kind):
#  - the worker's core names no toolkit path, so that nothing below the
#    toolkit names it, relative names included;
#  - Spreadsheet's core names only the toolkit's include/ folder, and no
#    toolkit source;
#  - no other kind names the worker's folder and the toolkit's both but the
#    toolkit-worker kind and the render kinds, which run a whole app over the
#    whole worker by design (`*-render` and system-settings).
# awk does it, once for all the files, as the reader of one line can't see a
# continuation.
cross_tests() {
  local file
  for file in "$@"; do
    [[ -f "${file}" && -r "${file}" ]] || {
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      return 2
    }
  done
  ((${#} > 0)) || return 0
  LC_ALL=C awk '
    function flush(   name, op) {
      if (logical == "") return
      if (match(logical, /^[ \t]*CXX_(INCLUDES|ALSO)_[A-Za-z0-9_-]+[ \t]*[:+?]?=/)) {
        name = substr(logical, 1, RLENGTH)
        sub(/^[ \t]*/, "", name)
        sub(/[ \t]*[:+?]?=$/, "", name)
        text[name] = substr(logical, RLENGTH + 1)
        order[++count] = name
        place[name] = file ":" first ":" name " =" text[name]
      }
      logical = ""
    }
    function expand(value,   depth, start, ref, name) {
      for (depth = 0; depth < 12; depth++) {
        if (!match(value, /\$\(CXX_(INCLUDES|ALSO)_[A-Za-z0-9_-]+\)/)) break
        ref = substr(value, RSTART, RLENGTH)
        name = substr(ref, 3, length(ref) - 3)
        if (!(name in text)) break
        value = substr(value, 1, RSTART - 1) text[name] substr(value, RSTART + RLENGTH)
      }
      return value
    }
    FNR == 1 { flush(); file = FILENAME }
    {
      if (logical == "") first = FNR
      line = $0
      if (line ~ /^[ \t]*#/ && logical == "") next
      if (line ~ /\\$/) {
        sub(/\\$/, "", line)
        logical = logical line
        next
      }
      logical = logical line
      flush()
    }
    END {
      flush()
      for (i = 1; i <= count; i++) {
        name = order[i]
        value = expand(text[name])
        kind = name
        sub(/^CXX_(INCLUDES|ALSO)_/, "", kind)
        # A shared list, such as CXX_ALSO_RENDER, is no kind: its users are.
        if (kind !~ /^[a-z0-9-]+$/) continue
        bad = 0
        if (kind == "worker-core" && value ~ /[Tt][Oo][Oo][Ll][Kk][Ii][Tt]/) bad = 1
        if (kind == "spreadsheet-core") {
          rest = value
          if (name ~ /^CXX_INCLUDES_/) gsub(/\$\(TOOLKIT_SRC_DIR\)\/include/, "", rest)
          if (rest ~ /[Tt][Oo][Oo][Ll][Kk][Ii][Tt]/) bad = 1
        }
        # The public headers of the toolkit are its API, which the kind of an app
        # may name beside the folder of the worker; the kinds of the toolkit may not.
        both = value
        if (kind !~ /^toolkit-/) gsub(/\$\(TOOLKIT_SRC_DIR\)\/include/, "", both)
        if (value ~ /display-worker/ && both ~ /TOOLKIT_SRC_DIR|org[.]solibre[.]toolkit/ \
            && kind != "toolkit-worker" && kind !~ /-render$/ && kind != "system-settings" \
            && kind != "app-framework-api") bad = 1
        if (bad) {
          print place[name]
          found = 1
        }
      }
      exit found ? 1 : 0
    }
  ' "$@"
}

# Prints each config library open of the given files that names another
# bundle's app id (pinned-folders R50, ADR 0029), as
# `<file>:<line>:<line's text>`, and fails with status 1 when it prints one and
# 0 when it prints none. The files are those outside the config bundle that
# include config.h or name solibre::config, found by the gate. Two things are
# read in them:
#  - a line that assigns `.app` (`.app ==` never matches) must give the string
#    literal of the file's own bundle id, taken from its path
#    `src/<kind>/<bundle>/`, or the bundle's macro, SOLIBRE_ and the id after
#    `org.solibre.` in capitals, with `-` as `_`, then _BUNDLE;
#  - an `Options{` must have `.app` as its first designator, on that line or
#    the next, since `app` is the first member of Options and a position
#    would name it unseen.
# Only those files and that member are read, so another use of a bundle id,
# such as the desktop naming org.solibre.files to launch it, is never seen.
# awk does it, once for all the files, as it must look at the next line.
config_app_ids() {
  local file
  for file in "$@"; do
    [[ -f "${file}" && -r "${file}" ]] || {
      printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
      return 2
    }
  done
  ((${#} > 0)) || return 0
  LC_ALL=C awk '
    function report() {
      printf "%s:%d:%s\n", FILENAME, FNR, $0
      found = 1
    }
    function designates_app(text) {
      return text ~ /^[ \t]*\.app[ \t]*=([^=]|$)/
    }
    function value_of(text,   value) {
      sub(/^.*\.app[ \t]*=[ \t]*/, "", text)
      if (substr(text, 1, 1) == "\"") {
        value = substr(text, 2)
        sub(/".*$/, "", value)
        return "\"" value "\""
      }
      sub(/[^A-Za-z0-9_].*$/, "", text)
      return text
    }
    FNR == 1 {
      pending = 0
      bundle = ""
      macro = "-"
      if (match(FILENAME, /(^|\/)src\/[^\/]+\/[^\/]+\//)) {
        bundle = substr(FILENAME, RSTART, RLENGTH)
        sub(/\/$/, "", bundle)
        sub(/^.*\//, "", bundle)
        if (bundle ~ /^org\.solibre\./) {
          macro = toupper(substr(bundle, 13))
          gsub(/-/, "_", macro)
          macro = "SOLIBRE_" macro "_BUNDLE"
        }
      }
    }
    {
      if (pending) {
        pending = 0
        if (!designates_app($0)) report()
      }
      if ($0 ~ /\.app[ \t]*=([^=]|$)/) {
        value = value_of($0)
        if (value != "\"" bundle "\"" && value != macro) report()
      }
      if (match($0, /(^|[^A-Za-z0-9_])Options([ \t]+[A-Za-z_][A-Za-z0-9_]*)?[ \t]*\{/)) {
        rest = substr($0, RSTART + RLENGTH)
        if (rest ~ /^[ \t]*$/) pending = 1
        else if (!designates_app(rest)) report()
      }
    }
    END { exit found ? 1 : 0 }
  ' "$@"
}

main() {
  if (($# < 1)) || ! rule_regex "$1" >/dev/null; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    return 2
  fi
  local rule="$1"
  shift
  if [[ "${rule}" == service-path ]]; then
    service_paths "$@"
    return
  fi
  if [[ "${rule}" == service-line ]]; then
    service_lines "$@"
    return
  fi
  if [[ "${rule}" == config-app-id ]]; then
    config_app_ids "$@"
    return
  fi
  if [[ "${rule}" == node-kinds ]]; then
    node_kinds "$@"
    return
  fi
  if [[ "${rule}" == box-pointer-no-seen ]]; then
    box_pointer_no_seen "$@"
    return
  fi
  if [[ "${rule}" == cross-tests ]]; then
    cross_tests "$@"
    return
  fi

  # app_denied reads it for each file: its two git ls-files a file took 1.9
  # of the rule's 2.3 s (2026-12-28).
  if [[ "${rule}" == app-include ]]; then
    PINNED_PLACES_DENIED="$(pinned_places_denied)"
  fi
  local status=0
  (($# == 0)) || scan_files "${rule}" "$@" || status=$?
  ((status != 2)) || script_fail 'a file could not be read: see above' 2
  ((status != 0)) \
    || script_fail "lines of the files given match the rule ${rule}" 1
  return 0
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
