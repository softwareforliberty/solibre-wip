# Covers: shared-store R35, R42, R43, R44, R45
#
# A target build through the store, with the real Makefile and the real store
# tool and two stand-in packages: B is built on A, each has a pin (get.sh), a
# config file and a command that counts its runs. The packages' stamp rules
# are written as the Makefile's own are, with `target_build`.
# shellcheck disable=SC2016 # The stand-in commands are scripts, whose shell expands these.
# shellcheck disable=SC2030,SC2031 # Each case sets its own status and output.

setup() {
  work="$(mktemp -d)"
  store="${work}/store"
  cp -R Makefile tools config src scripts "${work}/"
  for package in a b; do
    mkdir -p "${work}/vendor/libraries/standin-${package}/src"
    printf 'VERSION=1\n' >"${work}/vendor/libraries/standin-${package}/get.sh"
    printf '1\n' >"${work}/vendor/libraries/standin-${package}/src/.get-version"
    printf 'config %s 1\n' "${package}" >"${work}/standin-${package}.config"
  done
  export LOG="${work}/builds.log"
  : >"${LOG}"
  cat >"${work}/standin.mk" <<'MK'
# A built on nothing: its prefix holds its config. B is built on A and holds
# A's file and its own config.
define STANDIN_A
echo a >>"$$LOG"; sleep "$${STANDIN_SLEEP:-0}"; mkdir -p "$$DESTDIR$$STORE_PREFIX/lib" && cp standin-a.config "$$DESTDIR$$STORE_PREFIX/lib/made" && echo scratch >"$$STORE_BUILD/tree"; exit "$${STANDIN_FAIL:-0}"
endef

define STANDIN_B
echo b >>"$$LOG"; mkdir -p "$$DESTDIR$$STORE_PREFIX" && cat "$$1/lib/made" standin-b.config >"$$DESTDIR$$STORE_PREFIX/made"
endef

$(call stamped,standin-a): vendor/libraries/standin-a/src/.get-version \
    standin-a.config $(call missing,$(OBJ)/standin-a/prefix/lib/made)
	mkdir -p $(dir $@)
	$(call target_build,standin-a,vendor/libraries/standin-a/get.sh standin-a.config,sh) \
		sh -c '$(STANDIN_A)' sh

$(call stamped,standin-b): vendor/libraries/standin-b/src/.get-version \
    standin-b.config $(call stamped,standin-a) $(call missing,$(OBJ)/standin-b/prefix/made)
	mkdir -p $(dir $@)
	$(call target_build,standin-b,vendor/libraries/standin-b/get.sh standin-b.config,sh,$(call stamped,standin-a)) \
		sh -c '$(STANDIN_B)' sh $(OBJ)/standin-a/prefix

.PHONY: _standin
_standin: $(call stamped,standin-b)
	$(mark_build_used)
MK
}

teardown() {
  rm -rf "${work}"
}

# Runs the goal in the scratch checkout, or in the folder given first.
build_standin() {
  run make -C "${work}" -f Makefile -f standin.mk _standin "STORE=${store}" "$@"
  [[ "${status}" -eq 0 ]] || printf '%s\n' "${output}" >&3
}

# Prints how many times a package's command ran.
ran() {
  grep -c "^$1\$" "${LOG}" || true
}

# Starts again in a work volume of its own, as another checkout's is.
new_work_volume() {
  rm -rf "${work}/build"
}

@test "a miss builds A, then B on A, each once, in the store" {
  build_standin

  [[ "${status}" -eq 0 ]]
  [[ "$(ran a)" -eq 1 ]]
  [[ "$(ran b)" -eq 1 ]]
  [[ "$(cat "${work}/build/obj/standin-b/prefix/made")" == $'config a 1\nconfig b 1' ]]
  [[ -L "${work}/build/obj/standin-a/prefix" ]]
  [[ "$(readlink "${work}/build/obj/standin-a/prefix")" == "${store}/builds/"* ]]
}

