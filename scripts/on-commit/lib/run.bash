# shellcheck shell=bash
#
# Task: runs the gate's checks as steps and keeps what they found
#
# How a check runs: in the foreground between its start and end lines, in
# the background, or on the host with no container; the run's instance,
# opened before the first step; and what a gate copy keeps for the next.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# What every check reads besides its own inputs and its own step file: the
# gate's machinery, which lists the files and runs the checks, the instance
# they run in, and the image that holds their tools. Not gate.bash, which
# holds only the order of the checks and the rules, nor the other helpers in
# scripts/lib/, which change what a run prints, not what a check finds.
readonly GATE_INPUTS=('scripts/on-commit/lib/*' 'scripts/lib/instance/*'
  'Dockerfile' 'docker/*')

# Runs a check, as check or background does (the second argument), when the
# change touches one of its inputs, its own step file or the gate's
# machinery (GATE_INPUTS); otherwise says it skipped it, opening no run. The inputs are the names of arrays of
# patterns, as change_touches takes them, up to a "--"; the command follows.
# Arguments: the check's name, check or background, the arrays, --, the
# command.
on_change() {
  local name="$1" how="$2" ref
  local -a patterns=()
  shift 2
  while [[ "$1" != -- ]]; do
    ref="$1[@]"
    patterns+=("${!ref}")
    shift
  done
  shift
  runs_check "${name}" || return 0
  ! skipped_for_docs "${name}" || return 0
  # The step file that calls this, as a path from the root.
  local step="${BASH_SOURCE[1]}"
  step="scripts/on-commit/${step##*scripts/on-commit/}"
  if ! change_touches "${patterns[@]}" "${GATE_INPUTS[@]}" "${step}"; then
    printf 'skipped: %s: the change touches none of its inputs\n' "${name}"
    return 0
  fi
  "${how}" "${name}" "$@"
}

# Runs one check between its start and end lines, printing its output only
# when it fails, and the time lines of the steps inside it either way. It
# keeps its seconds in step_seconds. With --only, it runs only the check
# named. It opens the run first, when none is open.
check() {
  runs_check "$1" || return 0
  ! skipped_for_docs "$1" || return 0
  open_run
  step::run "$@" || failed+=("$1")
}

# Runs a check that needs no container, as check does but never opening the
# run, so --only of it touches no Docker (R9). A host check only reads the
# tree, a boundary rule and a bundle check alike, so it runs in the
# background, at most RULE_JOBS at once, beside the checks after it, the
# tests included.
host_check() {
  runs_check "$1" rule || return 0
  wait_for_rule_slot
  start_background "$@"
  rule_pids+=("$!")
}

# Waits until fewer than RULE_JOBS boundary rules are running.
# Globals:
#   rule_pids, RULE_JOBS
wait_for_rule_slot() {
  local pid running
  while :; do
    running=0
    for pid in ${rule_pids[@]+"${rule_pids[@]}"}; do
      ! kill -0 "${pid}" 2>/dev/null || running=$((running + 1))
    done
    ((running >= RULE_JOBS)) || return 0
    # wait -n takes no list of jobs before Bash 5.1, so it may reap any
    # background check; finish_background reads that one's files instead.
    wait -n 2>/dev/null || sleep 0.1
  done
}

# Starts one check in the background, like check, printing its start line
# now, and leaves its end line, its seconds and whether it failed in the
# background directory for finish_background. The slow checks that don't
# depend on the others run this way, alongside the rest. With --only, it
# starts only the check named.
background() {
  runs_check "$1" || return 0
  ! skipped_for_docs "$1" || return 0
  open_run
  start_background "$@"
}

# Starts a check in the background, as background does, but without opening
# the run. Its files in the background directory are named by its place in
# background_names, as a check's name may hold a slash. Its outcome is printed
# as soon as it ends, in one write, so a watch on the output, such as vibes'
# watch-gate, sees a failure then, not when the checks after it have ended.
# Globals:
#   BACKGROUND_DIR, background_names, background_pids
# Arguments:
#   The check's name, then the command.
start_background() {
  local name="$1" output started="${SECONDS}" status=0
  local file="${BACKGROUND_DIR}/background.${#background_names[@]}"
  shift
  step::start "${name}"
  (
    output="$("$@" 2>&1)" || status=$?
    step::report "${name}" "${status}" "${started}" "${output}" \
      >"${file}.out"
    ((status == 0)) || touch "${file}.failed"
    cat -- "${file}.out"
    printf '%d\n' $((SECONDS - started)) >"${file}.seconds"
  ) &
  background_names+=("${name}")
  background_pids+=("$!")
}

