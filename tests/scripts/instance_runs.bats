# Covers: two-instances R16, R26, R34
#
# Holds and runs: what a run holds and empties, the line it prints while it
# waits, a holder that is killed, the mutex that keeps two takers from acting
# on one dead holder, a command that joins a run, and what close ends, with the
# fake docker and real processes.
#
# The variables the support file's setup makes are read here, and the scripts
# the tests give Instance are single-quoted, to be expanded by its shell.
# shellcheck disable=SC2154,SC2016

bats_require_minimum_version 1.5.0

load instance_support

setup() {
  instance_setup
  name="$(instance_context "${checkout}" | sed -n 2p)"
  container="$(instance_container "${name}")"
  have_shared
  have_image
  have_volume "${container}" "${checkout}"
  have_container "${container}" true "${FAKE_TAG}" "${checkout}"
  locks="$(git -C "${checkout}" rev-parse --absolute-git-dir)/solibre-instance"
}

# Starts a script in the background that opens what it is told, writes its pid
# and run id, and waits for the file go before it ends. Waits for it to be up.
# Arguments:
#   The script's first lines, a name for its files.
holder() {
  (
    inst "$1
      echo \"\$\$\" >'${work}/$2.pid'; echo \"\${INSTANCE_RUN}\" >'${work}/$2.run'
      touch '${work}/$2.up'
      for _ in {1..600}; do [[ -e '${work}/go' ]] && break; sleep 0.05; done" \
      >"${work}/$2.out" 2>"${work}/$2.err"
    echo $? >"${work}/$2.status"
  ) &
  for _ in {1..600}; do
    [[ -e "${work}/$2.up" ]] && break
    sleep 0.05
  done
}

# Succeeds when a file of this name has appeared. Arguments: the file.
done_with() {
  [[ -e "${work}/$1.status" ]]
}

# Waits for the file go's holders to end: every background job.
finish() {
  touch "${work}/go"
  wait
}

# Prints the records of a hold, one a line. Arguments: the hold's name.
records() {
  ls "${locks}/$1" 2>/dev/null || true
}

# Covers: two-instances R16, R26
@test "a run holds the checkout's folders exclusively and its container shared, and empties its own" {
  holder 'instance::open run' one

  [[ "$(records scratch-checkout)" == "$(cat "${work}/one.run").exclusive" ]]
  [[ "$(records container)" == "$(cat "${work}/one.run").shared" ]]
  read -r script pid start <"${locks}/scratch-checkout/$(cat "${work}/one.run").exclusive"
  [[ "${script}" == bash && "${pid}" == "$(cat "${work}/one.pid")" ]]
  [[ -n "${start}" ]]
  [[ -n "$(logged "exec ${container} .*step-sandbox empty /work/scratch/checkout$")" ]]
  [[ -z "$(logged "exec ${container} .*empty /work/(obj|gate|audit|mutants|coverage|reports)")" ]]
  finish
  [[ "$(cat "${work}/one.status")" -eq 0 ]]
  [[ -z "$(records scratch-checkout)$(records container)" ]]
}

# Covers: two-instances R26
@test "an audit run also holds and empties mutants, coverage and reports" {
  holder 'instance::open run --audit' one

  for folder in mutants coverage reports; do
    [[ -n "$(records "${folder}")" ]]
    [[ -n "$(logged "exec ${container} .*step-sandbox empty /work/${folder}$")" ]]
  done
  finish
}

# Covers: two-instances R16
@test "a run that needs a folder another run holds waits, printing R16's line once, and goes on when it ends" {
  holder 'instance::open run' one
  (
    inst 'instance::open run; echo second' >"${work}/two.out" 2>"${work}/two.err"
    echo $? >"${work}/two.status"
  ) &
  sleep 1
  [[ ! -e "${work}/two.status" ]]

  finish

  [[ "$(cat "${work}/two.out")" == second ]]
  [[ "$(cat "${work}/two.status")" -eq 0 ]]
  [[ "$(grep -c '^waiting for ' "${work}/two.err")" -eq 1 ]]
  grep -qx "waiting for /work/scratch/checkout: in use by bash (pid $(cat "${work}/one.pid"))" "${work}/two.err"
}

