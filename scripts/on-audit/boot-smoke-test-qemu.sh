#!/usr/bin/env bash
#
# Task: boots the built disk under QEMU, by UEFI and directly, and checks it
#
# Boot the built disk headless twice under QEMU, once through UEFI and once
# directly. The UEFI boot is a typed Bash session on the serial port; the
# direct boot is checked from its log. Each boot uses a scratch copy of the
# disk, so the built disk and the firmware are never changed. The UEFI boot
# at scale 2 runs beside the others, as a second run of this script with a
# scratch folder of its own: each QEMU takes two of the host's processors,
# and the rows' times stay far inside their limits.
#
# When:    the audit's smoke step, and make smoke.
# How:     run (bash) on the Mac; QEMU runs natively.
# Started: scripts/on-audit/audit.bash, the Makefile's smoke goal.
#
# Usage: scripts/on-audit/boot-smoke-test-qemu.sh
#
# BUILD_DIR is where the built files are (default: build). TIMEOUT is the
# limit in seconds (default: 120) for the direct boot and for the UEFI
# boot's wait for its first prompt. STEP_TIMEOUT (default 15) and
# POWEROFF_TIMEOUT (default 30) are the limits of the session's steps.
# SMOKE_UNTIL stops the run after a boot or a row of it, that boot alone
# running. SMOKE_PART is for the script itself: the name of the run's part
# it is, the folder under the scratch folder it keeps its files in.

set -euo pipefail

if ((BASH_VERSINFO[0] < 4 || (BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] < 4))); then
  echo "error: Bash 4.4 or later is required (brew install bash)" >&2
  exit 1
fi

readonly BUILD_DIR="${BUILD_DIR:-build}"
readonly TIMEOUT="${TIMEOUT:-120}"
HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
readonly HERE
readonly QEMU_SH="${HERE}/../during-make/run-boot-qemu.sh"
# shellcheck source=scripts/lib/remove-what-a-run-made.sh disable=SC1091
source "${HERE}/../lib/remove-what-a-run-made.sh"
# shellcheck source=scripts/lib/step-timing-and-reports.sh disable=SC1091
source "${HERE}/../lib/step-timing-and-reports.sh"
# shellcheck source=scripts/lib/show-what-is-running.sh disable=SC1091
source "${HERE}/../lib/show-what-is-running.sh"
# shellcheck source=scripts/on-audit/boot-smoke/serial-session.sh disable=SC1091
source "${HERE}/boot-smoke/serial-session.sh"
# shellcheck source=scripts/on-audit/boot-smoke/qmp-session.sh disable=SC1091
source "${HERE}/boot-smoke/qmp-session.sh"
# shellcheck source=scripts/on-audit/boot-smoke/scan-kernel-log.sh disable=SC1091
source "${HERE}/boot-smoke/scan-kernel-log.sh"
# shellcheck source=scripts/on-audit/boot-smoke/display-screendumps.sh disable=SC1091
source "${HERE}/boot-smoke/display-screendumps.sh"
# shellcheck source=scripts/on-audit/boot-smoke/window-steps.sh disable=SC1091
source "${HERE}/boot-smoke/window-steps.sh"
# shellcheck source=scripts/on-audit/boot-smoke/desktop-rows.sh disable=SC1091
source "${HERE}/boot-smoke/desktop-rows.sh"
# shellcheck source=scripts/on-audit/boot-smoke/config-service-steps.sh disable=SC1091
source "${HERE}/boot-smoke/config-service-steps.sh"
# shellcheck source=scripts/on-audit/boot-smoke/pinned-places-steps.sh disable=SC1091
source "${HERE}/boot-smoke/pinned-places-steps.sh"
readonly CMDLINE_FILE="${HERE}/../../config/boot.cmdline"

# Each check is "label|needle". A needle that starts with "=" must be a whole
# line, and any other must appear in a line.
readonly UEFI_CHECKS=(
  "kernel booted|Linux version"
  "boot loader entry|init: boot loader entry: dev.efi"
  "edition mounted|init: mounted edition dev (erofs, read-only) at /system/current"
  "root listing at boot|=init: / contains: applications components library system users virtual volumes"
  "library listing|=init: /library contains: caches logs settings state"
  "runtime listing|=init: /virtual/runtime contains: machine users"
  "root mount|init: mount / btrfs rw"
  "devices mount|init: mount /virtual/devices devtmpfs rw"
  "processes mount|init: mount /virtual/processes proc rw"
  "kernel mount|init: mount /virtual/kernel sysfs rw"
  "runtime mount|init: mount /virtual/runtime tmpfs rw"
  "edition mount|init: mount /system/current erofs ro"
  "boot partition mount|init: mount /system/boot vfat ro"
  "edition is read-only|init: write to /system/current refused: Read-only file system"
  "banner|init: booted Solibre dev on Linux"
)
# The mounts the edition init prints, in the order the kernel lists them.
readonly UEFI_MOUNTS="init: mount /virtual/devices devtmpfs rw
init: mount /virtual/processes proc rw
init: mount /virtual/kernel sysfs rw
init: mount / btrfs rw
init: mount /system/current erofs ro
init: mount /system/boot vfat ro
init: mount /virtual/runtime tmpfs rw"
# Texts that must not appear anywhere in the UEFI log.
readonly UEFI_ABSENT=(
  "init: cannot start a shell"
  "init: cannot start the"
  "init: the config service keeps failing"
  "init: the pinned-places service keeps failing"
  "no job control"
)
readonly DIRECT_STOP='init: error:|Kernel panic'
readonly DIRECT_CHECKS=(
  "no boot loader entry|init: boot loader entry: none"
  "library listing|=init: /library contains: caches logs settings state"
  "banner|init: booted Solibre dev on Linux"
  "powers off|init: powering off"
)

