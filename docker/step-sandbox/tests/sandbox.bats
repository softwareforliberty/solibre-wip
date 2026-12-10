#!/usr/bin/env bats
#
# The sandbox tests (R25): each guarantee of R17 to R24 has a test that fails
# when the guarantee breaks. They run inside a checkout instance's container,
# started by one `docker exec` of /usr/local/libexec/solibre/sandbox-tests, and
# start their steps with step-sandbox run, under a run of their own.
#
# Guides: languages/BASH

# The scripts below name step-sandbox, which fresh finds on the path, and hold
# no expansion of this file's, so they are single-quoted.
# shellcheck disable=SC2016

# Runs a shell script in a mount namespace of its own, where /work, /store and
# /run/solibre are empty, so the script meets nothing of the container's own
# instance and leaves nothing behind.
fresh() {
  env PATH="/usr/local/libexec/solibre:${PATH}" \
    unshare --mount --propagation private -- sh -c '
    umount -R /run/solibre 2>/dev/null
    mount -t tmpfs tmpfs /work
    mount -t tmpfs tmpfs /store
    '"$1"
}

# Runs a shell script in a fresh instance of a checkout, with no seed tree. Its
# function s starts a step of the run r, whose /os is the folder tree/ of the
# work volume's scratch, which the script may fill first.
instance() {
  fresh '
    step-sandbox init --seed none
    mkdir -p /work/scratch/tree
    trap "step-sandbox end-run r" EXIT
    s() {
      step-sandbox run --run r --kind plain --tree copy:/work/scratch/tree "$@"
    }
    '"$1"
}

bats_require_minimum_version 1.5.0

load caps

readonly SANDBOX=/usr/local/libexec/solibre/step-sandbox

# The container's own instance, set up as Instance does before a step, with the
# seed its work volume holds.
setup_file() {
  "${SANDBOX}" init --seed "$(cat /work/.step-sandbox/seed 2>/dev/null || echo none)"
}

setup() {
  RUN="sbt-${BATS_TEST_NUMBER}-$$"
}

teardown() {
  "${SANDBOX}" end-run "${RUN}"
}

# Runs a step of the test's run.
step() {
  "${SANDBOX}" run --run "${RUN}" --kind plain "$@"
}

# Waits for a step of the test's run to have its record, which the setup
# writes once the step is about to start.
wait_for_step() {
  local tries
  for ((tries = 0; tries < 100; tries++)); do
    compgen -G "/run/solibre/runs/${RUN}/steps/*" >/dev/null && return 0
    sleep 0.1
  done
  return 1
}

# Covers: two-instances R8
@test "init mounts the state tmpfs and the build tree overlay on an empty lower layer" {
  run fresh '
    step-sandbox init --seed none
    findmnt --noheadings --output FSTYPE --mountpoint /run/solibre
    findmnt --noheadings --output FSTYPE,OPTIONS --mountpoint /run/solibre/obj'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == tmpfs ]]
  [[ "${lines[1]}" == overlay\ * ]]
  [[ "${lines[1]}" == *lowerdir=/work/.step-sandbox/empty,* ]]
  [[ "${lines[1]}" == *upperdir=/work/obj,* ]]
  [[ "${lines[1]}" == *redirect_dir=on* ]]
}

# Covers: two-instances R8
@test "init puts the seed tree under the build tree overlay, and never index or xino" {
  run fresh '
    mkdir -p /store/seed/abc123
    step-sandbox init --seed abc123
    findmnt --noheadings --output OPTIONS --mountpoint /run/solibre/obj'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *lowerdir=/store/seed/abc123,* ]]
  [[ "${output}" != *index=* ]]
  [[ "${output}" != *nfs_export* ]]
  [[ "${output}" != *xino* ]]
  [[ "${output}" != *metacopy* ]]
}

# Covers: two-instances R23
@test "init makes the cgroup tree the steps' limits need, and moves the container's processes to init" {
  run fresh '
    step-sandbox init --seed none
    cat /sys/fs/cgroup/cgroup.subtree_control /sys/fs/cgroup/runs/cgroup.subtree_control
    test -d /sys/fs/cgroup/init'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == *pids* ]]
  [[ "${lines[0]}" == *cpu* ]]
  [[ "${lines[1]}" == *pids* ]]
  [[ "${lines[1]}" == *cpu* ]]
}

# Covers: two-instances R8
@test "init is once per container start, even when two start at once" {
  run fresh '
    step-sandbox init --seed none &
    step-sandbox init --seed none &
    wait
    step-sandbox init --seed none
    findmnt --noheadings --mountpoint /run/solibre/obj | wc -l'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -eq 1 ]]
}

