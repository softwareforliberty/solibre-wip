# Covers: parallel-checkouts R5, R7, R8; gate-speed R15; shared-store R10, R11, R14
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
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/vendor-volumes.sh" \
    "$1/scripts/"
  printf 'VERSION=1\n' | tee "$1/vendor/kernel/org.a/get.sh" \
    >"$1/vendor/libs/org.b/get.sh"
}

# Prints the vendor volume of a package, given its folder below vendor/: the
# same in every fake checkout, whose get.sh files are alike.
volume_of() {
  printf 'myfoss-os-vendor-%s-1-%s' "$(printf '%s' "$1" | tr / -)" \
    "$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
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
  [[ "${output}" == *"sh scripts/build-image.sh myfoss-os-dev${suffix} --quiet"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj "* ]]
  [[ "${output}" == *"-v $(volume_of kernel/org.a):/os/vendor/kernel/org.a/src:ro "* ]]
  [[ "${output}" == *"-v $(volume_of libs/org.b):/os/vendor/libs/org.b/src:ro "* ]]
  [[ "${output}" == *" myfoss-os-dev${suffix} sh -c "* ]]
}

# Covers: gate-speed R15
@test "each target's container is named after it, the recipe's pid and the suffix" {
  # make -n prints the recipe before its shell turns $$ into the pid.
  local pid='-p$$'
  make_in linked build
  [[ "${output}" == *"docker run --rm --network none --name myfoss-os-make-build${pid}${suffix} -v "* ]]
  make_in linked shell
  [[ "${output}" == *"docker run --rm -it --name myfoss-os-make-shell${pid}${suffix} -v "* ]]
  make_in main docs
  [[ "${output}" == *"docker run --rm --network none --name myfoss-os-make-docs${pid} -v "* ]]
}

# Covers: parallel-checkouts R5, R7
@test "a main checkout's build keeps today's names" {
  make_in main build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"sh scripts/build-image.sh myfoss-os-dev --quiet"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj:/os/build/obj "* ]]
  [[ "${output}" == *"-v $(volume_of kernel/org.a):/os/vendor/kernel/org.a/src:ro "* ]]
  [[ "${output}" == *" myfoss-os-dev sh -c "* ]]
}

# Covers: shared-store R11
@test "the build's container mounts every vendor volume read-only, whatever the checkout" {
  local tree
  for tree in linked main; do
    make_in "${tree}" build
    [[ "${output}" != *"/os/vendor/kernel/org.a/src "* ]]
    [[ "${output}" != *"/os/vendor/libs/org.b/src "* ]]
  done
}

# Covers: parallel-checkouts R5, R7
@test "the shell target's volumes carry the suffix too" {
  make_in linked shell

  [[ "${output}" == *"-v $(volume_of libs/org.b):/os/vendor/libs/org.b/src:ro"* ]]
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

# Covers: shared-store R10, R11
@test "the vendor target fills the volumes, naming each package's volume once" {
  make_in linked vendor

  [[ "${status}" -eq 0 ]]
  fill="sh scripts/fill-vendor.sh myfoss-os-dev${suffix}"
  fill+=" vendor/kernel/org.a $(volume_of kernel/org.a)"
  fill+=" vendor/libs/org.b $(volume_of libs/org.b)"
  [[ "${lines[*]}" == *"${fill}"* ]]
  [[ "${output}" != *"seed-vendor"* ]]
}

# Covers: shared-store R10
@test "a main checkout and a linked one with the same get.sh name the same volumes" {
  make_in linked vendor
  linked_fill="${output#*fill-vendor.sh myfoss-os-dev"${suffix}" }"
  make_in main vendor
  [[ "${output}" == *"fill-vendor.sh myfoss-os-dev ${linked_fill}" ]]
}

# Covers: parallel-checkouts R15
@test "clean in a linked worktree removes build, its build volume and its image" {
  make_in linked clean

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"rm -rf build"* ]]
  [[ "${output}" == *"docker volume rm myfoss-os-build-obj${suffix}"* ]]
  [[ "${output}" == *"docker image rm myfoss-os-dev${suffix}"* ]]
}

# Covers: gate-speed R8
@test "clean removes the gate container, before the image it runs" {
  make_in linked clean
  [[ "${output}" == *"docker container rm -f myfoss-os-gate${suffix}"*"docker image rm myfoss-os-dev${suffix}"* ]]
  make_in main clean
  [[ "${output}" == *"docker container rm -f myfoss-os-gate"* ]]
}

# Covers: parallel-checkouts R15
@test "clean in a main checkout removes the build volume and no image" {
  make_in main clean

  [[ "${output}" == *"docker volume rm myfoss-os-build-obj"* ]]
  [[ "${output}" != *"image rm"* ]]
  [[ "${output}" != *"rmi"* ]]
}

# Covers: parallel-checkouts R15, R16
@test "every line that removes a container, an image or a volume ignores a failure" {
  run grep -E 'docker (container|image|volume) rm' Makefile

  [[ "${status}" -eq 0 ]]
  run grep -E '^[[:space:]]*[^-[:space:]].*docker (container|image|volume) rm' Makefile
  [[ "${status}" -eq 1 ]]
}

# Covers: shared-store R14
@test "distclean removes what clean removes and no vendor volume" {
  local tree
  for tree in linked main; do
    make_in "${tree}" distclean
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == *"docker volume rm myfoss-os-build-obj"* ]]
    [[ "${output}" != *"myfoss-os-vendor"* ]]
    [[ "$(grep -c 'docker volume rm' <<<"${output}")" -eq 1 ]]
  done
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