# The session: "label|function", in order. Each function sends its input and
# checks the step's output.
readonly SESSION_STEPS=(
  "bash 5.3 unpatched|step_version"
  "runs as uid 0|step_uid"
  "environment|step_environment"
  "ls from toybox|step_ls"
  "no /etc|step_no_etc"
  "edition read-only|step_read_only"
  "process substitution|step_substitution"
  "job control|step_job_control"
  "line editing|step_line_editing"
  "history|step_history"
  "terminal description|step_terminal"
  "orphans reaped|step_orphans"
  "shell restarts|step_restart"
  "root listing|step_root_listing"
  "console log level|step_console_level"
  "sandbox|step_sandbox"
  "gui|step_gui"
  "root listing after gui|step_root_listing"
  "display at scale 1|step_display_scale"
  "scene shown|step_scene_shown"
  "display identities|step_display_identities"
  "desktop identity|step_desktop_identity"
  "user folders|step_user_folders"
  "machine keys off|step_machine_keys_off"
  "cursor follows|step_cursor_follows"
  "relative move|step_relative_move"
  "typing|step_typing"
  "keyboard hotplug|step_keyboard_hotplug"
  "settings start|step_settings_start"
  "frame time|step_frame_time"
  "idle core|step_idle_core"
  "windows shown|step_windows_shown"
  "worker identities|step_worker_identities"
  "window click|step_window_click"
  "key routing|step_key_routing"
  "focus by click|step_focus_by_click"
  "window move|step_window_move"
  "worker killed|step_worker_killed"
  "worker stuck|step_worker_stuck"
  "theme to a stopped app|step_theme_to_stopped_app"
  "app killed|step_app_killed"
  "forced close|step_forced_close"
  "windows return|step_windows_return"
  "config service|step_config_service"
  "config fresh defaults|step_config_fresh_defaults"
  "config survives restart|step_config_survives_restart"
  "pinned places reconnect|step_pinned_places_reconnect"
  "pinned places service|step_pinned_places_service"
  "device helper killed|step_device_helper_killed"
  "process helper killed|step_process_helper_killed"
  "window close|step_window_close"
  "display restarts|step_display_restarts"
  "config heals|step_config_heals"
  "config hand edit|step_config_hand_edit"
  "config migrates|step_config_migrates"
  "seat restarts|step_seat_restarts"
  "display falls back|step_display_falls_back"
  "root listing after display|step_root_listing"
  "powers off|step_poweroff"
)
# The second boot, at 2560 x 1600 and scale 2 (display-core R43, Q3).
readonly SCALE2_STEPS=(
  "desktop shown|step_desktop_shown"
  "dock launch|step_dock_launch|launch"
  "frame time at scale 2|step_frame_time_scale2"
  "demo shown|step_demo_shown"
  "demo hover|step_demo_hover"
  "demo press|step_demo_press"
  "demo keys|step_demo_keys"
  "demo typing|step_demo_typing"
  "demo bar drag|step_demo_bar_drag"
  "demo bar page|step_demo_bar_page"
  "demo scroll|step_demo_scroll"
  "demo resize|step_demo_resize"
  "demo animates|step_demo_animates"
  "demo frozen|step_demo_frozen"
  "demo resumes|step_demo_resumes"
  "demo freeze button|step_demo_freeze_button"
  "demo killed|step_demo_killed"
  "demo relaunch|step_demo_relaunch|launch"
  "demo stays open|step_demo_stays_open"
  "demo reopen|step_demo_reopen"
  "files launch|step_files_launch|launch"
  "files browse|step_files_browse"
  "files trash|step_files_trash"
  "files go to folder|step_files_go_to"
  "files new window|step_files_new_window"
  "focus by window|step_focus_by_window"
  "system about|step_system_about"
  "app about|step_app_about"
  "demo parts|step_demo_parts"
  "dialog above|step_dialog_above"
  "panel hides|step_panel_hides"
  "demo undo|step_demo_undo"
  "demo view menu|step_demo_view_menu"
  "demo sidebar|step_demo_sidebar"
  "demo search|step_demo_search"
  "demo overlay|step_demo_overlay"
  "editor open|step_editor_open|launch"
  "editor status bar|step_editor_status_bar"
  "editor typing|step_editor_typing"
  "editor hung typing|step_editor_hung_typing"
  "editor save|step_editor_save"
  "editor quit|step_editor_quit"
  "sheet open|step_sheet_open|launch"
  "sheet edit|step_sheet_edit"
  "sheet hung|step_sheet_hung"
  "sheet save|step_sheet_save"
  "sheet quit|step_sheet_quit"
  "files quit|step_files_quit"
  "demo slider|step_demo_slider"
  "demo pointer area|step_demo_pointer_area"
  "hung quit|step_hung_quit"
  "worker frame times|step_worker_frame_times"
  "settings open|step_settings_open|launch"
  "settings dark|step_settings_dark"
  "settings hung|step_settings_hung"
  "settings keyboard|step_settings_keyboard"
  "settings kept|step_settings_kept"
  "powers off|step_poweroff"
)
readonly STEP_SECONDS="${STEP_TIMEOUT:-15}"
readonly POWEROFF_SECONDS="${POWEROFF_TIMEOUT:-30}"
# The seconds a prompt may take after Ctrl-C and after exit (Q2).
readonly QUICK_SECONDS="${QUICK_TIMEOUT:-5}"
# The seconds the job control step lets `sleep` start before Ctrl-C.
readonly JOB_SETTLE="${JOB_SETTLE:-1}"
readonly SYSTEM_CURRENT="/system/current"
readonly COMMANDS="${SYSTEM_CURRENT}/commands"
readonly SHELL_BUNDLES="${COMMANDS}/org.gnu.bash:${COMMANDS}/net.landley.toybox"
readonly TOYBOX_LS="${COMMANDS}/net.landley.toybox/ls"
readonly BASH_PATH="${COMMANDS}/org.gnu.bash/bash"
readonly ROOT_ENTRIES="applications components library system users virtual volumes"
readonly SANDBOX_CHECK="${COMMANDS}/org.solibre.sandbox/sandbox-check"
# What sandbox-check prints when every case passes, then the status line and
# the count of the files it left in its new, empty working folder.
readonly SANDBOX_LINES="sandbox-check: allowed call runs: ok
sandbox-check: listed call fails with its errno: ok
sandbox-check: unlisted call kills the process: ok
sandbox-check: other thread is filtered: ok
sandbox-check: 32-bit call kills the process: ok
sandbox-check: x32 call kills the process: ok
sandbox-check: path rules refuse what they leave out: ok
status 0
files 0"
# gui-toolchain R41: gui-check lists the input devices libinput sees, runs its
# twelve cases and shapes text; the step waits GUI_TIMEOUT seconds.
readonly GUI_TIMEOUT="${GUI_TIMEOUT:-60}"
readonly GUI_CHECK="${COMMANDS}/org.solibre.gui-check/gui-check"
readonly GUI_INTER="${SYSTEM_CURRENT}/fonts/me.rsms.inter/InterVariable.ttf"
# The patterns of the lines after the device lines, in order: the cases, then
# the status of the full run, the shaped glyph lines and the failures.
readonly GUI_LINES=(
  'gui-check: c\+\+ runtime: ok'
  'gui-check: libudev lists devices as display: ok'
  'gui-check: libudev sees hotplug as display: ok'
  'gui-check: libinput lists devices: ok'
  'gui-check: libinput loads quirks: ok'
  'gui-check: libinput sees hotplug: ok'
  'gui-check: xkbcommon maps keys: ok'
  'gui-check: freetype renders: ok'
  'gui-check: harfbuzz kerns: ok'
  'gui-check: harfbuzz joins arabic: ok'
  'gui-check: harfbuzz forms emoji: ok'
  'gui-check: monospace advances: ok'
  'status 0'
  'A \[[1-9][0-9]* 0 [1-9][0-9]* 0 0 0\]'
  'empty \[\]'
  'bad \[[0-9]+ 0 [1-9][0-9]* 0 0 0\]'
  'gui-check: missing\.ttf: cannot open resource'
  'status 1'
  'usage: gui-check \[devices \| shape <font file> <text>\]'
  'status 2'
)
readonly TEMP_FOLDER="/virtual/runtime/machine/org.gnu.bash"

