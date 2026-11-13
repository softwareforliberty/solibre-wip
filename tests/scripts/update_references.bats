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
  # The pinned versions the native libraries wait for, and nothing else of
  # the vendor volumes, which a dry run doesn't read.
  # Folders that make writes its flag files in while it reads the Makefile,
  # which a dry run doesn't make.
  mkdir -p "${work}/build/obj/settings" \
    "${work}/build/obj/tests/references/display-render"
  local pin
  for pin in org.llvm.libcxx org.freetype io.github.harfbuzz; do
    mkdir -p "${work}/vendor/libraries/${pin}/src"
    touch "${work}/vendor/libraries/${pin}/src/.get-version"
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

@test "update-references encodes each image into the tests' references folder" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-m tools.imagecmp encode"* ]]
  [[ "${output}" == *"tests/org.solibre.display/references/"* ]]
}

@test "update-references writes the smoke test's scene boxes beside its images" {
  run make -n -C "${work}" _update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"tests/smoke/references/scene-boxes.txt"* ]]
}

@test "the host's update-references runs the container's goal" {
  run make -n -C "${work}" update-references

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"_update-references"* ]]
}

@test "neither the build nor the tests make the references" {
  run make -n -C "${work}" _compile

  [[ "${output}" != *"WRITE_REFERENCES"* ]]
}