# Covers: two-instances R8
@test "init refuses a seed that is not the work volume's label, and a missing seed tree" {
  run fresh '
    mkdir -p /store/seed/abc123
    step-sandbox init --seed abc123
    step-sandbox init --seed def456'
  [[ "${status}" -eq 125 ]]
  [[ "${lines[0]}" == "step-sandbox: the work volume's seed cache abc123 differs from its label def456; make clean recreates the instance" ]]
  run fresh 'step-sandbox init --seed nothere'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: no seed tree /store/seed/nothere" ]]
}

# Covers: two-instances R17
@test "a run before init is refused" {
  run fresh 'step-sandbox run --run x --kind plain -- true'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: not initialised: run init first' ]]
}

# Covers: two-instances R14
@test "a view is one overlay of the build tree's upper over the seed, emptied when it opens" {
  run fresh '
    step-sandbox init --seed none
    echo built >/work/obj/from-checkout
    step-sandbox open-view gate
    echo gated >/run/solibre/gate/in-view
    findmnt --noheadings --output OPTIONS --mountpoint /run/solibre/gate
    cat /run/solibre/gate/from-checkout
    ls /work/obj
    ls /work/gate
    step-sandbox open-view gate
    ls /work/gate | wc -l'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == *lowerdir=/work/obj:/work/.step-sandbox/empty,* ]]
  [[ "${lines[0]}" == *upperdir=/work/gate,* ]]
  [[ "${lines[0]}" == *redirect_dir=on* ]]
  [[ "${lines[1]}" == built ]]
  [[ "${lines[2]}" == from-checkout ]]
  [[ "${lines[3]}" == in-view ]]
  [[ "${lines[4]}" -eq 0 ]]
}

# Covers: two-instances R14
@test "open-view --keep leaves a mounted view as it is, and mounts one that isn't" {
  run fresh '
    step-sandbox init --seed none
    step-sandbox open-view --keep audit
    echo kept >/run/solibre/audit/in-view
    step-sandbox open-view --keep audit
    ls /work/audit
    step-sandbox open-view audit
    ls /work/audit | wc -l'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == in-view ]]
  [[ "${lines[1]}" -eq 0 ]]
  run fresh 'step-sandbox init --seed none; step-sandbox open-view --keep'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: no view ' ]]
}

# Covers: two-instances R14
@test "a view is refused when it is none of the three, and in the shared instance" {
  run fresh 'step-sandbox init --seed none; step-sandbox open-view bogus'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: no view bogus' ]]
  run fresh 'step-sandbox init --shared; step-sandbox open-view gate'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == 'step-sandbox: no views in the shared instance' ]]
}

# Covers: two-instances R26
@test "empty makes a folder of the work volume empty, and refuses any other" {
  run fresh '
    mkdir -p /work/scratch/gate
    touch /work/scratch/gate/old
    step-sandbox empty /work/scratch/gate
    ls /work/scratch/gate | wc -l'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -eq 0 ]]
  run fresh 'step-sandbox empty /etc'
  [[ "${status}" -eq 125 ]]
  run fresh 'step-sandbox empty /work/../etc'
  [[ "${status}" -eq 125 ]]
}

# Covers: two-instances R18
@test "end-run drops a run's state and scratch folders, and refuses a name that isn't one" {
  run fresh '
    step-sandbox init --seed none
    mkdir -p /run/solibre/runs/r1/steps /work/scratch/steps/r1/s
    step-sandbox end-run r1
    find /run/solibre/runs /work/scratch/steps -mindepth 1 | wc -l
    step-sandbox end-run never-existed'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -eq 0 ]]
  run fresh 'step-sandbox end-run ../etc'
  [[ "${status}" -eq 125 ]]
}

# Covers: two-instances R26
@test "end-run also drops the scratch folder of a command's own" {
  run fresh '
    step-sandbox init --seed none
    mkdir -p /work/scratch/own/r1/os /work/scratch/own/r2
    step-sandbox end-run r1
    ls /work/scratch/own'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == r2 ]]
}

# Covers: two-instances R11
@test "vendor-in-use prints the vendor folders of the steps that run, each once, and nothing after they end" {
  run instance '
    mkdir -p /store/vendor/pins-1 /store/vendor/pins-2
    s --vendor src/a=pins-1 --vendor src/b=pins-2 -- sleep 5 &
    s --vendor src/c=pins-1 -- sleep 5 &
    until [ "$(step-sandbox vendor-in-use | wc -l)" -ge 2 ]; do sleep 0.1; done
    step-sandbox vendor-in-use
    step-sandbox end-run r
    wait
    step-sandbox vendor-in-use | wc -l'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == pins-1 && "${lines[1]}" == pins-2 ]]
  [[ "${lines[2]}" -eq 0 ]]
}

