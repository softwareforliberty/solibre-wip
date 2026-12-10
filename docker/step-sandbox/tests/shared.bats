#!/usr/bin/env bats
#
# The sandbox tests of the shared container (R25): a seed step has no network
# and can't write /store/seed, and a command run by drop holds no
# CAP_SYS_ADMIN. They run by one `docker exec` in the shared container, which
# keeps its network.
#
# Guides: languages/BASH

bats_require_minimum_version 1.5.0

load caps

readonly SANDBOX=/usr/local/libexec/solibre/step-sandbox

# The shared container's own instance, set up as Instance does before a step.
setup_file() {
  "${SANDBOX}" init --shared
}

setup() {
  RUN="sbs-${BATS_TEST_NUMBER}-$$"
}

teardown() {
  "${SANDBOX}" end-run "${RUN}"
}

# Runs a seed step of the test's run, the only kind the shared container runs.
seed_step() {
  "${SANDBOX}" run --run "${RUN}" --kind seed --tree shared --os rw \
    --store rw --root memory "$@"
}

# Covers: two-instances R9, R25
@test "a seed step reaches no network and can't write /store/seed" {
  run seed_step -- sh -c 'tail -n +2 /proc/net/route | wc -l; touch /store/seed/x 2>&1'
  [[ "${lines[0]}" -eq 0 ]]
  [[ "${lines[1]}" == *"Read-only file system" ]]
}

# Covers: step-log R20
@test "log is refused in the shared instance, which has no step log" {
  run "${SANDBOX}" log '[2026-12-05 10:00:00] start: a'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: the shared instance has no step log' ]]
  [[ ! -e /work/logs ]]
}

# Covers: step-log R20
@test "a seed step with log options is refused, so no way in writes a log here" {
  run seed_step --log-name n --log-at 1764928800 --log-zone 0 -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: the shared instance has no step log' ]]
}

# Covers: step-log R20
@test "log-read is refused in the shared instance" {
  run "${SANDBOX}" log-read
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: the shared instance has no step log' ]]
}

# Covers: two-instances R9
@test "a seed step's root and /tmp are in memory, and its writes are gone when it ends" {
  run seed_step -- sh -c 'echo x >/root/leak; df -P / /tmp | tail -n +2 | cut -d" " -f1'
  [[ "${lines[0]}" == overlay ]]
  [[ "${lines[1]}" == tmpfs ]]
  [[ ! -e /root/leak ]]
}

# Covers: two-instances R9
@test "the shared container runs no kind but seed, and only on a root in memory" {
  run "${SANDBOX}" run --run "${RUN}" --kind plain --tree shared -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: the shared instance runs only seed steps, not plain" ]]
  run "${SANDBOX}" run --run "${RUN}" --kind seed --tree shared -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: the shared instance has no scratch volume: use --root memory" ]]
  run "${SANDBOX}" run --run "${RUN}" --kind seed --tree checkout --root memory -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: the shared instance's /os is its own: use --tree shared" ]]
}

# Covers: two-instances R17, R25
@test "a command run by drop holds Docker's default set and no CAP_SYS_ADMIN" {
  run "${SANDBOX}" drop --run "${RUN}" -- sh -c 'grep -E "^Cap(Inh|Prm|Eff|Bnd|Amb):" /proc/self/status'
  [[ "${status}" -eq 0 ]]
  expect_default_caps
}

# Covers: two-instances R20
@test "a command run by drop can't write /store/seed or /store/amd64 unless it is the store writer" {
  run "${SANDBOX}" drop --run "${RUN}" -- sh -c 'touch /store/seed/x 2>&1; touch /store/amd64/x 2>&1; touch /store/other && rm /store/other && echo store-ok'
  [[ "${lines[0]}" == *"Read-only file system" ]]
  [[ "${lines[1]}" == *"Read-only file system" ]]
  [[ "${lines[2]}" == store-ok ]]
  run "${SANDBOX}" drop --run "${RUN}" --store-writer -- sh -c 'touch /store/seed/x && rm /store/seed/x && echo writer-ok'
  [[ "${output}" == writer-ok ]]
}

# Covers: gate-speed-3 R22
@test "drop gives the run's cgroup its weight when it makes it, and refuses a bad one with 125" {
  run "${SANDBOX}" drop --run "${RUN}" --weight 0 -- true
  [[ "${status}" -eq 125 ]]
  [[ ! -e "/sys/fs/cgroup/runs/${RUN}" ]]
  run "${SANDBOX}" drop --run "${RUN}" --weight 10 -- true
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "/sys/fs/cgroup/runs/${RUN}/cpu.weight")" -eq 10 ]]
  run "${SANDBOX}" drop --run "${RUN}" --weight 50 --store-writer -- true
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "/sys/fs/cgroup/runs/${RUN}/cpu.weight")" -eq 10 ]]
}

# Covers: two-instances R17
@test "end-run ends a command run by drop with 137" {
  local ended=0 pid
  "${SANDBOX}" drop --run "${RUN}" -- sleep 60 &
  pid="$!"
  # The command is in the run's cgroup once the folder holds a process.
  for _ in $(seq 100); do
    cat /sys/fs/cgroup/runs/"${RUN}"/cgroup.procs \
      /sys/fs/cgroup/runs/"${RUN}"/*/cgroup.procs 2>/dev/null | grep -q . && break
    sleep 0.1
  done
  "${SANDBOX}" end-run "${RUN}"
  wait "${pid}" || ended="$?"
  [[ "${ended}" -eq 137 ]]
}

# Covers: two-instances R1, R34
@test "end-run removes the run's shared scratch folders" {
  "${SANDBOX}" drop --run "${RUN}" -- mkdir -p "/var/tmp/solibre/${RUN}/1"
  "${SANDBOX}" drop --run "${RUN}" -- touch "/var/tmp/solibre/${RUN}/1/x"
  [[ -e "/var/tmp/solibre/${RUN}/1/x" ]]
  "${SANDBOX}" end-run "${RUN}"
  [[ ! -e "/var/tmp/solibre/${RUN}" ]]
}

# Covers: two-instances R17
@test "drop is refused with no command, and in a checkout's container" {
  run "${SANDBOX}" drop --run "${RUN}"
  [[ "${status}" -eq 125 ]]
  run fresh_checkout
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: drop is for the shared instance" ]]
}

# Runs drop in a mount namespace where the instance is a checkout's.
fresh_checkout() {
  unshare --mount --propagation private -- sh -c '
    umount -R /run/solibre 2>/dev/null
    mkdir -p /work
    mount -t tmpfs tmpfs /work
    /usr/local/libexec/solibre/step-sandbox init --seed none
    /usr/local/libexec/solibre/step-sandbox drop --run x -- true'
}
