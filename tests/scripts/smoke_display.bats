# Covers: display-core R42, R44, Q5; gate-speed R15
#
# The smoke test's display framework against a fake `docker`, which records
# each call and answers `compare` with a match from the FAKE_MATCH_AFTERth
# call on, and a fake screendump that copies the next of ${work}/dumps/<n>.ppm
# (the last one for every call after them) to the file asked for.

setup() {
  export SMOKE_POLL=0.05 SMOKE_STEADY_SECONDS=0.1
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/scratch" "${work}/build" "${work}/dumps"
  cat >"${work}/bin/docker" <<'DOCKER'
#!/usr/bin/env bash
echo "$*" >>"${FAKE_DIR}/docker.log"
case "$1" in
  run) echo fake-container-id ;;
  exec)
    # exec <name> <python> -m tools.imagecmp <command> <args>...
    case "$6" in
      compare)
        echo "$*" >>"${FAKE_DIR}/compares"
        (($(wc -l <"${FAKE_DIR}/compares") >= ${FAKE_MATCH_AFTER:-1}))
        ;;
      encode) cp -- "${7/#\/scratch/${FAKE_SCRATCH}}" "${8/#\/scratch/${FAKE_SCRATCH}}" ;;
      *) exit 2 ;;
    esac
    ;;
  rm) ;;
  *) exit 2 ;;
esac
DOCKER
  chmod +x "${work}/bin/docker"
  PATH="${work}/bin:${PATH}"
  export FAKE_DIR="${work}" FAKE_SCRATCH="${work}/scratch"
  : >"${work}/compares"
  printf 'P6\n1 1\n255\nabc' >"${work}/dumps/1.ppm"
  scratch="${work}/scratch"
  suffix="$(sh scripts/checkout-suffix.sh)"
  BUILD_DIR="${work}/build"
  SMOKE_REFERENCES="${work}/references"
  dump_count=0
  # shellcheck source=scripts/smoke-display.sh
  source scripts/smoke-display.sh
}

teardown() {
  rm -rf "${work}"
}

# A screendump that copies the next prepared dump, or the last one.
# shellcheck disable=SC2329 # The sourced script calls it.
qmp::screendump() {
  local prepared next
  prepared="$(find "${work}/dumps" -name '*.ppm' | wc -l)"
  dump_count=$((dump_count + 1))
  next=$((dump_count < prepared ? dump_count : prepared))
  cp -- "${work}/dumps/${next}.ppm" "$1"
}

@test "a screen that matches at once passes, with one container and one comparison" {
  smoke::screen_matches scene-light 5

  [[ "$(grep -c '^run ' "${work}/docker.log")" -eq 1 ]]
  grep -q '^run .*--network none' "${work}/docker.log"
  grep -q "^run .* myfoss-os-dev${suffix} sleep" "${work}/docker.log"
  # Covers: gate-speed R15
  grep -q "^run .* --name myfoss-os-smoke-display-p$$${suffix} " \
    "${work}/docker.log"
  [[ "$(wc -l <"${work}/compares")" -eq 1 ]]
  grep -q 'compare /scratch/dump.ppm /os/'"${SMOKE_REFERENCES}"'/scene-light.png' "${work}/compares"
}

# Covers: parallel-checkouts R5, R6
@test "the image is the dev image of this checkout, with its suffix" {
  [[ "${SMOKE_IMAGE}" == "myfoss-os-dev${suffix}" ]]
}

# Covers: parallel-checkouts R5, R6
@test "in a linked worktree the image carries that folder's suffix" {
  local linked_suffix
  mkdir -p "${work}/linked/scripts"
  printf 'gitdir: elsewhere\n' >"${work}/linked/.git"
  cp scripts/checkout-suffix.sh "${work}/linked/scripts/"
  linked_suffix="$(sh scripts/checkout-suffix.sh "${work}/linked")"

  run env -u SMOKE_IMAGE bash -c "cd '${work}/linked' && source '${BATS_TEST_DIRNAME}/../../scripts/smoke-display.sh' && echo \"\${SMOKE_IMAGE}\""

  [[ -n "${linked_suffix}" ]]
  [[ "${output}" == "myfoss-os-dev${linked_suffix}" ]]
}