# Covers: two-instances R18
@test "a step sees only its own processes, and the command's status is the step's" {
  run step -- sh -c 'ls /proc | grep -c "^[0-9]"'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -le 4 ]]
  run step -- sh -c 'exit 7'
  [[ "${status}" -eq 7 ]]
}

# Covers: two-instances R18
@test "a command ended by a signal ends the step with 128 plus its number" {
  run step -- sh -c 'kill -TERM $$; sleep 5'
  [[ "${status}" -eq 143 ]]
  run step -- sh -c 'kill -KILL $$'
  [[ "${status}" -eq 137 ]]
}

# Covers: two-instances R18
@test "kill -9 -1 in a step ends only its own processes" {
  sleep 30 &
  local outside="$!"
  run step -- sh -c 'echo started; sleep 30 & kill -9 -1; sleep 1'
  [[ "${output}" == started ]]
  kill -0 "${outside}"
  kill "${outside}"
}

# Covers: two-instances R18
@test "a process a step leaves with setsid or nohup is gone when the step ends" {
  run step -- sh -c 'echo started; setsid sleep 301 >/dev/null 2>&1 & nohup sleep 302 >/dev/null 2>&1 &'
  [[ "${output}" == started ]]
  sleep 0.5
  run ! pgrep -f 'sleep 30[12]'
}

# Covers: two-instances R18
@test "a step takes the caller's stdin, and no process is left behind" {
  run bash -c "echo hello | '${SANDBOX}' run --run '${RUN}' --kind plain -- cat"
  [[ "${output}" == hello ]]
  run step -- sh -c 'echo started; sleep 303 & sleep 304 &'
  [[ "${output}" == started ]]
  sleep 0.5
  run ! pgrep -f 'sleep 30[34]'
}

# Covers: two-instances R18
@test "end-run ends a running step with 137, and removes its folders and cgroup" {
  local ended=0 pid
  step -- sleep 60 &
  pid="$!"
  wait_for_step
  "${SANDBOX}" end-run "${RUN}"
  wait "${pid}" || ended="$?"
  [[ "${ended}" -eq 137 ]]
  [[ ! -e "/run/solibre/runs/${RUN}" ]]
  [[ ! -e "/sys/fs/cgroup/runs/${RUN}" ]]
}

# Covers: two-instances R18
@test "a step ended by a signal to its group leaves no record, folder or cgroup" {
  local pid
  setsid "${SANDBOX}" run --run "${RUN}" --kind plain -- sleep 60 &
  pid="$!"
  wait_for_step
  kill -TERM -- "-${pid}"
  wait "${pid}" || true
  [[ -z "$(ls "/run/solibre/runs/${RUN}/steps" 2>/dev/null)" ]]
  [[ -z "$(ls "/run/solibre/runs/${RUN}/tmp" 2>/dev/null)" ]]
  [[ -z "$(find "/sys/fs/cgroup/runs/${RUN}" -mindepth 1 -type d 2>/dev/null)" ]]
}

# Covers: two-instances R18
@test "a step's record and folders and its cgroup are gone when it ends" {
  step -- true
  [[ -z "$(ls "/run/solibre/runs/${RUN}/steps")" ]]
  [[ -z "$(ls "/run/solibre/runs/${RUN}/tmp")" ]]
  [[ -z "$(find "/sys/fs/cgroup/runs/${RUN}" -mindepth 1 -type d)" ]]
}

# Covers: two-instances R18
@test "the setup is not in the step's cgroup, and its state is on /run/solibre" {
  local cg pid
  step -- sleep 2 &
  wait_for_step
  cg="$(find "/sys/fs/cgroup/runs/${RUN}" -mindepth 1 -type d)"
  run cat "${cg}/cgroup.procs"
  for pid in ${output}; do
    [[ "$(cat "/proc/${pid}/comm")" != step-sandbox ]]
  done
  [[ -d "/run/solibre/runs/${RUN}/steps" ]]
  mountpoint -q /run/solibre
  wait
}

# Covers: two-instances R19
@test "/tmp is private to a step, and a root step makes and opens a device node in it" {
  step -- sh -c 'echo a >/tmp/a'
  run step -- ls /tmp
  [[ -z "${output}" ]]
  # An open fails where mknod succeeds when /tmp is mounted nodev.
  run step -- sh -c 'mknod /tmp/n c 1 3 && echo x >/tmp/n && echo opened'
  [[ "${output}" == opened ]]
}

