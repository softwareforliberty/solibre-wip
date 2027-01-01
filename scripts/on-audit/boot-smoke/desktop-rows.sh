# shellcheck shell=bash
# shellcheck disable=SC2034,SC2154 # boot-smoke-test-qemu.sh uses what it sets.
# shellcheck disable=SC2016 # The guest expands the variables of the lines it sends.
#
# The smoke test's desktop rows (desktop R70): the desktop's identity, the
# built-in user's folders and, in the second boot, what the dock, the menu bar
# and the shortcuts do to the apps. Source it after display-screendumps.sh and
# window-steps.sh: it uses step_line, the window record's functions and the
# references there.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh.
#
# Guides: languages/BASH

# R4, R11, R70: the desktop runs as `desktop`: uid and gid 105, no groups, no
# capabilities and no new privileges.
step_desktop_identity() {
  local line="${PIDOF}; p=\$(pidof_ desktop); echo \"desktop \$p\";"
  line+=' grep -E "^(Uid|Gid|Groups|CapEff|NoNewPrivs):" /virtual/processes/$p/status'
  step_line "${line}" || return 1
  grep -qE '^desktop [0-9]+$' <<<"${SESSION_OUT}" \
    && grep -q '^Uid:.105.105.105.105$' <<<"${SESSION_OUT}" \
    && grep -q '^Gid:.105.105.105.105$' <<<"${SESSION_OUT}" \
    && grep -qE '^Groups:[[:space:]]*$' <<<"${SESSION_OUT}" \
    && grep -q '^CapEff:.0*$' <<<"${SESSION_OUT}" \
    && grep -q '^NoNewPrivs:.1$' <<<"${SESSION_OUT}"
}

# R3, R70: the built-in user's seven folders, owned by `app` (102), mode 0700.
step_user_folders() {
  local line='for d in "" /desktop /documents /downloads /music /pictures /videos; do'
  line+=' stat -c "folder %u %g %a /users/user$d" /users/user$d; done'
  step_line "${line}" || return 1
  [[ "$(grep -cE '^folder 102 102 700 /users/user' <<<"${SESSION_OUT}")" -eq 7 ]]
}

# The seconds boot 2's desktop rows wait: `desktop shown`, a launch row (a
# row marked `launch` fails past 20 seconds, though its wait is 30), and each
# other row.
readonly DESKTOP_SHOWN_SECONDS="${DESKTOP_SHOWN_SECONDS:-30}"
readonly DESKTOP_LAUNCH_SECONDS="${DESKTOP_LAUNCH_SECONDS:-30}"
readonly DESKTOP_ROW_SECONDS="${DESKTOP_ROW_SECONDS:-5}"
# The seconds `hung quit` waits for the demo's window to be marked, and the
# region of the screen `frozen-menu` compares: the bar and the menu below it,
# in pixels at scale 2.
readonly DESKTOP_MARK_SECONDS="${DESKTOP_MARK_SECONDS:-20}"
readonly DESKTOP_MENU_REGION="${DESKTOP_MENU_REGION:-0,0,800,280}"
# The pixels from the left of a title or an item that a click lands at, so
# that it hits the app's title and its first menu's items whatever their
# width: Files' boxes are the demo's from their left edge.
readonly DESKTOP_CLICK_INSET=24
# The seconds between the release of a double click's first click and the press
# of its second: libinput takes a press within 25 ms of a release for a switch
# bounce and drops it (libinput 1.32.0), so the gap is 30 ms, 5 ms over that
# timeout, and the press, its commands and the guest's polling add to it (R55).
readonly DOUBLE_CLICK_GAP="${DOUBLE_CLICK_GAP:-0.030}"
# The place of Files' window, which `files browse` reads once.
FILES_X=0
FILES_Y=0
# The document the editor rows open and what they leave in it, as `od -tx1`
# prints the bytes: `Hello`, `second line` and `!?`, a line feed after each but
# the last.
readonly NOTES_PATH='/users/user/downloads/notes.txt'
# The document the sheet rows open, and what they leave in it, as `od -tx1`
# prints the bytes: `5` CR LF, `4` CR LF and `=SUM(A1:A2)` CR LF.
readonly SUMS_PATH='/users/user/downloads/sums.csv'
readonly SUMS_SAVED='35 0d 0a 34 0d 0a 3d 53 55 4d 28 41 31 3a 41 32 29 0d 0a'
readonly NOTES_SAVED='48 65 6c 6c 6f 0a 73 65 63 6f 6e 64 20 6c 69 6e 65 0a 21 3f'

#######################################
# Read the apps record into APPS, one line a running app.
# Globals:
#   APPS
#   DISPLAY_RUNTIME
#   SESSION_OUT
# Returns:
#   1 when the line sent timed out, which a wait counts as not yet.
#######################################
smoke::apps() {
  step_line "cat ${DISPLAY_RUNTIME}/core/apps; echo apps-end" || return 1
  APPS="$(tr '\r' '\n' <<<"${SESSION_OUT}" \
    | grep -oE 'org\.[a-z.-]+ [0-9]+ (starting|running|not-responding) [01] [0-9]+$' \
    || true)"
}

#######################################
# The seconds left until the deadline, at least 1.
# Arguments:
#   A deadline, in SECONDS.
#######################################
smoke::left() {
  local left=$(($1 - SECONDS))
  echo $((left > 1 ? left : 1))
}