# Waits for each background check, which printed its outcome when it ended,
# keeping its seconds in step_seconds. A check fails when it said so, or when
# its process ended with a non-zero status, as when it was killed before it
# could say anything. It waits only for those started since it last ran, as
# the gate waits for its fast checks before it starts the slow ones.
# Globals:
#   BACKGROUND_DIR, background_names, background_pids, background_finished
#   (set), failed (set), step_seconds (set)
finish_background() {
  local i name status file
  for ((i = background_finished; i < ${#background_pids[@]}; i++)); do
    name="${background_names[i]}"
    file="${BACKGROUND_DIR}/background.${i}"
    status=0
    wait "${background_pids[i]}" || status=$?
    # Bash answers 127 for a child it has already forgotten, which happens
    # when many process substitutions ended since it did, or when a rule's
    # slot wait reaped it; the check's own seconds file, written last, says
    # it finished, and its .failed file says how.
    if ((status == 127)) && [[ -e "${file}.seconds" ]]; then
      status=0
    fi
    # shellcheck disable=SC2034 # step::print_slowest reads it.
    step_seconds["${name}"]="$(cat -- "${file}.seconds" 2>/dev/null \
      || echo '?')"
    if [[ -e "${file}.failed" ]]; then
      failed+=("${name}")
    elif ((status != 0)); then
      printf '==> %s failed: it ended with status %d\n' "${name}" "${status}"
      failed+=("${name}")
    fi
  done
  background_finished="${#background_pids[@]}"
}

# Sets the checkout's suffix, which scripts/lib/checkout-suffix.sh
# prints: empty for the main checkout. The suffix names the checkout as an
# owner of the clang-tidy cache. Run it in the top of the checkout. The vibes
# gate's copy (VIBES_GATE_CHECKOUT names its checkout), and an audit's,
# check-all's or base child worktree, are named for their checkout, whose instance
# runs their steps (two-instances R12, R13), so they leave no list of their
# own in the cache (shared-tidy-cache R4).
# Globals:
#   CHECKOUT_SUFFIX (set, read-only);
#   VIBES_GATE_CHECKOUT (optional)
set_names() {
  local suffix context root kind
  # shellcheck disable=SC2016 # The inner shell expands $1.
  context="$(
    env INSTANCE_SCRIPTS=scripts sh -c \
      '. scripts/lib/docker-names.sh && instance_context "$1"' sh "${PWD}"
  )"
  root="$(sed -n 1p <<<"${context}")"
  kind="$(sed -n 3p <<<"${context}")"
  [[ -n "${root}" ]] || return 1
  suffix="$(sh scripts/lib/checkout-suffix.sh "${root}")" || return
  # shellcheck disable=SC2034 # tidy_owner and the cleanup read it.
  declare -gr CHECKOUT_SUFFIX="${suffix}"
  declare -gr CHECKOUT_KIND="${kind}"
}

# Refuses to go on when the host disk, or Docker's, is under the floor, before
# anything starts a step (shared-store R1). Docker's disk is measured in the
# running instance (two-instances R37); with none running, the host's alone.
# Globals:
#   SCRIPTS_DIR
disk_floor() {
  sh "${SCRIPTS_DIR}/during-make/any-refuse-when-disk-nearly-full.sh"
}

# Fails, saying so, when no step may run yet: a step that skips open_run is a
# bug in every mode, not only under --only (R10).
# Globals:
#   RUN_OPENED
run_is_open() {
  [[ -n "${RUN_OPENED}" ]] && return 0
  printf 'gate: a step ran before the run was opened\n' >&2
  return 1
}

# Opens the run once, in main's shell, before the first step of any kind: the
# disk floor, the copy's times and the checkout's instance (R10). It exits as main does on a failure, so
# the run and its cleanup stay this shell's.
# Globals:
#   RUN_OPENED (set)
open_run() {
  [[ -z "${RUN_OPENED}" ]] || return 0
  disk_floor || script_fail 'the disk is nearly full: see the line above' "$?"
  # The copy's times are taken before the instance streams its files in
  # (flow 5).
  take_checkout_times
  # The checkout's instance runs the image of the tree's inputs, and its
  # close, registered with the cleanup library, ends the run's steps on every
  # way out.
  instance::open run || exit
  RUN_OPENED=1
}

# Runs a command in the build image, offline, with the repository at /os: a
# plain step of the run, with a /tmp and a root of its own, so nothing one
# command leaves behind reaches the next (R8).
dev() {
  run_is_open || return
  instance::step plain -- "$@"
}

# Runs a command in the build image, like dev, in an obj step: with the build
# tree and the store, so the init objects and the test programs compile only
# when their sources or flags changed, and the vendor folders, read-only, for
# the native C++ runtime, which the step fills first when the store lacks
# them. The step may send to a netlink socket (CAP_NET_ADMIN, in its own
# network namespace), as the uevent test does. The store's cap
# (SOLIBRE_STORE_CAP_GB) goes into the step when it is set.
dev_obj() {
  run_is_open || return
  local cap=()
  mapfile -t cap < <(store_cap_option)
  instance::step obj ${cap[@]+"${cap[@]}"} -- "$@"
}

# Runs a command in the build image, like dev, with the tidy cache, where a
# lint remembers its clean results: a plain step, so unlike dev_obj's it
# needn't make sure of the vendor folders first, a store step of its own.
dev_lint() {
  run_is_open || return
  instance::step plain --tidy -- "$@"
}

# Prints the option that carries the store's cap (SOLIBRE_STORE_CAP_GB) into a
# step, one word a line, when it is set, even to nothing.
store_cap_option() {
  [[ -z "${SOLIBRE_STORE_CAP_GB+set}" ]] && return 0
  printf '%s\n' --env "SOLIBRE_STORE_CAP_GB=${SOLIBRE_STORE_CAP_GB}"
}

# Trims the store to its cap (shared-store R33, R34), as a store step, which
# has the store writable and carries the cap. A trim that ended in the last
# ten minutes and left a tenth of the cap free stands in for this one, so a
# run of a few tests doesn't scan the whole store (store-trim-interval R2).
trim_store() {
  local cap=()
  mapfile -t cap < <(store_cap_option)
  instance::step store ${cap[@]+"${cap[@]}"} -- \
    /opt/solibre-python/bin/python -m tools.store --store "${STORE}" trim \
    --unless-recent
}

# Succeeds when this run gives waiting commit gates turns: a run of every
# check (--all), as the audit's gate check and vibes' check-all run it. The
# audit's held the slot for up to 49 minutes while the vibe's own commits
# waited behind it, and a check-all made another vibe's commit wait 78
# minutes (heavy-turns R6). A run that holds no heavy slot gives none.
# Globals:
#   GATE_MODE
gate_gives_turns() {
  [[ "${GATE_MODE}" == all ]]
}

# Gives the heavy slot to a waiting commit gate for a turn, when one is due
# and this run gives turns (gate_gives_turns). scripts/lib/heavy-turn.sh
# gives the turn; gate.bash sources it.
gate_turn() {
  gate_gives_turns || return 0
  heavy_turn::maybe "the gate's run of every check"
}

# Runs a command, then trims the store whatever the command's status was, and
# ends with the command's status, or the trim's when the command passed.
# Arguments:
#   The command and its arguments.
trimmed_after() {
  local status=0 trim=0
  "$@" || status=$?
  trim_store || trim=$?
  ((status != 0)) || status="${trim}"
  return "${status}"
}

# Prints the folder, in the build tree, of the gate's test programs: the same
# for every checkout (R44), as the Makefile's GATE_FOLDER and scripts/on-audit/audit.bash
# name it.
gate_test_folder() {
  printf 'build/obj/tests/gate\n'
}

# In the vibes gate's copy, gives each tracked file the time it has in the
# checkout, unless it has changed there since it was staged, or its content
# differs from what the last copy's run built from. The copy's files are all
# new, so make would rebuild every object in the checkout's volume; this way
# it rebuilds only what differs from the checkout's last build. The last
# copy's content counts as well as the checkout's time because a copy builds
# while the checkout goes on changing: an object it builds from the old
# content can be newer than the checkout's next edit of the source, and make
# would then keep it. Each run records its files' content hashes in the
# checkout's build/gate-copy-sources for the next.
# What the copy's run builds in the gate view outlives it, when the run
# before ended having built from the content recorded: its tests step built
# every test key, whether its tests then passed or not, which
# build/gate-copy-view marks (gate_view_holds). Then the view is as the
# checkout's own build, and make builds only what changed since; a run killed
# or failed before its build ended leaves it part built, so the next empties
# it. The mark is taken away here, as the record changes. A step that skips
# itself does so because none of its inputs changed, so what it built before
# still holds.
# A copy's commands that are not its run (--only, and vibes' rules-bite,
# whose copies hold a breach) see a view of their own, which is emptied after
# each: INSTANCE_SIDE_RUN.
# Globals:
#   VIBES_GATE_CHECKOUT (optional), ONLY_CHECK, INSTANCE_KEEP_VIEW and
#   INSTANCE_SIDE_RUN (set, exported)
take_checkout_times() {
  local checkout="${VIBES_GATE_CHECKOUT:-}" path hash entry
  [[ -n "${checkout}" ]] || return 0
  # vibes' rules-bite runs --only copies with altered files beside the gate
  # (VIBES_RULES_BITE, vibes 0.10.6), which must leave the gate's record and
  # mark alone.
  if [[ -n "${ONLY_CHECK}" || -n "${VIBES_RULES_BITE:-}" ]]; then
    export INSTANCE_SIDE_RUN=1
    return 0
  fi
  local record="${checkout}/build/gate-copy-sources"
  if [[ -f "${checkout}/build/gate-copy-view" ]]; then
    export INSTANCE_KEEP_VIEW=1
  fi
  rm -f -- "${checkout}/build/gate-copy-view" || return 1
  local -A changed=() built=()
  while IFS= read -r -d '' path; do
    changed[${path}]=1
  done < <(git -C "${checkout}" diff -z --name-only --no-renames)
  if [[ -f "${record}" ]]; then
    while IFS=' ' read -r -d '' hash path; do
      built[${path}]="${hash}"
    done <"${record}"
  fi
  mkdir -p -- "${checkout}/build" || return 1
  : >"${record}.new" || return 1
  local -a same=()
  # Each entry is "<mode> <hash> <stage>\t<path>".
  while IFS= read -r -d '' entry; do
    path="${entry#*$'\t'}"
    hash="${entry#* }"
    hash="${hash%% *}"
    printf '%s %s\0' "${hash}" "${path}" >>"${record}.new"
    [[ -z "${changed[${path}]+set}" && -f "${checkout}/${path}" ]] || continue
    [[ "${built[${path}]:-${hash}}" == "${hash}" ]] || continue
    same+=("${path}")
  done < <(git ls-files -s -z)
  copy_times "${checkout}" ${same[@]+"${same[@]}"} || return 1
  if [[ -f "${record}" ]]; then
    mv -- "${record}" "${record}.before" || return 1
  fi
  mv -- "${record}.new" "${record}"
}

# Puts back the last run's record and mark after a gate copy's run that
# stopped after its fast checks (W98): it built nothing, so the view still
# holds what that run built, and the next copy may reuse it rather than
# empty it.
# Globals:
#   VIBES_GATE_CHECKOUT, VIBES_RULES_BITE (optional), ONLY_CHECK,
#   INSTANCE_KEEP_VIEW (optional)
keep_last_gate_view() {
  local checkout="${VIBES_GATE_CHECKOUT:-}"
  [[ -n "${checkout}" && -z "${ONLY_CHECK}" && -z "${VIBES_RULES_BITE:-}" &&
    -n "${INSTANCE_KEEP_VIEW:-}" ]] || return 0
  [[ -f "${checkout}/build/gate-copy-sources.before" ]] || return 0
  mv -- "${checkout}/build/gate-copy-sources.before" \
    "${checkout}/build/gate-copy-sources" \
    && : >"${checkout}/build/gate-copy-view" \
    || echo 'could not keep the gate copy'"'"'s view' >&2
  return 0
}

# Keeps the view after a gate copy's run that stopped before its tests step
# because a slow check failed (next_slow_check). Its test objects are the
# last run's, built from the content in the record before; what this run's
# earlier steps built, from the files that changed since. So the record kept
# holds the content before for each file that did not change, and for each
# that did, a hash no content has: the next copy gives such a file a new time,
# and make builds again whatever reads it, from either run (W98).
# Globals:
#   VIBES_GATE_CHECKOUT, VIBES_RULES_BITE (optional), ONLY_CHECK,
#   INSTANCE_KEEP_VIEW (optional)
keep_stopped_gate_view() {
  local checkout="${VIBES_GATE_CHECKOUT:-}" hash path
  [[ -n "${checkout}" && -z "${ONLY_CHECK}" && -z "${VIBES_RULES_BITE:-}" &&
    -n "${INSTANCE_KEEP_VIEW:-}" ]] || return 0
  local record="${checkout}/build/gate-copy-sources"
  [[ -f "${record}.before" && -f "${record}" ]] || return 0
  local -A before=()
  while IFS=' ' read -r -d '' hash path; do
    before[${path}]="${hash}"
  done <"${record}.before"
  while IFS=' ' read -r -d '' hash path; do
    [[ "${before[${path}]:-}" == "${hash}" ]] || hash=changed
    printf '%s %s\0' "${hash}" "${path}"
  done <"${record}" >"${record}.kept" \
    && mv -- "${record}.kept" "${record}" \
    && : >"${checkout}/build/gate-copy-view" \
    || echo 'could not keep the gate copy'"'"'s view' >&2
  return 0
}

# Gives each file named the access and change times of the file of the same
# path in a folder, as touch -r does, but in one process: one touch a file
# cost seconds over every tracked file. Arguments: the folder, then the paths.
copy_times() {
  local from="$1"
  shift
  (($# > 0)) || return 0
  printf '%s\0' "$@" | FROM="${from}" perl -MTime::HiRes=stat,utime -0 -ne '
    chomp;
    my @from = stat("$ENV{FROM}/$_") or die "copy_times: $ENV{FROM}/$_: $!\n";
    utime($from[8], $from[9], $_) or die "copy_times: $_: $!\n";
  '
}

# Marks, in a gate copy, once every step has ended, that what the run built
# in the gate view holds: it was built from the content take_checkout_times
# recorded, and the next copy's run may reuse it. It holds when the run's
# tests step built every test key (the Makefile's TEST_OBJ/.built, which the
# build takes away as it starts), whether the tests then passed or not. A run
# with no tests step, as --static, marks nothing; nor does one that stopped
# after its fast checks, whose .built is an earlier run's.
# Globals:
#   VIBES_GATE_CHECKOUT, VIBES_RULES_BITE (optional), ONLY_CHECK,
#   STOPPED_EARLY
gate_view_holds() {
  [[ -n "${VIBES_GATE_CHECKOUT:-}" && -z "${ONLY_CHECK}" &&
    -z "${VIBES_RULES_BITE:-}" && -z "${STOPPED_EARLY}" ]] || return 0
  runs_unit_tests || return 0
  dev_obj test -e "$(gate_test_folder)/.built" 2>/dev/null || return 0
  : >"${VIBES_GATE_CHECKOUT}/build/gate-copy-view" \
    || echo 'could not mark the gate copy'"'"'s view' >&2
  return 0
}

# Leaves the full-run pass for the tree (gate-speed-3 R18) when this run is a
# full run without --only, outside a gate copy, nothing failed, and the
# checkout was clean when it started and is clean now with the same tree. A
# pass that can't be recorded is said, and never fails the run.
# Arguments:
#   The clean tree when the run started, empty when the checkout wasn't clean.
# Globals:
#   GATE_MODE, ONLY_CHECK, CHECKOUT_KIND, failed
leave_full_run_pass() {
  local start="$1"
  [[ "${GATE_MODE}" == all && -z "${ONLY_CHECK}" ]] || return 0
  [[ "${CHECKOUT_KIND:-}" != gate ]] || return 0
  ((${#failed[@]} == 0)) || return 0
  [[ -n "${start}" && "$(full_run_pass::clean_tree)" == "${start}" ]] \
    || return 0
  full_run_pass::record "${start}" \
    || echo 'could not record the full-run pass' >&2
  return 0
}