# The run's limit and the seconds past which a run is told it is near it (the
# desktop spec's Q5), and the seconds a launch row may take from its click.
readonly LIMIT_SECONDS=420
readonly NEAR_SECONDS=360
readonly LAUNCH_SECONDS=20

scratch=""
# The scratch folder as the compare steps see it.
step_scratch="/scratch"
# The run of this script that boots at scale 2 beside this one, when this
# one started it, and the file its output goes to.
part_pid=""
part_output=""
qemu_pid=""
exited_on_own=0
failed=0
# The run's failures before the boot running, which start_boot sets aside.
failed_before=0
# When the run, the boot and the row began, in the clock's seconds.
run_start=0
boot_start=0
row_start=0
# The stop point (smoke-until R2 to R4), from SMOKE_UNTIL: the boot to run
# alone, and the row to stop after; empty to run everything.
until_boot=""
until_row=""

#######################################
# Read the stop point from SMOKE_UNTIL, <boot> or <boot>:<row>, and exit with
# status 2 when it names no boot, or no row of its boot (smoke-until R6).
# Globals:
#   SMOKE_UNTIL
#   until_boot (set)
#   until_row (set)
#######################################
read_stop_point() {
  local point="${SMOKE_UNTIL:-}" rows=() row
  [[ -n "${point}" ]] || return 0
  until_boot="${point%%:*}"
  [[ "${point}" != *:* ]] || until_row="${point#*:}"
  case "${until_boot}" in
    uefi) rows=("shell prompt|" "${SESSION_STEPS[@]}") ;;
    scale2) rows=("shell prompt|" "${SCALE2_STEPS[@]}") ;;
    direct) rows=("${DIRECT_CHECKS[@]}") ;;
    *)
      printf 'smoke test: SMOKE_UNTIL names no boot: %s\n' "${point}" >&2
      exit 2
      ;;
  esac
  [[ -n "${until_row}" ]] || return 0
  for row in "${rows[@]}"; do
    [[ "${row%%|*}" != "${until_row}" ]] || return 0
  done
  printf 'smoke test: SMOKE_UNTIL names no %s row: %s\n' "${until_boot}" \
    "${until_row}" >&2
  exit 2
}