# Covers: parallel-checkouts R6
@test "SMOKE_IMAGE in the environment is the image" {
  run env SMOKE_IMAGE=custom-image bash -c "cd '${work}' && source '${BATS_TEST_DIRNAME}/../../scripts/smoke-display.sh' && echo \"\${SMOKE_IMAGE}\""

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == custom-image ]]
}

# Covers: parallel-checkouts R6
@test "an empty SMOKE_IMAGE counts as unset" {
  run env SMOKE_IMAGE= bash -c "source '${BATS_TEST_DIRNAME}/../../scripts/smoke-display.sh' && echo \"\${SMOKE_IMAGE}\""

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "myfoss-os-dev$(sh scripts/checkout-suffix.sh)" ]]
}

# Covers: parallel-checkouts R5
@test "in a main checkout the image has no suffix" {
  mkdir -p "${work}/main/scripts" "${work}/main/.git"
  cp scripts/checkout-suffix.sh "${work}/main/scripts/"

  run env -u SMOKE_IMAGE bash -c "cd '${work}/main' && source '${BATS_TEST_DIRNAME}/../../scripts/smoke-display.sh' && echo \"\${SMOKE_IMAGE}\""

  [[ "${output}" == myfoss-os-dev ]]
}

# Covers: parallel-checkouts R6
@test "a helper that fails stops the framework from loading" {
  mkdir -p "${work}/broken/scripts"
  printf '#!/bin/sh\nexit 1\n' >"${work}/broken/scripts/checkout-suffix.sh"

  run env -u SMOKE_IMAGE bash -c "set -e; cd '${work}/broken'; source '${BATS_TEST_DIRNAME}/../../scripts/smoke-display.sh'; echo loaded"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" != *loaded* ]]
}

@test "the comparison options go to the image tool as given" {
  smoke::screen_matches cursor-moved 5 --region 1,2,3,4 --only 5,6,7,8

  grep -q 'cursor-moved.png --region 1,2,3,4 --only 5,6,7,8$' "${work}/compares"
}

@test "it polls until a screendump matches" {
  FAKE_MATCH_AFTER=3 smoke::screen_matches scene-light 5

  [[ "$(wc -l <"${work}/compares")" -eq 3 ]]
}

@test "later steps use the same container" {
  smoke::screen_matches scene-light 5
  smoke::screen_matches scene-dark 5

  [[ "$(grep -c '^run ' "${work}/docker.log")" -eq 1 ]]
  [[ "$(wc -l <"${work}/compares")" -eq 2 ]]
}

@test "stopping removes the container, once" {
  smoke::screen_matches scene-light 5

  smoke::stop_container
  smoke::stop_container

  [[ "$(grep -c '^rm ' "${work}/docker.log")" -eq 1 ]]
  grep -q '^rm -f ' "${work}/docker.log"
}

@test "a screen that never matches fails and keeps the last dump as a png" {
  printf 'P6\n1 1\n255\nxyz' >"${work}/dumps/2.ppm"

  # Two seconds, not one: the wait counts whole seconds, so a second that ends
  # during the first compare would end a wait of one before its second.
  FAKE_MATCH_AFTER=1000 run smoke::screen_matches scene-light 2

  [[ "${status}" -eq 1 ]]
  [[ "$(wc -l <"${work}/compares")" -ge 2 ]]
  [[ "$(cat "${work}/build/smoke/scene-light.png")" == $'P6\n1 1\n255\nxyz' ]]
}

@test "a passing screen leaves no kept dump" {
  smoke::screen_matches scene-light 5

  [[ ! -e "${work}/build/smoke/scene-light.png" ]]
}

@test "a screendump that fails fails the match" {
  qmp::screendump() { return 1; }

  run smoke::screen_matches scene-light 5

  [[ "${status}" -eq 1 ]]
}

@test "updating writes the reference once two dumps are equal, and compares nothing" {
  UPDATE_REFERENCES=1 smoke::screen_matches scene-light 5

  [[ "$(cat "${SMOKE_REFERENCES}/scene-light.png")" == $'P6\n1 1\n255\nabc' ]]
  [[ ! -s "${work}/compares" ]]
}

@test "updating still compares a step that compares only a region, and writes nothing" {
  UPDATE_REFERENCES=1 smoke::screen_matches scene-light 5 --only 1,2,3,4

  [[ "$(wc -l <"${work}/compares")" -eq 1 ]]
  [[ ! -e "${SMOKE_REFERENCES}/scene-light.png" ]]
}

