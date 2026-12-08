# Covers: filesystem-hierarchy R35, R36, R37; console-shell R37;
# process-identities R19; gui-toolchain R41; display-core R1, R8, R13, R25,
# R43, R58, R59; config-server R61, Q3
#
# The smoke test runs against a fake `brew` and a fake QEMU. The fake QEMU
# records its command line and its pid. A direct boot writes a scripted
# serial log and exits. A UEFI boot writes the log and a prompt on the FIFOs,
# then answers what the test types from a script, like the shell would, and
# writes what it read to ${FAKE_DIR}/typed. A boot with a QMP monitor gets a
# fake one that records each command in ${FAKE_DIR}/qmp.log and writes a file
# for a screendump, and a fake of Instance's library answers the image comparisons: a
# reference whose name is in FAKE_NO_MATCH never matches.

# shellcheck disable=SC2016 # The inputs are the guest's to expand.
# shellcheck disable=SC2030,SC2031 # `run` sets status and output for the helper.

load shard

setup() {
  skip_outside_shard
  work="$(mktemp -d)"
  fake="${work}/fake"
  mkdir -p "${work}/bin" "${work}/tmp" "${fake}" "${work}/build" \
    "${work}/prefix/share/qemu"
  printf 'code' >"${work}/prefix/share/qemu/edk2-x86_64-code.fd"
  printf 'vars' >"${work}/prefix/share/qemu/edk2-i386-vars.fd"
  printf 'disk' >"${work}/build/solibre.img"
  printf 'kernel' >"${work}/build/bzImage"
  printf 'initramfs' >"${work}/build/initramfs.cpio"
  cat >"${work}/bin/brew" <<BREW
#!/bin/sh
[ -z "\${FAKE_BREW_FAILS:-}" ] || exit 1
echo "${work}/prefix"
BREW
  cat >"${work}/bin/qemu-system-x86_64" <<'QEMU'
#!/usr/bin/env bash
for arg in "$@"; do
  case "${arg}" in
    file:*) serial="${arg#file:}" ;;
    pipe:*) pipe="${arg#pipe:}" ;;
    pipe,id=qmp,path=*) qmp="${arg#pipe,id=qmp,path=}" ;;
    -kernel) mode=direct ;;
    virtio-gpu-pci,*xres=2560,*) scale=2 ;;
    file=*,if=none,*) disk="${arg#file=}"; disk="${disk%%,*}" ;;
  esac
done
mode="${mode:-uefi}"
# The boot at 2560 x 1600 is the second UEFI boot, at scale 2: it reads its own
# log, when the test wrote one, and its own QMP record.
scale="${scale:-1}"
log="${FAKE_DIR}/uefi.log"
qmp_log="${FAKE_DIR}/qmp.log"
typed="${FAKE_DIR}/typed"
if [ "${scale}" = 2 ]; then
  typed="${FAKE_DIR}/typed2"
  [ ! -e "${FAKE_DIR}/scale2.log" ] || log="${FAKE_DIR}/scale2.log"
  qmp_log="${FAKE_DIR}/qmp2.log"
fi
# A run of the test starts with the windows as they were first.
[ "${scale}" != 1 ] || [ "${mode}" != uefi ] || rm -f "${FAKE_DIR}/phase" "${FAKE_DIR}/reads" "${FAKE_DIR}/moved" "${FAKE_DIR}/drags" "${FAKE_DIR}/device" "${FAKE_DIR}/process" "${FAKE_DIR}/two"
# The second boot counts the drags of its own: the bar's, then the resize's.
[ "${scale}" != 2 ] || rm -f "${FAKE_DIR}/drags" "${FAKE_DIR}/demo-phase" "${FAKE_DIR}/demo-reads" "${FAKE_DIR}/relall" "${FAKE_DIR}/rel2" "${FAKE_DIR}/gone-seen" "${FAKE_DIR}/super-n" "${FAKE_DIR}/super-q"
echo "${mode} $*" >>"${FAKE_DIR}/invocations"
echo "$$" >"${FAKE_DIR}/${mode}.pid"
printf 'written by a boot' >>"${disk}"
if [ "${mode}" = direct ]; then
  # The direct boot is the run's last, so the fake clock jumps from here.
  [ -z "${FAKE_LATE:-}" ] || touch "${FAKE_DIR}/late"
  # When the direct boot began, for the case that bounds how long it takes.
  printf '%s' "${EPOCHREALTIME}" >"${FAKE_DIR}/direct.start"
  cat "${FAKE_DIR}/direct.log" >"${serial}"
  [ -z "${FAKE_DIRECT_HANGS:-}" ] || exec sleep 30
  exit 0
fi
# The QMP monitor: it greets, records every command and answers it, until
# QEMU is gone.
qmp_monitor() {
  local parent="$1" line chunk part="" file moves=0
  exec 5<>"${qmp}.in" 6>"${qmp}.out"
  printf '{"QMP": {"version": {}, "capabilities": []}}\n' >&6
  while kill -0 "${parent}" 2>/dev/null; do
    # A read that times out part way through a line (the timeout runs from the
    # call, and a loaded host can deliver the line late) keeps what it got, and
    # the rest of the line follows.
    if ! IFS= read -r -t 0.2 chunk <&5; then
      part="${part}${chunk}"
      continue
    fi
    line="${part}${chunk}"
    part=""
    printf '%s %s\n' "${EPOCHREALTIME}" "${line}" >>"${qmp_log}"
    # A press, ten moves and a release drag a window: the record shows it moved.
    case "${line}" in
      *'"down":true'*'"btn"'* | *'"btn"'*'"down":true'*) moves=0 ;;
      *'"type":"abs"'*) moves=$((moves + 1)) ;;
      *'"btn"'*'"down":false'*)
        [ "${moves}" -lt 10 ] || { echo moved >"${FAKE_DIR}/moved"; echo x >>"${FAKE_DIR}/drags"; }
        ;;
    esac
    # The demo's window is marked for a while after a click on its freeze button
    # (the first left press after the demo was resumed), and gone after a click
    # on the close button of the window of a killed demo (the first one after).
    case "${line}" in
      *'"down":true,"button":"left"'*)
        case "$(cat "${FAKE_DIR}/demo-phase" 2>/dev/null)" in
          resumed) echo freezebtn >"${FAKE_DIR}/demo-phase"; echo 0 >"${FAKE_DIR}/demo-reads" ;;
          killed) echo gone >"${FAKE_DIR}/demo-phase" ;;
        esac
        ;;
    esac
    # The second boot's desktop rows: each release of the left button counts,
    # and so does each since the killed demo's window went (`rel2`), and each
    # Super+N and Super+Q, which the fake guest's records follow.
    if [ "${scale:-1}" = 2 ]; then
      case "${line}" in
        *'"down":false,"button":"left"'*)
          echo x >>"${FAKE_DIR}/relall"
          [ "$(cat "${FAKE_DIR}/demo-phase" 2>/dev/null)" != gone ] || touch "${FAKE_DIR}/gone-seen"
          [ ! -e "${FAKE_DIR}/gone-seen" ] || echo x >>"${FAKE_DIR}/rel2"
          ;;
        *'"data":"meta_l"'*'"data":"n"'*) echo x >>"${FAKE_DIR}/super-n" ;;
        *'"data":"meta_l"'*'"data":"q"'*) echo x >>"${FAKE_DIR}/super-q" ;;
      esac
    fi
    case "${line}" in
      *screendump*)
        file="${line#*\"filename\":\"}"
        printf 'P6\n1 1\n255\nabc' >"${file%%\"*}"
        ;;
    esac
    printf '{"return": {}}\n' >&6
  done
}
# The UEFI boot: the log, a prompt, then a scripted shell over the FIFOs.
if [ -n "${qmp:-}" ]; then
  qmp_monitor "$$" &