#######################################
# Succeed when the run includes the boot named.
# Globals:
#   until_boot
# Arguments:
#   The boot: uefi, scale2 or direct.
#######################################
runs_boot() {
  [[ -z "${until_boot}" || "${until_boot}" == "$1" ]]
}

#######################################
# Succeed when the run stops after the row named.
# Globals:
#   until_row
# Arguments:
#   The row's label.
#######################################
stops_after() {
  [[ -n "${until_row}" && "$1" == "${until_row}" ]]
}

#######################################
# The clock the smoke test's times read, in whole seconds. A test replaces it.
# Outputs:
#   The seconds since the epoch.
#######################################
smoke_now() {
  date +%s
}

#######################################
# Stop QEMU if it is running and end the session; the run's cleanup removes the
# scratch files, and calls this first.
# Globals:
#   qemu_pid
#   scratch
#######################################
cleanup() {
  qmp::close
  smoke::comparer_close
  smoke::close_instance
  session::close
  stop_qemu
}

#######################################
# Kill QEMU if it is running, and wait for it to end.
# Globals:
#   qemu_pid
#######################################
stop_qemu() {
  if [[ -n "${qemu_pid}" ]]; then
    kill "${qemu_pid}" 2>/dev/null || true
    wait "${qemu_pid}" 2>/dev/null || true
    qemu_pid=""
  fi
}

#######################################
# Exit with a message if a built file is missing.
# Globals:
#   BUILD_DIR
#######################################
require_artifacts() {
  local name
  for name in solibre.img bzImage initramfs.cpio; do
    if [[ ! -f "${BUILD_DIR}/${name}" ]]; then
      echo "${BUILD_DIR}/${name} missing; run 'make build' first" >&2
      exit 1
    fi
  done
}

#######################################
# Print the lines of a log that are complete, leaving out a last line that
# QEMU is still writing.
# Arguments:
#   Path of the log.
#######################################
complete_lines() {
  if [[ -n "$(tail -c 1 "$1")" ]]; then
    sed '$d' "$1"
  else
    cat -- "$1"
  fi
}

#######################################
# Start QEMU in the background and wait until it exits, a complete line of
# its serial log matches the stop pattern, or TIMEOUT runs out. Then stop it.
# Globals:
#   TIMEOUT
#   exited_on_own
#   qemu_pid
# Arguments:
#   The log to write, the stop pattern, and the run-boot-qemu.sh arguments.
#######################################
boot() {
  local log="$1" stop="$2" deadline
  shift 2
  : >"${log}"
  "${QEMU_SH}" "$@" --serial "${log}" 2>>"${scratch}/qemu.err" &
  qemu_pid=$!
  deadline=$((SECONDS + TIMEOUT))
  exited_on_own=0
  while ((SECONDS < deadline)); do
    if ! kill -0 "${qemu_pid}" 2>/dev/null; then
      exited_on_own=1
      break
    fi
    if complete_lines "${log}" | grep -qE -- "${stop}"; then
      break
    fi
    sleep 0.2
  done
  stop_qemu
}

#######################################
# Print one check as PASS or FAIL, and note a failure.
# Globals:
#   failed
# Arguments:
#   The label, the needle and the log.
#######################################
run_check() {
  local label="$1" needle="$2" log="$3" found=1
  if [[ "${needle}" == =* ]]; then
    grep -qxF -- "${needle#=}" "${log}" && found=0
  else
    grep -qF -- "${needle}" "${log}" && found=0
  fi
  if ((found == 0)); then
    printf '  PASS  %s\n' "${label}"
  else
    printf '  FAIL  %s  (expected: %s)\n' "${label}" "${needle#=}"
    failed=1
  fi
}

#######################################
# Run the checks of a boot against its log, without its carriage returns.
# Arguments:
#   The log, then the checks.
#######################################
run_checks() {
  local log="$1" check
  shift
  tr -d '\r' <"${log}" >"${log}.text"
  for check in "$@"; do
    run_check "${check%%|*}" "${check#*|}" "${log}.text"
    # The direct boot's checks are its rows (smoke-until R4).
    if [[ "${until_boot}" == direct ]] && stops_after "${check%%|*}"; then
      return 0
    fi
  done
  if grep -qF 'init: error:' "${log}.text"; then
    printf '  FAIL  no init error  (expected: no line with init: error:)\n'
    failed=1
  else
    printf '  PASS  no init error\n'
  fi
}

#######################################
# Check that the mount lines of a boot are exactly UEFI_MOUNTS, so a stray
# mount, such as efivarfs left mounted, is caught.
# Globals:
#   UEFI_MOUNTS
#   failed
# Arguments:
#   The log, which run_checks has already turned into <log>.text.
#######################################
check_mount_table() {
  local actual
  actual="$(grep '^init: mount ' "$1.text" || true)"
  if [[ "${actual}" == "${UEFI_MOUNTS}" ]]; then
    echo "  PASS  mount table"
  else
    printf '  FAIL  mount table  (expected: exactly %s)\n' \
      "$(tr '\n' ';' <<<"${UEFI_MOUNTS}")"
    failed=1
  fi
}

