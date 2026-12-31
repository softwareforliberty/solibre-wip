# shellcheck shell=bash
# shellcheck disable=SC2034,SC2154 # boot-smoke-test-qemu.sh uses what it sets; `scratch` is its.
# shellcheck disable=SC2016 # The guest expands the variables of the lines it sends.
#
# The smoke test's display framework (display-core R42, R44): screendumps
# compared with reference images in compare steps of the checkout's instance,
# and the references written from a steady screen. Source it after
# qmp-session.sh: it uses qmp::screendump and the caller's `scratch` (the
# scratch folder) and BUILD_DIR.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh and the other boot-smoke steps.
#
# UPDATE_REFERENCES=1 writes each reference from the run's screendump, once two
# screendumps one second apart are equal, instead of comparing.
#
# Globals it sets: SMOKE_SCREEN_W, SMOKE_SCREEN_H and SMOKE_FACTOR (the boot's
# screen, which smoke::screen sets).
#
# Guides: languages/BASH

# The image comparer and the instance it runs in.
# shellcheck source=scripts/on-audit/boot-smoke/compare-screendumps.sh
source "${BASH_SOURCE[0]%/*}/compare-screendumps.sh"

readonly SMOKE_REFERENCES="${SMOKE_REFERENCES:-tests/smoke/references}"
# The seconds between two screendumps of a poll, and between the two of a
# steady screen (a test may make them shorter).
readonly SMOKE_POLL="${SMOKE_POLL:-0.5}"
# The seconds between a screen match's comparison and its next screendump
# (smoke-speed R6); a test may make it shorter.
readonly SMOKE_SCREEN_POLL="${SMOKE_SCREEN_POLL:-0.25}"
readonly SMOKE_STEADY_SECONDS="${SMOKE_STEADY_SECONDS:-1}"
# The cursor's bounds in pixels at scale 1: from (-1, -1), 13 by 20 (the
# spec's scene table).
readonly SMOKE_CURSOR_MIN=-1
readonly SMOKE_CURSOR_W=13
readonly SMOKE_CURSOR_H=20
# Where `cursor follows` puts the pointer, at scale 1: over the background,
# clear of every window of the first boot (system-settings Smoke test).
readonly SMOKE_CURSOR_AT_X=1000
readonly SMOKE_CURSOR_AT_Y=560
# The seconds `keyboard hotplug` waits for the new keyboard to be read, and
# after the Shift press and after `y`: events of two keyboards are read in no
# fixed order, and Shift's state can't be seen until `y` lands (0.3 flaked).
readonly HOTPLUG_SETTLE="${HOTPLUG_SETTLE:-3}"
readonly HOTPLUG_ORDER_WAIT="${HOTPLUG_ORDER_WAIT:-1}"
# The seconds frame time waits between two moves, holds a click, waits between
# two clicks and waits before it reads the frame times (a test may make them
# shorter): at least 50 ms, 100 ms, 500 ms and 2 seconds, as the spec says.
readonly FRAME_MOVE_GAP="${FRAME_MOVE_GAP:-0.05}"
readonly FRAME_CLICK_HOLD="${FRAME_CLICK_HOLD:-0.1}"
readonly FRAME_CLICK_GAP="${FRAME_CLICK_GAP:-0.6}"
readonly FRAME_SETTLE="${FRAME_SETTLE:-2}"
# The pairs of moves (two each, so 120 in all) and the clicks frame time makes,
# which only a test makes fewer. The first move after start draws a buffer's
# whole-screen first frame, and the first press does too, so 120 moves give
# about 119 partial frames against the 100 the step needs.
readonly FRAME_MOVE_PAIRS="${FRAME_MOVE_PAIRS:-60}"
readonly FRAME_CLICKS="${FRAME_CLICKS:-10}"
# The seconds the second boot waits for the startup file's window to be listed.
readonly SCALE2_WINDOW_SECONDS="${SCALE2_WINDOW_SECONDS:-60}"
# The fewest frames of each kind frame time may read (R43), so that its p95s
# rest on enough frames.
readonly Q3_PARTIAL_MIN_FRAMES=100
readonly Q3_FULL_MIN_FRAMES=10
# Q3's p95 limits in milliseconds, by the boot's factor (1: 1280 x 800 at scale
# 1; 2: 2560 x 1600 at scale 2).
readonly Q3_PARTIAL_P95=([1]=16.0 [2]=33.0)
readonly Q3_FULL_P95=([1]=100.0 [2]=150.0)

# The seconds the demo's first row waits for the screen to show it, and each
# later demo row for its screen (toolkit-demo R71), and the seconds after its
# window's last input that a caret takes to stop blinking, shown, when
# references are taken (R28). A focus ring reaches at most 12 pixels outside
# the box it is on.
readonly DEMO_SHOWN_SECONDS="${DEMO_SHOWN_SECONDS:-30}"
readonly DEMO_SECONDS="${DEMO_SECONDS:-5}"
readonly DEMO_CARET_SECONDS="${DEMO_CARET_SECONDS:-10}"
readonly DEMO_MARGIN=12
# The seconds between the three screendumps of `demo animates` and between two
# wheel notches (a test makes them shorter).
readonly DEMO_ANIMATE_GAP="${DEMO_ANIMATE_GAP:-0.25}"
readonly DEMO_NOTCH_GAP="${DEMO_NOTCH_GAP:-0.05}"
# The seconds a stopped demo's press may take to mark its window not
# responding, a click on the freeze button to mark it, and to see it ok again
# (R48), the pixels a click is inside the field's right edge, and the title
# bar's height in units (display-core's decorations).
readonly DEMO_MARK_SECONDS="${DEMO_MARK_SECONDS:-8}"
readonly DEMO_FREEZE_MARK_SECONDS="${DEMO_FREEZE_MARK_SECONDS:-8}"
readonly DEMO_FREEZE_END_SECONDS="${DEMO_FREEZE_END_SECONDS:-15}"
readonly DEMO_FIELD_INSET=4
readonly DEMO_TITLE_UNITS=28
# The worker's frame times after the demo's rows (toolkit-demo Q4).
readonly Q4_PARTIAL_MIN_FRAMES=100
readonly Q4_FULL_MIN_FRAMES=5
readonly Q4_PARTIAL_P95=33.0
readonly Q4_FULL_P95=150.0
# The scroll bar's drag moves the pointer this many pixels ten times (120 in
# all), and a click to page it is this far below the dragged thumb's bottom.
readonly DEMO_DRAG_STEP=12
readonly DEMO_PAGE_BELOW=60
# The resize drag moves the pointer this many pixels left and up each of ten
# moves (200 by 200 in all, which leaves the window full-width, 800 by 540
# units), from 2 pixels outside the frame's corner. The overlay row's drags
# move it this far each of ten moves: from 800 by 540 units to its least size,
# 360 by 480, and back.
readonly DEMO_RESIZE_STEP_X=20
readonly DEMO_RESIZE_STEP_Y=20
readonly DEMO_LEAST_STEP_X=88
readonly DEMO_LEAST_STEP_Y=12
# A slider's knob is this many units long, and the pointer area's drag starts
# this far in from its left and ends this far right of it.
readonly DEMO_KNOB_UNITS=16
readonly DEMO_POINTER_IN=40
readonly DEMO_POINTER_OUT=50
# The prefix of the demo box set in use: none until the window is resized, then
# `resized-`. The page the demo shows: `text`, `controls`, `collections`,
# `windows` or `behavior`, each the name of its `row-` box. And when the last
# input to the demo's window was, in the seconds the shell counts.
DEMO_SET=""
DEMO_PAGE=text
smoke_input_at=0

# The first boot's screen is 1280 x 800 at scale 1; the factor scales it.
SMOKE_SCREEN_W=1280
SMOKE_SCREEN_H=800
SMOKE_FACTOR=1

#######################################
# Set the boot's screen size from its factor over 1280 x 800.
# Globals:
#   SMOKE_FACTOR
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
# Arguments:
#   The factor.
#######################################
smoke::screen() {
  SMOKE_FACTOR="$1"
  SMOKE_SCREEN_W=$((1280 * $1))
  SMOKE_SCREEN_H=$((800 * $1))
}

#######################################
# Sends one command to the image comparer.
# Arguments:
#   The tool's command and arguments.
# Returns:
#   The tool's status for them; 1 when the comparer failed.
#######################################
smoke::imagecmp() {
  smoke::comparer_call "$@"
}

#######################################
# Succeed when the comparer says two images differ: its status 1. A comparer
# failure (status 3), a bad request or a match is not a difference, so a row
# that expects one never passes on a comparer that failed (smoke-speed R7).
# Arguments:
#   The first image, the second, then the image tool's compare options.
#######################################
smoke::differs() {
  local status=0
  smoke::imagecmp compare "$@" >/dev/null || status=$?
  ((status == 1))
}

