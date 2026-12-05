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
}

teardown() {
  rm -rf "${work}"
}

# Makes a checkout with the Makefile, the helper and two vendor packages.
make_tree() {
  mkdir -p "$1/scripts" "$1/vendor/kernel/org.a" "$1/vendor/libs/org.b"
  cp "${repo}/Makefile" "$1/"
  cp "${repo}/scripts/checkout-suffix.sh" "$1/scripts/"
  printf 'VERSION=1\n' | tee "$1/vendor/kernel/org.a/get.sh" \
    >"$1/vendor/libs/org.b/get.sh"
}

# Runs make -n with the given arguments in the named fake checkout.
make_in() {
  local tree="$1"
  shift
  cd "${work}/${tree}" || return
  run make -n "$@"
}

# Covers: two-instances R5, R11, R24
@test "each target runs its one command as a make step of Instance, in a linked worktree and a main checkout" {
  [[ "${suffix}" == -linked-* ]]
  local tree
  for tree in linked main; do
    make_in "${tree}" build
    [[ "${status}" -eq 0 ]]
    [[ "${output}" == *"sh scripts/build-image.sh --quiet"* ]]
    [[ "${output}" == *"scripts/instance step make -- sh -c 'exec make -C /os "*" _compile'"* ]]
    make_in "${tree}" docs
    [[ "${output}" == *"scripts/instance step make -- sh -c 'cd /os && exec sh scripts/docs.sh'"* ]]
    make_in "${tree}" update-references
    [[ "${output}" == *"scripts/instance step make -- sh -c 'exec make -C /os _update-references TEST_OBJ="* ]]
    make_in "${tree}" update-fuzz-seeds
    [[ "${output}" == *"scripts/instance step make -- sh -c 'exec make -C /os _update-fuzz-seeds TEST_OBJ="* ]]
  done
}

# Covers: two-instances R5, R42
@test "no recipe that runs a step names a container, a volume, a mount or an image" {
  local tree target
  for tree in linked main; do
    for target in build shell docs update-references update-fuzz-seeds; do
      make_in "${tree}" "${target}"
      [[ "${output}" != *"docker "* ]]
      [[ "${output}" != *--name* ]]
      [[ "${output}" != *--mount* ]]
      [[ "${output}" != *" -v "* ]]
      [[ "${output}" != *"-build-obj"* ]]
    done
  done
}

# Covers: two-instances R2, R5
@test "a linked worktree's and a main checkout's build recipes are alike, as Instance names the instance, not make" {
  make_in linked build
  linked_build="${output}"
  make_in main build
  [[ "${output}" == "${linked_build}" ]]
}

# Covers: two-instances R24
@test "the shell target is a make step with a terminal, and no network option of its own" {
  make_in linked shell

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"scripts/instance step make --tty -- /bin/bash"* ]]
  [[ "${output}" != *network* ]]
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

# Covers: shared-store R10, R11; two-instances R7
@test "the vendor target runs the fill script alone, which names no folder: Instance forms them" {
  local tree
  for tree in linked main; do
    make_in "${tree}" vendor

    [[ "${status}" -eq 0 ]]
    [[ "${lines[-1]}" == "sh scripts/fill-vendor.sh" ]]
    [[ "${output}" != *"vendor/kernel"* ]]
    [[ "${output}" != *"seed-vendor"* ]]
  done
}

# Covers: two-instances R30
@test "clean and distclean remove the instance, or empty a child worktree's folder, before they remove build" {
  local tree target
  for tree in linked main; do
    for target in clean distclean; do
      make_in "${tree}" "${target}"
      [[ "${status}" -eq 0 ]]
      [[ "${lines[0]}" == "scripts/instance remove" ]]
      [[ "${lines[1]}" == "rm -rf build" ]]
      [[ "${#lines[@]}" -eq 2 ]]
    done
  done
}

# Covers: two-instances R2, R30
@test "a refusal of the instance's removal leaves build as it is" {
  printf '#!/bin/sh\necho "instance: refused" >&2\nexit 1\n' \
    >"${work}/linked/scripts/instance"
  chmod +x "${work}/linked/scripts/instance"
  mkdir "${work}/linked/build"
  : >"${work}/linked/build/solibre.img"

  cd "${work}/linked" || return
  run make clean

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"instance: refused"* ]]
  [[ -e "${work}/linked/build/solibre.img" ]]
}

# Covers: two-instances R30
@test "after the instance's removal clean removes build" {
  printf '#!/bin/sh\nexit 0\n' >"${work}/linked/scripts/instance"
  chmod +x "${work}/linked/scripts/instance"
  mkdir "${work}/linked/build"
  : >"${work}/linked/build/solibre.img"

  cd "${work}/linked" || return
  run make clean

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/linked/build" ]]
}

# Covers: two-instances R5, R33
@test "no recipe of the Makefile runs docker, so none creates or removes a container, a volume or an image" {
  run grep -nE '^	[^#].*(^|[^[:alnum:]_./-])docker[[:space:]]' Makefile

  [[ "${status}" -eq 1 ]]
}

# Covers: shared-store R14; two-instances R30
@test "distclean removes what clean removes, and never the store or a vendor folder" {
  local tree
  for tree in linked main; do
    make_in "${tree}" distclean
    [[ "${status}" -eq 0 ]]
    [[ "${output}" != *"vendor/"* ]]
    [[ "${output}" != *"store"* ]]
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
@test "no goal runs the vendor folders helper, and a checkout with no vendor package builds the same" {
  printf '#!/bin/sh\ntouch "%s/named"\nexit 1\n' "${work}" \
    >"${work}/linked/scripts/vendor-folders.sh"

  make_in linked build
  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/named" ]]

  rm -rf "${work}/linked/vendor"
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
    [[ "${output}" == *"fill-vendor.sh"*"scripts/instance step make "* ]]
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