# Covers: two-instances R19
@test "a step's /tmp has the size asked, and allows exec only when asked" {
  run step --tmp 2097152,exec -- sh -c \
    'printf "#!/bin/sh\necho ran\n" >/tmp/s; chmod +x /tmp/s; /tmp/s; df -k /tmp | tail -1'
  [[ "${lines[0]}" == ran ]]
  [[ "${lines[1]}" == *2048* ]]
  run step --tmp 1048576 -- sh -c \
    'printf "#!/bin/sh\n" >/tmp/s; chmod +x /tmp/s; /tmp/s 2>&1'
  [[ "${output}" == *"Permission denied"* ]]
}

# Waits until a step of the run has hit its pids limit, or for five seconds.
wait_for_pids_limit_hit() {
  local tries
  for ((tries = 0; tries < 50; tries++)); do
    grep -qs 'max [1-9]' /sys/fs/cgroup/runs/"${RUN}"/*/pids.events && return 0
    sleep 0.1
  done
  return 0
}

# Covers: two-instances R21
@test "a default step holds Docker's default set in its bounding and effective sets, and no more" {
  run step -- sh -c 'grep -E "^Cap(Bnd|Prm|Eff|Inh|Amb):" /proc/self/status'
  expect_default_caps
}

# Covers: two-instances R21
@test "the helper tests hold only CAP_SETUID, CAP_SETGID and CAP_SETPCAP" {
  run step --caps setuid,setgid,setpcap -- grep -E '^Cap(Bnd|Prm|Eff)' /proc/self/status
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == CapPrm:*00000000000001c0 ]]
  [[ "${lines[1]}" == CapEff:*00000000000001c0 ]]
  [[ "${lines[2]}" == CapBnd:*00000000000001c0 ]]
}

# Covers: two-instances R21
@test "the device folder tests hold only CAP_CHOWN" {
  run step --caps chown -- grep -E '^Cap(Bnd|Prm|Eff)' /proc/self/status
  [[ "${lines[0]}" == CapPrm:*0000000000000001 ]]
  [[ "${lines[1]}" == CapEff:*0000000000000001 ]]
  [[ "${lines[2]}" == CapBnd:*0000000000000001 ]]
}

# Covers: two-instances R21, R22
@test "the display tests run as display with no capability and no_new_privs" {
  run step --caps none --user 1000:1000 --no-new-privs -- sh -c \
    'id -u; grep -cE "^Cap(Bnd|Prm|Eff|Inh|Amb):.0000000000000000$" /proc/self/status; grep NoNewPrivs /proc/self/status'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == 1000 ]]
  [[ "${lines[1]}" == 5 ]]
  [[ "${lines[2]}" == NoNewPrivs:*1 ]]
}

# Covers: two-instances R21
@test "no step holds CAP_SYS_ADMIN, and one asking for it is refused" {
  run step -- sh -c 'grep CapEff /proc/self/status'
  local mask="${output##*$'\t'}"
  [[ $(((0x${mask} >> 21) & 1)) -eq 0 ]]
  run step --caps default+net_admin -- sh -c 'grep CapEff /proc/self/status'
  mask="${output##*$'\t'}"
  [[ $(((0x${mask} >> 12) & 1)) -eq 1 ]]
  [[ $(((0x${mask} >> 21) & 1)) -eq 0 ]]
  run step --caps default+sys_admin -- true
  [[ "${status}" -eq 125 ]]
}

# Covers: two-instances R23
@test "a step has the pids limit and the processors asked, the processors at most the machine's" {
  run step --pids 4096 --cpus 4 -- sh -c \
    "cat /sys/fs/cgroup/runs/${RUN}/*/pids.max /sys/fs/cgroup/runs/${RUN}/*/cpu.max"
  [[ "${lines[0]}" -eq 4096 ]]
  [[ "${lines[1]}" == "$(($(nproc) < 4 ? $(nproc) : 4))00000 100000" ]]
  run step --pids 100 --cpus 9999 -- sh -c "cat /sys/fs/cgroup/runs/${RUN}/*/cpu.max"
  [[ "${output}" == "$(($(nproc) * 100000)) 100000" ]]
}

# Covers: gate-speed-3 R22
@test "the call that makes a run's cgroup gives it its weight, and later steps leave it" {
  local cg="/sys/fs/cgroup/runs/${RUN}"
  run step --weight 10 -- true
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${cg}/cpu.weight")" -eq 10 ]]
  run step --weight 77 -- true
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${cg}/cpu.weight")" -eq 10 ]]
  run step -- true
  [[ "$(cat "${cg}/cpu.weight")" -eq 10 ]]
}

# Covers: gate-speed-3 R22, R23
@test "a step without a weight leaves the run's cgroup at the default weight" {
  run step -- true
  [[ "$(cat "/sys/fs/cgroup/runs/${RUN}/cpu.weight")" -eq 100 ]]
}