#######################################
# Check that no line of the UEFI log holds one of the absent texts.
# Globals:
#   UEFI_ABSENT
#   failed
# Arguments:
#   The log, which run_checks has already turned into <log>.text.
#######################################
check_absent() {
  local text
  for text in "${UEFI_ABSENT[@]}"; do
    if grep -qF -- "${text}" "$1.text"; then
      printf '  FAIL  no "%s"  (expected: no line with it)\n' "${text}"
      failed=1
    else
      printf '  PASS  no "%s"\n' "${text}"
    fi
  done
}

# ── The session's steps ─────────────────────────────────────────────────────

#######################################
# Send a line and wait for the next prompt; the output is in SESSION_OUT.
# Arguments:
#   The text to send without its carriage return, and optionally the seconds
#   to wait (STEP_SECONDS by default).
#######################################
step_line() {
  local offset
  offset="$(session::offset)"
  session::send '%s\r' "$1"
  session::await "${offset}" "${2:-${STEP_SECONDS}}"
}

#######################################
# Succeed when the step's output has the text as a whole line.
# Arguments:
#   The text.
#######################################
step_has_line() {
  grep -qxF -- "$1" <<<"${SESSION_OUT}"
}

#######################################
# Succeed when a line of the step's output holds the text.
# Arguments:
#   The text.
#######################################
step_has_part() {
  grep -qF -- "$1" <<<"${SESSION_OUT}"
}

# R21: the shell reports the plain 5.3 release.
# shellcheck disable=SC2016 # the guest expands the variables
step_version() {
  step_line 'echo "$BASH_VERSION"' && step_has_line '5.3.0(1)-release'
}

# R28: the shell runs as uid 0.
# shellcheck disable=SC2016 # the guest expands the variables
step_uid() {
  step_line 'echo "uid $EUID $UID"' && step_has_line 'uid 0 0'
}

# R28: the shell starts with the environment the spec gives.
# shellcheck disable=SC2016 # the guest expands the variables
step_environment() {
  local want="${SHELL_BUNDLES}|${TEMP_FOLDER}|vt100|${BASH_PATH}|"
  step_line 'echo "$PATH|$TMPDIR|$TERM|$SHELL|${HISTFILE-unset}"' \
    && step_has_line "${want}"
}

# R20: ls is the toybox applet.
step_ls() {
  step_line 'type ls' && step_has_line "ls is ${TOYBOX_LS}"
}

# R22: there is no /etc.
step_no_etc() {
  step_line 'ls /etc; echo "status $?"' \
    && step_has_part '/etc: No such file or directory' \
    && step_has_line 'status 1'
}

# The edition is read-only.
step_read_only() {
  step_line 'touch /system/current/probe; echo "status $?"' \
    && step_has_part 'Read-only file system' && step_has_line 'status 1'
}

# Bash needs /virtual/processes for process substitution.
step_substitution() {
  step_line 'cat <(echo substituted)' && step_has_line 'substituted'
}

# R28: Ctrl-C ends the foreground job and shows a prompt in time.
# shellcheck disable=SC2016 # the guest expands the variables
step_job_control() {
  local offset
  offset="$(session::offset)"
  session::send 'sleep 30\r'
  sleep "${JOB_SETTLE}"
  session::send '\003'
  session::await "${offset}" "${QUICK_SECONDS}" \
    && step_line 'echo "status $?"' && step_has_line 'status 130'
}

# Readline edits the line (Ctrl-A, Ctrl-E).
step_line_editing() {
  local offset
  offset="$(session::offset)"
  session::send 'cho edited\001e\r'
  session::await "${offset}" "${STEP_SECONDS}" && step_has_line 'edited'
}

# Readline recalls the last line with the up arrow.
step_history() {
  local offset
  step_line 'echo recalled' || return 1
  offset="$(session::offset)"
  session::send '\033[A\r'
  session::await "${offset}" "${STEP_SECONDS}" && step_has_line 'recalled'
}

# R21: Ctrl-L clears the screen with the vt100 description.
step_terminal() {
  local offset
  offset="$(session::offset)"
  session::send '\014'
  session::await "${offset}" "${STEP_SECONDS}" \
    && [[ "${SESSION_RAW}" == *$'\033[H\033[J'* ]]
}

# R32: init reaps a process that nothing else waits for.
# shellcheck disable=SC2016 # the guest expands the variables
step_orphans() {
  # The grandchild's parent ends at once, so init adopts it and must reap it.
  local line='p=$(bash -c "sleep 1 >&- 2>&- & echo \$!");'
  line+=' for try in $(seq 1 15); do [ -e /virtual/processes/$p ] || break;'
  line+=' sleep 0.2; done;'
  line+=' if [ -e /virtual/processes/$p ]; then echo not reaped;'
  line+=' else echo reaped; fi'
  step_line "${line}" \
    && step_has_line 'reaped'
}

# R31: a shell that exits is back at a prompt within Q2 seconds.
step_restart() {
  step_line 'exit' "${QUICK_SECONDS}"
}

# R22: the root holds only the edition's folders.
# shellcheck disable=SC2016 # the guest expands the command
step_root_listing() {
  step_line 'echo $(ls -A /)' \
    && step_has_line "${ROOT_ENTRIES}"
}

# R42: only errors and worse reach the consoles once the shells run.
# shellcheck disable=SC2016 # the guest expands the variable
step_console_level() {
  local line='read -r level _ </virtual/processes/sys/kernel/printk;'
  line+=' echo "level $level"'
  step_line "${line}" \
    && step_has_line 'level 4'
}