fi
exec 3>"${pipe}.out"
cat "${log}" >&3
[ -z "${FAKE_NO_PROMPT:-}" ] || exec sleep 30
exec 4<"${pipe}.in"
prompt=$'\033[?2004hbash-5.3# '
printf '%s' "${prompt}" >&3
buf=""
# Answers with a line, or with "wrong" for the input that starts with
# FAKE_BAD.
reply() {
  local text="$1"
  sleep "${FAKE_DELAY:-0}"
  [[ -z "${FAKE_BAD:-}" || "${buf}" != "${FAKE_BAD}"* ]] || text="wrong"
  printf '%s\r\n%s' "${text}" "${prompt}" >&3
  buf=""
}
# The lines sandbox-check prints when every case passes, then its status line
# and the count of files left in its working folder.
sandbox_reply() {
  local names=("allowed call runs" "listed call fails with its errno"
    "unlisted call kills the process" "other thread is filtered"
    "32-bit call kills the process" "x32 call kills the process"
    "path rules refuse what they leave out")
  local lines=() name
  for name in "${names[@]}"; do
    lines+=("sandbox-check: ${name}: ok")
  done
  if [ -n "${FAKE_SANDBOX_SWAP:-}" ]; then
    local first="${lines[0]}"
    lines[0]="${lines[1]}"
    lines[1]="${first}"
  fi
  if [ -n "${FAKE_SANDBOX_SIX:-}" ]; then
    unset 'lines[6]'
  fi
  lines+=("status ${FAKE_SANDBOX_STATUS:-0}" "files ${FAKE_SANDBOX_FILES:-0}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for the gui step's line when every case passes: the
# device lines, then the case lines, the full run's status, the shaped lines,
# the failures and the count of files left. FAKE_GUI_* change one thing each.
gui_reply() {
  local names=("c++ runtime" "libudev lists devices as display"
    "libudev sees hotplug as display" "libinput lists devices"
    "libinput loads quirks" "libinput sees hotplug" "xkbcommon maps keys"
    "freetype renders" "harfbuzz kerns" "harfbuzz joins arabic"
    "harfbuzz forms emoji" "monospace advances")
  local lines=() name result
  sleep "${FAKE_GUI_DELAY:-0}"
  [ -z "${FAKE_GUI_POINTER_FIRST:-}" ] \
    || lines+=("event1: QEMU Virtio Mouse: pointer")
  [ -n "${FAKE_GUI_NO_KEYBOARD:-}" ] \
    || lines+=("event2: AT Translated Set 2 keyboard: keyboard")
  [ -n "${FAKE_GUI_NO_POINTER:-}" ] || [ -n "${FAKE_GUI_POINTER_FIRST:-}" ] \
    || lines+=("event3: QEMU Virtio Mouse: pointer")
  for name in "${names[@]}"; do
    result="ok"
    [ "${name}" != "${FAKE_GUI_FAILED:-}" ] || result="failed (timed out)"
    lines+=("gui-check: ${name}: ${result}")
  done
  if [ -n "${FAKE_GUI_SWAP:-}" ]; then
    local first="${lines[2]}"
    lines[2]="${lines[3]}"
    lines[3]="${first}"
  fi
  local bad="bad [3 0 1100 0 0 0]" missing="gui-check: missing.ttf: cannot open resource"
  [ -z "${FAKE_GUI_BAD_EMPTY:-}" ] || bad="bad []"
  [ -z "${FAKE_GUI_MISSING_OK:-}" ] || missing="gui-check: missing.ttf: ok"
  lines+=("status ${FAKE_GUI_STATUS:-0}" "A [123 0 910 0 0 0]" "empty []"
    "${bad}" "${missing}" "status 1")
  local usage="usage: gui-check [devices | shape <font file> <text>]"
  [ -z "${FAKE_GUI_WRONG_USAGE:-}" ] || usage="usage: gui-check"
  lines+=("${usage}")
  lines+=("status ${FAKE_GUI_USAGE_STATUS:-2}" "files ${FAKE_GUI_FILES:-0}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for `cat` of the core's frame times at the boot's scale:
# FAKE_PARTIAL_<scale> and FAKE_FULL_<scale> give the counts and times after
# the kind's name.
frame_times_reply() {
  local partial="FAKE_PARTIAL_${scale}" full="FAKE_FULL_${scale}"
  local worker_partial="FAKE_WORKER_PARTIAL_${scale}"
  local worker_full="FAKE_WORKER_FULL_${scale}"
  printf 'partial %s\r\nfull %s\r\nworker-partial %s\r\nworker-full %s' \
    "${!partial:-150 8.0 12.5 20.0}" "${!full:-15 20.0 25.0 30.0}" \
    "${!worker_partial:-120 9.0 21.5 40.0}" "${!worker_full:-8 60.0 99.5 120.0}"
}
# What the guest prints for the line that lists the display's pids: the core,
# the device helper, the process helper, the test clients and the workers. The
# helpers' pids change as the steps kill them, and Two's worker's as it is
# killed. FAKE_CORE_MOVES puts the core's pid elsewhere once a helper has been
# killed. FAKE_DEVICE_MOVES gives the device helper a new pid with the process
# helper's kill.
display_pids_reply() {
  local device process two core=42
  device="$(cat "${FAKE_DIR}/device" 2>/dev/null || echo 55)"
  process="$(cat "${FAKE_DIR}/process" 2>/dev/null || echo 57)"
  two="$(cat "${FAKE_DIR}/two" 2>/dev/null || echo 102)"
  if [ -n "${FAKE_CORE_MOVES:-}" ] \
    && { [ -e "${FAKE_DIR}/device" ] || [ -e "${FAKE_DIR}/process" ]; }; then
    core=43
  fi
  printf 'pids %s %s %s 71,72 101,%s' "${core}" "${device}" "${process}" "${two}"
}
# What the guest prints for the step that kills the helper: the old and the new
# helper and core, and the core's line of the kernel log.
seat_restart_reply() {
  local lines=("pids 51 ${FAKE_SEAT_NEW-52} 61 62" "left ${FAKE_LEFT-0}")
  [ -n "${FAKE_NO_LOST_LOG:-}" ] \
    || lines+=("log display-core: lost the device helper")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for each kill of `display falls back`. Init's line goes
# to the serial port with the FAKE_FALLBACK_AFTERth kill.
fall_back_reply() {
  echo x >>"${FAKE_DIR}/kills"
  if [ "$(wc -l <"${FAKE_DIR}/kills")" -eq "${FAKE_FALLBACK_AFTER-3}" ]; then
    printf 'init: the display keeps failing; starting a shell on tty1\r\n' >&3
  fi
  printf 'pids 71 72'
}
# What the guest prints once the display has given up: the controlling terminal
# of each bash, and what is left of the helper and the core.
fallen_back_reply() {
  local lines=("bashtty 1088" "bashtty ${FAKE_BASH_TTY-1025}"
    "core [${FAKE_CORE_LEFT-}] helper [${FAKE_HELPER_LEFT-}] desktop [${FAKE_DESKTOP_LEFT-}]"
    ${FAKE_STRAY:+"stray /virtual/processes/9 ${FAKE_STRAY}"} "strays-checked")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for the step that sets scale 1 and restarts the core:
# the settings file, then the old and the new core's pids.
scale_reply() {
  local lines=("display scale=1" "pids 41 ${FAKE_NEW_CORE-42}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for the identities step: each process's status lines,
# the runtime folder's listing and the core's lines of the kernel log. FAKE_*
# change one thing each.
identities_reply() {
  local caps=00000000000000c0 bounding=0000000000000000 lines=()
  [ -z "${FAKE_HELPER_CAPS:-}" ] || caps=000001ffffffffff bounding=${caps}
  [ -z "${FAKE_HELPER_LOST:-}" ] || caps=0000000000000000
  lines+=("== device-helper" $'Uid:\t0\t0\t0\t0' $'Gid:\t0\t0\t0\t0' "Groups:"
    "NoNewPrivs:	1" "Seccomp:	${FAKE_DEVICE_SECCOMP:-2}"
    "CapInh:	0000000000000000" "CapPrm:	0000000000000000"
    "CapEff:	0000000000000000" "CapBnd:	0000000000000000"
    "CapAmb:	0000000000000000")
  lines+=("== process-helper" $'Uid:\t0\t0\t0\t0' $'Gid:\t0\t0\t0\t0' "Groups:"
    "NoNewPrivs:	${FAKE_NO_NEW_PRIVS:-1}" "Seccomp:	${FAKE_PROCESS_SECCOMP:-0}"
    "CapInh:	0000000000000000" "CapPrm:	${caps}" "CapEff:	${caps}" "CapBnd:	${bounding}"
    "CapAmb:	0000000000000000")
  lines+=("== display-core" "Uid:	${FAKE_CORE_UID:-100}	100	100	100"
    $'Gid:\t100\t100\t100\t100' "Groups:	${FAKE_CORE_GROUPS:-}"
    "CapPrm:	0000000000000000" "CapEff:	0000000000000000"
    "CapAmb:	0000000000000000")
  lines+=("== folder"
    "drwxr-xr-x    4 0        0              80 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display"
    "${FAKE_SEAT_MODE:-drwxr-s---}    2 0        100            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/seat"
    "srw-rw----    1 0        100             0 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/seat/devices"
    "srw-rw----    1 0        100             0 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/seat/processes"
    "drwxr-xr-x    2 100      100            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/core"
    "-rw-r--r--    1 100      100           120 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/core/frame-times"
    "${FAKE_APPS_MODE:-drwxr-s---}    2 100      102            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/apps"
    "${FAKE_WORKERS_MODE:-drwxrws---}    2 101      100            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/workers")
  lines+=("== log")
  [ -n "${FAKE_NO_KEYMAP_LOG:-}" ] \
    || lines+=("display-core: cannot compile the keymap; using the default")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# The windows of the first boot, one record line each (the spec's Window
# record): pid, id, x, y, width, height, focused, state, title. The record
# changes as the steps act: ${FAKE_DIR}/phase names what has happened and
# ${FAKE_DIR}/reads counts the reads since, so a window can be unresponsive for
# the first reads and gone after them.
set_phase() {
  [ "$1" != returned ] || rm -f "${FAKE_DIR}/moved"
  echo "$1" >"${FAKE_DIR}/phase"
  echo 0 >"${FAKE_DIR}/reads"
}
# How many lines a file of the fake's holds, 0 when it is not there.
count_of() {
  wc -l <"${FAKE_DIR}/$1" 2>/dev/null || echo 0
}
# The second boot's world once the killed demo's window has gone, by how many
# left releases (`n`) and Super+N and Super+Q there have been since, as the
# desktop rows make them: the demo's tile (2), its close button (3), its tile
# (4), Files' tile (5), a double click on a row (6, 7), Back (8), a place (9),
# Back (10), Super+N, the demo's window (11), the bar's title, an item and the
# close button of the About window of Solibre (12, 13, 14) and of the demo
# (15, 16, 17), Files' tile (18), a click on `Downloads` (19), a double click on
# `notes.txt` (20, 21), Super+Q of Text Editor, Files' tile (22), Super+Q of
# Files, Count (23) and the bar's title (24) and its Force Quit item (25).
world2() {
  local n sn sq
  n="$(count_of rel2)"
  sn="$(count_of super-n)"
  sq="$(count_of super-q)"
  demo_alive=0 demo_wins=0 files_alive=0 files_wins=0 files_title=Home
  editor_alive=0 editor_wins=0
  about="" focus=demo
  [ "${n}" -lt 2 ] || { demo_alive=1; demo_wins=1; }
  [ "${n}" -lt 3 ] || demo_wins=0
  [ "${n}" -lt 4 ] || demo_wins=1
  [ "${n}" -lt 5 ] || { files_alive=1; files_wins=1; focus=files; }
  [ "${n}" -lt 7 ] || files_title=Documents
  [ "${n}" -lt 8 ] || files_title=Home
  [ "${n}" -lt 9 ] || files_title=Documents
  [ "${n}" -lt 10 ] || files_title=Home
  [ "${sn}" -lt 1 ] || files_wins=2
  [ "${n}" -lt 11 ] || focus=demo
  [ "${n}" -ne 13 ] || about="About Solibre"
  [ "${n}" -ne 16 ] || about="About Toolkit Demo"
  [ "${n}" -lt 18 ] || focus=files
  [ "${n}" -lt 19 ] || files_title=Downloads
  [ "${n}" -lt 21 ] || { editor_alive=1 editor_wins=1 focus=editor; }
  [ "${sq}" -lt 1 ] || { editor_alive=0 editor_wins=0 focus=files; }
  [ "${sq}" -lt 2 ] || { files_alive=0 files_wins=0 focus=demo; }
  [ "${n}" -lt 25 ] || { demo_alive=0 demo_wins=0; }
}
# What the guest prints for the core's apps record, one line a running app:
# none before the first click of the second boot, the demo alone until it is
# killed, then what the world says. FAKE_APPS_EXTRA adds a line.
apps_reply() {
  local lines=() phase
  phase="$(cat "${FAKE_DIR}/demo-phase" 2>/dev/null)"
  if [ "$(count_of relall)" -eq 0 ]; then
    :
  elif [ "$(count_of rel2)" -eq 0 ]; then
    case "${phase}" in
      killed | gone) ;;
      *) lines+=("org.solibre.demo 83 running 1 1") ;;
    esac
  else
    world2
    [ "${files_alive}" -eq 0 ] || lines+=("org.solibre.files 84 running $([ "${focus}" = files ] && echo 1 || echo 0) ${files_wins}")
    [ "${editor_alive}" -eq 0 ] || lines+=("org.solibre.text-editor 86 running $([ "${focus}" = editor ] && echo 1 || echo 0) ${editor_wins}")
    [ "${demo_alive}" -eq 0 ] || lines+=("org.solibre.demo 83 running $([ "${focus}" = demo ] && echo 1 || echo 0) ${demo_wins}")
  fi
  [ -z "${FAKE_APPS_EXTRA:-}" ] || lines+=("${FAKE_APPS_EXTRA}")
  lines+=("apps-end")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# The second boot's windows once the killed demo's window has gone: the demo's,
# Files', and an About window, as the world says.
world2_windows() {
  local each lines=() demo_state=ok
  world2
  [ "$(cat "${FAKE_DIR}/demo-phase" 2>/dev/null)" != frozen ] || demo_state=not-responding
  [ "${demo_wins}" -eq 0 ] || lines+=("83 1 40 72 1120 1280 $([ "${focus}" = demo ] && echo 1 || echo 0) ${demo_state} ${FAKE_SCALE2_TITLE-Toolkit Demo}")
  for ((each = 1; each <= files_wins; each++)); do
    lines+=("84 $((each + 1)) $((200 + each * 16)) $((300 + each * 16)) 1440 960 $([ "${focus}" = files ] && [ "${each}" -eq "${files_wins}" ] && echo 1 || echo 0) ok ${files_title}")
  done
  [ "${editor_wins}" -eq 0 ] || lines+=("86 10 300 200 1280 960 1 ok notes.txt")
  [ -z "${about}" ] || lines+=("85 9 600 500 640 440 1 ok ${about}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
windows_reply() {
  local phase reads one two top=1
  phase="$(cat "${FAKE_DIR}/phase" 2>/dev/null || echo base)"
  reads=$(($(cat "${FAKE_DIR}/reads" 2>/dev/null || echo 0) + 1))
  echo "${reads}" >"${FAKE_DIR}/reads"
  [ -z "${FAKE_TWO_NOT_FOCUSED:-}" ] || top=0
  one="81 1 40 72 320 200 0 ok One"
  two="82 2 72 104 320 200 ${top} ok Two"
  case "${phase}" in
    killed) one="${FAKE_SAME_PID-91} 1 40 72 320 200 0 ok One" ;;
    stuck)
      one="91 1 40 72 320 200 0 ok One"
      if [ "${reads}" -lt 5 ] && [ -z "${FAKE_NO_STUCK_MARK:-}" ]; then
        two="82 2 72 104 320 200 1 unresponsive Two"
      else
        two="${FAKE_STUCK_SAME_PID-92} 2 72 104 320 200 1 ok Two"
      fi
      ;;
    appkilled)
      two="92 2 72 104 320 200 1 ok Two"
      if [ "${reads}" -ge 3 ] && [ -z "${FAKE_NOT_GONE:-}" ]; then
        one=""
      elif [ -n "${FAKE_NO_APP_MARK:-}" ]; then
        one="91 1 40 72 320 200 0 ok One"
      else
        one="91 1 40 72 320 200 0 unresponsive One"
      fi
      ;;
    forced)
      one=""
      two="92 2 72 104 320 200 1 ok Two"
      [ "${reads}" -lt 3 ] || [ -n "${FAKE_NOT_GONE:-}" ] || two=""
      ;;
    returned)
      one="101 1 40 72 320 200 0 ok One"
      two="$(cat "${FAKE_DIR}/two" 2>/dev/null || echo 102) 2 72 104 320 200 1 ok Two"
      ;;
    closing)
      one="101 1 40 72 320 200 0 ok One"
      two="102 2 72 104 320 200 1 ok Two"
      [ "${reads}" -lt 2 ] || [ -n "${FAKE_NOT_GONE:-}" ] || one=""
      ;;
  esac
  [ ! -e "${FAKE_DIR}/moved" ] || one="${one/ 40 72 / 40 $((72 + ${FAKE_MOVED-300})) }"
  # The second boot has the startup file's window alone.
  # The demo's window is 1120 x 1280 pixels, and 400 by 200 smaller once a
  # second drag (the bar's was the first) has resized it.
  if [ "${scale}" = 2 ]; then
    local size="1120 1280" state=ok demo_reads
    [ "$(cat "${FAKE_DIR}/drags" 2>/dev/null | wc -l)" -lt 2 ] || [ -n "${FAKE_NO_RESIZE:-}" ] || size="720 1080"
    # The demo's state follows the guest's signals to it: stopped, it is not
    # responding; resumed, it is ok; killed, it is unresponsive. After a click on
    # the freeze button, it is not responding for two reads of the record.
    demo_reads=$(($(cat "${FAKE_DIR}/demo-reads" 2>/dev/null || echo 0) + 1))
    echo "${demo_reads}" >"${FAKE_DIR}/demo-reads"
    case "$(cat "${FAKE_DIR}/demo-phase" 2>/dev/null)" in
      frozen) [ -n "${FAKE_NEVER_MARKED:-}" ] || state=not-responding ;;
      resumed) [ -z "${FAKE_NO_RESUME:-}" ] || state=not-responding ;;
      freezebtn)
        if [ -n "${FAKE_FREEZE_STAYS:-}" ] || { [ "${demo_reads}" -lt 3 ] && [ -z "${FAKE_NO_FREEZE_MARK:-}" ]; }; then
          state=not-responding
        fi
        ;;
      killed) state=unresponsive ;;
      gone) [ -z "${FAKE_NOT_GONE:-}" ] && state=gone || state=unresponsive ;;
    esac
    one="83 1 40 72 ${size} 1 ${state} ${FAKE_SCALE2_TITLE-Toolkit Demo}"
    [ "${state}" != gone ] || one=""
    two=""
    # Once the killed demo's window has gone, the desktop rows' world says.
    [ "$(count_of rel2)" -lt 2 ] || { world2_windows; return; }
  fi
  printf '%s\r\n' ${one:+"${one}"} ${two:+"${two}"} | head -c -2
}
# The reply to the line that lists the workers' and test clients' identities.
worker_identities_reply() {
  local zeros=0000000000000000 lines=()
  lines+=("proc display-worker 83 u=${FAKE_WORKER_UID:-101} g=101 gr=[${FAKE_WORKER_GROUPS:-}] ${zeros} ${zeros} ${FAKE_WORKER_CAP:-${zeros}} ${zeros} nnp=1 sec=${FAKE_SECCOMP:-2} owner=0")
  lines+=("fds display-worker 83 0")
  [ -z "${FAKE_BAD_FD:-}" ] || lines+=("badfd /virtual/devices/tty0" "fds display-worker 83 1")
  lines+=("proc test-client 71 u=102 g=102 gr=[] ${zeros} ${zeros} ${zeros} ${zeros} nnp=1 sec=0 owner=102")
  lines+=("fds test-client 71 0")
  lines+=("drwxr-s---    2 100      102            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/apps"
    "srw-rw----    1 100      102             0 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/apps/socket"
    "${FAKE_WORKERS_MODE:-drwxrws---}    2 101      100            60 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/workers"
    "${FAKE_WORKER_SOCKET_MODE:-srw-rw----}    1 101      ${FAKE_WORKER_SOCKET_GROUP:-100}             0 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/workers/83"
    "-rw-r--r--    1 100      100           120 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/core/windows")
  [ -z "${FAKE_SECOND_SOCKET_GROUP:-}" ] || lines+=("srw-rw----    1 101      ${FAKE_SECOND_SOCKET_GROUP}             0 Nov 13 10:00 /virtual/runtime/machine/org.solibre.display/workers/84")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for the config server step: the status lines of the
# server, the entries it owns and its cpu times twice. FAKE_CFG_* change one
# thing each.
config_server_reply() {
  local caps=0000000000000000 lines=()
  [ -z "${FAKE_CFG_CAPS:-}" ] || caps=0000000000000400
  lines+=($'Uid:\t104\t104\t104\t104' $'Gid:\t104\t104\t104\t104' "Groups:"
    "CapPrm:	0000000000000000" "CapEff:	${caps}"
    "CapAmb:	0000000000000000" "NoNewPrivs:	1" "Seccomp:	2"
    "owner 104:104 755 /library/settings/editions/dev"
    "owner 104:104 755 /library/settings/machine"
    "owner 104:104 755 /virtual/runtime/machine/org.solibre.config"
    "owner 104:104 666 /virtual/runtime/machine/org.solibre.config/socket"
    "cpu 3 4 | 3 ${FAKE_CFG_CPU:-4}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# The seven values of version 1 that the probe shows: the count and the tool
# are given.
config_values() {
  local lines=("count $1" 'title "probe"' "tool \"$2\"" "view/zoom 1.0"
    'view/tint "#ff0000"' 'tags "a"' "enabled #true")
  printf '%s\r\n' "${lines[@]}"
}
# What the guest prints for `config fresh defaults`.
config_fresh_reply() {
  { config_values 1 brush
    printf '%s\r\n' "ms ${FAKE_CFG_MS:-120}" "status 0" \
      "104 104 ${FAKE_CFG_MODE:-644}"; } | head -c -2
}
# What the guest prints for `config survives restart`.
config_restart_reply() {
  { printf '%s\r\n' "ms 90" "status 0" "pids ${FAKE_CFG_PIDS-changed}" "ms 100"
    config_values 7 pen
    printf '%s\r\n' "status 0"; } | head -c -2
}
# What the guest prints for `config heals`: the seven values, the modes, the
# file as it is then, and the kernel log's line.
config_heals_reply() {
  local log="<4>config-server: /library/settings/editions/dev/org.solibre.config-probe/1/probe.kdl: count: invalid value; serving the default"
  [ -z "${FAKE_CFG_NO_LOG:-}" ] || log="<6>nothing"
  { printf '%s\r\n' "show begin"
    config_values 1 pen
    [ -z "${FAKE_CFG_EXTRA:-}" ] || printf 'count 5\r\n'
    [ -z "${FAKE_CFG_STRAY:-}" ] || printf 'config-probe: stray\r\n'
    printf '%s\r\n' "ms 110" "status 0" "mode 755 644" \
      "// Written by the config server" "config schema=1 {" '    count "lots"' \
      '    title "probe"' "}" "${log}"; } | head -c -2
}
# What the guest prints for `config hand edit`.
config_hand_edit_reply() {
  { printf '%s\r\n' "ms ${FAKE_CFG_MS_EDIT:-600}" "watching"
    [ -n "${FAKE_CFG_NO_EVENT:-}" ] || printf '%s\r\n' "changed count"
    config_values 9 pen
    printf '%s\r\n' "status 0" "104 104 644"; } | head -c -2
}
# What the guest prints for `config migrates`: the sum before and after, the
# values of version 2, and the folders.
config_migrates_reply() {
  local sum=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
  local file=/library/settings/editions/dev/org.solibre.config-probe/1/probe.kdl
  printf '%s\r\n' "${sum}  ${file}" "count 9" 'title "probe"' "view/zoom 1.0" \
    'view/tint "#ff0000"' 'view/tool "pen"' "view/grid #false" 'tags "a"' \
    "enabled #true" "ms 130"
  [ -n "${FAKE_CFG_NO_SUM_AFTER:-}" ] \
    || printf '%s\r\n' "${FAKE_CFG_SUM_AFTER:-${sum}}  ${file}"
  printf '%s' "1 2"
}
# What the guest prints for the desktop's identity: its pid and status lines.
# FAKE_DESKTOP_UID, FAKE_DESKTOP_CAP and FAKE_DESKTOP_NNP change one each.
desktop_identity_reply() {
  local lines=("desktop 119" "Uid:	${FAKE_DESKTOP_UID:-105}	105	105	105"
    $'Gid:\t105\t105\t105\t105' "Groups:"
    "CapEff:	${FAKE_DESKTOP_CAP:-0000000000000000}"
    "NoNewPrivs:	${FAKE_DESKTOP_NNP:-1}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for the built-in user's folders: each one's owner,
# group and mode. FAKE_FOLDER_OWNER and FAKE_FOLDER_MODE change them all, and
# FAKE_FOLDERS is how many of the seven it lists.
user_folders_reply() {
  local names=("" /desktop /documents /downloads /music /pictures /videos)
  local lines=() each
  for each in "${names[@]:0:${FAKE_FOLDERS:-7}}"; do
    lines+=("folder ${FAKE_FOLDER_OWNER:-102} ${FAKE_FOLDER_OWNER:-102} ${FAKE_FOLDER_MODE:-700} /users/user${each}")
  done
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
# What the guest prints for `idle core`: the processor times of the core, the
# desktop and its worker, before and after. FAKE_CPU, FAKE_DESKTOP_CPU and
# FAKE_DESKTOP_WORKER_CPU change the last number of each.
idle_reply() {
  local lines=("idle core 5 6 | 5 ${FAKE_CPU:-6}"
    "idle desktop 7 8 | 7 ${FAKE_DESKTOP_CPU:-8}"
    "idle worker 9 1 | 9 ${FAKE_DESKTOP_WORKER_CPU:-1}")
  printf '%s\r\n' "${lines[@]}" | head -c -2
}
while read -r -N1 ch <&4; do
  buf+="${ch}"
  printf '%s' "${ch}" >>"${typed}"
  case "${buf}" in
    *'echo reaped; fi'$'\r') reply "reaped" ;;
    *'BASH_VERSION'*$'\r') reply "5.3.0(1)-release" ;;
    *'EUID'*$'\r') reply "uid 0 0" ;;
    *'HISTFILE'*$'\r') reply "/system/current/commands/org.gnu.bash:/system/current/commands/net.landley.toybox|/virtual/runtime/machine/org.gnu.bash|vt100|/system/current/commands/org.gnu.bash/bash|" ;;
    *'type ls'$'\r') reply "ls is /system/current/commands/net.landley.toybox/ls" ;;
    *'ls /etc;'*$'\r') reply $'ls: /etc: No such file or directory\r\nstatus 1' ;;
    *'touch /system/current/probe'*$'\r') reply $'touch: /system/current/probe: Read-only file system\r\nstatus 1' ;;
    *'substituted)'$'\r') reply "substituted" ;;
    *'sleep 30'$'\r'$'\003')
      sleep "${FAKE_INTERRUPT_DELAY:-0}"
      reply "^C"
      ;;
    *'org.solibre.sandbox/sandbox-check; echo'*$'\r')
      reply "$(sandbox_reply)"
      ;;
    *'org.solibre.gui-check/gui-check;'*'echo "files ${#f[@]}")'$'\r')
      reply "$(gui_reply)"
      ;;
    *'keyboard layout="zz"'*$'\r') reply "$(scale_reply)" ;;
    *'echo "== $name"'*$'\r') reply "$(identities_reply)" ;;
    *'echo "keys '*$'\r') reply "keys ${FAKE_KEYS:-0 0}" ;;
    *'echo waited'$'\r') reply "waited" ;;
    *'cat /virtual/runtime/machine/org.solibre.display/core/frame-times'$'\r')
      reply "$(frame_times_reply)"
      ;;
    *'rested()'*$'\r') reply "${FAKE_NO_REST-rested}" ;;
    *'echo "pids $(pidof_ display-core)'*$'\r') reply "$(display_pids_reply)" ;;
    *'kill -9 55;'*$'\r')
      echo 56 >"${FAKE_DIR}/device"
      [ -z "${FAKE_BOTH_HELPERS:-}" ] || echo 58 >"${FAKE_DIR}/process"
      reply "helpers 55 ${FAKE_NEW_HELPER-56}"
      ;;
    *'kill -9 57;'*$'\r')
      echo 58 >"${FAKE_DIR}/process"
      [ -z "${FAKE_DEVICE_MOVES:-}" ] || echo 59 >"${FAKE_DIR}/device"
      reply "helpers 57 ${FAKE_NEW_HELPER-58}"
      ;;
    *'ended by signal '*$'\r') reply "${FAKE_NO_SIGNAL_LINE-found}" ;;
    *'echo "lost $entry"'*$'\r')
      reply "${FAKE_LOST_LINE:+lost display-core: lost the device helper$'\r\n'}checked"
      ;;
    *'echo "events '*$'\r')
      reply "events ${FAKE_CORE_EVENTS-/x/event1,/x/event2} ${FAKE_HELPER_EVENTS-/x/event1,/x/event2}"
      ;;
    *'kill -9 10'[0-9]$'\r')
      two="$(cat "${FAKE_DIR}/two" 2>/dev/null || echo 102)"
      [ -n "${FAKE_TWO_SAME:-}" ] || echo $((two + 1)) >"${FAKE_DIR}/two"
      reply ""
      ;;
    *'for n in display-worker test-client'*$'\r') reply "$(worker_identities_reply)" ;;
    *'cat '*'/core/windows'$'\r') reply "$(windows_reply)" ;;
    *'echo "killed '*$'\r')
      set_phase killed
      reply $'core 41\r\nkilled 5000'
      ;;
    *"display-core: worker"*'ended: killed by signal 9'*$'\r')
      reply "${FAKE_NO_KILL_LOG-logged ${FAKE_LOGGED-5100}}"
      ;;
    *'kill -STOP 82'$'\r')
      set_phase stuck
      reply "core 41"
      ;;
    *'kill -STOP 72'$'\r') reply "" ;;
    *'kill -STOP $(pidof_ demo)'$'\r')
      echo frozen >"${FAKE_DIR}/demo-phase"
      reply "demo 83"
      ;;
    *'/core/apps; echo apps-end'$'\r') reply "$(apps_reply)" ;;
    *'echo notes-written'$'\r') reply "${FAKE_NO_NOTES-notes-written}" ;;
    *'echo "editor $(pidof_ text-editor)"'*$'\r') reply "editor 86" ;;
    *'kill -STOP 86'$'\r') reply "" ;;
    *'kill -CONT 86'$'\r') reply "" ;;
    *'od -An -tx1 '*'echo od-end'$'\r')
      reply "${FAKE_NOTES_BYTES-" 48 65 6c 6c 6f 0a 73 65 63 6f 6e 64 20 6c 69 6e"$'\r\n'" 65 0a 21 3f"}"$'\r\n'"od-end"
      ;;
    *"';text-editor: '"*$'\r') reply "${FAKE_EDITOR_FAILED:+failed$'\r\n'}checked" ;;
    *"';files: '"*$'\r') reply "${FAKE_FILES_FAILED:+failed$'\r\n'}checked" ;;
    *'kill -CONT $(pidof_ demo)'$'\r')
      echo resumed >"${FAKE_DIR}/demo-phase"
      reply ""
      ;;
    *'kill -9 $(pidof_ demo)'$'\r')
      echo killed >"${FAKE_DIR}/demo-phase"
      reply ""
      ;;
    *'echo core $(pidof_ display-core)'$'\r') reply "core ${FAKE_CORE_AFTER-41}" ;;
    *'sort -n | paste'*$'\r')
      [ "$(cat "${FAKE_DIR}/phase" 2>/dev/null)" != returned ] || set_phase closing
      reply "clients 71 72"
      ;;
    *'echo clients $(pidof_ test-client)'$'\r')
      set_phase forced
      reply "clients 72"
      ;;
    *'kill -9 71'$'\r')
      set_phase appkilled
      reply ""
      ;;
    *'echo alive || echo gone'*$'\r') reply "${FAKE_PROCESS-gone}" ;;
    *';test-client:'*$'\r') reply "${FAKE_CLIENT_FAILED:+failed 6,9,1,-;test-client: boom$'\r\n'}checked" ;;
    *'kill -9 $old;'*$'\r')
      set_phase returned
      reply "pids 41 ${FAKE_RESTART_NEW-42}"$'\r\n'"left ${FAKE_LEFT-0}"
      ;;
    *'kill $oh;'*$'\r') reply "$(seat_restart_reply)" ;;
    *'kill -9 $core;'*$'\r') reply "$(fall_back_reply)" ;;
    *'echo "bashtty $t"'*$'\r') reply "$(fallen_back_reply)" ;;
    *'echo "stale $bad"'*$'\r') reply "stale ${FAKE_STALE:-0}" ;;
    *'config-server'*'echo "cpu $a | $b"'$'\r') reply "$(config_server_reply)" ;;
    *'config-probe show 1; echo "status $?"; for t'*$'\r')
      reply "$(config_fresh_reply)"
      ;;
    *'config-probe set 1 count=7'*$'\r') reply "$(config_restart_reply)" ;;
    *'chmod 777 $P/1;'*$'\r') reply "$(config_heals_reply)" ;;
    *'config-probe watch 1 10;'*$'\r') reply "$(config_hand_edit_reply)" ;;
    *'config-probe show 2;'*$'\r') reply "$(config_migrates_reply)" ;;
    *'echo "idle core '*$'\r') reply "$(idle_reply)" ;;
    *'echo "desktop $p"'*$'\r') reply "$(desktop_identity_reply)" ;;
    *'stat -c "folder '*$'\r') reply "$(user_folders_reply)" ;;
    *'echo "status $?"'$'\r') reply "status 130" ;;
    *'cho edited'$'\001'e$'\r') reply "edited" ;;
    *'echo recalled'$'\r') reply "recalled" ;;
    *$'\033[A\r') reply "recalled" ;;
    *$'\014')
      clear=$'\033[H\033[J'
      [[ -z "${FAKE_BAD:-}" || "${buf}" != "${FAKE_BAD}"* ]] || clear=""
      printf '%s%s' "${clear}" "${prompt}" >&3
      buf=""
      ;;
    *'exit'$'\r')
      sleep "${FAKE_RESTART_DELAY:-0}"
      reply ""
      ;;
    *'ls -A /)'$'\r')
      echo x >>"${FAKE_DIR}/listings"
      listings="$(wc -l <"${FAKE_DIR}/listings")"
      if { [ -n "${FAKE_ROOT_LEFT_BY_GUI:-}" ] && [ "${listings}" -gt 1 ]; } \
        || { [ -n "${FAKE_ROOT_LEFT_BY_DISPLAY:-}" ] && [ "${listings}" -gt 2 ]; }; then
        reply "applications components library system users virtual volumes core"
      else
        reply "applications components library system users virtual volumes"
      fi
      ;;
    *'kernel/printk;'*$'\r') reply "level 4" ;;
    *'poweroff'$'\r')
      [ -z "${FAKE_PROMPT_FIRST:-}" ] || printf '%s' "${prompt}" >&3
      printf 'init: powering off\r\n' >&3
      [ -n "${FAKE_NO_POWEROFF:-}" ] || exit 0
      buf=""
      ;;
  esac
