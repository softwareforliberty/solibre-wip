# Covers: console-shell R37
#
# The smoke test's serial session against a fake peer: the test holds both
# FIFOs open for reading and writing, as QEMU does, writes what the guest
# would print to <base>.out and reads what the session sent from <base>.in.
# A `sleep` stands for QEMU.

setup() {
  export SESSION_POLL=0.02
  work="$(mktemp -d)"
  base="${work}/serial"
  mkfifo "${base}.in" "${base}.out"
  exec {guest_in}<>"${base}.in"
  sleep 60 &
  qemu=$!
  # shellcheck source=scripts/serial-session.sh
  source scripts/serial-session.sh
  session::open "${base}" "${work}/log" "${qemu}"
  # Opened once the reader has the other end, and by this shell alone, so that
  # closing it ends the reader as QEMU's exit does.
  exec {guest_out}>"${base}.out"
}

teardown() {
  session::close
  kill "${qemu}" 2>/dev/null || true
  exec {guest_out}>&- {guest_in}>&-
  rm -rf "${work}"
}

# Prints what the guest says.
# shellcheck disable=SC2059 # The caller's format is the point.
say() {
  printf "$@" >&"${guest_out}"
}

# Waits until the log holds $1 bytes, or fails after about five seconds: the
# reader copies the guest's output into the log a moment after it is said.
await_log_size() {
  local tries=250
  while [[ "$(session::offset)" -lt "$1" ]]; do
    ((tries-- > 0)) || return 1
    sleep 0.02
  done
}

@test "the prompt is the text of Bash's default prompt for uid 0" {
  [[ "${SESSION_PROMPT}" == 'bash-5.3# ' ]]
}

@test "the output before the prompt is kept, without the prompt" {
  say 'hello\r\nbash-5.3# '

  session::await 0 3

  [[ "${SESSION_OUT}" == $'hello\n' ]]
  [[ "${SESSION_RAW}" == $'hello\n' ]]
}

@test "text after the prompt on its line is left out" {
  say 'out\r\nbash-5.3# [    1.234] kernel: something\r\n'

  session::await 0 3

  [[ "${SESSION_OUT}" == $'out\n' ]]
}

@test "the raw output keeps the escape sequences the stripped output drops" {
  say '\033[?2004hhello\033[0m\r\nbash-5.3# '

  session::await 0 3

  [[ "${SESSION_RAW}" == $'\033[?2004hhello\033[0m\n' ]]
  [[ "${SESSION_OUT}" == $'hello\n' ]]
}

@test "a prompt before the offset does not count" {
  say 'bash-5.3# '
  session::await 0 3
  offset="$(session::offset)"
  say 'partial output'

  run session::await "${offset}" 1

  [[ "${status}" -eq 1 ]]
}

@test "the output is read from the offset on" {
  say 'first\r\nbash-5.3# '
  session::await 0 3
  offset="$(session::offset)"
  say 'second\r\nbash-5.3# '

  session::await "${offset}" 3

  [[ "${SESSION_OUT}" == $'second\n' ]]
}

@test "the offset is the log's size in bytes" {
  say 'abcdef'
  await_log_size 6

  [[ "$(session::offset)" == 6 ]]
}

@test "a prompt that comes while waiting is found" {
  (sleep 0.3 && say 'late\r\nbash-5.3# ') 3>&- &
  writer=$!

  session::await 0 5
  wait "${writer}"

  [[ "${SESSION_OUT}" == $'late\n' ]]
}

@test "no prompt in time fails, keeping the output so far" {
  say 'still working\r\n'

  session::await 0 1 && found=0 || found=$?

  [[ "${found}" -eq 1 ]]
  [[ "${SESSION_OUT}" == $'still working\n' ]]
}

@test "the end of the guest's process stops the wait at once" {
  kill "${qemu}"
  start=${SECONDS}

  run session::await 0 30

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 5))
}

@test "a prompt written just before the process ended is still found" {
  say 'bye\r\nbash-5.3# '
  kill "${qemu}"

  session::await 0 30

  [[ "${SESSION_OUT}" == $'bye\n' ]]
}

@test "a boot failure stops the wait at once" {
  say 'init: error: cannot mount\r\n'
  start=${SECONDS}

  run session::await 0 30

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 5))
}

@test "a kernel panic stops the wait at once" {
  say 'Kernel panic - not syncing: Attempted to kill init!\r\n'
  start=${SECONDS}

  run session::await 0 30

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 5))
}

@test "a prompt that comes before a panic is the prompt" {
  say 'ok\r\nbash-5.3# Kernel panic - not syncing\r\n'

  session::await 0 3

  [[ "${SESSION_OUT}" == $'ok\n' ]]
}

@test "a boot failure before the offset does not stop a later wait" {
  say 'init: error: old\r\n'
  await_log_size 18
  offset="$(session::offset)"
  say 'fine\r\nbash-5.3# '

  session::await "${offset}" 3

  [[ "${SESSION_OUT}" == $'fine\n' ]]
}

@test "output that is not text is searched and kept as bytes" {
  say 'fw\000\377\r\nbash-5.3# '

  session::await 0 3

  [[ "${SESSION_OUT}" == $'fw\377\n' ]]
}

@test "the wait is bounded by the clock as well as by the polls" {
  # A look that takes a second, as a loaded host's might: the polls alone
  # would allow 100 seconds.
  sleep() { command sleep 1; }
  start=${SECONDS}

  run session::await 0 2

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 6))
}

@test "draining waits for the guest to close its output and keeps all of it" {
  say 'one\r\nbash-5.3# two\r\n'
  exec {guest_out}>&-
  session::drain 0

  [[ "${SESSION_RAW}" == $'one\nbash-5.3# two\n' ]]
  [[ -z "${SESSION_READER}" ]]
}

@test "stripping drops carriage returns and escape sequences" {
  run session::strip $'a\r\n\033[?2004hb\033[1;31mc\033[0m\033[Hd'

  [[ "${output}" == $'a\nbcd' ]]
}

@test "stripping keeps the text between sequences as it is" {
  run session::strip 'plain: text; [brackets] and ?'

  [[ "${output}" == 'plain: text; [brackets] and ?' ]]
}

@test "what the session sends reaches the guest, formatted" {
  session::send 'echo %s\r' hi

  read -r -t 2 -u "${guest_in}" -d $'\r' sent

  [[ "${sent}" == 'echo hi' ]]
}

@test "closing the session stops the reader" {
  reader="${SESSION_READER}"

  session::close

  run kill -0 "${reader}"
  [[ "${status}" -ne 0 ]]
}