#######################################
# Send one guest line that reads the apps record every 0.25 s until a line
# matches the pattern (or, with `absent`, none does) or the seconds run out,
# then prints the record (smoke-speed R13), and read it into APPS.
# Globals:
#   APPS
#   DISPLAY_RUNTIME
#   SESSION_OUT
# Arguments:
#   An extended regular expression, the seconds, and present or absent.
# Returns:
#   1 when the line sent timed out.
#######################################
smoke::apps_loop() {
  local stop='[ -n "$hit" ]'
  [[ "$3" == present ]] || stop='[ -z "$hit" ]'
  local line="re='$1'; f=${DISPLAY_RUNTIME}/core/apps;"
  line+=" for t in \$(seq 1 $(($2 * 4))); do hit=;"
  line+=' while read -r l; do [[ $l =~ $re ]] && hit=1; done <$f;'
  line+=" ${stop} && break; sleep 0.25; done; cat \$f; echo apps-end"
  step_line "${line}" "$(($2 + 5))" || return 1
  APPS="$(tr '\r' '\n' <<<"${SESSION_OUT}" \
    | grep -oE 'org\.[a-z.-]+ [0-9]+ (starting|running|not-responding) [01] [0-9]+$' \
    || true)"
}

#######################################
# Succeed when a line of the apps record matches, waiting up to the seconds in
# one guest loop (R13).
# Arguments:
#   An extended regular expression and the seconds.
#######################################
smoke::await_apps() {
  smoke::apps_loop "$1" "$2" present && grep -qE "$1" <<<"${APPS}"
}

#######################################
# Succeed when no line of the apps record matches, waiting up to the seconds in
# one guest loop (R13).
# Arguments:
#   An extended regular expression and the seconds.
#######################################
smoke::await_no_apps() {
  smoke::apps_loop "$1" "$2" absent && ! grep -qE "$1" <<<"${APPS}"
}

#######################################
# Print "x y w h" of a named box of the desktop, in the pixels of the boot's
# screen: desktop-boxes.txt holds each at scale 2, which boot 2 is, and boot
# 1's screen of the same units is half of it.
# Arguments:
#   The box's name.
#######################################
smoke::desktop_box() {
  awk -v name="$1" -v factor="${SMOKE_FACTOR}" '$1 == name {
      print int($2 * factor / 2), int($3 * factor / 2),
        int($4 * factor / 2), int($5 * factor / 2)
      found = 1 }
    END { exit !found }' "${SMOKE_REFERENCES}/desktop-boxes.txt"
}