done
exec sleep 30
QEMU
  cat >"${work}/instance-fake.bash" <<'FAKE'
# A stand-in for Instance's library, whose steps answer the image comparisons;
# it logs its calls as the docker log did.
instance::open() {
  echo "run $*" >>"${FAKE_DIR}/docker.log"
  ls -A "${BUILD_DIR}/smoke/scratch" >"${FAKE_DIR}/scratch-at-open"
}
instance::close() {
  echo "rm -f fake-instance" >>"${FAKE_DIR}/docker.log"
}
instance::step() {
  echo "exec $*" >>"${FAKE_DIR}/docker.log"
  # step: compare -- <python> -m tools.imagecmp <command> <args>...
  local name scratch
  case "$6" in
    compare)
      # Two screendumps: `demo animates` asks whether the progress bar
      # (--only) differs between them, then whether the rest does.
      if [[ "$8" == /scratch/*.ppm ]]; then
        echo "$*" >>"${FAKE_DIR}/dump-compares"
        case " $* " in
          *" --only "*) [[ -n "${FAKE_PROGRESS_STILL:-}" ]] ;;
          *) [[ -z "${FAKE_REST_MOVES:-}" ]] ;;
        esac
        return
      fi
      for name in ${FAKE_NO_MATCH:-}; do
        if [[ "$8" == */"${name}.png" ]]; then
          echo x >>"${FAKE_DIR}/compared-${name}"
          # The first FAKE_MATCH_FIRST comparisons still match.
          (($(wc -l <"${FAKE_DIR}/compared-${name}") > ${FAKE_MATCH_FIRST:-0})) && return 1
        fi
      done
      return 0
      ;;
    encode)
      scratch="${BUILD_DIR}/smoke/scratch"
      cp -- "${7/#\/scratch/${scratch}}" "${8/#\/scratch/${scratch}}"
      ;;
    *) ;;
  esac
}
FAKE
  export SMOKE_INSTANCE_LIB="${work}/instance-fake.bash"
  chmod +x "${work}/bin/brew" "${work}/bin/qemu-system-x86_64"
  PATH="${work}/bin:${PATH}"
  export FAKE_DIR="${fake}" TMPDIR="${work}/tmp" BUILD_DIR="${work}/build"
  # The disk floor is the test of its own, below.
  export SOLIBRE_DISK_FLOOR_GB=0
  # The fake guest answers at once, so the session need not look slowly.
  export SESSION_POLL=0.02 JOB_SETTLE=0.05
  # The fake monitor answers at once, so frame time need not pace its input.
  export FRAME_MOVE_GAP=0.01 FRAME_CLICK_HOLD=0.01 FRAME_CLICK_GAP=0.01
  export FRAME_SETTLE=0.01 FRAME_MOVE_PAIRS=2 FRAME_CLICKS=2 QMP_POLL=0.01
  export HOTPLUG_SETTLE=0.05 HOTPLUG_ORDER_WAIT=0.05 SMOKE_POLL=0.05
  export FALLBACK_WAIT=0 DEMO_ANIMATE_GAP=0.01 DEMO_NOTCH_GAP=0.01
  # And the window steps need not wait for the pointer to settle.
  export MOVE_SETTLE=0.02 MOVE_STEP_GAP=0.01 MOVE_RECORD_SECONDS=0
  write_good_logs
}

