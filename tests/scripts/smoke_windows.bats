# Covers: scene-workers R66
#
# The smoke test's window helpers against a stand-in for the session's
# `step_line` that sets SESSION_OUT from ${work}/reply, and for the QMP
# library, which records what it is asked to do.

setup() {
  work="$(mktemp -d)"
  export SMOKE_POLL=0.01 FRAME_CLICK_HOLD=0 FRAME_CLICK_GAP=0 FRAME_CLICKS=3
  export MOVE_SETTLE=0 MOVE_STEP_GAP=0 MOVE_RECORD_SECONDS=0
  SMOKE_FACTOR=1
  SMOKE_SCREEN_W=1280
  SMOKE_SCREEN_H=800
  DISPLAY_RUNTIME=/runtime
  PIDOF='pidof_() { :; }'
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::middle() { echo "796 488"; }
  # shellcheck source=scripts/smoke-display.sh
  source scripts/smoke-display.sh
  # shellcheck source=scripts/smoke-windows.sh
  source scripts/smoke-windows.sh
  printf '81 1 40 72 320 200 0 ok One\n82 2 72 104 320 200 1 unresponsive Two words\n' \
    >"${work}/reply"
}

teardown() {
  rm -rf "${work}"
}

# shellcheck disable=SC2329 # The sourced script calls them.
step_line() {
  echo "$1" >>"${work}/lines"
  SESSION_OUT="$(cat "${work}/reply")"
}
# shellcheck disable=SC2329
qmp::move_abs() { echo "move $1 $2" >>"${work}/qmp"; }
# shellcheck disable=SC2329
qmp::button() { echo "button $1" >>"${work}/qmp"; }

@test "the record is read into one line per window, and titles keep their spaces" {
  smoke::windows

  [[ "$(smoke::titles | paste -sd, -)" == "One,Two words" ]]
  [[ "$(smoke::wfield 'Two words' 8)" == unresponsive ]]
  [[ "$(smoke::wfield One 1)" == 81 ]]
  [[ -z "$(smoke::wfield Missing 1)" ]]
}

@test "lines that are not records are left out" {
  printf 'prompt\n81 1 40 72 320 200 0 ok One\nnoise\n' >"${work}/reply"

  smoke::windows

  [[ "$(smoke::titles)" == One ]]
}

@test "a part of a window is a point from its content box, scaled by the boot's factor" {
  smoke::windows

  [[ "$(smoke::wpoint One button)" == "116 146" ]]
  [[ "$(smoke::wpoint One field)" == "200 198" ]]
  [[ "$(smoke::wpoint One close)" == "56 58" ]]
  [[ "$(smoke::wpoint One title)" == "200 58" ]]
  [[ "$(smoke::wpoint One blank)" == "48 172" ]]
  SMOKE_FACTOR=2
  [[ "$(smoke::wpoint One button)" == "192 220" ]]
  [[ "$(smoke::wpoint One blank)" == "56 272" ]]
}

@test "an unknown part or window has no point" {
  smoke::windows

  run smoke::wpoint One elbow
  [[ "${status}" -ne 0 ]]
  run smoke::wpoint Missing button
  [[ "${status}" -ne 0 ]]
}

@test "clicking a window part moves there, then presses and releases" {
  smoke::click_window One close

  [[ "$(cat "${work}/qmp")" == $'move 56 58\nbutton true\nbutton false' ]]
}

@test "a state is awaited, and a window that is not listed is gone" {
  smoke::await_state 'Two words' unresponsive 1
  smoke::await_state Missing gone 1
  run smoke::await_state One gone 1
  [[ "${status}" -ne 0 ]]
  run smoke::await_state Missing ok 1
  [[ "${status}" -ne 0 ]]
}

# Covers: scene-workers R40
@test "a column of a window is awaited until the record shows its value" {
  smoke::windows
  first="$(smoke::wfield One 3)"

  smoke::await_field One 3 "${first}" 1
  run smoke::await_field One 3 "$((first + 1))" 0
  [[ "${status}" -ne 0 ]]
  run smoke::await_field Missing 3 "${first}" 0
  [[ "${status}" -ne 0 ]]
}

# Runs the line the rest sends to the guest over a folder that holds a core
# and both helpers that began `$1` clock ticks after boot, at 1200.50 seconds
# of uptime, with no waiting.
rest_in_a_guest() {
  step_has_line() { :; }
  smoke::rest_display || true
  local line pid name
  line="$(tail -n 1 "${work}/lines")"
  echo "1200.50 100.00" >"${work}/proc-uptime"
  mkdir -p "${work}/proc"
  cp "${work}/proc-uptime" "${work}/proc/uptime"
  # The core is pid 7, the device helper pid 8 and the process helper pid 9,
  # all begun at tick `$1`.
  for pid in 7 8 9; do
    name=display-core
    [[ "${pid}" -eq 8 ]] && name=device-helper
    [[ "${pid}" -eq 9 ]] && name=process-helper
    mkdir -p "${work}/proc/${pid}"
    echo "${name}" >"${work}/proc/${pid}/comm"
    echo "${pid} (x) S 1 1 1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 $1 0" \
      >"${work}/proc/${pid}/stat"
  done
  run bash -c "sleep() { :; }; ${line//\/virtual\/processes/${work}/proc}"
}

@test "the rest waits until the core and the helpers have run 11 seconds, in clock ticks" {
  # Started at 1189.50 seconds: it has run exactly 1100 ticks.
  rest_in_a_guest 118950
  [[ "${output}" == *rested* ]]
  grep -q 'display-core device-helper process-helper' "${work}/lines"
}

@test "the rest does not pass a core or helper that has run less than 11 seconds" {
  # Started at 1189.51 seconds: 1099 ticks.
  rest_in_a_guest 118951
  [[ "${output}" != *rested* ]]
}

@test "the top window's button gets the frame time clicks" {
  smoke::click_top_window_button

  [[ "$(grep -c '^button true' "${work}/qmp")" -eq 3 ]]
  [[ "$(head -n 1 "${work}/qmp")" == "move 148 178" ]]
}

@test "with no window listed, the top window's clicks do nothing" {
  : >"${work}/reply"

  smoke::click_top_window_button

  [[ ! -e "${work}/qmp" ]]
}
