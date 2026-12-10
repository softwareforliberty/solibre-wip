# Covers: two-instances R17

# The step sandbox's checks of what a step asks for, which run before it
# touches anything: each refusal ends with status 125 and `step-sandbox:
# <reason>`, and --dry-run prints the bwrap and setpriv lines without any
# privilege. What a step then does is the sandbox tests' (docker/step-sandbox/
# tests/), which run in a container that holds CAP_SYS_ADMIN.

readonly SANDBOX=docker/step-sandbox/step-sandbox

# Runs the sandbox's dry run of a step of kind plain with the given options.
dry() {
  "${SANDBOX}" run --dry-run --run r1 --kind plain "$@" -- true
}

# Succeeds when the output's first line is the refusal given.
refused() {
  [[ "${status}" -eq 125 ]]
  [[ "${lines[0]}" == "step-sandbox: $1" ]]
}

@test "no command and an unknown one are refused" {
  run "${SANDBOX}"
  refused 'usage: step-sandbox init|open-view|empty|end-run|run|weight|log|log-read'
  run "${SANDBOX}" bogus
  refused 'no command bogus'
}

@test "a dry run prints the bwrap line and the setpriv line, and runs nothing" {
  run dry
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == bwrap\ * ]]
  [[ "${lines[1]}" == setpriv\ * ]]
  [[ "${lines[2]}" == 'true' ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

@test "a step with no command, or an option with no value, is refused" {
  run "${SANDBOX}" run --dry-run --run r1 --kind plain --
  refused 'no command'
  run "${SANDBOX}" run --dry-run --run r1 --kind plain --os
  refused 'option --os needs a value'
}

# Covers: step-log R20
@test "log refuses a line that is not a time line, before it touches anything" {
  local line
  for line in 'hello' '[2026-12-05 10:00:00] begin: x' '[2026-12-05 10:00:00] start:' \
    '[2026-12-05 10:00:00] ok: x (n s)' '[2026-12-05 10:00:00] ok: x' \
    '[2026-12-05 10:00:00] ==> x failed (3 s' '[2026-12-05 10:00:00] ==> x failed (-3 s)' \
    '[26-12-05 10:00:00] start: x' '[2026-12-05 10:00] start: x'; do
    run "${SANDBOX}" log "${line}"
    refused "refused log line: not a time line"
  done
}

# Covers: step-log R20
@test "log refuses a line with a newline or a carriage return, one over 4,000 bytes, and no line" {
  run "${SANDBOX}" log $'[2026-12-05 10:00:00] start: a\nb'
  refused 'refused log line: newline or carriage return'
  run "${SANDBOX}" log $'[2026-12-05 10:00:00] start: a\rb'
  refused 'refused log line: newline or carriage return'
  local name
  printf -v name '%*s' 3975 ''
  run "${SANDBOX}" log "[2026-12-05 10:00:00] start: ${name// /x}"
  refused 'refused log line: over 4000 bytes'
  run "${SANDBOX}" log
  refused 'usage: log <line>'
  run "${SANDBOX}" log a b
  refused 'usage: log <line>'
}

# Covers: step-log R1
@test "the three log options go together, and each is checked" {
  run dry --log-name 'step a b'
  refused 'refused log options: --log-name, --log-at and --log-zone go together'
  run dry --log-name 'step a b' --log-at 100
  refused 'refused log options: --log-name, --log-at and --log-zone go together'
  run dry --log-at 100 --log-zone 0
  refused 'refused log options: --log-name, --log-at and --log-zone go together'
  run dry --log-name n --log-at 1.5 --log-zone 0
  refused 'refused value for --log-at: 1.5'
  run dry --log-name n --log-at 100 --log-zone 3600s
  refused 'refused value for --log-zone: 3600s'
  run dry --log-name n --log-at 100 --log-zone -
  refused 'refused value for --log-zone: -'
  run dry --log-name $'a\nb' --log-at 100 --log-zone 0
  refused 'refused value for --log-name'
}

# Covers: step-log R1
@test "a dry run with the log options prints, last, the start line it would write" {
  run dry --log-name 'step 1.2 3-4 make make build' --log-at 1764928800 \
    --log-zone 0
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 4 ]]
  [[ "${lines[3]}" == '[2025-12-05 10:00:00] start: step 1.2 3-4 make make build' ]]
  run dry --log-name n --log-at 1764928800 --log-zone -18000
  [[ "${lines[3]}" == '[2025-12-05 05:00:00] start: n' ]]
  run dry --log-name n --log-at 1764928800 --log-zone 3600
  [[ "${lines[3]}" == '[2025-12-05 11:00:00] start: n' ]]
}

