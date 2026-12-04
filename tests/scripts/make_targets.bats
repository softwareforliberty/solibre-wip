# Covers: parallel-checkouts R5, R7, R8; gate-speed R15; shared-store R10, R11, R14, R47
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
  # What the recipes pass docker as the image: the recipe shell's own
  # question to the image builder, which make -n prints and does not ask.
  # shellcheck disable=SC2016 # The recipe's shell expands it, never this one.
  image='"$(sh scripts/build-image.sh --quiet)"'
}

teardown() {
  rm -rf "${work}"
}

# Makes a checkout with the Makefile, the helpers and two vendor packages.
make_tree() {
  mkdir -p "$1/scripts" "$1/vendor/kernel/org.a" "$1/vendor/libs/org.b"
  cp "${repo}/Makefile" "$1/"
  cp "${repo}/scripts/checkout-suffix.sh" "${repo}/scripts/vendor-folders.sh" \
    "$1/scripts/"
  printf 'VERSION=1\n' | tee "$1/vendor/kernel/org.a/get.sh" \
    >"$1/vendor/libs/org.b/get.sh"
}

# Prints the vendor folder of a package, given its folder below vendor/: the
# same in every fake checkout, whose get.sh files are alike.
folder_of() {
  printf '%s@1-%s' "${1##*/}" "$(printf 'VERSION=1\n' | sha256sum | cut -c1-12)"
}

# Prints the read-only Subpath mount of a package's folder, given its folder
# below vendor/, as the Makefile passes it to docker.
mount_of() {
  printf -- '--mount type=volume,src=myfoss-os-store,dst=/os/vendor/%s/src,volume-subpath=vendor/%s,readonly' \
    "$1" "$(folder_of "$1")"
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
  [[ "${output}" == *"sh scripts/build-image.sh --quiet"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj "* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a) "* ]]
  [[ "${output}" == *"$(mount_of libs/org.b) "* ]]
  [[ "${output}" == *" ${image} sh -c "* ]]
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
  [[ "${output}" == *"sh scripts/build-image.sh --quiet"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj:/os/build/obj "* ]]
  [[ "${output}" == *"$(mount_of kernel/org.a) "* ]]
  [[ "${output}" == *" ${image} sh -c "* ]]
}

# Covers: shared-store R11
@test "the build's container mounts every vendor folder read-only, whatever the checkout" {
  local tree
  for tree in linked main; do
    make_in "${tree}" build
    [[ "${output}" == *"dst=/os/vendor/kernel/org.a/src,volume-subpath=vendor/$(folder_of kernel/org.a),readonly "* ]]
    [[ "${output}" == *"dst=/os/vendor/libs/org.b/src,volume-subpath=vendor/$(folder_of libs/org.b),readonly "* ]]
    [[ "${output}" != *"/os/vendor/kernel/org.a/src "* ]]
    [[ "${output}" != *"/os/vendor/libs/org.b/src "* ]]
    [[ "${output}" != *"myfoss-os-vendor"* ]]
  done
}

# Covers: parallel-checkouts R5, R7
@test "the shell target's volumes carry the suffix too" {
  make_in linked shell

  [[ "${output}" == *"$(mount_of libs/org.b)"* ]]
  [[ "${output}" == *"-v myfoss-os-build-obj${suffix}:/os/build/obj"* ]]
  [[ "${output}" == *" ${image} /bin/bash"* ]]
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
@test "the vendor target fills the folders, naming each package's folder once" {
  make_in linked vendor

  [[ "${status}" -eq 0 ]]
  fill="sh scripts/fill-vendor.sh ${image}"
  fill+=" vendor/kernel/org.a $(folder_of kernel/org.a)"
  fill+=" vendor/libs/org.b $(folder_of libs/org.b)"
  [[ "${lines[*]}" == *"${fill}"* ]]
  [[ "${output}" != *"seed-vendor"* ]]
}

# Covers: shared-store R10
@test "a main checkout and a linked one with the same get.sh name the same folders" {
  make_in linked vendor
  linked_fill="${output#*fill-vendor.sh "${image}" }"
  make_in main vendor
  [[ "${output}" == *"fill-vendor.sh ${image} ${linked_fill}" ]]
}

# Covers: parallel-checkouts R15
@test "clean in a linked worktree removes build and its build volume, and no image" {
  make_in linked clean

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"rm -rf build"* ]]
  [[ "${output}" == *"docker volume rm myfoss-os-build-obj${suffix}"* ]]
  [[ "${output}" != *"image rm"* ]]
}

# Covers: gate-speed R8
@test "clean removes the gate container" {
  make_in linked clean
  [[ "${output}" == *"docker container rm -f myfoss-os-gate${suffix}"* ]]
  make_in main clean
  [[ "${output}" == *"docker container rm -f myfoss-os-gate"* ]]
}

# Covers: two-instances R6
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
@test "distclean removes what clean removes, and never the store or a vendor folder" {
  local tree
  for tree in linked main; do
    make_in "${tree}" distclean
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == *"docker volume rm myfoss-os-build-obj"* ]]
    [[ "${output}" != *"myfoss-os-vendor"* ]]
    [[ "${output}" != *"myfoss-os-store"* ]]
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
@test "a goal that starts with an underscore never runs the vendor folders helper" {
  printf '#!/bin/sh\ntouch "%s/named"\nexit 1\n' "${work}" \
    >"${work}/linked/scripts/vendor-folders.sh"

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
@test "a checkout with no vendor package runs no vendor folders helper and mounts none" {
  rm -rf "${work}/linked/vendor" "${work}/linked/scripts/vendor-folders.sh"

  make_in linked build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"volume-subpath"* ]]
}

# Covers: shared-store R47
@test "every target whose recipe runs a DOCKER variable depends on vendor, and is listed here" {
  local target found
  found="$(awk '
    /^[A-Za-z_][A-Za-z0-9_-]*:/ { split($0, head, ":"); target = head[1] }
    /^\t.*\$\(DOCKER/ { print target }
  ' Makefile | sort -u | tr '\n' ' ')"
  [[ "${found}" == "build docs shell update-fuzz-seeds update-references " ]]
  for target in build docs shell update-fuzz-seeds update-references; do
    make_in linked "${target}"
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == *"fill-vendor.sh"*"docker run"* ]]
  done
}

# Covers: shared-store R47
@test "vendor fills before the first container that mounts a vendor folder, once" {
  make_in linked build

  [[ "$(grep -c 'fill-vendor.sh' <<<"${output}")" -eq 1 ]]
}

# Covers: shared-store R47
@test "a target that mounts no vendor folder never depends on vendor" {
  local target
  for target in clean distclean stop prune-checkouts; do
    make_in linked "${target}"
    [[ "${output}" != *"fill-vendor.sh"* ]]
  done
  if grep -q '^trim-store:' Makefile; then
    make_in linked trim-store
    [[ "${output}" != *"fill-vendor.sh"* ]]
    [[ "${output}" != *"volume-subpath"* ]]
  fi
}