teardown() {
  # A test in another shard skipped before setup made its folder.
  [[ -n "${work:-}" ]] || return 0
  for pidfile in "${fake}"/*.pid; do
    [[ -e "${pidfile}" ]] && kill "$(cat "${pidfile}")" 2>/dev/null || true
  done
  rm -rf "${work}"
}

# Fails when the process whose pid is in the file $1 is still running.
process_gone() {
  ! kill -0 "$(cat "$1")" 2>/dev/null
}

write_good_logs() {
  {
    cat <<'LOG'
[    0.000000] Linux version 7.3.3 (solibre@solibre)
init: early boot for edition dev
init: boot loader entry: dev.efi
init: mounted edition dev (erofs, read-only) at /system/current
init: / contains: applications components library system users virtual volumes
init: /library contains: caches logs settings state
init: /virtual/runtime contains: machine users
LOG
    # The mounts, as "path type mode" in the order the kernel lists them.
    while read -r path type mode; do
      printf 'init: mount %s %s %s\n' "${path}" "${type}" "${mode}"
    done <<'MOUNTS'
/virtual/devices devtmpfs rw
/virtual/processes proc rw
/virtual/kernel sysfs rw
/ btrfs rw
/system/current erofs ro
/system/boot vfat ro
/virtual/runtime tmpfs rw
MOUNTS
    cat <<'LOG'
init: write to /system/current refused: Read-only file system
LOG
  } >"${fake}/uefi.log"
  printf 'init: booted Solibre dev on Linux 7.3.3 x86_64\n' \
    >>"${fake}/uefi.log"
  cat >"${fake}/direct.log" <<'LOG'
[    0.000000] Linux version 7.3.3 (solibre@solibre)
init: boot loader entry: none
init: /library contains: caches logs settings state
init: booted Solibre dev on Linux 7.3.3 x86_64
init: powering off
LOG
}

@test "passes when every check finds its line" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  "* ]]
  [[ "${output}" != *"FAIL"* ]]
  [[ "${output}" == *"all checks passed" ]]
}

@test "boots three times on scratch copies and never changes the built disk" {
  run scripts/smoke-test.sh

  [[ "$(wc -l <"${fake}/invocations" | tr -d ' ')" -eq 3 ]]
  [[ "$(cat "${work}/build/solibre.img")" == disk ]]
  grep -q 'pflash' "${fake}/invocations"
  grep -q '^direct .* poweroff' "${fake}/invocations"
  [[ "$(cat "${work}/prefix/share/qemu/edk2-x86_64-code.fd")" == code ]]
}

# Covers: two-instances R36
@test "removes its scratch files and leaves no QEMU running" {
  run scripts/smoke-test.sh

  [[ -z "$(ls -A "${work}/tmp")" ]]
  [[ ! -e "${work}/build/smoke/scratch" ]]
  process_gone "${fake}/uefi.pid"
}

# Covers: two-instances R36
@test "the scratch folder is the tree's build/smoke/scratch, emptied before the first comparison, and QEMU stays on the host" {
  mkdir -p "${work}/build/smoke/scratch"
  : >"${work}/build/smoke/scratch/left-over"

  run scripts/smoke-test.sh

  [[ -f "${fake}/scratch-at-open" ]]
  run grep -c left-over "${fake}/scratch-at-open"
  [[ "${output}" -eq 0 ]]
  [[ "$(grep -c '^uefi ' "${fake}/invocations")" -eq 2 ]]
  [[ "$(grep -c '^direct ' "${fake}/invocations")" -eq 1 ]]
}

# Starts the smoke test in the background, as a job whose INT is not ignored,
# and waits until the fake QEMU of the direct boot has started and hangs.
start_hanging_smoke_test() {
  export FAKE_DIRECT_HANGS=1
  python3 -c 'import os, signal, sys
signal.signal(signal.SIGINT, signal.SIG_DFL)
os.execvp(sys.argv[1], sys.argv[1:])' scripts/smoke-test.sh >"${work}/out" 2>&1 &
  smoke_pid=$!
  while [[ ! -s "${fake}/direct.pid" ]]; do sleep 0.2; done
}

# Covers: shared-store R4, R5, R6
@test "a failed run leaves nothing in TMPDIR and no QEMU running" {
  grep -v 'mount /system/boot' "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ -z "$(ls -A "${work}/tmp")" ]]
  process_gone "${fake}/direct.pid"
}

# Covers: shared-store R4, R5, R6
@test "INT ends the run with 130 and TERM with 143, leaving nothing and no QEMU running" {
  local signal
  for signal in INT:130 TERM:143; do
    rm -f "${fake}/direct.pid"
    start_hanging_smoke_test
    kill -"${signal%:*}" "${smoke_pid}"
    status=0
    wait "${smoke_pid}" || status=$?
    [[ "${status}" -eq "${signal#*:}" ]]
    [[ -z "$(ls -A "${work}/tmp")" ]]
    process_gone "${fake}/direct.pid"
  done
}

# Covers: shared-store R1
@test "the smoke test gives the Refusal first, for the host disk alone, and starts nothing" {
  printf '#!/bin/sh\nprintf "Filesystem 1024-blocks Used Available Capacity Mounted on\\n/dev/x 9 1 1048576 1%% /\\n"\n' \
    >"${work}/bin/df"
  chmod +x "${work}/bin/df"
  unset SOLIBRE_DISK_FLOOR_GB

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"disk floor: 1 GB free on the host disk, under the floor of 60 GB;"* ]]
  [[ ! -e "${fake}/invocations" ]]
}

@test "a missing line fails with its label, the log and the verdict" {
  grep -v 'mount /system/boot' "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  "*"(expected: init: mount /system/boot vfat ro)"* ]]
  [[ "${output}" == *"[    0.000000] Linux version 7.3.3"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

@test "a listing with an extra name does not pass" {
  sed -i.bak 's|^init: / contains: .*|& extra|' "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  "* ]]
}

@test "a mount besides the seven fails the boot" {
  sed -i.bak 's|^init: mount /system/boot vfat ro|&\
init: mount /virtual/kernel/firmware/efi/efivars efivarfs rw|' \
    "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  mount table  (expected: exactly init: mount "* ]]
}

@test "the mounts out of the kernel's order fail the boot" {
  grep -v 'mount /virtual/devices' "${fake}/uefi.log" >"${fake}/uefi.new"
  printf 'init: mount /virtual/devices devtmpfs rw\n' >>"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  mount table  (expected: exactly init: mount "* ]]
}

@test "an init error line fails the boot" {
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

@test "a kernel panic stops the direct boot at once and fails" {
  printf 'Kernel panic - not syncing: boom\n' >"${fake}/direct.log"

  FAKE_DIRECT_HANGS=1 TIMEOUT=30 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
  # The bound is on the direct boot alone, from when its QEMU began: the two
  # UEFI sessions before it take longer or shorter as the machine is loaded.
  local began ended="${EPOCHREALTIME}"
  began="$(<"${fake}/direct.start")"
  local took=$(((${ended/./} - ${began/./}) / 1000000))
  ((took < 15))
  process_gone "${fake}/direct.pid"
}

@test "the direct boot fails when QEMU does not exit on its own" {
  export SMOKE_UNTIL=direct
  FAKE_DIRECT_HANGS=1 TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  QEMU exits on its own"* ]]
}

@test "an init error stops the UEFI session at once" {
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.log"
  local start="${SECONDS}"

  TIMEOUT=30 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  ((SECONDS - start < 15))
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "a boot that never shows a prompt fails the prompt and every step without sending" {
  FAKE_NO_PROMPT=1 TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  shell prompt"* ]]
  [[ "${output}" == *"  FAIL  bash 5.3 unpatched"* ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
  [[ "${output}" == *"  FAIL  powers off"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
  [[ ! -e "${fake}/typed" ]]
  process_gone "${fake}/uefi.pid"
}

# Expects the labels, which are the arguments, each to have passed in $output,
# in the order given.
expect_passes_in_order() {
  local previous=-1 position label

  for label in "$@"; do
    [[ "${output}" == *"  PASS  ${label}"* ]]
    position="$(grep -n "  PASS  ${label}\$" <<<"${output}" | head -n 1 | cut -d: -f1)"
    ((position > previous))
    previous="${position}"
  done
}

# Covers: console-shell R37
@test "every step of the session passes, in the order of the spec's table" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  labels=("shell prompt" "bash 5.3 unpatched" "runs as uid 0" "environment"
    "ls from toybox" "no /etc" "edition read-only" "process substitution"
    "job control" "line editing" "history" "terminal description"
    "orphans reaped" "shell restarts" "root listing" "console log level"
    "sandbox" "gui" "root listing after gui" "display at scale 1"
    "scene shown" "display identities" "machine keys off" "cursor follows"
    "relative move" "button hover" "button click" "typing" "keyboard hotplug"
    "frame time" "idle core" "display restarts" "seat restarts"
    "display falls back" "config server" "config fresh defaults"
    "config survives restart" "config heals" "config hand edit"
    "config migrates" "root listing after display" "powers off")
  expect_passes_in_order "${labels[@]}"
}

# Covers: console-shell R37
@test "TIMEOUT bounds only the first prompt: the steps after it have their own limit" {
  TIMEOUT=2 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  powers off"* ]]
}

# Runs the session with the fake answering wrongly the input that starts with
# $2, and checks that step $1 is the first to fail, that the steps after it
# fail too, and that nothing from the input starting with $3 was sent, which
# only a later step sends.
wrong_reply_fails_only_after() {
  local label="$1" bad="$2" later="$3" first_fail

  # The first boot alone: the whole of its session (smoke-until R7).
  FAKE_BAD="${bad}" SMOKE_UNTIL=uefi run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  first_fail="$(grep -m 1 '  FAIL  ' <<<"${output}")"
  [[ "${first_fail}" == "  FAIL  ${label}"* ]]
  [[ "${output}" == *"  FAIL  powers off"* ]]
  [[ "$(cat "${fake}/typed")" != *"${later}"* ]]
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "a wrong reply fails the version step first" {
  wrong_reply_fails_only_after "bash 5.3 unpatched" 'echo "$BASH_VERSION' \
    'echo "uid'
}

# Covers: console-shell R37
@test "a wrong reply fails the uid step first" {
  wrong_reply_fails_only_after "runs as uid 0" 'echo "uid' 'echo "$PATH'
}

# Covers: console-shell R37
@test "a wrong reply fails the environment step first" {
  wrong_reply_fails_only_after "environment" 'echo "$PATH' 'type ls'
}

# Covers: console-shell R37
@test "a wrong reply fails the ls step first" {
  wrong_reply_fails_only_after "ls from toybox" 'type ls' 'ls /etc'
}

# Covers: console-shell R37
@test "a wrong reply fails the no-etc step first" {
  wrong_reply_fails_only_after "no /etc" 'ls /etc' 'touch'
}

# Covers: console-shell R37
@test "a wrong reply fails the read-only step first" {
  wrong_reply_fails_only_after "edition read-only" 'touch' 'cat <('
}

# Covers: console-shell R37
@test "a wrong reply fails the process substitution step first" {
  wrong_reply_fails_only_after "process substitution" 'cat <(' 'sleep 30'
}

# Covers: console-shell R37
@test "a wrong reply fails the job control step first" {
  wrong_reply_fails_only_after "job control" 'echo "status' 'cho edited'
}

# Covers: console-shell R37
@test "a wrong reply fails the line editing step first" {
  wrong_reply_fails_only_after "line editing" 'cho edited' 'echo recalled'
}

# Covers: console-shell R37
@test "a wrong reply fails the terminal description step first" {
  wrong_reply_fails_only_after "terminal description" $'\014' 'p=$(bash'
}

# Covers: console-shell R37
@test "a wrong reply fails the orphans step first" {
  wrong_reply_fails_only_after "orphans reaped" 'p=$(bash' 'exit'
}

# Covers: console-shell R37
@test "a wrong reply fails the root listing step first" {
  wrong_reply_fails_only_after "root listing" 'echo $(ls -A' 'poweroff'
}

# Covers: console-shell R37, R42
@test "a wrong reply fails the console log level step first" {
  wrong_reply_fails_only_after "console log level" 'read -r level' 'sandbox-check'
}

# Covers: process-identities R19
@test "a wrong reply fails the sandbox step first" {
  wrong_reply_fails_only_after "sandbox" '(cd "$(mktemp -d)" || exit; /system' 'poweroff'
}

# Covers: gui-toolchain R41
@test "a wrong reply fails the gui step first" {
  wrong_reply_fails_only_after "gui" '(cd "$(mktemp -d)" || exit; g=' 'poweroff'
}

# Covers: gui-toolchain R41
@test "the gui step passes on the device lines, the twelve cases and the shaped lines" {
  export SMOKE_UNTIL='uefi:gui'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step types the spec's line in a new folder and counts hidden files" {
  export SMOKE_UNTIL='uefi:gui'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  gui"* ]]
  grep -qF '(cd "$(mktemp -d)" || exit; g=/system/current/commands/org.solibre.gui-check/gui-check; i=/system/current/fonts/me.rsms.inter/InterVariable.ttf; "$g" devices; "$g"; echo "status $?"; echo "A [$("$g" shape "$i" A)]"; echo "empty [$("$g" shape "$i" '"''"')]"; echo "bad [$("$g" shape "$i" $'"'"'\xff'"'"')]"; "$g" shape missing.ttf A; echo "status $?"; "$g" bogus; echo "status $?"; shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")' \
    "${fake}/typed"
}

# Covers: gui-toolchain R41
@test "the gui step fails without the keyboard's device line" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_NO_KEYBOARD=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails without a pointer line" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_NO_POINTER=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when the pointer line comes before the keyboard's" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_POINTER_FIRST=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R30, R41
@test "the gui step fails when the glyph of an invalid byte is missing" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_BAD_EMPTY=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R30, R41
@test "the gui step fails when a missing font file is not reported" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_MISSING_OK=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R32, R41
@test "the gui step fails when the usage line is wrong" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_WRONG_USAGE=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R32, R41
@test "the gui step fails when an unknown command does not exit with status 2" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_USAGE_STATUS=0 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R39, R41
@test "the root listing is checked again after the gui step and fails when gui-check left a folder" {
  export SMOKE_UNTIL='uefi:root listing after gui'
  FAKE_ROOT_LEFT_BY_GUI=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  root listing"* ]]
  [[ "${output}" == *"  PASS  gui"* ]]
  [[ "${output}" == *"  FAIL  root listing after gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when two case lines are out of order" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_SWAP=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when a case failed" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_FAILED="harfbuzz kerns" run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when the full run's status is not 0" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_STATUS=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when the run left a file" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_FILES=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step waits GUI_TIMEOUT, longer than the other steps' STEP_TIMEOUT" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_DELAY=2 STEP_TIMEOUT=1 GUI_TIMEOUT=10 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  gui"* ]]
}

# Covers: gui-toolchain R41
@test "the gui step fails when its prompt is later than GUI_TIMEOUT" {
  export SMOKE_UNTIL='uefi:gui'
  FAKE_GUI_DELAY=3 GUI_TIMEOUT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  gui"* ]]
}

# Covers: process-identities R19
@test "the sandbox step fails when its lines are out of order" {
  export SMOKE_UNTIL='uefi:sandbox'
  FAKE_SANDBOX_SWAP=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  sandbox"* ]]
}

# Covers: seat-helper-split R37
@test "the sandbox step fails when the seventh case's line is missing" {
  export SMOKE_UNTIL='uefi:sandbox'
  FAKE_SANDBOX_SIX=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  sandbox"* ]]
}

# Covers: seat-helper-split R37
@test "the sandbox step passes on seven ok lines, the last the path rules'" {
  export SMOKE_UNTIL='uefi:sandbox'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  sandbox"* ]]
}

# Covers: process-identities R19
@test "the sandbox step fails when sandbox-check exits non-zero" {
  export SMOKE_UNTIL='uefi:sandbox'
  FAKE_SANDBOX_STATUS=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  sandbox"* ]]
}

# Covers: process-identities R19
@test "the sandbox step fails when the run left a file" {
  export SMOKE_UNTIL='uefi:sandbox'
  FAKE_SANDBOX_FILES=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  sandbox"* ]]
}

# Covers: process-identities R19
@test "the sandbox step types the spec's line in a new folder and counts hidden files" {
  export SMOKE_UNTIL='uefi:sandbox'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  sandbox"* ]]
  grep -qF '(cd "$(mktemp -d)" || exit; /system/current/commands/org.solibre.sandbox/sandbox-check; echo "status $?"; shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")' \
    "${fake}/typed"
}

# Covers: console-shell R37
@test "a wrong reply to the history step fails it" {
  export SMOKE_UNTIL='uefi:terminal description'
  FAKE_BAD=$'\033[A' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  line editing"* ]]
  [[ "${output}" == *"  FAIL  history"* ]]
  [[ "${output}" == *"  FAIL  terminal description"* ]]
}

# Covers: console-shell R37
@test "a prompt later than QUICK_TIMEOUT after Ctrl-C fails the job control step" {
  export SMOKE_UNTIL='uefi:job control'
  QUICK_TIMEOUT=1 FAKE_INTERRUPT_DELAY=3 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  process substitution"* ]]
  [[ "${output}" == *"  FAIL  job control"* ]]
}

# Covers: console-shell R37, Q2
@test "a shell that restarts later than QUICK_TIMEOUT fails the restart step" {
  export SMOKE_UNTIL='uefi:root listing'
  QUICK_TIMEOUT=1 FAKE_RESTART_DELAY=3 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  orphans reaped"* ]]
  [[ "${output}" == *"  FAIL  shell restarts"* ]]
  [[ "${output}" == *"  FAIL  root listing"* ]]
}

# Covers: console-shell R37
@test "a poweroff that leaves QEMU running fails the step and QEMU is stopped" {
  FAKE_NO_POWEROFF=1 POWEROFF_TIMEOUT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  powers off"* ]]
  [[ "${output}" == *"  PASS  root listing"* ]]
  process_gone "${fake}/uefi.pid"
}

# Covers: console-shell R37
@test "a prompt before init: powering off on its line still passes powers off" {
  FAKE_PROMPT_FIRST=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  powers off"* ]]
}

# Covers: console-shell R37
@test "the step limit STEP_TIMEOUT is the wait for a step's prompt" {
  FAKE_DELAY=2 STEP_TIMEOUT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  shell prompt"* ]]
  [[ "${output}" == *"  FAIL  bash 5.3 unpatched"* ]]
}

# Covers: config-server R61
@test "the whole UEFI log is checked for the config server giving up" {
  printf 'init: the config server keeps failing\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'  FAIL  no "init: the config server keeps failing"'* ]]
}

# Covers: console-shell R37
@test "the whole UEFI log is checked for a start failure and for no job control" {
  printf 'init: cannot start a shell on ttyS0: boom\n' >>"${fake}/uefi.log"
  printf 'bash: no job control in this shell\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'  FAIL  no "init: cannot start a shell"'* ]]
  [[ "${output}" == *'  FAIL  no "no job control"'* ]]
  [[ "${output}" == *'  PASS  no init error'* ]]
}

# Covers: console-shell R37
@test "the direct boot fails when a prompt appears in its log" {
  export SMOKE_UNTIL=direct
  printf 'bash-5.3# \n' >>"${fake}/direct.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  no shell"* ]]
}

@test "a missing artifact names the file and starts no boot" {
  rm "${work}/build/initramfs.cpio"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "${work}/build/initramfs.cpio missing; run 'make build' first" ]]
  [[ ! -e "${fake}/invocations" ]]
}

@test "each artifact is checked" {
  for name in solibre.img bzImage; do
    mv "${work}/build/${name}" "${work}/${name}.away"

    run scripts/smoke-test.sh

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "${work}/build/${name} missing; run 'make build' first" ]]
    mv "${work}/${name}.away" "${work}/build/${name}"
  done
}

@test "missing firmware stops before QEMU starts" {
  FAKE_BREW_FAILS=1 run scripts/smoke-test.sh

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "error: UEFI firmware not found: "* ]]
  [[ ! -e "${fake}/invocations" ]]
}

@test "a missing variable template stops before QEMU starts" {
  rm "${work}/prefix/share/qemu/edk2-i386-vars.fd"

  run scripts/smoke-test.sh

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for ${work}/prefix/share/qemu/edk2-i386-vars.fd" ]]
  [[ ! -e "${fake}/invocations" ]]
}

# Covers: display-core R43
@test "the UEFI boot has a screen of 1280 x 800 and a QMP monitor" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  grep -q '^uefi .*-device virtio-gpu-pci,id=gpu0,xres=1280,yres=800' "${fake}/invocations"
  grep -q '^uefi .*-chardev pipe,id=qmp,path=' "${fake}/invocations"
  grep -q '^uefi .*-device usb-tablet' "${fake}/invocations"
}

# Covers: display-core R43, R58; filesystem-hierarchy R36
@test "each boot runs on its own fresh copy of the built disk" {
  run scripts/smoke-test.sh

  local first second direct
  first="$(sed -n 's/^uefi .*file=\([^,]*\),if=none.*/\1/p' "${fake}/invocations" | sed -n 1p)"
  second="$(sed -n 's/^uefi .*file=\([^,]*\),if=none.*/\1/p' "${fake}/invocations" | sed -n 2p)"
  direct="$(sed -n 's/^direct .*file=\([^,]*\),if=none.*/\1/p' "${fake}/invocations")"
  [[ -n "${first}" && -n "${second}" && -n "${direct}" ]]
  [[ "${first}" != "${second}" && "${second}" != "${direct}" && "${first}" != "${direct}" ]]
  [[ "${first}" != "${work}/build/solibre.img" ]]
  [[ "${second}" != "${work}/build/solibre.img" ]]
  [[ "${direct}" != "${work}/build/solibre.img" ]]
  [[ "$(cat "${work}/build/solibre.img")" == disk ]]
}

# Covers: display-core R43, R44
@test "one instance compares every screendump, in steps, and its run ends at the end" {
  run scripts/smoke-test.sh

  [[ "$(grep -c '^run ' "${fake}/docker.log")" -eq 1 ]]
  [[ "$(grep -c '^rm -f ' "${fake}/docker.log")" -eq 1 ]]
  grep -q '^exec .* compare /scratch/dump.ppm /os/tests/smoke/references/scene-light.png' \
    "${fake}/docker.log"
}

# Covers: display-core R43
@test "display at scale 1 writes both settings files and restarts the core" {
  export SMOKE_UNTIL='uefi:display at scale 1'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  display at scale 1"* ]]
  grep -qF "echo 'display scale=1' >/library/settings/machine/org.solibre.display/display.kdl;" "${fake}/typed"
  grep -qF "echo 'keyboard layout=\"zz\"' >/library/settings/machine/org.solibre.display/keyboard.kdl;" "${fake}/typed"
  grep -qF 'kill $old;' "${fake}/typed"
}

# Covers: display-core R43
@test "display at scale 1 fails when no new core appears" {
  export SMOKE_UNTIL='uefi:scene shown'
  FAKE_NEW_CORE='' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  display at scale 1"* ]]
  [[ "${output}" == *"  FAIL  scene shown"* ]]
}

# Covers: display-core R43, R44
@test "scene shown fails when no screendump matches scene-light and keeps the last" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_NO_MATCH=scene-light STEP_TIMEOUT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  display at scale 1"* ]]
  [[ "${output}" == *"  FAIL  scene shown"* ]]
  [[ "${output}" == *"  FAIL  display identities"* ]]
  [[ "$(cat "${work}/build/smoke/scene-light.png")" == $'P6\n1 1\n255\nabc' ]]
}

# Covers: display-core R1, R8, R13
@test "display identities passes on the two helpers' and the core's status and the folder, the entries they make included" {
  export SMOKE_UNTIL='uefi:display identities'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  display identities"* ]]
}

# Covers: display-core R8
@test "display identities fails when the helper keeps a capability" {
  export SMOKE_UNTIL='uefi:machine keys off'
  FAKE_HELPER_CAPS=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  display identities"* ]]
  [[ "${output}" == *"  FAIL  machine keys off"* ]]
}

# Covers: scene-workers R15
@test "display identities fails when the helper has lost CAP_SETUID and CAP_SETGID" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_HELPER_LOST=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: display-core R8
@test "display identities fails when the helper may gain privileges" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_NO_NEW_PRIVS=0 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: display-core R13
@test "display identities fails when the core is not uid 100 or has a group" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_CORE_UID=0 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display identities"* ]]

  FAKE_CORE_GROUPS=5 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: display-core R2
@test "display identities fails when the seat folder has another mode" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_SEAT_MODE=drwxr-xr-x run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: seat-helper-split R5
@test "display identities fails when the device helper has no seccomp filter" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_DEVICE_SECCOMP=0 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: seat-helper-split R14
@test "display identities fails when the process helper has a seccomp filter" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_PROCESS_SECCOMP=2 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: seat-helper-split R2, R34
@test "display identities fails when the apps or the workers folder has another mode" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_APPS_MODE=drwxr-xr-x run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display identities"* ]]

  FAKE_WORKERS_MODE=drwxr-xr-x run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: display-core R14
@test "display identities fails without the core's keymap message" {
  export SMOKE_UNTIL='uefi:display identities'
  FAKE_NO_KEYMAP_LOG=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display identities"* ]]
}

# Covers: display-core R59
@test "machine keys off passes on keys 0 0 and types the spec's line" {
  export SMOKE_UNTIL='uefi:machine keys off'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  machine keys off"* ]]
  grep -qF 'echo "keys $(</virtual/processes/sys/kernel/sysrq) $(</virtual/processes/sys/kernel/ctrl-alt-del)"' "${fake}/typed"
}

# Covers: display-core R59
@test "machine keys off fails when either key is on" {
  export SMOKE_UNTIL='uefi:machine keys off'
  FAKE_KEYS="1 0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  machine keys off"* ]]

  FAKE_KEYS="0 1" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  machine keys off"* ]]
}

# Covers: display-core R43
@test "the whole UEFI log is checked for a failed start of the display" {
  printf 'init: cannot start the display: boom\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *'  FAIL  no "init: cannot start the"'* ]]
}

# Prints the QMP commands the fake monitor read, without their timestamps.
qmp_commands() {
  cut -d' ' -f2- "${fake}/qmp.log"
}

# Prints the commands that hold the text, one per line.
qmp_with() {
  qmp_commands | grep -F -- "$1"
}

# Covers: display-core R15, R16
@test "cursor follows moves the tablet to (320, 200) and matches cursor-moved in two regions" {
  export SMOKE_UNTIL='uefi:cursor follows'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  cursor follows"* ]]
  qmp_with '"type":"abs","data":{"axis":"x","value":8192}},{"type":"abs","data":{"axis":"y","value":8192}}'
  grep -q '^exec .* compare /scratch/dump.ppm /os/tests/smoke/references/cursor-moved.png --region 639,399,13,20 --region 319,199,13,20$' \
    "${fake}/docker.log"
}

# Covers: display-core R39, R15
@test "relative move goes with no device and compares scene-light only inside the old cursor" {
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  relative move"* ]]
  [[ "$(qmp_with '"type":"rel"' | wc -l)" -eq 1 ]]
  qmp_with '"type":"rel","data":{"axis":"x","value":200}},{"type":"rel","data":{"axis":"y","value":0}}'
  [[ "$(qmp_with '"type":"rel"')" != *'"device"'* ]]
  grep -q '^exec .* compare /scratch/dump.ppm /os/tests/smoke/references/scene-light.png --only 319,199,13,20$' \
    "${fake}/docker.log"
}

