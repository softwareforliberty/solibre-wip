# shellcheck shell=bash
#
# Task: checks the architecture's boundary rules, one host check each
#
# The boundary rules: which files may name, include or call what. Each
# is a host check of scripts/on-commit/1-rules/lib/check-lines.sh over the files it governs,
# proved by a breach in scripts/breaches/.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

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
    ':!scripts/on-commit/1-rules/boundary-rules-check-lines.bash') # The rules name Instance's folders.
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
  # The gate's own file spells the runner's paths to find them.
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
  # The gate's own file spells the summariser's program to find it.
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
    ':!scripts/on-commit/1-rules/boundary-rules-check-lines.bash' \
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
  # sources it. The gate's own file spells the file's name to find it.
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
    ':!scripts/on-commit/gate.bash' ':!scripts/on-audit/audit.bash' \
    ':!scripts/on-commit/1-rules/boundary-rules-check-lines.bash')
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
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/1-rules/boundary-rules-check-lines.bash' \
    ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' ':!*.pam')
  host_check 'only the scope tool package is its entry point' \
    scripts/on-commit/1-rules/lib/check-lines.sh scope-entry "${scope_entry_files[@]}"
  # mutation-scope-narrow: only the audit runs the description file (the scope
  # tool and its tests name its path). This file spells the name.
  mapfile -t describe_files < <(files Makefile 'scripts/*' 'tools/*' 'tests/*' 'src/*/*/tests/*' \
    ':!scripts/breaches/*' ':!scripts/on-commit/1-rules/lib/check-lines.sh' ':!scripts/on-commit/1-rules/boundary-rules-check-lines.bash' \
    ':!scripts/on-audit/mutation/describe-test-programs.mk' ':!*/fuzz/corpus/*' ':!*.png' ':!*.ppm' \
    ':!*.pam')
  host_check 'only the audit runs scripts/on-audit/mutation/describe-test-programs.mk' \
    scripts/on-commit/1-rules/lib/check-lines.sh mutation-describe-entry "${describe_files[@]}"
  # smoke-speed: only scripts/on-audit/boot-smoke/compare-screendumps.sh runs a
  # compare step and names its own functions. The gate's own file spells them
  # to find them.
  mapfile -t comparer_files < <(files 'scripts/smoke-*.sh' ':!scripts/breaches/*')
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