@test "the work volume keeps no build tree, only the link and the key file" {
  build_standin

  [[ "$(ls -A "${work}/build/obj/standin-a")" == prefix ]]
  [[ "$(cat "${work}/build/obj/stamps/standin-a")" =~ ^[0-9a-f]{64}$ ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
}

@test "a second work volume builds neither package" {
  build_standin
  first="$(cat "${work}/build/obj/stamps/standin-b")"
  new_work_volume
  : >"${LOG}"

  build_standin

  [[ ! -s "${LOG}" ]]
  [[ "$(cat "${work}/build/obj/stamps/standin-b")" == "${first}" ]]
  [[ -f "${work}/build/obj/standin-b/prefix/made" ]]
}

@test "a run with nothing changed builds nothing and rewrites no file" {
  build_standin
  : >"${LOG}"
  marker="${work}/marker"
  touch "${marker}"
  sleep 1

  build_standin

  [[ ! -s "${LOG}" ]]
  [[ -z "$(find "${work}/build" -newer "${marker}" -type f)" ]]
}

@test "a changed config of A builds A and B, and B's alone builds B only" {
  build_standin
  : >"${LOG}"
  printf 'config a 2\n' >"${work}/standin-a.config"

  build_standin

  [[ "$(ran a)" -eq 1 ]]
  [[ "$(ran b)" -eq 1 ]]
  [[ "$(cat "${work}/build/obj/standin-b/prefix/made")" == $'config a 2\nconfig b 1' ]]
  : >"${LOG}"
  printf 'config b 2\n' >"${work}/standin-b.config"

  build_standin

  [[ "$(ran a)" -eq 0 ]]
  [[ "$(ran b)" -eq 1 ]]
}

@test "a changed pin of A builds A and B, and B's alone builds B only" {
  build_standin
  : >"${LOG}"
  printf 'VERSION=2\n' >"${work}/vendor/libraries/standin-a/get.sh"
  printf '2\n' >"${work}/vendor/libraries/standin-a/src/.get-version"

  build_standin

  [[ "$(ran a)" -eq 1 ]]
  [[ "$(ran b)" -eq 1 ]]
  : >"${LOG}"
  printf 'VERSION=2\n' >"${work}/vendor/libraries/standin-b/get.sh"
  printf '2\n' >"${work}/vendor/libraries/standin-b/src/.get-version"

  build_standin

  [[ "$(ran a)" -eq 0 ]]
  [[ "$(ran b)" -eq 1 ]]
}

@test "an entry removed from the store builds that package alone" {
  build_standin
  : >"${LOG}"
  entry="$(readlink "${work}/build/obj/standin-a/prefix")"
  rm -rf "${entry:?}"

  build_standin

  [[ "$(ran a)" -eq 1 ]]
  [[ "$(ran b)" -eq 0 ]]
  [[ -f "${work}/build/obj/standin-a/prefix/lib/made" ]]
}

@test "a failing command publishes nothing, leaves no stage and fails the run" {
  build_standin STANDIN_FAIL=3
  [[ "${status}" -ne 0 ]]

  [[ ! -e "${store}/builds" ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
  [[ ! -e "${work}/build/obj/stamps/standin-a" ]]
  [[ "$(ran b)" -eq 0 ]]
}

@test "two work volumes building one key at once run its command once" {
  cp -R "${work}" "${work}.second"
  second="${work}.second"
  export STANDIN_SLEEP=1
  make -C "${work}" -f Makefile -f standin.mk _standin "STORE=${store}" >/dev/null 2>&1 &
  first_pid=$!
  make -C "${second}" -f Makefile -f standin.mk _standin "STORE=${store}" >/dev/null 2>&1 &
  second_pid=$!

  wait "${first_pid}"
  first_status=$?
  wait "${second_pid}"
  second_status=$?

  [[ "${first_status}" -eq 0 && "${second_status}" -eq 0 ]]
  [[ "$(ran a)" -eq 1 ]]
  [[ "$(ran b)" -eq 1 ]]
  rm -rf "${second}"
}

@test "a dry run builds nothing and writes nothing" {
  run make -n -C "${work}" -f Makefile -f standin.mk _standin "STORE=${store}"

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${LOG}" ]]
  [[ ! -e "${work}/build/obj/stamps/standin-a" ]]
  [[ "${output}" == *"build --name standin-a"* ]]
}

@test "a build is a recursive recipe line, so a sub-make shares make's jobs" {
  run make -C "${work}" -f Makefile -f standin.mk _standin "STORE=${store}" -j4 \
    'STANDIN_A=echo a >>"$$LOG"; mkdir -p "$$DESTDIR$$STORE_PREFIX/lib" && echo x >"$$DESTDIR$$STORE_PREFIX/lib/made"; fd=$${MAKEFLAGS#*--jobserver-auth=}; fd=$${fd%%,*}; if [ -e /proc/self/fd/$$fd ]; then echo open >"$$LOG.job"; fi'

  [[ "${status}" -eq 0 ]]
  [[ "$(cat "${LOG}.job")" == open ]]
}

# Covers: shared-store R29
@test "pruning drops what the base's layout kept in a target build's folder, and keeps the prefix link" {
  local dir
  for dir in musl bash toybox kernel kernel-headers libcxx freetype libinput \
    xkeyboard-config mtdev sheenbidi; do
    mkdir -p "${work}/build/obj/${dir}/prefix" "${work}/build/obj/${dir}/tree/deep"
    touch "${work}/build/obj/${dir}/old.o"
  done
  mkdir -p "${work}/build/obj/toolchain/sysroot" "${work}/build/obj/toolchain/stand-in"
  mkdir -p "${work}/build/obj/fonts/me.rsms.inter/prefix" "${work}/build/obj/fonts/me.rsms.inter/work"
  touch "${work}/build/obj/fonts/me.rsms.inter/digest"

  run make -C "${work}" _prune-targets "STORE=${store}"

  [[ "${status}" -eq 0 ]]
  for dir in musl bash toybox kernel kernel-headers libcxx freetype libinput \
    xkeyboard-config mtdev sheenbidi; do
    [[ -d "${work}/build/obj/${dir}/prefix" ]]
    [[ ! -e "${work}/build/obj/${dir}/tree" && ! -e "${work}/build/obj/${dir}/old.o" ]]
  done
  [[ -d "${work}/build/obj/toolchain/sysroot" && ! -e "${work}/build/obj/toolchain/stand-in" ]]
  [[ -d "${work}/build/obj/fonts/me.rsms.inter/prefix" ]]
  [[ ! -e "${work}/build/obj/fonts/me.rsms.inter/work" && -f "${work}/build/obj/fonts/me.rsms.inter/digest" ]]
}

# The kernel's rule, as a dry run in a tree whose kernel is a stand-in.
kernel_dry_run() {
  run make -n -C "${work}" "$@" "STORE=${store}"
}

# Covers: shared-store R42, R43, R44, R45
@test "the kernel is a build of the store: its inputs are keyed, with no FORCE and no tree of its own" {
  mkdir -p "${work}/vendor/kernel/org.kernel.linux/src"
  touch "${work}/vendor/kernel/org.kernel.linux/src/.get-version"
  kernel_dry_run _kernel

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name kernel --prefix "*"/build/obj/kernel/prefix --stamp build/obj/stamps/kernel"* ]]
  [[ "${output}" == *"--input vendor/kernel/org.kernel.linux/get.sh"* ]]
  [[ "${output}" == *"--input config/kernel.config"* ]]
  [[ "${output}" == *'O="$STORE_BUILD"'* ]]
  [[ "${output}" != *"O=/"* ]]
  [[ "${output}" == *"install-if-changed.sh "*"/build/obj/kernel/prefix/bzImage build/bzImage"* ]]
}

# Covers: shared-store R45
@test "with the kernel's key file up to date, nothing builds it and build/bzImage keeps its time" {
  mkdir -p "${work}/vendor/kernel/org.kernel.linux/src" "${work}/build/obj/stamps" \
    "${work}/build/obj/kernel/prefix"
  touch "${work}/vendor/kernel/org.kernel.linux/src/.get-version"
  touch "${work}/build/obj/kernel/prefix/bzImage" "${work}/build/obj/stamps/kernel" "${work}/build/bzImage"

  kernel_dry_run _kernel

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"build --name kernel"* ]]
  [[ "${output}" != *"install-if-changed"* ]]
  [[ "${output}" != *"bzImage"* ]]
}

@test "a run that builds nothing still marks the use of its target builds" {
  build_standin
  key="$(cat "${work}/build/obj/stamps/standin-a")"
  touch -t 202001010000 "${store}/used/${key}"
  : >"${LOG}"

  build_standin

  [[ ! -s "${LOG}" ]]
  [[ -n "$(find "${store}/used/${key}" -newermt '1 hour ago')" ]]
}

@test "the build and the test goals end by marking use, in one command each" {
  run make -C "${work}" -pn _compile _test "STORE=${store}"

  [[ "$(grep -c '^.\$(mark_build_used)$' <<<"${output}")" -ge 1 ]]
  [[ "$(grep -c 'mark_stamps)$' <<<"${output}")" -ge 1 ]]
  [[ "$(grep -c '^.\$(mark_stamps_used) \$^$' <<<"${output}")" -ge 1 ]]
}