# Covers: step-log R9
@test "no run empties the log's folder, and no step binds it or anything in it" {
  run "${SANDBOX}" empty /work/logs
  refused 'refused path: /work/logs'
  run "${SANDBOX}" empty /work/logs/x
  refused 'refused path: /work/logs/x'
  run dry --work-bind logs=/os/logs
  refused 'refused path: logs'
  run dry --work-bind logs/x=/os/x
  refused 'refused path: logs/x'
  run dry --work-bind logs=/etc
  refused 'refused path: /etc'
  run dry --work-bind logsx=/os/x
  [[ "${status}" -eq 0 ]]
}

# Covers: step-log R9, R20
@test "the log's folder is no less refused for a . or an empty component in the path" {
  local path
  for path in /work/./logs /work//logs /work/logs/. /work/./logs/x; do
    run "${SANDBOX}" empty "${path}"
    refused "refused path: ${path}"
  done
  for path in ./logs ./logs/x .//logs . ./ x/./logs logs/. a//b; do
    run dry --work-bind "${path}=/os/x"
    refused "refused path: ${path}"
  done
}

# Covers: two-instances R21
@test "capabilities are checked against a list of known names, whatever their case" {
  run dry --caps CHOWN,Setuid,cap_setgid
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == *'--bounding-set -all,+chown,+setuid,+setgid '* ]]
  run dry --caps default+net_admin
  [[ "${status}" -eq 0 ]]
  [[ "${lines[1]}" == *'+net_bind_service,'*'+net_admin '* ]]
  run dry --caps none
  [[ "${lines[1]}" == *'--bounding-set -all '* ]]
}

# Covers: two-instances R17
@test "CAP_SYS_ADMIN is refused however it is spelled, and so is all" {
  local caps
  for caps in sys_admin SYS_ADMIN CAP_SYS_ADMIN Sys_Admin all ALL default+sys_admin chown,sys_admin; do
    run dry --caps "${caps}"
    refused 'CAP_SYS_ADMIN refused'
  done
}

@test "an unknown capability is refused" {
  run dry --caps chown,bogus
  refused 'refused capability: bogus'
}

@test "a run id, a kind and every value of an option are checked against fixed sets" {
  run "${SANDBOX}" run --dry-run --run 'a/b' --kind plain -- true
  refused 'refused name: a/b'
  run "${SANDBOX}" run --dry-run --run r1 --kind bogus -- true
  refused 'refused kind: bogus'
  run dry --os writable
  refused 'refused value for --os: writable'
  run dry --obj maybe
  refused 'refused value for --obj: maybe'
  run dry --store maybe
  refused 'refused value for --store: maybe'
  run dry --view bogus
  refused 'refused value for --view: bogus'
  run dry --root bogus
  refused 'refused root: bogus'
  run dry --user root
  refused 'refused user: root'
  run dry --pids many
  refused 'refused value for --pids: many'
  run dry --cpus 0
  refused 'refused value for --cpus: 0'
  run dry --tmp big
  refused 'refused value for --tmp: big'
}

@test "an option the sandbox doesn't know is refused" {
  run dry --privileged yes
  refused 'refused option: --privileged'
}

@test "every kind of the design is accepted" {
  local kind
  for kind in plain obj make vendor tree store read-only scorer mutation \
    mutmut coverage helper device display amd64 compare receive seed; do
    run "${SANDBOX}" run --dry-run --run r1 --kind "${kind}" -- true
    [[ "${status}" -eq 0 ]]
  done
}

@test "every path option is held to its own root, with no link or .. in it" {
  run dry --tree child:../x
  refused 'refused path: /checkout/../x'
  run dry --tree copy:/etc
  refused 'refused path: /etc'
  run dry --tree copy:/work/scratch/../../etc
  refused 'refused path: /work/scratch/../../etc'
  run dry --tree elsewhere
  refused 'refused tree: elsewhere'
  run dry --tree-bind ../x=/y
  refused 'refused path: ../x'
  run dry --tree-bind /abs=/y
  refused 'refused path: /abs'
  run dry --work-bind ../x=/y
  refused 'refused path: ../x'
  run dry --work-bind mutants=/etc/../x
  refused 'refused path: /etc/../x'
  run dry --cwd /etc
  refused 'refused path: /etc'
  run dry --cwd /os/../etc
  refused 'refused path: /os/../etc'
  run dry --vendor 'a/b=../c'
  refused 'refused name: ../c'
  run dry --vendor '../a=c'
  refused 'refused path: ../a'
}

