# Covers: parallel-checkouts R5, R7, R8
#
# The Makefile's host half in a fake checkout, with `make -n`: a linked
# worktree (a .git file) and a main checkout (a .git folder), each holding the
# Makefile, the suffix helper and two vendor packages.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  mkdir -p "${work}/linked" "${work}/main"
  for tree in linked main; do
    make_tree "${work}/${tree}"
  done
  printf 'gitdir: elsewhere\n' >"${work}/linked/.git"
  mkdir "${work}/main/.git"
  suffix="$(sh "${repo}/scripts/checkout-suffix.sh" "${work}/linked")"
}

teardown() {
  rm -rf "${work}"
}

# Makes a checkout with the Makefile, the helpers and two vendor packages.
make_tree() {
  mkdir -p "$1/scripts" "$1/vendor/kernel/org.a" "$1/vendor/libs/org.b"
  cp "${repo}/Makefile" "$1/"
  cp "${repo}/scripts/checkout-suffix.sh" "$1/scripts/"
  touch "$1/vendor/kernel/org.a/get.sh" "$1/vendor/libs/org.b/get.sh"
}

# Runs make -n with the given arguments in the named fake checkout.
make_in() {
  local tree="$1"
  shift
  cd "${work}/${tree}" || return
  run make -n "$@"
}

# Covers: parallel-checkouts R5, R7
@test "a linked worktree's build names the image and every volume with its suffix" {
  [[ "${suffix}" == -linked-* ]]

  make_in linked build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"docker build --quiet --tag myfoss-os-dev${suffix} ."* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj "* ]]
  [[ "${output}" == *"-v myfoss-os-vendor-kernel-org.a${suffix}:/os/vendor/kernel/org.a/src:ro "* ]]
  [[ "${output}" == *"-v myfoss-os-vendor-libs-org.b${suffix}:/os/vendor/libs/org.b/src:ro "* ]]
  [[ "${output}" == *" myfoss-os-dev${suffix} sh -c "* ]]
}

# Covers: parallel-checkouts R5, R7
@test "a main checkout's build keeps today's names" {
  make_in main build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"docker build --quiet --tag myfoss-os-dev ."* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj:/os/build/obj "* ]]
  [[ "${output}" == *"-v myfoss-os-vendor-kernel-org.a:/os/vendor/kernel/org.a/src:ro "* ]]
  [[ "${output}" == *" myfoss-os-dev sh -c "* ]]
}

# Covers: parallel-checkouts R5, R7
@test "the vendor target's writable container names the suffixed volumes" {
  make_in linked vendor

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-v myfoss-os-vendor-kernel-org.a${suffix}:/os/vendor/kernel/org.a/src "* ]]
  [[ "${output}" == *" myfoss-os-dev${suffix} make -C /os _vendor"* ]]
}

# Covers: parallel-checkouts R5, R7
@test "the shell target's volumes carry the suffix too" {
  make_in linked shell

  [[ "${output}" == *"-v myfoss-os-vendor-libs-org.b${suffix}:/os/vendor/libs/org.b/src:ro"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *" myfoss-os-dev${suffix} /bin/bash"* ]]
}

# Covers: parallel-checkouts R6
@test "a goal that starts with an underscore never runs the helper" {
  printf '#!/bin/sh\ntouch "%s/ran"\n' "${work}" >"${work}/linked/scripts/checkout-suffix.sh"

  make_in linked _vendor

  [[ ! -e "${work}/ran" ]]
}

# Covers: parallel-checkouts R6
@test "any other goal runs the helper" {
  printf '#!/bin/sh\ntouch "%s/ran"\n' "${work}" >"${work}/linked/scripts/checkout-suffix.sh"

  make_in linked build

  [[ -e "${work}/ran" ]]
}

# Covers: parallel-checkouts R6
@test "a helper that fails stops make, naming it" {
  printf '#!/bin/sh\nexit 1\n' >"${work}/linked/scripts/checkout-suffix.sh"

  make_in linked build

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"scripts/checkout-suffix.sh"* ]]
}

