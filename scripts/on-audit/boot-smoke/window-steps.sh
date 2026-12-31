# shellcheck shell=bash
# shellcheck disable=SC2034,SC2154 # boot-smoke-test-qemu.sh uses what it sets.
# shellcheck disable=SC2016 # The guest expands the variables of the lines it sends.
#
# The smoke test's window steps (scene-workers R66): the windows `One` and
# `Two` that the first display step starts, their workers and test clients, and
# what happens when a worker or an app is killed, stopped or closed. Source it
# after display-screendumps.sh: it uses step_line and the guest functions and
# references there. display-screendumps.sh's frame time step uses its record
# functions, which are found when it runs.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh, on-audit/boot-smoke/desktop-
#          rows.sh.
#
# Guides: languages/BASH

# The window record as the guest printed it, one line per window, bottom to
# top: pid, id, x, y, width, height, focused, state, input count, settled
# count, title (the spec's Window record).
WINDOWS=""
# The record's columns before the title, and a line that is a record line.
readonly WINDOW_COLUMNS=10
readonly WINDOW_LINE='^[0-9]+ [0-9]+ -?[0-9]+ -?[0-9]+ [0-9]+ [0-9]+ [01] (ok|not-responding|unresponsive) [0-9]+ [0-9]+ '
# A part of a test client window, in logical units from its content box's top
# left (the spec's Test client window and Decorations): the centres of the
# button, the field and the close button, a title bar point, and the blank
# place left of the other window's frame and clear of the button and field.
readonly WINDOW_BUTTON_X=76
readonly WINDOW_BUTTON_Y=74
readonly WINDOW_FIELD_X=160
readonly WINDOW_FIELD_Y=126
readonly WINDOW_CLOSE_X=16
readonly WINDOW_CLOSE_Y=-14
readonly WINDOW_BLANK_X=8
readonly WINDOW_BLANK_Y=100
# `Two`'s field in the same units: its left, top, width and height.
readonly WINDOW_FIELD_LEFT=16
readonly WINDOW_FIELD_TOP=108
readonly WINDOW_FIELD_WIDTH=288
readonly WINDOW_FIELD_HEIGHT=36
# System Settings' window: its title in the record, where a drag leaves its
# content box in logical units, and the seconds its start, its drag and its
# record may take (system-settings Smoke test).
readonly SETTINGS_TITLE="System Settings"
readonly SETTINGS_PLACE_X=840
readonly SETTINGS_PLACE_Y=120
readonly SETTINGS_START_SECONDS="${SETTINGS_START_SECONDS:-30}"
# The seconds a state may take to show in the record, a stuck worker's window
# to be marked, a restarted worker's to be back, and a closed window to go.
readonly WORKER_BACK_SECONDS="${WORKER_BACK_SECONDS:-10}"
readonly STUCK_MARK_SECONDS="${STUCK_MARK_SECONDS:-3}"
readonly CLOSE_SECONDS="${CLOSE_SECONDS:-5}"
readonly FORCED_CLOSE_SECONDS="${FORCED_CLOSE_SECONDS:-6}"
# The pointer's steps when a window is moved: the pixels at scale 1 of each of
# the ten, and the seconds after each.
readonly MOVE_STEPS=10
readonly MOVE_STEP_UNITS=30
readonly MOVE_STEP_GAP="${MOVE_STEP_GAP:-0.1}"
readonly MOVE_SETTLE="${MOVE_SETTLE:-0.3}"
# The seconds the record may take to show a move: the core writes it at most
# once a second (display-core's window record), so a read just after the
# release may show an earlier step.
readonly MOVE_RECORD_SECONDS="${MOVE_RECORD_SECONDS:-3}"
# The most the core's log line may follow the kill's mark by, in microseconds,
# by the kernel log's own stamps.
readonly KILL_LOG_MICROSECONDS=2000000
# The seconds a killed helper has to be made again, and the seconds between two
# looks of the guest, which leaves each loop as soon as its condition holds.
readonly HELPER_BACK_SECONDS="${HELPER_BACK_SECONDS:-5}"
readonly HELPER_POLL="${HELPER_POLL:-0.2}"

#######################################
# Read the window record into WINDOWS.
# Globals:
#   DISPLAY_RUNTIME
#   SESSION_OUT
#   WINDOWS
#######################################
smoke::windows() {
  step_line "cat ${DISPLAY_RUNTIME}/core/windows" || return 1
  WINDOWS="$(grep -E "${WINDOW_LINE}" <<<"${SESSION_OUT}" || true)"
}

#######################################
# Print the titles of the record's windows, bottom to top, one a line.
# Globals:
#   WINDOWS
#   WINDOW_COLUMNS
#######################################
smoke::titles() {
  awk -v n="${WINDOW_COLUMNS}" '{ for (i = 1; i <= n; i++) sub(/^[^ ]+ /, ""); print }' \
    <<<"${WINDOWS}"
}