# Covers: gate-speed-3 R22
@test "a weight that is not a whole number from 1 to 10000 is refused with 125 before anything changes" {
  local value
  for value in 0 10001 -5 05 1.5 abc ''; do
    run step --weight "${value}" -- true
    [[ "${status}" -eq 125 ]]
    [[ ! -e "/sys/fs/cgroup/runs/${RUN}" ]]
  done
  run step --weight 10000 -- true
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "/sys/fs/cgroup/runs/${RUN}/cpu.weight")" -eq 10000 ]]
}

# Covers: gate-speed-3 R22, R32
@test "weight makes the run's cgroup when missing and sets its weight, and refuses other values" {
  local cg="/sys/fs/cgroup/runs/${RUN}"
  run "${SANDBOX}" weight --run "${RUN}" 10
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${cg}/cpu.weight")" -eq 10 ]]
  run "${SANDBOX}" weight --run "${RUN}" 100
  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${cg}/cpu.weight")" -eq 100 ]]
  run "${SANDBOX}" weight --run "${RUN}" 0
  [[ "${status}" -eq 125 ]]
  run "${SANDBOX}" weight --run "${RUN}" 10001
  [[ "${status}" -eq 125 ]]
  run "${SANDBOX}" weight --run "${RUN}"
  [[ "${status}" -eq 125 ]]
  [[ "$(cat "${cg}/cpu.weight")" -eq 100 ]]
}

# Covers: two-instances R23
@test "a fork bomb in a step is contained while another step forks" {
  local other
  step --pids 64 -- bash -c '
    n=0
    while [ "${n}" -lt 400 ]; do
      sleep 20 &
      n=$((n + 1))
    done 2>/dev/null
    sleep 3' &
  other="$!"
  wait_for_pids_limit_hit
  run step -- sh -c '
    n=0
    while [ "${n}" -lt 100 ]; do
      sleep 1 &
      n=$((n + 1))
    done
    echo started=${n}
    cat /sys/fs/cgroup/runs/*/*/pids.events'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"started=100"* ]]
  # The bomb hit the limit of 64 while this step forked its 100.
  [[ "${output}" == *"max "[1-9]* ]]
  wait "${other}" || true
}

# Covers: two-instances R23
@test "a step's pids limit is not raisable from inside" {
  run step --pids 100 -- sh -c '
    for f in /sys/fs/cgroup/runs/*/*/pids.max; do echo 99999 >"${f}" 2>&1; done
    cat /sys/fs/cgroup/runs/*/*/pids.max'
  [[ "${output}" == *"Read-only file system"* ]]
  [[ "${output}" == *100 ]]
}

# Covers: two-instances R24
@test "a step reaches no network but a loopback of its own" {
  run step -- sh -c 'tail -n +2 /proc/net/route | wc -l; grep -c "^ *lo:" /proc/net/dev; grep -c "^ *eth" /proc/net/dev'
  [[ "${lines[0]}" -eq 0 ]]
  [[ "${lines[1]}" -eq 1 ]]
  [[ "${lines[2]}" -eq 0 ]]
}

# Covers: two-instances R23
@test "a step whose cgroup can't be made is refused, not run without limits" {
  run fresh '
    step-sandbox init --seed none
    mount -t tmpfs -o ro tmpfs /sys/fs/cgroup/runs
    step-sandbox run --run r3 --kind plain -- echo ran'
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == *"step-sandbox: cannot make the cgroup of run r3" ]]
  [[ "${output}" != *ran* ]]
}

# Covers: two-instances R9
@test "a seed step is refused in a checkout's container, and so is the shared tree" {
  run "${SANDBOX}" run --run "${RUN}" --kind seed -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: seed steps run only in the shared instance" ]]
  run step --tree shared -- true
  [[ "${status}" -eq 125 ]]
  [[ "${output}" == "step-sandbox: tree shared is the shared instance" ]]
}

# Covers: two-instances R20
@test "a read-only step can't write /os, and a locked-down step can't write the build tree or the store" {
  run instance '
    s --os ro -- sh -c "touch /os/x 2>&1"
    s --os ro --obj ro --store ro -- sh -c \
      "touch /os/build/obj/x 2>&1; touch /store/x 2>&1"
    true'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"Read-only file system"*"Read-only file system"*"Read-only file system"* ]]
}

# Covers: two-instances R20
@test "a step with the build tree writes it, and one with the store writes it but not seed/ or amd64/" {
  run instance '
    s --os ro --obj rw -- sh -c "touch /os/build/obj/x && echo obj-ok"
    s --os ro --store rw -- sh -c "
      touch /store/seed/x 2>&1
      touch /store/amd64/x 2>&1
      touch /store/stage && rm /store/stage && echo store-ok"
    ls /work/obj'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == obj-ok ]]
  [[ "${lines[1]}" == *"Read-only file system" ]]
  [[ "${lines[2]}" == *"Read-only file system" ]]
  [[ "${lines[3]}" == store-ok ]]
  [[ "${lines[4]}" == x ]]
}