# Covers: parallel-checkouts R8
@test "the vendor target seeds each package from its main volume before fetching" {
  make_in linked vendor

  [[ "${status}" -eq 0 ]]
  seed="sh scripts/seed-vendor.sh myfoss-os-dev${suffix}"
  seed+=" vendor/kernel/org.a myfoss-os-vendor-kernel-org.a myfoss-os-vendor-kernel-org.a${suffix}"
  seed+=" vendor/libs/org.b myfoss-os-vendor-libs-org.b myfoss-os-vendor-libs-org.b${suffix}"
  [[ "${lines[*]}" == *"${seed}"* ]]
  [[ "${output}" == *"${seed}"*" _vendor"* ]]
}

# Covers: parallel-checkouts R8
@test "a main checkout's seeding names each package's volume twice, the same" {
  make_in main vendor

  [[ "${output}" == *"sh scripts/seed-vendor.sh myfoss-os-dev vendor/kernel/org.a myfoss-os-vendor-kernel-org.a myfoss-os-vendor-kernel-org.a vendor/libs/org.b "* ]]
}

# Covers: parallel-checkouts R15
@test "clean in a linked worktree removes build, its build volume and its image" {
  make_in linked clean

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"rm -rf build"* ]]
  [[ "${output}" == *"docker volume rm myfoss-os-build-obj${suffix}"* ]]
  [[ "${output}" == *"docker image rm myfoss-os-dev${suffix}"* ]]
}

# Covers: parallel-checkouts R15
@test "clean in a main checkout removes the build volume and no image" {
  make_in main clean

  [[ "${output}" == *"docker volume rm myfoss-os-build-obj"* ]]
  [[ "${output}" != *"image rm"* ]]
  [[ "${output}" != *"rmi"* ]]
}

# Covers: parallel-checkouts R15, R16
@test "every line that removes an image or a volume ignores a failure" {
  run grep -E 'docker (image|volume) rm' Makefile

  [[ "${status}" -eq 0 ]]
  run grep -E '^[[:space:]]*[^-[:space:]].*docker (image|volume) rm' Makefile
  [[ "${status}" -eq 1 ]]
}

# Covers: parallel-checkouts R16
@test "distclean in a linked worktree also removes each package's suffixed volume, and no main one" {
  make_in linked distclean

  [[ "${output}" == *"docker volume rm myfoss-os-vendor-kernel-org.a${suffix} myfoss-os-vendor-libs-org.b${suffix}"* ]]
  [[ "${output}" == *"docker volume rm myfoss-os-build-obj${suffix}"* ]]
  [[ "${output}" != *"myfoss-os-vendor-kernel-org.a "* ]]
  [[ "${output}" != *"myfoss-os-build-obj "* ]]
}

# Covers: parallel-checkouts R17
@test "prune-checkouts runs the pruner, with DRY_RUN as given" {
  make_in linked prune-checkouts
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "DRY_RUN='' sh scripts/prune-checkouts.sh" ]]

  make_in linked prune-checkouts DRY_RUN=1
  [[ "${output}" == "DRY_RUN='1' sh scripts/prune-checkouts.sh" ]]

  cd "${work}/linked" || return
  run env DRY_RUN=0 make -n prune-checkouts
  [[ "${output}" == "DRY_RUN='0' sh scripts/prune-checkouts.sh" ]]
}

# Covers: parallel-checkouts R17
@test "prune-checkouts is a phony target, declared above its rule" {
  run grep -n -A1 '^\.PHONY: prune-checkouts$' Makefile

  [[ "${lines[1]}" == *"-prune-checkouts:" ]]
}

# Covers: parallel-checkouts R16
@test "distclean in a main checkout removes the main vendor volumes" {
  make_in main distclean

  [[ "${output}" == *"docker volume rm myfoss-os-vendor-kernel-org.a myfoss-os-vendor-libs-org.b"* ]]
}
