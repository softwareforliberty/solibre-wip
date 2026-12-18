# shellcheck shell=bash
#
# The smoke test's serial session over two FIFOs, <base>.in to the guest and
# <base>.out from it (R37). Source it: it defines functions and variables only.
#
# Globals it sets: SESSION_LOG, SESSION_FD, SESSION_READER, SESSION_PID (the
# process whose exit ends a wait), SESSION_RAW (a step's output, as the log
# holds it but for the carriage returns) and SESSION_OUT (the same, with the
# terminal control sequences removed too).
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh.
#
# Guides: languages/BASH

readonly SESSION_PROMPT='bash-5.3# '
# What ends a wait without a prompt: a boot failure or a panic.
readonly SESSION_STOPS=('init: error:' 'Kernel panic')
# The seconds between two looks at the log (a test may make it shorter).
readonly SESSION_POLL="${SESSION_POLL:-0.25}"

SESSION_LOG=""
SESSION_FD=""
SESSION_READER=""
SESSION_PID=""
SESSION_RAW=""
SESSION_OUT=""

#######################################
# Start reading the guest's output into a log, and open the way in.
# Globals:
#   SESSION_FD
#   SESSION_LOG
#   SESSION_PID
#   SESSION_READER
# Arguments:
#   The FIFO base, the log to write, and the pid of the guest's process.
#######################################
session::open() {
  SESSION_LOG="$2"
  SESSION_PID="$3"
  : >"${SESSION_LOG}"
  cat -- "$1.out" >>"${SESSION_LOG}" &
  SESSION_READER=$!
  exec {SESSION_FD}<>"$1.in"
}

#######################################
# Send input to the guest.
# Globals:
#   SESSION_FD
# Arguments:
#   A printf format and its arguments.
#######################################
session::send() {
  # shellcheck disable=SC2059 # The caller's format is the point.
  printf -- "$@" >&"${SESSION_FD}"
}

#######################################
# Print the log's size in bytes: where the next step's output starts.
# Globals:
#   SESSION_LOG
#######################################
session::offset() {
  wc -c <"${SESSION_LOG}" | tr -d ' '
}

#######################################
# Print the text without its carriage returns and terminal control sequences
# (ESC [ ... final byte).
# Arguments:
#   The text.
#######################################
session::strip() {
  local text
  # The x keeps the end of the text as it is: sed may add a newline, and the
  # command substitution drops trailing ones.
  local sequence=$'s/\x1b\\[[0-9;?]*[ -/]*[@-~]//g'
  text="$(printf '%sx' "$1" | LC_ALL=C sed -e $'s/\r//g' -e "${sequence}")"
  printf '%s' "${text%x}"
}

#######################################
# Print the first of the prompt and the stop texts in the log after an
# offset, or nothing.
# Globals:
#   SESSION_LOG
#   SESSION_PROMPT
#   SESSION_STOPS
# Arguments:
#   The offset.
#######################################
session::first_event() {
  local stop args=(-e "${SESSION_PROMPT}")
  for stop in "${SESSION_STOPS[@]}"; do
    args+=(-e "${stop}")
  done
  tail -c "+$(($1 + 1))" "${SESSION_LOG}" \
    | LC_ALL=C grep -a -m 1 -o -F "${args[@]}" | head -n 1 || true
}

#######################################
# Wait for the prompt in the output after a byte offset, looking at the log
# every SESSION_POLL seconds. Stops early when the guest's process ends or
# the output shows a boot failure or a panic before any prompt. Keeps the
# output up to the prompt, or all there is when it fails, in SESSION_RAW and
# SESSION_OUT; text after the prompt, such as kernel messages, is left out.
# Globals:
#   SESSION_LOG
#   SESSION_OUT
#   SESSION_PID
#   SESSION_PROMPT
#   SESSION_RAW
# Arguments:
#   The offset, and the seconds to wait.
# Returns:
#   0 when the prompt appeared, 1 otherwise.
#######################################
session::await() {
  local offset="$1" first found=1
  local deadline=$((SECONDS + $2 + 1)) polls
  # Whichever runs out first ends the wait: the polls, which do not count
  # the time each look takes, or the clock.
  polls="$(awk -v s="$2" -v p="${SESSION_POLL}" 'BEGIN { print int(s / p) }')"
  while :; do
    first="$(session::first_event "${offset}")"
    [[ -z "${first}" ]] || break
    if ! kill -0 "${SESSION_PID}" 2>/dev/null; then
      # The reader may not have caught up with the last of the output.
      sleep "${SESSION_POLL}"
      first="$(session::first_event "${offset}")"
      break
    fi
    ((polls-- > 0 && SECONDS < deadline)) || break
    sleep "${SESSION_POLL}"
  done
  [[ "${first}" != "${SESSION_PROMPT}" ]] || found=0
  session::capture "${offset}" "${found}"
  return "${found}"
}

#######################################
# Keep the output after an offset in SESSION_RAW and SESSION_OUT, cut at the
# prompt when there is one.
# Globals:
#   SESSION_LOG
#   SESSION_OUT
#   SESSION_PROMPT
#   SESSION_RAW
# Arguments:
#   The offset, and 0 when the output holds the prompt.
#######################################
session::capture() {
  SESSION_RAW="$(
    tail -c "+$(($1 + 1))" "${SESSION_LOG}" | tr -d '\r'
    echo x
  )"
  SESSION_RAW="${SESSION_RAW%x}"
  if (($2 == 0)); then
    SESSION_RAW="${SESSION_RAW%%"${SESSION_PROMPT}"*}"
  fi
  SESSION_OUT="$(
    session::strip "${SESSION_RAW}"
    echo x
  )"
  SESSION_OUT="${SESSION_OUT%x}"
}

#######################################
# Wait for the reader to end, which it does when the guest's process closes
# the output FIFO, then keep all the output after an offset in SESSION_RAW
# and SESSION_OUT, prompt and all.
# Globals:
#   SESSION_READER
# Arguments:
#   The offset.
#######################################
session::drain() {
  wait "${SESSION_READER}" 2>/dev/null || true
  SESSION_READER=""
  session::capture "$1" 1
}

#######################################
# Stop the reader and close the way in.
# Globals:
#   SESSION_FD
#   SESSION_READER
#######################################
session::close() {
  if [[ -n "${SESSION_READER}" ]]; then
    kill "${SESSION_READER}" 2>/dev/null || true
    wait "${SESSION_READER}" 2>/dev/null || true
    SESSION_READER=""
  fi
  if [[ -n "${SESSION_FD}" ]]; then
    exec {SESSION_FD}>&-
    SESSION_FD=""
  fi
}