# Covers: step-log R2
@test "a wait for a held folder is a timed item, ok once the hold is taken, and a hold taken at once is none" {
  local sandbox=/usr/local/libexec/solibre/step-sandbox
  run_inst 'instance::open run; echo first'
  [[ "${status}" -eq 0 ]]
  [[ -z "$(logged "exec .* log .* wait ")" ]]

  holder 'instance::open run' one
  (
    inst 'instance::open run; echo second' >"${work}/two.out" 2>"${work}/two.err"
    echo $? >"${work}/two.status"
  ) &
  wait_for_text two.err 'waiting for /work/scratch/checkout'
  finish

  [[ "$(cat "${work}/two.status")" -eq 0 ]]
  pid="$(cat "${work}/one.pid")"
  [[ "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] start: wait [0-9]+\.[0-9]+ [0-9]+-[0-9]+ /work/scratch/checkout held by bash pid ${pid}$" | wc -l)" -eq 1 ]]
  [[ "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ok: wait [0-9]+\.[0-9]+ [0-9]+-[0-9]+ /work/scratch/checkout held by bash pid ${pid} \([0-9]+ s\)$" | wc -l)" -eq 1 ]]
  grep -qx "waiting for /work/scratch/checkout: in use by bash (pid ${pid})" "${work}/two.err"
}

# Covers: step-log R2, R6
@test "a run ended by a signal while it waits for a hold writes the wait's failed end line" {
  local sandbox=/usr/local/libexec/solibre/step-sandbox
  holder 'instance::open run' one
  inst_bg two 'instance::open run; echo second'
  wait_for_text two.err 'waiting for /work/scratch/checkout'

  interrupt two TERM
  wait_for_end two
  finish

  [[ "$(cat "${work}/two.status")" -eq 143 ]]
  [[ "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ==> wait [0-9]+\.[0-9]+ [0-9]+-[0-9]+ /work/scratch/checkout held by bash pid [0-9]+ failed \([0-9]+ s\)$" | wc -l)" -eq 1 ]]
  [[ -z "$(logged "exec ${container} ${sandbox} log \[[0-9: -]+\] ok: wait ")" ]]
}

# Covers: two-instances R26
@test "a command holds no fixed folder, so a run starts while one is open, without waiting" {
  holder 'instance::open command' shell

  run_inst 'instance::open run; echo ran'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == ran ]]
  [[ "${stderr}" != *waiting* ]]
  finish
}

# Covers: two-instances R16
@test "a holder killed with kill -9 has let go: the next run goes on without waiting, and each record of the dead run is reaped once" {
  holder 'instance::open run' one
  kill -9 "$(cat "${work}/one.pid")"
  wait || true

  run_inst 'instance::open run; echo ran'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == ran ]]
  [[ "${stderr}" != *waiting* ]]
  [[ "$(logged "exec ${container} .*end-run $(cat "${work}/one.run")$" | wc -l)" -eq 2 ]]
  [[ -z "$(records scratch-checkout)" ]]
}

# Covers: two-instances R16; shared-store R6
@test "a dead run whose folders could not be removed is reaped with R6's line, once for each record" {
  holder 'instance::open run' one
  kill -9 "$(cat "${work}/one.pid")"
  wait || true

  FAKE_EXIT_ON='end-run=1' run_inst 'instance::open run; echo ran'

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == ran ]]
  [[ "$(grep -c "^cleanup: could not remove the scratch folders of run $(cat "${work}/one.run") in ${container}\$" <<<"${stderr}")" -eq 2 ]]
}

# Covers: two-instances R16
@test "a dead run is reaped by the next open of another name, and its folders go with its records" {
  holder 'instance::open run --audit' one
  kill -9 "$(cat "${work}/one.pid")"
  wait || true
  [[ -n "$(records mutants)" ]]

  run_inst 'instance::open command'

  [[ "${status}" -eq 0 ]]
  [[ -z "$(records mutants)$(records coverage)$(records reports)$(records scratch-checkout)$(records container | grep -F "$(cat "${work}/one.run")")" ]]
  [[ "$(logged "exec ${container} .*end-run $(cat "${work}/one.run")$" | wc -l)" -ge 1 ]]
}