@test "updating waits for the screen to be steady" {
  printf 'P6\n1 1\n255\nold' >"${work}/dumps/1.ppm"
  printf 'P6\n1 1\n255\nnew' >"${work}/dumps/2.ppm"
  printf 'P6\n1 1\n255\nnew' >"${work}/dumps/3.ppm"

  UPDATE_REFERENCES=1 smoke::screen_matches scene-light 5

  [[ "$(cat "${SMOKE_REFERENCES}/scene-light.png")" == $'P6\n1 1\n255\nnew' ]]
}

@test "updating fails and writes nothing when the screen never steadies" {
  local n
  for n in $(seq 1 100); do
    printf 'P6\n1 1\n255\n%03d' "${n}" >"${work}/dumps/${n}.ppm"
  done

  UPDATE_REFERENCES=1 run smoke::screen_matches scene-light 1

  [[ "${status}" -eq 1 ]]
  [[ ! -e "${SMOKE_REFERENCES}/scene-light.png" ]]
}

@test "a box is read from scene-boxes.txt and scaled by the boot's factor" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'button 736 470 120 36\nfield 424 373 432 36\n' \
    >"${SMOKE_REFERENCES}/scene-boxes.txt"

  [[ "$(smoke::box button)" == "736 470 120 36" ]]
  [[ "$(smoke::box field)" == "424 373 432 36" ]]
  smoke::screen 2
  [[ "$(smoke::box button)" == "1472 940 240 72" ]]
}

@test "an unknown box fails" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'button 1 2 3 4\n' >"${SMOKE_REFERENCES}/scene-boxes.txt"

  run smoke::box field

  [[ "${status}" -eq 1 ]]
}

# Covers: toolkit-demo R71
@test "a demo box is read from demo-boxes.txt in screen pixels and offset by the demo window's place" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'field 48 282 1024 72\ncount 48 537 155 71\n' \
    >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { [[ "$1" == "Toolkit Demo" ]] && { [[ "$2" == 3 ]] && echo 40 || echo 72; }; }

  [[ "$(smoke::demo_box count)" == "88 609 155 71" ]]
  [[ "$(smoke::demo_box field)" == "88 354 1024 72" ]]
  run smoke::demo_box list
  [[ "${status}" -eq 1 ]]
}

@test "a demo box fails when the record has no demo window" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'count 48 537 155 71\n' >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { :; }

  run smoke::demo_box count

  [[ "${status}" -eq 1 ]]
}

# Covers: toolkit-demo R71
@test "the comparison's ignored boxes go to the image tool as given" {
  smoke::screen_matches demo-shown 5 --region 1,2,3,4 --ignore 5,6,7,8

  grep -q 'demo-shown.png --region 1,2,3,4 --ignore 5,6,7,8$' "${work}/compares"
}

# Covers: toolkit-demo R71
@test "updating with an ignored box takes two dumps as equal when the image tool says they match outside it, and writes the reference" {
  printf 'P6\n1 1\n255\nold' >"${work}/dumps/1.ppm"
  printf 'P6\n1 1\n255\nnew' >"${work}/dumps/2.ppm"
  smoke::screen 2

  UPDATE_REFERENCES=1 smoke::screen_matches demo-shown 5 --ignore 5,6,7,8

  [[ "$(cat "${SMOKE_REFERENCES}/demo-shown.png")" == $'P6\n1 1\n255\nnew' ]]
  grep -q 'compare /scratch/dump.ppm /scratch/dump2.ppm --region 0,0,2560,1600 --ignore 5,6,7,8$' "${work}/compares"
}

# Covers: toolkit-demo R71
@test "updating with an ignored box fails, writing nothing, when the dumps never match outside it" {
  FAKE_MATCH_AFTER=1000 UPDATE_REFERENCES=1 run smoke::screen_matches demo-shown 1 --ignore 5,6,7,8

  [[ "${status}" -eq 1 ]]
  [[ ! -e "${SMOKE_REFERENCES}/demo-shown.png" ]]
}

# Covers: toolkit-demo R71
@test "a demo box takes the prefix of the set in use" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'count 48 537 155 71\nresized-count 48 615 155 71\n' \
    >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { [[ "$2" == 3 ]] && echo 40 || echo 72; }

  [[ "$(smoke::demo_box count)" == "88 609 155 71" ]]
  DEMO_SET=resized-
  [[ "$(smoke::demo_box count)" == "88 687 155 71" ]]
}