#######################################
# Print "x y" at the middle of a named box of the desktop, or, with an inset,
# that many pixels in from its left edge and at its middle height.
# Arguments:
#   The box's name and optionally the inset.
#######################################
smoke::desktop_middle() {
  local x y w h
  read -r x y w h < <(smoke::desktop_box "$1") || return 1
  if (($# > 1)); then
    echo "$((x + $2)) $((y + h / 2))"
  else
    echo "$((x + w / 2)) $((y + h / 2))"
  fi
}

#######################################
# Click a named box of the desktop, at its middle or with an inset.
# Arguments:
#   The box's name and optionally the inset.
#######################################
smoke::click_desktop() {
  local x y
  read -r x y < <(smoke::desktop_middle "$@") || return 1
  smoke::click_at "${x}" "${y}"
}

#######################################
# Send a key while Super is held, as QMP's `send-key` does (desktop R70).
# Arguments:
#   The key's qcode.
#######################################
smoke::super() {
  local meta='{"type":"qcode","data":"meta_l"}'
  local key="{\"type\":\"qcode\",\"data\":\"$1\"}"
  qmp::send "{\"type\":\"key\",\"data\":{\"down\":true,\"key\":${meta}}},{\"type\":\"key\",\"data\":{\"down\":true,\"key\":${key}}},{\"type\":\"key\",\"data\":{\"down\":false,\"key\":${key}}},{\"type\":\"key\",\"data\":{\"down\":false,\"key\":${meta}}}"
}

#######################################
# Press and release a key while Super and Shift are held.
# Arguments:
#   The key's QMP name.
#######################################
smoke::super_shift() {
  local meta='{"type":"qcode","data":"meta_l"}'
  local shift='{"type":"qcode","data":"shift"}'
  local key="{\"type\":\"qcode\",\"data\":\"$1\"}"
  local down='"type":"key","data":{"down":true,"key":'
  local up='"type":"key","data":{"down":false,"key":'
  qmp::send "{${down}${meta}}},{${down}${shift}}},{${down}${key}}},{${up}${key}}},{${up}${shift}}},{${up}${meta}}}"
}

#######################################
# Succeed when the screen matches the reference within the seconds, leaving
# out the demo's progress bar when its window shows the Controls page, which
# animates.
# Arguments:
#   The reference's name, the seconds, then the comparison's options.
#######################################
smoke::desktop_matches() {
  local name="$1" seconds="$2" x y w h MODIFIED_BOX=""
  local -a ignore=()
  shift 2
  smoke::windows || return 1
  if [[ -n "$(smoke::wfield "Toolkit Demo" 3)" && "${DEMO_PAGE}" == controls ]] \
    && read -r x y w h < <(smoke::demo_box controls-progress); then
    ignore=(--ignore "${x},${y},${w},${h}")
  fi
  while read -r x y; do
    smoke::files_modified "${x}" "${y}" && ignore+=(--ignore "${MODIFIED_BOX}")
  done < <(smoke::files_windows)
  smoke::screen_matches "${name}" "${seconds}" "${ignore[@]}" "$@"
}

#######################################
# Print "x y", the place of each Files window of the record read last: a window
# titled Home, Documents, Downloads or Trash.
# Globals:
#   WINDOWS
#   WINDOW_COLUMNS
#######################################
smoke::files_windows() {
  awk -v n="${WINDOW_COLUMNS}" '{
      name = $0
      for (i = 1; i <= n; i++) sub(/^[^ ]+ /, "", name)
      if (name ~ /^(Home|Documents|Downloads|Trash)$/) print $3, $4
    }' <<<"${WINDOWS}"
}

#######################################
# Set MODIFIED_BOX to the Modified column of a Files window at a place, in
# screen pixels: its dates change from one boot to the next, so no comparison
# looks at them.
# Globals:
#   MODIFIED_BOX
# Arguments:
#   The window's x and y.
#######################################
smoke::files_modified() {
  local bx by bw bh
  read -r bx by bw bh < <(awk '$1 == "modified" { print $2, $3, $4, $5 }' \
    "${SMOKE_REFERENCES}/files-boxes.txt") || return 1
  [[ -n "${bx:-}" ]] || return 1
  MODIFIED_BOX="$(($1 + bx)),$(($2 + by)),${bw},${bh}"
}

#######################################
# Succeed when a window of the title is in the record, waiting up to the
# seconds.
# Arguments:
#   The title and the seconds.
#######################################
smoke::await_title() {
  local deadline=$((SECONDS + $2))
  while :; do
    if smoke::windows && smoke::titles | grep -qxF "$1"; then
      return 0
    fi
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Write the document the editor rows open, before boot 2's rows: notes.txt in
# the built-in user's downloads, owned by `app` (102), mode 0600, holding
# `Hello` and `second line`, each ending in a line feed (text-editor Smoke
# test).
#######################################
smoke::write_notes() {
  local line="printf 'Hello\\nsecond line\\n' >${NOTES_PATH}"
  line+=" && chown 102:102 ${NOTES_PATH} && chmod 600 ${NOTES_PATH}"
  line+=' && echo notes-written'
  step_line "${line}" && step_has_line notes-written
}

#######################################
# Write the document the sheet rows open, before boot 2's rows: sums.csv in the
# built-in user's downloads, owned by `app` (102), mode 0600, holding `1`, `2`
# and `=SUM(A1:A2)`, each ended by CR LF (spreadsheet Smoke test).
#######################################
smoke::write_sums() {
  local line="printf '1\\r\\n2\\r\\n=SUM(A1:A2)\\r\\n' >${SUMS_PATH}"
  line+=" && chown 102:102 ${SUMS_PATH} && chmod 600 ${SUMS_PATH}"
  line+=' && echo sums-written'
  step_line "${line}" && step_has_line sums-written
}

# R2, R70: `desktop shown` is the bar `Solibre` and the three tiles bare within
# 30 seconds, with no app running. The documents of the editor and sheet rows
# are written first.
step_desktop_shown() {
  smoke::write_notes || return 1
  smoke::write_sums || return 1
  smoke::screen_matches desktop-shown "${DESKTOP_SHOWN_SECONDS}" \
    && smoke::apps && [[ -z "${APPS}" ]]
}

# The stored variant's file in the guest (system-settings Stored variant): the
# display's config, in the edition's settings, at schema version 1.
readonly VARIANT_FILE='/library/settings/editions/dev/org.solibre.display/1/variant.kdl'
# The seconds each of boot 2's settings rows waits for its screen and for the
# stored variant's file, and the seconds a stopped System Settings is left
# before the screen is read (system-settings Smoke test).
readonly SETTINGS_ROW_SECONDS="${SETTINGS_ROW_SECONDS:-5}"
readonly SETTINGS_HUNG_WAIT="${SETTINGS_HUNG_WAIT:-2}"

#######################################
# Click System Settings' tile and wait for it to be running and focused with
# its one window.
# Globals:
#   SETTINGS_START_SECONDS
#   SETTINGS_TITLE
#######################################
smoke::open_settings() {
  local deadline=$((SECONDS + SETTINGS_START_SECONDS))
  smoke::click_desktop tile-system-settings || return 1
  smoke::await_apps '^org\.solibre\.system-settings [0-9]+ running 1 1$' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_title "${SETTINGS_TITLE}" "$(smoke::left "${deadline}")"
}

#######################################
# Quit System Settings with Super+Q, its window focused: within 5 seconds its
# window is gone, it has left the apps record and the kernel log has no line of
# its own failing (as `editor quit` checks Text Editor).
# Globals:
#   DESKTOP_ROW_SECONDS
#   SETTINGS_TITLE
#######################################
smoke::quit_settings() {
  local deadline
  smoke::super q || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_no_apps '^org\.solibre\.system-settings ' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_state "${SETTINGS_TITLE}" gone "$(smoke::left "${deadline}")" \
    && smoke::no_failure_line system-settings
}

#######################################
# Succeed when the stored variant's file holds the variant, waiting up to the
# seconds.
# Arguments:
#   The variant (light or dark) and the seconds.
#######################################
smoke::await_variant() {
  local deadline=$((SECONDS + $2))
  while :; do
    step_line "cat ${VARIANT_FILE}; echo variant-end" || return 1
    if tr '\r' '\n' <<<"${SESSION_OUT}" \
      | grep -qE "^[[:space:]]*variant \"$1\""; then
      return 0
    fi
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

# R17, R38, R70: a click on the demo's tile starts it, and it is the focused
# app with one window and its tile green, within 30 seconds.
step_dock_launch() {
  local deadline
  smoke::click_desktop tile-demo || return 1
  deadline=$((SECONDS + DESKTOP_LAUNCH_SECONDS))
  smoke::await_apps '^org\.solibre\.demo [0-9]+ running 1 1$' \
    "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches dock-launched "$(smoke::left "${deadline}")"
}

# R17, R70: after the demo was killed, a click on its tile starts it again, its
# window shown and its tile green; the window is in its initial state.
step_demo_relaunch() {
  local deadline
  smoke::click_desktop tile-demo || return 1
  deadline=$((SECONDS + DESKTOP_LAUNCH_SECONDS))
  DEMO_SET=""
  DEMO_PAGE=text
  smoke::await_apps '^org\.solibre\.demo [0-9]+ running 1 1$' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_title "Toolkit Demo" "$(smoke::left "${deadline}")"
}

# R18, R58, R70: the demo's close button takes its window and not the app,
# which stays focused with no window, its tile green and the bar its name.
step_demo_stays_open() {
  local deadline
  smoke::click_window "Toolkit Demo" close || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_state "Toolkit Demo" gone "$(smoke::left "${deadline}")" \
    && smoke::await_apps '^org\.solibre\.demo [0-9]+ running 1 0$' \
      "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches demo-no-windows "$(smoke::left "${deadline}")"
}

# R17, R58, R70: a click on the demo's tile opens its window again.
step_demo_reopen() {
  local deadline
  smoke::click_desktop tile-demo || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_state "Toolkit Demo" ok "$(smoke::left "${deadline}")"
}

# R17, R52, R53, R70: Files starts from its tile, with its home folder shown,
# Files' tile green and the demo's blue, within 30 seconds.
step_files_launch() {
  local deadline
  smoke::click_desktop tile-files || return 1
  deadline=$((SECONDS + DESKTOP_LAUNCH_SECONDS))
  smoke::await_apps '^org\.solibre\.files [0-9]+ running 1 1$' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_apps '^org\.solibre\.demo [0-9]+ running 0 1$' \
      "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches files-home "$(smoke::left "${deadline}")"
}

#######################################
# Read the place of Files' window, which is titled Home or Documents.
# Globals:
#   FILES_X
#   FILES_Y
#######################################
smoke::files_origin() {
  local title
  smoke::windows || return 1
  for title in Home Documents; do
    FILES_X="$(smoke::wfield "${title}" 3)"
    FILES_Y="$(smoke::wfield "${title}" 4)"
    [[ -z "${FILES_X}" || -z "${FILES_Y}" ]] || return 0
  done
  return 1
}

#######################################
# Print "x y" at the middle of a named box of Files' window.
# Arguments:
#   The box's name, from files-boxes.txt in pixels from the window's corner.
#######################################
smoke::files_middle() {
  local x y w h
  read -r x y w h < <(awk -v name="$1" '$1 == name { print $2, $3, $4, $5; found = 1 }
    END { exit !found }' "${SMOKE_REFERENCES}/files-boxes.txt") || return 1
  echo "$((FILES_X + x + w / 2)) $((FILES_Y + y + h / 2))"
}

#######################################
# Click the middle of a named box of Files' window, twice in a row when a
# second argument says `double`. The display worker counts the two clicks from
# the times of the input events, so a double click opens a folder however busy
# Files is restyling the row between them (R73); the native case that a second
# click handled late still opens it is
# TestASecondClickHandledLateButPressedInTimeOpensTheFolder in
# test_files_window.cc.
# Arguments:
#   The box's name and optionally `double`.
#######################################
smoke::click_files() {
  local x y
  read -r x y < <(smoke::files_middle "$1") || return 1
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true && qmp::button false || return 1
  [[ "${2:-}" != double ]] || {
    sleep "${DOUBLE_CLICK_GAP}"
    qmp::button true && qmp::button false
  }
}

# R54, R55, R70: a double click on the `documents` row; a click on `‹`; a click
# on `Documents` in the sidebar; a click on `‹`. Each shows its folder within 5
# seconds: titled `Documents` with one header row and `This folder is empty`
# once, then `Home` with one header row.
step_files_browse() {
  smoke::files_origin || return 1
  smoke::browse_step row-documents files-documents double \
    && smoke::browse_step back files-home \
    && smoke::browse_step sidebar-documents files-documents \
    && smoke::browse_step back files-home
}

#######################################
# Click a box of Files' window and succeed when the screen matches the
# reference within 5 seconds.
# Arguments:
#   The box's name, the reference, and optionally `double`.
#######################################
smoke::browse_step() {
  local deadline
  smoke::click_files "$1" "${3:-}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches "$2" "$(smoke::left "${deadline}")"
}

# R35, R3, R4, R7: Super+Shift+N makes a folder with its name in a field,
# Super+A selects the name, `smoke` and Return replace it, Super+Backspace
# moves it to the Trash, and a click on the sidebar's Trash shows it there, the
# screen matching `files-trash` within 5 seconds; a click on `‹` goes back to
# Home.
step_files_trash() {
  local deadline
  smoke::files_origin || return 1
  smoke::super_shift n || return 1
  sleep "${MOVE_SETTLE}"
  smoke::super a || return 1
  qmp::key s && qmp::key m && qmp::key o && qmp::key k && qmp::key e \
    && qmp::key ret || return 1
  sleep "${MOVE_SETTLE}"
  smoke::super backspace || return 1
  sleep "${MOVE_SETTLE}"
  smoke::browse_step sidebar-trash files-trash || return 1
  smoke::click_files back || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_title Home "$(smoke::left "${deadline}")"
}

#######################################
# Go to a folder by its path: Super+Shift+G opens the field filled with the
# shown folder, Super+A selects it, the path is typed with the keys, and Return
# goes; then the window is titled with the folder's name within 5 seconds and
# its app settles.
# Globals:
#   DESKTOP_ROW_SECONDS
# Arguments:
#   An absolute path of letters and slashes, and the title it gives.
# Returns:
#   0 when the window got the title and settled, 1 otherwise.
#######################################
smoke::go_to_folder() {
  local path="$1" title="$2" deadline index key
  smoke::super_shift g || return 1
  sleep "${MOVE_SETTLE}"
  smoke::super a || return 1
  for ((index = 0; index < ${#path}; index++)); do
    key="${path:index:1}"
    [[ "${key}" != "/" ]] || key=slash
    qmp::key "${key}" || return 1
  done
  qmp::key ret || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  if ! smoke::await_title "${title}" "$(smoke::left "${deadline}")"; then
    printf '%s: no window titled %s within %s s; titles: %s\n' \
      "$(smoke::step_name)" "${title}" "${DESKTOP_ROW_SECONDS}" \
      "$(smoke::titles | tr '\n' ',')" >&2
    return 1
  fi
  smoke::settle "${title}" input >/dev/null
}

# R22, R1, R14: Go to Folder shows `/system/current` and `/virtual/devices`,
# each titled with its name within 5 seconds and settled, with no screen
# matched; Super+Left twice goes back to Home.
step_files_go_to() {
  local deadline
  smoke::go_to_folder /system/current current || return 1
  smoke::go_to_folder /virtual/devices devices || return 1
  smoke::super left || return 1
  smoke::super left || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_title Home "$(smoke::left "${deadline}")"
}

# R53, R29, R70: Super+N opens a second Files window, over the first.
step_files_new_window() {
  local deadline
  smoke::super n || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_apps '^org\.solibre\.files [0-9]+ running 1 2$' \
    "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches files-two "$(smoke::left "${deadline}")"
}

# R15, R70: a click in the demo's content, clear of its controls, focuses it
# and its app: its tile is green, Files' blue and the bar says its name.
step_focus_by_window() {
  local deadline x y
  smoke::windows || return 1
  read -r x y < <(smoke::wpoint "Toolkit Demo" blank) || return 1
  smoke::click_at "${x}" "${y}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches focus-demo "$(smoke::left "${deadline}")"
}

#######################################
# Open an About through the bar and close it: a click on the bar's title, the
# menu shown, a click on its first item, the About window shown, a click on its
# close button, the window gone, each within 5 seconds.
# Arguments:
#   The title's box, the item's box, the About window's title, and the
#   references of the menu and of the window.
#######################################
smoke::about() {
  local deadline
  smoke::click_desktop "$1" "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches "$4" "$(smoke::left "${deadline}")" || return 1
  smoke::click_desktop "$2" "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches "$5" "$(smoke::left "${deadline}")" || return 1
  # The record follows the screen by up to a second.
  smoke::await_title "$3" "$(smoke::left "${deadline}")" || return 1
  smoke::click_window "$3" close || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_state "$3" gone "$(smoke::left "${deadline}")"
}

# R24, R39, R70: Solibre's menu opens, About Solibre shows its window, and its
# close button takes the window away.
step_system_about() {
  smoke::about title-solibre item-about-solibre "About Solibre" system-menu \
    about-solibre
}

# R25, R39, R70: the same through the focused app's menu, the demo's, whose
# first item is where Files' is.
step_app_about() {
  smoke::about title-files item-about-files "About Toolkit Demo" app-menu \
    about-demo
}

# R62, R65, toolkit-showcase R44: a click on the demo's `Windows and dialogs`
# row shows that page.
step_demo_parts() {
  local deadline
  smoke::demo_page windows || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches demo-parts "$(smoke::left "${deadline}")"
}

# R12, R65: `Show Dialog` opens a dialog, and a click on the sidebar's
# `Windows and dialogs` row leaves it above the demo's window.
step_dialog_above() {
  local deadline
  smoke::click_demo_box windows-show-dialog || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_title "Delete Sample" "$(smoke::left "${deadline}")" || return 1
  smoke::click_demo_box row-windows || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches dialog-above "$(smoke::left "${deadline}")"
}

# R11, R12, R65: a click on the dialog's title bar gives it the keyboard (the
# click on the owner's sidebar left it with the owner, R12), then Escape closes
# it; `Show Inspector` opens a panel window, which shows while the demo is
# focused, goes from the screen when Files is focused and shows again with the
# demo.
step_panel_hides() {
  local deadline
  smoke::click_window "Delete Sample" title || return 1
  qmp::key esc || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_state "Delete Sample" gone "$(smoke::left "${deadline}")" \
    || return 1
  smoke::click_demo_box windows-show-inspector || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_title Inspector "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches panel-shown "$(smoke::left "${deadline}")" \
    || return 1
  smoke::click_desktop tile-files || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches panel-hidden "$(smoke::left "${deadline}")" \
    || return 1
  smoke::click_desktop tile-demo || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches panel-shown-again "$(smoke::left "${deadline}")"
}

# R57, R65: Escape on the Inspector closes it, so the demo runs with its one
# window as the rows after this one expect; a click on `Count`, then Super+Z,
# undoes it: the count label reads as before.
step_demo_undo() {
  local deadline x y
  smoke::click_window Inspector title || return 1
  qmp::key esc || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_state Inspector gone "$(smoke::left "${deadline}")" || return 1
  smoke::demo_page behavior || return 1
  smoke::windows || return 1
  read -r x y < <(smoke::demo_middle behavior-count) || return 1
  smoke::click_at "${x}" "${y}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches demo-counted "$(smoke::left "${deadline}")" || return 1
  smoke::super z || return 1
  smoke::desktop_matches demo-undone "$(smoke::left "${deadline}")"
}

#######################################
# Click the first item of the menu a bar title opens: at the title's inset and
# the height of the first item, which every menu keeps (a menu's first item
# is where `item-new-window` is).
# Arguments:
#   The title's box name.
#######################################
smoke::click_first_item() {
  local x y item_y item_h
  read -r x y _ _ < <(smoke::desktop_box "$1") || return 1
  read -r _ item_y _ item_h < <(smoke::desktop_box item-new-window) \
    || return 1
  smoke::click_at $((x + DESKTOP_CLICK_INSET)) $((item_y + item_h / 2))
}

#######################################
# Open a bar title's menu and succeed when the screen matches the reference
# within 5 seconds.
# Arguments:
#   The title's box name and the reference's name.
#######################################
smoke::view_menu_shown() {
  local deadline
  smoke::click_desktop "$1" "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches "$2" "$(smoke::left "${deadline}")"
}

# toolkit-polish R46, R51, Q2: the demo's View menu shows its checked item's
# mark and the gutter its plain item keeps; a click on `Check Mark` unchecks
# it, so the menu opened again shows the gutter with no mark there; a click on
# the title closes it.
step_demo_view_menu() {
  local deadline
  smoke::view_menu_shown title-view-demo demo-view-menu || return 1
  smoke::click_first_item title-view-demo || return 1
  smoke::view_menu_shown title-view-demo demo-view-unchecked || return 1
  smoke::click_desktop title-view-demo "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches demo-view-closed "$(smoke::left "${deadline}")"
}

# toolkit-polish R43, R46, Q2: Text Editor's View menu shows `Status Bar`
# checked; a click on it hides the window's bar, and a second click shows it
# again, within 5 seconds each.
step_editor_status_bar() {
  local deadline
  smoke::view_menu_shown title-view-editor editor-view-menu || return 1
  smoke::click_first_item title-view-editor || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches editor-bar-hidden "$(smoke::left "${deadline}")" \
    || return 1
  smoke::view_menu_shown title-view-editor editor-view-menu-hidden \
    || return 1
  smoke::click_first_item title-view-editor || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches editor-bar-shown "$(smoke::left "${deadline}")"
}

#######################################
# Read the place of the topmost window of Files: the last in the record, which
# lists windows from the bottom to the top, titled Home, Documents or
# Downloads.
# Globals:
#   FILES_X
#   FILES_Y
#   WINDOWS
#######################################
smoke::files_origin_top() {
  local place
  smoke::windows || return 1
  place="$(awk -v n="${WINDOW_COLUMNS}" '{
      name = $0
      for (i = 1; i <= n; i++) sub(/^[^ ]+ /, "", name)
      if (name ~ /^(Home|Documents|Downloads)$/) last = $3 " " $4
    }
    END { if (last == "") exit 1; print last }' <<<"${WINDOWS}")" || return 1
  read -r FILES_X FILES_Y <<<"${place}"
}

#######################################
# Open a document of the user's downloads from Files: Files' tile focuses
# Files, a click on its sidebar `Downloads` and a double click on the
# document's row open it in the app, which runs with that one window, and the
# screen matches the reference, within 30 seconds.
# Arguments:
#   The row's box, the pattern of the app's line in the apps record, and the
#   reference.
#######################################
smoke::open_from_files() {
  local deadline
  smoke::click_desktop tile-files || return 1
  smoke::await_apps '^org\.solibre\.files [0-9]+ running 1 2$' \
    "${DESKTOP_ROW_SECONDS}" || return 1
  smoke::files_origin_top || return 1
  smoke::click_files sidebar-downloads || return 1
  smoke::await_title Downloads "${DESKTOP_ROW_SECONDS}" || return 1
  smoke::click_files "$1" double || return 1
  deadline=$((SECONDS + DESKTOP_LAUNCH_SECONDS))
  smoke::await_apps "$2" "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches "$3" "$(smoke::left "${deadline}")"
}

# text-editor R22, R41, Smoke test: Files' tile focuses Files; a click on its
# sidebar `Downloads` and a double click on `notes.txt` open the document,
# which shows in a window titled `notes.txt` holding both lines, Text Editor
# running, focused, with that one window, within 30 seconds.
step_editor_open() {
  smoke::open_from_files row-notes \
    '^org\.solibre\.text-editor [0-9]+ running 1 1$' editor-notes
}

# text-editor R5, R9, Smoke test: Super+Down moves the caret to the end of the
# text and `!` is typed there, on a third line, and the title says ` — Edited`,
# within 5 seconds.
step_editor_typing() {
  local deadline
  smoke::super down || return 1
  smoke::shifted 1 || return 1
  smoke::input_done
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches editor-typed "$(smoke::left "${deadline}")"
}

# text-editor R11, Smoke test: a stopped Text Editor's window still takes `?`,
# which shows after the `!`, within 5 seconds, before it is continued.
step_editor_hung_typing() {
  local pid deadline status=0
  step_line "${PIDOF}; echo \"editor \$(pidof_ text-editor)\"" || return 1
  pid="$(sed -En 's/^editor ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  [[ -n "${pid}" ]] || return 1
  step_line "kill -STOP ${pid}" || return 1
  smoke::shifted slash || status=1
  smoke::input_done
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  ((status != 0)) \
    || smoke::desktop_matches editor-hung "$(smoke::left "${deadline}")" \
    || status=1
  step_line "kill -CONT ${pid}" || status=1
  return "${status}"
}

#######################################
# Succeed when the document the editor rows open holds what they saved,
# waiting up to the seconds.
# Arguments:
#   The seconds.
#######################################
smoke::await_notes_saved() {
  local deadline=$((SECONDS + $1)) bytes
  while :; do
    step_line "od -An -tx1 ${NOTES_PATH}; echo od-end" || return 1
    bytes="$(tr '\r' '\n' <<<"${SESSION_OUT}" \
      | sed -En '/^ ?[0-9a-f]{2}( [0-9a-f]{2})*$/p' | tr -s ' \n' ' ')"
    bytes="${bytes# }"
    [[ "${bytes% }" != "${NOTES_SAVED}" ]] || return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

# text-editor R24, Smoke test: Super+S writes the document, so the file holds
# `Hello`, `second line` and `!?`, and the title has no ` — Edited`, within 5
# seconds.
step_editor_save() {
  local deadline
  smoke::super s || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_notes_saved "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches editor-saved "$(smoke::left "${deadline}")"
}

# text-editor R20, Smoke test: Super+Q quits Text Editor, which has no unsaved
# edit: its window goes, it leaves the apps record and the kernel log has no
# failure line of its own, within 5 seconds.
step_editor_quit() {
  local deadline
  smoke::super q || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_no_apps '^org\.solibre\.text-editor ' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_state notes.txt gone "$(smoke::left "${deadline}")" \
    && smoke::no_failure_line text-editor
}

#######################################
# Print "x y" at the middle of a named box of Spreadsheet's window.
# Arguments:
#   The box's name, from sheet-boxes.txt in pixels from the window's corner.
#######################################
smoke::sheet_middle() {
  local x y w h left top
  read -r x y w h < <(awk -v name="$1" '$1 == name { print $2, $3, $4, $5; found = 1 }
    END { exit !found }' "${SMOKE_REFERENCES}/sheet-boxes.txt") || return 1
  smoke::windows || return 1
  left="$(smoke::wfield sums.csv 3)"
  top="$(smoke::wfield sums.csv 4)"
  [[ -n "${left}" && -n "${top}" ]] || return 1
  echo "$((left + x + w / 2)) $((top + y + h / 2))"
}

#######################################
# Click the middle of a named box of Spreadsheet's window.
# Arguments:
#   The box's name.
#######################################
smoke::click_sheet() {
  local x y
  read -r x y < <(smoke::sheet_middle "$1") || return 1
  smoke::point_at "${x}" "${y}" || return 1
  sleep "${MOVE_SETTLE}"
  qmp::button true && qmp::button false
}

#######################################
# Succeed when the document the sheet rows open holds what they saved, waiting
# up to the seconds.
# Arguments:
#   The seconds.
#######################################
smoke::await_sums_saved() {
  local deadline=$((SECONDS + $1)) bytes
  while :; do
    step_line "od -An -tx1 ${SUMS_PATH}; echo od-end" || return 1
    bytes="$(tr '\r' '\n' <<<"${SESSION_OUT}" \
      | sed -En '/^ ?[0-9a-f]{2}( [0-9a-f]{2})*$/p' | tr -s ' \n' ' ')"
    bytes="${bytes# }"
    [[ "${bytes% }" != "${SUMS_SAVED}" ]] || return 0
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

# spreadsheet R31, Smoke test: Files' tile focuses Files; a click on its
# sidebar `Downloads` and a double click on `sums.csv` open the document in
# Spreadsheet: a window titled `sums.csv` showing `3` in `A3`, Spreadsheet
# running with that one window, within 30 seconds.
step_sheet_open() {
  smoke::open_from_files row-sums \
    '^org\.solibre\.spreadsheet [0-9]+ running 1 1$' sheet-sums
}

# spreadsheet R19, R27, Smoke test: a click on `A1`, `5` and Enter: `A3` shows
# `7` and the title says ` — Edited`, within 5 seconds.
step_sheet_edit() {
  local deadline
  smoke::click_sheet A1 || return 1
  qmp::key 5 && qmp::key ret || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_title "sums.csv — Edited" "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches sheet-edited "$(smoke::left "${deadline}")"
}

# spreadsheet R49, Smoke test: a stopped Spreadsheet's window still takes `4`
# and Enter on `A2`, which Enter left selected: before it is continued the
# window shows `4` there and `A3` selected, and once it is, `A3` shows `9`,
# each within 5 seconds.
step_sheet_hung() {
  local pid status=0
  step_line "${PIDOF}; echo \"sheet \$(pidof_ spreadsheet)\"" || return 1
  pid="$(sed -En 's/^sheet ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  [[ -n "${pid}" ]] || return 1
  step_line "kill -STOP ${pid}" || return 1
  qmp::key 4 && qmp::key ret || status=1
  ((status != 0)) \
    || smoke::desktop_matches sheet-hung "${DESKTOP_ROW_SECONDS}" || status=1
  step_line "kill -CONT ${pid}" || status=1
  ((status != 0)) \
    || smoke::desktop_matches sheet-resumed "${DESKTOP_ROW_SECONDS}" || status=1
  return "${status}"
}

# spreadsheet R30, Smoke test: Super+S writes the document, so the file holds
# `5`, `4` and `=SUM(A1:A2)`, each ended by CR LF, within 5 seconds.
step_sheet_save() {
  smoke::super s || return 1
  smoke::await_sums_saved "${DESKTOP_ROW_SECONDS}"
}

# spreadsheet R25, Smoke test: Super+Q quits Spreadsheet, which has no unsaved
# edit: its window goes, it leaves the apps record and the kernel log has no
# failure line of its own, within 5 seconds.
step_sheet_quit() {
  local deadline
  smoke::super q || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_no_apps '^org\.solibre\.spreadsheet ' \
    "$(smoke::left "${deadline}")" \
    && smoke::await_state sums.csv gone "$(smoke::left "${deadline}")" \
    && smoke::no_failure_line spreadsheet
}

# R19, R29, R70: Files' tile focuses Files, and Super+Q quits it: both its
# windows go, it leaves the apps record without a failure line of its own, the
# demo is focused and Files' tile is bare, within 5 seconds.
step_files_quit() {
  local deadline
  smoke::click_desktop tile-files || return 1
  smoke::await_apps '^org\.solibre\.files [0-9]+ running 1 2$' \
    "${DESKTOP_ROW_SECONDS}" || return 1
  smoke::super q || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_no_apps '^org\.solibre\.files ' "$(smoke::left "${deadline}")" \
    && smoke::await_apps '^org\.solibre\.demo [0-9]+ running 1 1$' \
      "$(smoke::left "${deadline}")" \
    && smoke::await_no_files_windows "$(smoke::left "${deadline}")" \
    && smoke::no_failure_line files \
    && smoke::desktop_matches files-quit "$(smoke::left "${deadline}")"
}

#######################################
# Succeed when no window of Files is in the record, waiting up to the seconds.
# Arguments:
#   The seconds.
#######################################
smoke::await_no_files_windows() {
  local deadline=$((SECONDS + $1))
  while :; do
    if smoke::windows && ! smoke::titles | grep -qxE 'Home|Documents'; then
      return 0
    fi
    ((SECONDS < deadline)) || return 1
    sleep "${SMOKE_POLL}"
  done
}

#######################################
# Succeed when the kernel log holds no failure line of the program, which
# prints `<program>: <cause>` when it ends other than by its quit.
# Arguments:
#   The program's name.
#######################################
smoke::no_failure_line() {
  step_line "$(smoke::kmsg_absent "*';$1: '*")" 5 \
    && step_has_line kmsg-marked && ! grep -q '^kmsg-hit ' <<<"${SESSION_OUT}"
}

# R19, R25, R28, R70: a hung demo's menus still open, its Quit reads Force
# Quit, and picking it ends the app, which only SIGKILL can do to a stopped
# process, and removes its window, leaving no app, within 5 seconds.
step_hung_quit() {
  local deadline x y pid
  smoke::demo_page behavior || return 1
  step_line "${PIDOF}; echo \"demo \$(pidof_ demo)\"" || return 1
  pid="$(sed -En 's/^demo ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  [[ -n "${pid}" ]] || return 1
  smoke::demo_signal STOP || return 1
  # A press on Count gives the stopped app an event no one answers.
  smoke::windows || return 1
  read -r x y < <(smoke::demo_middle behavior-count) || return 1
  smoke::click_at "${x}" "${y}" || return 1
  smoke::await_state "Toolkit Demo" not-responding "${DESKTOP_MARK_SECONDS}" \
    || return 1
  smoke::click_desktop title-files "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::desktop_matches hung-menu "$(smoke::left "${deadline}")" \
    --region "${DESKTOP_MENU_REGION}" || return 1
  smoke::click_desktop item-quit-files "${DESKTOP_CLICK_INSET}" || return 1
  deadline=$((SECONDS + DESKTOP_ROW_SECONDS))
  smoke::await_no_apps '^org\.solibre\.demo ' "$(smoke::left "${deadline}")" \
    && smoke::await_state "Toolkit Demo" gone "$(smoke::left "${deadline}")" \
    && smoke::await_gone "${pid}" \
    && smoke::desktop_matches hung-quit "$(smoke::left "${deadline}")"
}

# system-settings R23, Smoke test: System Settings' tile starts it, the window
# in the light theme with the switch off, running and focused with 1 window,
# within 30 seconds.
step_settings_open() {
  local deadline=$((SECONDS + SETTINGS_START_SECONDS))
  smoke::click_desktop tile-system-settings || return 1
  smoke::await_apps '^org\.solibre\.system-settings [0-9]+ running 1 1$' \
    "$(smoke::left "${deadline}")" \
    && smoke::desktop_matches settings-light "$(smoke::left "${deadline}")"
}

# system-settings R4, R5, Smoke test: a click on the switch makes the whole
# screen dark, the switch on, within 5 seconds, and the stored variant's file
# holds `dark` within 5 seconds.
step_settings_dark() {
  smoke::click_switch || return 1
  smoke::desktop_matches settings-dark "${SETTINGS_ROW_SECONDS}" \
    && smoke::await_variant dark "${SETTINGS_ROW_SECONDS}"
}

# system-settings R11, R14, Smoke test: with System Settings stopped, a click
# on the switch changes nothing (controls-state-in-app-part-1 R19): 2 seconds
# later the screen is still dark with the switch on. Once it is continued the
# app answers, the screen is light within 5 seconds and the stored variant's
# file holds `light` within 5 seconds.
step_settings_hung() {
  local pid status=0
  step_line "${PIDOF}; echo \"settings \$(pidof_ system-settings)\"" \
    || return 1
  pid="$(sed -En 's/^settings ([0-9]+)$/\1/p' <<<"${SESSION_OUT}")"
  [[ -n "${pid}" ]] || return 1
  step_line "kill -STOP ${pid}" || return 1
  smoke::click_switch || status=1
  ((status != 0)) || sleep "${SETTINGS_HUNG_WAIT}"
  ((status != 0)) \
    || smoke::desktop_matches settings-dark "${SETTINGS_ROW_SECONDS}" \
    || status=1
  step_line "kill -CONT ${pid}" || status=1
  ((status != 0)) || {
    smoke::desktop_matches settings-light "${SETTINGS_ROW_SECONDS}" \
      && smoke::await_variant light "${SETTINGS_ROW_SECONDS}"
  } || status=1
  return "${status}"
}

# system-settings R19, Smoke test: Tab then Space reach the switch from the
# keyboard: the screen is dark with the focus ring on the switch within 5
# seconds, and the stored variant's file holds `dark` within 5 seconds.
step_settings_keyboard() {
  qmp::key tab && qmp::key spc || return 1
  smoke::desktop_matches settings-dark-focused "${SETTINGS_ROW_SECONDS}" \
    && smoke::await_variant dark "${SETTINGS_ROW_SECONDS}"
}

# system-settings R3, Smoke test: a killed core comes back, and init restarts
# it, with the stored variant: the desktop is shown dark with no window within
# 30 seconds.
step_settings_kept() {
  smoke::rest_display || return 1
  local line="${PIDOF}; old=\$(pidof_ display-core); kill -9 \$old;"
  line+=' for try in $(seq 1 10); do sleep 0.5; new=$(pidof_ display-core);'
  line+=' [ -n "$new" ] && [ "$new" != "$old" ] && break; done;'
  line+=' echo "pids $old $new"'
  step_line "${line}" 20 || return 1
  grep -qE '^pids [0-9]+ [0-9]+$' <<<"${SESSION_OUT}" || return 1
  smoke::desktop_matches desktop-dark "${DESKTOP_SHOWN_SECONDS}"
}
