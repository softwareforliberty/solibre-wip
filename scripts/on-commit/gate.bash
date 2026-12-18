#!/usr/bin/env bash
#
# Task: runs every pre-commit check: format, lint, analysis, rules, tests
#
# Run every pre-commit check: formatting (C by clang-format, to .clang-format),
# lint and static analysis for the shell scripts, the C sources, the Python
# generator, the Makefile, the Dockerfile and the YAML and TOML tool configs,
# then the architecture's boundary rules and the tests, and four quick checks
# the audit used to run alone: duplication (jscpd), complexity of the C and of
# the Python (lizard) and dead Python code (vulture).
#
# The tools run as steps in the checkout's instance, which this script opens
# before its first step (open_run): it builds the image of the Dockerfile
# being committed (a no-op when the cache is warm) and makes sure the
# checkout's container runs it, so the tools match the Dockerfile. Each check
# is a step, a docker exec, never a container of its own (two-instances R5).
# The kernel build and the QEMU smoke test take from 40 seconds to several
# minutes, so they run in scripts/on-audit/audit.bash instead.
#
# Usage: scripts/on-commit/gate.bash [--all | --static | [--all] --only <name>]
#
# With no argument, the commit gate's run, the checks take only what the
# change could affect; --all runs every check on every file, as vibes does at
# the end of each batch; --static, as the gate runs for a commit of documents
# only (gate-speed R1), runs every check but the unit tests
# (gate-speed-2 R2); --only <name> runs only the check of that name, on
# the files the mode gives it, as vibes' rules-bite proves a boundary rule
# with (gate-speed-3 R5 to R11). It opens the checkout's instance only when
# that check needs a step, and exits 2 when no check has the name. A host
# check needs no Docker. No bats test runs (mutation-scope R36); the unit
# tests are the C and Python ones, and scripts/by-hand/run-named-tests.bash runs one alone. A
# run, a full one too, takes clang-tidy's remembered clean results, keyed on
# what each source's preprocessing reads, for its `c++ lint`, and the test
# programs' pass records for its tests (lint-test-caches R1, R8).
#
# Guides: build/Make data/TOML data/YAML languages/BASH languages/C
# Guides: languages/C++ languages/Python languages/SH tools/Docker
# No guide: config/boot.cmdline config/kernel.config docker/requirements.txt
# No guide: docker/instance/capabilities docker/instance/step-log
# No guide: *.bats *.kdl *.md *.txt *.asc src/commands/net.landley.toybox/config
# No guide: libudev.map src/libraries/org.solibre.toolkit/toolkit.map *.quirks
# No guide: .clang-tidy .clang-format
# No guide: src/commands/org.gnu.bash/termcap src/commands/org.gnu.bash/profile
# No guide: Doxyfile *.png *.ppm src/*/*/tests/*fuzz/corpus/*
# No guide: *.svg *.pam *.awk *.csv
# (The profile is still linted and formatted as Bash: gate_shell_files
# adds it.)
#
# The vibes gate runs this in a throwaway copy of what's staged, so the
# checkout may change while it runs (see set_names), and then runs
# scripts/on-worktree-removal/remove-instance-and-views.bash there.
# Gate: copy

set -euo pipefail

# shellcheck source=scripts/lib/step-timing-and-reports.sh
source "${BASH_SOURCE[0]%/*}/../lib/step-timing-and-reports.sh"
# shellcheck source=scripts/lib/remove-what-a-run-made.sh
source "${BASH_SOURCE[0]%/*}/../lib/remove-what-a-run-made.sh"
# shellcheck source=scripts/lib/show-what-is-running.sh
source "${BASH_SOURCE[0]%/*}/../lib/show-what-is-running.sh"
# shellcheck source=scripts/lib/instance/instance.bash
source "${BASH_SOURCE[0]%/*}/../lib/instance/instance.bash"
# shellcheck source=scripts/lib/passed-full-run-record.sh
source "${BASH_SOURCE[0]%/*}/../lib/passed-full-run-record.sh"
# shellcheck source=scripts/lib/kind-map.bash
source "${BASH_SOURCE[0]%/*}/../lib/kind-map.bash"

