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
# The checks that take seconds run first, the boundary rules among them, and
# when one fails the run stops before the compiles, C++ lint and the tests,
# which took up to half an hour for a refusal a two-second rule had already
# decided (W98).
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
# with (gate-speed-3 R5 to R11); --only quick runs the checks that take
# seconds and every boundary rule over the change, as a commit runs them
# (QUICK_CHECKS, W91). It opens the checkout's instance only when
# that check needs a step, and exits 2 when no check has the name. A host
# check needs no Docker. No bats test runs (mutation-scope R36); the unit
# tests are the C and Python ones, and scripts/by-hand/run-named-tests.bash runs one alone. A
# run, a full one too, takes clang-tidy's remembered clean results, keyed on
# what each source's preprocessing reads, for its `c++ lint`, and the test
# programs' pass records for its tests (lint-test-caches R1, R8).
#
# Guides: build/Make data/TOML data/YAML languages/BASH languages/C
# Guides: languages/C++ languages/Python languages/SH tools/Docker
# Guides: tools/Agent-instructions
# No guide: config/boot.cmdline config/kernel.config docker/requirements.txt
# No guide: docker/instance/capabilities docker/instance/step-log
# No guide: *.bats *.kdl *.md *.txt *.asc src/commands/net.landley.toybox/config
# No guide: libudev.map src/libraries/org.solibre.toolkit/toolkit.map *.quirks
# No guide: src/libraries/org.solibre.file-operations/file-operations.map
# No guide: src/libraries/org.solibre.file-chooser/file-chooser.map
# No guide: src/libraries/org.solibre.undo/undo.map
# No guide: src/libraries/org.solibre.app-framework/app-framework.map
# No guide: .clang-tidy .clang-format
# No guide: src/commands/org.gnu.bash/termcap src/commands/org.gnu.bash/profile
# No guide: Doxyfile *.png *.ppm src/*/*/tests/*fuzz/corpus/*
# No guide: *.svg *.pam *.awk *.csv
# No guide: scripts/during-make/firmware/*.fd.bz2
# (The profile is still linted and formatted as Bash: gate_shell_files
# adds it.)
#
# The vibes gate runs this in a throwaway copy of what's staged, so the
# checkout may change while it runs (see set_names), and then runs
# scripts/on-worktree-removal/remove-instance-and-views.bash there. As the
# handoff gate (gate-handoff in .vibes-entry-points), vibes runs it once a
# batch's last entry lands rather than at every builder handoff
# (per-batch, vibes 0.21.1), and leaves the review rounds to the audit.
# Gate: copy per-batch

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
# shellcheck source=scripts/lib/checkout-times.sh
source "${BASH_SOURCE[0]%/*}/../lib/checkout-times.sh"
# shellcheck source=scripts/lib/kind-map.bash
source "${BASH_SOURCE[0]%/*}/../lib/kind-map.bash"
# shellcheck source=scripts/lib/heavy-turn.sh
source "${BASH_SOURCE[0]%/*}/../lib/heavy-turn.sh"

# The gate's parts, one file each: its helpers in lib/, then each phase's
# checks in the folder of their phase, in the order they run.
# shellcheck source=scripts/on-commit/lib/settings.bash
source "${BASH_SOURCE[0]%/*}/lib/settings.bash"
# shellcheck source=scripts/on-commit/lib/changes.bash
source "${BASH_SOURCE[0]%/*}/lib/changes.bash"
# shellcheck source=scripts/on-commit/lib/modes.bash
source "${BASH_SOURCE[0]%/*}/lib/modes.bash"
# shellcheck source=scripts/on-commit/lib/run.bash
source "${BASH_SOURCE[0]%/*}/lib/run.bash"
# shellcheck source=scripts/on-commit/lib/sources.bash
source "${BASH_SOURCE[0]%/*}/lib/sources.bash"
# shellcheck source=scripts/on-commit/1-rules/breaches-git-apply.bash
source "${BASH_SOURCE[0]%/*}/1-rules/breaches-git-apply.bash"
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
# shellcheck source=scripts/on-commit/3-lint/cxx-clang-tidy-late.bash
source "${BASH_SOURCE[0]%/*}/3-lint/cxx-clang-tidy-late.bash"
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
# shellcheck source=scripts/on-commit/4-compile/fuzz-programs-make.bash
source "${BASH_SOURCE[0]%/*}/4-compile/fuzz-programs-make.bash"
# shellcheck source=scripts/on-commit/4-compile/dockerfile-docker-build-check.bash
source "${BASH_SOURCE[0]%/*}/4-compile/dockerfile-docker-build-check.bash"
# shellcheck source=scripts/on-commit/4-compile/imports-nm.bash
source "${BASH_SOURCE[0]%/*}/4-compile/imports-nm.bash"
# shellcheck source=scripts/on-commit/4-compile/make-warnings.bash
source "${BASH_SOURCE[0]%/*}/4-compile/make-warnings.bash"
# shellcheck source=scripts/on-commit/5-test/test-data-reads-make.bash
source "${BASH_SOURCE[0]%/*}/5-test/test-data-reads-make.bash"
# shellcheck source=scripts/on-commit/5-test/unit-tests-make.bash
source "${BASH_SOURCE[0]%/*}/5-test/unit-tests-make.bash"

# ── The rules ────────────────────────────────────────────────────────────
# The boundary rules, which files may name, include or call what, and the
# rules over the bundles as a whole: their ids, the headers the init's core
# may include, and how large the display's helpers may grow. Each is a host
# check, of scripts/on-commit/1-rules/lib/check-lines.sh for the boundary
# rules, over the files it governs, proved by a breach in scripts/breaches/.
# They stay in this file, unlike the other checks: vibes' rules-bite reads a
# change to the gate's own file check by check, and proves again only the
# breaches of the rules it changes, while a change to any other file of the
# gate proves every breach again.

# Fails when a file outside a reader's own file names a function of the
# reader that isn't one of its entry points, or, for the Makefile reader, when
# a script but scripts/on-commit/1-rules/lib/check-bundles.sh sources it (source-layout design,
# boundary rules).
reader_entry_points() {
  local entry_files=() make_files=() status=0
  mapfile -t entry_files < <(files 'scripts/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/lib/kind-map.bash')
  scripts/on-commit/1-rules/lib/check-lines.sh kind-map-entry "${entry_files[@]}" || status=1
  mapfile -t make_files < <(files 'scripts/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/lib/make-reader.bash')
  scripts/on-commit/1-rules/lib/check-lines.sh make-reader-entry "${make_files[@]}" || status=1
  return "${status}"
}

