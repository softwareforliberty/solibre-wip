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

# The gate's parts, one file each: its helpers in lib/, then each phase's
# checks in the folder of their phase, in the order they run.
# shellcheck source=scripts/on-commit/lib/changes.bash
source "${BASH_SOURCE[0]%/*}/lib/changes.bash"
# shellcheck source=scripts/on-commit/lib/modes.bash
source "${BASH_SOURCE[0]%/*}/lib/modes.bash"
# shellcheck source=scripts/on-commit/lib/run.bash
source "${BASH_SOURCE[0]%/*}/lib/run.bash"
# shellcheck source=scripts/on-commit/lib/sources.bash
source "${BASH_SOURCE[0]%/*}/lib/sources.bash"
# shellcheck source=scripts/on-commit/1-rules/boundary-rules-check-lines.bash
source "${BASH_SOURCE[0]%/*}/1-rules/boundary-rules-check-lines.bash"
# shellcheck source=scripts/on-commit/1-rules/bundle-rules.bash
source "${BASH_SOURCE[0]%/*}/1-rules/bundle-rules.bash"
# shellcheck source=scripts/on-commit/2-format/c-clang-format.bash
source "${BASH_SOURCE[0]%/*}/2-format/c-clang-format.bash"
# shellcheck source=scripts/on-commit/2-format/cxx-clang-format.bash
source "${BASH_SOURCE[0]%/*}/2-format/cxx-clang-format.bash"
# shellcheck source=scripts/on-commit/2-format/dockerfile-dockerfmt.bash
source "${BASH_SOURCE[0]%/*}/2-format/dockerfile-dockerfmt.bash"
# shellcheck source=scripts/on-commit/2-format/python-ruff-format.bash
source "${BASH_SOURCE[0]%/*}/2-format/python-ruff-format.bash"
# shellcheck source=scripts/on-commit/2-format/shell-shfmt.bash
source "${BASH_SOURCE[0]%/*}/2-format/shell-shfmt.bash"
# shellcheck source=scripts/on-commit/2-format/toml-taplo-format.bash
source "${BASH_SOURCE[0]%/*}/2-format/toml-taplo-format.bash"
# shellcheck source=scripts/on-commit/3-lint/c-cxx-cppcheck.bash
source "${BASH_SOURCE[0]%/*}/3-lint/c-cxx-cppcheck.bash"
# shellcheck source=scripts/on-commit/3-lint/c-cxx-flawfinder.bash
source "${BASH_SOURCE[0]%/*}/3-lint/c-cxx-flawfinder.bash"
# shellcheck source=scripts/on-commit/3-lint/complexity-lizard.bash
source "${BASH_SOURCE[0]%/*}/3-lint/complexity-lizard.bash"
# shellcheck source=scripts/on-commit/3-lint/cxx-clang-tidy.bash
source "${BASH_SOURCE[0]%/*}/3-lint/cxx-clang-tidy.bash"
# shellcheck source=scripts/on-commit/3-lint/dockerfile-hadolint.bash
source "${BASH_SOURCE[0]%/*}/3-lint/dockerfile-hadolint.bash"
# shellcheck source=scripts/on-commit/3-lint/dockerfile-trivy.bash
source "${BASH_SOURCE[0]%/*}/3-lint/dockerfile-trivy.bash"
# shellcheck source=scripts/on-commit/3-lint/duplication-jscpd.bash
source "${BASH_SOURCE[0]%/*}/3-lint/duplication-jscpd.bash"
# shellcheck source=scripts/on-commit/3-lint/make-checkmake.bash
source "${BASH_SOURCE[0]%/*}/3-lint/make-checkmake.bash"
# shellcheck source=scripts/on-commit/3-lint/opengrep.bash
source "${BASH_SOURCE[0]%/*}/3-lint/opengrep.bash"
# shellcheck source=scripts/on-commit/3-lint/python-dead-code-vulture.bash
source "${BASH_SOURCE[0]%/*}/3-lint/python-dead-code-vulture.bash"
# shellcheck source=scripts/on-commit/3-lint/python-mypy.bash
source "${BASH_SOURCE[0]%/*}/3-lint/python-mypy.bash"
# shellcheck source=scripts/on-commit/3-lint/python-ruff-lint.bash
source "${BASH_SOURCE[0]%/*}/3-lint/python-ruff-lint.bash"
# shellcheck source=scripts/on-commit/3-lint/secrets-gitleaks.bash
source "${BASH_SOURCE[0]%/*}/3-lint/secrets-gitleaks.bash"
# shellcheck source=scripts/on-commit/3-lint/shell-shellcheck.bash
source "${BASH_SOURCE[0]%/*}/3-lint/shell-shellcheck.bash"
# shellcheck source=scripts/on-commit/3-lint/toml-taplo-lint.bash
source "${BASH_SOURCE[0]%/*}/3-lint/toml-taplo-lint.bash"
# shellcheck source=scripts/on-commit/3-lint/yaml-yamllint.bash
source "${BASH_SOURCE[0]%/*}/3-lint/yaml-yamllint.bash"
# shellcheck source=scripts/on-commit/4-compile/api-docs-doxygen.bash
source "${BASH_SOURCE[0]%/*}/4-compile/api-docs-doxygen.bash"
# shellcheck source=scripts/on-commit/4-compile/c-gcc-compile.bash
source "${BASH_SOURCE[0]%/*}/4-compile/c-gcc-compile.bash"
# shellcheck source=scripts/on-commit/4-compile/config-compile-fail-make.bash
source "${BASH_SOURCE[0]%/*}/4-compile/config-compile-fail-make.bash"
# shellcheck source=scripts/on-commit/4-compile/dockerfile-docker-build-check.bash
source "${BASH_SOURCE[0]%/*}/4-compile/dockerfile-docker-build-check.bash"
# shellcheck source=scripts/on-commit/4-compile/imports-nm.bash
source "${BASH_SOURCE[0]%/*}/4-compile/imports-nm.bash"
# shellcheck source=scripts/on-commit/4-compile/make-warnings.bash
source "${BASH_SOURCE[0]%/*}/4-compile/make-warnings.bash"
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

  local all_files dockerfiles c_files c_format_files yaml_files cxx_files
  local cxx_host_files py_files toml_files docs_files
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

  check_secrets
  check_duplication
  check_c_complexity
  check_python_complexity
  check_python_dead_code
  check_dockerfile_build
  check_dockerfile_format "${dockerfiles[@]}"
  check_dockerfile_lint "${dockerfiles[@]}"
  check_dockerfile_security
  check_shell_files "${all_files[@]}"
  check_make_lint
  check_make_warnings
  check_c_format "${c_format_files[@]}"
  check_c_compile "${c_files[@]}"
  check_c_static_analysis "${c_files[@]}"
  check_c_risky_functions "${c_files[@]}"
  check_cxx_format "${cxx_files[@]}"
  check_cxx_lint "${cxx_host_files[@]}"
  check_cxx_static_analysis "${cxx_host_files[@]}"
  check_cxx_risky_functions "${cxx_files[@]}"
  check_api_docs "${docs_files[@]}"
  check_yaml_lint "${yaml_files[@]}"
  check_opengrep
  check_python_format "${py_files[@]}"
  check_python_lint "${py_files[@]}"
  check_python_types "${py_files[@]}"
  check_toml_format "${toml_files[@]}"
  check_toml_lint "${toml_files[@]}"
  check_rules
  check_config_compile_fail
  check_step_imports
  check_sandbox_imports
  check_unit_tests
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