# Covers: toolkit-demo R71
@test "a demo row's match leaves out the progress box" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'progress 48 727 1024 12\n' >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { [[ "$2" == 3 ]] && echo 40 || echo 72; }

  smoke::demo_matches demo-hover 5 --region 1,2,3,4

  grep -q 'demo-hover.png --region 1,2,3,4 --ignore 88,799,1024,12$' "${work}/compares"
}

# Covers: toolkit-demo R71
@test "a demo row's match fails when the box is not known" {
  mkdir -p "${SMOKE_REFERENCES}"
  : >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { echo 40; }

  run smoke::demo_matches demo-hover 5

  [[ "${status}" -eq 1 ]]
  [[ ! -s "${work}/compares" ]]
}

# Covers: toolkit-demo R71
@test "with UPDATE_REFERENCES a demo row waits until 10 seconds after the last input, and otherwise does not" {
  local slept="${work}/slept"
  : >"${slept}"
  # shellcheck disable=SC2329 # The sourced script calls it.
  sleep() { echo "$1" >>"${slept}"; }
  SECONDS=100
  smoke::input_done
  SECONDS=103

  smoke::await_caret
  [[ ! -s "${slept}" ]]
  UPDATE_REFERENCES=1 smoke::await_caret

  # 10 seconds after the input and one more for the whole seconds it counts.
  [[ "$(cat "${slept}")" == 8 ]]
  : >"${slept}"
  SECONDS=200
  UPDATE_REFERENCES=1 smoke::await_caret
  [[ ! -s "${slept}" ]]
}

# Covers: toolkit-demo R71
@test "the demo's regions and middles come from its boxes, the row's and the typed text's grown by 12 pixels" {
  mkdir -p "${SMOKE_REFERENCES}"
  printf 'field 48 282 1024 72\ndigits 48 441 320 72\ncount 48 537 155 71\nlist 48 763 1024 469\nlist-thumb 1052 763 16 48\n' \
    >"${SMOKE_REFERENCES}/demo-boxes.txt"
  # shellcheck disable=SC2329 # The sourced script calls it.
  smoke::wfield() { [[ "$2" == 3 ]] && echo 40 || echo 72; }

  [[ "$(smoke::demo_row_region)" == "76,597,1048,95" ]]
  [[ "$(smoke::demo_typed_region)" == "76,342,1048,255" ]]
  [[ "$(smoke::demo_list_region)" == "76,823,1048,493" ]]
  [[ "$(smoke::demo_middle count)" == "165 644" ]]
  [[ "$(smoke::demo_middle list-thumb)" == "1100 859" ]]
}

@test "the cursor's region at a point is its bounds, from (-1, -1) by 13 x 20" {
  [[ "$(smoke::cursor_region 320 200)" == "319,199,13,20" ]]
}

@test "the screen size is 1280 x 800 times the factor" {
  smoke::screen 2

  ((SMOKE_SCREEN_W == 2560 && SMOKE_SCREEN_H == 1600 && SMOKE_FACTOR == 2))
}

@test "the hotplug waits default to 3 seconds before the first key and 1 second after Shift and y" {
  ((HOTPLUG_SETTLE == 3 && HOTPLUG_ORDER_WAIT == 1))
}

@test "frame time paces its input at 50 ms between moves, 100 ms per click, 600 ms between clicks and 2 seconds at the end" {
  [[ "${FRAME_MOVE_GAP}" == 0.05 && "${FRAME_CLICK_HOLD}" == 0.1 ]]
  [[ "${FRAME_CLICK_GAP}" == 0.6 && "${FRAME_SETTLE}" == 2 ]]
}

@test "frame time makes 60 pairs of moves, 120 in all, and 10 clicks, for at least 100 partial and 10 full frames" {
  [[ "${FRAME_MOVE_PAIRS}" == 60 && "${FRAME_CLICKS}" == 10 ]]
  [[ "${Q3_PARTIAL_MIN_FRAMES}" == 100 && "${Q3_FULL_MIN_FRAMES}" == 10 ]]
}

@test "display falls back waits 2 seconds after each kill for init's line, and kills at most 4 times" {
  [[ "${FALLBACK_WAIT}" == 2 && "${FALLBACK_KILLS}" == 4 ]]
}