# Covers: shared-store R10
@test "a goal that starts with an underscore never runs the vendor volumes helper" {
  printf '#!/bin/sh\ntouch "%s/named"\nexit 1\n' "${work}" \
    >"${work}/linked/scripts/vendor-volumes.sh"

  make_in linked _vendor
  [[ ! -e "${work}/named" ]]

  make_in linked build
  [[ "${status}" -ne 0 ]]
  [[ -e "${work}/named" ]]
}

# Covers: parallel-checkouts R20, R22
@test "run boots the disk with absolute paths, titled by the folder" {
  make_in linked run
  # Join the recipe's continuation lines.
  joined="$(printf '%s' "${output}" | tr -d '\\\n\t')"

  [[ "${status}" -eq 0 ]]
  [[ "${joined}" == *"scripts/qemu.sh uefi \"${work}/linked/build/solibre.img\" --vars \"${work}/linked/build/edk2-vars.fd\" --title 'Solibre - linked'"* ]]
}

# Covers: parallel-checkouts R20, R22
@test "run-direct boots the kernel and initramfs with absolute paths, titled by the folder" {
  make_in main run-direct
  # Join the recipe's continuation lines.
  joined="$(printf '%s' "${output}" | tr -d '\\\n\t')"

  [[ "${status}" -eq 0 ]]
  [[ "${joined}" == *"scripts/qemu.sh direct \"${work}/main/build/solibre.img\" --kernel \"${work}/main/build/bzImage\" --initrd \"${work}/main/build/initramfs.cpio\" --cmdline-file config/boot.cmdline --title 'Solibre - main'"* ]]
}

# Covers: parallel-checkouts R22
@test "the title is the folder's name as it is, with an ASCII hyphen-minus" {
  mkdir "${work}/Feature.One--x"
  make_tree "${work}/Feature.One--x"
  mkdir "${work}/Feature.One--x/.git"

  make_in Feature.One--x run
  joined="$(printf '%s' "${output}" | tr -d '\\\n\t')"

  [[ "${joined}" == *"--title 'Solibre - Feature.One--x'"* ]]
  [[ "${joined}" != *$'\xe2'* ]]
}

