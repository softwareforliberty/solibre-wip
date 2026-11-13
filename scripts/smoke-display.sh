# shellcheck shell=bash
# shellcheck disable=SC2034,SC2154 # smoke-test.sh uses what it sets; `scratch` is its.
#
# The smoke test's display framework (display-core R42, R44): screendumps
# compared with reference images in one container, and the references written
# from a steady screen. Source it after qmp-session.sh: it uses qmp::screendump
# and the caller's `scratch` (the scratch folder) and BUILD_DIR.
#
# UPDATE_REFERENCES=1 writes each reference from the run's screendump, once two
# screendumps one second apart are equal, instead of comparing.
#
# Globals it sets: SMOKE_SCREEN_W, SMOKE_SCREEN_H and SMOKE_FACTOR (the boot's
# screen, which smoke::screen sets) and smoke_container.
#
# Guides: languages/BASH
# Test: tests/scripts/smoke_display.bats

readonly SMOKE_REFERENCES="${SMOKE_REFERENCES:-tests/smoke/references}"
readonly SMOKE_IMAGE="myfoss-os-dev"
readonly SMOKE_PYTHON="/opt/solibre-python/bin/python"
# The seconds between two screendumps of a poll, and between the two of a
# steady screen (a test may make them shorter).
readonly SMOKE_POLL="${SMOKE_POLL:-0.5}"
readonly SMOKE_STEADY_SECONDS="${SMOKE_STEADY_SECONDS:-1}"
# The cursor's bounds in pixels at scale 1: from (-1, -1), 13 by 20 (the
# spec's scene table).
readonly SMOKE_CURSOR_MIN=-1
readonly SMOKE_CURSOR_W=13
readonly SMOKE_CURSOR_H=20

# The first boot's screen is 1280 x 800 at scale 1; the factor scales it.
SMOKE_SCREEN_W=1280
SMOKE_SCREEN_H=800
SMOKE_FACTOR=1
smoke_container=""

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
# Start the one container that compares screendumps, if it isn't running. It
# has the repository read-only, the scratch folder, and no network.
# Globals:
#   scratch
#   smoke_container
#######################################
smoke::start_container() {
  [[ -z "${smoke_container}" ]] || return 0
  smoke_container="solibre-smoke-$$"
  docker run -d --rm --network none --name "${smoke_container}" \
    -v "${PWD}:/os:ro" -v "${scratch}:/scratch" -w /os "${SMOKE_IMAGE}" \
    sleep 3600 >/dev/null
}

#######################################
# Remove the comparison container, if there is one.
# Globals:
#   smoke_container
#######################################
smoke::stop_container() {
  if [[ -n "${smoke_container}" ]]; then
    docker rm -f "${smoke_container}" >/dev/null 2>&1 || true
    smoke_container=""
  fi
}

#######################################
# Run the image tool in the container.
# Arguments:
#   The tool's command and arguments.
#######################################
smoke::imagecmp() {
  docker exec "${smoke_container}" "${SMOKE_PYTHON}" -m tools.imagecmp "$@"
}

#######################################
# Poll screendumps until one is a screen match for a reference image, or the
# seconds run out. On a failure, keep the last dump as build/smoke/<name>.png
# (R44). With UPDATE_REFERENCES=1, write the reference instead, unless the
# step compares only inside a region (--only): it doesn't own the reference.
# Globals:
#   BUILD_DIR
#   SMOKE_REFERENCES
#   UPDATE_REFERENCES
#   scratch
# Arguments:
#   The reference's name, the seconds, then the image tool's compare options
#   (--region x,y,w,h, --only x,y,w,h).
# Returns:
#   0 for a match, 1 when none came in time.
#######################################
smoke::screen_matches() {
  local name="$1" seconds="$2" deadline option compares_only=0
  shift 2
  for option in "$@"; do
    if [[ "${option}" == --only ]]; then
      compares_only=1
    fi
  done
  smoke::start_container
  if [[ "${UPDATE_REFERENCES:-0}" == 1 && "${compares_only}" == 0 ]]; then
    smoke::write_reference "${name}" "${seconds}"
    return
  fi
  deadline=$((SECONDS + seconds))
  while :; do
    qmp::screendump "${scratch}/dump.ppm" || return 1
    if smoke::imagecmp compare /scratch/dump.ppm \
      "/os/${SMOKE_REFERENCES}/${name}.png" "$@" >/dev/null; then
      return 0
    fi
    ((SECONDS < deadline)) || break
    sleep "${SMOKE_POLL}"
  done
  mkdir -p -- "${BUILD_DIR}/smoke"
  smoke::imagecmp encode /scratch/dump.ppm "/scratch/${name}.png" || return 1
  cp -- "${scratch}/${name}.png" "${BUILD_DIR}/smoke/${name}.png"
  return 1
}

#######################################
# Write a reference image from a screen that doesn't change between two
# screendumps, so a cursor or a blink in the middle of a change isn't kept.
# Globals:
#   SMOKE_REFERENCES
#   scratch
# Arguments:
#   The reference's name and the seconds to wait for a steady screen.
# Returns:
#   0 when the reference was written.
#######################################
smoke::write_reference() {
  local name="$1" deadline=$((SECONDS + $2))
  while ((SECONDS < deadline)); do
    qmp::screendump "${scratch}/dump.ppm" || return 1
    sleep "${SMOKE_STEADY_SECONDS}"
    qmp::screendump "${scratch}/dump2.ppm" || return 1
    if cmp -s "${scratch}/dump.ppm" "${scratch}/dump2.ppm"; then
      mkdir -p -- "${SMOKE_REFERENCES}"
      smoke::imagecmp encode /scratch/dump2.ppm "/scratch/${name}.png" \
        || return 1
      cp -- "${scratch}/${name}.png" "${SMOKE_REFERENCES}/${name}.png"
      return
    fi
  done
  return 1
}

#######################################
# Print a named box of the scene, "x y w h", in the boot's pixels. The file
# holds each box at 1280 x 800 and scale 1.
# Globals:
#   SMOKE_FACTOR
#   SMOKE_REFERENCES
# Arguments:
#   The box's name (button or field).
# Returns:
#   0 when the file has the box.
#######################################
smoke::box() {
  local box
  box="$(awk -v name="$1" -v factor="${SMOKE_FACTOR}" \
    '$1 == name { print $2 * factor, $3 * factor, $4 * factor, $5 * factor; found = 1 }
     END { exit !found }' "${SMOKE_REFERENCES}/scene-boxes.txt")" || return 1
  echo "${box}"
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