# Covers: display-core R21
@test "button hover moves to the middle of the button's box and compares that box" {
  export SMOKE_UNTIL='uefi:button hover'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  button hover"* ]]
  # The box is 736 470 120 36 in scene-boxes.txt: the middle is (796, 488).
  qmp_with '"axis":"x","value":20378}},{"type":"abs","data":{"axis":"y","value":19989}}'
  grep -q 'button-hover.png --region 736,470,120,36$' "${fake}/docker.log"
}

# Covers: display-core R22
@test "button click presses then releases the left button and matches scene-dark" {
  export SMOKE_UNTIL='uefi:button click'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  button click"* ]]
  [[ "$(qmp_with '"type":"btn"' | grep -o '"down":[a-z]*' | head -n 2)" == $'"down":true\n"down":false' ]]
  grep -q '/scene-dark.png$' "${fake}/docker.log"
}

# The fake QEMU's monitor, taken out of the fake's text above and run on its
# own over a pair of FIFOs.
# Covers: display-core R23
@test "the fake monitor keeps a command that arrives in two parts, as a loaded host can deliver it" {
  local qmp="${work}/monitor" qmp_log="${work}/monitor.log" monitor
  mkfifo "${qmp}.in" "${qmp}.out"
  # shellcheck disable=SC1090 # The function is read from this file.
  source <(sed -n '/^qmp_monitor() {/,/^}/p' "${BATS_TEST_FILENAME}")
  qmp_monitor "$$" &
  monitor=$!
  exec 8<"${qmp}.out"
  exec 7>"${qmp}.in"
  read -r -t 5 _ <&8
  printf '{"execute":"qmp_cap' >&7
  sleep 0.5
  printf 'abilities"}\n' >&7
  read -r -t 5 _ <&8
  exec 7>&- 8<&-
  kill "${monitor}"
  wait "${monitor}" 2>/dev/null || true

  [[ "$(cut -d' ' -f2- "${qmp_log}")" == '{"execute":"qmp_capabilities"}' ]]
}

# Covers: display-core R23
@test "typing sends the keys of Hi, there! then BackSpace and compares the field's box" {
  export SMOKE_UNTIL='uefi:typing'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  typing"* ]]
  local keys
  keys="$(qmp_with '"type":"key"' | grep -o '"down":true,"key":{"type":"qcode","data":"[a-z0-9]*"' \
    | sed 's/.*"data":"//; s/"//' | head -n 12 | tr '\n' ' ')"
  [[ "${keys}" == "shift h i comma spc t h e r e shift 1 " ]]
  [[ "$(qmp_with '"type":"key"' | grep -c backspace)" -ge 1 ]]
  grep -q 'typed.png --region 424,373,432,36$' "${fake}/docker.log"
}

# Covers: display-core R12, R14
@test "keyboard hotplug adds a keyboard bound to gpu0 and sends x and Shift with gpu0 and y with none" {
  HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=0.1 run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  keyboard hotplug"* ]]
  qmp_with '"execute":"device_add","arguments":{"driver":"usb-kbd","id":"kbd2","display":"gpu0"}'
  local sent
  sent="$(qmp_with '"data":"x"')"
  [[ "${sent}" == *'"device":"gpu0"'* ]]
  sent="$(qmp_with '"data":"y"')"
  [[ "${sent}" != *'"device"'* ]]
  [[ "$(qmp_with '"data":"shift"}}' | grep -c '"device":"gpu0"')" -ge 2 ]]
  grep -q 'typed-hotplug.png --region 424,373,432,36$' "${fake}/docker.log"
}

# Prints "<time> <token>" for each command of the keyboard hotplug step: add,
# x, shift-down, y, shift-up and del.
hotplug_trace() {
  sed -n \
    -e 's/^\([0-9.]*\) .*"execute":"device_add".*/\1 add/p' \
    -e 's/^\([0-9.]*\) .*"down":true,"key":{"type":"qcode","data":"x"}.*/\1 x/p' \
    -e 's/^\([0-9.]*\) .*"down":true,"key":{"type":"qcode","data":"y"}.*/\1 y/p' \
    -e 's/^\([0-9.]*\) .*"down":true,"key":{"type":"qcode","data":"shift"}.*/\1 shift-down/p' \
    -e 's/^\([0-9.]*\) .*"down":false,"key":{"type":"qcode","data":"shift"}.*/\1 shift-up/p' \
    -e 's/^\([0-9.]*\) .*"execute":"device_del".*/\1 del/p' \
    "${fake}/qmp.log" | sed -n '/ add$/,/ del$/p'
}

# Covers: display-core R12
@test "keyboard hotplug sends x, Shift down, y, Shift up, then device_del" {
  HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=0.1 run scripts/smoke-test.sh

  [[ "$(hotplug_trace | cut -d' ' -f2 | tr '\n' ' ')" == "add x shift-down y shift-up del " ]]
}

# Covers: display-core R12
@test "keyboard hotplug waits after the Shift press and after y, before the Shift release" {
  HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=2 run scripts/smoke-test.sh

  local times
  times="$(hotplug_trace | grep -E ' (shift-down|y|shift-up)$' | cut -d' ' -f1 | tr '\n' ' ')"
  # The fake logs each command when it arrives, so a loaded host can shift a
  # time by a few hundred milliseconds either way: a wait of 2 seconds is held
  # to 1.5, which still tells a wait from none.
  # shellcheck disable=SC2086 # The three times are separate words.
  awk -v t="${times}" 'BEGIN { split(t, a, " "); exit !(a[2] - a[1] >= 1.5 && a[3] - a[2] >= 1.5) }'
}

# Covers: display-core R12
@test "keyboard hotplug sends nothing until its settle time has passed" {
  HOTPLUG_SETTLE=2 HOTPLUG_ORDER_WAIT=0.1 run scripts/smoke-test.sh

  local times
  times="$(hotplug_trace | grep -E ' (add|x)$' | cut -d' ' -f1 | tr '\n' ' ')"
  # As above: a settle time of 2 seconds is held to 1.5.
  # shellcheck disable=SC2086 # The two times are separate words.
  awk -v t="${times}" 'BEGIN { split(t, a, " "); exit !(a[2] - a[1] >= 1.5) }'
}

# Covers: display-core R12
@test "keyboard hotplug fails when a core descriptor names a device that is gone" {
  export SMOKE_UNTIL='uefi:keyboard hotplug'
  HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=0.1 FAKE_STALE=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  typing"* ]]
  [[ "${output}" == *"  FAIL  keyboard hotplug"* ]]
}

# Covers: display-core R12
@test "keyboard hotplug fails when the second keyboard's text is not on screen" {
  export SMOKE_UNTIL='uefi:keyboard hotplug'
  HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=0.1 FAKE_NO_MATCH=typed-hotplug STEP_TIMEOUT=1 \
    run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  keyboard hotplug"* ]]
}

# Covers: display-core R29
@test "idle core passes when the core's cpu times are equal before and after" {
  export SMOKE_UNTIL='uefi:idle core'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  idle core"* ]]
}

# Covers: display-core R29
@test "idle core fails when the core used cpu time in between" {
  export SMOKE_UNTIL='uefi:idle core'
  FAKE_CPU=7 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  idle core"* ]]
}

# Covers: desktop Q8, Smoke test
@test "idle core also holds for the desktop and its worker, the display-worker no window names" {
  export SMOKE_UNTIL='uefi:idle core'
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  idle core"* ]]
  grep -qF 'for p in $(pidof_ display-worker)' "${fake}/typed"
  grep -qF '/virtual/runtime/machine/org.solibre.display/core/windows' "${fake}/typed"

  FAKE_DESKTOP_CPU=9 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  idle core"* ]]

  FAKE_DESKTOP_WORKER_CPU=2 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  idle core"* ]]
}

# Covers: desktop R4, R11, R70, Smoke test
@test "desktop identity passes for uid and gid 105, no groups, no capabilities and no new privileges" {
  export SMOKE_UNTIL='uefi:desktop identity'
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  desktop identity"* ]]

  FAKE_DESKTOP_UID=102 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  desktop identity"* ]]

  FAKE_DESKTOP_CAP=0000000000000400 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  desktop identity"* ]]

  FAKE_DESKTOP_NNP=0 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  desktop identity"* ]]
}

# Covers: desktop R3, Smoke test
@test "user folders passes when all seven are owned by app with mode 0700" {
  export SMOKE_UNTIL='uefi:user folders'
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  user folders"* ]]

  FAKE_FOLDER_OWNER=0 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  user folders"* ]]

  FAKE_FOLDER_MODE=755 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  user folders"* ]]

  FAKE_FOLDERS=6 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  user folders"* ]]
}

# Covers: desktop Smoke test
@test "desktop identity and user folders come right after display identities" {
  run scripts/smoke-test.sh

  local first
  first="$(sed -n '/=== smoke test: UEFI boot ===/,/=== smoke test: UEFI boot at scale 2 ===/p' <<<"${output}" | grep -E '^  (PASS|FAIL)  ' | cut -c9-)"
  [[ "$(grep -A2 '^display identities$' <<<"${first}" | tr '\n' ',')" == "display identities,desktop identity,user folders," ]]
}

# Covers: config-server R61
@test "config server fails when the server holds a capability" {
  export SMOKE_UNTIL='uefi:config server'
  FAKE_CFG_CAPS=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config server"* ]]
}

# Covers: config-server R61
@test "config server fails when its cpu time grew while it was idle" {
  export SMOKE_UNTIL='uefi:config server'
  FAKE_CFG_CPU=5 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config server"* ]]
}

# Covers: config-server R61
@test "config fresh defaults fails when the file's mode is not 644" {
  export SMOKE_UNTIL='uefi:config fresh defaults'
  FAKE_CFG_MODE=600 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config fresh defaults"* ]]
}

# Covers: config-server R61
@test "config fresh defaults fails when the probe took 3 seconds" {
  export SMOKE_UNTIL='uefi:config fresh defaults'
  FAKE_CFG_MS=3000 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config fresh defaults"* ]]
}

# Covers: config-server R61
@test "config survives restart fails when the server's pid did not change" {
  export SMOKE_UNTIL='uefi:config survives restart'
  FAKE_CFG_PIDS='' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config survives restart"* ]]
}

# Covers: config-server R61
@test "config heals fails when the probe showed an eighth value line" {
  export SMOKE_UNTIL='uefi:config heals'
  FAKE_CFG_EXTRA=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config heals"* ]]
}

# Covers: config-server R61
@test "config heals fails when the kernel log has no line for the invalid value" {
  export SMOKE_UNTIL='uefi:config heals'
  FAKE_CFG_NO_LOG=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config heals"* ]]
}

# Covers: config-server R61
@test "config heals fails when the probe printed a line besides the seven" {
  export SMOKE_UNTIL='uefi:config heals'
  FAKE_CFG_STRAY=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config heals"* ]]
}

# Covers: config-server R61
@test "config migrates fails when the second sum is missing" {
  export SMOKE_UNTIL='uefi:config migrates'
  FAKE_CFG_NO_SUM_AFTER=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config migrates"* ]]
}

# Covers: config-server R61
@test "config hand edit fails when no change event came" {
  export SMOKE_UNTIL='uefi:config hand edit'
  FAKE_CFG_NO_EVENT=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config hand edit"* ]]
}

# Covers: config-server R61
@test "config hand edit fails when the event took 3 seconds" {
  export SMOKE_UNTIL='uefi:config hand edit'
  FAKE_CFG_MS_EDIT=3000 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config hand edit"* ]]
}

# Covers: config-server R61
@test "config migrates fails when version 1's file changed" {
  export SMOKE_UNTIL='uefi:config migrates'
  FAKE_CFG_SUM_AFTER=ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  config migrates"* ]]
}

# Covers: display-core R42
@test "UPDATE_REFERENCES=1 writes each reference, and relative move still compares" {
  mkdir -p "${work}/references"
  cp tests/smoke/references/scene-boxes.txt tests/smoke/references/demo-boxes.txt \
    tests/smoke/references/desktop-boxes.txt tests/smoke/references/files-boxes.txt \
    "${work}/references/"

  SMOKE_REFERENCES="${work}/references" SMOKE_STEADY_SECONDS=0.05 UPDATE_REFERENCES=1 \
    HOTPLUG_SETTLE=0.1 HOTPLUG_ORDER_WAIT=0.1 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  local name
  for name in scene-light cursor-moved button-hover scene-dark typed typed-hotplug \
    window-click key-routing focus-click window-moved killed-click worker-restored \
    stuck-click stuck-restored stopped-light; do
    [[ -s "${work}/references/${name}.png" ]]
  done
  local reference
  for reference in demo-shown demo-hover demo-pressed demo-clicked demo-focus \
    demo-keyed demo-typed demo-bar-hover demo-bar-dragged demo-bar-paged \
    demo-scrolled demo-resized frozen-pressed frozen-typed frozen-scrolled \
    frozen-marked frozen-menu demo-resumed killed-hover desktop-shown dock-launched \
    demo-no-windows files-home files-documents files-two focus-demo system-menu \
    about-solibre app-menu about-demo editor-notes editor-typed editor-hung \
    editor-saved files-quit hung-menu hung-quit; do
    [[ -s "${work}/references/${reference}.png" ]]
  done
  # Only the relative move and the helper rows compare a screen with a
  # reference, each inside a region: the relative move once, each helper row
  # its cursor, its corner and, twice, Two's frame.
  [[ "$(grep ' compare ' "${fake}/docker.log" | grep -vc 'ppm /scratch/')" -eq 9 ]]
  grep -q ' compare .* --only 319,199,13,20$' "${fake}/docker.log"
  # The demo's rows take two dumps as equal outside the progress box, and
  # `demo animates` compares its three.
  [[ "$(grep ' compare ' "${fake}/docker.log" | grep -c 'dump.ppm /scratch/dump2.ppm --region 0,0,2560,1600 --ignore ')" -eq 37 ]]
}

# Covers: display-core R43, R58
@test "the boots run in order: UEFI at scale 1, UEFI at scale 2, then the direct boot" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "$(cut -d' ' -f1 "${fake}/invocations" | tr '\n' ' ')" == "uefi uefi direct " ]]
  sed -n 1p "${fake}/invocations" | grep -q 'xres=1280,yres=800'
  sed -n 2p "${fake}/invocations" | grep -q 'xres=2560,yres=1600'
  sed -n 2p "${fake}/invocations" | grep -q -- '-chardev pipe,id=qmp,path='
  local first second last
  first="$(grep -n '=== smoke test: UEFI boot ===' <<<"${output}" | cut -d: -f1)"
  second="$(grep -n '=== smoke test: UEFI boot at scale 2 ===' <<<"${output}" | cut -d: -f1)"
  last="$(grep -n '=== smoke test: direct boot ===' <<<"${output}" | cut -d: -f1)"
  ((first < second && second < last))
}

# Covers: display-core R43, scene-workers R63, toolkit-demo R71
@test "the second boot's steps are the desktop's two, frame time at scale 2, the demo's rows, the desktop's, and powers off, in table order" {
  run scripts/smoke-test.sh

  local section
  section="$(sed -n '/=== smoke test: UEFI boot at scale 2 ===/,/=== smoke test: direct boot ===/p' <<<"${output}" | grep -E '^  (PASS|FAIL)  ' | head -n 36 | cut -c9-)"
  [[ "${section}" == "$(printf '%s\n' 'shell prompt' 'desktop shown' 'dock launch' 'frame time at scale 2' 'demo shown' 'demo hover' 'demo press' 'demo keys' 'demo typing' 'demo bar drag' 'demo bar page' 'demo scroll' 'demo resize' 'demo animates' 'demo frozen' 'demo resumes' 'demo freeze button' 'demo killed' 'demo relaunch' 'demo stays open' 'demo reopen' 'files launch' 'files browse' 'files new window' 'focus by window' 'system about' 'app about' 'editor open' 'editor typing' 'editor hung typing' 'editor save' 'editor quit' 'files quit' 'hung quit' 'worker frame times' 'powers off')" ]]
  [[ "$(sed -n '/=== smoke test: UEFI boot at scale 2 ===/,/=== smoke test: direct boot ===/p' <<<"${output}" | grep -c 'cursor follows')" -eq 0 ]]
  # The window the startup file's demo makes is read from the record
  # before the frame times are measured.
  grep -qF 'core/windows' "${fake}/typed2"
}

# Covers: desktop R70, Smoke test
@test "each desktop row fails when the reference it compares never matches" {
  export DESKTOP_SHOWN_SECONDS=1 DESKTOP_LAUNCH_SECONDS=1 DESKTOP_LAUNCH_POLL=0.1 \
    DESKTOP_ROW_SECONDS=1 DEMO_SECONDS=1 STEP_TIMEOUT=2
  local pair row reference
  for pair in 'desktop shown:desktop-shown' 'dock launch:dock-launched' \
    'demo stays open:demo-no-windows' 'files launch:files-home' \
    'files browse:files-documents' 'files new window:files-two' \
    'focus by window:focus-demo' 'system about:system-menu' \
    'app about:app-menu' 'editor open:editor-notes' \
    'editor typing:editor-typed' 'editor hung typing:editor-hung' \
    'editor save:editor-saved' 'files quit:files-quit' 'hung quit:hung-menu' \
    'demo frozen:frozen-menu'; do
    row="${pair%%:*}"
    reference="${pair##*:}"
    FAKE_NO_MATCH="${reference}" run scripts/smoke-test.sh
    [[ "${output}" == *"  FAIL  ${row}"* ]] || {
      printf 'row %s passed with %s never matching\n' "${row}" "${reference}" >&2
      return 1
    }
  done
}

# Covers: desktop R70, Smoke test
@test "the desktop rows pass in the fake world, and the dock rows click the tiles of desktop-boxes.txt" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  # The demo's tile, the third, is at (1344, 1472), 112 square: its middle is
  # (1400, 1528).
  grep -qF -- "$(abs2_at 1400 1528)" "${fake}/qmp2.log"
}

# Covers: desktop R70, Smoke test
@test "demo killed fails when the demo stays in the apps record, and files quit when Files prints a failure line" {
  export SMOKE_UNTIL='scale2:files quit'
  export DESKTOP_ROW_SECONDS=1 DEMO_SECONDS=1 STEP_TIMEOUT=2
  FAKE_APPS_EXTRA='org.solibre.demo 83 running 1 1' run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  demo killed"* ]]

  FAKE_FILES_FAILED=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  files quit"* ]]
}

# Covers: text-editor R22, R41, Smoke test
@test "editor open clicks Files' sidebar Downloads and notes.txt by files-boxes.txt in the topmost Files window" {
  export SMOKE_UNTIL='scale2:editor open'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  editor open"* ]]
  # The topmost window is at (232, 332) units' pixels: its sidebar Downloads
  # is at (16, 184), 304 by 56, and the row of notes.txt at (352, 136),
  # 1072 by 56.
  grep -qF -- "$(abs2_at 400 544)" "${fake}/qmp2.log"
  [[ "$(grep -cF -- "$(abs2_at 1120 496)" "${fake}/qmp2.log")" -ge 1 ]]
}