# process-identities R18, R19: the sandbox helper kills what it should in the
# booted system and leaves nothing, a core file included, in its new empty
# working folder in the temp folder. The lines are compared whole, so their
# order is checked too.
# shellcheck disable=SC2016 # the guest expands the variables
step_sandbox() {
  local line='(cd "$(mktemp -d)" || exit;'
  local got
  line+=" ${SANDBOX_CHECK}; echo \"status \$?\";"
  line+=' shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")'
  step_line "${line}" || return 1
  got="$(grep -E '^(sandbox-check: |status |files )' <<<"${SESSION_OUT}")"
  [[ "${got}" == "${SANDBOX_LINES}" ]]
}

# gui-toolchain R41: succeeds when the lines, up to the first that is not a
# device line, hold the keyboard's line and then a line ending in `: pointer`.
gui_devices_in_order() {
  local keyboard=-1 pointer=-1 index line
  local -r keyboard_line='^event[0-9]+:\ AT\ Translated\ Set\ 2\ keyboard:\ keyboard$'
  for index in "${!lines[@]}"; do
    line="${lines[index]}"
    [[ "${line}" == event* ]] || break
    if ((keyboard < 0)) && [[ "${line}" =~ ${keyboard_line} ]]; then
      keyboard="${index}"
    fi
    if [[ "${line}" =~ ^event[0-9]+:\ .*:\ pointer$ ]]; then
      pointer="${index}"
    fi
  done
  ((keyboard >= 0 && pointer > keyboard))
}