# The folder of these scripts, absolute, for the helpers this file runs.
SCRIPTS_DIR="$(cd -- "${BASH_SOURCE[0]%/*}/.." && pwd)"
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
# The toolkit's bundle and the apps': the toolkit's public headers are in
# include/, and its layers core/, api/ and sys/; an app's core is core/, and
# the desktop's, Files' and Text Editor's also have sys/. Files' folder list
# is its browse/ (with its own core/ and sys/), which Text Editor also names.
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
  "${DISPLAY_DIR}" "${CONFIG_DIR}" "${KIT_DIR}" "${TOOLKIT_DIR}" "${DEMO_DIR}"
  "${DESKTOP_DIR}" "${FILES_DIR}" "${TEXT_EDITOR_DIR}"
  "${SYSTEM_SETTINGS_DIR}" "${SPREADSHEET_DIR}"
  tests/support/cxx)

# The native C++ runtime's config, which the build writes, and the folders the
# C++ includes name its headers from, and the generated headers' folder.
readonly NATIVE_CXX_CFG="build/obj/settings/native-cxx.cfg"
# The config service's main reads the sandbox's header, and the bundle ids the
# Makefile gives it (CONFIG_BUNDLE, DISPLAY_BUNDLE and ACCOUNTS_BUNDLE).
readonly CXX_INCLUDES=("-I${UDEV_DIR}" "-I${GUI_CHECK_DIR}" "-I${KDL_DIR}"
  "-I${DISPLAY_DIR}" "-I${SANDBOX_DIR}" "-I${KIT_DIR}" -Ibuild/obj/include
  -Ibuild/obj/protogen
  '-DSOLIBRE_CONFIG_BUNDLE="org.solibre.config"'
  '-DSOLIBRE_DISPLAY_BUNDLE="org.solibre.display"'
  '-DSOLIBRE_ACCOUNTS_BUNDLE="org.solibre.accounts"'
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

# The gate's parts, one file each, in the folder of the moment they run
# in and the phase they belong to.
# shellcheck source=scripts/on-commit/lib/modes.bash
source "${BASH_SOURCE[0]%/*}/lib/modes.bash"
# shellcheck source=scripts/on-commit/lib/changes.bash
source "${BASH_SOURCE[0]%/*}/lib/changes.bash"
# shellcheck source=scripts/on-commit/lib/sources.bash
source "${BASH_SOURCE[0]%/*}/lib/sources.bash"
# shellcheck source=scripts/on-commit/lib/run.bash
source "${BASH_SOURCE[0]%/*}/lib/run.bash"
# shellcheck source=scripts/on-commit/1-rules/boundary-rules-check-lines.bash
source "${BASH_SOURCE[0]%/*}/1-rules/boundary-rules-check-lines.bash"
# shellcheck source=scripts/on-commit/1-rules/bundle-rules.bash
source "${BASH_SOURCE[0]%/*}/1-rules/bundle-rules.bash"
# shellcheck source=scripts/on-commit/2-format/cxx-clang-format.bash
source "${BASH_SOURCE[0]%/*}/2-format/cxx-clang-format.bash"
# shellcheck source=scripts/on-commit/3-lint/secrets-gitleaks.bash
source "${BASH_SOURCE[0]%/*}/3-lint/secrets-gitleaks.bash"
# shellcheck source=scripts/on-commit/3-lint/shell-shellcheck.bash
source "${BASH_SOURCE[0]%/*}/3-lint/shell-shellcheck.bash"
# shellcheck source=scripts/on-commit/3-lint/cxx-clang-tidy.bash
source "${BASH_SOURCE[0]%/*}/3-lint/cxx-clang-tidy.bash"
# shellcheck source=scripts/on-commit/3-lint/c-cxx-cppcheck.bash
source "${BASH_SOURCE[0]%/*}/3-lint/c-cxx-cppcheck.bash"
# shellcheck source=scripts/on-commit/3-lint/c-cxx-flawfinder.bash
source "${BASH_SOURCE[0]%/*}/3-lint/c-cxx-flawfinder.bash"
# shellcheck source=scripts/on-commit/4-compile/dockerfile-docker-build-check.bash
source "${BASH_SOURCE[0]%/*}/4-compile/dockerfile-docker-build-check.bash"
# shellcheck source=scripts/on-commit/4-compile/make-warnings.bash
source "${BASH_SOURCE[0]%/*}/4-compile/make-warnings.bash"
# shellcheck source=scripts/on-commit/4-compile/c-gcc-compile.bash
source "${BASH_SOURCE[0]%/*}/4-compile/c-gcc-compile.bash"
# shellcheck source=scripts/on-commit/4-compile/api-docs-doxygen.bash
source "${BASH_SOURCE[0]%/*}/4-compile/api-docs-doxygen.bash"
# shellcheck source=scripts/on-commit/5-test/unit-tests-make.bash
source "${BASH_SOURCE[0]%/*}/5-test/unit-tests-make.bash"

failed=()
# The run's scratch folder and the traps that remove it; main gives them the
# checkout's suffix once it knows it (shared-store R4).
# shellcheck disable=SC2119 # No suffix yet.
cleanup_init
# What the run is doing, in the checkout's build/activity/, for watches and
# agents that can't see its steps in the container; scripts/by-hand/run-named-tests.bash and
# scripts/on-file-write/check-one-file.bash, which source this file, get one too. vibes' rules-bite
# runs many short --only copies for a gate (VIBES_RULES_BITE, vibes 0.10.6),
# which leave it out.
if [[ -z "${VIBES_RULES_BITE:-}" ]] \
  && [[ -z "${VIBES_GATE_CHECKOUT:-}" || " $* " != *' --only '* ]]; then
  activity::open "${0#./}" "$@"
fi
readonly BACKGROUND_DIR="${CLEANUP_DIR}"
# The three bundle checks read the Makefile once between them: the first saves
# what the reader read here, in the run's folder, and the others restore it
# (source-layout Q3).
export MAKE_READER_STATE="${CLEANUP_DIR}/make-reader.state"

# How many boundary rules run at once. Each is seconds of git grep and reading
# on the host; ~100 of them one after another took 227 s of a gate
# (2026-12-15).
readonly RULE_JOBS=4

# The names and process ids of the background checks, in the order started,
# and the process ids of the boundary rules among them.
background_names=()
background_pids=()
rule_pids=()

# Shell for the build image: generates paths.h and identities.h into a
# temporary directory and sets flags to the init's preprocessor flags from the
# Makefile, so the C checks see the headers and macros the build does.
# shellcheck disable=SC2016 # The container's shell expands these.
readonly INIT_FLAGS='set -eu
  obj="$(mktemp -d)" \
  && make -s _headers OBJ="${obj}" >&2 \
  && flags="$(make -s _print-init-flags OBJ="${obj}")"'

# Each helper's limit on lines of code, over its own sources, the code both
# helpers share and the facts they share with the core, less the shared message
# transport and sealed memory (seat-helper-split Q3). Code the helpers share is
# counted in both.
readonly HELPER_MAX_LINES=2000

main() {
  read_mode "$@" || script_fail 'the arguments do not match the usage' 2
  cd -- "$(git rev-parse --show-toplevel)"
  if docs_only; then
    DOCS_ONLY=1
    printf '%s\n' 'Only Markdown or .claude/ settings changed: the secrets scan' \
      'and the host checks run.'
  fi
  local start_tree
  start_tree="$(full_run_pass::clean_tree)"
  set_names
  # The run opens lazily, before the first step (open_run).
  # Every run lints every C++ host source, so its clean keys are its
  # checkout's whole list (shared-tidy-cache R2).
  TIDY_OWNER="$(tidy_owner)"

  local all_files dockerfiles shell_files c_files c_format_files yaml_files
  local cxx_files cxx_host_files
  local py_files toml_files core_files make_files block_files
  local edge_files get_files sandbox_files sandbox_core_files arch_files
  local cxx_core_files cxx_edge_files udev_core_files udev_edge_files
  local udev_upper_files udev_device_files udev_files gui_core_files
  local kdl_files shared_files display_files
  local helper_core_files device_files process_files common_files
  local render_files render_dependants text_dependants devices_dependants
  local sys_dependants display_top_files program_core_files drawing_files
  local worker_files client_files protocol_files sandbox_files_of_display
  local config_core_files config_file_files config_service_core_files
  local config_client_files config_service_files config_registry_files
  local config_lib_folders config_header config_top_files kit_files
  local docs_files scene_files unicode_files toolkit_public_files
  local toolkit_layer_files toolkit_files app_files foreign_files
  local display_config_files
  local files_config_files
  local demo_files desktop_files files_app_files text_editor_files
  local system_settings_files spreadsheet_files
  local lint_files cleanup_files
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
  # The sandbox core includes Linux headers by design, so only the init's is
  # held to the standard headers.
  mapfile -t core_files < <(source_files "${INIT_DIR}/core/*")
  mapfile -t sandbox_files < <(source_files "${SANDBOX_DIR}/*")
  mapfile -t sandbox_core_files < <(source_files "${SANDBOX_DIR}/core/*")
  # Only sandbox.h, sys/arch.h and the x86-64-only sandbox-check test the
  # architecture; every other sandbox source is held to the rule by default.
  mapfile -t arch_files < <(source_files "${SANDBOX_DIR}/*" \
    ":(exclude)${SANDBOX_DIR}/sandbox.h" \
    ":(exclude)${SANDBOX_DIR}/sys/arch.h" \
    ":(exclude)${SANDBOX_DIR}/sandbox-check.c" \
    ":(exclude)${SANDBOX_DIR}/manifest.kdl")
  # The two C++ cores, and the files that may include system headers only
  # through sys/ (R26): our libudev's device/ and api/ and gui-check's top.
  mapfile -t udev_core_files < <(source_files "${UDEV_DIR}/core/*")
  mapfile -t gui_core_files < <(source_files "${GUI_CHECK_DIR}/core/*")
  # The display's pure layers: the core's, the facts both programs share and
  # the KDL parser, which include standard headers and their own only.
  mapfile -t kdl_files < <(source_files "${KDL_DIR}/*")
  # The transport and the sealed memory call libc and the kernel, so their
  # files are left out of the pure-core include rule; they include standard
  # headers and the kit's descriptor only.
  mapfile -t shared_files < <(source_files "${DISPLAY_DIR}/shared/*" \
    ":(exclude)${DISPLAY_DIR}/shared/transport.*" \
    ":(exclude)${DISPLAY_DIR}/shared/sealed.*")
  mapfile -t drawing_files < <(source_files "${DISPLAY_DIR}/drawing/*")
  mapfile -t device_files < <(source_files "${DEVICE_DIR}/*")
  mapfile -t process_files < <(source_files "${PROCESS_DIR}/*")
  mapfile -t common_files < <(source_files "${COMMON_DIR}/*")
  mapfile -t helper_core_files < <(source_files "${DEVICE_DIR}/core/*" \
    "${PROCESS_DIR}/core/*" "${COMMON_DIR}/core/*")
  mapfile -t display_files < <(source_files "${DISPLAY_CORE_DIR}/*")
  mapfile -t worker_files < <(source_files "${WORKER_DIR}/*")
  mapfile -t client_files < <(source_files "${CLIENT_DIR}/*")
  mapfile -t program_core_files < <(source_files "${DISPLAY_CORE_DIR}/core/*" \
    "${WORKER_DIR}/core/*" "${CLIENT_DIR}/core/*")
  mapfile -t render_files < <(source_files "${DISPLAY_DIR}/render/*" \
    "${DISPLAY_CORE_DIR}/render/*")
  cxx_core_files=("${udev_core_files[@]}" "${gui_core_files[@]}"
    "${kdl_files[@]}" "${shared_files[@]}" "${drawing_files[@]}"
    "${config_core_files[@]}")
  mapfile -t render_dependants < <(source_files "${DISPLAY_DIR}/drawing/*" \
    "${DISPLAY_DIR}/text/*" "${DISPLAY_CORE_DIR}/core/*" \
    "${DISPLAY_CORE_DIR}/text/*" "${DISPLAY_CORE_DIR}/sys/*" \
    "${DISPLAY_CORE_DIR}/devices/*")
  mapfile -t text_dependants < <(source_files "${DISPLAY_DIR}/drawing/*" \
    "${DISPLAY_DIR}/render/*" "${DISPLAY_CORE_DIR}/core/*" \
    "${DISPLAY_CORE_DIR}/render/*" "${DISPLAY_CORE_DIR}/sys/*" \
    "${DISPLAY_CORE_DIR}/devices/*")
  mapfile -t devices_dependants < <(source_files "${DISPLAY_CORE_DIR}/core/*" \
    "${DISPLAY_CORE_DIR}/render/*" "${DISPLAY_CORE_DIR}/text/*" \
    "${DISPLAY_CORE_DIR}/sys/*")
  mapfile -t sys_dependants < <(source_files "${DISPLAY_CORE_DIR}/core/*" \
    "${DISPLAY_CORE_DIR}/render/*" "${DISPLAY_CORE_DIR}/text/*" \
    "${DEVICE_DIR}/core/*" "${PROCESS_DIR}/core/*" "${COMMON_DIR}/core/*" \
    "${WORKER_DIR}/core/*" "${CLIENT_DIR}/core/*" \
    "${DISPLAY_DIR}/drawing/*" "${DISPLAY_DIR}/render/*" \
    "${DISPLAY_DIR}/text/*" "${DISPLAY_DIR}/shared/*")
  # Every C++ source of the display and its tests, which only the core's
  # stored variant and its test may let name the config library.
  mapfile -t display_config_files < <(
    source_files "${DISPLAY_DIR}/*.cc" "${DISPLAY_DIR}/*.h"
    files "${DISPLAY_DIR}/tests/*.cc" "${DISPLAY_DIR}/tests/*.h"
  )
  mapfile -t display_top_files < <(source_files "${DISPLAY_CORE_DIR}/display.cc" \
    "${DISPLAY_CORE_DIR}/main.cc" \
    "${DEVICE_DIR}/main.cc" "${PROCESS_DIR}/main.cc" \
    "${WORKER_DIR}/main.cc" "${CLIENT_DIR}/main.cc")
  # The sandbox bundle's header is for the sandbox files of the worker and the
  # device helper only.
  mapfile -t sandbox_files_of_display < <(source_files "${DISPLAY_DIR}/*" \
    ":(exclude)${WORKER_DIR}/sys/sandbox.cc" \
    ":(exclude)${WORKER_DIR}/sys/allow_list.*" \
    ":(exclude)${DEVICE_DIR}/sys/sandbox.cc" \
    ":(exclude)${DEVICE_DIR}/sys/allow_list.*")
  # The config bundle's layers. The library's archive is every file of
  # core/ and sys/, found by folder, and its public header is held to the
  # same rule as they are (R59).
  mapfile -t config_core_files < <(source_files "${CONFIG_DIR}/core/*")
  mapfile -t config_file_files < <(source_files "${CONFIG_DIR}/file/*")
  mapfile -t config_service_core_files < <(source_files "${CONFIG_DIR}/service/core/*")
  mapfile -t config_registry_files < <(source_files \
    "${CONFIG_DIR}/service/core/configs.*" "${CONFIG_DIR}/service/core/load.*" \
    "${CONFIG_DIR}/service/core/entry.*")
  mapfile -t config_service_files < <(source_files "${CONFIG_DIR}/service/*")
  mapfile -t config_client_files < <(source_files "${CONFIG_DIR}/sys/*" \
    "${CONFIG_DIR}/probe/*")
  mapfile -t config_lib_folders < <(source_files "${CONFIG_DIR}/core/*" \
    "${CONFIG_DIR}/sys/*")
  mapfile -t config_header < <(source_files "${CONFIG_DIR}/config.h")
  mapfile -t config_top_files < <(source_files "${CONFIG_DIR}/service/main.cc" \
    "${CONFIG_DIR}/probe/main.cc")
  mapfile -t kit_files < <(source_files "${KIT_DIR}/*")
  # The scene rules, the files that may include the Unicode libraries'
  # headers (every file but the worker's Unicode edge), and the toolkit's and
  # the demo's folders.
  mapfile -t scene_files < <(source_files "${DISPLAY_DIR}/scene/*")
  mapfile -t unicode_files < <(
    source_files 'src/*' ":(exclude)${WORKER_DIR}/sys/unicode.cc"
    files 'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*'
  )
  mapfile -t toolkit_public_files < <(source_files "${TOOLKIT_DIR}/include/*")
  mapfile -t toolkit_layer_files < <(source_files "${TOOLKIT_DIR}/core/*" \
    "${TOOLKIT_DIR}/api/*" "${TOOLKIT_DIR}/sys/*")
  mapfile -t toolkit_files < <(source_files "${TOOLKIT_DIR}/*")
  mapfile -t demo_files < <(source_files "${DEMO_DIR}/*")
  mapfile -t desktop_files < <(source_files "${DESKTOP_DIR}/*")
  mapfile -t files_app_files < <(source_files "${FILES_DIR}/*")
  mapfile -t text_editor_files < <(source_files "${TEXT_EDITOR_DIR}/*")
  mapfile -t system_settings_files < <(source_files "${SYSTEM_SETTINGS_DIR}/*")
  # Files' and Text Editor's sources and tests, which only the config driver,
  # its two edges and its test may let name the config library, and only the
  # record edge and its test the KDL parser (files-app R33).
  files_config_files=("${files_app_files[@]}" "${text_editor_files[@]}")
  mapfile -t -O "${#files_config_files[@]}" files_config_files < <(
    files "${FILES_DIR}/tests/*.cc" "${FILES_DIR}/tests/*.h" \
      "${TEXT_EDITOR_DIR}/tests/*.cc" "${TEXT_EDITOR_DIR}/tests/*.h"
  )
  mapfile -t spreadsheet_files < <(source_files "${SPREADSHEET_DIR}/*")
  foreign_files=("${toolkit_files[@]}" "${demo_files[@]}"
    "${desktop_files[@]}" "${files_app_files[@]}" "${text_editor_files[@]}"
    "${system_settings_files[@]}" "${spreadsheet_files[@]}")
  # The apps' sources and the tests of them (the sources of the tests only).
  mapfile -t app_files < <(files "${DEMO_DIR}/tests/*.cc" \
    "${DEMO_DIR}/tests/*.h" "${DESKTOP_DIR}/tests/*.cc" \
    "${DESKTOP_DIR}/tests/*.h" "${FILES_DIR}/tests/*.cc" \
    "${FILES_DIR}/tests/*.h" "${TEXT_EDITOR_DIR}/tests/*.cc" \
    "${TEXT_EDITOR_DIR}/tests/*.h" "${SYSTEM_SETTINGS_DIR}/tests/*.cc" \
    "${SYSTEM_SETTINGS_DIR}/tests/*.h" "${SPREADSHEET_DIR}/tests/*.cc" \
    "${SPREADSHEET_DIR}/tests/*.h")
  app_files+=("${demo_files[@]}" "${desktop_files[@]}" "${files_app_files[@]}"
    "${text_editor_files[@]}" "${system_settings_files[@]}"
    "${spreadsheet_files[@]}")
  mapfile -t udev_edge_files < <(source_files "${UDEV_DIR}/sys/*")
  mapfile -t udev_device_files < <(source_files "${UDEV_DIR}/device/*")
  mapfile -t udev_upper_files < <(source_files "${UDEV_DIR}/device/*" \
    "${UDEV_DIR}/api/*")
  mapfile -t cxx_edge_files < <(gui_check_top_files)
  cxx_edge_files+=("${udev_upper_files[@]}" "${display_top_files[@]}"
    "${config_top_files[@]}" "${foreign_files[@]}")
  mapfile -t udev_files < <(source_files "${UDEV_DIR}/*")
  mapfile -t make_files < <(source_files Makefile scripts/during-make/disk-build-gpt-image.sh 'src/*/*/build.mk')
  # A library's manifest holds its library node, which the app check refuses
  # (source-layout R30).
  mapfile -t manifest_files < <(source_files 'src/*/*/manifest.kdl' \
    ':!src/libraries/*')
  mapfile -t get_files < <(files 'vendor/*/*/get.sh')
  mapfile -t edge_files < <(source_files "${INIT_DIR}/sys/process.c" \
    "${INIT_DIR}/sys/events.c" \
    "${INIT_DIR}/sys/console.c")

  background 'secrets' secrets_scan
  # The audit's quick checks, run here in every mode so a failure shows at the
  # commit (mutation-scope-narrow R9).
  background 'duplication' dev jscpd .
  background 'c complexity' dev lizard -l cpp -C 10 -L 60 -w src \
    -x 'src/*/*/tests/*'
  background 'python complexity' dev lizard -l python -C 10 -L 60 -w tools
  background 'python dead code' dev "${VENV}/vulture"
  check 'dockerfile build checks' build_check
  check 'dockerfile format' dev dockerfmt --check "${dockerfiles[@]}"
  check 'dockerfile lint' dev hadolint "${dockerfiles[@]}"
  check 'dockerfile security' \
    dev trivy config --quiet --skip-check-update .
  # shfmt with no files reads standard input, so a failed listing skips both.
  # The listing is a step outside any check: only the shell checks list.
  if { wants 'shell format' || wants 'shell lint'; } \
    && ! skipped_for_docs 'shell format'; then
    open_run
    if shell_files_listed "${all_files[@]}"; then
      check 'shell format' dev shfmt -d "${shell_files[@]}"
      mapfile -t lint_files < <(shell_lint_files "${shell_files[@]}")
      # ShellCheck takes a minute or more on scripts/on-commit/gate.bash alone.
      background 'shell lint' shell_lint "${lint_files[@]}"
    else
      # The shell checks were named, and failed with their listing.
      ONLY_RAN="${ONLY_CHECK:+1}"
      failed+=('shell files')
    fi
  fi
  check 'make lint' dev checkmake Makefile
  check 'make warnings' make_warnings
  check 'c format' dev clang-format --dry-run --Werror \
    "${c_format_files[@]}"
  check 'c compile' c_compile "${c_files[@]}"
  check 'c static analysis' c_static_analysis "${c_files[@]}"
  check 'c risky functions' risky_functions "${c_files[@]}"
  check 'c++ format' cxx_format "${cxx_files[@]}"
  check 'c++ lint' cxx_lint "${cxx_host_files[@]}"
  check 'c++ static analysis' cxx_static_analysis "${cxx_host_files[@]}"
  check 'c++ risky functions' risky_functions "${cxx_files[@]}"
  check 'api docs' docs_pages "${docs_files[@]}"
  check 'yaml lint' dev yamllint --strict "${yaml_files[@]}"
  check 'opengrep' dev opengrep scan --config .opengrep/ --error --quiet .
  if ((${#py_files[@]} > 0)); then
    check 'python format' dev "${VENV}/ruff" format --no-cache --check \
      "${py_files[@]}"
    check 'python lint' dev "${VENV}/ruff" check --no-cache "${py_files[@]}"
    check 'python types' dev "${VENV}/mypy" --strict --cache-dir=/dev/null \
      "${py_files[@]}"
  fi
  if ((${#toml_files[@]} > 0)); then
    check 'toml format' dev taplo fmt --check "${toml_files[@]}"
    check 'toml lint' dev taplo lint "${toml_files[@]}"
  fi
  host_check 'bundle ids' bundle_ids
  host_check 'app manifests' scripts/on-commit/1-rules/lib/check-app-manifests.sh "${manifest_files[@]}"
  host_check 'bundle kinds' scripts/on-commit/1-rules/lib/check-bundles.sh kinds
  host_check 'tests not in image' scripts/on-commit/1-rules/lib/check-bundles.sh tests-in-image
  host_check 'library visibility' scripts/on-commit/1-rules/lib/check-bundles.sh visibility
  host_check 'app links' scripts/on-commit/1-rules/lib/check-bundles.sh app-links
  host_check 'bundle links' scripts/on-commit/1-rules/lib/check-bundles.sh links
  host_check 'helper sizes' helper_sizes
  host_check 'core includes' core_includes "${core_files[@]}"
  host_check 'r9 makefile paths' scripts/on-commit/1-rules/lib/check-lines.sh r9 "${make_files[@]}"
  mapfile -t block_files < <(
    source_files "${INIT_DIR}/*" ":!${INIT_DIR}/sys/blockdev.c"
    files "${INIT_DIR}/tests/fakes/*"
  )
  host_check 'class/block only in blockdev.c' \
    scripts/on-commit/1-rules/lib/check-lines.sh class-block "${block_files[@]}"
  host_check 'r12 recipe privileges' scripts/on-commit/1-rules/lib/check-lines.sh r12 Makefile
  mapfile -t cleanup_files < <(files Makefile 'scripts/*' 'tools/*' \
    ':!tools/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'only remove-what-a-run-made.sh sets a trap' \
    scripts/on-commit/1-rules/lib/check-lines.sh cleanup-trap "${cleanup_files[@]}"
  host_check 'only build-dev-image.sh builds an image with a tag' \
    scripts/on-commit/1-rules/lib/check-lines.sh image-build-tag "${cleanup_files[@]}"
  host_check 'only tools/store writes the store' \
    scripts/on-commit/1-rules/lib/check-lines.sh store-writes "${cleanup_files[@]}"
  host_check 'only the store package is its entry point' \
    scripts/on-commit/1-rules/lib/check-lines.sh store-entry "${cleanup_files[@]}"
  mapfile -t vendor_name_files < <(files Makefile 'scripts/*' 'tools/*' \
    ':!tools/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'no file spells a vendor folder mount' \
    scripts/on-commit/1-rules/lib/check-lines.sh vendor-folder-name "${vendor_name_files[@]}"
  boundary_rules
  # The glob, not the path: store-entry lets no other line spell the store's
  # folder.
  mapfile -t key_files < <(files 'tools/*/key.py')
  host_check 'the key module imports only pure modules' \
    scripts/on-commit/1-rules/lib/check-lines.sh store-key-pure "${key_files[@]}"
  host_check 'get.sh only names a release' scripts/on-commit/1-rules/lib/check-lines.sh fetch \
    "${get_files[@]}"
  host_check 'only pid1.c signals, reboots or quiets' scripts/on-commit/1-rules/lib/check-lines.sh pid1-only \
    "${edge_files[@]}"
  host_check 'sandbox arch tests only in sandbox.h and arch.h' \
    scripts/on-commit/1-rules/lib/check-lines.sh arch-test "${arch_files[@]}"
  host_check 'sandbox includes' scripts/on-commit/1-rules/lib/check-lines.sh nested-include \
    "${sandbox_files[@]}"
  host_check 'sandbox core includes no edge' scripts/on-commit/1-rules/lib/check-lines.sh sys-include \
    "${sandbox_core_files[@]}" "${udev_core_files[@]}" "${gui_core_files[@]}" \
    "${sys_dependants[@]}"
  host_check 'c++ cores include standard headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh cxx-core-include "${cxx_core_files[@]}"
  host_check 'helper cores include standard, shared and own headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh helper-core-include "${helper_core_files[@]}"
  host_check 'program cores include standard and protocol headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh program-core-include "${program_core_files[@]}"
  host_check 'renderer includes drawing and standard headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh render-pure-include "${render_files[@]}"
  host_check 'no layer includes the renderer from beside or below' \
    scripts/on-commit/1-rules/lib/check-lines.sh render-layer-include "${render_dependants[@]}"
  host_check 'no layer includes the text layer from beside or below' \
    scripts/on-commit/1-rules/lib/check-lines.sh text-include "${text_dependants[@]}"
  host_check 'no layer includes the device libraries from beside or below' \
    scripts/on-commit/1-rules/lib/check-lines.sh devices-include "${devices_dependants[@]}"
  host_check 'device helper includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh device-helper-escape "${device_files[@]}"
  host_check 'process helper includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh process-helper-escape "${process_files[@]}"
  host_check 'helper-common includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh helper-common-escape "${common_files[@]}"
  host_check 'the device helper never names the process helper' \
    scripts/on-commit/1-rules/lib/check-lines.sh device-helper-neighbour "${device_files[@]}"
  host_check 'the process helper never names the device helper' \
    scripts/on-commit/1-rules/lib/check-lines.sh process-helper-neighbour "${process_files[@]}"
  host_check 'the process helper reads no manifest' \
    scripts/on-commit/1-rules/lib/check-lines.sh helper-no-kdl "${process_files[@]}"
  host_check 'display core includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh display-escape "${display_files[@]}"
  host_check 'only the core stored variant names the config library' \
    scripts/on-commit/1-rules/lib/check-lines.sh display-config-include "${display_config_files[@]}"
  host_check 'worker includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh worker-escape "${worker_files[@]}"
  host_check 'test client includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh client-escape "${client_files[@]}"
  protocol_files=("${device_files[@]}" "${process_files[@]}"
    "${common_files[@]}" "${display_files[@]}" "${worker_files[@]}"
    "${client_files[@]}" "${toolkit_files[@]}" "${desktop_files[@]}"
    "${files_app_files[@]}" "${text_editor_files[@]}"
    "${system_settings_files[@]}" "${spreadsheet_files[@]}")
  host_check 'each program names only its own interfaces' \
    scripts/on-commit/1-rules/lib/check-lines.sh program-protocol "${protocol_files[@]}"
  host_check 'only the worker'"'"'s and device helper'"'"'s sandbox files include the sandbox header' \
    scripts/on-commit/1-rules/lib/check-lines.sh sandbox-include "${sandbox_files_of_display[@]}"
  host_check 'config file layer includes standard headers and core only' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-file-include "${config_file_files[@]}"
  host_check 'config service core includes standard headers, core and file only' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-service-core-include \
    "${config_service_core_files[@]}"
  host_check 'config.h includes only standard headers and the vocabulary' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-public-include "${config_header[@]}"
  host_check 'config client includes stay on its side' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-client-escape "${config_client_files[@]}"
  host_check 'config registry knows no wire' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-registry-wire "${config_registry_files[@]}"
  host_check 'config service includes stay on its side' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-service-escape "${config_service_files[@]}"
  host_check 'service kit includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh kit-escape "${kit_files[@]}"
  host_check 'scene rules include standard headers and the app interface only' \
    scripts/on-commit/1-rules/lib/check-lines.sh scene-include "${scene_files[@]}"
  host_check 'only the worker'"'"'s Unicode edge includes the Unicode libraries' \
    scripts/on-commit/1-rules/lib/check-lines.sh unicode-include "${unicode_files[@]}"
  host_check 'toolkit public headers are self-contained' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-public-include "${toolkit_public_files[@]}"
  host_check 'toolkit layers include only what their layer allows' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-escape "${toolkit_layer_files[@]}"
  host_check 'the apps use only the public toolkit API' \
    scripts/on-commit/1-rules/lib/check-lines.sh app-include "${app_files[@]}"
  host_check 'only the config driver and its edges name the config library' \
    scripts/on-commit/1-rules/lib/check-lines.sh files-config-include "${files_config_files[@]}"
  host_check 'only the trash record edge names the KDL parser' \
    scripts/on-commit/1-rules/lib/check-lines.sh files-kdl-include "${files_config_files[@]}"
  host_check 'the toolkit and the apps include no Wayland, X11 or xcb header' \
    scripts/on-commit/1-rules/lib/check-lines.sh no-foreign-display "${foreign_files[@]}"
  check 'config compile-fail cases' dev_obj make -s _compile-fail
  host_check 'config service opens nothing by path' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-path-io "${config_service_files[@]}"
  host_check 'the config library holds no KDL' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-lib-kdl "${config_lib_folders[@]}"
  host_check 'the config library writes no file' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-client-files "${config_lib_folders[@]}" \
    "${config_file_files[@]}" "${config_header[@]}"
  host_check 'c++ system headers only in sys' \
    scripts/on-commit/1-rules/lib/check-lines.sh cxx-system-include "${cxx_edge_files[@]}"
  host_check 'libudev core and sys include no device layer' \
    scripts/on-commit/1-rules/lib/check-lines.sh device-include "${udev_core_files[@]}" \
    "${udev_edge_files[@]}"
  host_check 'libudev lower layers include no api layer' \
    scripts/on-commit/1-rules/lib/check-lines.sh api-include "${udev_core_files[@]}" \
    "${udev_edge_files[@]}" "${udev_device_files[@]}"
  host_check 'libudev opens nothing by path' scripts/on-commit/1-rules/lib/check-lines.sh udev-path-io \
    "${udev_files[@]}"
  # shellcheck disable=SC2016 # The container's shell expands mktemp.
  check 'step imports' dev_obj sh -c 'make -s _step-imports TESTDIR="$(mktemp -d)"'
  check 'sandbox imports' dev_obj make -s _sandbox-imports
  if runs_unit_tests; then
    check 'tests' unit_tests
  fi
  finish_background
  gate_view_holds
  only_check_ran || script_fail "--only ran ${ONLY_CHECK}, which failed" "$?"
  step::print_slowest
  leave_full_run_pass "${start_tree}"

  if ((${#failed[@]} > 0)); then
    printf 'Failed: %s\n' "${failed[*]}" >&2
    script_fail "${#failed[@]} checks failed: ${failed[*]}"
  fi
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