#######################################
# Print the record's line for the window with the title.
# Globals:
#   WINDOWS
#   WINDOW_COLUMNS
# Arguments:
#   The title.
#######################################
smoke::wline() {
  awk -v title="$1" -v n="${WINDOW_COLUMNS}" '{
      name = $0
      for (i = 1; i <= n; i++) sub(/^[^ ]+ /, "", name)
      if (name == title) { print; exit }
    }' <<<"${WINDOWS}"
}

#######################################
# Print one column of the record's line for the window with the title.
# Globals:
#   WINDOWS
# Arguments:
#   The title, and the column (1 pid, 2 id, 3 x, 4 y, 5 width, 6 height,
#   7 focused, 8 state, 9 input count, 10 settled count).
#######################################
smoke::wfield() {
  smoke::wline "$1" | awk -v column="$2" '{ print $column }'
}

#######################################
# Print "x y" in the boot's pixels of a part of a test client's window, from
# the record read last: the button, the field, the close button, the title
# bar or a blank place.
# Globals:
#   SMOKE_FACTOR
# Arguments:
#   The window's title and the part.
#######################################
smoke::wpoint() {
  local x y width factor="${SMOKE_FACTOR}"
  x="$(smoke::wfield "$1" 3)"
  y="$(smoke::wfield "$1" 4)"
  width="$(smoke::wfield "$1" 5)"
  [[ -n "${x}" && -n "${y}" ]] || return 1
  case "$2" in
    button) echo "$((x + WINDOW_BUTTON_X * factor)) $((y + WINDOW_BUTTON_Y * factor))" ;;
    field) echo "$((x + WINDOW_FIELD_X * factor)) $((y + WINDOW_FIELD_Y * factor))" ;;
    close) echo "$((x + WINDOW_CLOSE_X * factor)) $((y + WINDOW_CLOSE_Y * factor))" ;;
    title) echo "$((x + width / 2)) $((y + WINDOW_CLOSE_Y * factor))" ;;
    blank) echo "$((x + WINDOW_BLANK_X * factor)) $((y + WINDOW_BLANK_Y * factor))" ;;
    *) return 1 ;;
  esac
}

#######################################
# Print the region "x,y,w,h" of a test client's field in the boot's pixels,
# from the record read last.
# Globals:
#   SMOKE_FACTOR
# Arguments:
#   The window's title.
#######################################
smoke::field_region() {
  local x y factor="${SMOKE_FACTOR}"
  x="$(smoke::wfield "$1" 3)"
  y="$(smoke::wfield "$1" 4)"
  [[ -n "${x}" && -n "${y}" ]] || return 1
  echo "$((x + WINDOW_FIELD_LEFT * factor)),$((y + WINDOW_FIELD_TOP * factor)),$((WINDOW_FIELD_WIDTH * factor)),$((WINDOW_FIELD_HEIGHT * factor))"
}