# gui-toolchain R41: gui-check proves libinput on our libudev, the text
# libraries and the fonts in the booted system, and leaves nothing, a core
# file included, in its new empty working folder. The keyboard's line and a
# pointer line come first, then the lines of GUI_LINES, then the file count.
# shellcheck disable=SC2016 # the guest expands the variables
step_gui() {
  local line='(cd "$(mktemp -d)" || exit;'
  local got index
  local -a lines
  line+=" g=${GUI_CHECK}; i=${GUI_INTER}; \"\$g\" devices; \"\$g\";"
  line+=' echo "status $?"; echo "A [$("$g" shape "$i" A)]";'
  line+=" echo \"empty [\$(\"\$g\" shape \"\$i\" '')]\";"
  line+=' echo "bad [$("$g" shape "$i" $'"'"'\xff'"'"')]";'
  line+=' "$g" shape missing.ttf A; echo "status $?"; "$g" bogus;'
  line+=' echo "status $?"; shopt -s dotglob nullglob; f=(*);'
  line+=' echo "files ${#f[@]}")'
  step_line "${line}" "${GUI_TIMEOUT}" || return 1
  got="$(grep -E '^(event|gui-check: |status |files |A \[|empty \[|bad \[|usage: )' \
    <<<"${SESSION_OUT}")"
  mapfile -t lines <<<"${got}"
  gui_devices_in_order || return 1
  # Drop the device lines, which come first, then compare the rest.
  while ((${#lines[@]} > 0)) && [[ "${lines[0]}" == event* ]]; do
    lines=("${lines[@]:1}")
  done
  ((${#lines[@]} == ${#GUI_LINES[@]} + 1)) || return 1
  for index in "${!GUI_LINES[@]}"; do
    [[ "${lines[index]}" =~ ^${GUI_LINES[index]}$ ]] || return 1
  done
  [[ "${lines[-1]}" == 'files 0' ]]
}

#######################################
# Send poweroff and wait for QEMU to exit on its own. Init's line may come
# after the next prompt, on the prompt's line.
# Globals:
#   SESSION_OUT
#   exited_on_own
# Arguments:
#   None.
#######################################
step_poweroff() {
  local offset waited=0
  offset="$(session::offset)"
  session::send 'poweroff\r'
  # Five looks a second, so a poweroff that is quick costs no more.
  while ((waited < POWEROFF_SECONDS * 5)) \
    && kill -0 "${qemu_pid}" 2>/dev/null; do
    sleep 0.2
    waited=$((waited + 1))
  done
  ! kill -0 "${qemu_pid}" 2>/dev/null || return 1
  exited_on_own=1
  session::drain "${offset}"
  grep -qE 'init: powering off$' <<<"${SESSION_OUT}"
}

#######################################
# Note the clock at the start of a boot, which starts its first row, and
# print the date and time it starts. The run's failures so far are kept in
# failed_before, so end_boot can tell whether this boot failed.
# Globals:
#   boot_start
#   failed
#   failed_before
#   row_start
# Arguments:
#   The boot's name.
#######################################
start_boot() {
  boot_start="$(smoke_now)"
  row_start="${boot_start}"
  # The run's failures so far, kept apart so end_boot can tell this boot's.
  failed_before="${failed}"
  failed=0
  printf '[%s] start: boot %s\n' "$(date '+%F %T')" "$1"
}

#######################################
# Print the date and time the boot ended, ok or failed, with its seconds,
# then how long it took, and add the run's earlier failures back.
# Globals:
#   boot_start
#   failed
#   failed_before
# Arguments:
#   The boot's name.
#######################################
end_boot() {
  local seconds=$(($(smoke_now) - boot_start))
  if ((failed == 0)); then
    printf '[%s] ok: boot %s (%d s)\n' "$(date '+%F %T')" "$1" "${seconds}"
  else
    printf '[%s] ==> boot %s failed (%d s)\n' "$(date '+%F %T')" "$1" \
      "${seconds}"
  fi
  printf 'boot %s: %d s\n' "$1" "${seconds}"
  failed=$((failed | failed_before))
}

#######################################
# Print one session step's result as filesystem-hierarchy R36 says, then its
# seconds since the step before on a line of its own, and note a failure. A
# launch row that passes but took more than LAUNCH_SECONDS fails.
# Globals:
#   LAUNCH_SECONDS
#   failed
#   row_start
# Arguments:
#   The label, the step's status and, for a launch row, "launch".
#######################################
report_step() {
  local label="$1" status="$2" now seconds
  now="$(smoke_now)"
  seconds=$((now - row_start))
  row_start="${now}"
  if ((status == 0 && seconds > LAUNCH_SECONDS)) && [[ "${3:-}" == launch ]]; then
    printf '  FAIL  %s  (expected: within %d seconds, not %d)\n' \
      "${label}" "${LAUNCH_SECONDS}" "${seconds}"
    failed=1
  elif ((status == 0)); then
    printf '  PASS  %s\n' "${label}"
  else
    printf '  FAIL  %s\n' "${label}"
    failed=1
  fi
  printf '  time  %s  %d s\n' "${label}" "${seconds}"
}

#######################################
# Print the run's seconds and, past NEAR_SECONDS, that it is near the limit.
# Globals:
#   LIMIT_SECONDS
#   NEAR_SECONDS
#   run_start
#######################################
print_totals() {
  local seconds
  seconds=$(($(smoke_now) - run_start))
  printf 'smoke test: %d s\n' "${seconds}"
  if ((seconds > NEAR_SECONDS)); then
    printf 'smoke test: near the %d s limit\n' "${LIMIT_SECONDS}"
  fi
}

#######################################
# Drive the shell on the serial port through SESSION_STEPS. After a failure
# the later steps fail without sending.
# Globals:
#   TIMEOUT
# Arguments:
#   The steps, each "label|function", or "label|function|launch" for a row
#   that starts an app, which report_step holds to its seconds.
#######################################
run_session() {
  local entry status=0 rest step kind
  if session::await 0 "${TIMEOUT}"; then
    report_step "shell prompt" 0
  else
    report_step "shell prompt" 1
    status=1
  fi
  ! stops_after "shell prompt" || return 0
  for entry in "$@"; do
    rest="${entry#*|}"
    step="${rest%%|*}"
    kind=""
    [[ "${rest}" != *'|'* ]] || kind="${rest#*|}"
    if ((status == 0)); then
      "${step}" || status=1
    fi
    report_step "${entry%%|*}" "${status}" "${kind}"
    ! stops_after "${entry%%|*}" || return 0
  done
}

#######################################
# Make a fresh scratch copy of the built disk, as a clone where the file
# system can (macOS), so each boot starts from the built image (R43).
# Globals:
#   BUILD_DIR
# Arguments:
#   The copy's path.
#######################################
copy_image() {
  cp -c -- "${BUILD_DIR}/solibre.img" "$1" 2>/dev/null \
    || cp -- "${BUILD_DIR}/solibre.img" "$1"
}

#######################################
# A UEFI boot: start QEMU with a screen and a QMP monitor on a fresh copy of
# the disk, run the steps, wait for QEMU to exit, and check the whole log.
# Globals:
#   SMOKE_SCREEN_H
#   SMOKE_SCREEN_W
# Arguments:
#   The boot's name (its files are <name>.log, <name>.img and <name>.fd), the
#   screen's factor over 1280 x 800, then the steps, each "label|function".
#######################################
uefi_boot() {
  local name="$1" factor="$2" base="${scratch}/serial" qmp="${scratch}/qmp"
  local log="${scratch}/$1.log"
  shift 2
  start_boot "${name}"
  smoke::screen "${factor}"
  # Before QEMU and its pipes, so the comparer inherits none of them.
  smoke::comparer_open \
    || printf 'smoke test: image comparer: cannot start\n' >&2
  mkfifo "${base}.in" "${base}.out" "${qmp}.in" "${qmp}.out"
  copy_image "${scratch}/${name}.img"
  "${QEMU_SH}" uefi "${scratch}/${name}.img" --vars "${scratch}/${name}.fd" \
    --serial-pipe "${base}" --screen "${SMOKE_SCREEN_W}x${SMOKE_SCREEN_H}" \
    --qmp "${qmp}" 2>>"${scratch}/qemu.err" &
  qemu_pid=$!
  session::open "${base}" "${log}" "${qemu_pid}"
  if ! qmp::open "${qmp}" "${scratch}/${name}-qmp.log"; then
    report_step "qmp session" 1
  fi
  run_session "$@"
  stop_qemu
  session::close
  qmp::close
  rm -f -- "${base}.in" "${base}.out" "${qmp}.in" "${qmp}.out" \
    "${scratch}/${name}.img"
  run_checks "${log}" "${UEFI_CHECKS[@]}"
  check_mount_table "${log}"
  check_absent "${log}"
  end_boot "${name}"
}

#######################################
# The direct boot: start QEMU on the kernel and initramfs of the build, with
# a fresh copy of the disk, check its log, and check it shows no shell and
# exits on its own, unless the run stops at one of its checks.
# Globals:
#   BUILD_DIR
#   CMDLINE_FILE
#   DIRECT_CHECKS
#   DIRECT_STOP
#   exited_on_own
#   failed
#   until_row
#######################################
direct_boot() {
  copy_image "${scratch}/direct.img"
  start_boot direct
  boot "${scratch}/direct.log" "${DIRECT_STOP}" direct "${scratch}/direct.img" \
    --kernel "${BUILD_DIR}/bzImage" --initrd "${BUILD_DIR}/initramfs.cpio" \
    --cmdline-file "${CMDLINE_FILE}" --append poweroff
  run_checks "${scratch}/direct.log" "${DIRECT_CHECKS[@]}"
  if [[ -z "${until_row}" ]]; then
    if grep -qF -- "${SESSION_PROMPT}" "${scratch}/direct.log"; then
      echo "  FAIL  no shell  (expected: no prompt in the log)"
      failed=1
    else
      echo "  PASS  no shell"
    fi
    if ((exited_on_own == 1)); then
      echo "  PASS  QEMU exits on its own"
    else
      echo "  FAIL  QEMU exits on its own  (expected: exit before TIMEOUT)"
      failed=1
    fi
  fi
  end_boot direct
}

#######################################
# Start the boot at scale 2 as a run of its own, beside this one, with its
# output kept in a file: unless a stop point picks one boot, or this run is
# itself a part.
# Globals:
#   BASH, part_output (set), part_pid (set), scratch, SMOKE_PART, until_boot
#######################################
start_part() {
  [[ -z "${until_boot}" && -z "${SMOKE_PART:-}" ]] || return 0
  part_output="${scratch}/scale2.out"
  SMOKE_UNTIL=scale2 SMOKE_PART=scale2 "${BASH}" "$0" >"${part_output}" 2>&1 &
  part_pid=$!
}

#######################################
# Stop the part this run started, on any way out; it waits for its own QEMU.
# Globals:
#   part_pid
#######################################
stop_part() {
  [[ -n "${part_pid}" ]] || return 0
  kill -TERM "${part_pid}" 2>/dev/null || true
  wait "${part_pid}" 2>/dev/null || true
}

#######################################
# Wait for the part this run started, print its output, and count its
# failure as this run's.
# Globals:
#   failed (set), part_output, part_pid (set)
#######################################
finish_part() {
  local status=0
  [[ -n "${part_pid}" ]] || return 0
  wait "${part_pid}" || status=$?
  part_pid=""
  cat -- "${part_output}"
  ((status == 0)) || failed=1
}

#######################################
# Print a boot's serial log under its heading, when the boot ran.
# Arguments:
#   The heading's name, and the log.
#######################################
print_log() {
  [[ -e "$2" ]] || return 0
  printf -- '--- %s serial output ---\n' "$1"
  cat -- "$2"
}

main() {
  # The host disk alone: the smoke test starts no step before its comparisons
  # (shared-store R1).
  sh "${HERE}/../during-make/any-refuse-when-disk-nearly-full.sh" || exit
  read_stop_point
  require_artifacts
  "${QEMU_SH}" firmware >/dev/null || exit 1
  # shellcheck disable=SC2119 # No suffix: no containers of the shared kind.
  cleanup_init
  cleanup_call cleanup
  cleanup_call stop_part
  # The run's file in build/activity/, so a watch and the other runs of the
  # checkout see a smoke test, which runs its boots outside the container. A
  # second whole run waits for the first, as both empty build/smoke/scratch;
  # each part is a command of its own.
  activity::open "${0#./}" ${SMOKE_PART:+"part ${SMOKE_PART}"} "$@"
  # The tree's build/smoke/scratch, which the compare steps see at /scratch
  # (two-instances R36), emptied first and again at the end; a part's is a
  # folder in it.
  scratch="$(CDPATH='' cd -- "${BUILD_DIR}" && pwd)/smoke/scratch"
  if [[ -n "${SMOKE_PART:-}" ]]; then
    scratch="${scratch}/${SMOKE_PART}"
    step_scratch="/scratch/${SMOKE_PART}"
  fi
  rm -rf -- "${scratch}"
  mkdir -p -- "${scratch}"
  cleanup_path "${scratch}"
  run_start="$(smoke_now)"
  start_part

  if runs_boot uefi; then
    echo "=== smoke test: UEFI boot ==="
    activity::step "$(step::now)" 'UEFI boot'
    uefi_boot uefi 1 "${SESSION_STEPS[@]}"
  fi

  if runs_boot scale2 && [[ -z "${part_output}" ]]; then
    echo "=== smoke test: UEFI boot at scale 2 ==="
    activity::step "$(step::now)" 'UEFI boot at scale 2'
    uefi_boot scale2 2 "${SCALE2_STEPS[@]}"
  fi

  if runs_boot direct; then
    echo "=== smoke test: direct boot ==="
    activity::step "$(step::now)" 'direct boot'
    direct_boot
  fi
  finish_part
  # A part's seconds are within the run's, which prints them.
  [[ -n "${SMOKE_PART:-}" ]] || print_totals

  if ((failed != 0)); then
    print_log UEFI "${scratch}/uefi.log"
    print_log 'scale 2' "${scratch}/scale2.log"
    print_log direct "${scratch}/direct.log"
    # What QEMU said on stderr, such as why it would not start, which the
    # serial logs can't show.
    if [[ -s "${scratch}/qemu.err" ]]; then
      printf -- '--- QEMU errors ---\n'
      cat -- "${scratch}/qemu.err"
    fi
    echo "SMOKE TEST FAILED"
    exit 1
  fi
  [[ -n "${SMOKE_PART:-}" ]] || echo "all checks passed"
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