#######################################
# Poll screendumps until one is a screen match for a reference image, or the
# seconds run out. On a failure, keep the last dump as build/smoke/<name>.png
# (R44). With UPDATE_REFERENCES=1, write the reference instead, unless the
# step compares only inside a region (--only): it doesn't own the reference.
# Boxes named by --ignore are left out of the steady-screen check too.
# Globals:
#   BUILD_DIR
#   SMOKE_REFERENCES
#   UPDATE_REFERENCES
#   scratch, step_scratch
# Arguments:
#   The reference's name, the seconds, then the image tool's compare options
#   (--region x,y,w,h, --only x,y,w,h, --ignore x,y,w,h).
# Returns:
#   0 for a match, 1 when none came in time.
#######################################
smoke::screen_matches() {
  local name="$1" seconds="$2" deadline option compares_only=0
  shift 2
  for option in "$@"; do
    [[ "${option}" != --only ]] || compares_only=1
  done
  smoke::open_instance || return
  if [[ "${UPDATE_REFERENCES:-0}" == 1 && "${compares_only}" == 0 ]]; then
    smoke::write_reference "${name}" "${seconds}" "$@"
    return
  fi
  deadline=$((SECONDS + seconds))
  while :; do
    qmp::screendump "${scratch}/dump.ppm" || return 1
    if smoke::imagecmp compare "${step_scratch}/dump.ppm" \
      "/os/${SMOKE_REFERENCES}/${name}.png" "$@" >/dev/null; then
      return 0
    fi
    ((SECONDS < deadline)) || break
    sleep "${SMOKE_SCREEN_POLL}"
  done
  mkdir -p -- "${BUILD_DIR}/smoke"
  smoke::imagecmp encode "${step_scratch}/dump.ppm" "${step_scratch}/${name}.png" || return 1
  cp -- "${scratch}/${name}.png" "${BUILD_DIR}/smoke/${name}.png"
  return 1
}

#######################################
# Write a reference image from a screen that doesn't change between two
# screendumps, so a cursor or a blink in the middle of a change isn't kept.
# With boxes to ignore, the dumps are equal when every pixel outside them
# matches, so that an animation in one doesn't keep the screen from steadying.
# A steady screen that the reference there already shows, every pixel outside
# the boxes ignored within the channel limit, keeps it as it is: a retake
# then changes only the references whose screens changed, not those that
# differ only in a box the step ignores, such as the clock's (W94). The
# step's own looser match, a share of the pixels, would keep a reference a
# small real change missed.
# Globals:
#   SMOKE_REFERENCES
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
#   scratch, step_scratch
# Arguments:
#   The reference's name, the seconds to wait for a steady screen, then the
#   step's compare options, of which only the --ignore boxes (x,y,w,h)
#   count here.
# Returns:
#   0 when the reference was written or kept.
#######################################
smoke::write_reference() {
  local name="$1" deadline=$((SECONDS + $2)) option previous=""
  local -a ignore=()
  shift 2
  for option in "$@"; do
    [[ "${previous}" != --ignore ]] || ignore+=(--ignore "${option}")
    previous="${option}"
  done
  while ((SECONDS < deadline)); do
    qmp::screendump "${scratch}/dump.ppm" || return 1
    sleep "${SMOKE_STEADY_SECONDS}"
    qmp::screendump "${scratch}/dump2.ppm" || return 1
    if smoke::same_dumps "${ignore[@]}"; then
      if [[ -f "${SMOKE_REFERENCES}/${name}.png" ]] \
        && smoke::imagecmp compare "${step_scratch}/dump2.ppm" \
          "/os/${SMOKE_REFERENCES}/${name}.png" \
          --region "0,0,${SMOKE_SCREEN_W},${SMOKE_SCREEN_H}" \
          "${ignore[@]}" >/dev/null; then
        return 0
      fi
      mkdir -p -- "${SMOKE_REFERENCES}"
      smoke::imagecmp encode "${step_scratch}/dump2.ppm" "${step_scratch}/${name}.png" \
        || return 1
      cp -- "${scratch}/${name}.png" "${SMOKE_REFERENCES}/${name}.png"
      return
    fi
  done
  return 1
}

