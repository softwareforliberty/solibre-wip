# Covers: shared-store R46, R18, R22
#
# The objects, shared libraries and archives of our bundles through the store,
# with the real Makefile and the real store tool: a stand-in bundle of two C
# sources, a shared library and an archive, written as the Makefile's own
# bundles are, with `bundle_unit_rule`, `unit_compile` and `program_link`.
# shellcheck disable=SC2016 # The stand-in's make expands these.
# shellcheck disable=SC2030,SC2031 # Each case sets its own status and output.

setup() {
  work="$(mktemp -d)"
  store="${work}/store"
  cp -R Makefile tools config src scripts "${work}/"
  mkdir -p "${work}/standin" "${work}/bin"
  export LOG="${work}/tools.log"
  : >"${LOG}"
  printf 'int a_value(void) { return 1; }\n' >"${work}/standin/a.c"
  printf 'int b_value(void) { return 2; }\n' >"${work}/standin/b.c"
  printf '#define SHARED 1\n' >"${work}/standin/shared.h"
  printf '#include "shared.h"\nint c_value(void) { return SHARED; }\n' >"${work}/standin/c.c"
  # Compiler and archiver wrappers that count each real run, not the
  # preprocessing that finds a unit's key.
  cat >"${work}/bin/standin-cc" <<'TOOL'
#!/bin/sh
[ "$1" != --version ] || { echo "standin-cc ${CC_VERSION:-1}"; exit 0; }
case " $* " in *" -E "*) ;; *) echo cc >>"${LOG}" ;; esac
exec gcc "$@"
TOOL
  cat >"${work}/bin/standin-ar" <<'TOOL'
