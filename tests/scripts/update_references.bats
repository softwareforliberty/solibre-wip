# Covers: display-core R42
# shellcheck disable=SC2016 # The expressions in single quotes are make's.
#
# The goal that rewrites the reference images, read without running it: it
# builds the renderer's test, runs it with WRITE_REFERENCES, encodes each
# image it wrote, and writes the smoke test's boxes. It is not part of the
# gate or the audit.

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src tests "${work}/"
  mkdir "${work}/scripts"
  cp scripts/checkout-suffix.sh scripts/gate-folder.sh "${work}/scripts/"
  # The pinned versions the native libraries wait for, and nothing else of
  # the vendor folders, which a dry run doesn't read.
  # Folders that make writes its flag files in while it reads the Makefile,
  # which a dry run doesn't make.
  mkdir -p "${work}/build/obj/settings" \
    "${work}/build/obj/tests/gate/display-render" \
    "${work}/build/obj/tests/gate/worker-render" \
    "${work}/build/obj/tests/gate/worker-text" \
    "${work}/build/obj/tests/gate/demo-render" \
    "${work}/build/obj/tests/gate/desktop-render" \
    "${work}/build/obj/tests/gate/files-render" \
    "${work}/build/obj/tests/gate/text-editor-render"
  local pin
  for pin in vendor/*/*/; do
    mkdir -p "${work}/${pin}src"
    touch "${work}/${pin}src/.get-version"
  done
}

teardown() {
  rm -rf "${work}"
}

@test "update-references runs the renderer's test with a folder to write the images in" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"WRITE_REFERENCES=build/obj/references-new "* ]]
  [[ "${output}" == *"display-render/test_cpu_renderer"* ]]
}

# Covers: scene-workers R65
@test "update-references also runs the worker's drawing test, which writes its images beside the renderer's" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"worker-render/test_worker_render"* ]]
  [[ "${output}" == *"worker-text/test_worker_references"* ]]
  [[ "${output}" == *"for p in display-render/test_cpu_renderer worker-render/test_worker_render worker-text/test_worker_references demo-render/test_demo_worker desktop-render/test_desktop_views files-render/test_files_window text-editor-render/test_document_window text-editor-render/test_alert_window text-editor-render/test_file_dialog; do WRITE_REFERENCES=build/obj/references-new "* ]]
}

@test "update-references encodes each image into the tests' references folder" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-m tools.imagecmp encode"* ]]
  [[ "${output}" == *"tests/org.solibre.display/references/"* ]]
}

@test "update-references writes the smoke test's scene boxes beside its images" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"for box in scene-boxes demo-boxes desktop-boxes files-boxes; do cp build/obj/references-new/\$box.txt tests/smoke/references/\$box.txt"* ]]
}

# Covers: toolkit-demo R70
@test "update-references runs the demo's test too, and writes the demo's boxes beside the scene's" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"demo-render/test_demo_worker"* ]]
  [[ "${output}" == *"for box in scene-boxes demo-boxes desktop-boxes files-boxes; do"* ]]
}

# Covers: desktop R69, R71
@test "update-references writes the desktop's boxes beside the scene's and the demo's" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"cp build/obj/references-new/\$box.txt tests/smoke/references/\$box.txt"* ]]
  [[ "${output}" == *"desktop-boxes"* ]]
}

# Covers: desktop Reference cases, Smoke test
@test "update-references writes Files' boxes too, from the Files window's test it already runs" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"files-render/test_files_window"* ]]
  [[ "${output}" == *"files-boxes"* ]]
}

# Covers: desktop R69
@test "update-references runs the desktop's views test too, which writes the bar, menu, dock and About references" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"desktop-render/test_desktop_views"* ]]
}

# Covers: desktop R69
@test "update-references runs Files' window test too, which writes the files home, empty and error references" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"files-render/test_files_window"* ]]
}

@test "the host's update-references runs the container's goal" {
  run make -n -C "${work}" update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"_update-references"* ]]
}

@test "neither the build nor the tests make the references" {
  # A dry run of the build and test goals needs a built tree, so this reads the
  # Makefile: the variable is named by one recipe line, which belongs to the
  # references goal alone, so no other goal (the gate's tests, the audit's
  # programs) writes the images.
  run bash -c "grep -n 'WRITE_REFERENCES' Makefile | grep -v ':[[:space:]]*#'"

  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 1 ]]
  local number="${lines[0]%%:*}" goal
  goal="$(head -n "${number}" Makefile | grep -E '^ *_[a-z-]+:' | tail -n 1)"
  [[ "${goal}" == *"_update-references:"* ]]
}

@test "a failed encode of any reference stops update-references" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *'.png || exit 1; done'* ]]
}

# Covers: shared-store R9
@test "update-references removes its new folder when it succeeds" {
  local program
  mkdir -p "${work}/py" "${work}/t"
  printf '#!/bin/sh\n: >"$5"\n' >"${work}/py/python"
  chmod +x "${work}/py/python"
  cp scripts/cleanup.sh "${work}/scripts/"
  for program in display-render/test_cpu_renderer worker-render/test_worker_render \
    worker-text/test_worker_references demo-render/test_demo_worker \
    desktop-render/test_desktop_views files-render/test_files_window \
    text-editor-render/test_document_window text-editor-render/test_alert_window \
    text-editor-render/test_file_dialog; do
    printf '#!/bin/sh\n: >"${WRITE_REFERENCES}/a.ppm"\nfor b in scene demo desktop files; do : >"${WRITE_REFERENCES}/${b}-boxes.txt"; done\n' \
      >"${work}/build/obj/tests/gate/${program}"
    chmod +x "${work}/build/obj/tests/gate/${program}"
  done

  run make -C "${work}" _update-references -o _libcxx-native -o _harfbuzz-native \
    MAKE=true PYBIN="${work}/py" TESTDIR="${work}/t"

  [[ "${status}" -eq 0 ]]
  [[ -e "${work}/tests/org.solibre.display/references/a.png" ]]
  [[ ! -e "${work}/build/obj/references-new" ]]
}

# Covers: shared-store R9
@test "update-references removes its new folder when a program fails" {
  mkdir -p "${work}/t"
  cp scripts/cleanup.sh "${work}/scripts/"
  printf '#!/bin/sh\n: >"${WRITE_REFERENCES}/a.ppm"\nexit 1\n' \
    >"${work}/build/obj/tests/gate/display-render/test_cpu_renderer"
  chmod +x "${work}/build/obj/tests/gate/display-render/test_cpu_renderer"

  run make -C "${work}" _update-references -o _libcxx-native -o _harfbuzz-native \
    MAKE=true TESTDIR="${work}/t"

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${work}/build/obj/references-new" ]]
}

# Covers: shared-store R25
@test "update-references builds in the test folder it is given, with no tree of its own" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"tests/references"* ]]
  [[ "${output}" != *"tests/fuzz-seeds"* ]]
  [[ "${output}" != *"TEST_OBJ="* ]]
}

# Covers: shared-store R25
@test "the host's update-references names the gate folder as the test folder" {
  run make -n -C "${work}" update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"_update-references TEST_OBJ=build/obj/tests/gate"* ]]
}