# Covers: two-instances R11, R20
@test "a dry run binds the tree, the build tree, the store, the tidy cache and the folders asked" {
  run dry --os ro --obj rw --store rw --tidy --vendor src/a=pins-1 \
    --tree-bind a=/os/b --work-bind mutants=/os/mutants
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == *' --ro-bind /checkout /os '* ]]
  [[ "${lines[0]}" == *' --bind /run/solibre/obj /os/build/obj '* ]]
  [[ "${lines[0]}" == *' --bind /store /store '* ]]
  [[ "${lines[0]}" == *' --ro-bind /store/seed /store/seed '* ]]
  [[ "${lines[0]}" == *' --ro-bind /store/amd64 /store/amd64 '* ]]
  [[ "${lines[0]}" == *' --bind /store/tidy-cache /tidy-cache '* ]]
  [[ "${lines[0]}" == *' --ro-bind /store/vendor/pins-1 /os/src/a/src '* ]]
  [[ "${lines[0]}" == *' --bind /checkout/a /os/b '* ]]
  [[ "${lines[0]}" == *' --bind /work/mutants /os/mutants '* ]]
  [[ "${lines[0]}" == *' --ro-bind /proc/sys /proc/sys '* ]]
  [[ "${lines[0]}" == *' --ro-bind /sys/fs/cgroup /sys/fs/cgroup '* ]]
}

# Covers: two-instances R20
@test "a dry run binds a read-only build tree and store, the view's, and no folder not asked for" {
  run dry --obj ro --store ro --view gate
  [[ "${lines[0]}" == *' --bind /checkout /os '* ]]
  [[ "${lines[0]}" == *' --ro-bind /run/solibre/gate /os/build/obj '* ]]
  [[ "${lines[0]}" == *' --ro-bind /store /store '* ]]
  [[ "${lines[0]}" != *tidy-cache* ]]
  run dry
  [[ "${lines[0]}" != *build/obj* ]]
  [[ "${lines[0]}" != *' /store '* ]]
}

# Covers: two-instances R20
@test "a dry run takes /os from the tree asked: a child worktree's or a copy of the work volume's" {
  run dry --tree child:src/a
  [[ "${lines[0]}" == *' --bind /checkout/src/a /os '* ]]
  run dry --tree copy:/work/scratch/gate/os
  [[ "${lines[0]}" == *' --bind /work/scratch/gate/os /os '* ]]
}

# Covers: two-instances R25
@test "the sandbox tests of a checkout's container are sandbox.bats, and the shared container's are shared.bats" {
  local bin="${BATS_TEST_TMPDIR}/bin" runs="${BATS_TEST_TMPDIR}/run"
  mkdir -p "${bin}" "${runs}"
  printf '#!/bin/sh\nprintf "%%s\\n" "$@"\n' >"${bin}/bats"
  chmod +x "${bin}/bats"
  export SANDBOX_TESTS_DIR=/tests SANDBOX_RUN_DIR="${runs}"
  printf 'checkout\n' >"${runs}/mode"
  PATH="${bin}:${PATH}" run docker/step-sandbox/sandbox-tests --tap
  [[ "${output}" == $'--tap\n/tests/sandbox.bats' ]]
  printf 'shared\n' >"${runs}/mode"
  PATH="${bin}:${PATH}" run docker/step-sandbox/sandbox-tests
  [[ "${output}" == /tests/shared.bats ]]
  rm "${runs}/mode"
  PATH="${bin}:${PATH}" run docker/step-sandbox/sandbox-tests
  [[ "${output}" == /tests/sandbox.bats ]]
}

# Covers: two-instances R9, R17
@test "a dry run of a seed step binds the shared container's own /os, and drop needs a command" {
  run "${SANDBOX}" run --dry-run --run r1 --kind seed --tree shared --os rw \
    --store rw --root memory -- true
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == *' --bind /os /os '* ]]
  run "${SANDBOX}" drop --run r1
  refused 'usage: drop --run <id> [--weight <n>] [--store-writer] -- <command>...'
  run "${SANDBOX}" drop --run 'a/b' -- true
  refused 'refused name: a/b'
}

# Covers: two-instances R21, R22
@test "a dry run drops the bounding, inheritable and ambient sets, and sets the user and no_new_privs asked" {
  run dry --caps none --user 1000:1001 --no-new-privs
  [[ "${lines[1]}" == 'setpriv --bounding-set -all --inh-caps -all --ambient-caps -all --no-new-privs --reuid 1000 --regid 1001 --clear-groups' ]]
  run dry --caps chown
  [[ "${lines[1]}" == 'setpriv --bounding-set -all,+chown --inh-caps -all --ambient-caps -all' ]]
}

@test "paths under their roots are accepted" {
  run dry --tree child:src/a --tree-bind build/obj/x=/os/x --work-bind mutants=/os/mutants \
    --cwd /os/src --vendor src/a/b=pins-1 --tidy
  [[ "${status}" -eq 0 ]]
  run dry --tree copy:/work/scratch/gate/os --cwd /tmp
  [[ "${status}" -eq 0 ]]
}