#!/bin/sh
[ "$1" != --version ] || { echo "standin-ar ${AR_VERSION:-1}"; exit 0; }
echo ar >>"${LOG}"
exec ar "$@"
TOOL
  chmod +x "${work}"/bin/*
  PATH="${work}/bin:${PATH}"
  cat >"${work}/standin.mk" <<'MK'
STANDIN_WORK := $(OBJ)/standin
STANDIN_SOURCES := standin/a.c standin/b.c standin/c.c
STANDIN_KEYS := $(patsubst standin/%.c,$(STANDIN_WORK)/%.key,$(STANDIN_SOURCES))

$(eval $(call bundle_unit_rule,$(STANDIN_WORK),standin,c,standin-cc,standin/shared.h,))
-include $(wildcard $(STANDIN_WORK)/*.d)

$(call stamped,standin-lib).key: $(STANDIN_KEYS) $(call missing,$(STANDIN_WORK)/libstandin.so)
	$(call program_link,$@,$(STANDIN_WORK)/libstandin.so) standin-cc -shared \
		-Wl,-soname,libstandin.so.1 $(STANDIN_KEYS)

$(call stamped,standin-ar).key: $(STANDIN_KEYS) $(call missing,$(STANDIN_WORK)/libstandin.a)
	$(call program_link,$@,$(STANDIN_WORK)/libstandin.a,--archive) standin-ar rcsD \
		$(STANDIN_KEYS)

.PHONY: _standin
_standin: $(call stamped,standin-lib).key $(call stamped,standin-ar).key
MK
}

teardown() {
  rm -rf "${work}"
}

# Runs the goal in the scratch checkout.
build_standin() {
  run make -C "${work}" -f Makefile -f standin.mk _standin "STORE=${store}"
  [[ "${status}" -eq 0 ]] || printf '%s\n' "${output}" >&3
}

# Prints how many times a stand-in tool really ran.
ran() {
  grep -c "^$1\$" "${LOG}" || true
}

# Starts again in a work volume of its own, as another checkout's is.
new_work_volume() {
  rm -rf "${work}/build"
}

@test "a miss compiles each source once, links the library and archives it once" {
  build_standin

  [[ "${status}" -eq 0 ]]
  [[ "$(ran cc)" -eq 4 ]]
  [[ "$(ran ar)" -eq 1 ]]
  [[ -L "${work}/build/obj/standin/libstandin.so" ]]
  [[ -L "${work}/build/obj/standin/libstandin.a" ]]
  [[ "$(ar t "${work}/build/obj/standin/libstandin.a" | wc -l)" -eq 3 ]]
  nm -D --defined-only "${work}/build/obj/standin/libstandin.so" | grep -q ' T c_value'
}

@test "the work volume holds no object, only key files, header lists and links" {
  build_standin

  [[ -z "$(find "${work}/build/obj/standin" -name '*.o')" ]]
  [[ -f "${work}/build/obj/standin/a.key" && -f "${work}/build/obj/standin/a.d" ]]
  grep -q 'standin/shared.h' "${work}/build/obj/standin/c.d"
}

@test "a run with nothing changed compiles and links nothing and rewrites no file" {
  build_standin
  : >"${LOG}"
  marker="${work}/marker"
  touch "${marker}"
  sleep 1

  build_standin

  [[ ! -s "${LOG}" ]]
  [[ -z "$(find "${work}/build" -newer "${marker}" -type f)" ]]
}

@test "a second work volume compiles and links nothing" {
  build_standin
  first="$(sha256sum "${work}/build/obj/standin/libstandin.so")"
  new_work_volume
  : >"${LOG}"

  build_standin

  [[ ! -s "${LOG}" ]]
  [[ "$(sha256sum "${work}/build/obj/standin/libstandin.so")" == "${first}" ]]
}

@test "a changed source compiles one unit and relinks the library and the archive" {
  build_standin
  : >"${LOG}"
  printf 'int a_value(void) { return 11; }\n' >"${work}/standin/a.c"

  build_standin

  [[ "$(ran cc)" -eq 2 ]]
  [[ "$(ran ar)" -eq 1 ]]
}

@test "a changed header recompiles the units that include it, and no other" {
  build_standin
  : >"${LOG}"
  printf '#define SHARED 2\n' >"${work}/standin/shared.h"

  build_standin

  [[ "$(ran cc)" -eq 2 ]]
}

@test "a compiler that changed recompiles every unit" {
  build_standin
  : >"${LOG}"
  rm "${work}/build/obj/standin/a.key" "${work}/build/obj/standin/b.key" "${work}/build/obj/standin/c.key"

  CC_VERSION=2 build_standin

  [[ "$(ran cc)" -eq 4 ]]
}

@test "a unit whose entry the store lost is compiled again, and no other" {
  build_standin
  : >"${LOG}"
  key="$(cat "${work}/build/obj/standin/b.key")"
  rm -rf "$(find "${store}/objects" -type d -name "${key}")"

  build_standin

  [[ "$(ran cc)" -eq 1 ]]
}

@test "another archiver makes another archive, and the library stays" {
  build_standin
  : >"${LOG}"
  rm "${work}/build/obj/stamps/standin-ar.key"

  AR_VERSION=2 build_standin

  [[ "$(ran ar)" -eq 1 ]]
  [[ "$(ran cc)" -eq 0 ]]
}

@test "a failing compile publishes nothing and fails the run" {
  printf 'int a_value(void) { return ; ;\n' >"${work}/standin/a.c"

  build_standin

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${work}/build/obj/stamps/standin-lib.key" ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
}

# Covers: shared-store R29
@test "pruning drops the objects and header lists of the base's layout from a bundle's folder" {
  mkdir -p "${work}/build/obj/udev/core" "${work}/build/obj/kdl/core"
  touch "${work}/build/obj/udev/core/a.o" "${work}/build/obj/kdl/core/b.o" "${work}/build/obj/kdl/libkdl.a.new"

  run make -C "${work}" _prune-bundles "STORE=${store}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/build/obj/udev/core/a.o" ]]
  [[ ! -e "${work}/build/obj/kdl/core/b.o" ]]
}
