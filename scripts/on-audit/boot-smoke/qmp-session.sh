# shellcheck shell=bash
#
# The smoke test's QMP session over two FIFOs, <base>.in to QEMU and
# <base>.out from it (display-core R45). Source it: it defines functions and
# variables only.
#
# The optional device id of the input functions is a graphics device's, such as
# run-boot-qemu.sh's `gpu0`, never a keyboard's: QMP's `input-send-event` with
# a `device` reaches the keyboards bound to that graphics device by `display=`,
# and without one the newest unbound handler, which is the PS/2 keyboard and,
# for `rel`, the PS/2 mouse. A `rel` event does not move the USB tablet.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh, on-audit/boot-smoke/display-
#          screendumps.sh.
#
# Globals it sets: QMP_LOG, QMP_FD, QMP_READER and QMP_REPLY (the last reply).
#
# Guides: languages/BASH

# The tablet's absolute axes run from 0 to this value across the screen.
readonly QMP_AXIS_MAX=32767
# libinput scales an absolute value by this many steps per screen.
readonly QMP_AXIS_STEPS=32768
# The seconds between two looks at the log (a test may make it shorter), and
# the seconds a greeting or a reply may take.
readonly QMP_POLL="${QMP_POLL:-0.05}"
readonly QMP_TIMEOUT="${QMP_TIMEOUT:-10}"

QMP_LOG=""
QMP_FD=""
QMP_READER=""
QMP_REPLY=""

#######################################
# Start reading QEMU's output into a log, open the way in, wait for the
# greeting and negotiate capabilities.
# Globals:
#   QMP_FD
#   QMP_LOG
#   QMP_READER
# Arguments:
#   The FIFO base, and the log to write.
# Returns:
#   0 when QMP accepted the capabilities.
#######################################
qmp::open() {
  local waited=0
  QMP_LOG="$2"
  : >"${QMP_LOG}"
  cat -- "$1.out" >>"${QMP_LOG}" &
  QMP_READER=$!
  exec {QMP_FD}<>"$1.in"
  until grep -q '"QMP"' "${QMP_LOG}"; do
    ((waited++ < QMP_TIMEOUT * 20)) || return 1
    sleep "${QMP_POLL}"
  done
  qmp::execute '{"execute":"qmp_capabilities"}'
}

#######################################
# Send one command and wait for its return or error line, skipping events.
# Globals:
#   QMP_FD
#   QMP_LOG
#   QMP_REPLY
# Arguments:
#   The command as JSON.
# Returns:
#   0 for a return, 1 for an error or a timeout.
#######################################
qmp::execute() {
  local offset waited=0
  offset="$(wc -c <"${QMP_LOG}")"
  printf '%s\n' "$1" >&"${QMP_FD}"
  while ((waited++ < QMP_TIMEOUT * 20)); do
    QMP_REPLY="$(tail -c "+$((offset + 1))" "${QMP_LOG}" \
      | grep -m 1 -e '^{"return"' -e '^{"error"' || true)"
    if [[ -n "${QMP_REPLY}" ]]; then
      [[ "${QMP_REPLY}" == '{"return"'* ]]
      return
    fi
    sleep "${QMP_POLL}"
  done
  QMP_REPLY="timeout"
  return 1
}

#######################################
# Write a PPM screendump at the screen's size.
# Arguments:
#   The file to write.
#######################################
qmp::screendump() {
  qmp::execute \
    "{\"execute\":\"screendump\",\"arguments\":{\"filename\":\"$1\"}}"
}

#######################################
# Send input events.
# Arguments:
#   The events as comma-separated JSON, and optionally the graphics device.
#######################################
qmp::send() {
  local device=""
  if [[ -n "${2:-}" ]]; then
    device="\"device\":\"$2\","
  fi
  qmp::execute "{\"execute\":\"input-send-event\",\"arguments\":{${device}\"events\":[$1]}}"
}

#######################################
# Press and release a key by its QMP name (a, ret, backspace).
# Arguments:
#   The key, and optionally the graphics device.
#######################################
qmp::key() {
  local key="{\"type\":\"qcode\",\"data\":\"$1\"}"
  qmp::send "{\"type\":\"key\",\"data\":{\"down\":true,\"key\":${key}}},{\"type\":\"key\",\"data\":{\"down\":false,\"key\":${key}}}" "${2:-}"
}

#######################################
# Hold or release a key.
# Arguments:
#   The key, true or false, and optionally the graphics device.
#######################################
qmp::key_state() {
  qmp::send "{\"type\":\"key\",\"data\":{\"down\":$2,\"key\":{\"type\":\"qcode\",\"data\":\"$1\"}}}" "${3:-}"
}

#######################################
# Print where a pixel is on the tablet's axis: the least value libinput's
# scaling reads back as that pixel.
# Arguments:
#   The pixel and the screen's size along the axis.
#######################################
qmp::axis_value() {
  local value=$((($1 * QMP_AXIS_STEPS + $2 - 1) / $2))
  echo "$((value > QMP_AXIS_MAX ? QMP_AXIS_MAX : value))"
}

#######################################
# Move the tablet to a pixel of the screen.
# Arguments:
#   x and y in pixels, the screen's width and height, and optionally the
#   graphics device.
#######################################
qmp::move_abs() {
  local x y
  x="$(qmp::axis_value "$1" "$3")"
  y="$(qmp::axis_value "$2" "$4")"
  qmp::send "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":${x}}},{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":${y}}}" "${5:-}"
}

#######################################
# Move a relative pointer by an offset.
# Arguments:
#   dx and dy, and optionally the graphics device.
#######################################
qmp::move_rel() {
  qmp::send "{\"type\":\"rel\",\"data\":{\"axis\":\"x\",\"value\":$1}},{\"type\":\"rel\",\"data\":{\"axis\":\"y\",\"value\":$2}}" "${3:-}"
}

#######################################
# Press or release the left button.
# Arguments:
#   true or false, and optionally the graphics device.
#######################################
qmp::button() {
  qmp::send "{\"type\":\"btn\",\"data\":{\"down\":$1,\"button\":\"left\"}}" "${2:-}"
}

#######################################
# Turn the wheel one notch down: a press and a release of the wheel button.
# Arguments:
#   Optionally the graphics device.
#######################################
qmp::wheel_down() {
  qmp::send '{"type":"btn","data":{"down":true,"button":"wheel-down"}},{"type":"btn","data":{"down":false,"button":"wheel-down"}}' "${1:-}"
}

#######################################
# Stop the reader and close the way in.
# Globals:
#   QMP_FD
#   QMP_READER
#######################################
qmp::close() {
  if [[ -n "${QMP_READER}" ]]; then
    kill "${QMP_READER}" 2>/dev/null || true
    wait "${QMP_READER}" 2>/dev/null || true
    QMP_READER=""
  fi
  if [[ -n "${QMP_FD}" ]]; then
    exec {QMP_FD}>&-
    QMP_FD=""
  fi
}