# Covers: text-editor Q4, Smoke test
@test "desktop shown fails when notes.txt cannot be written, and editor save when the file does not hold the saved text" {
  export DESKTOP_SHOWN_SECONDS=1 DESKTOP_ROW_SECONDS=1 STEP_TIMEOUT=2
  FAKE_NO_NOTES=not-written run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  desktop shown"* ]]

  export SMOKE_UNTIL='scale2:editor save' SMOKE_POLL=0.1
  FAKE_NOTES_BYTES=" 48 65 6c 6c 6f 0a" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  editor save"* ]]
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  editor save"* ]]
}

# Covers: text-editor Q4, Smoke test
@test "editor hung typing continues the stopped Text Editor whatever the screen shows, and editor quit fails when it prints a failure line" {
  export SMOKE_UNTIL='scale2:editor hung typing' DESKTOP_ROW_SECONDS=1 STEP_TIMEOUT=2
  FAKE_NO_MATCH=editor-hung run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  editor hung typing"* ]]
  grep -qF 'kill -STOP 86' "${fake}/typed2"
  grep -qF 'kill -CONT 86' "${fake}/typed2"

  export SMOKE_UNTIL='scale2:editor quit'
  FAKE_EDITOR_FAILED=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  editor quit"* ]]
}

# Covers: scene-workers R63, toolkit-demo R5, R71
@test "the second boot's frame time fails unless the record holds a window titled Toolkit Demo" {
  FAKE_SCALE2_TITLE=Other run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  local scale2
  scale2="$(sed -n '/=== smoke test: UEFI boot at scale 2 ===/,/=== smoke test: direct boot ===/p' <<<"${output}")"
  [[ "${scale2}" == *'  FAIL  frame time at scale 2'* ]]
}

# Covers: display-core R43
@test "the second boot's whole log gets the first boot's whole-log checks" {
  cp "${fake}/uefi.log" "${fake}/scale2.log"
  printf 'init: cannot start the display: boom\n' >>"${fake}/scale2.log"
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/scale2.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  local scale2
  scale2="$(sed -n '/=== smoke test: UEFI boot at scale 2 ===/,/=== smoke test: direct boot ===/p' <<<"${output}")"
  [[ "${scale2}" == *'  FAIL  no "init: cannot start the"'* ]]
  [[ "${scale2}" == *'  FAIL  no init error'* ]]
  local first
  first="$(sed -n '/=== smoke test: UEFI boot ===/,/=== smoke test: UEFI boot at scale 2 ===/p' <<<"${output}")"
  [[ "${first}" != *FAIL* ]]
}

# Covers: display-core R43
@test "a missing mount in the second boot's log fails the mount table" {
  cp "${fake}/uefi.log" "${fake}/scale2.log"
  sed -i.bak '/mount \/system\/boot/d' "${fake}/scale2.log"

  run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "$(sed -n '/at scale 2 ===/,$p' <<<"${output}")" == *"  FAIL  mount table"* ]]
}

# Covers: display-core R43
@test "a failed run prints the scale 2 serial output too" {
  printf 'init: error: cannot mount tmpfs\n' >>"${fake}/uefi.log"

  run scripts/smoke-test.sh

  [[ "${output}" == *"--- scale 2 serial output ---"* ]]
}

# Covers: display-core Q3, R43
@test "frame time passes within the scale 1 limits and prints what it read" {
  export SMOKE_UNTIL='uefi:frame time'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  frame time"$'\n'* ]]
  [[ "${output}" == *"frame times at scale 1: partial 150 frames p95 12.5 ms, full 15 frames p95 25.0 ms"* ]]
}

# Covers: display-core Q3
@test "frame time at scale 1 allows a partial p95 of 16.0 ms and fails 16.1" {
  export SMOKE_UNTIL='uefi:frame time'
  FAKE_PARTIAL_1="150 8.0 16.0 20.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  frame time"$'\n'* ]]

  FAKE_PARTIAL_1="150 8.0 16.1 20.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time"$'\n'* ]]
}

# Covers: display-core Q3
@test "frame time at scale 1 allows a full p95 of 100.0 ms and fails 100.1" {
  export SMOKE_UNTIL='uefi:frame time'
  FAKE_FULL_1="15 8.0 100.0 120.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  frame time"$'\n'* ]]

  FAKE_FULL_1="15 8.0 100.1 120.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time"$'\n'* ]]
}

# Covers: display-core Q3, R43
@test "frame time at scale 2 allows a partial p95 of 33.0 ms and fails 33.1" {
  export SMOKE_UNTIL='scale2:frame time at scale 2'
  FAKE_PARTIAL_2="150 8.0 33.0 40.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  frame time at scale 2"* ]]
  [[ "${output}" == *"frame times at scale 2: partial 150 frames p95 33.0 ms"* ]]

  FAKE_PARTIAL_2="150 8.0 33.1 40.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time at scale 2"* ]]
}

# Covers: toolkit-demo Q4
@test "frame time at scale 2 no longer reads the worker's times, which worker frame times does" {
  FAKE_WORKER_PARTIAL_2="1 90.0 900.0 900.0" FAKE_WORKER_FULL_2="1 900.0 9000.0 9000.0" \
    run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  frame time at scale 2"* ]]
  [[ "${output}" != *"worker-partial at scale 2"* ]]
}

# Covers: display-core Q3, R43
@test "frame time at scale 2 allows a full p95 of 150.0 ms and fails 150.1" {
  export SMOKE_UNTIL='scale2:frame time at scale 2'
  FAKE_FULL_2="15 8.0 150.0 160.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  frame time at scale 2"* ]]

  FAKE_FULL_2="15 8.0 150.1 160.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time at scale 2"* ]]
}

# Covers: display-core Q3
@test "the scale 2 limits don't apply at scale 1, nor the scale 1 limits at scale 2" {
  FAKE_PARTIAL_1="150 8.0 20.0 30.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time"$'\n'* ]]

  FAKE_PARTIAL_2="150 8.0 20.0 30.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  frame time at scale 2"* ]]
}

# Covers: display-core R31, Q3
@test "frame time fails with fewer than 100 partial or 10 full frames" {
  FAKE_PARTIAL_1="99 8.0 12.5 20.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time"$'\n'* ]]

  FAKE_FULL_1="9 8.0 12.5 20.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time"$'\n'* ]]

  FAKE_PARTIAL_2="99 8.0 12.5 20.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  frame time at scale 2"* ]]
}

# Covers: display-core Q3
@test "frame time moves alternate between two points 60 times each and clicks ten times" {
  FRAME_MOVE_PAIRS=60 FRAME_CLICKS=10 run scripts/smoke-test.sh

  # The second boot starts with this step's input: 120 moves to (200, 200) and
  # (300, 200), 60 to each, then one to the button, and 10 presses, then one
  # to the demo's Count button and its 10 presses. The demo's rows follow with
  # input of their own.
  [[ "$(grep -c '"type":"abs"' "${fake}/qmp2.log")" -ge 122 ]]
  [[ "$(grep '"type":"abs"' "${fake}/qmp2.log" | head -n 122 | grep -c '"axis":"x"')" -eq 122 ]]
  [[ "$(grep -c '"axis":"x","value":2560}' "${fake}/qmp2.log")" -eq 60 ]]
  [[ "$(grep -c '"axis":"x","value":3840}' "${fake}/qmp2.log")" -eq 60 ]]
  [[ "$(grep -c '"type":"btn","data":{"down":true' "${fake}/qmp2.log")" -ge 20 ]]
  [[ "$(grep '"type":"btn","data":{"down":true' "${fake}/qmp2.log" | head -n 20 | grep -c '"button":"left"')" -eq 20 ]]
  # The first boot's log has the other steps' input too.
  [[ "$(grep -c '"axis":"x","value":2560}' "${fake}/qmp.log")" -ge 60 ]]
  [[ "$(grep -c '"axis":"x","value":3840}' "${fake}/qmp.log")" -ge 60 ]]
}

# Covers: toolkit-demo R71
@test "frame time at scale 2 clicks the middle of the demo's Count box, from demo-boxes.txt and the window's place" {
  run scripts/smoke-test.sh

  # The window is at (40, 72); Count is 155 x 71 at (48, 537) in it, so its
  # middle is pixel (165, 644) of 2560 x 1600, as the tablet's axis values.
  grep -q '"axis":"x","value":2112}' "${fake}/qmp2.log"
  grep -q '"axis":"y","value":13190}' "${fake}/qmp2.log"
}

# Covers: display-core R43
@test "frame time at scale 2 waits for core/frame-times to exist before it moves" {
  run scripts/smoke-test.sh

  grep -qF 'core/frame-times ] && break' "${fake}/typed2"
}

# Covers: display-core R33
@test "display restarts kills the core with SIGKILL and matches scene-light again" {
  export SMOKE_UNTIL='uefi:display restarts'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  display restarts"* ]]
  grep -qF 'kill -9 $old;' "${fake}/typed"
  # scene shown, seat restarts and display restarts each compare the whole scene.
  [[ "$(grep -c '/scene-light.png$' "${fake}/docker.log")" -ge 3 ]]
}