# Covers: two-instances R20
@test "a step's writes outside its mounts go to a root of its own, and are gone when it ends" {
  run instance '
    s -- sh -c "echo a >/var/tmp/a; echo b >/root/b; echo c >/etc/c"
    s -- sh -c "ls /var/tmp; ls /root/b /etc/c 2>&1"
    ls /root/b /etc/c 2>&1'
  [[ "${#lines[@]}" -eq 4 ]]
  [[ "${lines[0]}" == *"/root/b"*"No such file"* ]]
  [[ "${lines[1]}" == *"/etc/c"*"No such file"* ]]
  [[ "${lines[2]}" == *"/root/b"*"No such file"* ]]
  [[ "${lines[3]}" == *"/etc/c"*"No such file"* ]]
}

# Covers: two-instances R20
@test "a step's /var/tmp is not the one of a step running beside it" {
  local other
  step -- sh -c 'echo a >/var/tmp/a && echo written; sleep 4' \
    >"${BATS_TEST_TMPDIR}/written" &
  other="$!"
  wait_for_step
  for _ in {1..100}; do
    grep -q written "${BATS_TEST_TMPDIR}/written" && break
    sleep 0.1
  done
  grep -q written "${BATS_TEST_TMPDIR}/written"
  run step -- ls -A /var/tmp
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
  wait "${other}" || true
}

# Covers: two-instances R20
@test "a step sees /proc/sys and the cgroup tree read-only" {
  run instance '
    s -- sh -c "echo x >/proc/sys/kernel/domainname 2>&1; touch /sys/fs/cgroup/x 2>&1"'
  [[ "${output}" == *"Read-only file system"*"Read-only file system"* ]]
}

# Covers: two-instances R11
@test "a vendor folder is read-only at the package's src, and a link in the store can't bind another tree" {
  run instance '
    mkdir -p /store/vendor/pins-1
    echo pinned >/store/vendor/pins-1/file
    ln -s /etc /store/vendor/evil
    s --vendor src/a=pins-1 -- sh -c "cat /os/src/a/src/file; touch /os/src/a/src/x 2>&1"
    s --vendor src/b=evil -- true'
  [[ "${lines[0]}" == pinned ]]
  [[ "${lines[1]}" == *"Read-only file system" ]]
  [[ "${lines[2]}" == "step-sandbox: refused path: /store/vendor/evil resolves outside /store/vendor" ]]
}

# Covers: two-instances R11
@test "the tidy cache is writable, and a link out of it, to the store's seed trees too, is refused" {
  run instance '
    mkdir -p /store/tidy-cache /store/seed
    s --tidy -- sh -c "touch /tidy-cache/x && echo tidy-ok"
    rm -r /store/tidy-cache
    ln -s /etc /store/tidy-cache
    s --tidy -- true
    rm /store/tidy-cache
    ln -s /store/seed /store/tidy-cache
    s --tidy -- true'
  [[ "${lines[0]}" == tidy-ok ]]
  [[ "${lines[1]}" == "step-sandbox: refused path: /store/tidy-cache resolves outside /store/tidy-cache" ]]
  [[ "${lines[2]}" == "step-sandbox: refused path: /store/tidy-cache resolves outside /store/tidy-cache" ]]
}

# Covers: two-instances R20
@test "a folder of the tree and one of the work volume are bound where asked, made when missing" {
  run instance '
    mkdir -p /work/scratch/tree/a
    echo hi >/work/scratch/tree/a/f
    s --tree-bind a=/os/b --work-bind mutants=/os/mutants -- sh -c "
      cat /os/b/f
      touch /os/mutants/m"
    ls /work/mutants
    ln -s /etc /work/scratch/tree/evil
    s --tree-bind evil=/os/b -- true'
  [[ "${lines[0]}" == hi ]]
  [[ "${lines[1]}" == m ]]
  [[ "${lines[2]}" == "step-sandbox: refused path: /work/scratch/tree/evil resolves outside /work/scratch/tree" ]]
}

# Covers: two-instances R20
@test "a step's root has its upper in the run's scratch folder, or in memory when asked" {
  run instance '
    s -- findmnt --noheadings --output OPTIONS --mountpoint /
    s --root memory -- findmnt --noheadings --output OPTIONS --mountpoint /'
  [[ "${lines[0]}" == *"upperdir=/work/scratch/steps/r/"* ]]
  [[ "${lines[0]}" == *redirect_dir=on* ]]
  [[ "${lines[1]}" == *"upperdir=/run/solibre/runs/r/mem/"* ]]
}