#######################################
# Succeed when the two screendumps of the steady check are equal: the same
# bytes, or with boxes to ignore, the same pixels outside them.
# Globals:
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
#   scratch, step_scratch
# Arguments:
#   Optionally the image tool's --ignore options.
#######################################
smoke::same_dumps() {
  if (($# == 0)); then
    cmp -s "${scratch}/dump.ppm" "${scratch}/dump2.ppm"
    return
  fi
  smoke::imagecmp compare "${step_scratch}/dump.ppm" "${step_scratch}/dump2.ppm" \
    --region "0,0,${SMOKE_SCREEN_W},${SMOKE_SCREEN_H}" "$@" >/dev/null
}

#######################################
# Print the region "x,y,w,h" of the cursor's bounds with its hotspot at a
# pixel of a scale 1 screen.
# Arguments:
#   The hotspot's x and y.
#######################################
smoke::cursor_region() {
  echo "$(($1 + SMOKE_CURSOR_MIN)),$(($2 + SMOKE_CURSOR_MIN)),${SMOKE_CURSOR_W},${SMOKE_CURSOR_H}"
}

# The guest's paths for the display.
readonly DISPLAY_RUNTIME="/virtual/runtime/machine/org.solibre.display"
readonly DISPLAY_SETTINGS="/library/settings/machine/org.solibre.display"
# A guest function that prints the pids whose comm is its first argument.
readonly PIDOF='pidof_() { local p c; for p in /virtual/processes/[0-9]*; do read -r c <"${p}/comm" && [ "${c}" = "$1" ] && echo "${p##*/}"; done; }'
# A guest function that prints the controlling terminal number of each process
# whose comm is its first argument (tty1 is 1025, ttyS0 is 1088).
readonly TTYOF='ttyof_() { local p c f; for p in /virtual/processes/[0-9]*; do read -r c <"${p}/comm" && [ "${c}" = "$1" ] && read -r -a f <"${p}/stat" && echo "${f[6]}"; done; }'
# Guest text that records the workers, test clients and the desktop before a
# restart, and prints how many of them are still there afterwards
# (scene-workers' Smoke test: no worker or test client from before remains;
# desktop R70: nor the desktop).
readonly OLD_CHILDREN='olds="$(pidof_ display-worker) $(pidof_ test-client) $(pidof_ desktop)";'
readonly LEFT_CHILDREN='left=0; for p in $olds; do [ -e /virtual/processes/$p ] && left=$((left + 1)); done; echo "left $left";'
# Guest text that prints a line for each process that runs as the display's
# identities: the core (100), the workers (101), the apps (102) and the
# desktop (105). The guest has no /dev, so a process that ends before its
# status is read has its error silenced by closing stderr, not by /dev/null:
# a redirect to a missing file would skip every read.
readonly STRAY_PROCESSES='for p in /virtual/processes/[0-9]*; do while read -r k u _; do [ "$k" = Uid: ] && case "$u" in 100|101|102|105) echo "stray $p $u";; esac; done 2>&- <$p/status; done;'
# R35's line, which init prints when the display keeps failing.
readonly FALLBACK_LINE='init: the display keeps failing; starting a shell on tty1'
# The most `display falls back` may kill the core before R35's line appears,
# and the whole seconds it waits for the line after each kill (a test makes it
# 0).
readonly FALLBACK_KILLS=4
readonly FALLBACK_WAIT="${FALLBACK_WAIT:-2}"
# What `display falls back` finds on tty1: the number of a controlling terminal
# that is tty1's.
readonly TTY1=1025
# What `display identities` finds in the helpers' and the core's status lines
# (R1, R5, R7, R14, scene-workers R15): the device helper is root with no
# groups and no capability in any set, no_new_privs and a seccomp filter; the
# process helper is root with no groups, only CAP_SETUID and CAP_SETGID (0xc0)
# permitted and effective, no_new_privs and no filter; the core is uid and gid
# 100 with no groups or capabilities.
readonly DEVICE_HELPER_STATUS=(
  'Uid:[[:space:]]+0[[:space:]]+0[[:space:]]+0[[:space:]]+0'
  'Gid:[[:space:]]+0[[:space:]]+0[[:space:]]+0[[:space:]]+0'
  'Groups:[[:space:]]*$'
  'CapPrm:[[:space:]]+0+$'
  'CapEff:[[:space:]]+0+$'
  'CapBnd:[[:space:]]+0+$'
  'CapAmb:[[:space:]]+0+$'
  'NoNewPrivs:[[:space:]]+1$'
  'Seccomp:[[:space:]]+2$'
)
readonly PROCESS_HELPER_STATUS=(
  'Uid:[[:space:]]+0[[:space:]]+0[[:space:]]+0[[:space:]]+0'
  'Gid:[[:space:]]+0[[:space:]]+0[[:space:]]+0[[:space:]]+0'
  'Groups:[[:space:]]*$'
  'CapPrm:[[:space:]]+0+c0$'
  'CapEff:[[:space:]]+0+c0$'
  'CapBnd:[[:space:]]+0+$'
  'CapAmb:[[:space:]]+0+$'
  'NoNewPrivs:[[:space:]]+1$'
  'Seccomp:[[:space:]]+0$'
)
readonly CORE_STATUS=(
  'Uid:[[:space:]]+100[[:space:]]+100[[:space:]]+100[[:space:]]+100'
  'Gid:[[:space:]]+100[[:space:]]+100[[:space:]]+100[[:space:]]+100'
  'Groups:[[:space:]]*$'
  'CapPrm:[[:space:]]+0+$'
  'CapEff:[[:space:]]+0+$'
  'CapAmb:[[:space:]]+0+$'
)
# The runtime folder's entries as `ls -ld` prints them: mode, owner, group and
# the name the line ends with.
readonly RUNTIME_LISTING=(
  '^drwxr-xr-x +[0-9]+ 0 +0 .*org.solibre.display$'
  '^drwxr-s--- +[0-9]+ 0 +100 .*/seat$'
  '^srw-rw---- +[0-9]+ 0 +100 .*/seat/devices$'
  '^srw-rw---- +[0-9]+ 0 +100 .*/seat/processes$'
  '^drwxr-xr-x +[0-9]+ 100 +100 .*/core$'
  '^-rw-r--r-- +[0-9]+ 100 +100 .*/core/frame-times$'
  '^drwxr-s--- +[0-9]+ 100 +102 .*/apps$'
  '^drwxrws--- +[0-9]+ 101 +100 .*/workers$'
)

#######################################
# Succeed when the text has a line for each pattern.
# Arguments:
#   The text, then the patterns (extended regular expressions).
#######################################
smoke::has_lines() {
  local text="$1" pattern
  shift
  for pattern in "$@"; do
    grep -qE -- "${pattern}" <<<"${text}" || return 1
  done
}

#######################################
# Print the lines of a "== <name>" section of the step's output, up to the
# next section.
# Arguments:
#   The section's name.
# Outputs:
#   The section's lines.
#######################################
smoke::section() {
  awk -v name="== $1" '/^== / { show = ($0 == name); next } show' \
    <<<"${SESSION_OUT}"
}

# R43: scale 1 for the later steps, and a core that reads it (R14: a keyboard
# layout that doesn't compile, so the kernel log gets the core's one message).
# R66, desktop R70: and the startup file with the desktop and the windows
# `One` and `Two`, which the later steps run with.
step_display_scale() {
  smoke::open_instance || return
  local line="${PIDOF}; old=\$(pidof_ display-core);"
  line+=" echo 'display scale=1' >${DISPLAY_SETTINGS}/display.kdl;"
  line+=" echo 'keyboard layout=\"zz\"' >${DISPLAY_SETTINGS}/keyboard.kdl;"
  line+=" printf 'desktop\\ntest-client \"One\"\\ntest-client \"Two\"\\n'"
  line+=" >${DISPLAY_SETTINGS}/startup.kdl;"
  line+=" kill \$old; cat ${DISPLAY_SETTINGS}/display.kdl;"
  line+=' for try in 1 2 3 4 5 6 7 8 9 10; do sleep 0.5;'
  line+=' new=$(pidof_ display-core);'
  line+=' [ -n "$new" ] && [ "$new" != "$old" ] && break; done;'
  line+=' echo "pids $old $new"'
  step_line "${line}" || return 1
  local old new
  read -r old new < <(sed -En 's/^pids ([0-9]+) ([0-9]+)$/\1 \2/p' \
    <<<"${SESSION_OUT}") || return 1
  step_has_line 'display scale=1' && [[ -n "${old}" && "${new}" != "${old}" ]]
}

# R43: the scene appears.
step_scene_shown() {
  smoke::screen_matches scene-light 60
}

# R1, R5, R7, R14: who runs what, what the runtime folder looks like, and the
# core's keymap message.
step_display_identities() {
  local line="${PIDOF}; for name in device-helper process-helper display-core;"
  line+=' do'
  line+=' echo "== $name"; pid=$(pidof_ $name);'
  line+=' grep -E "^(Uid|Gid|Groups|CapPrm|CapEff|CapBnd|CapAmb|NoNewPrivs|Seccomp):"'
  line+=' /virtual/processes/$pid/status; done; echo "== folder";'
  line+=" ls -ld ${DISPLAY_RUNTIME} ${DISPLAY_RUNTIME}/seat"
  line+=" ${DISPLAY_RUNTIME}/seat/devices ${DISPLAY_RUNTIME}/seat/processes"
  line+=" ${DISPLAY_RUNTIME}/core ${DISPLAY_RUNTIME}/core/frame-times"
  line+=" ${DISPLAY_RUNTIME}/apps ${DISPLAY_RUNTIME}/workers; echo '== log';"
  line+=" $(smoke::kmsg_find '*"display-core: cannot compile the keymap"*')"
  step_line "${line}" || return 1
  smoke::has_lines "$(smoke::section device-helper)" \
    "${DEVICE_HELPER_STATUS[@]}" \
    && smoke::has_lines "$(smoke::section process-helper)" \
      "${PROCESS_HELPER_STATUS[@]}" \
    && smoke::has_lines "$(smoke::section display-core)" "${CORE_STATUS[@]}" \
    && smoke::has_lines "$(smoke::section folder)" "${RUNTIME_LISTING[@]}" \
    && smoke::has_lines "$(smoke::section log)" \
      'kmsg-found .*display-core: cannot compile the keymap; using the default'
}

# R59: SysRq and Ctrl-Alt-Del are both off.
step_machine_keys_off() {
  local line='echo "keys $(</virtual/processes/sys/kernel/sysrq)'
  line+=' $(</virtual/processes/sys/kernel/ctrl-alt-del)"'
  step_line "${line}" && step_has_line 'keys 0 0'
}

# R15, R16: the cursor follows an absolute move.
step_cursor_follows() {
  qmp::move_abs $((SMOKE_CURSOR_AT_X * SMOKE_FACTOR)) \
    $((SMOKE_CURSOR_AT_Y * SMOKE_FACTOR)) "${SMOKE_SCREEN_W}" \
    "${SMOKE_SCREEN_H}" || return 1
  smoke::screen_matches cursor-moved 5 \
    --region "$(smoke::cursor_region 640 400)" \
    --region "$(smoke::cursor_region "${SMOKE_CURSOR_AT_X}" "${SMOKE_CURSOR_AT_Y}")"
}

# R15, R39: a relative move with no device reaches the PS/2 mouse, so the
# cursor leaves where the absolute move put it.
step_relative_move() {
  qmp::move_rel 200 0 || return 1
  smoke::screen_matches scene-light 5 \
    --only "$(smoke::cursor_region "${SMOKE_CURSOR_AT_X}" "${SMOKE_CURSOR_AT_Y}")"
}

# R23: typing and BackSpace: `Hi, there!` then BackSpace leaves `Hi, there` in
# `Two`'s field, which has the focus from the start.
step_typing() {
  local key
  qmp::key_state shift true && qmp::key h && qmp::key_state shift false \
    || return 1
  for key in i comma spc t h e r e; do
    qmp::key "${key}" || return 1
  done
  qmp::key_state shift true && qmp::key 1 && qmp::key_state shift false \
    || return 1
  qmp::key backspace || return 1
  smoke::windows || return 1
  smoke::screen_matches typed 5 --region "$(smoke::field_region Two)"
}

# R12, R14: a keyboard added while running, read through the helper, and gone
# when it is removed. The keyboard is bound to the graphics device so input
# can be sent to it alone; Shift held on it applies to the PS/2 keyboard's
# `y` (R14).
step_keyboard_hotplug() {
  qmp::execute "{\"execute\":\"device_add\",\"arguments\":{\"driver\":\"usb-kbd\",\"id\":\"kbd2\",\"display\":\"gpu0\"}}" \
    || return 1
  sleep "${HOTPLUG_SETTLE}"
  qmp::key x gpu0 || return 1
  qmp::key_state shift true gpu0 || return 1
  sleep "${HOTPLUG_ORDER_WAIT}"
  qmp::key y || return 1
  sleep "${HOTPLUG_ORDER_WAIT}"
  qmp::key_state shift false gpu0 || return 1
  smoke::windows || return 1
  smoke::screen_matches typed-hotplug 10 \
    --region "$(smoke::field_region Two)" || return 1
  qmp::execute '{"execute":"device_del","arguments":{"id":"kbd2"}}' \
    || return 1
  local line="${PIDOF}; core=\$(pidof_ display-core);"
  line+=' for try in 1 2 3 4 5 6 7 8 9 10; do bad=0;'
  line+=' for fd in /virtual/processes/$core/fd/*; do target=$(readlink $fd);'
  line+=' case "$target" in */input/event*) [ -e "$target" ] || bad=1;; esac;'
  line+=' done; [ $bad = 0 ] && break; sleep 0.5; done; echo "stale $bad"'
  step_line "${line}" && step_has_line 'stale 0'
}

#######################################
# Print "x y w h" of the demo's named box on the screen, in pixels: the box of
# demo-boxes.txt, which is in screen pixels from the window's top left, offset
# by the demo window's place in the record read last.
# Globals:
#   SMOKE_REFERENCES
# Arguments:
#   The box's name.
#######################################
smoke::demo_box() {
  local x y w h left top
  read -r x y w h < <(awk -v name="${DEMO_SET}$1" \
    '$1 == name { print $2, $3, $4, $5; found = 1 } END { exit !found }' \
    "${SMOKE_REFERENCES}/demo-boxes.txt") || return 1
  left="$(smoke::wfield "Toolkit Demo" 3)"
  top="$(smoke::wfield "Toolkit Demo" 4)"
  [[ -n "${left}" && -n "${top}" ]] || return 1
  echo "$((left + x)) $((top + y)) ${w} ${h}"
}

#######################################
# Print "x y" at the middle of the demo's named box.
# Arguments:
#   The box's name.
#######################################
smoke::demo_middle() {
  local x y w h
  read -r x y w h < <(smoke::demo_box "$1") || return 1
  echo "$((x + w / 2)) $((y + h / 2))"
}

#######################################
# Print "x y w h" of the demo's window, as the window record read last has it.
#######################################
smoke::demo_window() {
  local x y w h
  x="$(smoke::wfield "Toolkit Demo" 3)"
  y="$(smoke::wfield "Toolkit Demo" 4)"
  w="$(smoke::wfield "Toolkit Demo" 5)"
  h="$(smoke::wfield "Toolkit Demo" 6)"
  [[ -n "${x}" && -n "${y}" && -n "${w}" && -n "${h}" ]] || return 1
  echo "${x} ${y} ${w} ${h}"
}

#######################################
# Print the region "x,y,w,h" of the demo's window content, as the window
# record read last has it: the sidebar and the page shown.
#######################################
smoke::demo_content_region() {
  local x y w h
  read -r x y w h < <(smoke::demo_window) || return 1
  echo "${x},${y},${w},${h}"
}

#######################################
# Show a page of the demo: a click on its row in the sidebar, unless that page
# is shown. A running demo is needed to show it. It settles the demo first and
# notes its input count, then waits for the click's two counted events to show
# in the record, so the demo has the click when this returns (R13).
# Globals:
#   DEMO_PAGE
# Arguments:
#   The page: text, controls, collections, windows or behavior.
#######################################
smoke::demo_page() {
  [[ "${DEMO_PAGE}" != "$1" ]] || return 0
  local noted
  noted="$(smoke::noted_input "Toolkit Demo" input)" || return 1
  smoke::windows || return 1
  smoke::click_demo_middle "row-$1" || return 1
  DEMO_PAGE="$1"
  smoke::await_input "Toolkit Demo" "${noted}" 2
}

#######################################
# Note that input has just gone to the demo's window.
# Globals:
#   smoke_input_at
#######################################
smoke::input_done() {
  smoke_input_at="${SECONDS}"
}

#######################################
# When references are taken, wait until a caret in the window has stopped
# blinking, shown: 10 seconds after the last input (R28), and one more because
# the shell counts whole seconds.
# Globals:
#   DEMO_CARET_SECONDS
#   UPDATE_REFERENCES
#   smoke_input_at
#######################################
smoke::await_caret() {
  [[ "${UPDATE_REFERENCES:-0}" == 1 ]] || return 0
  local wait=$((smoke_input_at + DEMO_CARET_SECONDS + 1 - SECONDS))
  ((wait <= 0)) || sleep "${wait}"
}

#######################################
# A demo row's screen match: the progress box, which never stops moving, is
# left out while the Controls page is shown, and with references taken, the
# caret is let to settle first.
# Arguments:
#   As smoke::screen_matches: the reference's name, the seconds, then the
#   comparison's options.
#######################################
# Prints the frame-time line under the heading, and succeeds when each kind has
# at least its frames and a p95 within its limit.
# Arguments:
#   The heading, the partial line and the full line (`<kind> <frames> <p50>
#   <p95> <max>`), the least partial and full frames, and the p95 limits.
#######################################
smoke::frame_times_verdict() {
  awk -v heading="$1" -v partial="$2" -v full="$3" -v partial_min="$4" \
    -v full_min="$5" -v partial_limit="$6" -v full_limit="$7" 'BEGIN {
      split(partial, p, " ")
      split(full, f, " ")
      printf "%s: partial %s frames p95 %s ms, full %s frames p95 %s ms\n",
        heading, p[2], p[4], f[2], f[4]
      exit !(p[2] >= partial_min && f[2] >= full_min && p[4] <= partial_limit && f[4] <= full_limit)
    }'
}

#######################################
# Moves the pointer to the list's middle and turns ten wheel notches down.
#######################################
smoke::wheel_over_list() {
  local x y notch
  read -r x y < <(smoke::demo_middle collections-list) || return 1
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  for ((notch = 0; notch < 10; notch++)); do
    qmp::wheel_down || return 1
    sleep "${DEMO_NOTCH_GAP}"
  done
  smoke::input_done
}

#######################################
smoke::demo_matches() {
  local progress
  local -a ignore=()
  if [[ "${DEMO_PAGE}" == controls ]]; then
    progress="$(smoke::demo_box controls-progress | tr ' ' ,)" || return 1
    [[ -n "${progress}" ]] || return 1
    ignore=(--ignore "${progress}")
  fi
  smoke::await_caret
  smoke::screen_matches "$1" "$2" "${@:3}" "${ignore[@]}"
}

# Q3, R31, system-settings R34: moves between two points, then clicks ten
# times on System Settings' switch, so the variant ends `light`, then the
# core's frame times against the boot's limits. The points are the first
# boot's, scaled by the factor. Boot 1 ends with ten clicks on `Two`'s button,
# so `Two` ends focused (R39). With the name of a box of the demo's window
# (demo-boxes.txt)
# it quits System Settings by Super+Q instead, then clicks the middle of that
# box where it would click `Two`, so the demo ends focused (toolkit-demo R71).
step_frame_time() {
  local factor="${SMOKE_FACTOR}" move demo_box="${1:-}"
  for ((move = 0; move < FRAME_MOVE_PAIRS; move++)); do
    qmp::move_abs $((100 * factor)) $((100 * factor)) \
      "${SMOKE_SCREEN_W}" "${SMOKE_SCREEN_H}" || return 1
    sleep "${FRAME_MOVE_GAP}"
    qmp::move_abs $((150 * factor)) $((100 * factor)) \
      "${SMOKE_SCREEN_W}" "${SMOKE_SCREEN_H}" || return 1
    sleep "${FRAME_MOVE_GAP}"
  done
  smoke::click_switch_times || return 1
  if [[ -n "${demo_box}" ]]; then
    smoke::quit_settings || return 1
    smoke::demo_page "${demo_box%%-*}" || return 1
    smoke::click_demo_box "${demo_box}" || return 1
  else
    smoke::click_window_button Two || return 1
  fi
  sleep "${FRAME_SETTLE}"
  step_line "cat ${DISPLAY_RUNTIME}/core/frame-times" || return 1
  local partial full
  partial="$(grep -E '^partial [0-9]+ [0-9.]+ [0-9.]+ [0-9.]+$' \
    <<<"${SESSION_OUT}")"
  full="$(grep -E '^full [0-9]+ [0-9.]+ [0-9.]+ [0-9.]+$' <<<"${SESSION_OUT}")"
  smoke::frame_times_verdict "frame times at scale ${factor}" "${partial}" \
    "${full}" "${Q3_PARTIAL_MIN_FRAMES}" "${Q3_FULL_MIN_FRAMES}" \
    "${Q3_PARTIAL_P95[factor]}" "${Q3_FULL_P95[factor]}"
}

#######################################
# Move to a pixel and click there FRAME_CLICKS times, each a press and a
# release 100 ms apart and 500 ms after the previous click.
# Globals:
#   FRAME_CLICKS
#   FRAME_CLICK_GAP
#   FRAME_CLICK_HOLD
# Arguments:
#   x and y.
#######################################
smoke::click_times_at() {
  local click
  smoke::point_at "$1" "$2" || return 1
  for ((click = 0; click < FRAME_CLICKS; click++)); do
    qmp::button true && sleep "${FRAME_CLICK_HOLD}" && qmp::button false \
      || return 1
    sleep "${FRAME_CLICK_GAP}"
  done
}

#######################################
# Toolkit-demo R71: click the middle of the demo's named box ten times, so the
# demo ends focused. It reads the window record first.
# Arguments:
#   The box's name.
#######################################
smoke::click_demo_box() {
  local x y w h
  smoke::windows || return 1
  read -r x y w h < <(smoke::demo_box "$1") || return 1
  smoke::click_times_at $((x + w / 2)) $((y + h / 2)) || return 1
  smoke::input_done
}

#######################################
# R66: click the button of the named window ten times, so that window ends
# focused. It reads the window record first.
# Arguments:
#   The window's title.
#######################################
smoke::click_window_button() {
  local x y
  smoke::windows || return 1
  read -r x y < <(smoke::wpoint "$1" button) || return 1
  smoke::click_times_at "${x}" "${y}"
}

#######################################
# System Settings' switch: click its middle ten times, reading the window
# record first.
#######################################
smoke::click_switch_times() {
  local x y
  smoke::windows || return 1
  read -r x y < <(smoke::settings_middle) || return 1
  smoke::click_times_at "${x}" "${y}"
}

#######################################
# Succeed when the window record lists a window, waiting up to the seconds.
# Arguments:
#   The seconds.
#######################################
smoke::await_windows() {
  local deadline=$((SECONDS + $1))
  while :; do
    smoke::windows || return 1
    [[ -z "${WINDOWS}" ]] || return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

# Q3, R43: the second boot starts at scale 2: wait for the core to have written
# its frame times and for the startup file's demo to be listed, then measure,
# starting System Settings from its tile, clicking its switch, quitting it,
# then clicking the demo's Count button (system-settings R34, toolkit-demo
# R71).
step_frame_time_scale2() {
  local line='for try in $(seq 1 120); do'
  line+=" [ -e ${DISPLAY_RUNTIME}/core/frame-times ] && break; sleep 0.5; done;"
  line+=' echo waited'
  step_line "${line}" 70 && step_has_line waited \
    && smoke::await_windows "${SCALE2_WINDOW_SECONDS}" \
    && smoke::titles | grep -qxF "Toolkit Demo" \
    && smoke::open_settings && step_frame_time behavior-count
}

# Toolkit-demo R71, toolkit-showcase R44: the demo's window shows, on its
# Behavior page, its count at 10 from frame time's clicks.
step_demo_shown() {
  local region
  smoke::windows || return 1
  region="$(smoke::demo_content_region)" || return 1
  smoke::demo_matches demo-shown "${DEMO_SHOWN_SECONDS}" --region "${region}"
}

# Toolkit-demo R71: a move to Count's middle shows its hover.
step_demo_hover() {
  local x y region
  smoke::demo_page behavior || return 1
  smoke::windows || return 1
  read -r x y < <(smoke::demo_middle behavior-count) || return 1
  region="$(smoke::demo_content_region)" || return 1
  smoke::point_at "${x}" "${y}" || return 1
  smoke::input_done
  smoke::demo_matches demo-hover "${DEMO_SECONDS}" --region "${region}"
}

# Toolkit-demo R71: a press on Count shows it pressed, and its release counts
# the click.
step_demo_press() {
  local region
  region="$(smoke::demo_content_region)" || return 1
  qmp::button true || return 1
  smoke::input_done
  smoke::demo_matches demo-pressed "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  qmp::button false || return 1
  smoke::input_done
  smoke::demo_matches demo-clicked "${DEMO_SECONDS}" --region "${region}"
}

# Toolkit-demo R71, R23, R25: the clicks left the focus on Count; Tab takes it
# on to the sidebar's button and Shift+Tab back, which shows Count's focus
# ring, and Space then presses it.
step_demo_keys() {
  local region
  region="$(smoke::demo_content_region)" || return 1
  qmp::key tab || return 1
  smoke::shifted tab || return 1
  smoke::input_done
  smoke::demo_matches demo-focus "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  qmp::key spc || return 1
  smoke::input_done
  smoke::demo_matches demo-keyed "${DEMO_SECONDS}" --region "${region}"
}

#######################################
# Press and release a key with Shift held.
# Arguments:
#   The key's QMP name.
#######################################
smoke::shifted() {
  qmp::key_state shift true && qmp::key "$1" && qmp::key_state shift false
}

#######################################
# Click the middle of the demo's named box.
# Arguments:
#   The box's name.
#######################################
smoke::click_demo_middle() {
  local x y
  read -r x y < <(smoke::demo_middle "$1") || return 1
  smoke::click_at "${x}" "${y}" || return 1
  smoke::input_done
}

# Toolkit-demo R71, R34, R35: `Hello`, Left twice and `X` typed in the field,
# and `ab1` in the digits field, which keeps the 1.
step_demo_typing() {
  local key region
  smoke::demo_page text || return 1
  smoke::windows || return 1
  region="$(smoke::demo_content_region)" || return 1
  smoke::click_demo_middle text-field || return 1
  smoke::shifted h || return 1
  for key in e l l o left left; do
    qmp::key "${key}" || return 1
  done
  smoke::shifted x || return 1
  smoke::click_demo_middle text-digits || return 1
  for key in a b 1; do
    qmp::key "${key}" || return 1
  done
  smoke::input_done
  smoke::demo_matches demo-typed "${DEMO_SECONDS}" --region "${region}"
}

# Toolkit-demo R72, R74, R71: the pointer over the list's thumb shows the bar
# and the thumb hovered, and a drag of 120 pixels down moves it and fills the
# rows.
step_demo_bar_drag() {
  local x y w h region step
  smoke::demo_page collections || return 1
  smoke::windows || return 1
  read -r x y w h < <(smoke::demo_box collections-list-thumb) || return 1
  region="$(smoke::demo_content_region)" || return 1
  smoke::point_at $((x + w / 2)) $((y + h / 2)) || return 1
  smoke::input_done
  smoke::demo_matches demo-bar-hover "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  qmp::button true || return 1
  for ((step = 1; step <= 10; step++)); do
    smoke::point_at $((x + w / 2)) $((y + h / 2 + DEMO_DRAG_STEP * step)) \
      || return 1
    sleep "${MOVE_STEP_GAP}"
  done
  qmp::button false || return 1
  smoke::input_done
  smoke::demo_matches demo-bar-dragged "${DEMO_SECONDS}" --region "${region}"
}

# Toolkit-demo R73, R71: a click below the dragged thumb pages the list.
step_demo_bar_page() {
  local x y w h region
  read -r x y w h < <(smoke::demo_box collections-list-thumb) || return 1
  region="$(smoke::demo_content_region)" || return 1
  smoke::click_at $((x + w / 2)) \
    $((y + DEMO_DRAG_STEP * 10 + h + DEMO_PAGE_BELOW)) || return 1
  smoke::input_done
  smoke::demo_matches demo-bar-paged "${DEMO_SECONDS}" --region "${region}"
}

# Toolkit-demo R38, R71: ten wheel notches over the list scroll it.
step_demo_scroll() {
  local region
  region="$(smoke::demo_content_region)" || return 1
  smoke::wheel_over_list || return 1
  smoke::demo_matches demo-scrolled "${DEMO_SECONDS}" --region "${region}"
}

#######################################
# Drag the demo's window's bottom-right corner, from 2 pixels outside the frame
# (the border is 1 unit), ten moves of the step, and wait for the window to be
# the size the drag makes it.
# Globals:
#   DEMO_SECONDS
#   SMOKE_FACTOR
# Arguments:
#   The step of each move to the right, and the step of each move down, in
#   pixels, negative to make the window smaller.
#######################################
smoke::demo_drag_corner() {
  local x y w h corner_x corner_y step
  smoke::windows || return 1
  read -r x y w h < <(smoke::demo_window) || return 1
  corner_x=$((x + w + SMOKE_FACTOR + 2))
  corner_y=$((y + h + SMOKE_FACTOR + 2))
  smoke::point_at "${corner_x}" "${corner_y}" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true || return 1
  for ((step = 1; step <= 10; step++)); do
    smoke::point_at $((corner_x + $1 * step)) $((corner_y + $2 * step)) \
      || return 1
    sleep "${MOVE_STEP_GAP}"
  done
  qmp::button false || return 1
  smoke::input_done
  smoke::await_field "Toolkit Demo" 5 $((w + $1 * 10)) "${DEMO_SECONDS}" \
    && smoke::await_field "Toolkit Demo" 6 $((h + $2 * 10)) "${DEMO_SECONDS}"
}

# Toolkit-demo R47, R71: a drag from 2 pixels outside the frame's bottom-right
# corner (the border is 1 unit) makes the window 200 pixels narrower and lower,
# and the rest of the rows use the boxes of its new size.
step_demo_resize() {
  smoke::demo_drag_corner $((-DEMO_RESIZE_STEP_X)) $((-DEMO_RESIZE_STEP_Y)) \
    || return 1
  DEMO_SET=resized-
  smoke::demo_matches demo-resized "${DEMO_SECONDS}" \
    --region "$(smoke::demo_content_region)"
}

# Toolkit-showcase R44: a click on the Controls row shows the Controls page.
step_demo_sidebar() {
  smoke::demo_page controls || return 1
  smoke::demo_matches demo-controls "${DEMO_SECONDS}" \
    --region "$(smoke::demo_content_region)"
}

# Toolkit-showcase R44: `Switch` typed in the search field, then Enter, shows
# the Controls page at its Switch section.
step_demo_search() {
  local key
  smoke::windows || return 1
  smoke::click_demo_middle search || return 1
  smoke::shifted s || return 1
  for key in w i t c h; do
    qmp::key "${key}" || return 1
  done
  qmp::key ret || return 1
  smoke::input_done
  DEMO_PAGE=controls
  smoke::demo_matches demo-search "${DEMO_SECONDS}" \
    --region "$(smoke::demo_content_region)"
}

# Toolkit-showcase R44: a drag to the window's least size hides the sidebar, a
# click on the menu button shows it over the page, and Escape hides it again;
# a drag the other way gives the window its size back. The boxes of the least
# size are the set with no prefix.
step_demo_overlay() {
  local region
  smoke::demo_drag_corner $((-DEMO_LEAST_STEP_X)) $((-DEMO_LEAST_STEP_Y)) \
    || return 1
  DEMO_SET=""
  DEMO_PAGE=narrow
  region="$(smoke::demo_content_region)" || return 1
  # The window is narrow enough to show the Files window behind it, whose
  # dates change from one boot to the next: desktop_matches leaves them out.
  smoke::desktop_matches demo-hidden "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  smoke::click_demo_middle narrow-menu || return 1
  smoke::desktop_matches demo-overlay "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  qmp::key esc || return 1
  smoke::input_done
  smoke::desktop_matches demo-closed "${DEMO_SECONDS}" --region "${region}" \
    || return 1
  smoke::demo_drag_corner "${DEMO_LEAST_STEP_X}" "${DEMO_LEAST_STEP_Y}" \
    || return 1
  DEMO_SET=resized-
  DEMO_PAGE=controls
  smoke::demo_clear_search
}

#######################################
# Empty the demo's search field, which shows every row of the sidebar again,
# and collapse the Controls row the search expanded, so the rows are where
# demo-boxes.txt has them.
#######################################
smoke::demo_clear_search() {
  local key
  smoke::windows || return 1
  smoke::click_demo_middle search || return 1
  qmp::key end || return 1
  for key in 1 2 3 4 5 6; do
    qmp::key backspace || return 1
  done
  smoke::input_done
  sleep "${MOVE_SETTLE}"
  smoke::click_demo_middle row-expand-controls || return 1
  sleep "${MOVE_SETTLE}"
}

#######################################
# Wait until the demo's named box shows on screen as the reference has it, so
# that what a click changes is drawn before the next input goes to it. The
# window record is not waited for: it is rewritten only once a second.
# Globals:
#   DEMO_SECONDS
# Arguments:
#   The reference's name, the box's name and any other compare options.
#######################################
smoke::demo_shows() {
  local region
  region="$(smoke::demo_box "$2" | tr ' ' ,)" || return 1
  smoke::demo_matches "$1" "${DEMO_SECONDS}" --region "${region}" "${@:3}"
}

#######################################
# Drag with the left button from one pixel to another. The end point and the
# release go in one command, so one report: the tablet merges an unread report
# into the next with the same buttons, so a move sent alone could take the
# place of an unread press. Nothing else is waited for: the row's screen match
# is the check.
# Globals:
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
# Arguments:
#   The x and y of the press, then of the release.
#######################################
smoke::demo_drag() {
  local x y
  smoke::point_at "$1" "$2" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true || return 1
  x="$(qmp::axis_value "$3" "${SMOKE_SCREEN_W}")"
  y="$(qmp::axis_value "$4" "${SMOKE_SCREEN_H}")"
  qmp::send "{\"type\":\"abs\",\"data\":{\"axis\":\"x\",\"value\":${x}}},\
{\"type\":\"abs\",\"data\":{\"axis\":\"y\",\"value\":${y}}},\
{\"type\":\"btn\",\"data\":{\"down\":false,\"button\":\"left\"}}" || return 1
  smoke::input_done
}

# Canvas-slider R35: with the Controls page at its Slider section, a drag of
# the first slider's knob from its place at 40 to its place at 80 moves it,
# and the caption says so.
step_demo_slider() {
  local x y w h progress knob=$((DEMO_KNOB_UNITS * SMOKE_FACTOR))
  local from to
  # The demo relaunched since the resize row, so its window has its first size.
  DEMO_SET=""
  smoke::windows || return 1
  smoke::click_demo_middle row-expand-controls || return 1
  smoke::demo_shows demo-slider-open row-slider || return 1
  smoke::click_demo_middle row-slider || return 1
  DEMO_PAGE=controls
  progress="$(smoke::demo_box controls-slider-progress | tr ' ' ,)" || return 1
  smoke::demo_shows demo-slider-before controls-volume --ignore "${progress}" \
    || return 1
  read -r x y w h < <(smoke::demo_box controls-slider) || return 1
  from=$((x + knob / 2 + (w - knob) * 40 / 100))
  to=$((x + knob / 2 + (w - knob) * 80 / 100))
  smoke::demo_drag "${from}" $((y + h / 2)) "${to}" $((y + h / 2)) || return 1
  smoke::demo_shows demo-slider controls-volume --ignore "${progress}" \
    || return 1
  smoke::click_demo_middle row-expand-controls || return 1
  # The closed row puts the Icons & images row back, where the next row clicks.
  smoke::demo_shows demo-slider-closed row-icons --ignore "${progress}"
}

# Canvas-slider R35: with the Icons & images page at its Pointer area section,
# a left drag from inside the picture to right of its view draws a line to
# there, and the caption says where the pointer was last.
step_demo_pointer_area() {
  local x y w h progress
  DEMO_SET=""
  smoke::windows || return 1
  # The page shown is still the Controls page, with its moving progress bar.
  progress="$(smoke::demo_box controls-slider-progress | tr ' ' ,)" || return 1
  smoke::click_demo_middle row-expand-icons || return 1
  smoke::demo_shows demo-pointer-open row-pointer-area --ignore "${progress}" \
    || return 1
  smoke::click_demo_middle row-pointer-area || return 1
  DEMO_PAGE=icons
  smoke::demo_shows demo-pointer-before icons-pointer-section || return 1
  read -r x y w h < <(smoke::demo_box icons-pointer-area) || return 1
  smoke::demo_drag $((x + DEMO_POINTER_IN * SMOKE_FACTOR)) $((y + h / 2)) \
    $((x + w + DEMO_POINTER_OUT * SMOKE_FACTOR)) $((y + h / 2)) || return 1
  # The release shares its report with the drag's end, so this match also shows
  # the release was read. Only then is the next click sent: its move, read with
  # an unread release, would draw the line on to the sidebar.
  smoke::demo_shows demo-pointer icons-pointer-section || return 1
  smoke::click_demo_middle row-expand-icons || return 1
  # The next row stops the demo, so this row ends with a screen compare after
  # its last input (steadier-speed-checks R13): the closed row puts the
  # Behavior row back, where the next row clicks.
  smoke::demo_shows demo-pointer-done row-behavior
}

# Toolkit-demo R44, toolkit-showcase R44: with the Controls page scrolled to
# its Progress bar section by the sidebar's child row, of three screendumps,
# the progress bar's box differs, and the rest of the screen is the same. The
# page's scroll leaves its scroll indicator on screen for about 1160 ms
# (toolkit-demo R40), so the step settles after the click and takes dumps
# until three in a row match outside the progress box (smoke-flakes R1, R2).
# The Controls row is collapsed again after them, which puts the rows back.
step_demo_animates() {
  local progress noted deadline
  smoke::demo_page controls || return 1
  smoke::windows || return 1
  smoke::click_demo_middle row-expand-controls || return 1
  sleep "${MOVE_SETTLE}"
  noted="$(smoke::noted_input "Toolkit Demo" input)" || return 1
  smoke::click_demo_middle row-progress-bar || return 1
  smoke::await_input "Toolkit Demo" "${noted}" 2 "input check" || return 1
  smoke::settle "Toolkit Demo" input >/dev/null || return 1
  deadline=$((SECONDS + DEMO_SECONDS))
  progress="$(smoke::demo_box controls-progress | tr ' ' ,)" || return 1
  smoke::open_instance || return
  smoke::await_still_outside "${progress}" "${deadline}" \
    animate-a animate-b animate-c || return 1
  smoke::differs "${step_scratch}/animate-a.ppm" "${step_scratch}/animate-b.ppm" \
    --only "${progress}" \
    || smoke::differs "${step_scratch}/animate-b.ppm" \
      "${step_scratch}/animate-c.ppm" --only "${progress}" \
    || return 1
  smoke::click_demo_middle row-expand-controls
}

#######################################
# Take screendumps DEMO_ANIMATE_GAP apart until three in a row match outside
# a box, each with the next, then leave them as the three named dumps, oldest
# first (smoke-flakes R2). The scroll indicator holds still before it fades,
# so two matching dumps don't show it gone.
# Globals:
#   DEMO_ANIMATE_GAP
#   DEMO_SECONDS
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
#   scratch, step_scratch
# Arguments:
#   The box "x,y,w,h" to leave out, the SECONDS value to give up at, and the
#   names of the first, second and third dump.
# Returns:
#   0 when three in a row matched, 1 when none did in time or a compare
#   failed (its own line is printed).
#######################################
smoke::await_still_outside() {
  local box="$1" deadline="$2" first="$3" second="$4" third="$5" status
  qmp::screendump "${scratch}/${first}.ppm" || return 1
  sleep "${DEMO_ANIMATE_GAP}"
  qmp::screendump "${scratch}/${second}.ppm" || return 1
  sleep "${DEMO_ANIMATE_GAP}"
  qmp::screendump "${scratch}/${third}.ppm" || return 1
  while :; do
    status=0
    smoke::imagecmp compare "${step_scratch}/${first}.ppm" \
      "${step_scratch}/${second}.ppm" \
      --region "0,0,${SMOKE_SCREEN_W},${SMOKE_SCREEN_H}" \
      --ignore "${box}" >/dev/null || status=$?
    if ((status == 0)); then
      smoke::imagecmp compare "${step_scratch}/${second}.ppm" \
        "${step_scratch}/${third}.ppm" \
        --region "0,0,${SMOKE_SCREEN_W},${SMOKE_SCREEN_H}" \
        --ignore "${box}" >/dev/null || status=$?
    fi
    ((status == 0)) && return 0
    ((status == 1)) || return 1
    if ((SECONDS >= deadline)); then
      printf '%s: the screen did not settle outside the progress box within %s s (scroll indicator, R40)\n' \
        "$(smoke::step_name)" "${DEMO_SECONDS}" >&2
      return 1
    fi
    mv -- "${scratch}/${second}.ppm" "${scratch}/${first}.ppm" || return 1
    mv -- "${scratch}/${third}.ppm" "${scratch}/${second}.ppm" || return 1
    sleep "${DEMO_ANIMATE_GAP}"
    qmp::screendump "${scratch}/${third}.ppm" || return 1
  done
}

#######################################
# Print the region "x,y,w,h" of the demo's window with its title bar and a
# margin round them, which shows the not-responding mark and the unresponsive
# overlay as well as the content.
# Globals:
#   DEMO_MARGIN
#   DEMO_TITLE_UNITS
#   SMOKE_FACTOR
#######################################
smoke::demo_frame_region() {
  local x y w h bar=$((DEMO_TITLE_UNITS * SMOKE_FACTOR))
  read -r x y w h < <(smoke::demo_window) || return 1
  echo "$((x - DEMO_MARGIN)),$((y - bar - DEMO_MARGIN)),$((w + 2 * DEMO_MARGIN)),$((h + bar + 2 * DEMO_MARGIN))"
}

#######################################
# Stop the demo, or let it go on. A stop settles the demo first, so it has
# handled every message sent to it before (R13).
# Arguments:
#   The signal: STOP or CONT.
#######################################
smoke::demo_signal() {
  if [[ "$1" == STOP ]]; then
    smoke::settle "Toolkit Demo" stop >/dev/null || return 1
  fi
  step_line "${PIDOF}; kill -$1 \$(pidof_ demo)" || return 1
  smoke::input_done
}

#######################################
# Let the stopped demo go on, which answers at once: the record says ok.
# Globals:
#   DEMO_SECONDS
#######################################
smoke::demo_continue() {
  smoke::demo_signal CONT || return 1
  smoke::await_state "Toolkit Demo" ok "${DEMO_SECONDS}"
}

# Toolkit-demo R48, R49, R71, toolkit-showcase R44: with the demo stopped on
# its Behavior page, a press on Count shows pressed and the record marks the
# window not responding within 8 seconds of it, and the window shows the mark
# (`frozen-marked`); the release does nothing the screen shows. The demo
# goes on, shows the Text page and is stopped again: a click 4 pixels in from
# the field's right edge and the keys `abc` wait for the app (file-tracking
# R46), so the field shows what it had. It goes on, shows
# the Collections page and is stopped again: the wheel still scrolls the
# list, which shows its placeholder rows.
step_demo_frozen() {
  local x y w h key content frame pressed_at
  smoke::demo_page behavior || return 1
  smoke::windows || return 1
  content="$(smoke::demo_content_region)" || return 1
  read -r x y < <(smoke::demo_middle behavior-count) || return 1
  smoke::demo_signal STOP || return 1
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  pressed_at="${SECONDS}"
  qmp::button true || return 1
  smoke::input_done
  smoke::await_state "Toolkit Demo" not-responding \
    $((DEMO_MARK_SECONDS - SECONDS + pressed_at)) || return 1
  smoke::demo_matches frozen-pressed "${DEMO_SECONDS}" --region "${content}" \
    || return 1
  qmp::button false || return 1
  frame="$(smoke::demo_frame_region)" || return 1
  smoke::demo_matches frozen-marked "${DEMO_SECONDS}" --region "${frame}" \
    || return 1
  smoke::demo_continue || return 1
  smoke::demo_page text || return 1
  smoke::demo_signal STOP || return 1
  read -r x y w h < <(smoke::demo_box text-field) || return 1
  smoke::click_at $((x + w - DEMO_FIELD_INSET)) $((y + h / 2)) || return 1
  for key in a b c; do
    qmp::key "${key}" || return 1
  done
  smoke::input_done
  smoke::await_state "Toolkit Demo" not-responding "${DEMO_MARK_SECONDS}" \
    || return 1
  smoke::demo_matches frozen-typed "${DEMO_SECONDS}" --region "${content}" \
    || return 1
  smoke::demo_continue || return 1
  smoke::demo_page collections || return 1
  smoke::demo_signal STOP || return 1
  smoke::wheel_over_list || return 1
  smoke::await_state "Toolkit Demo" not-responding "${DEMO_MARK_SECONDS}" \
    || return 1
  smoke::demo_matches frozen-scrolled "${DEMO_SECONDS}" --region "${content}" \
    || return 1
  # Desktop R28, R70: the stopped app's menu still opens, with its Quit reading
  # Force Quit; Escape closes it.
  smoke::click_desktop title-files "${DESKTOP_CLICK_INSET}" || return 1
  smoke::demo_matches frozen-menu "${DEMO_SECONDS}" \
    --region "${DESKTOP_MENU_REGION}" || return 1
  qmp::key esc
}

# Toolkit-demo R49, R71: the demo, continued, answers at once: the record says
# ok, and the window shows what it was sent: the Collections page with its
# rows filled.
step_demo_resumes() {
  local frame
  smoke::demo_continue || return 1
  frame="$(smoke::demo_frame_region)" || return 1
  smoke::demo_matches demo-resumed "${DEMO_SECONDS}" --region "${frame}"
}

# Toolkit-demo R48, R53, R71: a click on the freeze button, and nothing more,
# blocks the app's event loop for 10 seconds: the record marks the window not
# responding within 8 seconds of the click, then ok within 15 of it.
step_demo_freeze_button() {
  local x y clicked_at
  smoke::demo_page behavior || return 1
  smoke::windows || return 1
  read -r x y < <(smoke::demo_middle behavior-freeze) || return 1
  clicked_at="${SECONDS}"
  smoke::click_at "${x}" "${y}" || return 1
  smoke::await_state "Toolkit Demo" not-responding "${DEMO_FREEZE_MARK_SECONDS}" \
    || return 1
  smoke::await_state "Toolkit Demo" ok \
    $((DEMO_FREEZE_END_SECONDS - SECONDS + clicked_at))
}

# Toolkit-demo R49, R71: a killed demo's window is unresponsive within 5
# seconds, shows no hover over Count, and its close button takes it away with
# its worker.
step_demo_killed() {
  local x y worker frame
  smoke::windows || return 1
  worker="$(smoke::wfield "Toolkit Demo" 1)"
  [[ -n "${worker}" ]] || return 1
  step_line "${PIDOF}; kill -9 \$(pidof_ demo)" || return 1
  smoke::await_state "Toolkit Demo" unresponsive "${DEMO_SECONDS}" || return 1
  read -r x y < <(smoke::demo_middle behavior-count) || return 1
  frame="$(smoke::demo_frame_region)" || return 1
  smoke::point_at "${x}" "${y}" || return 1
  smoke::input_done
  smoke::demo_matches killed-hover "${DEMO_SECONDS}" --region "${frame}" \
    || return 1
  smoke::click_window "Toolkit Demo" close || return 1
  smoke::await_state "Toolkit Demo" gone "${DEMO_SECONDS}" || return 1
  smoke::await_gone "${worker}" \
    && smoke::await_no_apps '^org\.solibre\.demo ' "${DEMO_SECONDS}"
}

# Toolkit-demo Q4: the worker's frame times, after the demo's rows: at least
# 100 partial frames with a p95 of at most 33.0 ms, and at least 5 full frames
# with one of at most 150.0 ms. The counts are printed, so a failure names
# them.
step_worker_frame_times() {
  step_line "cat ${DISPLAY_RUNTIME}/core/frame-times" || return 1
  local partial full
  partial="$(grep -E '^worker-partial [0-9]+ [0-9.]+ [0-9.]+ [0-9.]+$' \
    <<<"${SESSION_OUT}" || true)"
  full="$(grep -E '^worker-full [0-9]+ [0-9.]+ [0-9.]+ [0-9.]+$' \
    <<<"${SESSION_OUT}" || true)"
  smoke::frame_times_verdict "worker frame times" "${partial}" "${full}" \
    "${Q4_PARTIAL_MIN_FRAMES}" "${Q4_FULL_MIN_FRAMES}" "${Q4_PARTIAL_P95}" \
    "${Q4_FULL_P95}"
}

# R29, desktop Q8: an idle core, and the desktop and its worker, and System
# Settings and its worker, use no CPU.
# The desktop's worker is the display-worker that no window of the record
# names: the record lists the test clients' workers' windows, and the desktop's
# bar and dock are not among them.
step_idle_core() {
  local line="${PIDOF}; cpu_() { cut -d' ' -f14,15 /virtual/processes/\$1/stat; };"
  line+=' core=$(pidof_ display-core); desktop=$(pidof_ desktop); worker=;'
  line+=" named=\" \$(while read -r p _; do printf '%s ' \$p; done"
  line+=" <${DISPLAY_RUNTIME}/core/windows)\";"
  line+=' for p in $(pidof_ display-worker); do'
  line+=' case "$named" in *" $p "*) ;; *) worker=$p;; esac; done;'
  line+=' settings=$(pidof_ system-settings); sw=;'
  line+=" while read -r p _ _ _ _ _ _ _ _ _ t; do"
  line+=' [ "$t" = "System Settings" ] && sw=$p;'
  line+=" done <${DISPLAY_RUNTIME}/core/windows;"
  line+=' sleep 2; ca=$(cpu_ $core); da=$(cpu_ $desktop); wa=$(cpu_ $worker);'
  line+=' sa=$(cpu_ $settings); xa=$(cpu_ $sw);'
  line+=' sleep 3; cb=$(cpu_ $core); db=$(cpu_ $desktop); wb=$(cpu_ $worker);'
  line+=' sb=$(cpu_ $settings); xb=$(cpu_ $sw);'
  line+=' echo "idle core $ca | $cb"; echo "idle desktop $da | $db";'
  line+=' echo "idle worker $wa | $wb";'
  line+=' echo "idle settings $sa | $sb"; echo "idle settings-worker $xa | $xb"'
  step_line "${line}" 15 || return 1
  local who got
  for who in core desktop worker settings settings-worker; do
    got="$(grep -E "^idle ${who} [0-9]+ [0-9]+ \| [0-9]+ [0-9]+\$" \
      <<<"${SESSION_OUT}")"
    [[ "${got#idle "${who}" }" =~ ^([0-9]+\ [0-9]+)\ \|\ ([0-9]+\ [0-9]+)$ ]] \
      && [[ "${BASH_REMATCH[1]}" == "${BASH_REMATCH[2]}" ]] || return 1
  done
}

#######################################
# Succeed when the serial log has the text, waiting up to the seconds for it.
# A prompt may come before the text on its line.
# Arguments:
#   The text, and the seconds to wait.
#######################################
smoke::await_log() {
  local deadline=$((SECONDS + $2))
  while :; do
    tr -d '\r' <"${SESSION_LOG}" | grep -qF -- "$1" && return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

# R33: a killed core comes back with the scene.
step_display_restarts() {
  smoke::rest_display || return 1
  local line="${PIDOF}; ${OLD_CHILDREN} old=\$(pidof_ display-core); kill -9 \$old;"
  line+=' for try in 1 2 3 4 5 6 7 8 9 10; do sleep 0.5;'
  line+=' new=$(pidof_ display-core);'
  line+=' [ -n "$new" ] && [ "$new" != "$old" ] && break; done;'
  line+=" ${LEFT_CHILDREN} echo \"pids \$old \$new\""
  step_line "${line}" || return 1
  grep -qE '^pids [0-9]+ [0-9]+$' <<<"${SESSION_OUT}" && step_has_line 'left 0' \
    || return 1
  smoke::screen_matches scene-light 30
}

# R4, R16, R22: a device helper that is told to stop takes the core with it,
# and both come back with the scene.
step_seat_restarts() {
  smoke::rest_display || return 1
  local line="${PIDOF}; ${OLD_CHILDREN} oh=\$(pidof_ device-helper); oc=\$(pidof_ display-core);"
  line+=' kill $oh; for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20;'
  line+=' do sleep 0.5; nh=$(pidof_ device-helper); nc=$(pidof_ display-core);'
  line+=' [ -n "$nh" ] && [ -n "$nc" ] && [ "$nh" != "$oh" ]'
  line+=' && [ "$nc" != "$oc" ] && break; done;'
  line+=" ${LEFT_CHILDREN}"
  line+=' echo "pids $oh $nh $oc $nc";'
  line+=" $(smoke::kmsg_find '*"display-core: lost the device helper"*')"
  step_line "${line}" 30 || return 1
  grep -qE '^pids [0-9]+ [0-9]+ [0-9]+ [0-9]+$' <<<"${SESSION_OUT}" \
    && step_has_line 'left 0' \
    && grep -q '^kmsg-found .*display-core: lost the device helper' \
      <<<"${SESSION_OUT}" || return 1
  smoke::screen_matches scene-light 30
}

# R35, R36: a core that keeps failing hands the window to a shell on tty1.
step_display_falls_back() {
  local kills line
  for ((kills = 1; kills <= FALLBACK_KILLS; kills++)); do
    line="${PIDOF}; core=\$(pidof_ display-core); [ -n \"\$core\" ] && kill -9 \$core;"
    line+=' for try in 1 2 3 4 5 6 7 8 9 10; do sleep 0.5;'
    line+=' new=$(pidof_ display-core);'
    line+=' [ -n "$new" ] && [ "$new" != "$core" ] && break; done;'
    line+=' echo "pids $core $new"'
    step_line "${line}" || return 1
    if smoke::await_log "${FALLBACK_LINE}" "${FALLBACK_WAIT}"; then
      break
    fi
  done
  smoke::await_log "${FALLBACK_LINE}" 0 || return 1
  line="${PIDOF}; ${TTYOF}; for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20;"
  line+=" do sleep 0.5; found=0; for t in \$(ttyof_ bash); do"
  line+=" [ \"\$t\" = ${TTY1} ] && found=1; done; [ \$found = 1 ] && break; done;"
  line+=' for t in $(ttyof_ bash); do echo "bashtty $t"; done;'
  line+=' echo "core [$(pidof_ display-core)] helper [$(pidof_ device-helper)$(pidof_ process-helper)] desktop [$(pidof_ desktop)]";'
  line+=" ${STRAY_PROCESSES} echo strays-checked"
  step_line "${line}" 15 || return 1
  step_has_line "bashtty ${TTY1}" \
    && step_has_line 'core [] helper [] desktop []' \
    && step_has_line strays-checked && ! grep -q '^stray ' <<<"${SESSION_OUT}"
}