# Covers: display-core R33
@test "display restarts fails when no new core appears within the wait" {
  export SMOKE_UNTIL='uefi:seat restarts'
  FAKE_RESTART_NEW='' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  idle core"* ]]
  [[ "${output}" == *"  FAIL  display restarts"* ]]
  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: display-core R33
@test "display restarts fails when the scene doesn't come back" {
  export SMOKE_UNTIL='uefi:seat restarts'
  # Scene shown and relative move compare scene-light first, and still match.
  FAKE_NO_MATCH=scene-light FAKE_MATCH_FIRST=2 STEP_TIMEOUT=1 \
    run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  relative move"* ]]
  [[ "${output}" == *"  FAIL  display restarts"* ]]
  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: display-core R9, R33
@test "seat restarts sends SIGTERM to the device helper and finds a new helper, a new core and the log line" {
  export SMOKE_UNTIL='uefi:seat restarts'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  seat restarts"* ]]
  grep -qF 'kill $oh;' "${fake}/typed"
}

# Covers: display-core R9, R33
@test "seat restarts fails when the helper doesn't come back" {
  export SMOKE_UNTIL='uefi:seat restarts'
  FAKE_SEAT_NEW='' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  PASS  display restarts"* ]]
  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: display-core R7, R9
@test "seat restarts fails without the core's lost the device helper line in the kernel log" {
  export SMOKE_UNTIL='uefi:seat restarts'
  FAKE_NO_LOST_LOG=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: display-core R35, R36
@test "display falls back stops at R35's line and checks tty1's shell and that no helper or core is left" {
  export SMOKE_UNTIL='uefi:display falls back'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  display falls back"* ]]
  [[ "$(wc -l <"${fake}/kills" | tr -d ' ')" -eq 3 ]]
}

# Covers: display-core R35
@test "display falls back passes when the line appears at the fourth kill" {
  export SMOKE_UNTIL='uefi:display falls back'
  FAKE_FALLBACK_AFTER=4 run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  display falls back"* ]]
  [[ "$(wc -l <"${fake}/kills" | tr -d ' ')" -eq 4 ]]
}

# Covers: display-core R35
@test "display falls back fails, after four kills at most, when the line never appears" {
  export SMOKE_UNTIL='uefi:display falls back'
  FAKE_FALLBACK_AFTER=never run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  display falls back"* ]]
  [[ "$(wc -l <"${fake}/kills" | tr -d ' ')" -eq 4 ]]
}

# Covers: display-core R35
@test "display falls back fails when no bash has tty1 as its terminal" {
  export SMOKE_UNTIL='uefi:display falls back'
  FAKE_BASH_TTY=1088 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display falls back"* ]]
}

# Covers: display-core R35
@test "display falls back fails when a core or a helper is still running" {
  export SMOKE_UNTIL='uefi:display falls back'
  FAKE_CORE_LEFT=99 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display falls back"* ]]

  FAKE_HELPER_LEFT=98 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display falls back"* ]]
}

# Covers: display-core R49
@test "the root listing is checked once more after the display steps" {
  export SMOKE_UNTIL='uefi:root listing after display'
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  root listing after display"* ]]
  [[ "$(wc -l <"${fake}/listings" | tr -d ' ')" -eq 3 ]]

  rm -f "${fake}/listings"
  FAKE_ROOT_LEFT_BY_DISPLAY=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  root listing after gui"* ]]
  [[ "${output}" == *"  FAIL  root listing after display"* ]]
}

# The tablet's axis values of two pixels of the 1280 x 800 screen, as the QMP
# library gives them, in the form qmp_with looks for.
abs_at() {
  (
    # shellcheck source=scripts/qmp-session.sh
    source scripts/qmp-session.sh
    printf '"axis":"x","value":%s}},{"type":"abs","data":{"axis":"y","value":%s}}' \
      "$(qmp::axis_value "$1" 1280)" "$(qmp::axis_value "$2" 800)"
  )
}

# Covers: scene-workers R66
@test "the first display step writes the startup file with the desktop, then One, then Two" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  grep -qF -- 'desktop\ntest-client "One"\ntest-client "Two"\n' "${fake}/typed"
  grep -qF -- '>/library/settings/machine/org.solibre.display/startup.kdl' \
    "${fake}/typed"
}

# Covers: scene-workers R66, Q5
@test "every step that ends the core or the helper first waits for both to have run 11 seconds, in clock ticks" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  # display restarts, seat restarts, windows return and the two helper rows,
  # but not display falls back, which kills the core on purpose.
  [[ "$(grep -o 'rested() {' "${fake}/typed" | wc -l | tr -d ' ')" -eq 5 ]]
  grep -qF -- '-ge 1100' "${fake}/typed"
  grep -qF -- '/virtual/processes/uptime' "${fake}/typed"
}

# Covers: scene-workers R66
@test "the five steps that end the core or a helper fail when the display has not rested" {
  export SMOKE_UNTIL='uefi:seat restarts'
  FAKE_NO_REST='' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  windows return"* ]]
  [[ "${output}" == *"  FAIL  device helper killed"* ]]
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
  [[ "${output}" == *"  FAIL  display restarts"* ]]
  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: scene-workers R66
@test "windows shown passes with One then Two, Two focused, and fails with Two not focused" {
  export SMOKE_UNTIL='uefi:windows shown'
  run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  windows shown"* ]]

  FAKE_TWO_NOT_FOCUSED=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  windows shown"* ]]
}

# Covers: scene-workers R15, R21, R22, R55
@test "worker identities passes on the workers, the test clients and the runtime folder's new entries" {
  export SMOKE_UNTIL='uefi:worker identities'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  worker identities"* ]]
}

# Covers: scene-workers R15, R21, R22, R55
@test "worker identities fails for another uid, a group, a capability, no seccomp, a stray descriptor or another mode" {
  export SMOKE_UNTIL='uefi:worker identities'
  FAKE_WORKER_UID=102 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_WORKER_GROUPS=5 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_WORKER_CAP=00000000000000c0 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_SECCOMP=0 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_BAD_FD=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_WORKERS_MODE=drwxr-xr-x run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  # A worker's reconnect socket has its group from the folder's setgid bit.
  FAKE_WORKER_SOCKET_GROUP=101 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  FAKE_WORKER_SOCKET_MODE=srwxrwxrwx run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
  # Every entry is held to it, not the first one that matches: a second
  # worker's socket with the wrong group fails the row.
  FAKE_SECOND_SOCKET_GROUP=101 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker identities"* ]]
}

# Covers: scene-workers R38
@test "window click moves to the middle of Two's button and clicks, and matches window-click" {
  export SMOKE_UNTIL='uefi:window click'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  window click"* ]]
  # Two's content box is at (72, 104): its button's middle is (148, 178).
  qmp_with "$(abs_at 148 178)"
  grep -q '/window-click.png$' "${fake}/docker.log"
}

# Covers: scene-workers R38
@test "window click fails when the screen never shows the count" {
  export SMOKE_UNTIL='uefi:window click'
  FAKE_NO_MATCH=window-click run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  window click"* ]]
  [[ -s "${work}/build/smoke/window-click.png" ]]
}

# Covers: scene-workers R39
@test "key routing sends o then k and matches key-routing" {
  export SMOKE_UNTIL='uefi:key routing'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  key routing"* ]]
  [[ "$(qmp_with '"type":"key"' | grep -o '"down":true,"key":{"type":"qcode","data":"[a-z0-9]*"' \
    | sed 's/.*"data":"//; s/"//' | grep -nE '^(o|k)$' | head -n 2 | tr '\n' ' ')" == *"o"* ]]
  grep -q '/key-routing.png$' "${fake}/docker.log"
}

# Covers: scene-workers R39
@test "focus by click presses at (8, 100) of One's content box, then sends x, and matches focus-click" {
  export SMOKE_UNTIL='uefi:focus by click'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  focus by click"* ]]
  # One's content box is at (40, 72).
  qmp_with "$(abs_at 48 172)"
  grep -q '/focus-click.png$' "${fake}/docker.log"
}

# Covers: scene-workers R40
@test "window move presses on One's title bar, moves 300 pixels down in ten steps and releases" {
  export SMOKE_UNTIL='uefi:window move'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  window move"* ]]
  qmp_with "$(abs_at 200 58)"
  qmp_with "$(abs_at 200 358)"
  grep -q '/window-moved.png$' "${fake}/docker.log"
}

# Covers: scene-workers R40
@test "window move fails when the record does not show One 300 pixels lower" {
  export SMOKE_UNTIL='uefi:window move'
  FAKE_MOVED=200 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  window move"* ]]
}

# Covers: scene-workers R45, R47
@test "worker killed sends SIGKILL to One's worker, clicks Two, and finds the core's log line within 2 seconds of the kill" {
  export SMOKE_UNTIL='uefi:worker killed'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  worker killed"* ]]
  grep -qF -- 'kill -9 81' "${fake}/typed"
  grep -qF -- 'display-core: worker 81 ended: killed by signal 9' "${fake}/typed"
  grep -q '/killed-click.png$' "${fake}/docker.log"
  grep -q '/worker-restored.png$' "${fake}/docker.log"
}

# Covers: scene-workers R45, R47
@test "worker killed fails without the log line, with it more than 2 seconds after the kill, or with the same worker or another core" {
  export SMOKE_UNTIL='uefi:worker killed'
  FAKE_NO_KILL_LOG='' run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker killed"* ]]
  FAKE_LOGGED=5201 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker killed"* ]]
  FAKE_LOGGED=5200 run scripts/smoke-test.sh
  [[ "${output}" == *"  PASS  worker killed"* ]]
  FAKE_SAME_PID=81 WORKER_BACK_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker killed"* ]]
  FAKE_CORE_AFTER=43 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker killed"* ]]
}

# Covers: scene-workers R44, R45
@test "worker stuck stops Two's worker, clicks both buttons, and finds Two unresponsive, then back with a new worker and the old one gone" {
  export SMOKE_UNTIL='uefi:worker stuck'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  worker stuck"* ]]
  grep -qF -- 'kill -STOP 82' "${fake}/typed"
  grep -q '/stuck-click.png$' "${fake}/docker.log"
  grep -q '/stuck-restored.png$' "${fake}/docker.log"
}

# Covers: scene-workers R44, R45
@test "worker stuck fails when Two is never marked, comes back with the same worker or the core changes" {
  export SMOKE_UNTIL='uefi:worker stuck'
  FAKE_NO_STUCK_MARK=1 STUCK_MARK_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker stuck"* ]]
  FAKE_STUCK_SAME_PID=82 WORKER_BACK_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker stuck"* ]]
  FAKE_CORE_AFTER=43 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker stuck"* ]]
}

# Covers: scene-workers R28
@test "theme to a stopped app stops Two's test client, clicks the card's button and matches stopped-light" {
  export SMOKE_UNTIL='uefi:theme to a stopped app'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  theme to a stopped app"* ]]
  grep -qF -- 'kill -STOP 72' "${fake}/typed"
  grep -q '/stopped-light.png$' "${fake}/docker.log"
}

# Covers: scene-workers R31, R42
@test "app killed kills One's test client and closes its window with the close button once it is unresponsive" {
  export SMOKE_UNTIL='uefi:app killed'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  app killed"* ]]
  grep -qF -- 'kill -9 71' "${fake}/typed"
  # One was moved 300 pixels down, so its close button is at (56, 358).
  qmp_with "$(abs_at 56 358)"
}

# Covers: scene-workers R31, R42
@test "app killed fails when One is never marked, is never removed, or its worker stays" {
  export SMOKE_UNTIL='uefi:app killed'
  FAKE_NO_APP_MARK=1 CLOSE_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  app killed"* ]]
  FAKE_NOT_GONE=1 CLOSE_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  app killed"* ]]
  FAKE_PROCESS=alive run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  app killed"* ]]
}

# Covers: scene-workers R41
@test "forced close clicks Two's close button with its app stopped, then continues the app and finds it ended" {
  export SMOKE_UNTIL='uefi:forced close'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  forced close"* ]]
  qmp_with "$(abs_at 88 90)"
  grep -qF -- 'kill -CONT 72' "${fake}/typed"
}

# Covers: scene-workers R41
@test "forced close fails when Two stays, or its worker or its test client stays" {
  export SMOKE_UNTIL='uefi:forced close'
  FAKE_NOT_GONE=1 FORCED_CLOSE_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  forced close"* ]]
  FAKE_PROCESS=alive run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  forced close"* ]]
}

# Covers: scene-workers R13, R48
@test "windows return kills the core and finds a new one, no old worker or test client, and scene-light again" {
  export SMOKE_UNTIL=uefi
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  windows return"* ]]
  # The scene is compared once after each of the three restarts and once
  # after the first scene shown.
  [[ "$(grep -c '/scene-light.png$' "${fake}/docker.log")" -ge 4 ]]
}

# Covers: scene-workers R13, R48
@test "windows return, display restarts and seat restarts fail when an old worker or test client remains" {
  export SMOKE_UNTIL='uefi:seat restarts'
  FAKE_LEFT=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  windows return"* ]]
  [[ "${output}" == *"  FAIL  display restarts"* ]]
  [[ "${output}" == *"  FAIL  seat restarts"* ]]
}

# Covers: seat-helper-split R34
@test "the two helper rows run between windows return and window close, in that order" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  expect_passes_in_order "windows return" "device helper killed" \
    "process helper killed" "window close"
}

# Covers: seat-helper-split R17, R34
@test "device helper killed kills the device helper, moves and clicks, then kills Two's worker, comparing Two's frame alone" {
  export SMOKE_UNTIL='uefi:device helper killed'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  device helper killed"* ]]
  grep -qF 'kill -9 55;' "${fake}/typed"
  grep -qF 'kill -9 102' "${fake}/typed"
  qmp_with "$(abs_at 320 200)"
  [[ "$(grep -c 'device-helper-click.png --only 72,104,320,200$' "${fake}/docker.log")" -ge 2 ]]
  grep -q 'scene-light.png --only 1180,700,100,100$' "${fake}/docker.log"
  grep -qF 'ended by signal 9' "${fake}/typed"
}

# Covers: seat-helper-split R18, R34
@test "process helper killed kills the process helper, moves and clicks, then kills Two's worker, comparing Two's frame alone" {
  export SMOKE_UNTIL='uefi:process helper killed'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  process helper killed"* ]]
  grep -qF 'kill -9 57;' "${fake}/typed"
  [[ "$(grep -c 'process-helper-click.png --only 72,104,320,200$' "${fake}/docker.log")" -ge 2 ]]
}

# Covers: seat-helper-split R34
@test "the helper rows look every 0.2 seconds and wait for no fixed time" {
  run scripts/smoke-test.sh

  local kill_line
  kill_line="$(tr '\r' '\n' <"${fake}/typed" | grep -F 'kill -9 55;')"
  [[ "${kill_line}" == *"sleep 0.2"* ]]
  [[ "${kill_line}" != *"sleep 0.5"* && "${kill_line}" != *"sleep 1;"* ]]
}

# Covers: seat-helper-split R17, R34
@test "the helper rows fail when no new helper comes" {
  export SMOKE_UNTIL='uefi:process helper killed'
  FAKE_NEW_HELPER='' run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  device helper killed"* ]]
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
}

# Covers: seat-helper-split R17, R18, R34
@test "the helper rows fail when the core's pid changes, or when the other helper's does" {
  export SMOKE_UNTIL='uefi:process helper killed'
  FAKE_CORE_MOVES=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  device helper killed"* ]]
  [[ "${output}" == *"  FAIL  process helper killed"* ]]

  FAKE_BOTH_HELPERS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  device helper killed"* ]]

  FAKE_DEVICE_MOVES=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
}

# Covers: seat-helper-split R22, R34
@test "the helper rows fail without init's ended by signal 9 line" {
  export SMOKE_UNTIL='uefi:process helper killed'
  FAKE_NO_SIGNAL_LINE='' run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  device helper killed"* ]]
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
}

# Covers: seat-helper-split R17, R34
@test "the helper rows fail when the core logs that it lost a helper" {
  export SMOKE_UNTIL='uefi:process helper killed'
  FAKE_LOST_LINE=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  device helper killed"* ]]
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
}

# Covers: seat-helper-split R17, R34
@test "device helper killed fails when the new helper's event devices are not the core's" {
  export SMOKE_UNTIL='uefi:device helper killed'
  FAKE_HELPER_EVENTS=/x/event1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  device helper killed"* ]]

  FAKE_CORE_EVENTS='' FAKE_HELPER_EVENTS='' run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  device helper killed"* ]]
}

# Covers: seat-helper-split R17, R18, R34
@test "the helper rows fail when Two's worker is not restarted, or its frame is not the reference" {
  export SMOKE_UNTIL='uefi:process helper killed'
  FAKE_TWO_SAME=1 WORKER_BACK_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  device helper killed"* ]]

  FAKE_NO_MATCH=process-helper-click STEP_TIMEOUT=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  process helper killed"* ]]
  [[ "${output}" == *"  PASS  device helper killed"* ]]
}

# Covers: scene-workers R40, R41
@test "window close clicks One's close button and finds One gone, its worker and test client ended and no failed exit in the log" {
  export SMOKE_UNTIL='uefi:window close'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  window close"* ]]
  qmp_with "$(abs_at 56 58)"
}

# Covers: scene-workers R40, R41
@test "window close fails when One stays, its test client stays or the client reported a failed exit" {
  export SMOKE_UNTIL='uefi:window close'
  FAKE_NOT_GONE=1 CLOSE_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  window close"* ]]
  FAKE_CLIENT_FAILED=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  window close"* ]]
}

# Covers: scene-workers R35
@test "display falls back also fails when a process still runs as the core, a worker or an app" {
  export SMOKE_UNTIL='uefi:display falls back'
  FAKE_STRAY=101 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  display falls back"* ]]
}

# Covers: desktop R70, Smoke test
@test "display falls back also fails when a process still runs as the desktop, uid 105" {
  export SMOKE_UNTIL='uefi:display falls back'
  run scripts/smoke-test.sh
  grep -qF '100|101|102|105)' "${fake}/typed"

  FAKE_STRAY=105 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display falls back"* ]]
}

# Covers: desktop R70, Smoke test
@test "display falls back, display restarts and seat restarts check the desktop's processes" {
  export SMOKE_UNTIL='uefi:display falls back'
  run scripts/smoke-test.sh
  [[ "${status}" -eq 0 ]]
  # The restarts record the desktop with the workers and the test clients.
  [[ "$(grep -cF 'olds="$(pidof_ display-worker) $(pidof_ test-client) $(pidof_ desktop)";' "${fake}/typed")" -ge 1 ]]
  # Falling back checks that no desktop is left.
  grep -qF 'desktop [$(pidof_ desktop)]' "${fake}/typed"

  FAKE_DESKTOP_LEFT=97 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  display falls back"* ]]
}

# Covers: scene-workers R66, Q3
@test "frame time also clicks the top window's button ten times, Two in the first boot" {
  FRAME_CLICKS=10 run scripts/smoke-test.sh

  # The first boot's clicks on Two's button: ten of frame time, one of window
  # click, and (148, 178) is its middle.
  [[ "$(qmp_commands | grep -cF "$(abs_at 148 178)")" -ge 2 ]]
  [[ "$(grep -c '"type":"btn","data":{"down":true' "${fake}/qmp.log")" -ge 20 ]]
}

# The tablet's axis values of a pixel of the second boot's 2560 x 1600 screen,
# as they appear in the monitor's log.
abs2_at() {
  (
    # shellcheck source=scripts/qmp-session.sh
    source scripts/qmp-session.sh
    printf '"axis":"x","value":%s}},{"type":"abs","data":{"axis":"y","value":%s}}' \
      "$(qmp::axis_value "$1" 2560)" "$(qmp::axis_value "$2" 1600)"
  )
}

# The names of the demo's references the comparisons used, in order, without
# repeats from the polling.
demo_references() {
  grep -oE '/(demo-|frozen-|killed-hover)[a-z0-9-]*\.png' "${fake}/docker.log" | uniq | tr -d '/' | tr '\n' ' '
}

# Covers: toolkit-demo R71, R63, R65
@test "demo shown, hover, press, keys and typing match their references in table order, and the rest follow" {
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "$(demo_references)" == "demo-shown.png demo-hover.png demo-pressed.png demo-clicked.png demo-focus.png demo-keyed.png demo-typed.png demo-bar-hover.png demo-bar-dragged.png demo-bar-paged.png demo-scrolled.png demo-resized.png frozen-pressed.png frozen-typed.png frozen-scrolled.png frozen-marked.png frozen-menu.png demo-resumed.png killed-hover.png demo-no-windows.png " ]]
}

# Covers: toolkit-demo R71
@test "every demo screen match leaves out the progress box, 88,799,1024,12 for a window at (40, 72)" {
  run scripts/smoke-test.sh

  local reference
  for reference in demo-shown demo-hover demo-pressed demo-clicked demo-focus demo-keyed demo-typed demo-bar-hover demo-bar-dragged demo-bar-paged demo-scrolled; do
    grep -qE "/${reference}\.png .*--ignore 88,799,1024,12\$" "${fake}/docker.log"
  done
}

# Covers: toolkit-demo R71
@test "demo shown, hover, press and keys compare the buttons row, the first within 30 seconds" {
  run scripts/smoke-test.sh

  local reference
  for reference in demo-shown demo-hover demo-pressed demo-clicked demo-focus demo-keyed; do
    grep -qE "/${reference}\.png --region 76,597,1048,95 --ignore " "${fake}/docker.log"
  done
}

# Covers: toolkit-demo R71
@test "demo shown fails when the screen never matches within its seconds" {
  export SMOKE_UNTIL='scale2:demo hover'
  FAKE_NO_MATCH=demo-shown DEMO_SHOWN_SECONDS=1 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  demo shown"* ]]
  [[ "${output}" == *"  FAIL  demo hover"* ]]
}

# Covers: toolkit-demo R71
@test "demo hover moves to Count's middle again, and demo press presses and then releases the left button" {
  run scripts/smoke-test.sh

  # (165, 644) is Count's middle: frame time clicked it, and the hover moves
  # there again.
  [[ "$(grep -cF "$(abs2_at 165 644)" "${fake}/qmp2.log")" -ge 2 ]]
  # The presses of the left button: frame time's two clicks on the card's
  # button and two on Count (the tests make fewer than ten), the press row's, typing's two clicks, the bar's drag and
  # page, the resize, and the editor's four: Files' tile, its sidebar's
  # Downloads and the two of the double click on notes.txt.
  [[ "$(grep -c '"type":"btn","data":{"down":true,"button":"left"' "${fake}/qmp2.log")" -eq 40 ]]
  [[ "$(grep -c '"type":"btn","data":{"down":false,"button":"left"' "${fake}/qmp2.log")" -eq 40 ]]
}

# Covers: toolkit-demo R71
@test "demo keys sends Tab twice, then Space" {
  run scripts/smoke-test.sh

  [[ "$(grep -c '"data":"tab"}}},{"type":"key","data":{"down":false' "${fake}/qmp2.log")" -eq 2 ]]
  [[ "$(grep -c '"data":"spc"}}},{"type":"key","data":{"down":false' "${fake}/qmp2.log")" -eq 1 ]]
}

# Covers: toolkit-demo R71
@test "demo typing clicks the field, types Hello, Left twice and X, clicks the digits field and types ab1, and compares from the field to the digits field" {
  run scripts/smoke-test.sh

  [[ "$(grep -cF "$(abs2_at 600 390)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -cF "$(abs2_at 248 549)" "${fake}/qmp2.log")" -ge 1 ]]
  # Every key pressed in the second boot, in order: keys' Tab, Tab and Space,
  # then typing's Shift, h, e, l, l, o, Left, Left, Shift, x, a, b and 1, and the
  # frozen row's a, b and c.
  local typed
  typed="$(grep -oE '"down":true,"key":\{"type":"qcode","data":"[a-z0-9]+"' "${fake}/qmp2.log" | sed 's/.*"data":"//; s/"//' | tr '\n' ' ')"
  [[ "${typed}" == "tab tab spc shift h e l l o left left shift x a b 1 a b c esc n down shift 1 shift slash s q q " ]]
  grep -qE '/demo-typed\.png --region 76,342,1048,255 --ignore ' "${fake}/docker.log"
}

# Covers: toolkit-demo R71
@test "demo bar drag hovers the thumb, drags it 120 pixels down in ten moves and releases, and compares the list" {
  run scripts/smoke-test.sh

  # The thumb is at (1092, 835), 16 x 48: its middle is (1100, 859).
  [[ "$(grep -cF "$(abs2_at 1100 859)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -cF "$(abs2_at 1100 979)" "${fake}/qmp2.log")" -ge 1 ]]
  grep -qE '/demo-bar-hover\.png --region 76,823,1048,493 --ignore ' "${fake}/docker.log"
  grep -qE '/demo-bar-dragged\.png --region 76,823,1048,493 --ignore ' "${fake}/docker.log"
}

# Covers: toolkit-demo R71
@test "demo bar page clicks 60 pixels below the dragged thumb's bottom" {
  run scripts/smoke-test.sh

  # The thumb's bottom is at 835 + 120 + 48.
  [[ "$(grep -cF "$(abs2_at 1100 1063)" "${fake}/qmp2.log")" -ge 1 ]]
  grep -qE '/demo-bar-paged\.png --region 76,823,1048,493 --ignore ' "${fake}/docker.log"
}

# Covers: toolkit-demo R71
@test "demo scroll turns the wheel down ten notches over the list's middle" {
  run scripts/smoke-test.sh

  [[ "$(grep -cF "$(abs2_at 600 1069)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -c '"button":"wheel-down"' "${fake}/qmp2.log")" -ge 10 ]]
  grep -qE '/demo-scrolled\.png --region 76,823,1048,493 --ignore ' "${fake}/docker.log"
}

# Covers: toolkit-demo R47, R71
@test "demo resize presses 2 pixels outside the frame's corner and drags it 400 by 200 pixels up and left in ten moves" {
  run scripts/smoke-test.sh

  # The content is at (40, 72), 1120 x 1280; the border is 2 pixels at scale 2.
  [[ "$(grep -cF "$(abs2_at 1164 1356)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -cF "$(abs2_at 764 1156)" "${fake}/qmp2.log")" -ge 1 ]]
  # The match is of the whole content box at its new size, 720 x 1080.
  grep -qE '/demo-resized\.png --region 40,72,720,1080 --ignore 88,877,624,12$' "${fake}/docker.log"
}

# Covers: toolkit-demo R71
@test "demo resize fails when the record's size does not shrink by 400 by 200" {
  export SMOKE_UNTIL='scale2:demo resize'
  FAKE_NO_RESIZE=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  demo resize"* ]]
}

# Covers: toolkit-demo R71
@test "demo animates takes three dumps, passes when the progress box moves and nothing else does" {
  export SMOKE_UNTIL='scale2:demo animates'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  demo animates"* ]]
  # The resized set's boxes: progress at (88, 877), digits at (88, 591).
  grep -qE ' compare /scratch/[a-z-]+\.ppm /scratch/[a-z-]+\.ppm --only 88,877,624,12$' "${fake}/dump-compares"
  grep -qE -- '--region 0,0,2560,1600 --ignore 88,877,624,12 --ignore 88,591,320,72$' "${fake}/dump-compares"
}

# Covers: toolkit-demo R71
@test "demo animates fails when the progress box stays still, or when something outside it and the digits field moves" {
  export SMOKE_UNTIL='scale2:demo animates'
  FAKE_PROGRESS_STILL=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  demo animates"* ]]

  FAKE_REST_MOVES=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  demo animates"* ]]
}

# Covers: toolkit-demo Q4
@test "worker frame times passes with 100 partial frames at a p95 of 33.0 ms and 5 full frames at 150.0 ms" {
  export SMOKE_UNTIL='scale2:worker frame times'
  FAKE_WORKER_PARTIAL_2="100 9.0 33.0 40.0" FAKE_WORKER_FULL_2="5 60.0 150.0 160.0" \
    run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  worker frame times"* ]]
  [[ "${output}" == *"worker frame times: partial 100 frames p95 33.0 ms, full 5 frames p95 150.0 ms"* ]]
}

# Covers: toolkit-demo Q4
@test "worker frame times fails with 99 partial or 4 full frames, naming the count" {
  export SMOKE_UNTIL='scale2:worker frame times'
  FAKE_WORKER_PARTIAL_2="99 9.0 21.5 40.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker frame times"* ]]
  [[ "${output}" == *"worker frame times: partial 99 frames"* ]]

  FAKE_WORKER_FULL_2="4 60.0 99.5 120.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker frame times"* ]]
  [[ "${output}" == *"full 4 frames"* ]]
}

# Covers: toolkit-demo Q4
@test "worker frame times fails past a partial p95 of 33.0 ms or a full p95 of 150.0 ms" {
  export SMOKE_UNTIL='scale2:worker frame times'
  FAKE_WORKER_PARTIAL_2="120 9.0 33.1 40.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker frame times"* ]]

  FAKE_WORKER_FULL_2="8 60.0 150.1 160.0" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker frame times"* ]]
}