# Covers: two-instances R38
@test "an amd64 step runs over a root from the store, and a missing one is refused" {
  run instance '
    mkdir -p /store/amd64/h1
    for f in /bin/sh /usr/bin/setpriv \
      $(ldd /bin/sh /usr/bin/setpriv | grep -o "/[^ :]*" | sort -u); do
      cp -L --parents "${f}" /store/amd64/h1
    done
    s --root amd64:h1 -- sh -c "test ! -e /usr/local/libexec && echo amd64-root"
    s --root amd64:nothere -- true'
  [[ "${lines[0]}" == amd64-root ]]
  [[ "${lines[1]}" == "step-sandbox: no amd64 root /store/amd64/nothere" ]]
}

# Covers: step-log R5, R20
@test "log appends a line to the step log, and makes its folder when missing" {
  run fresh '
    step-sandbox init --seed none
    test ! -e /work/logs
    step-sandbox log "[2026-12-05 10:00:00] start: a"
    step-sandbox log "[2026-12-05 10:00:01] ok: a (1 s)"
    cat /work/logs/steps.log'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == '[2026-12-05 10:00:00] start: a' ]]
  [[ "${lines[1]}" == '[2026-12-05 10:00:01] ok: a (1 s)' ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

# Covers: step-log R5
@test "six writers of 100 starts and ends each leave 1,200 whole lines" {
  run fresh '
    step-sandbox init --seed none
    for w in 1 2 3 4 5 6; do
      (
        n=0
        while [ "${n}" -lt 100 ]; do
          n=$((n + 1))
          step-sandbox log "[2026-12-05 10:00:00] start: w${w} ${n}"
          step-sandbox log "[2026-12-05 10:00:00] ok: w${w} ${n} (0 s)"
        done
      ) &
    done
    wait
    log=/work/logs/steps.log
    wc -l <"${log}"
    grep -c "^\[2026-12-05 10:00:00\] \(start: w[1-6] [0-9]*\|ok: w[1-6] [0-9]* (0 s)\)$" \
      "${log}"'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" -eq 1200 ]]
  [[ "${lines[1]}" -eq 1200 ]]
}

# Covers: step-log R8
@test "a line that would take the log past 4 MiB moves it over steps.log.1 and starts a new log" {
  run fresh '
    step-sandbox init --seed none
    mkdir -p /work/logs
    echo old >/work/logs/steps.log.1
    head -c 4194289 /dev/zero | tr "\0" x >/work/logs/steps.log
    echo >>/work/logs/steps.log
    wc -c </work/logs/steps.log
    step-sandbox log "[2026-12-05 10:00:00] start: a"
    wc -c </work/logs/steps.log.1
    cat /work/logs/steps.log'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" -eq 4194290 ]]
  [[ "${lines[1]}" -eq 4194290 ]]
  [[ "${lines[2]}" == '[2026-12-05 10:00:00] start: a' ]]
  [[ "${#lines[@]}" -eq 3 ]]
}

# Covers: step-log R8
@test "a line that fills the log to exactly 4 MiB is appended, not rotated" {
  run fresh '
    step-sandbox init --seed none
    mkdir -p /work/logs
    head -c 4194272 /dev/zero | tr "\0" x >/work/logs/steps.log
    echo >>/work/logs/steps.log
    step-sandbox log "[2026-12-05 10:00:00] start: a"
    wc -c </work/logs/steps.log
    test ! -e /work/logs/steps.log.1'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" -eq 4194304 ]]
}

# Covers: step-log R8
@test "writers across the 4 MiB boundary lose no line" {
  run fresh '
    step-sandbox init --seed none
    mkdir -p /work/logs
    head -c 4193999 /dev/zero | tr "\0" x >/work/logs/steps.log
    echo >>/work/logs/steps.log
    for w in 1 2 3 4 5 6; do
      (
        n=0
        while [ "${n}" -lt 20 ]; do
          n=$((n + 1))
          step-sandbox log "[2026-12-05 10:00:00] start: w${w} ${n}"
        done
      ) &
    done
    wait
    cat /work/logs/steps.log.1 /work/logs/steps.log | wc -l
    cat /work/logs/steps.log.1 /work/logs/steps.log | grep -c "^\[2026"'
  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" -eq 121 ]]
  [[ "${lines[1]}" -eq 120 ]]
}

# Covers: step-log R1
@test "a step's start line is written before it runs, with the host's time, and its end line when it ends" {
  run instance '
    log=/work/logs/steps.log
    s --log-name n1 --log-at 1764928800 --log-zone 3600 -- sleep 2 &
    sleep 1
    cat "${log}"
    wait
    cat "${log}"
    s --log-name n2 --log-at 1764928800 --log-zone 0 -- false
    tail -n 2 "${log}"'
  [[ "${lines[0]}" == '[2025-12-05 11:00:00] start: n1' ]]
  [[ "${lines[1]}" == '[2025-12-05 11:00:00] start: n1' ]]
  [[ "${lines[2]}" =~ ^\[2025-12-05\ 11:00:0([2-3])\]\ ok:\ n1\ \(([2-3])\ s\)$ ]]
  [[ "${BASH_REMATCH[1]}" == "${BASH_REMATCH[2]}" ]]
  [[ "${lines[3]}" == '[2025-12-05 10:00:00] start: n2' ]]
  [[ "${lines[4]}" == '[2025-12-05 10:00:00] ==> n2 failed (0 s)' ]]
}

# Covers: step-log R6
@test "a step ended by INT, TERM, HUP or its run's cgroup.kill gets a failed end line" {
  run instance '
    exec 2>/dev/null
    log=/work/logs/steps.log
    for sig in INT TERM HUP; do
      timeout -s "${sig}" 1 step-sandbox run --run r --kind plain \
        --tree copy:/work/scratch/tree --log-name "n-${sig}" \
        --log-at 1764928800 --log-zone 0 -- sleep 30
    done
    step-sandbox run --run r --kind plain --tree copy:/work/scratch/tree \
      --log-name n-kill --log-at 1764928800 --log-zone 0 -- sleep 30 &
    sleep 1
    step-sandbox end-run r
    wait
    sed "s/ ([0-9]* s)//" "${log}"'
  [[ "${lines[0]}" == '[2025-12-05 10:00:00] start: n-INT' ]]
  [[ "${lines[1]}" == *'==> n-INT failed' ]]
  [[ "${lines[2]}" == '[2025-12-05 10:00:00] start: n-TERM' ]]
  [[ "${lines[3]}" == *'==> n-TERM failed' ]]
  [[ "${lines[4]}" == '[2025-12-05 10:00:00] start: n-HUP' ]]
  [[ "${lines[5]}" == *'==> n-HUP failed' ]]
  [[ "${lines[6]}" == '[2025-12-05 10:00:00] start: n-kill' ]]
  [[ "${lines[7]}" == *'==> n-kill failed' ]]
}

# Covers: step-log R6
@test "end-run returns only after the end lines of its steps are written" {
  run instance '
    exec 2>/dev/null
    for n in 1 2 3; do
      step-sandbox run --run r --kind plain --tree copy:/work/scratch/tree \
        --log-name "n${n}" --log-at 1764928800 --log-zone 0 -- sleep 30 &
    done
    sleep 1
    step-sandbox end-run r
    grep -c "==> n. failed" /work/logs/steps.log
    wait'
  [[ "${lines[0]}" -eq 3 ]]
}

# Covers: step-log R6
@test "a step whose setup alone was killed with SIGKILL keeps its start line alone, and end-run does not wait for it" {
  run instance '
    exec 2>/dev/null
    step-sandbox run --run r --kind plain --tree copy:/work/scratch/tree \
      --log-name n-lost --log-at 1764928800 --log-zone 0 -- sleep 30 &
    setup=$!
    sleep 1
    kill -KILL "${setup}"
    SECONDS=0
    step-sandbox end-run r
    echo "waited ${SECONDS}"
    sleep 1
    cat /work/logs/steps.log'
  [[ "${lines[0]}" == 'waited 0' ]]
  [[ "${lines[1]}" == '[2025-12-05 10:00:00] start: n-lost' ]]
  [[ "${#lines[@]}" -eq 2 ]]
}

# Covers: step-log R7
@test "a step whose log line can't be written runs as it would unlogged, with its own status" {
  run instance '
    mkdir -p /work
    echo not-a-folder >/work/logs
    s --log-name n1 --log-at 1764928800 --log-zone 0 -- sh -c "echo out; exit 3"
    echo "status $?"'
  [[ "${output}" == $'out\nstatus 3' ]]
}

# Covers: step-log R13, R20
@test "log-read prints steps.log.1 then steps.log, either missing, and nothing when neither exists" {
  run fresh '
    step-sandbox init --seed none
    step-sandbox log-read
    echo "status $?"
    mkdir -p /work/logs
    echo previous >/work/logs/steps.log.1
    step-sandbox log-read
    echo current >/work/logs/steps.log
    step-sandbox log-read
    rm /work/logs/steps.log.1
    step-sandbox log-read'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == $'status 0\nprevious\nprevious\ncurrent\ncurrent' ]]
}