# Covers: two-instances R16
@test "two takers reap each record of a dead holder once" {
  holder 'instance::open run' one
  kill -9 "$(cat "${work}/one.pid")"
  wait || true

  for _ in 1 2 3; do
    (inst 'instance::open run' >/dev/null 2>&1) &
  done
  wait

  [[ "$(logged "exec ${container} .*end-run $(cat "${work}/one.run")$" | wc -l)" -eq 2 ]]
}

# Covers: two-instances R16
@test "a taker killed while it holds the mutex blocks no one" {
  mkdir -p "${locks}"
  # A process that holds the kernel lock of the hold's mutex, as a taker does.
  perl -MFcntl=:flock -e '
    open(my $lock, ">>", $ARGV[0]) or exit 1;
    flock($lock, LOCK_EX) or exit 1;
    open(my $ready, ">", $ARGV[1]) or exit 1; close($ready);
    sleep 60;
  ' "${locks}/scratch-checkout.lock" "${work}/mutex-held" &
  taker=$!
  for _ in {1..600}; do
    [[ -e "${work}/mutex-held" ]] && break
    sleep 0.05
  done
  (
    inst 'instance::open run; echo ran' >"${work}/two.out" 2>&1
    echo $? >"${work}/two.status"
  ) &
  sleep 1
  [[ ! -e "${work}/two.status" ]]

  kill -9 "${taker}"
  wait

  [[ "$(cat "${work}/two.out")" == ran ]]
}

# Covers: two-instances R16
@test "a mutex's holder that is alive keeps others out until it ends: no record is read or written meanwhile" {
  mkdir -p "${locks}"
  perl -MFcntl=:flock -e '
    open(my $lock, ">>", $ARGV[0]) or exit 1;
    flock($lock, LOCK_EX) or exit 1;
    open(my $ready, ">", $ARGV[1]) or exit 1; close($ready);
    select(undef, undef, undef, 1.5);
  ' "${locks}/scratch-checkout.lock" "${work}/mutex-held" &
  for _ in {1..600}; do
    [[ -e "${work}/mutex-held" ]] && break
    sleep 0.05
  done
  started="${SECONDS}"

  run_inst 'instance::open run; echo ran'
  wait

  [[ "${output}" == ran ]]
  [[ "$((SECONDS - started))" -ge 1 ]]
}

# Covers: two-instances R16
@test "a joined run's holds are those of the run, and a nested open run takes none" {
  run_inst 'instance::open run
    before="$(find "${XDG_STATE_HOME}" -type f | sort; ls -R "$(git rev-parse --absolute-git-dir)/solibre-instance")"
    out="$(bash -c "source \"'"${scripts}"'/lib/instance/instance.bash\"; instance::open run; echo \"\${INSTANCE_RUN}\"")"
    after="$(find "${XDG_STATE_HOME}" -type f | sort; ls -R "$(git rev-parse --absolute-git-dir)/solibre-instance")"
    [[ "${before}" == "${after}" ]] || { echo holds changed; exit 1; }
    echo "${out}" "${INSTANCE_RUN}"'

  [[ "${status}" -eq 0 ]]
  [[ "${stderr}" != *waiting* ]]
  read -r joined parent <<<"${output}"
  [[ "${joined}" == "${parent}" ]]
  [[ -n "${parent}" ]]
}

# Covers: two-instances R34
@test "close ends the run's cgroup and drops its holds, on a normal end, a failed one and a signal" {
  for how in 'true' 'false' 'kill -TERM $$; sleep 5' 'kill -INT $$; sleep 5'; do
    : >"${fake}/log"
    rm -rf "${locks}"

    run_inst "instance::open run; echo \"\${INSTANCE_RUN}\" >'${work}/run.id'; ${how}"

    [[ -n "$(logged "exec ${container} .*step-sandbox end-run $(cat "${work}/run.id")$")" ]]
    [[ -z "$(find "${locks}" -type f ! -name "*.lock" 2>/dev/null)" ]]
  done
}

# Covers: two-instances R34
@test "a command that ends the run twice ends it once: close is safe to call again" {
  run_inst 'instance::open run; instance::close; instance::close'

  [[ "${status}" -eq 0 ]]
  [[ "$(logged 'exec .*end-run ' | wc -l)" -eq 1 ]]
}