#######################################
# Print "x y w h" of System Settings' switch in the boot's pixels: the box of
# settings-boxes.txt, which holds it at scale 2 from the window's content box,
# scaled to the boot and offset by the window's place in the record read last.
# Globals:
#   SMOKE_FACTOR
#   SMOKE_REFERENCES
# Outputs:
#   The box.
#######################################
smoke::settings_box() {
  local x y w h left top factor="${SMOKE_FACTOR}"
  read -r x y w h < <(awk '$1 == "switch" { print $2, $3, $4, $5; found = 1 }
    END { exit !found }' "${SMOKE_REFERENCES}/settings-boxes.txt") || return 1
  left="$(smoke::wfield "${SETTINGS_TITLE}" 3)"
  top="$(smoke::wfield "${SETTINGS_TITLE}" 4)"
  [[ -n "${left}" && -n "${top}" ]] || return 1
  echo "$((left + x * factor / 2)) $((top + y * factor / 2)) $((w * factor / 2)) $((h * factor / 2))"
}

#######################################
# Print "x y" at the middle of System Settings' switch, from the record read
# last.
#######################################
smoke::settings_middle() {
  local x y w h
  read -r x y w h < <(smoke::settings_box) || return 1
  echo "$((x + w / 2)) $((y + h / 2))"
}

#######################################
# Click the middle of System Settings' switch once, reading the record first.
#######################################
smoke::click_switch() {
  local x y
  smoke::windows || return 1
  read -r x y < <(smoke::settings_middle) || return 1
  smoke::click_at "${x}" "${y}"
}

#######################################
# Move the pointer to a pixel of the boot's screen.
# Arguments:
#   x and y.
#######################################
smoke::point_at() {
  qmp::move_abs "$1" "$2" "${SMOKE_SCREEN_W}" "${SMOKE_SCREEN_H}"
}

#######################################
# Move to a pixel and click there: a press and a release a tenth of a second
# apart.
# Arguments:
#   x and y.
#######################################
smoke::click_at() {
  smoke::point_at "$1" "$2" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true && sleep "${FRAME_CLICK_HOLD}" && qmp::button false
}

#######################################
# Click a part of a window, reading the record first.
# Arguments:
#   The window's title and the part.
#######################################
smoke::click_window() {
  local x y
  smoke::windows || return 1
  read -r x y < <(smoke::wpoint "$1" "$2") || return 1
  smoke::click_at "${x}" "${y}"
}

#######################################
# Succeed when the record shows the window in the state, waiting up to the
# seconds. A window that is not listed is in the state `gone`.
# Arguments:
#   The title, the state (ok, not-responding, unresponsive or gone) and the
#   seconds.
#######################################
smoke::await_state() {
  local deadline=$((SECONDS + $3)) state
  while :; do
    smoke::windows || return 1
    state="$(smoke::wfield "$1" 8)"
    [[ "${state:-gone}" == "$2" ]] && return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Succeed when the record shows the window `ok` under a worker other than the
# one named, waiting up to the seconds. The core writes the record at most
# once a second, so a read just after a kill may still show the killed worker
# as `ok`.
# Arguments:
#   The title, the killed worker's pid and the seconds.
#######################################
smoke::await_restarted() {
  local deadline=$((SECONDS + $3)) pid
  while :; do
    smoke::windows || return 1
    pid="$(smoke::wfield "$1" 1)"
    if [[ "$(smoke::wfield "$1" 8)" == ok && -n "${pid}" && "${pid}" != 0 &&
    "${pid}" != "$2" ]]; then
      return 0
    fi
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Wait until the record shows a window's column with the value, polling the
# record.
# Globals:
#   WINDOWS
# Arguments:
#   The title, the column, the value and the seconds.
#######################################
smoke::await_field() {
  local deadline=$((SECONDS + $4))
  while :; do
    smoke::windows || return 1
    [[ "$(smoke::wfield "$1" "$2")" == "$3" ]] && return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Print the name of the step that is running: the first step_ function in the
# call stack.
#######################################
smoke::step_name() {
  local name
  for name in "${FUNCNAME[@]}"; do
    if [[ "${name}" == step_* ]]; then
      echo "${name}"
      return 0
    fi
  done
  echo "unknown step"
}

#######################################
# Wait until the record shows a window's count column at the least, polling
# the record, and print the line that showed it.
# Globals:
#   WINDOWS
# Arguments:
#   The title, the column (9 input, 10 settled), the least count and the
#   seconds.
# Outputs:
#   The record's line, once the count is at the least.
#######################################
smoke::await_count() {
  local deadline=$((SECONDS + $4)) count
  while :; do
    smoke::windows || return 1
    count="$(smoke::wfield "$1" "$2")"
    if [[ -n "${count}" ]] && ((count >= $3)); then
      smoke::wline "$1"
      return 0
    fi
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Settle the window's app: note its settled count, send the settle request
# (SIGUSR1 to display-core), and wait until the record shows a higher count
# (steadier-speed-checks R13, R19). The failure line goes to stderr.
# Globals:
#   DEMO_SECONDS
#   PIDOF
#   WINDOWS
# Arguments:
#   The title, and what comes next, for the failure line: `input` or `stop`.
# Outputs:
#   The record's line that showed the count rise.
#######################################
smoke::settle() {
  local before
  smoke::windows || return 1
  before="$(smoke::wfield "$1" 10)"
  step_line "${PIDOF}; kill -USR1 \$(pidof_ display-core)" || return 1
  if ! smoke::await_count "$1" 10 $((${before:-0} + 1)) "${DEMO_SECONDS}"; then
    printf '%s: %s did not settle within %s s before its %s\n' \
      "$(smoke::step_name)" "$1" "${DEMO_SECONDS}" "$2" >&2
    return 1
  fi
}

#######################################
# Settle the window's app and print its input count from the record's line,
# for `smoke::await_input` to count from.
# Arguments:
#   The title, and what comes next, for the failure line: `input` or `stop`.
# Outputs:
#   The input count.
#######################################
smoke::noted_input() {
  local line noted
  line="$(smoke::settle "$@")" || return 1
  read -r _ _ _ _ _ _ _ _ noted _ <<<"${line}"
  printf '%s\n' "${noted}"
}

#######################################
# Wait until the record shows the window's input count risen by the counted
# events the flow sent since the settle that noted it (R13, R20). The failure
# line goes to stderr.
# Globals:
#   DEMO_SECONDS
# Arguments:
#   The title, the input count noted, and the counted events sent (a click
#   counts 2, a key 2, a wheel step none), and what comes next, for the
#   failure line (default `stop`).
#######################################
smoke::await_input() {
  if ! smoke::await_count "$1" 9 $(($2 + $3)) "${DEMO_SECONDS}" >/dev/null; then
    printf '%s: %s did not get its input within %s s before its %s\n' \
      "$(smoke::step_name)" "$1" "${DEMO_SECONDS}" "${4:-stop}" >&2
    return 1
  fi
}

#######################################
# Print the pids of the test clients, in the order they started: `One`'s then
# `Two`'s.
# Globals:
#   PIDOF
#   SESSION_OUT
#######################################
smoke::client_pids() {
  step_line "${PIDOF}; echo \"clients \$(pidof_ test-client | sort -n | paste -sd' ' -)\"" \
    || return 1
  sed -En 's/^clients ([0-9]+) ([0-9]+)$/\1 \2/p' <<<"${SESSION_OUT}"
}

#######################################
# Succeed when no process has the pid, looking every 0.2 s for up to a second
# after the line is sent (smoke-speed R11).
# Arguments:
#   The pid.
#######################################
smoke::await_gone() {
  local line='for try in 1 2 3 4 5; do'
  line+=" [ -e /virtual/processes/$1 ] || break; sleep 0.2; done;"
  line+=" [ -e /virtual/processes/$1 ] && echo alive || echo gone"
  step_line "${line}" && step_has_line gone
}

#######################################
# Wait until the running core and helpers have all run 11 seconds, in clock
# ticks (the core's and the helper's start times in their `stat` against the
# uptime), so that a step that ends either is not counted by init as a quick
# end (display-core R35; the spec's Smoke test).
# Globals:
#   PIDOF
#######################################
smoke::rest_display() {
  local line="${PIDOF}; rested() { local up p f;"
  line+=' read -r up _ </virtual/processes/uptime; up=${up/./};'
  line+=' for n in display-core device-helper process-helper; do for p in $(pidof_ $n); do'
  line+=' read -ra f </virtual/processes/$p/stat;'
  line+=' [ $((up - f[21])) -ge 1100 ] || return 1; done; done; };'
  line+=' for try in $(seq 1 24); do rested && break; sleep 0.5; done;'
  line+=' rested && echo rested'
  step_line "${line}" 20 && step_has_line rested
}

#######################################
# Drag System Settings' window by its title bar so that its content box is at
# (SETTINGS_PLACE_X, SETTINGS_PLACE_Y) logical units, in ten steps, and wait
# for the record to show it there.
# Globals:
#   SETTINGS_PLACE_X
#   SETTINGS_PLACE_Y
#   SMOKE_FACTOR
#######################################
smoke::place_settings() {
  local x y left top step factor="${SMOKE_FACTOR}" dx dy
  smoke::windows || return 1
  read -r x y < <(smoke::wpoint "${SETTINGS_TITLE}" title) || return 1
  left="$(smoke::wfield "${SETTINGS_TITLE}" 3)"
  top="$(smoke::wfield "${SETTINGS_TITLE}" 4)"
  dx=$((SETTINGS_PLACE_X * factor - left))
  dy=$((SETTINGS_PLACE_Y * factor - top))
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true || return 1
  for ((step = 1; step <= MOVE_STEPS; step++)); do
    smoke::point_at $((x + dx * step / MOVE_STEPS)) \
      $((y + dy * step / MOVE_STEPS)) || return 1
    sleep "${MOVE_STEP_GAP}"
  done
  qmp::button false || return 1
  smoke::await_field "${SETTINGS_TITLE}" 3 $((SETTINGS_PLACE_X * factor)) \
    "${MOVE_RECORD_SECONDS}" \
    && smoke::await_field "${SETTINGS_TITLE}" 4 $((SETTINGS_PLACE_Y * factor)) \
      "${MOVE_RECORD_SECONDS}"
}

# system-settings R23, Smoke test: a click on System Settings' tile starts it,
# running and focused with one window, within 30 seconds; a drag of its title
# bar then puts its content box at (840, 120), clear of `One` and `Two`.
step_settings_start() {
  smoke::open_settings || return 1
  smoke::place_settings
}

# R66: the windows are listed, `Two` on top and focused, System Settings
# between it and `One`.
step_windows_shown() {
  smoke::windows || return 1
  [[ "$(smoke::titles | paste -sd, -)" == "One,${SETTINGS_TITLE},Two" &&
  "$(smoke::wfield Two 7)" == 1 ]]
}

#######################################
# Succeed when every `workers/<pid>` line of a listing is a socket of mode 0660
# owned by 101, group 100, not only one of them.
# Arguments:
#   The listing.
#######################################
smoke::each_worker_socket_is_right() {
  local wrong
  wrong="$(grep -E ' /.*/workers/[0-9]+$' <<<"$1" \
    | grep -cvE '^srw-rw---- +[0-9]+ 101 +100 ' || true)"
  [[ "${wrong}" -eq 0 ]]
}

# R15, R21, R22, R55: who the workers and the test clients are, what they hold
# open, and the runtime folder's new entries.
step_worker_identities() {
  local line="${PIDOF}; for n in display-worker test-client; do"
  line+=' for pid in $(pidof_ $n); do st=/virtual/processes/$pid/status;'
  line+=' while read -r k a b c d; do case "$k" in Uid:) u="$a";; Gid:) g="$a";;'
  line+=' Groups:) gr="$a";; CapPrm:) cp=$a;; CapEff:) ce=$a;; CapBnd:) cb=$a;;'
  line+=' CapAmb:) ca=$a;; NoNewPrivs:) nn=$a;; Seccomp:) sc=$a;; esac; done <$st;'
  line+=' set -- $(ls -ld $st);'
  line+=' echo "proc $n $pid u=$u g=$g gr=[$gr] $cp $ce $cb $ca nnp=$nn sec=$sc owner=$3";'
  line+=' bad=0; for fd in /virtual/processes/$pid/fd/*; do t=$(readlink $fd);'
  line+=' case "$t" in socket:*|/memfd:*|anon_inode:*|/virtual/devices/kmsg'
  line+='|/system/current/fonts/*) ;; *) bad=1; echo "badfd $t";; esac; done;'
  line+=' echo "fds $n $pid $bad"; done; done;'
  line+=" ls -ld ${DISPLAY_RUNTIME}/apps ${DISPLAY_RUNTIME}/apps/socket"
  line+=" ${DISPLAY_RUNTIME}/workers ${DISPLAY_RUNTIME}/workers/*"
  line+=" ${DISPLAY_RUNTIME}/core/windows"
  step_line "${line}" 30 || return 1
  local zeros='0000000000000000'
  grep -qE "^proc display-worker [0-9]+ u=101 g=101 gr=\[\] ${zeros} ${zeros} ${zeros} ${zeros} nnp=1 sec=2 owner=0$" \
    <<<"${SESSION_OUT}" \
    && grep -qE "^proc test-client [0-9]+ u=102 g=102 gr=\[\] ${zeros} ${zeros} ${zeros} ${zeros} " \
      <<<"${SESSION_OUT}" \
    && ! grep -qE '^(badfd|fds [a-z-]+ [0-9]+ 1)' <<<"${SESSION_OUT}" \
    && smoke::each_worker_socket_is_right "${SESSION_OUT}" \
    && smoke::has_lines "${SESSION_OUT}" \
      '^drwxr-s--- +[0-9]+ 100 +102 .*/apps$' \
      '^srw-rw---- +[0-9]+ 100 +102 .*/apps/socket$' \
      '^drwxrws--- +[0-9]+ 101 +100 .*/workers$' \
      '^srw-rw---- +[0-9]+ 101 +100 .*/workers/[0-9]+$' \
      '^-rw-r--r-- +[0-9]+ 100 +100 .*/core/windows$'
}

# R38: a click on `Two`'s button counts, drawn by `Two`'s worker.
step_window_click() {
  smoke::click_window Two button || return 1
  smoke::screen_matches window-click 5
}

# R39: the keys `ok` go to the focused window alone.
step_key_routing() {
  qmp::key o && qmp::key k || return 1
  smoke::screen_matches key-routing 5
}

# R39: a press in `One` raises and focuses it; the next key goes to it.
step_focus_by_click() {
  smoke::click_window One blank && qmp::key x || return 1
  smoke::screen_matches focus-click 5
}

# R40: a window is moved by its title bar, 300 logical units down in ten steps.
step_window_move() {
  local x y old step factor="${SMOKE_FACTOR}"
  smoke::windows || return 1
  old="$(smoke::wfield One 4)"
  read -r x y < <(smoke::wpoint One title) || return 1
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true || return 1
  for ((step = 1; step <= MOVE_STEPS; step++)); do
    smoke::point_at "${x}" "$((y + MOVE_STEP_UNITS * factor * step))" || return 1
    sleep "${MOVE_STEP_GAP}"
  done
  qmp::button false || return 1
  smoke::screen_matches window-moved 5 || return 1
  smoke::await_field One 4 "$((old + MOVE_STEPS * MOVE_STEP_UNITS * factor))" \
    "${MOVE_RECORD_SECONDS}"
}

# R45, R47: a killed worker is caught, the other window carries on, and the
# worker comes back with the window as it was. The replacement starts at once,
# so `One` is unresponsive too briefly to see: the core's log line, stamped 0 to
# 2 seconds after a mark written just before the kill, by the kernel log's own
# stamps (smoke-flakes R5 to R7), shows the crash was caught.
step_worker_killed() {
  smoke::windows || return 1
  local pid core line
  pid="$(smoke::wfield One 1)"
  line="${PIDOF}; echo core \$(pidof_ display-core);"
  line+=" $(smoke::kmsg_mark) kill -9 ${pid}"
  step_line "${line}" || return 1
  core="$(sed -En 's/^core ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  smoke::click_window Two button || return 1
  line="$(smoke::kmsg_find_marked "*'display-core: worker ${pid} ended: killed by signal 9'*")"
  step_line "${line}" 5 || return 1
  local marked logged
  marked="$(sed -En 's/^kmsg-marked [0-9]+,[0-9]+,([0-9]+),.*/\1/p' \
    <<<"${SESSION_OUT}")"
  logged="$(sed -En 's/^kmsg-found [0-9]+,[0-9]+,([0-9]+),.*/\1/p' \
    <<<"${SESSION_OUT}")"
  if [[ -z "${marked}" ]]; then
    printf '%s: the kill'\''s mark is not in the kernel log\n' \
      "$(smoke::step_name)" >&2
    return 1
  fi
  [[ -n "${logged}" ]] || return 1
  if ((logged < marked || logged - marked > KILL_LOG_MICROSECONDS)); then
    printf '%s: the core'\''s entry at %s us is not within 0 to %s us of the mark at %s us\n' \
      "$(smoke::step_name)" "${logged}" "${KILL_LOG_MICROSECONDS}" "${marked}" >&2
    return 1
  fi
  smoke::screen_matches killed-click 5 || return 1
  smoke::await_restarted One "${pid}" "${WORKER_BACK_SECONDS}" || return 1
  smoke::screen_matches worker-restored 5 || return 1
  step_line "${PIDOF}; echo core \$(pidof_ display-core)" || return 1
  [[ "$(sed -En 's/^core ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")" == "${core}" ]]
}

# R44, R45: a stuck worker is marked, kept as its last frame, killed and
# restarted, while the core and the other window carry on.
step_worker_stuck() {
  smoke::windows || return 1
  local pid core
  pid="$(smoke::wfield Two 1)"
  step_line "${PIDOF}; echo core \$(pidof_ display-core); kill -STOP ${pid}" \
    || return 1
  core="$(sed -En 's/^core ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  smoke::click_window Two button || return 1
  smoke::click_window One button || return 1
  smoke::await_state Two unresponsive "${STUCK_MARK_SECONDS}" || return 1
  smoke::screen_matches stuck-click 5 || return 1
  smoke::await_state Two ok "${WORKER_BACK_SECONDS}" || return 1
  [[ "$(smoke::wfield Two 1)" != "${pid}" ]] || return 1
  smoke::screen_matches stuck-restored 5 || return 1
  smoke::await_gone "${pid}" || return 1
  step_line "${PIDOF}; echo core \$(pidof_ display-core)" || return 1
  [[ "$(sed -En 's/^core ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")" == "${core}" ]]
}

# R28, system-settings Smoke test: a stopped app's window follows the theme.
# With `Two`'s test client stopped, a click on System Settings' switch makes
# every window dark, within 10 seconds; a second click makes them light again,
# within 10 seconds, so the rows that restart the core start in `light`.
step_theme_to_stopped_app() {
  local one two
  read -r one two < <(smoke::client_pids) || return 1
  step_line "kill -STOP ${two}" || return 1
  smoke::click_switch || return 1
  smoke::screen_matches stopped-dark 10 || return 1
  smoke::click_switch || return 1
  smoke::screen_matches stopped-light 10
}

# R31, R42: a killed app's window stays, unresponsive, until it is closed.
step_app_killed() {
  local one two pid
  read -r one two < <(smoke::client_pids) || return 1
  smoke::windows || return 1
  pid="$(smoke::wfield One 1)"
  step_line "kill -9 ${one}" || return 1
  smoke::await_state One unresponsive "${CLOSE_SECONDS}" || return 1
  smoke::click_window One close || return 1
  smoke::await_state One gone "${CLOSE_SECONDS}" || return 1
  smoke::await_gone "${pid}"
}

# R41: a window whose app does not answer `close` is removed after 3 seconds.
# Only `Two`'s test client is left, and it is stopped.
step_forced_close() {
  local two pid
  step_line "${PIDOF}; echo clients \$(pidof_ test-client)" || return 1
  two="$(sed -En 's/^clients ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  smoke::windows || return 1
  pid="$(smoke::wfield Two 1)"
  [[ -n "${two}" && -n "${pid}" ]] || return 1
  smoke::click_window Two close || return 1
  smoke::await_state Two gone "${FORCED_CLOSE_SECONDS}" || return 1
  smoke::await_gone "${pid}" || return 1
  local line="kill -CONT ${two}; for try in \$(seq 1 10); do sleep 0.5;"
  line+=" [ -e /virtual/processes/${two} ] || break; done;"
  line+=" [ -e /virtual/processes/${two} ] && echo alive || echo gone"
  step_line "${line}" 12 || return 1
  step_has_line gone
}

# R13, R48: a killed core brings both windows back with nothing left over.
step_windows_return() {
  smoke::rest_display || return 1
  local line="${PIDOF}; ${OLD_CHILDREN} old=\$(pidof_ display-core);"
  line+=' kill -9 $old;'
  line+=' for try in $(seq 1 10); do sleep 0.5; new=$(pidof_ display-core);'
  line+=' [ -n "$new" ] && [ "$new" != "$old" ] && break; done;'
  line+=" ${LEFT_CHILDREN} echo \"pids \$old \$new\""
  step_line "${line}" 20 || return 1
  grep -qE '^pids [0-9]+ [0-9]+$' <<<"${SESSION_OUT}" && step_has_line 'left 0' \
    || return 1
  smoke::screen_matches scene-light 30
}

#######################################
# Print the pids of the core, the device helper, the process helper, the test
# clients (comma-separated) and the workers (comma-separated), as one line.
# Globals:
#   PIDOF
#   SESSION_OUT
#######################################
smoke::display_pids() {
  local line="${PIDOF}; echo \"pids \$(pidof_ display-core)"
  line+=' $(pidof_ device-helper) $(pidof_ process-helper)'
  line+=' $(pidof_ test-client | sort -n | paste -sd, -)'
  line+=' $(pidof_ display-worker | sort -n | paste -sd, -)"'
  step_line "${line}" || return 1
  sed -En 's/^pids (.*)$/\1/p' <<<"${SESSION_OUT}"
}

#######################################
# Print the region "x,y,w,h" of a window's frame, from the record read last.
# Arguments:
#   The window's title.
#######################################
smoke::frame_region() {
  local column
  for column in 3 4 5 6; do
    smoke::wfield "$1" "${column}"
  done | paste -sd, -
}

#######################################
# Kill a helper with SIGKILL and look for a new one every HELPER_POLL seconds,
# for HELPER_BACK_SECONDS: print "<old> <new>", the new pid empty when none
# came.
# Globals:
#   HELPER_BACK_SECONDS
#   HELPER_POLL
#   PIDOF
#   SESSION_OUT
# Arguments:
#   The helper's name and the pid to kill.
#######################################
smoke::kill_helper() {
  local tries
  tries="$(awk -v s="${HELPER_BACK_SECONDS}" -v p="${HELPER_POLL}" \
    'BEGIN { print int(s / p) }')"
  local line="${PIDOF}; kill -9 $2;"
  line+=" for try in \$(seq 1 ${tries}); do sleep ${HELPER_POLL};"
  line+=" new=\$(pidof_ $1); [ -n \"\$new\" ] && [ \"\$new\" != $2 ] && break;"
  line+=' new=; done; echo "helpers '"$2"' $new"'
  step_line "${line}" "$((HELPER_BACK_SECONDS + 5))" || return 1
  sed -En 's/^helpers (.*)$/\1/p' <<<"${SESSION_OUT}"
}

#######################################
# Succeed when the kernel log holds no `display-core: lost` line.
#######################################
smoke::no_lost_line() {
  step_line "$(smoke::kmsg_absent '*"display-core: lost"*')" 5 \
    && step_has_line kmsg-marked && ! grep -q '^kmsg-hit ' <<<"${SESSION_OUT}"
}

#######################################
# Succeed when the kernel log holds init's line for an end by a signal (R22):
# `init: <what> ended by signal <n>`.
# Arguments:
#   What ended, as init words it ("the device helper"), and the signal.
#######################################
smoke::signal_line() {
  step_line "$(smoke::kmsg_find "*';init: $1 ended by signal $2'*")" 5 \
    && grep -q '^kmsg-found ' <<<"${SESSION_OUT}"
}

#######################################
# Succeed when no process has the pid, looking every HELPER_POLL seconds.
# Arguments:
#   The pid and the seconds.
#######################################
smoke::await_exit() {
  local tries
  tries="$(awk -v s="$2" -v p="${HELPER_POLL}" 'BEGIN { print int(s / p) }')"
  local line="for try in \$(seq 1 ${tries}); do"
  line+=" [ -e /virtual/processes/$1 ] || break; sleep ${HELPER_POLL}; done;"
  line+=" [ -e /virtual/processes/$1 ] && echo alive || echo gone"
  step_line "${line}" "$(($2 + 5))" && step_has_line gone
}

#######################################
# The shared part of the two helper rows: the helper is killed, a new one
# comes within HELPER_BACK_SECONDS, the pointer is moved and Two's button is
# clicked, and then Two's worker is killed and restarts.
# Globals:
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
#   WORKER_BACK_SECONDS
# Arguments:
#   The helper's name ("device-helper" or "process-helper") and the reference
#   of Two's frame after the click.
#######################################
smoke::helper_killed() {
  local name="$1" reference="$2"
  local core device process clients workers old new after two_worker what
  smoke::rest_display || return 1
  read -r core device process clients workers < <(smoke::display_pids) \
    || return 1
  [[ -n "${workers}" ]] || return 1
  old="${device}"
  what="the device helper"
  if [[ "${name}" == process-helper ]]; then
    old="${process}"
    what="the process helper"
  fi
  read -r _ new < <(smoke::kill_helper "${name}" "${old}") || return 1
  [[ -n "${new}" && "${new}" != "${old}" ]] || return 1
  smoke::signal_line "${what}" 9 || return 1
  # What was not killed is as it was: the core, the other helper, the test
  # clients and the workers.
  if [[ "${name}" == process-helper ]]; then
    process="${new}"
  else
    device="${new}"
  fi
  after="$(smoke::display_pids)" || return 1
  [[ "${after}" == "${core} ${device} ${process} ${clients} ${workers}" ]] \
    || return 1
  qmp::move_abs $((SMOKE_CURSOR_AT_X * SMOKE_FACTOR)) \
    $((SMOKE_CURSOR_AT_Y * SMOKE_FACTOR)) "${SMOKE_SCREEN_W}" \
    "${SMOKE_SCREEN_H}" || return 1
  smoke::screen_matches cursor-moved 5 \
    --only "$(smoke::cursor_region "${SMOKE_CURSOR_AT_X}" "${SMOKE_CURSOR_AT_Y}")" \
    || return 1
  smoke::screen_matches scene-light 10 \
    --only "$((SMOKE_SCREEN_W - 100)),$((SMOKE_SCREEN_H - 100)),100,100" \
    || return 1
  smoke::click_window Two button || return 1
  smoke::windows || return 1
  smoke::screen_matches "${reference}" 5 \
    --only "$(smoke::frame_region Two)" || return 1
  two_worker="$(smoke::wfield Two 1)"
  step_line "kill -9 ${two_worker}" || return 1
  smoke::await_restarted Two "${two_worker}" "${WORKER_BACK_SECONDS}" \
    || return 1
  smoke::screen_matches "${reference}" 5 \
    --only "$(smoke::frame_region Two)" || return 1
  smoke::no_lost_line || return 1
  smoke::await_exit "${two_worker}" 5
}

# R4, R17, R18: a killed device helper leaves the core, the process helper, the
# test clients and One's worker as they were; the core keeps its screen and
# input, which reach it through the new helper, which also holds every event
# device the core holds; and a worker killed afterwards restarts.
step_device_helper_killed() {
  local line core_events helper_events
  smoke::helper_killed device-helper device-helper-click || return 1
  line="${PIDOF}; events() { for f in /virtual/processes/\$1/fd/*; do"
  line+=" readlink \$f; done | grep '/event[0-9]' | sort | paste -sd, -; };"
  line+=' echo "events $(events $(pidof_ display-core))'
  line+=' $(events $(pidof_ device-helper))"'
  step_line "${line}" || return 1
  read -r _ core_events helper_events < <(grep '^events ' <<<"${SESSION_OUT}") \
    || return 1
  [[ -n "${core_events}" && "${core_events}" == "${helper_events}" ]]
}

# R13, R17, R19: a killed process helper leaves the core, the device helper,
# the test clients and both workers as they were; the new helper claims them,
# so a worker killed afterwards is restarted and its old process is gone.
step_process_helper_killed() {
  smoke::helper_killed process-helper process-helper-click
}

# R40, R41: closing a window ends its worker and its app with status 0: the
# worker is gone, and no `test-client:` line of a failed exit is in the kernel
# log, since the client prints one for every status but 0.
step_window_close() {
  local pid client
  smoke::windows || return 1
  pid="$(smoke::wfield One 1)"
  step_line "${PIDOF}; echo clients \$(pidof_ test-client | sort -n | paste -sd' ' -)" \
    || return 1
  client="$(sed -En 's/^clients ([0-9]+) [0-9]+$/\1/p' <<<"${SESSION_OUT}")"
  smoke::click_window One close || return 1
  smoke::await_state One gone "${CLOSE_SECONDS}" || return 1
  smoke::await_gone "${pid}" || return 1
  smoke::await_gone "${client}" || return 1
  step_line "$(smoke::kmsg_absent '*";test-client:"*')" 5 || return 1
  step_has_line kmsg-marked && ! grep -q '^kmsg-hit ' <<<"${SESSION_OUT}"
}