# Covers: parallel-checkouts R22
@test "a folder name with a single quote is one word of the title" {
  mkdir "${work}/it's"
  make_tree "${work}/it's"
  mkdir "${work}/it's/.git"

  cd "${work}/it's" || return
  for target in run run-direct; do
    run make -n "${target}"
    # The title ends the recipe's last line.
    last="${output##*$'\n'}"
    eval "set -- ${last#*--title }"
    [[ $# -eq 1 ]]
    [[ "$1" == "Solibre - it's" ]]
  done
}

# Covers: parallel-checkouts R20, R22
@test "a folder with a space in its path or its name still boots and is titled by its name" {
  mkdir -p "${work}/My Work"
  mkdir "${work}/My Work/Config Server.v2"
  make_tree "${work}/My Work/Config Server.v2"
  mkdir "${work}/My Work/Config Server.v2/.git"

  cd "${work}/My Work/Config Server.v2" || return
  run make -n run
  joined="$(printf '%s' "${output}" | tr -d '\\\n\t')"

  [[ "${joined}" == *"scripts/qemu.sh uefi \"${work}/My Work/Config Server.v2/build/solibre.img\" "* ]]
  [[ "${joined}" == *"--title 'Solibre - Config Server.v2'"* ]]
}

# Sets pattern to what `make -n stop` hands pkill -f in the named fake
# checkout.
set_stop_pattern() {
  local recipe word
  recipe="$(cd "${work}/$1" && make -n stop)"
  word="${recipe#pkill -f }"
  word="${word%% || \[*}"
  eval "pattern=${word}"
  [[ -n "${pattern}" ]]
}

# Prints the command line a QEMU started by qemu.sh on the given disk has, as
# pkill -f sees it: the words joined by spaces, the program name first.
qemu_command_line() {
  mkdir -p "${work}/bin"
  printf '#!/bin/sh\nprintf "%%s\\n" "$@" >"%s/argv"\n' "${work}" \
    >"${work}/bin/qemu-system-x86_64"
  chmod +x "${work}/bin/qemu-system-x86_64"
  printf 'console=ttyS0\n' >"${work}/cmdline"
  PATH="${work}/bin:${PATH}" "${repo}/scripts/qemu.sh" direct "$1" \
    --kernel "${work}/bzImage" --initrd "${work}/initramfs.cpio" \
    --cmdline-file "${work}/cmdline" --title "Solibre - t"
  printf 'qemu-system-x86_64 %s\n' "$(tr '\n' ' ' <"${work}/argv")"
}

# Covers: parallel-checkouts R23
@test "stop ends the QEMU whose disk is this checkout's, and a no-match status counts as success" {
  local escaped="${work//./\\.}"
  make_in linked stop

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "pkill -f '^([^ ]*/)?qemu-system-x86_64 .*file=${escaped}/linked/build/solibre\.img,' || [ \$? -eq 1 ]" ]]
}

# Covers: parallel-checkouts R23
@test "stop's pattern matches this checkout's QEMU and no other" {
  local line
  set_stop_pattern linked

  line="$(qemu_command_line "${work}/linked/build/solibre.img")"
  [[ "${line}" =~ ${pattern} ]]

  line="$(qemu_command_line "${work}/main/build/solibre.img")"
  [[ ! "${line}" =~ ${pattern} ]]
  line="$(qemu_command_line "${work}/linked/build/solibre.imgx")"
  [[ ! "${line}" =~ ${pattern} ]]
  line="$(qemu_command_line "${work}/other/linked/build/solibre.img")"
  [[ ! "${line}" =~ ${pattern} ]]
}

# Covers: parallel-checkouts R23
@test "stop matches the path literally, so a dot is not a wildcard" {
  mkdir "${work}/a.b" "${work}/aXb"
  make_tree "${work}/a.b"
  mkdir "${work}/a.b/.git"
  local line
  set_stop_pattern a.b

  line="$(qemu_command_line "${work}/a.b/build/solibre.img")"
  [[ "${line}" =~ ${pattern} ]]
  line="$(qemu_command_line "${work}/aXb/build/solibre.img")"
  [[ ! "${line}" =~ ${pattern} ]]
}

# Covers: parallel-checkouts R23
@test "stop matches a path with a comma, as qemu.sh doubles it" {
  mkdir "${work}/a,b"
  make_tree "${work}/a,b"
  mkdir "${work}/a,b/.git"
  local line
  set_stop_pattern "a,b"

  line="$(qemu_command_line "${work}/a,b/build/solibre.img")"
  [[ "${line}" =~ ${pattern} ]]
}

# Covers: parallel-checkouts R23
@test "stop matches a path with a single quote" {
  mkdir "${work}/it's"
  make_tree "${work}/it's"
  mkdir "${work}/it's/.git"
  local line
  set_stop_pattern "it's"
  line="$(qemu_command_line "${work}/it's/build/solibre.img")"
  [[ "${line}" =~ ${pattern} ]]
}

# Covers: parallel-checkouts R23
@test "stop does not match the processes of make stop itself" {
  set_stop_pattern linked

  [[ ! "/bin/sh -eu -c pkill -f ${pattern} || [ \$? -eq 1 ]" =~ ${pattern} ]]
  [[ ! "make stop" =~ ${pattern} ]]
}

# Covers: parallel-checkouts R23
@test "stop is a phony target" {
  run grep -n -A1 '^\.PHONY: stop$' Makefile

  [[ "${lines[1]}" == *"-stop:" ]]
}

# Covers: shared-store R10
@test "a checkout with no vendor package runs no vendor volumes helper and mounts none" {
  rm -rf "${work}/linked/vendor" "${work}/linked/scripts/vendor-volumes.sh"

  make_in linked build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"/src:ro"* ]]
}