# Covers: toolkit-demo Q4
@test "worker frame times fails when the record has no readable worker lines" {
  export SMOKE_UNTIL='scale2:worker frame times'
  FAKE_WORKER_PARTIAL_2="none" FAKE_WORKER_FULL_2="none" run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  worker frame times"* ]]
}

# Covers: toolkit-demo R48, R49, R71
@test "demo frozen stops the demo, holds a press on Count until the record marks it, releases, clicks 4 pixels in from the field's edge, types abc and turns the wheel ten notches" {
  export SMOKE_UNTIL=scale2
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  demo frozen"* ]]
  grep -qF -- 'kill -STOP $(pidof_ demo)' "${fake}/typed2"
  # Count's middle is (165, 722); the field's right edge less 4 is (708, 468);
  # the list's middle is (400, 1008).
  [[ "$(grep -cF "$(abs2_at 165 722)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -cF "$(abs2_at 708 468)" "${fake}/qmp2.log")" -ge 1 ]]
  [[ "$(grep -cF "$(abs2_at 400 1008)" "${fake}/qmp2.log")" -ge 1 ]]
  local typed
  typed="$(grep -oE '"down":true,"key":\{"type":"qcode","data":"[a-z0-9]+"' "${fake}/qmp2.log" | sed 's/.*"data":"//; s/"//' | tr '\n' ' ')"
  [[ "${typed}" == "tab tab spc shift h e l l o left left shift x a b 1 a b c esc n down shift 1 shift slash s q q " ]]
  [[ "$(grep -c '"button":"wheel-down"' "${fake}/qmp2.log")" -eq 20 ]]
}

# Covers: toolkit-demo R71
@test "demo frozen compares the buttons row, the typed rows, the list and the window with its title bar, leaving out the progress box" {
  run scripts/smoke-test.sh

  grep -qE '/frozen-pressed\.png --region 76,675,648,95 --ignore 88,877,624,12$' "${fake}/docker.log"
  grep -qE '/frozen-typed\.png --region 76,420,648,255 --ignore 88,877,624,12$' "${fake}/docker.log"
  grep -qE '/frozen-scrolled\.png --region 76,901,648,215 --ignore 88,877,624,12$' "${fake}/docker.log"
  grep -qE '/frozen-marked\.png --region 28,4,744,1160 --ignore 88,877,624,12$' "${fake}/docker.log"
}

# Covers: toolkit-demo R48, R71
@test "demo frozen fails when the record never marks the demo within its seconds" {
  export SMOKE_UNTIL='scale2:demo frozen'
  FAKE_NEVER_MARKED=1 DEMO_MARK_SECONDS=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  demo frozen"* ]]
}

# Covers: toolkit-demo R71
@test "demo frozen fails when a screen does not match" {
  export SMOKE_UNTIL='scale2:demo frozen'
  FAKE_NO_MATCH=frozen-scrolled DEMO_SECONDS=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  demo frozen"* ]]
}

# Covers: toolkit-demo R49, R71
@test "demo resumes continues the demo, then waits for ok and the resumed window" {
  export SMOKE_UNTIL='scale2:demo resumes'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  demo resumes"* ]]
  grep -qF -- 'kill -CONT $(pidof_ demo)' "${fake}/typed2"
  grep -qE '/demo-resumed\.png --region 28,4,744,1160 --ignore 88,877,624,12$' "${fake}/docker.log"
}

# Covers: toolkit-demo R49, R71
@test "demo resumes fails when the record stays not responding" {
  export SMOKE_UNTIL='scale2:demo resumes'
  FAKE_NO_RESUME=1 DEMO_SECONDS=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  demo resumes"* ]]
}

# Covers: toolkit-demo R48, R53, R71
@test "demo freeze button clicks freeze's middle and nothing more, and sees not-responding and then ok" {
  export SMOKE_UNTIL='scale2:demo freeze button'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  demo freeze button"* ]]
  # Freeze's middle is (286, 817): its click is the only one there.
  [[ "$(grep -cF "$(abs2_at 286 817)" "${fake}/qmp2.log")" -eq 1 ]]
  # No key and no wheel after the resume: the keys are the typing rows', the
  # frozen row's three, and the wheel's twenty notches are those of two rows.
  [[ "$(grep -c '"button":"wheel-down"' "${fake}/qmp2.log")" -eq 20 ]]
}

# Covers: toolkit-demo R48, R71
@test "demo freeze button fails when the demo is never marked, and when it never recovers" {
  export SMOKE_UNTIL='scale2:demo freeze button'
  FAKE_NO_FREEZE_MARK=1 DEMO_FREEZE_MARK_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  demo freeze button"* ]]

  FAKE_FREEZE_STAYS=1 DEMO_FREEZE_END_SECONDS=1 run scripts/smoke-test.sh
  [[ "${output}" == *"  FAIL  demo freeze button"* ]]
}

# Covers: toolkit-demo R49, R71
@test "demo killed kills the demo, moves over Count and clicks the close button of the unresponsive window, which goes with its worker" {
  export SMOKE_UNTIL='scale2:demo killed'
  run scripts/smoke-test.sh

  [[ "${output}" == *"  PASS  demo killed"* ]]
  grep -qF -- 'kill -9 $(pidof_ demo)' "${fake}/typed2"
  # The close button's middle is 16 units right and 14 above the content box.
  [[ "$(grep -cF "$(abs2_at 72 44)" "${fake}/qmp2.log")" -ge 1 ]]
  grep -qE '/killed-hover\.png --region 28,4,744,1160 --ignore 88,877,624,12$' "${fake}/docker.log"
  # The worker's pid, 83, is looked for once the window is gone.
  grep -qF -- '[ -e /virtual/processes/83 ]' "${fake}/typed2"
}

# Covers: toolkit-demo R49, R71
@test "demo killed fails when the window is not gone within its seconds" {
  export SMOKE_UNTIL='scale2:demo killed'
  FAKE_NOT_GONE=1 DEMO_SECONDS=1 run scripts/smoke-test.sh

  [[ "${output}" == *"  FAIL  demo killed"* ]]
}

# A `date` whose seconds stand still at 1000 until the direct boot begins, and
# are 1000 plus FAKE_LATE after: the run and the direct boot take FAKE_LATE
# seconds, the boots before it none.
fake_clock() {
  cat >"${work}/bin/date" <<'DATE'
#!/usr/bin/env bash
if [[ "$*" == "+%s" ]]; then
  if [[ -e "${FAKE_DIR}/late" ]]; then
    echo $((1000 + FAKE_LATE))
  else
    echo 1000
  fi
  exit 0
fi
exec /bin/date "$@"
DATE
  chmod +x "${work}/bin/date"
}

# Runs the commands given in the smoke test's script, sourced, with a clock
# the commands set by NOW, which reads 100 when the boot starts.
with_clock() {
  # A script file, not `bash -c`: kcov's helper reads BASH_SOURCE, and under
  # it the sourced script would think it is the one that was run.
  local script="${BATS_TEST_TMPDIR}/with-clock.sh"
  printf '%s\n' 'source scripts/smoke-test.sh' \
    'smoke_now() { echo "${NOW}"; }' 'failed=0' 'NOW=100' \
    'start_boot clock >/dev/null' "$1" 'echo "failed=${failed}"' >"${script}"
  run bash "${script}"
}

# A line's date and time, as `date '+%F %T'` prints them.
readonly STAMP='\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\]'

@test "a boot starts with the date and time" {
  with_clock 'start_boot direct'

  [[ "${lines[0]}" =~ ^${STAMP}\ start:\ boot\ direct$ ]]
}

@test "a boot ends with the date and time, ok and its seconds, then its seconds line" {
  with_clock 'NOW=107; end_boot uefi'

  [[ "${lines[0]}" =~ ^${STAMP}\ ok:\ boot\ uefi\ \(7\ s\)$ ]]
  [[ "${lines[1]}" == "boot uefi: 7 s" ]]
  [[ "${lines[2]}" == "failed=0" ]]
}

@test "a boot with a failed row ends failed, and the run stays failed after a later boot passes" {
  with_clock 'NOW=105; report_step "one" 1 >/dev/null; end_boot uefi
    start_boot scale2 >/dev/null; NOW=106; end_boot scale2'

  [[ "${lines[0]}" =~ ^${STAMP}\ ==\>\ boot\ uefi\ failed\ \(5\ s\)$ ]]
  [[ "${lines[2]}" =~ ^${STAMP}\ ok:\ boot\ scale2\ \(1\ s\)$ ]]
  [[ "${lines[4]}" == "failed=1" ]]
}

# Covers: desktop Q5, R70
@test "report_step prints the row's check line unchanged, then its seconds on a time line" {
  with_clock 'NOW=103; report_step "shell prompt" 0'

  [[ "${status}" -eq 0 ]]
  [[ "${lines[0]}" == "  PASS  shell prompt" ]]
  [[ "${lines[1]}" == "  time  shell prompt  3 s" ]]
  [[ "${lines[2]}" == "failed=0" ]]
}

# Covers: desktop Q5
@test "report_step times each row from the end of the one before and notes a failure" {
  with_clock 'NOW=103; report_step "one" 0; NOW=110; report_step "two" 1'

  [[ "${lines[0]}" == "  PASS  one" ]]
  [[ "${lines[1]}" == "  time  one  3 s" ]]
  [[ "${lines[2]}" == "  FAIL  two" ]]
  [[ "${lines[3]}" == "  time  two  7 s" ]]
  [[ "${lines[4]}" == "failed=1" ]]
}

# Covers: desktop Q5
@test "a launch row that passes at 20 seconds passes and at 21 seconds fails" {
  with_clock 'NOW=120; report_step "dock launch" 0 launch'
  [[ "${lines[0]}" == "  PASS  dock launch" ]]
  [[ "${lines[1]}" == "  time  dock launch  20 s" ]]
  [[ "${lines[2]}" == "failed=0" ]]

  with_clock 'NOW=121; report_step "dock launch" 0 launch'
  [[ "${lines[0]}" == "  FAIL  dock launch  (expected: within 20 seconds, not 21)" ]]
  [[ "${lines[1]}" == "  time  dock launch  21 s" ]]
  [[ "${lines[2]}" == "failed=1" ]]
}

# Covers: desktop Q5
@test "a row not marked as a launch passes however long it took, and a launch row that failed says nothing more" {
  with_clock 'NOW=190; report_step "slow" 0'
  [[ "${lines[0]}" == "  PASS  slow" ]]

  with_clock 'NOW=190; report_step "dock launch" 1 launch'
  [[ "${lines[0]}" == "  FAIL  dock launch" ]]
}

# Covers: desktop Q5
@test "run_session marks a step with a third field as a launch row" {
  with_clock 'launch_step() { NOW=125; }
    session::await() { return 0; }
    run_session "dock launch|launch_step|launch"'

  [[ "${output}" == *"  FAIL  dock launch  (expected: within 20 seconds, not 25)"* ]]
}

# Covers: desktop Q5
@test "each boot and the run end with their seconds" {
  fake_clock
  FAKE_LATE=7 run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *$'\n'"boot uefi: 0 s"$'\n'* ]]
  [[ "${output}" == *$'\n'"boot scale2: 0 s"$'\n'* ]]
  [[ "${output}" == *$'\n'"boot direct: 7 s"$'\n'* ]]
  [[ "${output}" == *$'\n'"smoke test: 7 s"$'\n'* ]]
  [[ "${output}" == *"  time  shell prompt  0 s"* ]]
  [[ "${output}" == *"all checks passed" ]]
}

# Covers: desktop Q5
@test "the run says it is near the limit past 360 seconds and not at 360" {
  fake_clock
  FAKE_LATE=360 run scripts/smoke-test.sh
  [[ "${output}" == *$'\n'"smoke test: 360 s"$'\n'* ]]
  [[ "${output}" != *"near the 420 s limit"* ]]

  rm -f "${fake}/late"
  FAKE_LATE=361 run scripts/smoke-test.sh
  [[ "${output}" == *$'\n'"smoke test: 361 s"$'\n'"smoke test: near the 420 s limit"$'\n'* ]]
}

# Covers: desktop Q5
@test "a failed run prints its totals before the logs and the verdict" {
  fake_clock
  grep -v 'mount /system/boot' "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  FAKE_LATE=361 run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"  FAIL  "*"(expected: init: mount /system/boot vfat ro)"* ]]
  [[ "${output}" == *$'\n'"boot direct: 361 s"$'\n'* ]]
  [[ "${output}" == *"smoke test: near the 420 s limit"$'\n'"--- UEFI serial output ---"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

# Covers: desktop R55, R70
@test "files browse waits between the two clicks of its double click, since a press within 25 ms of a release is a bounce to the input library" {
  # A sleep that logs what it was asked for, then sleeps.
  printf '#!/bin/sh\necho "$*" >>"${FAKE_DIR}/sleeps"\nexec %s "$@"\n' \
    "$(command -v sleep)" >"${work}/bin/sleep"
  chmod +x "${work}/bin/sleep"
  run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  # The double click is the last run of four left button commands with nothing
  # between them (a press, a release, a press, a release): the seconds between
  # its first release and its second press, from the fake's time stamps.
  local gap
  gap="$(awk '
    /"type":"btn".*"button":"left"/ {
      run = run (/"down":true/ ? "D" : "U")
      at[length(run)] = $1
      if (run == "DUDU") { found = at[3] - at[2] }
      if (length(run) == 4) { run = "" }
      next
    }
    { run = "" }
    END { if (found != "") { print found } }' "${fake}/qmp2.log")"
  [[ -n "${gap}" ]]
  # The script sleeps 30 ms, over libinput's 25 ms bounce timeout: checked
  # from the sleep's own argument, not from the clock.
  grep -qx '0.030' "${fake}/sleeps"
  # The fake stamps each line as it reads it, so the stamps are loose: without
  # the sleep the gap is about 14 ms, so 20 ms only shows some wait happened.
  awk -v g="${gap}" 'BEGIN { exit !(g >= 0.02) }' || {
    printf 'the second click came %s s after the first was released\n' "${gap}" >&2
    return 1
  }
}

# Covers: smoke-until R1
@test "an empty stop point runs all three boots" {
  SMOKE_UNTIL='' run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <"${fake}/invocations" | tr -d ' ')" -eq 3 ]]
}

# Covers: smoke-until R2
@test "a stop point naming a boot runs that boot alone" {
  SMOKE_UNTIL=direct run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "$(cut -d ' ' -f 1 "${fake}/invocations")" == direct ]]
  [[ "${output}" == *"=== smoke test: direct boot ==="* ]]
  [[ "${output}" != *"UEFI boot"* ]]
  [[ "${output}" == *"  PASS  QEMU exits on its own"* ]]
  [[ "${output}" == *"all checks passed" ]]
}

# Covers: smoke-until R3
@test "a stop point at a UEFI row runs up to that row, then the log checks" {
  SMOKE_UNTIL='uefi:runs as uid 0' run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <"${fake}/invocations" | tr -d ' ')" -eq 1 ]]
  [[ "${output}" == *"  PASS  bash 5.3 unpatched"* ]]
  [[ "${output}" == *"  PASS  runs as uid 0"* ]]
  [[ "${output}" != *"environment"* ]]
  [[ "${output}" != *"powers off"* ]]
  [[ "${output}" == *"  PASS  kernel booted"* ]]
  [[ "${output}" == *"all checks passed" ]]
}

# Covers: smoke-until R3
@test "a stop point at a scale-2 row runs only the scale-2 boot, up to that row" {
  SMOKE_UNTIL='scale2:desktop shown' run scripts/smoke-test.sh

  [[ "$(wc -l <"${fake}/invocations" | tr -d ' ')" -eq 1 ]]
  grep -q 'xres=2560' "${fake}/invocations"
  [[ "${output}" == *"  PASS  desktop shown"* ]]
  [[ "${output}" != *"dock launch"* ]]
  [[ "${output}" != *"bash 5.3 unpatched"* ]]
}

# Covers: smoke-until R4
@test "a stop point at a direct row reports the rows up to it and no more" {
  SMOKE_UNTIL='direct:library listing' run scripts/smoke-test.sh

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"  PASS  no boot loader entry"* ]]
  [[ "${output}" == *"  PASS  library listing"* ]]
  [[ "${output}" != *"banner"* ]]
  [[ "${output}" != *"no shell"* ]]
  [[ "${output}" != *"QEMU exits on its own"* ]]
}

# Covers: smoke-until R5
@test "a part run that fails prints the logs of the boots that ran only" {
  grep -v 'mount /system/boot' "${fake}/uefi.log" >"${fake}/uefi.new"
  mv "${fake}/uefi.new" "${fake}/uefi.log"

  SMOKE_UNTIL='uefi:runs as uid 0' run scripts/smoke-test.sh

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"--- UEFI serial output ---"* ]]
  [[ "${output}" != *"--- scale 2 serial output ---"* ]]
  [[ "${output}" != *"--- direct serial output ---"* ]]
  [[ "${output}" == *"SMOKE TEST FAILED" ]]
}

# Covers: smoke-until R6
@test "a stop point that names no boot or no row of its boot fails at once" {
  local point
  for point in nothing 'uefi:no such row' 'direct:worker identities' \
    'scale2:runs as uid 0'; do
    SMOKE_UNTIL="${point}" run scripts/smoke-test.sh
    [[ "${status}" -eq 2 ]]
    [[ "${output}" == *"SMOKE_UNTIL"*"${point#*:}"* ]]
  done
  [[ ! -e "${fake}/invocations" ]]
}
