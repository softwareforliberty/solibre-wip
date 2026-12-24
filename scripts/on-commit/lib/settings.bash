# shellcheck shell=bash
# shellcheck disable=SC2034 # The checks in the other files read them.
#
# Task: holds the gate's settings: its folders, flags, tools and modes
#
# The settings the checks read: the bundles' folders, the compiler flags,
# the caches, the tools' places, and the run's mode. They live here, in the
# gate's machinery, rather than in gate.bash, so a check reruns when one of
# them changes (GATE_INPUTS).
#
# When:    on every run of the gate, and of the scripts that source it.
# How:     sourced by scripts/on-commit/gate.bash, first of its parts.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# The folder of these scripts, absolute, for the helpers this file runs.
SCRIPTS_DIR="$(cd -- "${BASH_SOURCE[0]%/*}/../.." && pwd)"
readonly SCRIPTS_DIR

# Where every step that sees the store mounts it.
readonly STORE='/store'

readonly C_FLAGS=(-Wall -Wextra -Wvla -Werror -fanalyzer)

# Sets the read-only global named by the first argument to the source folder
# of the bundle whose id is the second. A bundle the kind map lacks stops the
# gate at its start, with the reader's message.
# Arguments:
#   The name of the global, and the bundle id.
bundle_dir() {
  local folder
  folder="$(kind_map::folder "$2")" || exit
  declare -gr "$1=${folder}"
}

# The folders of the bundles the checks name, all from the kind map.
bundle_dir INIT_DIR org.solibre.init
bundle_dir SANDBOX_DIR org.solibre.sandbox
bundle_dir UDEV_DIR org.solibre.udev
bundle_dir KDL_DIR org.solibre.kdl
bundle_dir BASH_DIR org.gnu.bash
# gui-check's core is the folder ${GUI_CHECK_DIR}/core/. Everything else of
# gui-check is an edge: it includes the target's libraries' headers, which the
# gate's native compile can't see, and the audit lints it with the target
# flags (c++ edges). The Makefile's GUICHECK_EDGE_SOURCES says the same.
bundle_dir GUI_CHECK_DIR org.solibre.gui-check

# The display bundle's four programs and the layers they share. A program's
# file names another layer of its own program as "<layer>/<file>.h", from the
# program's folder, and a shared one as "shared/<file>.h", "drawing/<file>.h",
# "render/<file>.h", "text/<file>.h" or "protocol/<interface>.h", from the
# bundle's folder. DISPLAY_CORE_DIR's c++ edges, which read the target's libraries
# (libinput, xkbcommon, DRM), are out of the gate's native compile: the audit
# lints them with the target flags (c++ edges).
bundle_dir DISPLAY_DIR org.solibre.display
readonly DISPLAY_CORE_DIR="${DISPLAY_DIR}/display-core"
readonly DEVICE_DIR="${DISPLAY_DIR}/device-helper"
readonly PROCESS_DIR="${DISPLAY_DIR}/process-helper"
readonly COMMON_DIR="${DISPLAY_DIR}/helper-common"
readonly WORKER_DIR="${DISPLAY_DIR}/display-worker"
readonly CLIENT_DIR="${DISPLAY_DIR}/test-client"
# The config service's bundle and the service kit's, which the display and the
# config service share. A file of the config bundle names a header of its own
# folder with no folder, and another by its folder from the bundle's.
bundle_dir CONFIG_DIR org.solibre.config
bundle_dir KIT_DIR org.solibre.service-kit
# The pinned-places service's bundle, which is laid out as the config's is.
bundle_dir PINNED_DIR org.solibre.pinned-places
# The toolkit's bundle and the apps': the toolkit's public headers are in
# include/, and its layers core/, api/ and sys/; an app's core is core/, and
# the desktop's, Files' and Text Editor's also have sys/. The folder list is the
# file-chooser library (file-libraries), which the apps name through its headers.
bundle_dir TOOLKIT_DIR org.solibre.toolkit
bundle_dir DEMO_DIR org.solibre.demo
bundle_dir DESKTOP_DIR org.solibre.desktop
bundle_dir FILES_DIR org.solibre.files
bundle_dir TEXT_EDITOR_DIR org.solibre.text-editor
# Spreadsheet's bundle, whose rules are written before its folder: the kind
# map gains it in the batch that creates it (spreadsheet design, Boundary
# rules).
bundle_dir SPREADSHEET_DIR org.solibre.spreadsheet
# System Settings' bundle, which has no core/ or sys/ (system-settings R16).
bundle_dir SYSTEM_SETTINGS_DIR org.solibre.system-settings
# The two file libraries (file-libraries R1, R3): file-operations has core/ and
# sys/, file-chooser core/ and views/, each with entry-point headers in
# include/solibre/<name>/.
bundle_dir FILE_OPERATIONS_DIR org.solibre.file-operations
bundle_dir FILE_CHOOSER_DIR org.solibre.file-chooser
# The memory library (app-framework R31): header-only, its entry headers in
# include/solibre/memory/ and its test in tests/.
bundle_dir MEMORY_DIR org.solibre.memory
# The undo library (app-framework R1): entry headers in include/solibre/undo/,
# a pure core in core/, its public classes in api/.
bundle_dir UNDO_DIR org.solibre.undo
# The app framework (app-framework R7): entry headers in
# include/solibre/app-framework/, a pure core in core/, its system edge in
# sys/ and its public classes in api/.
bundle_dir APP_FRAMEWORK_DIR org.solibre.app-framework
# The audit's measurements: a text area, over the worker's core and the
# toolkit's copy of its text (text-editor Q3), and a sheet, over Spreadsheet's
# core, the worker's grid and the toolkit's copy of its cells (spreadsheet Q3).
readonly SPEED_DIR="${DISPLAY_DIR}/tests/speed"
readonly DISPLAY_EDGES=("${DISPLAY_CORE_DIR}/devices/*"
  "${DISPLAY_CORE_DIR}/display.cc" "${DISPLAY_CORE_DIR}/main.cc"
  "${WORKER_DIR}/main.cc" "${CLIENT_DIR}/main.cc")

# The folders of C++: our libudev's, gui-check's, the KDL parser's, the
# display's, the config service's and the service kit's sources and tests, the
# tests being in each bundle's tests/ folder. They
# are formatted to their own .clang-format and kept out of the C checks.
readonly CXX_FOLDERS=("${UDEV_DIR}" "${GUI_CHECK_DIR}" "${KDL_DIR}"
  "${DISPLAY_DIR}" "${CONFIG_DIR}" "${PINNED_DIR}" "${KIT_DIR}"
  "${TOOLKIT_DIR}" "${DEMO_DIR}"
  "${DESKTOP_DIR}" "${FILES_DIR}" "${TEXT_EDITOR_DIR}"
  "${SYSTEM_SETTINGS_DIR}" "${SPREADSHEET_DIR}"
  "${FILE_OPERATIONS_DIR}" "${FILE_CHOOSER_DIR}" "${MEMORY_DIR}" "${UNDO_DIR}"
  "${APP_FRAMEWORK_DIR}" tests/support/cxx)

# The native C++ runtime's config, which the build writes, and the folders the
# C++ includes name its headers from, and the generated headers' folder.
readonly NATIVE_CXX_CFG="build/obj/settings/native-cxx.cfg"
# The config service's main reads the sandbox's header, and the pinned-places
# service's reads the config library's, which comes last so that no bundle's
# own core/ is hidden by the config's. The bundle ids the
# Makefile gives it (CONFIG_BUNDLE, DISPLAY_BUNDLE, ACCOUNTS_BUNDLE and PINNED_PLACES_BUNDLE).
readonly CXX_INCLUDES=("-I${UDEV_DIR}" "-I${GUI_CHECK_DIR}" "-I${KDL_DIR}"
  "-I${DISPLAY_DIR}" "-I${SANDBOX_DIR}" "-I${KIT_DIR}" "-I${CONFIG_DIR}"
  -Ibuild/obj/include
  -Ibuild/obj/protogen
  '-DSOLIBRE_CONFIG_BUNDLE="org.solibre.config"'
  '-DSOLIBRE_DISPLAY_BUNDLE="org.solibre.display"'
  '-DSOLIBRE_ACCOUNTS_BUNDLE="org.solibre.accounts"'
  '-DSOLIBRE_PINNED_PLACES_BUNDLE="org.solibre.pinned-places"'
  '-DSOLIBRE_BUILT_IN_USER="user"')
readonly VENV="/opt/solibre-python/bin"

# The init core may include only these C standard headers and its own
# headers, which sit beside it and so are named without a directory.
readonly CORE_INCLUDES='^[^:]+:[0-9]+:[[:space:]]*#[[:space:]]*include[[:space:]]+(<(assert|ctype|errno|inttypes|limits|stdarg|stdbool|stddef|stdint|stdio|stdlib|string)\.h>|"[a-z_-]+\.h")'

# One label of a bundle id.
readonly BUNDLE_LABEL='[a-z0-9]+(-[a-z0-9]+)*'

# The C++ sources clang-tidy found clean, by the hash of their inputs (R2), in
# the store's tidy-cache/ folder, which every checkout shares, as a key holds
# in any checkout (shared-tidy-cache R1, shared-store R48). Each checkout, its
# owner, lists the keys its last full lint used, so scripts/on-worktree-removal/remove-instance-and-views.bash and
# scripts/by-hand/prune-gone-checkout-instances.sh can remove a gone worktree's
# part. The tests name their own folder.
readonly TIDY_CACHE="${TIDY_CACHE:-/tidy-cache}"

# The shell files ShellCheck found clean, by the hash of their inputs, in a
# folder of the store's tidy-cache/, which every checkout shares. Its keys are
# in no owner's list, and no collection removes them. The tests name their
# own folder.
readonly SHELLCHECK_CACHE="${SHELLCHECK_CACHE:-${TIDY_CACHE}/shellcheck}"

# The owner whose list a full lint replaces, which main sets; empty for a
# lint of some sources only, such as
# scripts/by-hand/run-clang-tidy-on-files.sh's, which lists nothing.
TIDY_OWNER=''

# Where cppcheck keeps what it found in each file, in the ignored build/
# folder (R2). The tests name their own.
readonly CPPCHECK_DIR="${CPPCHECK_DIR:-build/cppcheck}"

# A sh function the static analysis steps run cppcheck through. Keeping a
# build folder, cppcheck 2.13 prints what its whole-program checks, such as
# unusedFunction, find, yet exits 0, so a commit run passed them. Under
# --quiet it prints nothing else, so any output fails the step too.
# shellcheck disable=SC2016 # The step's shell expands these.
readonly CPPCHECK_STRICT='cppcheck_strict() {
  status=0
  out="$(cppcheck "$@" 2>&1)" || status=$?
  [ -z "${out}" ] || { printf "%s\n" "${out}"; return 1; }
  return "${status}"
}
'

# What this run checks: commit (the default), all or static (R1).
GATE_MODE=commit
# With --only, the one check to run, and whether it ran.
ONLY_CHECK=''
ONLY_RAN=''
# Set once open_run has opened the run, whose steps need it (R10).
RUN_OPENED=''
# Set when a commit or --static run changes only Markdown and files no check
# reads (docs_only).
DOCS_ONLY=''

# How many boundary rules run at once. Each is seconds of git grep and reading
# on the host; ~100 of them one after another took 227 s of a gate
# (2026-12-15).
readonly RULE_JOBS=4

# The names and process ids of the background checks, in the order started,
# and the process ids of the boundary rules among them; how many of them
# finish_background has waited for; and whether the run stopped after its
# fast checks failed (W98).
background_names=()
background_pids=()
rule_pids=()
background_finished=0
STOPPED_EARLY=''

# Shell for the build image: generates paths.h and identities.h into a
# temporary directory and sets flags to the init's preprocessor flags from the
# Makefile, so the C checks see the headers and macros the build does.
# shellcheck disable=SC2016 # The container's shell expands these.
readonly INIT_FLAGS='set -eu
  obj="$(mktemp -d)" \
  && make -s _headers OBJ="${obj}" >&2 \
  && flags="$(make -s _print-init-flags OBJ="${obj}")"'