# The boundary rules of two-instances (its design's Boundary rules), each a
# check-lines.sh rule over the files it governs.
boundary_rules() {
  local docker_files exec_files shared_files
  local reader_files make_text_files
  local entry_files image_files name_files writer_files fuzz_run_files
  local fuzz_entry_files fuzz_core_files fuzz_check_files
  local log_entry_files cpu_files pass_files inputs_files inputs_core_files
  local comparer_files naming_paths naming_files
  mapfile -t docker_files < <(files Makefile 'scripts/*' 'docker/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'only Instance creates or starts a container or volume' \
    scripts/on-commit/1-rules/lib/check-lines.sh docker-create "${docker_files[@]}"
  host_check 'only Instance and the image builder call docker' \
    scripts/on-commit/1-rules/lib/check-lines.sh docker-call "${docker_files[@]}"
  mapfile -t exec_files < <(files Makefile 'scripts/*' 'docker/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!docker/step-sandbox/*')
  host_check 'only Instance execs into a container' \
    scripts/on-commit/1-rules/lib/check-lines.sh docker-exec "${exec_files[@]}"
  mapfile -t shared_files < <(files 'scripts/lib/instance/internal/*')
  host_check 'a shared exec runs the sandbox' \
    scripts/on-commit/1-rules/lib/check-lines.sh shared-drop "${shared_files[@]}"
  mapfile -t entry_files < <(files Makefile 'scripts/*' 'docker/*' 'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*' \
    ':!scripts/lib/instance/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!scripts/on-commit/gate.bash') # The rules name Instance's folders.
  host_check 'only instance.bash and scripts/instance enter Instance' \
    scripts/on-commit/1-rules/lib/check-lines.sh instance-entry "${entry_files[@]}"
  mapfile -t image_files < <(files Makefile Dockerfile 'scripts/*' 'docker/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'only the image builder exports a root filesystem' \
    scripts/on-commit/1-rules/lib/check-lines.sh rootfs-export "${image_files[@]}"
  host_check 'only the capabilities and the sandbox grant the mount capability' \
    scripts/on-commit/1-rules/lib/check-lines.sh sandbox-privilege "${image_files[@]}"
  mapfile -t writer_files < <(files Makefile 'scripts/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'only Instance lets a command write the seeds' \
    scripts/on-commit/1-rules/lib/check-lines.sh store-writer "${writer_files[@]}"
  mapfile -t fuzz_run_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'only the fuzz runner runs, replays or merges a fuzz corpus' \
    scripts/on-commit/1-rules/lib/check-lines.sh fuzz-run "${fuzz_run_files[@]}"
  # This file spells the runner's paths to find them.
  mapfile -t fuzz_entry_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/gate.bash' \
    ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'only the fuzz runner package is its entry point' \
    scripts/on-commit/1-rules/lib/check-lines.sh fuzz-entry "${fuzz_entry_files[@]}"
  mapfile -t fuzz_core_files < <(files 'tools/fuzz*/core.py')
  host_check 'the fuzz runner core imports only pure modules' \
    scripts/on-commit/1-rules/lib/check-lines.sh fuzz-core-pure "${fuzz_core_files[@]}"
  mapfile -t fuzz_check_files < <(files 'tools/fuzz*/check.py')
  host_check 'the fuzz runner check imports only pure modules and its core' \
    scripts/on-commit/1-rules/lib/check-lines.sh fuzz-check-pure "${fuzz_check_files[@]}"
  host_check 'only the Step sandbox spells the step log' \
    scripts/on-commit/1-rules/lib/check-lines.sh step-log-file "${docker_files[@]}"
  host_check 'only the time line libraries and the Step sandbox print a time line' \
    scripts/on-commit/1-rules/lib/check-lines.sh time-line-format "${docker_files[@]}"
  # This file spells the summariser's program to find it.
  mapfile -t log_entry_files < <(files Makefile 'scripts/*' 'docker/*' \
    'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh')
  host_check 'only scripts/by-hand/show-step-log.sh runs the summariser' \
    scripts/on-commit/1-rules/lib/check-lines.sh step-log-entry "${log_entry_files[@]}"
  # gate-speed-3: only the Step sandbox writes a cgroup's CPU weight, only
  # scripts/lib/passed-full-run-record.sh spells the pass's tag, only the audit
  # and the recorder's own tests run the recorder, and its core imports only
  # pure modules. The rules' file spells the patterns.
  mapfile -t cpu_files < <(files Makefile 'scripts/*' 'docker/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!docker/step-sandbox/*')
  host_check 'only the Step sandbox writes a cgroup CPU weight' \
    scripts/on-commit/1-rules/lib/check-lines.sh cpu-weight "${cpu_files[@]}"
  mapfile -t pass_files < <(files Makefile 'scripts/*' 'tools/*' \
    ':!tools/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!scripts/lib/passed-full-run-record.sh')
  host_check 'only passed-full-run-record.sh spells the full-run pass tag' \
    scripts/on-commit/1-rules/lib/check-lines.sh pass-tag "${pass_files[@]}"
  mapfile -t inputs_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!tools/inputtrace/*' ':!scripts/on-audit/mutation/steps-and-settings.sh' \
    ':!scripts/on-commit/gate.bash' \
    ':!scripts/on-commit/3-lint/cxx-clang-tidy.bash' \
    ':!tools/inputtrace/tests/*')
  host_check 'only the audit and the recorder run the inputs recorder' \
    scripts/on-commit/1-rules/lib/check-lines.sh inputs-entry "${inputs_files[@]}"
  mapfile -t inputs_core_files < <(files 'tools/inputtrace/inputs.py')
  host_check 'the inputs recorder core imports only pure modules' \
    scripts/on-commit/1-rules/lib/check-lines.sh inputs-core-pure "${inputs_core_files[@]}"
  mapfile -t inputs_leaf_files < <(files 'tools/inputtrace/*' ':!tools/inputtrace/tests/*')
  host_check 'the inputs recorder never names the store' \
    scripts/on-commit/1-rules/lib/check-lines.sh inputs-leaf "${inputs_leaf_files[@]}"
  # mutation-scope: only scripts/on-audit/mutation/steps-and-settings.sh
  # assigns the check's settings and step scripts, and only scripts/on-audit/audit.bash
  # sources it. This file spells the file's name to find it.
  mapfile -t steps_home_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!scripts/on-audit/mutation/steps-and-settings.sh')
  host_check 'only scripts/on-audit/mutation/steps-and-settings.sh sets the mutation settings' \
    scripts/on-commit/1-rules/lib/check-lines.sh mutation-steps-home "${steps_home_files[@]}"
  mapfile -t steps_entry_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/gate.bash')
  host_check 'only the audit sources scripts/on-audit/mutation/steps-and-settings.sh' \
    scripts/on-commit/1-rules/lib/check-lines.sh mutation-steps-entry "${steps_entry_files[@]}"
  # Only scripts/on-commit/gate.bash and scripts/on-audit/audit.bash source passed-full-run-record.sh
  # (gate-speed-3 R18); every native prefix the Makefile sets lies inside the
  # checkout (gate-speed-3 R30). This file spells the name to find it.
  mapfile -t pass_source_files < <(files Makefile 'scripts/*' 'tools/*' \
    'tests/*' 'src/*/*/tests/*' 'docker/*' ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!scripts/on-commit/gate.bash' ':!scripts/on-audit/audit.bash')
  host_check 'only scripts/on-commit/gate.bash and scripts/on-audit/audit.bash source passed-full-run-record.sh' \
    scripts/on-commit/1-rules/lib/check-lines.sh pass-library-entry "${pass_source_files[@]}"
  host_check 'every native prefix the Makefile sets lies inside the checkout' \
    scripts/on-commit/1-rules/lib/check-lines.sh native-prefix-in-checkout Makefile
  # mutation-scope: the scope tool's core imports only pure modules, and
  # outside the tool and its tests only its package is named. This file
  # spells the tool's path to find it.
  mapfile -t scope_core_files < <(files 'tools/mutationscope/scope.py')
  host_check 'the scope tool core imports only pure modules' \
    scripts/on-commit/1-rules/lib/check-lines.sh scope-core-pure "${scope_core_files[@]}"
  mapfile -t scope_entry_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/gate.bash' \
    ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'only the scope tool package is its entry point' \
    scripts/on-commit/1-rules/lib/check-lines.sh scope-entry "${scope_entry_files[@]}"
  # mutation-scope-narrow: only the audit runs the description file (the scope
  # tool and its tests name its path). This file spells the name.
  mapfile -t describe_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/gate.bash' \
    ':!scripts/on-audit/mutation/describe-test-programs.mk' ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' \
    ':!*.pam')
  host_check 'only the audit runs scripts/on-audit/mutation/describe-test-programs.mk' \
    scripts/on-commit/1-rules/lib/check-lines.sh mutation-describe-entry "${describe_files[@]}"
  # smoke-speed: only scripts/on-audit/boot-smoke/compare-screendumps.sh runs a
  # compare step and names its own functions. This file spells them to find
  # them.
  mapfile -t comparer_files < <(files 'scripts/on-audit/boot-smoke*')
  host_check 'only compare-screendumps.sh runs a compare step' \
    scripts/on-commit/1-rules/lib/check-lines.sh compare-step "${comparer_files[@]}"
  host_check 'only compare-screendumps.sh names its private functions' \
    scripts/on-commit/1-rules/lib/check-lines.sh comparer-entry "${comparer_files[@]}"
  host_check 'only scan-kernel-log.sh reads the kernel log in a guest line' \
    scripts/on-commit/1-rules/lib/check-lines.sh kmsg-scan "${comparer_files[@]}"
  # source-layout: only the three kind map readers open the map, and outside
  # each reader's file only its entry points are named; the Makefile and the
  # fragments spell no bundle folder, and no glob of theirs reaches tests. The
  # rules' own file and the breaches spell the names to find them.
  mapfile -t reader_files < <(files Makefile 'src/*.mk' 'scripts/*' 'tools/*' \
    ':!tools/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!scripts/lib/kind-map.bash' ':!tools/mutationscope/cli.py')
  host_check 'only the readers open the kind map' \
    scripts/on-commit/1-rules/lib/check-lines.sh kind-map-reader "${reader_files[@]}"
  host_check 'readers used through their entry points' reader_entry_points
  mapfile -t make_text_files < <(files Makefile 'src/*.mk')
  host_check 'makefile spells no bundle folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh bundle-folder "${make_text_files[@]}"
  host_check 'source globs leave out tests' \
    scripts/on-commit/1-rules/lib/check-lines.sh bundle-glob "${make_text_files[@]}"
  host_check 'make filter patterns hold one percent sign' \
    scripts/on-commit/1-rules/lib/check-lines.sh make-filter-pattern "${make_text_files[@]}"
  mapfile -t name_files < <(files Makefile Dockerfile 'scripts/*' 'docker/*' \
    'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'only docker-names.sh spells the project name' \
    scripts/on-commit/1-rules/lib/check-lines.sh docker-name "${name_files[@]}"
  mapfile -t name_files < <(files Makefile Dockerfile README.md 'scripts/*' 'docker/*' \
    'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*' ':!scripts/breaches/*' \
    ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'no file spells the old names' \
    scripts/on-commit/1-rules/lib/check-lines.sh old-names "${name_files[@]}"
  # source-layout R24: no tracked path outside vendor/ and no line of our code
  # files says the two words our programs are named without. The rules' own
  # file and the breaches hold the words to find them; Markdown is left to the
  # people who write it.
  mapfile -t naming_paths < <(files ':!vendor/*')
  mapfile -t naming_files < <(files 'src/*' 'tests/*' 'tools/*' 'scripts/*' \
    'docker/*' 'config/*' Makefile Dockerfile pyproject.toml gcovr.cfg '.*' \
    ':!*.md' ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' \
    ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'service naming' service_naming "${naming_paths[@]}" -- \
    "${naming_files[@]}"
  # A header moved by a command skips the write-time check, and a test still
  # including its old path was found minutes into c++ lint (2026-12-27).
  host_check 'no include names a moved or deleted header' \
    scripts/on-commit/1-rules/lib/check-stale-includes.sh
}

# Runs both rules of the service naming check, the paths before the `--` and
# the files after it, and fails when either prints a match.
service_naming() {
  local -a paths=()
  while (($# > 0)) && [[ "$1" != -- ]]; do
    paths+=("$1")
    shift
  done
  shift
  local status=0
  scripts/on-commit/1-rules/lib/check-lines.sh service-path "${paths[@]}" || status=1
  scripts/on-commit/1-rules/lib/check-lines.sh service-line "$@" || status=1
  return "${status}"
}

# Checks the rules over the whole tree, each a host check: the bundles' ids,
# kinds and links, the helpers' sizes, and every boundary rule, each over
# the files it governs. They run in the background, RULE_JOBS at a time,
# beside the checks after them.
check_rules() {
  local core_files make_files block_files edge_files get_files sandbox_files
  local sandbox_core_files arch_files cxx_core_files cxx_edge_files
  local udev_core_files udev_edge_files udev_upper_files udev_device_files
  local udev_files gui_core_files kdl_files shared_files display_files
  local helper_core_files device_files process_files common_files render_files
  local render_dependants text_dependants devices_dependants sys_dependants
  local display_top_files program_core_files drawing_files worker_files
  local worker_edit_files core_menu_files
  local client_files protocol_files sandbox_files_of_display config_core_files
  local config_file_files config_service_core_files config_client_files
  local config_service_files config_registry_files config_lib_folders
  local config_header config_top_files kit_files scene_files unicode_files
  local toolkit_public_files toolkit_layer_files toolkit_files app_files
  local foreign_files display_config_files files_config_files demo_files
  local desktop_files files_app_files text_editor_files system_settings_files
  local spreadsheet_files cleanup_files manifest_files vendor_name_files
  local toolkit_below_files unique_fd_files card_layout_files
  local key_files pinned_core_files pinned_outside_files config_open_files
  local pinned_header pinned_client_files pinned_probe_files
  local pinned_service_files pinned_top_files pinned_chooser_files
  local fo_files fc_files fo_core_files fc_core_files fc_views_files
  local fo_public_files fc_public_files fo_kdl_files memory_public_files
  local undo_files undo_core_files undo_public_files
  local af_files af_core_files af_public_files af_sys_files
  local worker_core_files toolkit_input_files color_files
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
  mapfile -t worker_edit_files < <(source_files "${WORKER_DIR}/*" \
    "${DISPLAY_DIR}/tests/display-worker/*")
  mapfile -t core_menu_files < <(source_files "${DISPLAY_CORE_DIR}/*" \
    "${DISPLAY_DIR}/tests/display-core/*")
  mapfile -t worker_core_files < <(source_files "${WORKER_DIR}/core/*")
  mapfile -t client_files < <(source_files "${CLIENT_DIR}/*")
  mapfile -t program_core_files < <(source_files "${DISPLAY_CORE_DIR}/core/*" \
    "${WORKER_DIR}/core/*" "${CLIENT_DIR}/core/*")
  mapfile -t render_files < <(source_files "${DISPLAY_DIR}/render/*" \
    "${DISPLAY_CORE_DIR}/render/*")
  # Filled here, as the config bundle's other layers are filled below, so
  # cxx_core_files holds its core (it was empty here until 2026-12-27).
  mapfile -t config_core_files < <(source_files "${CONFIG_DIR}/core/*")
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
  # same rule as they are (R59). Its core is filled above.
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
  mapfile -t config_header < <(source_files "${CONFIG_DIR}/config.h" \
    "${CONFIG_DIR}/config_watch.h")
  mapfile -t config_top_files < <(source_files "${CONFIG_DIR}/service/main.cc" \
    "${CONFIG_DIR}/probe/main.cc")
  mapfile -t kit_files < <(source_files "${KIT_DIR}/*")
  # The pinned-places bundle's pure layers, and every C and C++ file outside
  # it (pinned-folders R42), and the files outside the config bundle that open
  # its library, which may name only their own bundle's app id (R50).
  mapfile -t pinned_core_files < <(source_files "${PINNED_DIR}/core/*" \
    "${PINNED_DIR}/service/core/*" "${PINNED_DIR}/probe/core/*")
  mapfile -t pinned_outside_files < <(files 'src/*.c' 'src/*.cc' 'src/*.h' \
    ":(exclude)${PINNED_DIR}/*")
  # Its public header, the library's edge, the probe's edge and the service.
  mapfile -t pinned_header < <(source_files "${PINNED_DIR}/pinned_places.h")
  mapfile -t pinned_client_files < <(source_files "${PINNED_DIR}/sys/*")
  mapfile -t pinned_chooser_files < <(source_files "${PINNED_DIR}/file_chooser/*")
  mapfile -t pinned_probe_files < <(source_files "${PINNED_DIR}/probe/sys/*" \
    "${PINNED_DIR}/probe/main.cc")
  mapfile -t pinned_service_files < <(source_files "${PINNED_DIR}/service/*")
  mapfile -t pinned_top_files < <(source_files "${PINNED_DIR}/service/main.cc" \
    "${PINNED_DIR}/probe/main.cc")
  mapfile -t config_open_files < <(list_config_open_files)
  # The scene rules, the files that may include the Unicode libraries'
  # headers (every file but the display's Unicode edge), and the toolkit's and
  # the demo's folders.
  mapfile -t scene_files < <(source_files "${DISPLAY_DIR}/scene/*")
  mapfile -t unicode_files < <(
    source_files 'src/*' ":(exclude)${DISPLAY_DIR}/text/unicode.cc"
    files 'tests/*' 'tools/*/tests/*' 'src/*/*/tests/*'
  )
  mapfile -t toolkit_public_files < <(source_files "${TOOLKIT_DIR}/include/*")
  mapfile -t toolkit_layer_files < <(source_files "${TOOLKIT_DIR}/core/*" \
    "${TOOLKIT_DIR}/api/*" "${TOOLKIT_DIR}/sys/*")
  mapfile -t toolkit_input_files < <(source_files "${TOOLKIT_DIR}/core/*" \
    "${TOOLKIT_DIR}/api/*")
  mapfile -t toolkit_files < <(source_files "${TOOLKIT_DIR}/*")
  mapfile -t demo_files < <(source_files "${DEMO_DIR}/*")
  mapfile -t desktop_files < <(source_files "${DESKTOP_DIR}/*")
  mapfile -t files_app_files < <(source_files "${FILES_DIR}/*")
  mapfile -t text_editor_files < <(source_files "${TEXT_EDITOR_DIR}/*")
  mapfile -t system_settings_files < <(source_files "${SYSTEM_SETTINGS_DIR}/*")
  mapfile -t spreadsheet_files < <(source_files "${SPREADSHEET_DIR}/*")
  # Every source of every app, chosen by folder so a new app is held, the
  # desktop and the file-chooser library: none names card.padding (adoption
  # R10). The display service stays out: its theme defines the role.
  mapfile -t card_layout_files < <(source_files 'src/applications/*' \
    "${DESKTOP_DIR}/*" "${FILE_CHOOSER_DIR}/*")
  # The sources and tests of Files, Text Editor, Spreadsheet and the demo,
  # which only the config edges and the loop watch helper's users may let name
  # the config library, and only the record edge and its test the KDL parser
  # (files-app R33, adoption R3).
  files_config_files=("${files_app_files[@]}" "${text_editor_files[@]}"
    "${spreadsheet_files[@]}" "${demo_files[@]}")
  mapfile -t -O "${#files_config_files[@]}" files_config_files < <(
    files "${FILES_DIR}/tests/*.cc" "${FILES_DIR}/tests/*.h" \
      "${TEXT_EDITOR_DIR}/tests/*.cc" "${TEXT_EDITOR_DIR}/tests/*.h" \
      "${SPREADSHEET_DIR}/tests/*.cc" "${SPREADSHEET_DIR}/tests/*.h" \
      "${DEMO_DIR}/tests/*.cc" "${DEMO_DIR}/tests/*.h"
  )
  # The two file libraries (file-libraries design, Boundary rules): every
  # source, each pure layer, the views and the entry-point headers, by
  # library.
  mapfile -t fo_files < <(source_files "${FILE_OPERATIONS_DIR}/*.cc" \
    "${FILE_OPERATIONS_DIR}/*.h")
  mapfile -t fc_files < <(source_files "${FILE_CHOOSER_DIR}/*.cc" \
    "${FILE_CHOOSER_DIR}/*.h")
  mapfile -t fo_core_files < <(source_files "${FILE_OPERATIONS_DIR}/core/*")
  mapfile -t fc_core_files < <(source_files "${FILE_CHOOSER_DIR}/core/*")
  mapfile -t fc_views_files < <(source_files "${FILE_CHOOSER_DIR}/views/*")
  mapfile -t fo_public_files < <(source_files \
    "${FILE_OPERATIONS_DIR}/include/*")
  mapfile -t fc_public_files < <(source_files "${FILE_CHOOSER_DIR}/include/*")
  mapfile -t memory_public_files < <(source_files "${MEMORY_DIR}/include/*")
  # The undo library (app-framework R1): every source, its pure core and its
  # entry headers.
  mapfile -t undo_files < <(source_files "${UNDO_DIR}/*.cc" "${UNDO_DIR}/*.h")
  mapfile -t undo_core_files < <(source_files "${UNDO_DIR}/core/*")
  mapfile -t undo_public_files < <(source_files "${UNDO_DIR}/include/*")
  # The app framework (app-framework R7): the same, over its core, its edge
  # and its entry headers.
  mapfile -t af_files < <(source_files "${APP_FRAMEWORK_DIR}/*.cc" \
    "${APP_FRAMEWORK_DIR}/*.h")
  mapfile -t af_core_files < <(source_files "${APP_FRAMEWORK_DIR}/core/*")
  mapfile -t af_sys_files < <(source_files "${APP_FRAMEWORK_DIR}/sys/*")
  mapfile -t af_public_files < <(source_files "${APP_FRAMEWORK_DIR}/include/*")
  mapfile -t fo_kdl_files < <(files "${FILE_OPERATIONS_DIR}/*.cc" \
    "${FILE_OPERATIONS_DIR}/*.h")
  foreign_files=("${toolkit_files[@]}" "${demo_files[@]}"
    "${desktop_files[@]}" "${files_app_files[@]}" "${text_editor_files[@]}"
    "${system_settings_files[@]}" "${spreadsheet_files[@]}"
    "${fo_files[@]}" "${fc_files[@]}" "${undo_files[@]}" "${af_files[@]}")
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
    "${config_top_files[@]}" "${pinned_top_files[@]}" "${foreign_files[@]}"
    "${fo_files[@]}" "${fc_files[@]}" "${undo_files[@]}")
  mapfile -t udev_files < <(source_files "${UDEV_DIR}/*")
  # What sits below the toolkit (the display, the service kit, libudev and
  # src/internal/), and every file that may hold a descriptor's owner (sources
  # and tests of src/): toolkit-parts design, Boundary rules.
  mapfile -t toolkit_below_files < <(source_files "${DISPLAY_DIR}/*" \
    "${KIT_DIR}/*" "${UDEV_DIR}/*" "${MEMORY_DIR}/*" "${UNDO_DIR}/*" \
    'src/internal/*')
  mapfile -t unique_fd_files < <(files 'src/*.h' 'src/*.cc' 'src/*.c')
  mapfile -t make_files < <(source_files Makefile scripts/during-make/disk-build-gpt-image.sh 'src/*/*/build.mk')
  # A library's manifest holds its library node, which the app check refuses
  # (source-layout R30).
  mapfile -t manifest_files < <(source_files 'src/*/*/manifest.kdl' \
    ':!src/libraries/*')
  mapfile -t get_files < <(files 'vendor/*/*/get.sh')
  mapfile -t edge_files < <(source_files "${INIT_DIR}/sys/process.c" \
    "${INIT_DIR}/sys/events.c" \
    "${INIT_DIR}/sys/console.c")
  host_check 'bundle ids' bundle_ids
  host_check 'app manifests' scripts/on-commit/1-rules/lib/check-app-manifests.sh "${manifest_files[@]}"
  host_check 'bundle kinds' scripts/on-commit/1-rules/lib/check-bundles.sh kinds
  host_check 'tests not in image' scripts/on-commit/1-rules/lib/check-bundles.sh tests-in-image
  host_check 'library visibility' scripts/on-commit/1-rules/lib/check-bundles.sh visibility
  host_check 'app links' scripts/on-commit/1-rules/lib/check-bundles.sh app-links
  host_check 'bundle links' scripts/on-commit/1-rules/lib/check-bundles.sh links
  host_check 'no bundle reaches into another app folder' \
    scripts/on-commit/1-rules/lib/check-bundles.sh app-reach
  host_check 'each library is reached through its entry points' \
    scripts/on-commit/1-rules/lib/check-bundles.sh library-reach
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
  host_check 'the worker and its tests include no text editor' \
    scripts/on-commit/1-rules/lib/check-lines.sh worker-no-editing "${worker_edit_files[@]}"
  host_check 'the display core and its tests hold no menu' \
    scripts/on-commit/1-rules/lib/check-lines.sh core-no-menus "${core_menu_files[@]}"
  host_check 'test client includes stay in its folder' \
    scripts/on-commit/1-rules/lib/check-lines.sh client-escape "${client_files[@]}"
  protocol_files=("${device_files[@]}" "${process_files[@]}"
    "${common_files[@]}" "${display_files[@]}" "${worker_files[@]}"
    "${client_files[@]}" "${toolkit_files[@]}" "${desktop_files[@]}"
    "${files_app_files[@]}" "${text_editor_files[@]}"
    "${system_settings_files[@]}" "${spreadsheet_files[@]}"
    "${fo_files[@]}" "${fc_files[@]}" "${undo_files[@]}" "${af_files[@]}")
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
    scripts/on-commit/1-rules/lib/check-lines.sh kit-escape "${kit_files[@]}" \
    "${af_sys_files[@]}"
  host_check 'scene rules include standard headers and the app interface only' \
    scripts/on-commit/1-rules/lib/check-lines.sh scene-include "${scene_files[@]}"
  host_check 'only the display'"'"'s Unicode edge includes the Unicode libraries' \
    scripts/on-commit/1-rules/lib/check-lines.sh unicode-include "${unicode_files[@]}"
  host_check 'toolkit public headers are self-contained' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-public-include "${toolkit_public_files[@]}"
  host_check 'the worker has the thirteen node kinds and no other' \
    scripts/on-commit/1-rules/lib/check-lines.sh node-kinds \
    "${DISPLAY_DIR}/protocol/app.kdl"
  local no_slider_files
  mapfile -t no_slider_files < <(source_files "${DISPLAY_DIR}/protocol/*")
  no_slider_files+=("${worker_files[@]}" "${scene_files[@]}")
  host_check 'the worker, wire and scene rules name no slider' \
    scripts/on-commit/1-rules/lib/check-lines.sh worker-no-slider "${no_slider_files[@]}"
  host_check 'the box pointer message carries no seen or value' \
    scripts/on-commit/1-rules/lib/check-lines.sh box-pointer-no-seen \
    "${DISPLAY_DIR}/protocol/app.kdl"
  host_check 'the slider model stays in its home' \
    scripts/on-commit/1-rules/lib/check-lines.sh slider-value-home "${toolkit_files[@]}"
  host_check 'the box press stays in its home' \
    scripts/on-commit/1-rules/lib/check-lines.sh worker-box-press-home "${worker_files[@]}"
  host_check 'the box presses stay in their home' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-box-presses-home "${toolkit_files[@]}"
  host_check 'toolkit layers include only what their layer allows' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-escape "${toolkit_layer_files[@]}"
  host_check 'the apps use only the public toolkit API' \
    scripts/on-commit/1-rules/lib/check-lines.sh app-include "${app_files[@]}"
  host_check 'nothing below the toolkit names the toolkit' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-below "${toolkit_below_files[@]}"
  host_check 'one owned descriptor below the toolkit' \
    scripts/on-commit/1-rules/lib/check-lines.sh unique-fd-copies "${unique_fd_files[@]}"
  host_check 'no app copies the card layout' \
    scripts/on-commit/1-rules/lib/check-lines.sh card-layout-copies \
    "${card_layout_files[@]}"
  host_check 'no app tracks the modifier keys' \
    scripts/on-commit/1-rules/lib/check-lines.sh app-modifiers "${app_files[@]}"
  # The files whose colors come from the theme alone.
  color_files=("${drawing_files[@]}" "${display_files[@]}"
    "${worker_files[@]}" "${toolkit_files[@]}" "${demo_files[@]}"
    "${desktop_files[@]}" "${files_app_files[@]}" "${text_editor_files[@]}"
    "${system_settings_files[@]}" "${spreadsheet_files[@]}")
  host_check 'the focus color comes from the theme alone' \
    scripts/on-commit/1-rules/lib/check-lines.sh focus-color "${color_files[@]}"
  host_check 'one disabled color comes from the theme alone' \
    scripts/on-commit/1-rules/lib/check-lines.sh disabled-color \
    "${color_files[@]}"
  host_check 'only the scene tree reads a node'"'"'s own enabled setting' \
    scripts/on-commit/1-rules/lib/check-lines.sh own-enabled "${worker_core_files[@]}"
  host_check 'only the toolkit'"'"'s node state reads a node'"'"'s own enabled setting' \
    scripts/on-commit/1-rules/lib/check-lines.sh toolkit-own-enabled \
    "${toolkit_input_files[@]}"
  host_check 'one frame predicate in the display core' \
    scripts/on-commit/1-rules/lib/check-lines.sh window-kind-frame "${display_files[@]}"
  host_check 'the cross tests are built in one place' \
    scripts/on-commit/1-rules/lib/check-lines.sh cross-tests Makefile
  host_check 'only the config edges name the config library' \
    scripts/on-commit/1-rules/lib/check-lines.sh files-config-include "${files_config_files[@]}"
  host_check 'only the trash record edge names the KDL parser' \
    scripts/on-commit/1-rules/lib/check-lines.sh files-kdl-include "${files_config_files[@]}" \
    "${fo_kdl_files[@]}"
  host_check 'the file-operations library names no toolkit header' \
    scripts/on-commit/1-rules/lib/check-lines.sh file-operations-no-toolkit "${fo_files[@]}"
  host_check 'the file-chooser library names no config or pinned-places header' \
    scripts/on-commit/1-rules/lib/check-lines.sh file-chooser-no-services "${fc_files[@]}"
  host_check 'the libraries pure cores include standard and pure headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh library-core-include \
    "${fo_core_files[@]}" "${fc_core_files[@]}" "${undo_core_files[@]}" \
    "${af_core_files[@]}"
  host_check 'the file-chooser views include the toolkit API and entry points only' \
    scripts/on-commit/1-rules/lib/check-lines.sh file-chooser-views-include "${fc_views_files[@]}"
  host_check 'the libraries entry points are self-contained' \
    scripts/on-commit/1-rules/lib/check-lines.sh library-public-include \
    "${fo_public_files[@]}" "${fc_public_files[@]}" "${memory_public_files[@]}" \
    "${undo_public_files[@]}" "${af_public_files[@]}"
  host_check 'pinned-places pure layers include standard and own headers only' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-core-include \
    "${pinned_core_files[@]}"
  host_check 'the pinned-places public header names the vocabulary only' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-public-include \
    "${pinned_header[@]}"
  host_check 'the pinned-places client library stays on its side' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-client-escape \
    "${pinned_client_files[@]}"
  host_check 'the pinned-places file-chooser adapter includes only its own and the front door' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-chooser-include \
    "${pinned_chooser_files[@]}"
  host_check 'the pinned-places probe uses only the front door' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-probe-include \
    "${pinned_probe_files[@]}"
  host_check 'the pinned-places service never sees the client edges' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-service-escape \
    "${pinned_service_files[@]}"
  host_check 'nothing outside the pinned-places bundle names it by path' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-reach \
    "${pinned_outside_files[@]}"
  host_check 'no app names the pinned-places library header' \
    scripts/on-commit/1-rules/lib/check-lines.sh pinned-places-include \
    "${files_config_files[@]}"
  host_check 'a config open names its own bundle'"'"'s app id' \
    scripts/on-commit/1-rules/lib/check-lines.sh config-app-id "${config_open_files[@]}"
  host_check 'the toolkit and the apps include no Wayland, X11 or xcb header' \
    scripts/on-commit/1-rules/lib/check-lines.sh no-foreign-display "${foreign_files[@]}"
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
}

# Fails when a helper's sources hold more than HELPER_MAX_LINES lines of code,
# counted by scripts/lib/count-code-lines.sh, naming the helper, its count and
# its limit. $1 is `device` or `process`.
helper_size() {
  local kind="$1" sources lines unit
  local excludes=()
  for unit in transport sealed; do
    excludes+=(":(exclude)${DISPLAY_DIR}/shared/${unit}.h"
      ":(exclude)${DISPLAY_DIR}/shared/${unit}.cc")
  done
  mapfile -t sources < <(files "${DISPLAY_DIR}/${kind}-helper/*" \
    "${COMMON_DIR}/*" "${DISPLAY_DIR}/shared/*" "${excludes[@]}")
  lines="$(scripts/lib/count-code-lines.sh "${sources[@]}")"
  if ((lines > HELPER_MAX_LINES)); then
    printf 'the %s helper is %d lines of code, over %d\n' "${kind}" \
      "${lines}" "${HELPER_MAX_LINES}"
    return 1
  fi
}

# Checks both helpers' sizes, the process helper's even when the device
# helper's fails.
helper_sizes() {
  local status=0
  helper_size device || status=1
  helper_size process || status=1
  return "${status}"
}

# R2, source-layout R15: fails when a directory directly under a kind's
# folder or under src/internal/ isn't named by a bundle id, which is two or
# more reverse-domain labels.
bundle_ids() {
  local dir bad=()
  while read -r dir; do
    [[ "${dir##*/}" =~ ^${BUNDLE_LABEL}(\.${BUNDLE_LABEL})+$ ]] || bad+=("${dir}")
  done < <(files 'src/*/*/*' | cut -d/ -f2,3 | sort -u)
  if ((${#bad[@]} > 0)); then
    printf 'src/%s is not a bundle id\n' "${bad[@]}"
    return 1
  fi
}

# Prints the C and C++ files outside the config bundle that include config.h
# or name solibre::config, a use of the library by an alias or an included
# header too: the files config-app-id reads (pinned-folders R50).
list_config_open_files() {
  local all
  mapfile -t all < <(files 'src/*.c' 'src/*.cc' 'src/*.h' \
    ":(exclude)${CONFIG_DIR}/*")
  ((${#all[@]} > 0)) || return 0
  printf '%s\0' "${all[@]}" | xargs -0 grep -lE \
    -e 'include[[:space:]]+[<"]([^>"]*/)?config\.h[>"]' \
    -e 'solibre::config' -- || true
}

# Fails when a core file includes anything but a C standard header or
# another core header.
core_includes() {
  (($# > 0)) || return 0
  local offending
  offending="$(grep -nHE '^[[:space:]]*#[[:space:]]*include' "$@" \
    | grep -vE "${CORE_INCLUDES}" || true)"
  if [[ -n "${offending}" ]]; then
    printf '%s\n' "${offending}"
    return 1
  fi
}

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
# The bundle checks read the Makefile once between them, and once for every
# run while the Makefile and the files it reads stay the same: the first
# saves what the reader read in the checkout's build folder, keyed by them,
# and the others restore it (source-layout Q3).
MAKE_READER_CACHE="${VIBES_GATE_CHECKOUT:-$(git rev-parse --show-toplevel)}"
export MAKE_READER_CACHE+=/build/make-reader

# Each helper's limit on lines of code, over its own sources, the code both
# helpers share and the facts they share with the core, less the shared message
# transport and sealed memory (seat-helper-split Q3). Code the helpers share is
# counted in both. Q3's 2,000 rose to 2,050 when designated initializers named
# every member they set, which added lines but no logic (record 0042).
readonly HELPER_MAX_LINES=2050

# Runs the checks that take seconds: what `--only quick` runs (QUICK_CHECKS
# and the boundary rules, which run as host checks), and the other checks of
# a few seconds that build nothing, such as the secrets scan and the risky
# functions. They come first so that a commit that fails one is refused in
# about a minute, not after the compiles, C++ lint and the tests (W98).
run_fast_checks() {
  check_breaches_apply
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
  check_c_risky_functions "${c_files[@]}"
  check_cxx_format "${cxx_files[@]}"
  check_cxx_risky_functions "${cxx_files[@]}"
  check_api_docs "${docs_files[@]}"
  check_late_lint
  check_refused_lint
  check_unlinted_lint
  check_yaml_lint "${yaml_files[@]}"
  check_opengrep
  check_python_format "${py_files[@]}"
  check_python_lint "${py_files[@]}"
  check_toml_format "${toml_files[@]}"
  check_toml_lint "${toml_files[@]}"
  check_rules
  check_step_imports
  check_sandbox_imports
}

# Runs the checks that compile, analyze whole programs or run the tests,
# minutes each: only once every fast check has passed.
#
# In a run of every check (--all), the audit's or check-all's, each gives
# waiting commit gates a turn first (gate_turn, heavy-turns R6).
#
# The checks of seconds come first, so a finding of theirs refuses the commit
# before C++ lint and the builds start: cppcheck once failed 1,155 s into a
# run, after 11 s of its own work (2026-12-27). In a run of every check, the
# fuzz builds then build beside C++ lint; a commit's run leaves them to the
# audit.
run_slow_checks() {
  next_slow_check || return 0
  check_c_compile "${c_files[@]}"
  next_slow_check || return 0
  check_c_static_analysis "${c_files[@]}"
  next_slow_check || return 0
  check_cxx_static_analysis "${cxx_host_files[@]}"
  next_slow_check || return 0
  check_config_compile_fail
  next_slow_check || return 0
  check_test_data_reads
  next_slow_check || return 0
  check_python_types "${py_files[@]}"
  next_slow_check || return 0
  check_cxx_lint "${cxx_host_files[@]}"
  next_slow_check || return 0
  check_fuzz_programs
  next_slow_check || return 0
  check_unit_tests
}

# Gives waiting gates a turn (gate_turn), then fails, saying so once, when a
# commit's run has a check that failed already, in the foreground or in the
# background: the commit is refused, and the checks not yet started would
# only cost their time, the tests' minutes most of all. Checks already
# started finish, so what they built warms the next run. A run of every check
# reports every finding, and --only runs what it names.
# Globals:
#   GATE_MODE, ONLY_CHECK, BACKGROUND_DIR, failed, STOPPED_EARLY (set)
next_slow_check() {
  gate_turn
  [[ "${GATE_MODE}" == commit && -z "${ONLY_CHECK}" ]] || return 0
  [[ -n "${STOPPED_EARLY}" ]] && return 1
  local refused=(${failed[@]+"${failed[@]}"}) file name
  for file in "${BACKGROUND_DIR}"/background.*.failed; do
    [[ -e "${file}" ]] || continue
    name="${file%.failed}"
    refused+=("${background_names[${name##*.}]}")
  done
  ((${#refused[@]} > 0)) || return 0
  STOPPED_EARLY=1
  printf '%s\n' "Started no more checks: ${refused[*]} failed, so the" \
    'commit is refused. Fix them, run scripts/on-commit/gate.bash' \
    '--only quick, and commit again.'
  return 1
}

# Succeeds, saying so, when a fast check failed in a run of every check: the
# slow ones would cost their whole time for a commit the gate refuses anyway,
# so the run stops there. A run of --only runs one check, or the quick ones,
# and never stops early.
# Globals:
#   ONLY_CHECK, failed, STOPPED_EARLY (set)
fast_checks_failed() {
  [[ -z "${ONLY_CHECK}" ]] && ((${#failed[@]} > 0)) || return 1
  STOPPED_EARLY=1
  printf '%s\n' "Stopped before the compiles, C++ lint and the tests:" \
    "fast checks failed: ${failed[*]}." \
    'Fix them, run scripts/on-commit/gate.bash --only quick, which runs' \
    'most of them in seconds, and commit again.'
}

main() {
  read_mode "$@" || script_fail 'the arguments do not match the usage' 2
  cd -- "$(git rev-parse --show-toplevel)"
  git_lists_with_excludes || script_fail 'this git drops files from listings' 1
  remember_changes || script_fail 'git cannot list the change' 1
  note_quick_passed
  note_quick_start
  note_failures
  late_lint_stop_for_gate
  if docs_only; then
    DOCS_ONLY=1
    printf '%s\n' 'Only Markdown or .claude/ settings changed: the secrets scan' \
      'and the host checks run, of the line rules those over a changed file.'
  fi
  local start_tree
  start_tree="$(full_run_pass::clean_tree)"
  set_names
  # The run opens lazily, before the first step (open_run).
  # A run that looks up every C++ host source makes its clean keys its
  # checkout's whole list; a commit's, which looks up only those its change
  # reaches, adds them (shared-tidy-cache R2, lint-test-caches R28).
  TIDY_OWNER="$(tidy_owner)"

  # shellcheck disable=SC2034 # list_check_files sets them, the checks read them.
  local all_files dockerfiles c_files c_format_files yaml_files cxx_files
  # shellcheck disable=SC2034 # As above.
  local cxx_host_files py_files toml_files docs_files
  list_check_files

  run_fast_checks
  finish_background
  if fast_checks_failed; then
    keep_last_gate_view
  else
    run_slow_checks
    finish_background
    if [[ -n "${STOPPED_EARLY}" ]]; then
      keep_stopped_gate_view
    else
      gate_view_holds
    fi
  fi
  only_check_ran || script_fail "--only ran ${ONLY_CHECK}, which failed" "$?"
  step::print_slowest
  leave_full_run_pass "${start_tree}"
  record_quick_pass "${#failed[@]}"
  keep_quick_times

  if ((${#failed[@]} > 0)); then
    keep_refusal
    printf 'Failed: %s\n' "${failed[*]}" >&2
    script_fail "${#failed[@]} checks failed: ${failed[*]}"
  fi
}

# Has the failed checks' reports go to a file of this run's, in a gate copy's
# run of every check, for keep_refusal.
# Globals:
#   VIBES_GATE_CHECKOUT, VIBES_RULES_BITE (optional), ONLY_CHECK,
#   CLEANUP_DIR, STEP_FAILURE_LOG (set, exported)
note_failures() {
  [[ -n "${VIBES_GATE_CHECKOUT:-}" && -z "${ONLY_CHECK}" &&
    -z "${VIBES_RULES_BITE:-}" ]] || return 0
  export STEP_FAILURE_LOG="${CLEANUP_DIR}/failures"
  : >"${STEP_FAILURE_LOG}" || unset STEP_FAILURE_LOG
}

# Adds a refused run's failed checks, with their first lines, to the end of
# the checkout's build/gate-refusals.log, which keeps its last
# REFUSALS_KEPT_LINES lines: vibes keeps only its last six gate logs, which a
# busy vibe passes in a few hours, and with them why each commit was refused
# (W98). Never fails the run.
# Globals:
#   VIBES_GATE_CHECKOUT, STEP_FAILURE_LOG (optional), GATE_MODE, failed
keep_refusal() {
  [[ -n "${STEP_FAILURE_LOG:-}" && -f "${STEP_FAILURE_LOG}" ]] || return 0
  local log="${VIBES_GATE_CHECKOUT}/build/gate-refusals.log"
  {
    printf '== %s refused (%s, %d s, %s on %s): %s\n' \
      "$(date '+%Y-%m-%d %H:%M')" "${GATE_MODE}" "${SECONDS}" \
      "$(git -C "${VIBES_GATE_CHECKOUT}" branch --show-current)" \
      "$(git rev-parse --short HEAD)" "${failed[*]}"
    cat -- "${STEP_FAILURE_LOG}"
  } >>"${log}" 2>/dev/null || return 0
  tail -n "${REFUSALS_KEPT_LINES}" -- "${log}" >"${log}.new" \
    && mv -- "${log}.new" "${log}" || true
}

# The lines of build/gate-refusals.log kept: some fifty refusals.
readonly REFUSALS_KEPT_LINES=3000

# Adds an `--only quick` run's checks to the end of the checkout's
# build/quick-times.log, one line each, tab-separated: when it ended, the
# branch, passed or failed, the seconds, and the check, with a line for the
# whole run named "(run)". It keeps the last QUICK_TIMES_KEPT_LINES lines.
# A builder's quick run, and vibes' light gate, print only whether they
# passed, which left the time of each check unknown (2026-12-29). Never
# fails the run.
# Globals:
#   ONLY_CHECK, VIBES_RULES_BITE (optional), VIBES_GATE_CHECKOUT (optional),
#   failed, step_seconds
keep_quick_times() {
  [[ "${ONLY_CHECK}" == quick && -z "${VIBES_RULES_BITE:-}" ]] || return 0
  local checkout="${VIBES_GATE_CHECKOUT:-.}" when branch result=passed name
  local log="${checkout}/build/quick-times.log"
  when="$(date '+%Y-%m-%d %H:%M:%S')"
  branch="$(git -C "${checkout}" branch --show-current 2>/dev/null)"
  ((${#failed[@]} == 0)) || result=failed
  {
    printf '%s\t%s\t%s\t%s\t(run)\n' "${when}" "${branch}" "${result}" \
      "${SECONDS}"
    for name in "${!step_seconds[@]}"; do
      printf '%s\t%s\t%s\t%s\t%s\n' "${when}" "${branch}" "${result}" \
        "${step_seconds[${name}]}" "${name}"
    done
  } >>"${log}" 2>/dev/null || return 0
  tail -n "${QUICK_TIMES_KEPT_LINES}" -- "${log}" >"${log}.new" \
    && mv -- "${log}.new" "${log}" || true
}

# The lines of build/quick-times.log kept: some 1,200 quick runs, a vibe's
# whole run. A run writes some 100 lines, one a rule, so 15,000 lines kept
# only seven hours of the files-app vibe (2026-12-29); this many make a log
# of some 11 MB.
readonly QUICK_TIMES_KEPT_LINES=120000

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start --top "$@"
  main "$@"
fi
