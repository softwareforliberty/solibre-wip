# Covers: display-core R39, R45
#
# The smoke test's QMP session against a fake monitor: the test holds both
# FIFOs open as QEMU does. The monitor greets, then answers each command line
# with an event and a return, or with an error for a command that holds
# "fail", and writes each line it read to ${work}/commands. A command that
# holds "silent" gets no answer. A screendump command writes a PPM file.

setup() {
  export QMP_POLL=0.02 QMP_TIMEOUT=2
  work="$(mktemp -d)"
  base="${work}/qmp"
  mkfifo "${base}.in" "${base}.out"
  : >"${work}/commands"
  monitor &
  monitor_pid=$!
  # shellcheck source=scripts/qmp-session.sh
  source scripts/qmp-session.sh
}

teardown() {
  qmp::close
  kill "${monitor_pid}" 2>/dev/null || true
  rm -rf "${work}"
}

# The fake monitor: it greets, then answers lines until it is killed.
monitor() {
  local line file
  exec {to_client}>"${base}.out" {from_client}<>"${base}.in"
  printf '{"QMP": {"version": {}, "capabilities": ["oob"]}}\n' >&"${to_client}"
  while IFS= read -r line <&"${from_client}"; do
    printf '%s\n' "${line}" >>"${work}/commands"
    case "${line}" in
      *silent*) ;;
      *fail*)
        printf '{"error": {"class": "GenericError", "desc": "no"}}\n' \
          >&"${to_client}"
        ;;
      *screendump*)
        file="${line#*\"filename\":\"}"
        printf 'P6\n2 1\n255\nabcdef' >"${file%%\"*}"
        printf '{"return": {}}\n' >&"${to_client}"
        ;;
      *)
        printf '{"timestamp": {"seconds": 1}, "event": "RTC_CHANGE"}\n' \
          >&"${to_client}"
        printf '{"return": {}}\n' >&"${to_client}"
        ;;
    esac
  done
}

# Prints the commands the monitor has read, one JSON line each, once $1 of
# them are there.
commands_after() {
  local tries=250
  while (($(wc -l <"${work}/commands") < $1)); do
    ((tries-- > 0)) || return 1
    sleep 0.02
  done
  cat "${work}/commands"
}

@test "open reads the greeting and negotiates capabilities" {
  qmp::open "${base}" "${work}/log"

  [[ "$(commands_after 1)" == '{"execute":"qmp_capabilities"}' ]]
}

@test "open fails when QEMU never greets" {
  kill "${monitor_pid}"
  wait "${monitor_pid}" 2>/dev/null || true

  status=0
  qmp::open "${base}" "${work}/log" || status=$?
  [[ "${status}" -eq 1 ]]
}

@test "execute skips events and keeps the reply" {
  qmp::open "${base}" "${work}/log"

  qmp::execute '{"execute":"query-status"}'

  [[ "${QMP_REPLY}" == '{"return": {}}' ]]
}

@test "execute fails on an error reply, keeping it" {
  qmp::open "${base}" "${work}/log"

  status=0
  qmp::execute '{"execute":"fail"}' || status=$?
  [[ "${status}" -eq 1 ]]
  [[ "${QMP_REPLY}" == '{"error"'* ]]
}

@test "execute fails when no reply comes in time" {
  qmp::open "${base}" "${work}/log"

  status=0
  qmp::execute '{"execute":"silent"}' || status=$?
  [[ "${status}" -eq 1 ]]

  [[ "${QMP_REPLY}" == timeout ]]
}

@test "a reply is the one after the command, not an older one" {
  qmp::open "${base}" "${work}/log"
  qmp::execute '{"execute":"one"}'

  status=0
  qmp::execute '{"execute":"fail"}' || status=$?
  [[ "${status}" -eq 1 ]]

  [[ "${QMP_REPLY}" == '{"error"'* ]]
}

@test "screendump writes a P6 PPM at the file" {
  qmp::open "${base}" "${work}/log"

  qmp::screendump "${work}/dump.ppm"

  [[ "$(head -c 2 "${work}/dump.ppm")" == P6 ]]
  [[ "$(commands_after 2 | tail -n 1)" == "{\"execute\":\"screendump\",\"arguments\":{\"filename\":\"${work}/dump.ppm\"}}" ]]
}

@test "key presses and releases the key, with no device by default" {
  qmp::open "${base}" "${work}/log"

  qmp::key a

  local sent
  sent="$(commands_after 2 | tail -n 1)"
  [[ "${sent}" == '{"execute":"input-send-event","arguments":{"events":'* ]]
  [[ "${sent}" == *'"down":true,"key":{"type":"qcode","data":"a"}'*'"down":false,"key":{"type":"qcode","data":"a"}'* ]]
  [[ "${sent}" != *device* ]]
}

@test "key with a device names the graphics device" {
  qmp::open "${base}" "${work}/log"

  qmp::key x gpu0

  [[ "$(commands_after 2 | tail -n 1)" == *'"arguments":{"device":"gpu0","events":['* ]]
}

@test "key_state holds or releases one key" {
  qmp::open "${base}" "${work}/log"

  qmp::key_state shift true gpu0
  qmp::key_state shift false

  local sent
  sent="$(commands_after 3)"
  [[ "${sent}" == *'"device":"gpu0","events":[{"type":"key","data":{"down":true,"key":{"type":"qcode","data":"shift"}}}]'* ]]
  [[ "${sent}" == *'"arguments":{"events":[{"type":"key","data":{"down":false,'* ]]
}

@test "move_abs maps a pixel linearly onto the tablet's 0 to 32767 range" {
  qmp::open "${base}" "${work}/log"

  qmp::move_abs 320 200 1280 800
  qmp::move_abs 0 0 1280 800
  qmp::move_abs 1280 800 1280 800
  qmp::move_abs 1 1 1280 800

  local sent
  sent="$(commands_after 5)"
  [[ "$(sed -n 2p <<<"${sent}")" == *'"axis":"x","value":8192'*'"axis":"y","value":8192'* ]]
  [[ "$(sed -n 3p <<<"${sent}")" == *'"axis":"x","value":0'*'"axis":"y","value":0'* ]]
  [[ "$(sed -n 4p <<<"${sent}")" == *'"axis":"x","value":32767'*'"axis":"y","value":32767'* ]]
  [[ "$(sed -n 5p <<<"${sent}")" == *'"axis":"x","value":26'*'"axis":"y","value":41'* ]]
}

@test "a mapped pixel reads back as the same pixel through libinput's scaling" {
  local px count=1 width=1280 value
  qmp::open "${base}" "${work}/log"

  for px in 1 2 3 319 320 640 1279; do
    qmp::move_abs "${px}" 0 "${width}" 800
    count=$((count + 1))
    value="$(commands_after "${count}" | tail -n 1 \
      | sed 's/.*"axis":"x","value":\([0-9]*\).*/\1/')"
    ((value * width / 32768 == px))
  done
}

@test "move_abs with a device sends it to that device's tablets" {
  qmp::open "${base}" "${work}/log"

  qmp::move_abs 10 10 100 100 gpu0

  [[ "$(commands_after 2 | tail -n 1)" == *'"device":"gpu0"'* ]]
}

@test "move_rel sends relative axes, with no device by default" {
  qmp::open "${base}" "${work}/log"

  qmp::move_rel 200 -5

  local sent
  sent="$(commands_after 2 | tail -n 1)"
  [[ "${sent}" == *'{"type":"rel","data":{"axis":"x","value":200}},{"type":"rel","data":{"axis":"y","value":-5}}'* ]]
  [[ "${sent}" != *device* ]]
}

# Covers: toolkit-demo R71
@test "wheel_down presses and releases one notch of the wheel, with no device by default" {
  qmp::open "${base}" "${work}/log"

  qmp::wheel_down
  qmp::wheel_down gpu0

  local sent
  sent="$(commands_after 3)"
  [[ "$(sed -n 2p <<<"${sent}")" == *'{"type":"btn","data":{"down":true,"button":"wheel-down"}},{"type":"btn","data":{"down":false,"button":"wheel-down"}}'* ]]
  [[ "$(sed -n 2p <<<"${sent}")" != *device* ]]
  [[ "$(sed -n 3p <<<"${sent}")" == *'"device":"gpu0"'* ]]
}

@test "button presses and releases the left button" {
  qmp::open "${base}" "${work}/log"

  qmp::button true
  qmp::button false gpu0

  local sent
  sent="$(commands_after 3)"
  [[ "$(sed -n 2p <<<"${sent}")" == *'{"type":"btn","data":{"down":true,"button":"left"}}'* ]]
  [[ "$(sed -n 3p <<<"${sent}")" == *'"device":"gpu0"'*'"down":false'* ]]
}

@test "close stops the reader and the way in" {
  qmp::open "${base}" "${work}/log"

  qmp::close

  [[ -z "${QMP_READER}" && -z "${QMP_FD}" ]]
  qmp::close
}
