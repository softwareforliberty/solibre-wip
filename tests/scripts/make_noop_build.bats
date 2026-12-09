# Covers: filesystem-hierarchy R14, R16, R20, R38, console-shell R13, R15,
# process-identities R2, R20, gui-toolchain R1, R4, R5, R6, R14, R15, R33, R34,
# R35, R40, desktop R43, R61
# shellcheck disable=SC2016 # The stand-ins' make and shell expand the variables.
#
# Builds the init, the components, the initramfs, the UKI and the disk image
# in a scratch tree with stand-ins for the kernel's output (the kernel's own
# build is its business) and for the components' sources, then checks which
# steps a second build runs. Needs the build image's tools, so it runs in the
# container.

# The tree is built, and every test works, at one path: the settings files that
# the compiler reads name absolute folders, so a tree at another path would
# remake what they feed.
readonly TREE=/tmp/solibre-noop-tree

# The store the native builds go through (shared-store R19), beside the tree
# so that every test finds what an earlier one made.
export STORE=/tmp/solibre-noop-tree.store

# Link flags other than the build's, for the test that edits them: the cross
# linker is kept, as the libraries the stand-in sources build link with it.
OTHER_LDFLAGS="--ld-path=$(command -v x86_64-linux-gnu-ld) -Wl,-z,relro"
readonly OTHER_LDFLAGS

setup_file() {
  rm -rf "${TREE}" "${STORE}"
  mkdir -p "${TREE}/scripts"
  template="${TREE}"
  cp scripts/install-if-changed.sh scripts/mkdisk.sh scripts/cleanup.sh scripts/check-udev-imports.sh \
    scripts/imports-lib.sh "${template}/scripts/"
  cp -R Makefile tools config src "${template}/"
  kernel="${template}/build/obj/kernel/prefix"
  mkdir -p "${kernel}"
  # Just enough of a kernel image for ukify to read its version from.
  {
    head -c 514 /dev/zero
    printf 'HdrS'
    head -c 8 /dev/zero
    printf '\000\001'
    head -c 240 /dev/zero
    printf '1.0.0 (solibre@test) #1\000'
    head -c 100000 /dev/zero
  } >"${kernel}/bzImage"
  # The stand-in for gen_init_cpio puts the file list and /init in its output.
  # shellcheck disable=SC2016 # The stand-in's shell expands $3.
  printf '#!/bin/sh\ncat "$3" build/obj/init/early-boot\n' \
    >"${kernel}/gen_init_cpio"
  chmod +x "${kernel}/gen_init_cpio"
  touch "${kernel}/config"
  stand_in_musl "${template}"
  stand_in_bash "${template}"
  stand_in_kernel_headers "${template}"
  stand_in_toybox "${template}"
  stand_in_fonts "${template}"
  stand_in_llvm "${template}"
  stand_in_libraries "${template}"
  stand_in_udev "${template}"
  stand_in_mtdev "${template}"
  stand_in_unicode "${template}"
  stand_in_xkb_data "${template}"
  stand_in_gui_check "${template}"
  stand_in_kdl "${template}"
  stand_in_service_kit "${template}"
  stand_in_config "${template}"
  stand_in_shared "${template}"
  stand_in_scene "${template}"
  stand_in_device_helper "${template}"
  stand_in_process_helper "${template}"
  stand_in_display_core "${template}"
  stand_in_display_worker "${template}"
  stand_in_test_client "${template}"
  stand_in_toolkit "${template}"
  stand_in_demo "${template}"
  stand_in_desktop "${template}"
  stand_in_files "${template}"
  stand_in_text_editor "${template}"
  # The pin each stand-in package's key reads.
  local package
  for package in "${template}"/vendor/*/*; do
    [[ -f "${package}/get.sh" ]] || printf 'VERSION=1\n' >"${package}/get.sh"
  done
  (cd "${template}" && build) >/dev/null 2>&1
  template="$(mktemp -d)"
  cp -a "${TREE}/." "${template}/"
  rm -rf "${TREE}"
  export template
}

# A stand-in for musl's source: a configure that writes a Makefile which builds
# the same bytes every time, installing a header and a library the toolchain's
# sysroot takes, and a licence file.
stand_in_musl() {
  local source="$1/vendor/libraries/org.libc.musl/src"
  mkdir -p "${source}"
  touch "${source}/.get-version"
  printf 'copyright' >"${source}/COPYRIGHT"
  cat >"${source}/configure" <<'CONFIGURE'
#!/bin/sh
for argument; do
  case "${argument}" in --prefix=*) prefix="${argument#--prefix=}" ;; esac
done
printf 'all:\n\tmkdir -p lib && printf libc >lib/libc.so\n' >Makefile
printf 'install:\n\tmkdir -p $(DESTDIR)%s/bin $(DESTDIR)%s/include $(DESTDIR)%s/lib\n' \
  "${prefix}" "${prefix}" "${prefix}" >>Makefile
printf '\ttouch $(DESTDIR)%s/bin/musl-gcc $(DESTDIR)%s/include/musl.h $(DESTDIR)%s/lib/musl-gcc.specs\n' \
  "${prefix}" "${prefix}" "${prefix}" >>Makefile
printf '\tcp lib/libc.so $(DESTDIR)%s/lib/libc.so\n' "${prefix}" >>Makefile
printf '\tsh stand-in-headers.sh $(DESTDIR)%s\n' "${prefix}" >>Makefile
# The few libc headers that the sandbox's C sources read, in place of musl's.
cat >stand-in-headers.sh <<'HEADERS'
mkdir -p "$1/include/sys"
printf 'extern int *__errno_location(void);\n#define errno (*__errno_location())\n#define EINVAL 22\n#define ESRCH 3\n#define EOPNOTSUPP 95\n#define ENOSYS 38\n' >"$1/include/errno.h"
printf 'long syscall(long, ...);\n' >"$1/include/unistd.h"
printf 'int prctl(int, ...);\n#define PR_SET_NO_NEW_PRIVS 38\n' >"$1/include/sys/prctl.h"
printf '#define SYS_seccomp 317\n#define SYS_close 3\n#define SYS_statx 332\n' >"$1/include/sys/syscall.h"
HEADERS
CONFIGURE
  chmod +x "${source}/configure"
}

# A stand-in for our libudev's sources, which the real C++ headers of libc++
# would otherwise need: two files, one exporting a name its version script
# lists and one hiding its own. The header, the version script and the
# manifest stay.
stand_in_udev() {
  local udev="$1/src/org.solibre.udev"
  rm -rf "${udev:?}/core" "${udev}/sys" "${udev}/device" "${udev}/api"
  mkdir -p "${udev}/core" "${udev}/sys"
  cat >"${udev}/core/stand_in.cc" <<'CC'
extern "C" __attribute__((visibility("default"))) int udev_new(void) {
  return 1;
}
CC
  printf 'int StandInHidden() { return 2; }\n' >"${udev}/sys/hidden.cc"
}

# A stand-in for the KDL parser's sources, which need the real C++ headers:
# two files in core/ that define a function each, one of which nothing calls.
stand_in_kdl() {
  local kdl="$1/src/org.solibre.kdl"
  rm -rf "${kdl:?}/core" "${kdl}/kdl.h"
  mkdir -p "${kdl}/core"
  printf 'int StandInParse() { return 1; }\n' >"${kdl}/core/parser.cc"
  printf 'int StandInOther() { return 2; }\n' >"${kdl}/core/other.cc"
}

# A stand-in for the service kit's sources, which need the real C++ headers:
# two files in kit/ that define a function each, one of which nothing calls.
stand_in_service_kit() {
  local kit="$1/src/org.solibre.service-kit"
  rm -rf "${kit:?}/kit"
  mkdir -p "${kit}/kit"
  printf 'int StandInKit() { return 1; }\n' >"${kit}/kit/seqpacket.cc"
  printf 'int StandInKitOther() { return 2; }\n' >"${kit}/kit/other.cc"
}

# A stand-in for the config bundle's sources, which need the real C++
# headers: a file in each of core/, sys/ and file/ that defines a function, the
# small app that is linked with libconfig.a then libservicekit.a, which calls
# one function of each, and the server's and the probe's programs, which call
# a function of the libraries they link, with a file in each of their layers.
stand_in_config() {
  local config="$1/src/org.solibre.config"
  local link="$1/tests/org.solibre.config/link"
  rm -rf "${config:?}/core" "${config}/sys" "${config}/file" \
    "${config}/server" "${config}/probe"
  mkdir -p "${config}/core" "${config}/sys" "${config}/file" \
    "${config}/server/core" "${config}/server/sys" "${config}/probe/core" \
    "${config}/probe/sys" "${link}"
  printf 'int StandInClient() { return 1; }\n' >"${config}/core/client.cc"
  printf 'int StandInConfigOther() { return 2; }\n' >"${config}/core/other.cc"
  printf 'int StandInEngine() { return 3; }\n' >"${config}/sys/engine.cc"
  printf 'int StandInFile() { return 4; }\n' >"${config}/file/fixup.cc"
  printf 'int StandInClient();\nint StandInKit();\n' >"${link}/app.cc"
  printf 'int main() { return StandInClient() + StandInKit(); }\n' \
    >>"${link}/app.cc"
  local program='int StandInClient();\nint StandInKit();\nint StandInParse();\n'
  program+='int StandInFile();\nint main() {\n  return StandInClient() + '
  program+='StandInKit() + StandInParse() + StandInFile();\n}\n'
  printf '%b' "${program}" >"${config}/server/main.cc"
  printf '%b' "${program}" >"${config}/probe/main.cc"
  printf 'int StandInRules() { return 5; }\n' \
    >"${config}/server/sandbox_rules.cc"
  printf 'int StandInServerCore() { return 6; }\n' \
    >"${config}/server/core/hub.cc"
  printf 'int StandInServerSys() { return 7; }\n' \
    >"${config}/server/sys/server.cc"
  printf 'int StandInProbeCore() { return 8; }\n' \
    >"${config}/probe/core/commands.cc"
  printf 'int StandInProbeSys() { return 9; }\n' \
    >"${config}/probe/sys/opener.cc"
}

# A stand-in for the facts the display's programs share, which need the real
# C++ headers and the kernel's: one file of each the helpers and the core list,
# and no schema, so that the programs link no generated codec.
stand_in_shared() {
  local display="$1/src/org.solibre.display"
  rm -rf "${display:?}/shared"
  mkdir -p "${display}/shared"
  printf 'int StandInShared() { return 3; }\n' >"${display}/shared/devices.cc"
  printf 'int StandInRuntime() { return 4; }\n' \
    >"${display}/shared/runtime_layout.cc"
  printf 'int StandInTransport() { return 5; }\n' \
    >"${display}/shared/transport.cc"
  printf 'int StandInSealed() { return 7; }\n' >"${display}/shared/sealed.cc"
  # The generated codecs need the real headers too: with no schema, the
  # programs link none.
  rm -f "${display}"/protocol/*.kdl
}

# A stand-in for the scene rules, which need the generated app interface's
# header: one file that defines a function, which the worker links, and one
# each for the menus and the kept messages, which the display core builds.
stand_in_scene() {
  local scene="$1/src/org.solibre.display/scene"
  rm -rf "${scene:?}"
  mkdir -p "${scene}"
  printf 'int StandInScene() { return 6; }\n' >"${scene}/values.cc"
  printf 'int StandInMenus() { return 8; }\n' >"${scene}/menus.cc"
  printf 'int StandInKept() { return 9; }\n' >"${scene}/kept_messages.cc"
}

# A stand-in for the device helper's sources and the code it shares with the
# other helper, which need the real C++ headers and the kernel's: a program that
# calls the function of a file in each of core/, sys/, helper-common/core/,
# helper-common/sys/ and the shared facts it lists (the shared stand-in has
# made those), and no more.
stand_in_device_helper() {
  local display="$1/src/org.solibre.display"
  rm -rf "${display:?}/device-helper" "${display:?}/helper-common"
  mkdir -p "${display}/device-helper/core" "${display}/device-helper/sys" \
    "${display}/helper-common/core" "${display}/helper-common/sys"
  # It calls each, as the helper's link drops what nothing reaches.
  cat >"${display}/device-helper/main.cc" <<'CC'
int StandInDeviceCore();
int StandInDeviceSys();
int StandInCommonCore();
int StandInCommonSys();
int StandInShared();
int StandInRuntime();
int StandInTransport();
int main() {
  return StandInDeviceCore() + StandInDeviceSys() + StandInCommonCore() +
         StandInCommonSys() + StandInShared() + StandInRuntime() +
         StandInTransport() > 99;
}
CC
  printf 'int StandInDeviceCore() { return 1; }\n' \
    >"${display}/device-helper/core/policy.cc"
  printf 'int StandInDeviceSys() { return 2; }\n' \
    >"${display}/device-helper/sys/other.cc"
  printf 'int StandInCommonCore() { return 3; }\n' \
    >"${display}/helper-common/core/lines.cc"
  printf 'int StandInCommonSys() { return 4; }\n' \
    >"${display}/helper-common/sys/serve.cc"
}

# A stand-in for the process helper's sources, which need the real C++ headers
# and the kernel's: a program that calls the function of a file in each of
# core/ and sys/, and those of helper-common/ and the shared facts it lists,
# which the shared stand-in has made.
stand_in_process_helper() {
  local display="$1/src/org.solibre.display"
  rm -rf "${display:?}/process-helper"
  mkdir -p "${display}/process-helper/core" "${display}/process-helper/sys"
  cat >"${display}/process-helper/main.cc" <<'CC'
int StandInProcessCore();
int StandInProcessSys();
int StandInCommonCore();
int StandInCommonSys();
int StandInRuntime();
int StandInTransport();
int main() {
  return StandInProcessCore() + StandInProcessSys() + StandInCommonCore() +
         StandInCommonSys() + StandInRuntime() + StandInTransport() > 99;
}
CC
  printf 'int StandInProcessCore() { return 1; }\n' \
    >"${display}/process-helper/core/processes.cc"
  printf 'int StandInProcessSys() { return 2; }\n' \
    >"${display}/process-helper/sys/other.cc"
}

# A stand-in for the display core's sources, which need the real libraries'
# headers: a program that calls one function of each stand-in library and of
# the KDL parser's and of the service kit's, so the linker keeps them all, a
# file in each of core/ and sys/ whose function nothing calls, and a file of the shared facts, which the
# shared stand-in has made already. The drawing, render and text layers
# the programs share get one file each, for the archive they are built into.
stand_in_display_core() {
  local display="$1/src/org.solibre.display"
  local core="${display}/display-core"
  rm -rf "${core:?}" "${display:?}/drawing" "${display:?}/render" "${display:?}/text"
  mkdir -p "${core}/core" "${core}/sys" "${display}/drawing" "${display}/render" \
    "${display}/text"
  printf 'int StandInDrawing() { return 4; }\n' >"${display}/drawing/shape.cc"
  printf 'int StandInRender() { return 5; }\n' >"${display}/render/paint.cc"
  printf 'int StandInText() { return 6; }\n' >"${display}/text/face.cc"
  cat >"${core}/main.cc" <<'CC'
extern "C" int freetype_version(void);
extern "C" int harfbuzz_version(void);
extern "C" int input_version(void);
extern "C" int xkbcommon_version(void);
extern "C" int udev_new(void);
int StandInParse();
int StandInKit();
int main() {
  return freetype_version() + harfbuzz_version() + input_version() +
         xkbcommon_version() + udev_new() + StandInParse() + StandInKit();
}
CC
  printf 'int StandInDisplayCore() { return 1; }\n' >"${core}/core/stats.cc"
  printf 'int StandInDisplaySys() { return 2; }\n' >"${core}/sys/other.cc"
}

# A stand-in for the scene worker's sources, which need the real headers: a
# program that does nothing, and a file in each of core/ and sys/ that defines
# a function. The shared facts and the graphics archive are the stand-ins
# above; the sandbox's sources are the real ones.
stand_in_display_worker() {
  local worker="$1/src/org.solibre.display/display-worker"
  rm -rf "${worker:?}"
  mkdir -p "${worker}/core" "${worker}/sys"
  printf 'int main() { return 0; }\n' >"${worker}/main.cc"
  printf 'int StandInWorkerCore() { return 1; }\n' >"${worker}/core/scene.cc"
  printf 'int StandInWorkerSys() { return 2; }\n' >"${worker}/sys/other.cc"
}

# A stand-in for the test client's sources: a program that does nothing, and a
# file in core/ that defines a function.
stand_in_test_client() {
  local client="$1/src/org.solibre.display/test-client"
  rm -rf "${client:?}"
  mkdir -p "${client}/core"
  printf 'int main() { return 0; }\n' >"${client}/main.cc"
  printf 'int StandInClientCore() { return 1; }\n' >"${client}/core/other.cc"
}

# A stand-in for the toolkit's sources, which need the real headers: a file in
# each of core/, api/ and sys/ that defines a function. The version script, the
# public headers and the manifest stay; the shared facts, the scene rules and
# the codecs it compiles are the stand-ins above.
stand_in_toolkit() {
  local toolkit="$1/src/org.solibre.toolkit"
  rm -rf "${toolkit:?}/core" "${toolkit}/api" "${toolkit}/sys" \
    "${toolkit}/include" "${toolkit}/docs"
  mkdir -p "${toolkit}/core" "${toolkit}/api" "${toolkit}/sys" \
    "${toolkit}/include/solibre/toolkit"
  printf 'int StandInToolkitCore() { return 1; }\n' >"${toolkit}/core/other.cc"
  printf 'int StandInToolkitApi() { return 2; }\n' >"${toolkit}/api/other.cc"
  printf 'int StandInToolkitSys() { return 3; }\n' >"${toolkit}/sys/other.cc"
  printf '// A stand-in header.\n' >"${toolkit}/include/solibre/toolkit/toolkit.h"
}

# A stand-in for the demo's sources, which need the toolkit's real headers: a
# program that does nothing, and a file each at its top and in core/ that
# defines a function. The manifest stays.
stand_in_demo() {
  local demo="$1/src/org.solibre.demo"
  rm -rf "${demo:?}/core" "${demo}"/*.cc "${demo}"/*.h
  mkdir -p "${demo}/core"
  printf 'int main() { return 0; }\n' >"${demo}/main.cc"
  printf 'int StandInDemoWindow() { return 1; }\n' >"${demo}/demo_window.cc"
  printf 'int StandInDemoCore() { return 2; }\n' >"${demo}/core/other.cc"
}

# A stand-in for the desktop's sources, which need the toolkit's real headers,
# as the demo's: a program that does nothing, and a file each at its top and in
# core/ and sys/ that defines a function. The manifest and the icons stay.
stand_in_desktop() {
  local desktop="$1/src/org.solibre.desktop"
  rm -rf "${desktop:?}/core" "${desktop:?}/sys" "${desktop:?}"/*.cc \
    "${desktop:?}"/*.h
  mkdir -p "${desktop}/core" "${desktop}/sys"
  printf 'int main() { return 0; }\n' >"${desktop}/main.cc"
  printf 'int StandInDesktopViews() { return 1; }\n' >"${desktop}/desktop_views.cc"
  printf 'int StandInDesktopCore() { return 2; }\n' >"${desktop}/core/other.cc"
  printf 'int StandInDesktopSys() { return 3; }\n' >"${desktop}/sys/other.cc"
}

# A stand-in for Files' sources, as the desktop's: a file each in core/ and in
# browse/'s core/ and sys/ that defines a function, and a program and a view at
# its top. The manifest and the icons stay.
stand_in_files() {
  local files="$1/src/org.solibre.files"
  rm -rf "${files:?}/core" "${files:?}/browse" "${files:?}"/*.cc \
    "${files:?}"/*.h
  mkdir -p "${files}/core" "${files}/browse/core" "${files}/browse/sys"
  printf 'int main() { return 0; }\n' >"${files}/main.cc"
  printf 'int StandInFilesViews() { return 3; }\n' >"${files}/files_window.cc"
  printf 'int StandInFilesCore() { return 1; }\n' >"${files}/core/other.cc"
  printf 'int StandInBrowseCore() { return 2; }\n' >"${files}/browse/core/other.cc"
  printf 'int StandInBrowseSys() { return 4; }\n' >"${files}/browse/sys/other.cc"
}

# A stand-in for Text Editor's sources, as Files': a program, a view, and a file
# each in core/ and sys/ that defines a function. The manifest and the icon
# stay.
stand_in_text_editor() {
  local editor="$1/src/org.solibre.text-editor"
  rm -rf "${editor:?}/core" "${editor:?}/sys" "${editor:?}"/*.cc \
    "${editor:?}"/*.h
  mkdir -p "${editor}/core" "${editor}/sys"
  printf 'int main() { return 0; }\n' >"${editor}/main.cc"
  printf 'int StandInEditorViews() { return 1; }\n' >"${editor}/editor_main.cc"
  printf 'int StandInEditorCore() { return 2; }\n' >"${editor}/core/other.cc"
  printf 'int StandInEditorSys() { return 3; }\n' >"${editor}/sys/other.cc"
}

# A stand-in for gui-check's sources, which need the real libraries' headers:
# a program that calls one function of each stand-in library, so the linker
# keeps them all, and a second file whose function nothing calls. The manifest
# stays.
stand_in_gui_check() {
  local gui="$1/src/org.solibre.gui-check"
  rm -rf "${gui:?}/core" "${gui}/sys"
  rm -f "${gui}"/*.cc "${gui}"/*.h
  mkdir -p "${gui}/sys"
  cat >"${gui}/main.cc" <<'CC'
extern "C" int freetype_version(void);
extern "C" int harfbuzz_version(void);
extern "C" int input_version(void);
extern "C" int xkbcommon_version(void);
extern "C" int udev_new(void);
int main() {
  return freetype_version() + harfbuzz_version() + input_version() +
         xkbcommon_version() + udev_new();
}
CC
  printf 'int StandInOther() { return 2; }\n' >"${gui}/sys/other.cc"
}

# A stand-in for Bash's source, the same way: it builds the same bytes every
# time.
stand_in_bash() {
  local source="$1/vendor/commands/org.gnu.bash/src"
  mkdir -p "${source}"
  touch "${source}/.get-version"
  printf 'copying' >"${source}/COPYING"
  cat >"${source}/configure" <<'CONFIGURE'
#!/bin/sh
printf 'all:\n\tprintf bash >bash\n' >Makefile
CONFIGURE
  chmod +x "${source}/configure"
}

# A stand-in for the kernel's source: a Makefile whose headers_install writes
# one header under the folder it is given.
# shellcheck disable=SC2016 # The stand-in's make expands the variables.
stand_in_kernel_headers() {
  local source="$1/vendor/kernel/org.kernel.linux/src"
  mkdir -p "${source}"
  touch "${source}/.get-version"
  printf 'headers_install:\n\tmkdir -p $(INSTALL_HDR_PATH)/include/linux\n' \
    >"${source}/Makefile"
  printf '\ttouch $(INSTALL_HDR_PATH)/include/linux/stand-in.h\n' \
    >>"${source}/Makefile"
  # The sandbox's sources read the kernel's seccomp and filter headers, so the
  # stand-in installs the build image's own copies of the UAPI headers.
  # shellcheck disable=SC2016 # The make expands the variable.
  printf '\tcp -r /usr/x86_64-linux-gnu/include/linux /usr/x86_64-linux-gnu/include/asm /usr/x86_64-linux-gnu/include/asm-generic $(INSTALL_HDR_PATH)/include/\n' \
    >>"${source}/Makefile"
}

# A stand-in for toybox's source: a Makefile with its allnoconfig, build and
# install_flat targets, building the same bytes every time and linking two
# applets to the program.
stand_in_toybox() {
  local source="$1/vendor/commands/net.landley.toybox/src"
  mkdir -p "${source}"
  touch "${source}/.get-version"
  printf 'license' >"${source}/LICENSE"
  cat >"${source}/Makefile" <<'MAKEFILE'
all:
	printf toybox >toybox
allnoconfig:
	test -f "$(KCONFIG_ALLCONFIG)" && touch .config
install_flat:
	mkdir -p $(PREFIX) && cp toybox $(PREFIX)/toybox
	ln -s toybox $(PREFIX)/cat && ln -s toybox $(PREFIX)/ls
MAKEFILE
}

# A stand-in for llvm-project's source: a runtimes project with no language,
# whose install targets write a header and the library. The licence is
# libcxx's own.
stand_in_llvm() {
  local source="$1/vendor/libraries/org.llvm.libcxx/src"
  mkdir -p "${source}/runtimes" "${source}/libcxx"
  touch "${source}/.get-version"
  printf 'licence' >"${source}/libcxx/LICENSE.TXT"
  cat >"${source}/runtimes/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.20)
project(stand_in NONE)
set(prefix $ENV{DESTDIR}${CMAKE_INSTALL_PREFIX})
add_custom_target(install-cxx
  COMMAND ${CMAKE_COMMAND} -E make_directory ${prefix}/lib
  COMMAND ${CMAKE_COMMAND} -E touch ${prefix}/lib/libc++.so.1)
add_custom_target(install-cxx-headers
  COMMAND ${CMAKE_COMMAND} -E make_directory ${prefix}/include/c++/v1
  COMMAND ${CMAKE_COMMAND} -E touch ${prefix}/include/c++/v1/vector)
CMAKE
}

# Prints the words of a variable a library's fragment sets, one per line: $1
# is the tree, $2 the bundle, $3 the variable and $4 the fragment, which is
# build.mk if not given.
# shellcheck disable=SC2016 # The make expands the variables.
fragment_words() {
  make -s -f - <<MAKEFILE | tr ' ' '\n'
include $1/src/$2/${4:-build.mk}
all:
	@echo \$($3)
MAKEFILE
}

# A stand-in for a Meson library's source: a project that declares the options
# its fragment sets, installs a header and a pkg-config file, and builds one
# shared library with a soname, linking the pkg-config library $6 if given. It
# links without the C library, as the stand-in musl has none. Each licence is
# a file holding its name in the bundle. The arguments are the tree, the
# bundle, the variable prefix, the library name, its ABI major and the
# dependency, which is the name of a library of the same kind, and the
# pkg-config names of libraries to find without calling them, as the seventh.
stand_in_meson_library() {
  local source="$1/vendor/libraries/$2/src" option word dependency='' found=''
  local name
  mkdir -p "${source}"
  touch "${source}/.get-version"
  while read -r word; do
    mkdir -p "${source}/$(dirname "${word%%:*}")"
    printf '%s' "${word#*:}" >"${source}/${word%%:*}"
  done < <(fragment_words "$1" "$2" "$3_LICENCES")
  printf 'int %s_version(void);\n' "$4" >"${source}/stand_in.h"
  printf 'int %s_version(void) { return 1; }\n' "$4" >"${source}/stand_in.c"
  if [[ -n "$6" ]]; then
    dependency="dependency('$6')"
    printf 'int %s_version(void);\nint use(void) { return %s_version(); }\n' \
      "$6" "$6" >>"${source}/stand_in.c"
  fi
  for name in ${7:-}; do
    dependency+="${dependency:+, }dependency('${name}')"
  done
  [[ -z "${dependency}" ]] || found=", dependencies: [${dependency}]"
  cat >"${source}/meson.build" <<MESON
project('stand_in', 'c')
install_headers('stand_in.h')
library = library('$4', 'stand_in.c', version: '$5.0.0', soversion: '$5',
        link_args: ['-nostdlib'], install: true${found})
import('pkgconfig').generate(library, name: '$4', description: 'stand-in')
MESON
  fragment_words "$1" "$2" "$3_OPTIONS" | grep '^-D' | while read -r option; do
    option="${option#-D}"
    printf "option('%s', type: 'string')\n" "${option%%=*}"
  done >"${source}/meson_options.txt"
}

# Stand-ins for the Meson libraries' sources, HarfBuzz's linking FreeType's
# through pkg-config.
stand_in_libraries() {
  stand_in_meson_library "$1" org.freetype FREETYPE freetype 6 ''
  stand_in_meson_library "$1" io.github.harfbuzz HARFBUZZ harfbuzz 0 freetype
  stand_in_meson_library "$1" org.freedesktop.libevdev LIBEVDEV evdev 2 ''
  stand_in_meson_library "$1" org.xkbcommon XKBCOMMON xkbcommon 0 ''
  stand_in_meson_library "$1" org.freedesktop.libinput LIBINPUT input 10 '' \
    'libudev evdev'
  mkdir -p "$1/vendor/libraries/org.freedesktop.libinput/src/quirks"
  printf 'generic' \
    >"$1/vendor/libraries/org.freedesktop.libinput/src/quirks/10-generic-keyboard.quirks"
  printf 'system' \
    >"$1/vendor/libraries/org.freedesktop.libinput/src/quirks/50-system-dell.quirks"
}

# A stand-in for an autotools library's source: a configure that records its
# arguments and the folder it ran in, and writes a Makefile whose install-strip
# installs a header and the library into the prefix it was given.
# $1 the tree, $2 the vendor folder, $3 the licence file, $4 the library file,
# $5 the header, $6 what the library file holds, or `elf` for an empty shared
# object that the configured compiler makes, which a program can link.
stand_in_autotools_library() {
  local source="$1/vendor/libraries/$2/src"
  mkdir -p "${source}"
  touch "${source}/.get-version"
  printf '%s' "$3" >"${source}/$3"
  cat >"${source}/configure" <<CONFIGURE
#!/bin/sh
printf '%s\\n' "\$PWD" "\$@" >configure.args
for argument; do
  case "\${argument}" in
    --prefix=*) prefix="\${argument#--prefix=}" ;;
    CC=*) compiler="\${argument#CC=}" ;;
  esac
done
holds="printf $6 >\\\$(DESTDIR)%s/lib/$4"
[ "$6" != elf ] || holds="\${compiler} -shared -nostdlib -x c /dev/null -o \\\$(DESTDIR)%s/lib/$4"
printf 'install-strip:\\n\\tmkdir -p \$(DESTDIR)%s/lib \$(DESTDIR)%s/include\\n' "\${prefix}" "\${prefix}" >Makefile
printf "\\t\${holds}\\n\\ttouch \\\$(DESTDIR)%s/include/$5\\n" \\
  "\${prefix}" "\${prefix}" >>Makefile
printf "\\tcp configure.args \\\$(DESTDIR)%s/\\n" "\${prefix}" >>Makefile
CONFIGURE
  chmod +x "${source}/configure"
}

# A stand-in for mtdev's source.
stand_in_mtdev() {
  stand_in_autotools_library "$1" org.bitmath.mtdev COPYING libmtdev.so.1 mtdev.h mtdev
}

# Stand-ins for libunibreak's source, configured as mtdev's is, with a C file
# in src/ for the native archive, and for SheenBidi's, whose unity source and
# header the toolchain compiles.
stand_in_unicode() {
  local source="$1/vendor/libraries/io.github.tehreer.sheenbidi/src"
  stand_in_autotools_library "$1" io.github.adah1972.libunibreak LICENCE \
    libunibreak.so.6 linebreak.h elf
  mkdir -p "$1/vendor/libraries/io.github.adah1972.libunibreak/src/src"
  printf 'int unibreak_version(void) { return 1; }\n' \
    >"$1/vendor/libraries/io.github.adah1972.libunibreak/src/src/linebreak.c"
  mkdir -p "${source}/Source" "${source}/Headers/SheenBidi"
  touch "${source}/.get-version"
  printf 'LICENSE' >"${source}/LICENSE"
  printf 'int SheenBidiVersion(void);\n' >"${source}/Headers/SheenBidi/SheenBidi.h"
  printf 'int SheenBidiVersion(void) { return 1; }\n' >"${source}/Source/SheenBidi.c"
}

# A stand-in for xkeyboard-config's source: a Meson project with no compiled
# part, declaring the options its fragment sets, whose install writes two rule
# files and a symlink to one of them under the fragment's folder, and a layout.
stand_in_xkb_data() {
  local source="$1/vendor/libraries/org.freedesktop.xkeyboard-config/src"
  local base option
  base="$(fragment_words "$1" org.xkbcommon XKBDATA_BASE xkeyboard-config.mk)"
  mkdir -p "${source}/rules" "${source}/symbols"
  touch "${source}/.get-version"
  printf 'COPYING' >"${source}/COPYING"
  printf 'base' >"${source}/rules/base"
  printf 'us' >"${source}/symbols/us"
  cat >"${source}/meson.build" <<MESON
project('stand_in', version: '2.0')
install_data('rules/base', install_dir: '${base}/rules')
install_data('symbols/us', install_dir: '${base}/symbols')
install_symlink('evdev', pointing_to: 'base', install_dir: '${base}/rules')
MESON
  fragment_words "$1" org.xkbcommon XKBDATA_OPTIONS xkeyboard-config.mk \
    | grep '^-D' | while read -r option; do
    option="${option#-D}"
    printf "option('%s', type: 'string')\n" "${option%%=*}"
  done >"${source}/meson_options.txt"
}

# Prints every word of the font bundles' lists in the tree, one per line.
# shellcheck disable=SC2016 # The make expands the variables.
font_words() {
  make -s -f - <<MAKEFILE | tr ' ' '\n'
$(printf 'include %s\n' "$1"/src/*/build.mk)
all:
	@echo \$(foreach v,\$(filter %_FONT_FILES,\$(.VARIABLES)),\$(\$(v)))
MAKEFILE
}

# Stand-ins for the fonts' sources: every file the font bundles list, under its
# vendor package, holding its own name, and the pin.
stand_in_fonts() {
  local word package path
  while read -r word; do
    package="${word%%:*}"
    path="${word#*:}"
    path="${path%%:*}"
    mkdir -p "$1/vendor/fonts/${package}/src/$(dirname "${path}")"
    printf '%s\n' "${path}" >"$1/vendor/fonts/${package}/src/${path}"
    touch "$1/vendor/fonts/${package}/src/.get-version"
  done < <(font_words "$1")
}

teardown_file() {
  rm -rf "${template}" "${STORE}"
}

load shard

setup() {
  work="${TREE}"
  skip_outside_shard
  rm -rf "${work}"
  mkdir -p "${work}"
  cp -a "${template}/." "${work}/"
  cd "${work}" || return 1
}

teardown() {
  cd /
  rm -rf "${work}"
}

# Moves a vendor package to a new pin, as an update does: a build's key covers
# the pin (get.sh), which a touch of the version stamp alone leaves as it was.
repin() {
  printf 'VERSION=%s\n' "${RANDOM}${RANDOM}" >"$1/get.sh"
  touch "$1/src/.get-version"
}

# The kernel's build is a stand-in: its outputs are treated as up to date.
# Our libudev and gui-check link no libc++ or C library here, as the stand-ins
# have none to link, and gui-check starts at main.
build() {
  make _compile -o build/obj/stamps/kernel \
    UDEV_LINK_LIBS=-nostdlib "GUICHECK_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "DEVICE_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "PROCESS_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "CONFIG_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "DISPLAY_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "SHEENBIDI_LINK_LIBS=-nostdlib" \
    "WORKER_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "CLIENT_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "TOOLKIT_LINK_LIBS=-nostdlib" "DEMO_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "DESKTOP_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "FILES_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "TEXT_EDITOR_LINK_LIBS=-nostdlib -Wl,-e,main" \
    "$@" 2>&1
}

# The device helper links no libc++ or C library here, as the stand-in has none
# to link, and starts at main.
device_helper() {
  make _device-helper "DEVICE_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# The process helper links no libc++ or C library here, as the stand-in has none
# to link, and starts at main.
process_helper() {
  make _process-helper "PROCESS_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# The display core links no libc++ or C library here, as the stand-ins have
# none to link, and starts at main.
display_core() {
  make _display-core "DISPLAY_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# The scene worker links no libc++ or C library here, as the stand-ins have
# none to link, and starts at main.
display_worker() {
  make _display-worker "WORKER_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# The test client links no libc++ or C library here, as the stand-ins have
# none to link, and starts at main.
test_client() {
  make _test-client "CLIENT_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# The config library's app links no libc++ or C library here, as the stand-ins
# have none to link, and starts at main.
config_app() {
  make _config "CONFIG_LINK_LIBS=-nostdlib -Wl,-e,main" 2>&1
}

# Fails when the build output shows a step whose repeat is wasted work: the
# one rule for the steps lives in check-lines.sh.
no_steps() {
  printf '%s\n' "${output}" >"${work}/output.log"
  "${BATS_TEST_DIRNAME}/../../scripts/check-lines.sh" build-steps \
    "${work}/output.log"
}

# Edits the SVG, and checks that the next build rasterises its two rasters and
# makes no image, and the build after that runs no rasterising.
edited_svg_rerasterises_its_two_rasters_alone() {
  touch "$1"
  run build
  [[ "$(grep -c '^rsvg-convert ' <<<"${output}")" -eq 2 ]]
  [[ "$(grep -c 'tools.icongen' <<<"${output}")" -eq 2 ]]
  [[ "${output}" != *mkfs.erofs* ]]

  run build
  [[ "${output}" != *rsvg-convert* && "${output}" != *tools.icongen* ]]
}

@test "a build with nothing changed runs none of the build steps" {
  run build

  [[ "${status}" -eq 0 ]]
  no_steps
}

@test "touching inputs without changing their content leaves the disk alone" {
  touch build/obj/init/early-boot build/bzImage build/initramfs.cpio \
    config/paths.kdl scripts/mkdisk.sh src/org.solibre.init/core/words.c
  disk="$(sha256sum build/solibre.img)"

  run build
  [[ "${status}" -eq 0 ]]
  [[ ! "${output}" =~ sh\ scripts/mkdisk.sh ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  no_steps
}

@test "an edited init source rebuilds its object, initramfs, UKI and disk" {
  printf 'const char solibre_probe[] = "probe";\n' \
    >>src/org.solibre.init/core/words.c
  disk="$(sha256sum build/solibre.img)"

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/init/core/words.o "* ]]
  [[ "$(grep -c 'gen_init_cpio -t' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'ukify build' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build
  no_steps
}

@test "a deleted initramfs, UKI or manifest is built again" {
  rm build/initramfs.cpio build/obj/boot/dev.efi build/obj/solibre-img.sha256

  run build

  [[ "${status}" -eq 0 ]]
  [[ -s build/initramfs.cpio && -s build/obj/boot/dev.efi ]]
  [[ -s build/obj/solibre-img.sha256 ]]
}

# Covers: filesystem-hierarchy R20
@test "a boot file of the image that changes in content, whatever its time, rebuilds the UKI and the disk" {
  cp -R /opt/systemd-boot-x64 boot-x64
  build BOOT_X64="${PWD}/boot-x64" >/dev/null
  run build BOOT_X64="${PWD}/boot-x64"
  no_steps
  disk="$(sha256sum build/solibre.img)"

  # Different content under a time from long ago, as a layer switch leaves.
  chmod u+w boot-x64/*
  printf 'changed' >>boot-x64/systemd-bootx64.efi
  printf 'changed' >>boot-x64/linuxx64.efi.stub
  touch -d 2000-01-01 boot-x64/systemd-bootx64.efi boot-x64/linuxx64.efi.stub
  run build BOOT_X64="${PWD}/boot-x64"

  [[ "$(grep -c 'ukify build' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build BOOT_X64="${PWD}/boot-x64"
  no_steps
}

# Covers: display-core R47, R50, R57; seat-helper-split R28
@test "the edition holds the display's bundle at its place, and the disk its settings file" {
  stage=build/obj/edition/services/org.solibre.display
  [[ "$(stat -c %a "${stage}/display-core")" == 755 ]]
  [[ "$(stat -c %a "${stage}/device-helper")" == 755 ]]
  [[ "$(stat -c %a "${stage}/process-helper")" == 755 ]]
  [[ ! -e "${stage}/seat-helper" ]]
  [[ "$(stat -c %a "${stage}/manifest.kdl")" == 644 ]]
  [[ "$(stat -c %a "${stage}/themes/solibre.kdl")" == 644 ]]
  cmp build/obj/bundles/org.solibre.display/display-core "${stage}/display-core"
  cmp src/org.solibre.display/manifest.kdl "${stage}/manifest.kdl"
  cmp src/org.solibre.display/themes/solibre.kdl "${stage}/themes/solibre.kdl"
  [[ ! -e "${stage}/display-probe" ]]
  [[ "$(cat build/obj/boot/main.map)" == "src/org.solibre.display/display.kdl library/settings/machine/org.solibre.display/display.kdl
src/org.solibre.display/startup.kdl library/settings/machine/org.solibre.display/startup.kdl" ]]
}

# Covers: display-core R57, R58, scene-workers R57
@test "a settings file that changes in content replaces the disk, and one only touched leaves it alone" {
  disk="$(sha256sum build/solibre.img)"
  touch src/org.solibre.display/display.kdl
  run build
  [[ "${output}" != *"sh scripts/mkdisk.sh"* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
  run build
  no_steps

  printf 'display scale=1\n' >src/org.solibre.display/display.kdl
  run build

  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build
  no_steps
}

# Covers: scene-workers R57, R58
@test "a startup file that changes in content replaces the disk, and one only touched leaves it alone" {
  disk="$(sha256sum build/solibre.img)"
  touch src/org.solibre.display/startup.kdl
  run build
  [[ "${output}" != *"sh scripts/mkdisk.sh"* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
  run build
  no_steps

  printf 'test-client "Two"\n' >src/org.solibre.display/startup.kdl
  run build

  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build
  no_steps
}

# Covers: console-shell R15
@test "a copied file touched without a change in content rebuilds neither the image nor the disk" {
  disk="$(sha256sum build/solibre.img)"
  touch src/org.libc.musl/manifest.kdl

  run build

  [[ "${status}" -eq 0 ]]
  no_steps
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R13, R15
@test "a component that rebuilds to the same bytes leaves the image and the disk alone" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.libc.musl/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name musl "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R13
@test "a component whose bundle file is gone is built again" {
  rm build/obj/bundles/org.libc.musl/COPYRIGHT

  run build

  [[ "${status}" -eq 0 ]]
  [[ -s build/obj/bundles/org.libc.musl/COPYRIGHT ]]
}

# Covers: console-shell R13, R15
@test "a pinned version that changes remakes its component alone, to the same bytes" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/commands/org.gnu.bash/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name bash "* && "${output}" != *"build --name musl "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R14, R15
@test "a rebuilt musl is followed by Bash, and by no image when the bytes are the same" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.libc.musl/src/.get-version

  run build

  [[ "${output}" == *"build --name musl "* && "${output}" == *"build --name bash "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R15
@test "a copied file of Bash touched without a change in content rebuilds nothing" {
  disk="$(sha256sum build/solibre.img)"
  touch src/org.gnu.bash/profile src/org.gnu.bash/termcap src/org.gnu.bash/manifest.kdl

  run build

  [[ "${status}" -eq 0 ]]
  no_steps
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R15
@test "a copied file of Bash that changes in content rebuilds the image and no component" {
  disk="$(sha256sum build/solibre.img)"
  printf '# changed\n' >>src/org.gnu.bash/profile

  run build

  [[ "${output}" == *mkfs.erofs* ]]
  run grep -cE 'build --name (musl|bash|toybox|kernel-headers) ' <<<"${output}"
  [[ "${output}" -eq 0 ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]
}

# Covers: console-shell R13, R14, R15
@test "a changed toybox config remakes toybox alone, to the same bytes" {
  disk="$(sha256sum build/solibre.img)"
  touch src/net.landley.toybox/config

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name toybox "* ]]
  [[ "${output}" != *"build --name musl "* && "${output}" != *"build --name bash "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: console-shell R14
@test "the kernel's pinned version remakes the kernel headers and toybox, not musl or Bash" {
  touch vendor/kernel/org.kernel.linux/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name kernel-headers "* && "${output}" == *"build --name toybox "* ]]
  [[ "${output}" != *"build --name musl "* && "${output}" != *"build --name bash "* ]]
}

# Covers: console-shell R13
@test "toybox is built again when its list of applets is gone" {
  rm build/obj/toybox-applets

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name toybox "* ]]
  [[ -s build/obj/toybox-applets ]]
}

# Covers: console-shell R20
@test "the image links each applet of the list to toybox" {
  printf 'cat\nls\nwc\n' >build/obj/toybox-applets

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *mkfs.erofs* ]]
  [[ "$(readlink build/obj/edition/commands/net.landley.toybox/wc)" == toybox ]]
}

# Covers: console-shell R20
@test "a link that fails stops the image build, even when a later one works" {
  printf 'cat\ncat\nls\n' >build/obj/toybox-applets

  run build

  [[ "${status}" -ne 0 ]]
  [[ "${output}" != *mkfs.erofs* ]]
}

# Makes an init source include the identities header, so the build sees it.
probe_identity_include() {
  printf '#include <solibre/identities.h>\nint solibre_probe = SOLIBRE_IDENTITY_APP_UID;\n' \
    >>src/org.solibre.init/core/words.c
}

# Makes the identities stamp older than any edit that follows, however fast.
backdate_identities_stamp() {
  touch -d '-10 seconds' build/obj/stamps/identities
}

# Covers: process-identities R2
@test "a changed uid recompiles exactly the objects that include the header" {
  probe_identity_include
  build >/dev/null
  run build
  no_steps
  backdate_identities_stamp
  sed -i 's/uid=102 gid=102/uid=106 gid=102/' config/identities.kdl

  run build

  [[ "${status}" -eq 0 ]]
  # The probe's object, the services step, which names the display's ids, the
  # user step, which names the app's, and the sweep, which names the
  # sweeper's.
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 4 ]]
  [[ "${output}" == *"-c -o build/obj/init/core/words.o "* ]]
  [[ "${output}" == *"-c -o build/obj/init/steps/services.o "* ]]
  [[ "${output}" == *"-c -o build/obj/init/steps/user.o "* ]]
  [[ "${output}" == *"-c -o build/obj/init/sys/sweep.o "* ]]
  run build
  no_steps
}

# Covers: process-identities R2
@test "an edit to the identities file that leaves the header's bytes recompiles nothing" {
  probe_identity_include
  build >/dev/null
  header="$(stat -c %Y build/obj/include/solibre/identities.h)"
  backdate_identities_stamp
  printf '// a comment\n' >>config/identities.kdl

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-m tools.identgen"* ]]
  [[ "${output}" != *" -c -o "* && "${output}" != *mkfs.erofs* ]]
  [[ "$(stat -c %Y build/obj/include/solibre/identities.h)" == "${header}" ]]
  run build
  no_steps
}

# Covers: process-identities R20
@test "a comment edit to the helper recompiles only it, for both builds, and builds no image" {
  disk="$(sha256sum build/solibre.img)"
  check="$(sha256sum build/obj/bundles/org.solibre.sandbox/sandbox-check)"
  printf '/* a comment */\n' >>src/org.solibre.sandbox/core/filter.c

  run build

  [[ "${status}" -eq 0 ]]
  # The init's archive and the worker's, for musl, each compile the file.
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 2 ]]
  [[ "${output}" == *"-c -o build/obj/sandbox/core/filter.o "* ]]
  [[ "${output}" == *"-c -o build/obj/sandbox-musl/core/filter.o "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.sandbox/sandbox-check)" == "${check}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: process-identities R20
@test "a change to the helper's code rebuilds sandbox-check and the image" {
  printf 'const char sandbox_probe[] = "probe";\n' \
    >>src/org.solibre.sandbox/core/filter.c

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-c -o build/obj/sandbox/core/filter.o "* ]]
  [[ "${output}" == *mkfs.erofs* ]]
  run build
  no_steps
}

# Covers: gui-toolchain R33, R35
@test "each font bundle holds its listed files, its manifest and a digest" {
  [[ "$(cat build/obj/bundles/me.rsms.inter/InterVariable.ttf)" == InterVariable.ttf ]]
  [[ -f "build/obj/bundles/io.github.notofonts.noto-sans/NotoSans[wdth,wght].ttf" ]]
  [[ -f build/obj/bundles/com.google.noto-color-emoji/OFL.txt ]]
  [[ -f "build/obj/bundles/com.jetbrains.mono/JetBrainsMono[wght].ttf" ]]
  cmp src/me.rsms.inter/manifest.kdl build/obj/bundles/me.rsms.inter/manifest.kdl
  [[ -s build/obj/digests/font-me.rsms.inter ]]
  [[ -s build/obj/digests/font-io.github.notofonts.noto-sans ]]
}

# Covers: gui-toolchain R14
@test "a font file and a font manifest touched without a change rebuild nothing" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/fonts/me.rsms.inter/src/InterVariable.ttf \
    src/me.rsms.inter/manifest.kdl

  run build

  [[ "${status}" -eq 0 ]]
  no_steps
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: gui-toolchain R14
@test "a font pin or fragment touched without a change in content remakes its bundle alone, to the same bytes" {
  disk="$(sha256sum build/solibre.img)"
  digest="$(stat -c %Y build/obj/digests/font-me.rsms.inter)"
  touch vendor/fonts/me.rsms.inter/src/.get-version src/me.rsms.inter/build.mk

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name font-me.rsms.inter "* ]]
  [[ "${output}" != *"build --name font-com.jetbrains.mono "* ]]
  [[ "${output}" != *"build --name musl "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(stat -c %Y build/obj/digests/font-me.rsms.inter)" == "${digest}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "a font that changes in content changes its digest alone" {
  inter="$(sha256sum build/obj/digests/font-me.rsms.inter)"
  mono="$(sha256sum build/obj/digests/font-com.jetbrains.mono)"
  printf 'new design\n' >vendor/fonts/me.rsms.inter/src/InterVariable.ttf
  repin vendor/fonts/me.rsms.inter

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(cat build/obj/bundles/me.rsms.inter/InterVariable.ttf)" == "new design" ]]
  [[ "$(sha256sum build/obj/digests/font-me.rsms.inter)" != "${inter}" ]]
  [[ "$(sha256sum build/obj/digests/font-com.jetbrains.mono)" == "${mono}" ]]
}

# Covers: gui-toolchain R33, R36
@test "the edition holds each font bundle's listed files and its manifest, a name with brackets included" {
  stage=build/obj/edition/fonts
  [[ "$(stat -c %a "${stage}")" == 755 ]]
  [[ "$(stat -c %a "${stage}/me.rsms.inter")" == 755 ]]
  [[ "$(stat -c %a "${stage}/me.rsms.inter/InterVariable.ttf")" == 644 ]]
  cmp build/obj/bundles/me.rsms.inter/InterVariable.ttf "${stage}/me.rsms.inter/InterVariable.ttf"
  cmp src/me.rsms.inter/manifest.kdl "${stage}/me.rsms.inter/manifest.kdl"
  run find "${stage}/io.github.notofonts.noto-sans" -name '*[[]*' -type f
  [[ "$(wc -l <<<"${output}")" -ge 2 ]]
  run find "${stage}" -type f
  local fonts=(build/obj/bundles/me.rsms.inter build/obj/bundles/com.jetbrains.mono
    build/obj/bundles/com.google.noto-color-emoji
    build/obj/bundles/io.github.notofonts.noto-sans)
  [[ "$(wc -l <<<"${output}")" -eq "$(find "${fonts[@]}" -type f | wc -l)" ]]
}

# Covers: gui-toolchain R14, R33
@test "a font that changes in content rebuilds the image alone, and one touched without a change nothing" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/fonts/me.rsms.inter/src/InterVariable.ttf vendor/fonts/me.rsms.inter/src/.get-version
  run build
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  printf 'new design\n' >vendor/fonts/me.rsms.inter/src/InterVariable.ttf
  repin vendor/fonts/me.rsms.inter
  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *mkfs.erofs* ]]
  [[ "${output}" != *"build --name freetype "* && "${output}" != *"build --name libinput "* ]]
  [[ "$(cat build/obj/edition/fonts/me.rsms.inter/InterVariable.ttf)" == "new design" ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]
}

# Covers: gui-toolchain R37
@test "the edition's xkb folder holds the keymap data with its links followed, COPYING and the image's modes" {
  xkb=build/obj/edition/libraries/org.xkbcommon/0/xkb
  [[ "$(stat -c %a "${xkb}")" == 755 ]]
  [[ "$(stat -c %a "${xkb}/rules")" == 755 ]]
  [[ "$(stat -c %a "${xkb}/rules/base")" == 644 ]]
  [[ ! -L "${xkb}/rules/evdev" ]]
  [[ "$(cat "${xkb}/rules/evdev")" == base ]]
  [[ "$(cat "${xkb}/COPYING")" == COPYING ]]
  run find "${xkb}" -type l
  [[ -z "${output}" ]]
}

# Covers: gui-toolchain R14, R37
@test "keymap data that changes rebuilds the image and no library" {
  disk="$(sha256sum build/solibre.img)"
  printf 'more' >>vendor/libraries/org.freedesktop.xkeyboard-config/src/symbols/us
  repin vendor/libraries/org.freedesktop.xkeyboard-config

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *mkfs.erofs* ]]
  [[ "${output}" != *"build --name xkbcommon "* ]]
  [[ "$(cat build/obj/edition/libraries/org.xkbcommon/0/xkb/symbols/us)" == usmore ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]
}

# Covers: gui-toolchain R14, R33
@test "a name dropped from a font list is removed from the bundle folder" {
  digest="$(sha256sum build/obj/digests/font-me.rsms.inter)"
  grep -v 'InterVariable-Italic.ttf' src/me.rsms.inter/build.mk \
    >build.mk.new
  mv build.mk.new src/me.rsms.inter/build.mk

  run build

  [[ "${status}" -eq 0 ]]
  [[ ! -e build/obj/bundles/me.rsms.inter/InterVariable-Italic.ttf ]]
  [[ -e build/obj/bundles/me.rsms.inter/InterVariable.ttf ]]
  [[ -e build/obj/bundles/me.rsms.inter/manifest.kdl ]]
  [[ "$(sha256sum build/obj/digests/font-me.rsms.inter)" != "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "a font bundle whose digest is gone is built again" {
  rm build/obj/digests/font-com.jetbrains.mono

  run build

  [[ "${status}" -eq 0 ]]
  [[ -s build/obj/digests/font-com.jetbrains.mono ]]
}

# The files the toolchain's stamp and digest read are the sysroot's, the three
# settings files and the link flags, so a change of any one changes the digest.
sysroot=build/obj/toolchain/sysroot

# Covers: gui-toolchain R1, R40
@test "the toolchain's sysroot holds musl's headers and library, the kernel's headers and the GCC files" {
  [[ -f "${sysroot}/usr/include/musl.h" ]]
  [[ -f "${sysroot}/usr/include/linux/stand-in.h" ]]
  [[ -f "${sysroot}/usr/lib/libc.so" ]]
  [[ ! -e "${sysroot}/usr/lib/musl-gcc.specs" ]]
  gcc_folder="$(echo "${sysroot}"/usr/lib/gcc/x86_64-linux-musl/*)"
  for file in crtbegin.o crtbeginS.o crtendS.o libgcc.a libgcc_eh.a; do
    [[ -f "${gcc_folder}/${file}" ]]
  done
}

# Covers: gui-toolchain R1, R40
@test "the target's settings files name the triple, the sysroot, the GCC folder and the runtime" {
  config=build/obj/settings
  grep -qxF -- '--target=x86_64-linux-musl' "${config}/target-c.cfg"
  grep -qxF -- "--sysroot=${PWD}/${sysroot}" "${config}/target-c.cfg"
  grep -q -- '^--gcc-install-dir=.*/usr/lib/gcc/x86_64-linux-musl/' "${config}/target-c.cfg"
  grep -qxF -- '-rtlib=libgcc' "${config}/target-c.cfg"
  grep -qxF -- '@target-c.cfg' "${config}/target-cxx.cfg"
  grep -qxF -- '-nostdinc++' "${config}/target-cxx.cfg"
  grep -q -- '^-isystem .*/libcxx/prefix/include/c++/v1$' "${config}/target-cxx.cfg"
  grep -q -- '^-L.*/libcxx/prefix/lib$' "${config}/target-cxx.cfg"
  grep -qxF -- "cpu_family = 'x86_64'" "${config}/meson-cross.ini"
  grep -qxF -- 'needs_exe_wrapper = true' "${config}/meson-cross.ini"
}

# Covers: gui-toolchain R14, R40
@test "a toolchain remade to the same bytes keeps its digest and rebuilds nothing after it" {
  digest="$(sha256sum build/obj/digests/toolchain)"
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.libc.musl/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name toolchain "* ]]
  [[ "$(sha256sum build/obj/digests/toolchain)" == "${digest}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: gui-toolchain R14, R40
@test "an edit of the link flags changes the toolchain's digest" {
  digest="$(sha256sum build/obj/digests/toolchain)"

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/digests/toolchain)" != "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "a changed toolchain file changes the digest, and a deleted digest is made again" {
  digest="$(sha256sum build/obj/digests/toolchain)"
  rm build/obj/digests/toolchain

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/digests/toolchain)" == "${digest}" ]]
  printf '\ttouch $(INSTALL_HDR_PATH)/include/linux/another.h\n' \
    >>vendor/kernel/org.kernel.linux/src/Makefile
  repin vendor/kernel/org.kernel.linux

  run build

  [[ "$(sha256sum build/obj/digests/toolchain)" != "${digest}" ]]
}

# Covers: gui-toolchain R5, R35
@test "the C++ runtime's bundle holds the library, the licence, the manifest and a digest" {
  bundle=build/obj/bundles/org.llvm.libcxx
  [[ -f "${bundle}/libc++.so.1" ]]
  [[ "$(cat "${bundle}/LICENSE.TXT")" == licence ]]
  cmp src/org.llvm.libcxx/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/libcxx ]]
  [[ -f build/obj/libcxx/prefix/include/c++/v1/vector ]]
}

# Covers: gui-toolchain R14
@test "a musl rebuilt to the same bytes leaves libc++ alone" {
  digest="$(sha256sum build/obj/digests/libcxx)"
  touch vendor/libraries/org.libc.musl/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name toolchain "* ]]
  [[ "${output}" != *"build --name libcxx "* ]]
  [[ "$(sha256sum build/obj/digests/libcxx)" == "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "a musl that changes a header remakes the toolchain, and libc++ after it" {
  digest="$(sha256sum build/obj/digests/libcxx)"
  printf 'printf '"'"'\\ttouch $(DESTDIR)%%s/include/more.h\\n'"'"' "${prefix}" >>Makefile\n' \
    >>vendor/libraries/org.libc.musl/src/configure
  repin vendor/libraries/org.libc.musl

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name toolchain "* ]]
  [[ "${output}" == *"build --name libcxx "* ]]
  [[ -f build/obj/toolchain/sysroot/usr/include/more.h ]]
}

# Covers: gui-toolchain R14
@test "a link-flag edit, a header of the kernel and libc++'s own pin and settings each remake libc++" {
  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name libcxx "* ]]

  printf '\ttouch $(INSTALL_HDR_PATH)/include/linux/another.h\n' \
    >>vendor/kernel/org.kernel.linux/src/Makefile
  repin vendor/kernel/org.kernel.linux
  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name libcxx "* ]]

  repin vendor/libraries/org.llvm.libcxx
  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name libcxx "* ]]

  touch src/org.llvm.libcxx/build.mk
  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name libcxx "* ]]
}

# Covers: gui-toolchain R14
@test "a libc++ remade to the same bytes keeps its digest and rebuilds no image" {
  digest="$(sha256sum build/obj/digests/libcxx)"
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.llvm.libcxx/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name libcxx "* ]]
  [[ "${output}" != *"build --name toolchain "* ]]
  [[ "${output}" != *mkfs.erofs* ]]
  [[ "$(sha256sum build/obj/digests/libcxx)" == "${digest}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: gui-toolchain R14
@test "a changed libc++ header changes its digest, and a deleted library or digest is made again" {
  digest="$(sha256sum build/obj/digests/libcxx)"
  rm build/obj/bundles/org.llvm.libcxx/libc++.so.1
  run build
  [[ "${status}" -eq 0 && -f build/obj/bundles/org.llvm.libcxx/libc++.so.1 ]]

  rm build/obj/digests/libcxx
  run build
  [[ "${status}" -eq 0 && -s build/obj/digests/libcxx ]]
  [[ "$(sha256sum build/obj/digests/libcxx)" == "${digest}" ]]

  sed -i 's|include/c++/v1/vector|include/c++/v1/vector ${prefix}/include/c++/v1/array|' \
    vendor/libraries/org.llvm.libcxx/src/runtimes/CMakeLists.txt
  repin vendor/libraries/org.llvm.libcxx
  run build
  [[ "$(sha256sum build/obj/digests/libcxx)" != "${digest}" ]]
}

# Covers: gui-toolchain R46
@test "a build never makes the native C++ runtime, and its goal makes it once" {
  [[ ! -e build/obj/libcxx-native ]]

  run make -s _libcxx-native
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/libcxx-native/prefix/include/c++/v1/vector ]]
  [[ -f build/obj/libcxx-native/prefix/lib/libc++.so.1 ]]
  grep -qxF -- '-nostdinc++' build/obj/settings/native-cxx.cfg
  grep -q -- '^-isystem .*/libcxx-native/prefix/include/c++/v1$' build/obj/settings/native-cxx.cfg
  grep -q -- '^-L.*/libcxx-native/prefix/lib$' build/obj/settings/native-cxx.cfg

  run make _libcxx-native
  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"--name libcxx-native"* ]]
}

# Covers: gui-toolchain R14, R46
@test "the native runtime is remade by its pin and its fragment, not by the toolchain" {
  make -s _libcxx-native
  build >/dev/null

  touch vendor/libraries/org.llvm.libcxx/src/.get-version
  run make _libcxx-native
  [[ "${output}" == *"--name libcxx-native"* ]]

  touch src/org.llvm.libcxx/build.mk
  run make _libcxx-native
  [[ "${output}" == *"--name libcxx-native"* ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  run make _libcxx-native
  [[ "${output}" != *"--name libcxx-native"* ]]
}

# Covers: gui-toolchain R46
@test "a build with the native runtime made leaves the image and its digests alone" {
  disk="$(sha256sum build/solibre.img)"
  make -s _libcxx-native

  run build

  [[ "${status}" -eq 0 ]]
  no_steps
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]
}

# Covers: gui-toolchain R6, R35, R34
@test "FreeType's bundle holds its library, both licences, its manifest and a digest" {
  bundle=build/obj/bundles/org.freetype
  [[ -f "${bundle}/libfreetype.so.6" ]]
  [[ "$(cat "${bundle}/LICENSE.TXT")" == LICENSE.TXT ]]
  [[ "$(cat "${bundle}/FTL.TXT")" == FTL.TXT ]]
  cmp src/org.freetype/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/freetype ]]
  [[ -f build/obj/freetype/prefix/include/stand_in.h ]]
  [[ ! -e build/obj/freetype/prefix/stage ]]
}

# Covers: gui-toolchain R14, R15
@test "a FreeType remade to the same bytes changes no digest and rebuilds no image" {
  digest="$(sha256sum build/obj/digests/freetype)"
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.freetype/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name freetype "* ]]
  [[ "$(sha256sum build/obj/digests/freetype)" == "${digest}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  no_steps
}

# Covers: gui-toolchain R15, R35, R36, R37
@test "the edition holds each library bundle at its place, with its library, licences, manifest and quirks" {
  stage=build/obj/edition/libraries
  [[ "$(stat -c %a "${stage}/org.freetype/6/libfreetype.so.6")" == 755 ]]
  [[ "$(stat -c %a "${stage}/org.freetype/6/FTL.TXT")" == 644 ]]
  [[ "$(cat "${stage}/org.freetype/6/LICENSE.TXT")" == LICENSE.TXT ]]
  cmp src/org.xkbcommon/manifest.kdl "${stage}/org.xkbcommon/0/manifest.kdl"
  [[ -f "${stage}/org.llvm.libcxx/1/libc++.so.1" ]]
  [[ -f "${stage}/org.solibre.udev/1/libudev.so.1" ]]
  [[ -f "${stage}/org.bitmath.mtdev/1/libmtdev.so.1" ]]
  [[ "$(stat -c %a "${stage}/org.freedesktop.libinput/10/libinput")" == 755 ]]
  [[ "$(stat -c %a "${stage}/org.freedesktop.libinput/10/libinput/50-system-dell.quirks")" == 644 ]]
  [[ "$(cat "${stage}/org.freedesktop.libinput/10/libinput/50-system-dell.quirks")" == system ]]
}

# Covers: gui-toolchain R14, R36
@test "a library with new bytes rebuilds the image and the disk, and one remade to the same bytes does not" {
  disk="$(sha256sum build/solibre.img)"
  touch vendor/libraries/org.freetype/src/.get-version
  run build
  [[ "${output}" != *mkfs.erofs* ]]

  printf 'int more(void) { return 2; }\n' >>vendor/libraries/org.freetype/src/stand_in.c
  repin vendor/libraries/org.freetype
  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *mkfs.erofs* ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]
  cmp build/obj/bundles/org.freetype/libfreetype.so.6 \
    build/obj/edition/libraries/org.freetype/6/libfreetype.so.6
}

# Covers: gui-toolchain R14
@test "a library follows the toolchain's and libc++'s digests, not their remakes to the same bytes" {
  touch vendor/libraries/org.llvm.libcxx/src/.get-version
  run build
  [[ "${output}" != *"build --name freetype "* ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name freetype "* ]]
}

# Covers: gui-toolchain R14
@test "a deleted library, licence or digest of FreeType is made again" {
  rm build/obj/bundles/org.freetype/libfreetype.so.6 build/obj/bundles/org.freetype/FTL.TXT
  run build
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/bundles/org.freetype/libfreetype.so.6 ]]
  [[ -f build/obj/bundles/org.freetype/FTL.TXT ]]

  rm build/obj/digests/freetype
  run build
  [[ "${status}" -eq 0 && -s build/obj/digests/freetype ]]
}

# Covers: gui-toolchain R14
@test "a libc++ header that changes remakes FreeType" {
  sed -i 's|include/c++/v1/vector|include/c++/v1/vector ${prefix}/include/c++/v1/array|' \
    vendor/libraries/org.llvm.libcxx/src/runtimes/CMakeLists.txt
  repin vendor/libraries/org.llvm.libcxx

  run build

  [[ "${output}" == *"build --name freetype "* ]]
}

# Covers: gui-toolchain R6, R14
@test "HarfBuzz is built against FreeType's prefix alone and its bundle holds its files" {
  bundle=build/obj/bundles/io.github.harfbuzz
  [[ -f "${bundle}/libharfbuzz.so.0" ]]
  [[ "$(cat "${bundle}/COPYING")" == COPYING ]]
  cmp src/io.github.harfbuzz/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/harfbuzz ]]
  readelf -d "${bundle}/libharfbuzz.so.0" | grep -q 'NEEDED.*libfreetype.so.6'
  readelf -d "${bundle}/libharfbuzz.so.0" \
    | grep -qE 'RUNPATH.*\[/system/current/libraries/org.freetype/6\]'
  [[ "$(readelf -d "${bundle}/libharfbuzz.so.0" | grep -c 'build/obj')" -eq 0 ]]
}

# Covers: gui-toolchain R14
@test "a FreeType that changes remakes HarfBuzz, and one remade to the same bytes does not" {
  touch vendor/libraries/org.freetype/src/.get-version
  run build
  [[ "${output}" == *"build --name freetype "* ]]
  [[ "${output}" != *"build --name harfbuzz "* ]]

  printf 'int more(void) { return 2; }\n' \
    >>vendor/libraries/org.freetype/src/stand_in.c
  repin vendor/libraries/org.freetype
  run build
  [[ "${output}" == *"build --name harfbuzz "* ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "a libc++ header that changes remakes HarfBuzz" {
  sed -i 's|include/c++/v1/vector|include/c++/v1/vector ${prefix}/include/c++/v1/array|' \
    vendor/libraries/org.llvm.libcxx/src/runtimes/CMakeLists.txt
  repin vendor/libraries/org.llvm.libcxx

  run build

  [[ "${output}" == *"build --name harfbuzz "* ]]
}

# Covers: gui-toolchain R6
@test "HarfBuzz's C++ link takes -nostdlib++ and its C link does not" {
  grep -qxF -- '-nostdlib++' <(tr ' ' '\n' <build/obj/settings/harfbuzz)
  [[ "$(tr ' ' '\n' <build/obj/settings/freetype | grep -cxF -- '-nostdlib++')" -eq 0 ]]
}

# Covers: gui-toolchain R11, R14
@test "libevdev's bundle holds its library, its licence, its manifest and a digest" {
  bundle=build/obj/bundles/org.freedesktop.libevdev
  [[ -f "${bundle}/libevdev.so.2" ]]
  [[ "$(cat "${bundle}/COPYING")" == COPYING ]]
  cmp src/org.freedesktop.libevdev/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/libevdev ]]
}

# Covers: gui-toolchain R6, R11
@test "mtdev is configured out of tree for the GNU triple with the target compiler" {
  args=build/obj/mtdev/prefix/configure.args
  [[ "$(head -n 1 "${args}")" == "${STORE}/stage/"*"/build" ]]
  grep -qxF -- '--host=x86_64-linux-gnu' "${args}"
  grep -qxF -- '--disable-static' "${args}"
  grep -qxF -- "--prefix=${PWD}/build/obj/mtdev/prefix" "${args}"
  grep -qxF -- "LD=$(command -v x86_64-linux-gnu-ld)" "${args}"
  grep -q -- "^CC=clang-18 --config=${PWD}/build/obj/settings/target-c.cfg -Qunused-arguments .*--ld-path=" "${args}"
}

# Covers: gui-toolchain R11, R14
@test "mtdev's bundle holds its library, its licence, its manifest and a digest" {
  bundle=build/obj/bundles/org.bitmath.mtdev
  [[ "$(cat "${bundle}/libmtdev.so.1")" == mtdev ]]
  [[ "$(cat "${bundle}/COPYING")" == COPYING ]]
  cmp src/org.bitmath.mtdev/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/mtdev ]]
}

# Covers: gui-toolchain R14
@test "an mtdev remade to the same bytes changes no digest, and a changed toolchain remakes it" {
  digest="$(sha256sum build/obj/digests/mtdev)"
  touch vendor/libraries/org.bitmath.mtdev/src/.get-version
  run build
  [[ "${output}" == *"build --name mtdev "* ]]
  [[ "$(sha256sum build/obj/digests/mtdev)" == "${digest}" ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name mtdev "* ]]
}

# Covers: desktop R43, R61
@test "a build runs no rasterising when nothing changed, and an edited SVG rerasterises only its own two rasters" {
  [[ -s build/obj/bundles/org.solibre.demo/icons/demo-1x.pam ]]
  [[ -s build/obj/bundles/org.solibre.demo/icons/demo-2x.pam ]]

  run build
  [[ "${output}" != *rsvg-convert* && "${output}" != *tools.icongen* ]]

  edited_svg_rerasterises_its_two_rasters_alone src/org.solibre.demo/icons/demo.svg
}

# Covers: text-editor R32
@test "a build with nothing changed runs no step of Text Editor or its icon, and an edited SVG of it rerasterises its two rasters alone" {
  [[ -s build/obj/bundles/org.solibre.text-editor/icons/text-editor-1x.pam ]]
  [[ -s build/obj/bundles/org.solibre.text-editor/icons/text-editor-2x.pam ]]

  run build
  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *rsvg-convert* && "${output}" != *tools.icongen* ]]
  no_steps

  edited_svg_rerasterises_its_two_rasters_alone src/org.solibre.text-editor/icons/text-editor.svg
  no_steps
}

# Covers: desktop R43, R45
@test "the desktop's, Files' and the demo's icons rasterise to PAM files of the sizes of their SVGs, once" {
  local icons=(org.solibre.desktop/app:48 org.solibre.files/files:48
    org.solibre.files/folder:16 org.solibre.files/document:16
    org.solibre.demo/demo:48 org.solibre.text-editor/text-editor:48)
  local entry bundle name side goals=() file

  for entry in "${icons[@]}"; do
    bundle="${entry%%/*}"
    name="${entry#*/}"
    name="${name%%:*}"
    goals+=("build/obj/bundles/${bundle}/icons/${name}-1x.pam"
      "build/obj/bundles/${bundle}/icons/${name}-2x.pam")
    [[ "$(grep -c '<text' "src/${bundle}/icons/${name}.svg")" -eq 0 ]]
  done
  run build "${goals[@]}"
  [[ "${status}" -eq 0 ]]
  for entry in "${icons[@]}"; do
    bundle="${entry%%/*}"
    name="${entry#*/}"
    side="${name##*:}"
    name="${name%%:*}"
    file="build/obj/bundles/${bundle}/icons/${name}-1x.pam"
    [[ "$(head -n 2 "${file}" | tail -n 1)" == "WIDTH ${side}" ]]
    file="build/obj/bundles/${bundle}/icons/${name}-2x.pam"
    [[ "$(head -n 2 "${file}" | tail -n 1)" == "WIDTH $((side * 2))" ]]
  done

  run build "${goals[@]}"
  [[ "${output}" != *rsvg-convert* ]]
}

# Covers: toolkit-demo R7
@test "libunibreak is configured out of tree for the GNU triple with the target compiler" {
  args=build/obj/libunibreak/prefix/configure.args
  [[ "$(head -n 1 "${args}")" == "${STORE}/stage/"*"/build" ]]
  grep -qxF -- '--host=x86_64-linux-gnu' "${args}"
  grep -qxF -- '--disable-static' "${args}"
  grep -qxF -- "--prefix=${PWD}/build/obj/libunibreak/prefix" "${args}"
  grep -q -- "^CC=clang-18 --config=${PWD}/build/obj/settings/target-c.cfg -Qunused-arguments .*--ld-path=" "${args}"
}

# Covers: toolkit-demo R7
@test "libunibreak's and SheenBidi's bundles hold their library, licence, manifest and a digest" {
  bundle=build/obj/bundles/io.github.adah1972.libunibreak
  [[ "$(head -c 4 "${bundle}/libunibreak.so.6" | tail -c 3)" == ELF ]]
  [[ "$(cat "${bundle}/LICENCE")" == LICENCE ]]
  cmp src/io.github.adah1972.libunibreak/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/libunibreak ]]
  bundle=build/obj/bundles/io.github.tehreer.sheenbidi
  [[ -f "${bundle}/libSheenBidi.so.3" ]]
  [[ "$(cat "${bundle}/LICENSE")" == LICENSE ]]
  cmp src/io.github.tehreer.sheenbidi/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/sheenbidi ]]
  [[ -f build/obj/sheenbidi/prefix/include/SheenBidi/SheenBidi.h ]]
}

# Covers: toolkit-demo R7
@test "SheenBidi's unity source is compiled with the toolchain into a library named libSheenBidi.so.3" {
  run readelf -d build/obj/bundles/io.github.tehreer.sheenbidi/libSheenBidi.so.3
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"Library soname: [libSheenBidi.so.3]"* ]]
}

# Covers: toolkit-demo R7, R62
@test "a libunibreak or SheenBidi remade to the same bytes changes no digest, and a changed toolchain remakes both" {
  digests="$(sha256sum build/obj/digests/libunibreak build/obj/digests/sheenbidi)"
  touch vendor/libraries/io.github.adah1972.libunibreak/src/.get-version \
    vendor/libraries/io.github.tehreer.sheenbidi/src/.get-version
  run build
  [[ "${output}" == *"build --name libunibreak "* ]]
  [[ "${output}" == *"build --name sheenbidi "* ]]
  [[ "$(sha256sum build/obj/digests/libunibreak build/obj/digests/sheenbidi)" == "${digests}" ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "${output}" == *"build --name libunibreak "* ]]
  [[ "${output}" == *"build --name sheenbidi "* ]]
}

# Covers: toolkit-demo R7, R62
@test "a build never makes the native Unicode libraries, and their goal makes them once" {
  [[ ! -e build/obj/libunibreak-native && ! -e build/obj/sheenbidi-native ]]

  run make -s _unicode-native

  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/libunibreak-native/prefix/lib/libunibreak.a ]]
  [[ -f build/obj/sheenbidi-native/prefix/lib/libSheenBidi.a ]]

  run make _unicode-native

  [[ "${output}" != *"--name libunibreak-native"* ]]
  [[ "${output}" != *"--name sheenbidi-native"* ]]
}

# Covers: gui-toolchain R11, R12, R14
@test "xkbcommon's bundle holds its library, its licence, its manifest and a digest" {
  bundle=build/obj/bundles/org.xkbcommon
  [[ -f "${bundle}/libxkbcommon.so.0" ]]
  [[ "$(cat "${bundle}/LICENSE")" == LICENSE ]]
  cmp src/org.xkbcommon/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/xkbcommon ]]
}

# Covers: gui-toolchain R11, R12
@test "xkbcommon's settings name the config root, both extension paths, the extra path and the X locale root from the hierarchy" {
  words="$(tr ' ' '\n' <build/obj/settings/xkbcommon)"
  for option in \
    --datadir=/system/current/libraries/org.xkbcommon/0 \
    -Dxkb-config-root=/system/current/libraries/org.xkbcommon/0/xkb \
    -Dxkb-config-versioned-extensions-path=/library/settings/machine/org.xkbcommon/xkb.d \
    -Dxkb-config-unversioned-extensions-path=/library/settings/machine/org.xkbcommon/xkb-unversioned.d \
    -Dxkb-config-extra-path=/library/settings/machine/org.xkbcommon \
    -Dx-locale-root=/system/current/libraries/org.xkbcommon/0/locale \
    -Ddefault-rules=evdev -Ddefault-model=pc105 -Ddefault-layout=us \
    -Denable-x11=false -Denable-wayland=false -Denable-xkbregistry=false \
    -Denable-tools=false -Denable-docs=false; do
    grep -qxF -- "${option}" <<<"${words}"
  done
}

# Covers: gui-toolchain R14, R37
@test "the keymap data is synced into the xkbcommon bundle with its symlinks followed, and has a digest" {
  tree=build/obj/bundles/org.xkbcommon/xkb
  [[ "$(cat "${tree}/rules/base")" == base ]]
  [[ ! -L "${tree}/rules/evdev" && "$(cat "${tree}/rules/evdev")" == base ]]
  [[ "$(cat "${tree}/symbols/us")" == us ]]
  [[ "$(cat "${tree}/COPYING")" == COPYING ]]
  [[ "$(grep -c . build/obj/digests/xkb-data)" -eq 4 ]]
  grep -q ' ./rules/evdev$' build/obj/digests/xkb-data
}

# Covers: gui-toolchain R14, R37
@test "keymap data that changes changes its digest, and a file it drops leaves the bundle" {
  digest="$(sha256sum build/obj/digests/xkb-data)"
  printf 'stale' >build/obj/bundles/org.xkbcommon/xkb/stale
  touch vendor/libraries/org.freedesktop.xkeyboard-config/src/.get-version

  run build

  [[ "${output}" == *"build --name xkeyboard-config "* ]]
  [[ ! -e build/obj/bundles/org.xkbcommon/xkb/stale ]]
  [[ "$(sha256sum build/obj/digests/xkb-data)" == "${digest}" ]]

  printf 'more' >>vendor/libraries/org.freedesktop.xkeyboard-config/src/symbols/us
  repin vendor/libraries/org.freedesktop.xkeyboard-config
  run build
  [[ "$(sha256sum build/obj/digests/xkb-data)" != "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "the keymap data and libxkbcommon.so.0 are remade apart" {
  library="$(sha256sum build/obj/bundles/org.xkbcommon/libxkbcommon.so.0)"
  touch vendor/libraries/org.freedesktop.xkeyboard-config/src/.get-version
  run build
  [[ "${output}" == *"build --name xkeyboard-config "* ]]
  [[ "${output}" != *"build --name xkbcommon "* ]]

  touch vendor/libraries/org.xkbcommon/src/.get-version
  run build
  [[ "${output}" == *"build --name xkbcommon "* ]]
  [[ "${output}" != *"build --name xkeyboard-config "* ]]
  [[ "$(sha256sum build/obj/bundles/org.xkbcommon/libxkbcommon.so.0)" == "${library}" ]]
}

# Covers: gui-toolchain R14
@test "a deleted keymap digest is made again" {
  digest="$(sha256sum build/obj/digests/xkb-data)"
  rm build/obj/digests/xkb-data

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/digests/xkb-data)" == "${digest}" ]]
}

# Covers: gui-toolchain R1, R14, R17
@test "our libudev's bundle holds its library, its manifest and a digest, and its prefix what libinput builds against" {
  bundle=build/obj/bundles/org.solibre.udev
  prefix=build/obj/udev/prefix
  [[ -f "${bundle}/libudev.so.1" ]]
  cmp src/org.solibre.udev/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/udev ]]
  cmp src/org.solibre.udev/libudev.h "${prefix}/include/libudev.h"
  cmp "${bundle}/libudev.so.1" "${prefix}/lib/libudev.so.1"
  [[ "$(readlink "${prefix}/lib/libudev.so")" == libudev.so.1 ]]
  grep -qx 'Version: 258' "${prefix}/lib/pkgconfig/libudev.pc"
  grep -qx "prefix=${TREE}/${prefix}" "${prefix}/lib/pkgconfig/libudev.pc"
  readelf -d "${bundle}/libudev.so.1" | grep -q 'SONAME.*\[libudev.so.1\]'
  readelf -d "${bundle}/libudev.so.1" \
    | grep -qE 'RUNPATH.*\[/system/current/libraries/org.llvm.libcxx/1\]'
  [[ "$(readelf -d "${bundle}/libudev.so.1" | grep -c "${TREE}")" -eq 0 ]]
}

# Covers: gui-toolchain R1, R17
@test "our libudev exports the names its version script lists and hides the rest" {
  run nm -D --defined-only build/obj/bundles/org.solibre.udev/libudev.so.1

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *" T udev_new"* ]]
  [[ "${output}" != *StandInHidden* ]]
  [[ "$(wc -l <<<"${output}")" -eq 1 ]]
}

# Covers: gui-toolchain R1, R2
@test "our libudev's objects are position-independent with hidden symbols, built with the C++ flags" {
  flags="$(cat build/obj/udev-flags)"

  for flag in -fPIC -fvisibility=hidden -std=c++23 -fno-exceptions -fno-rtti \
    -Wall -Werror -O2 -Isrc/org.solibre.udev -Ibuild/obj/include; do
    [[ " ${flags} " == *" ${flag} "* ]]
  done
  [[ -f build/obj/udev/core/stand_in.key && -f build/obj/udev/core/stand_in.d ]]
}

# Covers: gui-toolchain R14
@test "a touched libudev source recompiles its object and relinks to the same bytes, leaving the image alone" {
  library="$(sha256sum build/obj/bundles/org.solibre.udev/libudev.so.1)"
  digest="$(sha256sum build/obj/digests/udev)"
  disk="$(sha256sum build/solibre.img)"
  touch src/org.solibre.udev/core/stand_in.cc

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/udev/core/stand_in.o "* ]]
  [[ "${output}" == *"-Wl,--version-script=src/org.solibre.udev/libudev.map"* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.udev/libudev.so.1)" == "${library}" ]]
  [[ "$(sha256sum build/obj/digests/udev)" == "${digest}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "an edit of the version script or the header relinks our libudev without compiling" {
  digest="$(sha256sum build/obj/digests/udev)"
  printf '/* edited */\n' >>src/org.solibre.udev/libudev.map

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 0 ]]
  [[ "${output}" == *"-Wl,--version-script="* ]]

  printf '/* edited */\n' >>src/org.solibre.udev/libudev.h
  run build
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 0 ]]
  grep -qF '/* edited */' build/obj/udev/prefix/include/libudev.h
  [[ "$(sha256sum build/obj/digests/udev)" != "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "an edit of libudev's fragment relinks our libudev without compiling" {
  printf '# edited\n' >>src/org.solibre.udev/build.mk

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 0 ]]
  [[ "${output}" == *"-Wl,--version-script="* ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "our libudev follows the toolchain's and libc++'s digests, not their remakes to the same bytes" {
  touch vendor/libraries/org.llvm.libcxx/src/.get-version
  run build
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 0 ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 2 ]]
}

# Covers: gui-toolchain R14
@test "a libc++ header that changes recompiles and relinks our libudev" {
  sed -i 's|include/c++/v1/vector|include/c++/v1/vector ${prefix}/include/c++/v1/array|' \
    vendor/libraries/org.llvm.libcxx/src/runtimes/CMakeLists.txt
  repin vendor/libraries/org.llvm.libcxx

  run build

  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/udev/')" -eq 2 ]]
  [[ "${output}" == *"--version-script=src/org.solibre.udev/libudev.map"* ]]
}

# Covers: gui-toolchain R14
@test "a deleted library or digest of our libudev is made again" {
  rm build/obj/bundles/org.solibre.udev/libudev.so.1
  run build
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/bundles/org.solibre.udev/libudev.so.1 ]]

  rm build/obj/digests/udev
  run build
  [[ "${status}" -eq 0 && -s build/obj/digests/udev ]]
}

# Covers: gui-toolchain R14
@test "a changed export changes our libudev's digest" {
  digest="$(sha256sum build/obj/digests/udev)"
  printf 'extern "C" __attribute__((visibility("default"))) int udev_ref(void) { return 3; }\n' \
    >>src/org.solibre.udev/core/stand_in.cc

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/digests/udev)" != "${digest}" ]]
  nm -D --defined-only build/obj/bundles/org.solibre.udev/libudev.so.1 \
    | grep -q ' T udev_ref'
}

# Runs the check of libudev's imports, with the build's own options.
udev_imports() {
  make _udev-imports -o build/obj/stamps/kernel \
    UDEV_LINK_LIBS=-nostdlib 2>&1
}

# Covers: gui-toolchain R17
@test "the imports check passes our libudev and fails it once it imports stdio" {
  run udev_imports
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"check-udev-imports.sh x86_64-linux-gnu-nm build/obj/bundles/org.solibre.udev/libudev.so.1"* ]]

  printf 'extern "C" int puts(const char *);\nint Loud() { return puts("x"); }\n' \
    >src/org.solibre.udev/sys/hidden.cc
  run udev_imports

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"imports puts"* ]]
}

# Covers: gui-toolchain R11, R12, R14, R28, R37
@test "libinput's bundle holds its library from the folder outside its prefix, its licence, its manifest, its quirks and a digest" {
  bundle=build/obj/bundles/org.freedesktop.libinput
  folder=system/current/libraries/org.freedesktop.libinput/10
  [[ -f "${bundle}/libinput.so.10" ]]
  cmp "${bundle}/libinput.so.10" build/obj/libinput/prefix/libdir/libinput.so.10
  [[ "$(cat "${bundle}/COPYING")" == COPYING ]]
  cmp src/org.freedesktop.libinput/manifest.kdl "${bundle}/manifest.kdl"
  [[ -s build/obj/digests/libinput ]]
  [[ "$(cat "${bundle}/libinput/10-generic-keyboard.quirks")" == generic ]]
  [[ "$(cat "${bundle}/libinput/50-system-dell.quirks")" == system ]]
  [[ -f build/obj/libinput/prefix/include/stand_in.h ]]
  [[ ! -e build/obj/libinput/prefix/lib/libinput.so.10 ]]
  [[ ! -e "build/obj/libinput/prefix/${folder}" ]]
}

# Covers: gui-toolchain R11, R12
@test "libinput's settings name its folders in the hierarchy and switch off what it needs not" {
  settings="$(tr ' ' '\n' <build/obj/settings/libinput)"

  grep -qx -- '--datadir=/system/current/libraries/org.freedesktop.libinput/10' <<<"${settings}"
  grep -qx -- '--libdir=/system/current/libraries/org.freedesktop.libinput/10' <<<"${settings}"
  grep -qx -- '--sysconfdir=/library/settings/machine/org.freedesktop.libinput' <<<"${settings}"
  for option in -Dlibwacom=false -Dlua-plugins=disabled -Ddebug-gui=false \
    -Dtests=false -Dmtdev=true -Ddocumentation=false; do
    grep -qx -- "${option}" <<<"${settings}"
  done
}

# Covers: gui-toolchain R6, R14
@test "libinput is built against the prefixes of its Links alone" {
  touch vendor/libraries/org.freedesktop.libinput/src/.get-version

  run build

  [[ "${status}" -eq 0 ]]
  line="$(grep 'PKG_CONFIG_LIBDIR=' <<<"${output}" | grep libinput)"
  line="PKG_CONFIG_LIBDIR=${line#*PKG_CONFIG_LIBDIR=}"
  [[ "${line}" == "PKG_CONFIG_LIBDIR=${TREE}/build/obj/udev/prefix/lib/pkgconfig:${TREE}/build/obj/libevdev/prefix/lib/pkgconfig:${TREE}/build/obj/mtdev/prefix/lib/pkgconfig "* ]]
  [[ "${line}" == *"--libdir=/system/current/libraries/org.freedesktop.libinput/10"* ]]
  [[ "${line}" == *"-Wl,-rpath-link,${TREE}/build/obj/bundles/org.llvm.libcxx"* ]]
}

# Covers: gui-toolchain R37
@test "a quirks file touched without a change rebuilds nothing, and one that changes is copied alone" {
  quirk=build/obj/bundles/org.freedesktop.libinput/libinput/10-generic-keyboard.quirks
  touch vendor/libraries/org.freedesktop.libinput/src/quirks/10-generic-keyboard.quirks
  library="$(sha256sum build/obj/bundles/org.freedesktop.libinput/libinput.so.10)"
  disk="$(sha256sum build/solibre.img)"

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *"build --name libinput "* ]]

  printf 'changed' >vendor/libraries/org.freedesktop.libinput/src/quirks/10-generic-keyboard.quirks
  run build

  [[ "${output}" != *"build --name libinput "* ]]
  [[ "$(cat "${quirk}")" == changed ]]
  [[ "$(sha256sum build/obj/bundles/org.freedesktop.libinput/libinput.so.10)" == "${library}" ]]
  [[ "$(cat build/obj/edition/libraries/org.freedesktop.libinput/10/libinput/10-generic-keyboard.quirks)" == changed ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]
}

# Covers: gui-toolchain R37
@test "a quirks file the release adds is copied into the bundle" {
  printf 'new' >vendor/libraries/org.freedesktop.libinput/src/quirks/60-new.quirks

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(cat build/obj/bundles/org.freedesktop.libinput/libinput/60-new.quirks)" == new ]]
  [[ "$(cat build/obj/edition/libraries/org.freedesktop.libinput/10/libinput/60-new.quirks)" == new ]]
}

# Covers: gui-toolchain R14
@test "a comment edit in our libudev relinks it and rebuilds neither libinput nor the image" {
  disk="$(sha256sum build/solibre.img)"
  printf '// edited\n' >>src/org.solibre.udev/core/stand_in.cc

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"--version-script="* ]]
  [[ "${output}" != *"build --name libinput "* ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "our libudev with a new export remakes libinput, which is built against it" {
  printf 'extern "C" __attribute__((visibility("default"))) int udev_ref(void) { return 3; }\n' \
    >>src/org.solibre.udev/core/stand_in.cc

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"build --name libinput "* ]]
}

# Covers: gui-toolchain R14
@test "libevdev's and mtdev's digests each remake libinput, and libinput's remake neither" {
  printf 'int more(void) { return 2; }\n' \
    >>vendor/libraries/org.freedesktop.libevdev/src/stand_in.c
  repin vendor/libraries/org.freedesktop.libevdev
  run build
  [[ "${output}" == *"build --name libinput "* ]]

  touch vendor/libraries/org.freedesktop.libinput/src/.get-version
  run build
  [[ "${output}" == *"build --name libinput "* ]]
  [[ "${output}" != *"build --name libevdev "* ]]
  [[ "${output}" != *"build --name mtdev "* ]]
}

# Covers: gui-toolchain R14
@test "a deleted library, quirks file or digest of libinput is made again" {
  rm build/obj/bundles/org.freedesktop.libinput/libinput.so.10
  run build
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/bundles/org.freedesktop.libinput/libinput.so.10 ]]

  rm build/obj/bundles/org.freedesktop.libinput/libinput/50-system-dell.quirks
  run build
  [[ -f build/obj/bundles/org.freedesktop.libinput/libinput/50-system-dell.quirks ]]

  rm build/obj/digests/libinput
  run build
  [[ "${status}" -eq 0 && -s build/obj/digests/libinput ]]
}

# Covers: gui-toolchain R14
@test "new bytes in libinput's library alone change its digest, though the library lies outside its prefix" {
  digest="$(sha256sum build/obj/digests/libinput)"
  tree="$(cd build/obj/libinput/prefix && find include -type f | LC_ALL=C sort | xargs sha256sum)"
  printf 'int more(void) { return 2; }\n' \
    >>vendor/libraries/org.freedesktop.libinput/src/stand_in.c
  repin vendor/libraries/org.freedesktop.libinput

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(cd build/obj/libinput/prefix && find include -type f | LC_ALL=C sort | xargs sha256sum)" == "${tree}" ]]
  [[ "$(sha256sum build/obj/digests/libinput)" != "${digest}" ]]
}

# Covers: gui-toolchain R14
@test "a library whose folder is its prefix's lib has a digest that follows its library too" {
  digest="$(sha256sum build/obj/digests/freetype)"
  printf 'int more(void) { return 2; }\n' \
    >>vendor/libraries/org.freetype/src/stand_in.c
  repin vendor/libraries/org.freetype

  run build

  [[ "$(sha256sum build/obj/digests/freetype)" != "${digest}" ]]
}

# Covers: gui-toolchain R1, R35, R40
@test "gui-check's bundle holds its program and its manifest, and its RUNPATH names the six libraries' folders and no build path" {
  bundle=build/obj/bundles/org.solibre.gui-check
  [[ -x "${bundle}/gui-check" ]]
  cmp src/org.solibre.gui-check/manifest.kdl "${bundle}/manifest.kdl"
  run readelf -d "${bundle}/gui-check"
  [[ "${output}" != *"(RPATH)"* ]]
  runpath="$(sed -n 's/.*(RUNPATH).*Library runpath: \[\(.*\)\]/\1/p' <<<"${output}")"
  for folder in org.llvm.libcxx/1 org.solibre.udev/1 org.freedesktop.libinput/10 \
    org.xkbcommon/0 org.freetype/6 io.github.harfbuzz/0; do
    [[ ":${runpath}:" == *":/system/current/libraries/${folder}:"* ]]
  done
  [[ "${runpath}" != *libevdev* && "${runpath}" != *mtdev* ]]
  [[ "${runpath}" != *"${TREE}"* ]]
  [[ "${output}" == *"Shared library: [libinput.so.10]"* ]]
  [[ "${output}" == *"Shared library: [libudev.so.1]"* ]]
}

# Covers: gui-toolchain R1, R2, R35
@test "gui-check's objects are built with the target C++ flags and a macro for each case font's bundle and file" {
  flags="$(cat build/obj/gui-check-flags)"

  for flag in -std=c++23 -fno-exceptions -fno-rtti -Wall -Werror -O2 \
    -Isrc/org.solibre.gui-check -Ibuild/obj/include; do
    [[ " ${flags} " == *" ${flag} "* ]]
  done
  for entry in INTER:me.rsms.inter NOTOSANS:io.github.notofonts.noto-sans \
    EMOJI:com.google.noto-color-emoji MONO:com.jetbrains.mono; do
    prefix="${entry%%:*}"
    file="$(fragment_words "${PWD}" "${entry#*:}" "${prefix}_CASE_FONT")"
    [[ -n "${file}" ]]
    [[ "${flags}" == *"-DSOLIBRE_GUI_FONT_${prefix}_BUNDLE='\"${entry#*:}\"'"* ]]
    [[ "${flags}" == *"-DSOLIBRE_GUI_FONT_${prefix}_FILE='\"${file}\"'"* ]]
  done
  [[ -f build/obj/gui-check/main.key && -f build/obj/gui-check/main.d ]]
  [[ -f build/obj/gui-check/sys/other.key ]]
}

# Covers: gui-toolchain R14
@test "a touched gui-check source recompiles its object and relinks to the same bytes, leaving the image alone" {
  program="$(sha256sum build/obj/bundles/org.solibre.gui-check/gui-check)"
  disk="$(sha256sum build/solibre.img)"
  touch src/org.solibre.gui-check/sys/other.cc

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/gui-check/sys/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/gui-check.key"* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.gui-check/gui-check)" == "${program}" ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "gui-check follows its libraries' digests: new bytes in libinput relink it and rebuild the image, the same bytes do not" {
  touch vendor/libraries/org.freedesktop.libinput/src/.get-version
  run build
  [[ "${output}" == *"build --name libinput "* ]]
  [[ "${output}" != *"link --program build/obj/stamps/gui-check.key"* ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/gui-check/')" -eq 0 ]]

  printf 'int input_more(void) { return 2; }\n' \
    >>vendor/libraries/org.freedesktop.libinput/src/stand_in.c
  repin vendor/libraries/org.freedesktop.libinput
  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"link --program build/obj/stamps/gui-check.key"* ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/gui-check/')" -eq 2 ]]
  [[ "${output}" == *mkfs.erofs* ]]

  run build
  no_steps
}

# Covers: gui-toolchain R14
@test "gui-check follows the digests of the toolchain, libc++ and the libraries it links, not their remakes to the same bytes" {
  touch vendor/libraries/org.llvm.libcxx/src/.get-version
  run build
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/gui-check/')" -eq 0 ]]

  run build "TARGET_LDFLAGS=${OTHER_LDFLAGS}"
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/gui-check/')" -eq 2 ]]
  [[ "${output}" == *"link --program build/obj/stamps/gui-check.key"* ]]
}

# Covers: gui-toolchain R14
@test "a libc++ header that changes recompiles and relinks gui-check" {
  sed -i 's|include/c++/v1/vector|include/c++/v1/vector ${prefix}/include/c++/v1/array|' \
    vendor/libraries/org.llvm.libcxx/src/runtimes/CMakeLists.txt
  repin vendor/libraries/org.llvm.libcxx

  run build

  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/gui-check/')" -eq 2 ]]
  [[ "${output}" == *"link --program build/obj/stamps/gui-check.key"* ]]
}

# Covers: gui-toolchain R14
@test "a deleted gui-check program is made again" {
  rm build/obj/bundles/org.solibre.gui-check/gui-check
  run build
  [[ "${status}" -eq 0 ]]
  [[ -x build/obj/bundles/org.solibre.gui-check/gui-check ]]
}

# Covers: gui-toolchain R15, R35, R36
@test "the edition holds gui-check's command bundle at its place" {
  stage=build/obj/edition/commands/org.solibre.gui-check
  [[ "$(stat -c %a "${stage}/gui-check")" == 755 ]]
  [[ "$(stat -c %a "${stage}/manifest.kdl")" == 644 ]]
  cmp build/obj/bundles/org.solibre.gui-check/gui-check "${stage}/gui-check"
  cmp src/org.solibre.gui-check/manifest.kdl "${stage}/manifest.kdl"
}

# Covers: gui-toolchain Q1, Q2
@test "the lint of gui-check's target-library files names clang-tidy and Cppcheck, their sources and the target flags" {
  touch src/org.solibre.gui-check/settings.cc

  run make -n _lint-gui-check

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"clang-tidy-18 --quiet "*"src/org.solibre.gui-check/main.cc"* ]]
  [[ "${output}" == *"src/org.solibre.gui-check/sys/other.cc"* ]]
  [[ "${output}" == *"src/org.solibre.gui-check/settings.cc"* ]]
  [[ "${output}" == *"-- --config="*"/build/obj/settings/target-cxx.cfg -std=c++23 "* ]]
  [[ "${output}" == *"-DSOLIBRE_GUI_FONT_INTER_BUNDLE='\"me.rsms.inter\"'"* ]]
  [[ "${output}" == *"cppcheck --std=c++20 "* ]]
  [[ "${output}" == *"-I${PWD}/build/obj/udev/prefix/include"* ]]
  [[ "${output}" != *"gui-check/core/"* ]]
}

# Covers: display-core R55
@test "the KDL parser's objects are built with the target C++ flags and archived into libkdl.a" {
  flags="$(cat build/obj/kdl-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti -Isrc/org.solibre.kdl; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  [[ -f build/obj/kdl/core/parser.key && -f build/obj/kdl/core/parser.d ]]
  [[ -f build/obj/kdl/core/other.key ]]
  run ar t build/obj/kdl/libkdl.a
  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <<<"${output}")" -ge 2 ]]
}

# Covers: display-core R55
@test "a build of the KDL parser with nothing changed runs none of the build steps" {
  run make _kdl 2>&1

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: display-core R55
@test "a touched KDL source recompiles its object and archives to the same bytes" {
  archive="$(sha256sum build/obj/kdl/libkdl.a)"
  touch src/org.solibre.kdl/core/other.cc

  run make _kdl 2>&1

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/kdl/core/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/kdl/libkdl.key"* ]]
  [[ "$(sha256sum build/obj/kdl/libkdl.a)" == "${archive}" ]]

  run make _kdl 2>&1
  no_steps
}

# Covers: display-core R55
@test "a changed KDL source changes the archive, and a deleted archive is made again" {
  archive="$(sha256sum build/obj/kdl/libkdl.a)"
  printf 'int StandInParse() { return 3; }\n' >src/org.solibre.kdl/core/parser.cc

  run make _kdl 2>&1

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/kdl/libkdl.a)" != "${archive}" ]]

  rm build/obj/kdl/libkdl.a
  run make _kdl 2>&1
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/kdl/libkdl.a ]]
}

# Covers: config-server R59
@test "the service kit's objects are built with the target C++ flags and archived into libservicekit.a" {
  flags="$(cat build/obj/service-kit-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti -Isrc/org.solibre.service-kit; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  [[ -f build/obj/service-kit/kit/seqpacket.key && -f build/obj/service-kit/kit/seqpacket.d ]]
  [[ -f build/obj/service-kit/kit/other.key ]]
  run ar t build/obj/service-kit/libservicekit.a
  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <<<"${output}")" -ge 2 ]]
}

# Covers: config-server R59
@test "a build of the service kit with nothing changed runs none of the build steps" {
  run make _service-kit 2>&1

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: config-server R59
@test "a touched service kit source recompiles its object and archives to the same bytes" {
  archive="$(sha256sum build/obj/service-kit/libservicekit.a)"
  touch src/org.solibre.service-kit/kit/other.cc

  run make _service-kit 2>&1

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/service-kit/kit/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/service-kit/libservicekit.key"* ]]
  [[ "$(sha256sum build/obj/service-kit/libservicekit.a)" == "${archive}" ]]

  run make _service-kit 2>&1
  no_steps
}

# Covers: config-server R59
@test "a changed service kit source changes the archive, and a deleted archive is made again" {
  archive="$(sha256sum build/obj/service-kit/libservicekit.a)"
  printf 'int StandInKitOther() { return 3; }\n' \
    >src/org.solibre.service-kit/kit/other.cc

  run make _service-kit 2>&1

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/service-kit/libservicekit.a)" != "${archive}" ]]

  rm build/obj/service-kit/libservicekit.a
  run make _service-kit 2>&1
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/service-kit/libservicekit.a ]]
}

# Covers: config-server R59
@test "a changed source of the service kit relinks the display core" {
  core="$(sha256sum build/obj/bundles/org.solibre.display/display-core)"
  printf 'int StandInKit() { return 9; }\n' \
    >src/org.solibre.service-kit/kit/seqpacket.cc

  run display_core
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-c -o build/obj/service-kit/kit/seqpacket.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-core.key"* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/display-core)" != "${core}" ]]
}

# Covers: config-server R59
@test "the config library's core and sys objects are archived into libconfig.a, and an app links it then the service kit's archive" {
  run config_app

  [[ "${status}" -eq 0 ]]
  flags="$(cat build/obj/config-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti -Isrc/org.solibre.config \
    -Isrc/org.solibre.service-kit -Ibuild/obj/include; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in core/client core/other sys/engine; do
    [[ -f "build/obj/config/${object}.key" && -f "build/obj/config/${object}.d" ]]
  done
  run ar t build/obj/config/libconfig.a
  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <<<"${output}")" -ge 2 ]]
  [[ "$(wc -l <<<"${output}")" -ge 3 ]]
  [[ -x build/obj/config/link-app ]]
  run make -n -W tests/org.solibre.config/link/app.cc _config
  [[ "${output}" == *"build/obj/config/libconfig.a build/obj/service-kit/libservicekit.a -nostdlib++ -lc++"* ]]
}

# Covers: config-server R59
@test "a config library build with nothing changed runs none of the build steps" {
  config_app >/dev/null

  run config_app

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: config-server R59
@test "a touched config source recompiles its object and archives to the same bytes" {
  config_app >/dev/null
  archive="$(sha256sum build/obj/config/libconfig.a)"
  touch src/org.solibre.config/sys/engine.cc

  run config_app

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/config/sys/engine.o "* ]]
  [[ "${output}" == *"link --program build/obj/config/libconfig.key"* ]]
  [[ "$(sha256sum build/obj/config/libconfig.a)" == "${archive}" ]]

  run config_app
  no_steps
}

# Covers: config-server R59
@test "a changed config source changes the archive and relinks the app, and a deleted archive is made again" {
  config_app >/dev/null
  archive="$(sha256sum build/obj/config/libconfig.a)"
  app="$(sha256sum build/obj/config/link-app)"
  printf 'int StandInClient() { return 9; }\n' \
    >src/org.solibre.config/core/client.cc

  run config_app

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/config/libconfig.a)" != "${archive}" ]]
  [[ "$(sha256sum build/obj/config/link-app)" != "${app}" ]]

  rm build/obj/config/libconfig.a
  run config_app
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/config/libconfig.a ]]
}

# Covers: config-server R59
@test "a changed source of the service kit relinks the config app" {
  config_app >/dev/null
  app="$(sha256sum build/obj/config/link-app)"
  printf 'int StandInKit() { return 9; }\n' \
    >src/org.solibre.service-kit/kit/seqpacket.cc

  run config_app

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/config/link-app)" != "${app}" ]]
}

# Covers: scene-workers R26, R36
@test "the drawing, render and text layers are built once with the target C++ flags into libdisplay-graphics.a, which the display core links" {
  flags="$(cat build/obj/display-graphics-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti -Isrc/org.solibre.display \
    -Isrc/org.solibre.kdl; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in drawing/shape render/paint text/face; do
    [[ -f "build/obj/display-graphics/${object}.key" ]]
    [[ -f "build/obj/display-graphics/${object}.d" ]]
  done
  run ar t build/obj/display-graphics/libdisplay-graphics.a
  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <<<"${output}")" -ge 3 ]]
  run make -n -W src/org.solibre.display/display-core/main.cc _display-core
  [[ "${output}" == *"build/obj/display-graphics/libdisplay-graphics.a"* ]]
}

# Covers: scene-workers R26, R36
@test "a build of the graphics archive with nothing changed runs none of the build steps" {
  run make _display-graphics 2>&1

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: scene-workers R26, R36
@test "a touched graphics source recompiles its object, archives to the same bytes and leaves the display core's objects alone" {
  archive="$(sha256sum build/obj/display-graphics/libdisplay-graphics.a)"
  touch src/org.solibre.display/render/paint.cc

  run display_core

  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/display-graphics/render/paint.o "* ]]
  [[ "${output}" == *"link --program build/obj/display-graphics/libdisplay-graphics.key"* ]]
  [[ "$(sha256sum build/obj/display-graphics/libdisplay-graphics.a)" == "${archive}" ]]

  run display_core
  no_steps
}

# Covers: scene-workers R26, R36
@test "a changed graphics source changes the archive and relinks the display core, and a deleted archive is made again" {
  archive="$(sha256sum build/obj/display-graphics/libdisplay-graphics.a)"
  printf 'int StandInDrawing() { return 7; }\n' \
    >src/org.solibre.display/drawing/shape.cc

  run display_core

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/display-graphics/libdisplay-graphics.a)" != "${archive}" ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-core.key"* ]]

  rm build/obj/display-graphics/libdisplay-graphics.a
  run make _display-graphics 2>&1
  [[ "${status}" -eq 0 ]]
  [[ -f build/obj/display-graphics/libdisplay-graphics.a ]]
}

# Covers: seat-helper-split R29
@test "the device helper is built from its own, core, sys, helper-common and shared sources with the target C++ flags, and linked with libc++ and the sandbox's archive for musl" {
  run device_helper
  [[ "${status}" -eq 0 ]]
  flags="$(cat build/obj/device-helper-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti \
    -Isrc/org.solibre.display/device-helper -Isrc/org.solibre.display \
    -Isrc/org.solibre.sandbox -Ibuild/obj/include; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in main core/policy sys/other helper-common/core/lines \
    helper-common/sys/serve shared/devices shared/runtime_layout \
    shared/transport; do
    [[ -f "build/obj/device-helper/${object}.key" ]]
    [[ -f "build/obj/device-helper/${object}.d" ]]
  done
  [[ -x build/obj/bundles/org.solibre.display/device-helper ]]
  run make -n -W src/org.solibre.display/device-helper/main.cc _device-helper
  [[ "${output}" == *" -nostdlib++ -lc++"* ]]
  [[ "${output}" == *"build/obj/sandbox-musl/libsandbox.a"* ]]
  [[ "${output}" == *"-rpath"*"org.llvm.libcxx"* ]]
  [[ "${output}" != *"libinput"* && "${output}" != *"libudev"* ]]
}

# Covers: seat-helper-split R29
@test "a device helper build with nothing changed runs none of the build steps" {
  run device_helper
  [[ "${status}" -eq 0 ]]

  run device_helper

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: seat-helper-split R29
@test "a touched source of the device helper, of helper-common or of the facts it shares recompiles its object alone and relinks to the same bytes" {
  run device_helper
  program="$(sha256sum build/obj/bundles/org.solibre.display/device-helper)"

  touch src/org.solibre.display/device-helper/sys/other.cc
  run device_helper
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/device-helper/sys/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/device-helper.key"* ]]

  touch src/org.solibre.display/helper-common/sys/serve.cc
  run device_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/device-helper/helper-common/sys/serve.o "* ]]

  touch src/org.solibre.display/shared/transport.cc
  run device_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/device-helper/shared/transport.o "* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/device-helper)" == "${program}" ]]

  run device_helper
  no_steps
}

# Covers: seat-helper-split R29
@test "the source of one helper remakes that helper alone, and the display core and the other helper are left as they were" {
  run device_helper
  run display_core

  touch src/org.solibre.display/device-helper/core/policy.cc
  touch src/org.solibre.display/helper-common/core/lines.cc
  run display_core
  no_steps
  run device_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 2 ]]

  touch src/org.solibre.display/process-helper/sys/other.cc
  run device_helper
  no_steps
}

# Covers: seat-helper-split R29
@test "a changed source of the device helper changes the program, and a deleted program is made again" {
  run device_helper
  program="$(sha256sum build/obj/bundles/org.solibre.display/device-helper)"
  printf 'int StandInDeviceCore() { return 9; }\n' \
    >src/org.solibre.display/device-helper/core/policy.cc

  run device_helper

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/device-helper)" != "${program}" ]]

  rm build/obj/bundles/org.solibre.display/device-helper
  run device_helper
  [[ "${status}" -eq 0 ]]
  [[ -x build/obj/bundles/org.solibre.display/device-helper ]]
}

# Covers: seat-helper-split R29
@test "the process helper is built from its own, core, sys, helper-common and shared sources with the target C++ flags, and linked with libc++ alone" {
  run process_helper
  [[ "${status}" -eq 0 ]]
  flags="$(cat build/obj/process-helper-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti \
    -Isrc/org.solibre.display/process-helper -Isrc/org.solibre.display \
    -Ibuild/obj/include; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in main core/processes sys/other helper-common/core/lines \
    helper-common/sys/serve shared/runtime_layout shared/transport; do
    [[ -f "build/obj/process-helper/${object}.key" ]]
    [[ -f "build/obj/process-helper/${object}.d" ]]
  done
  [[ ! -e build/obj/process-helper/shared/devices.key ]]
  [[ -x build/obj/bundles/org.solibre.display/process-helper ]]
  run make -n -W src/org.solibre.display/process-helper/main.cc _process-helper
  [[ "${output}" == *" -nostdlib++ -lc++"* ]]
  [[ "${output}" != *"libsandbox"* ]]
  [[ "${output}" == *"-rpath"*"org.llvm.libcxx"* ]]
  [[ "${output}" != *"libinput"* && "${output}" != *"libudev"* ]]
}

# Covers: seat-helper-split R29
@test "a process helper build with nothing changed runs none of the build steps" {
  run process_helper
  [[ "${status}" -eq 0 ]]

  run process_helper

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: seat-helper-split R29
@test "a touched source of the process helper, of helper-common or of the facts it shares recompiles its object alone and relinks to the same bytes" {
  run process_helper
  program="$(sha256sum build/obj/bundles/org.solibre.display/process-helper)"

  touch src/org.solibre.display/process-helper/sys/other.cc
  run process_helper
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/process-helper/sys/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/process-helper.key"* ]]

  touch src/org.solibre.display/helper-common/sys/serve.cc
  run process_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/process-helper/helper-common/sys/serve.o "* ]]

  touch src/org.solibre.display/shared/transport.cc
  run process_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/process-helper/shared/transport.o "* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/process-helper)" == "${program}" ]]

  run process_helper
  no_steps
}

# Covers: seat-helper-split R29
@test "the source of the process helper remakes that helper alone, and the device helper is left as it was" {
  run process_helper
  run device_helper

  touch src/org.solibre.display/process-helper/core/processes.cc
  run device_helper
  no_steps
  run process_helper
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]

  touch src/org.solibre.display/device-helper/sys/other.cc
  run process_helper
  no_steps
}

# Covers: seat-helper-split R29
@test "a changed source of the process helper changes the program, and a deleted program is made again" {
  run process_helper
  program="$(sha256sum build/obj/bundles/org.solibre.display/process-helper)"
  printf 'int StandInProcessCore() { return 9; }\n' \
    >src/org.solibre.display/process-helper/core/processes.cc

  run process_helper

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/process-helper)" != "${program}" ]]

  rm build/obj/bundles/org.solibre.display/process-helper
  run process_helper
  [[ "${status}" -eq 0 ]]
  [[ -x build/obj/bundles/org.solibre.display/process-helper ]]
}

# Covers: scene-workers R21, R55
@test "the scene worker is built from its own, core, sys and shared sources with the target C++ flags, and linked with the graphics, KDL and musl sandbox archives" {
  flags="$(cat build/obj/display-worker-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti \
    -Isrc/org.solibre.display/display-worker -Isrc/org.solibre.display \
    -Isrc/org.solibre.sandbox -Ibuild/obj/include; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in main core/scene sys/other shared/devices; do
    [[ -f "build/obj/display-worker/${object}.key" ]]
  done
  [[ -f build/obj/sandbox-musl/libsandbox.a ]]
  [[ -x build/obj/bundles/org.solibre.display/display-worker ]]
  run make -n -W src/org.solibre.display/display-worker/main.cc _display-worker
  [[ "${output}" == *"build/obj/sandbox-musl/libsandbox.a"* ]]
  [[ "${output}" == *"build/obj/display-graphics/libdisplay-graphics.a"* ]]
  [[ "${output}" == *" -nostdlib++ -lc++"* ]]
}

# Covers: scene-workers R21, R55
@test "a scene worker build with nothing changed runs none of the build steps, and a touched source recompiles only its object" {
  run display_worker
  [[ "${status}" -eq 0 ]]
  no_steps

  touch src/org.solibre.display/display-worker/sys/other.cc
  run display_worker
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/display-worker/sys/other.o "* ]]
}

# Covers: scene-workers R49, R55
@test "the test client is built from its own, core and shared sources with the target C++ flags, and linked with libc++ only" {
  flags="$(cat build/obj/test-client-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti \
    -Isrc/org.solibre.display/test-client -Isrc/org.solibre.display \
    -Ibuild/obj/include; do
    [[ "${flags}" == *"${flag}"* ]]
  done
  for object in main core/other shared/devices; do
    [[ -f "build/obj/test-client/${object}.key" ]]
  done
  [[ -x build/obj/bundles/org.solibre.display/test-client ]]
  run make -n -W src/org.solibre.display/test-client/main.cc _test-client
  [[ "${output}" == *" -nostdlib++ -lc++"* ]]
  [[ "${output}" != *"libfreetype"* && "${output}" != *"libsandbox"* ]]
}

# Covers: scene-workers R49, R58
@test "a test client build with nothing changed runs none of the build steps, and a touched source recompiles only its object" {
  run test_client
  [[ "${status}" -eq 0 ]]
  no_steps

  touch src/org.solibre.display/test-client/core/other.cc
  run test_client
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/test-client/core/other.o "* ]]
}

# Covers: scene-workers R56
@test "touching the sandbox's source rebuilds its musl archive and the scene worker" {
  touch src/org.solibre.sandbox/core/filter.c
  run display_worker
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-c -o build/obj/sandbox-musl/core/filter.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-worker.key"* ]]
}

# Covers: display-core R9, R10, R12, R17, R47
@test "the display core is built from its own and the shared sources with the target C++ flags, and linked with the KDL archive and its Links" {
  flags="$(cat build/obj/display-flags)"
  for flag in -std=c++23 -fno-exceptions -fno-rtti -Wall -Werror \
    -Isrc/org.solibre.display/display-core -Isrc/org.solibre.display \
    -Isrc/org.solibre.service-kit -Isrc/org.solibre.kdl -Ibuild/obj/include; do
    [[ " ${flags} " == *" ${flag} "* ]]
  done
  for object in main core/stats sys/other shared/devices; do
    [[ -f "build/obj/display/${object}.key" ]]
    [[ -f "build/obj/display/${object}.d" ]]
  done
  [[ -x build/obj/bundles/org.solibre.display/display-core ]]
  run make -n -W src/org.solibre.display/display-core/main.cc _display-core
  [[ "${output}" == *"build/obj/kdl/libkdl.a"* ]]
  [[ "${output}" == *"build/obj/service-kit/libservicekit.a"* ]]
  [[ "${output}" == *" -nostdlib++ -lc++"* ]]
  [[ "${output}" == *"-rpath"*"org.llvm.libcxx"* ]]
  [[ "${output}" == *"libinput"* && "${output}" == *"libudev"* ]]
}

# Covers: display-core R47
@test "a display core build with nothing changed runs none of the build steps" {
  run display_core

  [[ "${status}" -eq 0 ]]
  no_steps
}

# Covers: display-core R47
@test "a touched source of the display core, of its shared facts or of the KDL parser recompiles its object and relinks to the same bytes" {
  program="$(sha256sum build/obj/bundles/org.solibre.display/display-core)"
  touch src/org.solibre.display/display-core/sys/other.cc
  run display_core
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/display/sys/other.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-core.key"* ]]

  touch src/org.solibre.display/shared/devices.cc
  run display_core
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/display/shared/devices.o "* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/display-core)" == "${program}" ]]

  touch src/org.solibre.kdl/core/other.cc
  run display_core
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o ')" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/kdl/core/other.o "* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/display-core)" == "${program}" ]]

  run display_core
  no_steps
}

# Covers: display-core R47
@test "a changed source of the KDL parser relinks the display core" {
  program="$(sha256sum build/obj/bundles/org.solibre.display/display-core)"
  printf 'int StandInParse() { return 9; }\n' >src/org.solibre.kdl/core/parser.cc

  run display_core

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"-c -o build/obj/kdl/core/parser.o "* ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-core.key"* ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/display-core)" != "${program}" ]]
}

# Covers: display-core R47
@test "a changed source of the display core changes the program, and a deleted program is made again" {
  program="$(sha256sum build/obj/bundles/org.solibre.display/display-core)"
  printf 'int StandInDisplayCore() { return 9; }\n' \
    >src/org.solibre.display/display-core/core/stats.cc

  run display_core

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.display/display-core)" != "${program}" ]]

  rm build/obj/bundles/org.solibre.display/display-core
  run display_core
  [[ "${status}" -eq 0 ]]
  [[ -x build/obj/bundles/org.solibre.display/display-core ]]
}

# Covers: display-core R47
@test "the display core's link follows the libraries' digests, not their remakes to the same bytes, and no object follows them" {
  touch vendor/libraries/org.freedesktop.libinput/src/.get-version
  run display_core
  [[ "${output}" == *"build --name libinput "* ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/display/')" -eq 0 ]]
  [[ "${output}" != *"link --program build/obj/stamps/display-core.key"* ]]

  printf 'int input_more(void) { return 2; }\n' \
    >>vendor/libraries/org.freedesktop.libinput/src/stand_in.c
  repin vendor/libraries/org.freedesktop.libinput
  run display_core
  [[ "${status}" -eq 0 ]]
  [[ "$(grep tools.store <<<"${output}" | grep -c ' -c -o .*build/obj/display/')" -eq 0 ]]
  [[ "${output}" == *"link --program build/obj/stamps/display-core.key"* ]]
}

# Covers: display-core R47
@test "the Makefile finds the dependency files with a wildcard, never a find at parse" {
  run grep -n 'shell find' Makefile

  [[ "${status}" -eq 1 ]]
}

# Covers: display-core Q1, Q6
@test "the lint of the display core's edges names clang-tidy and Cppcheck, their sources and the target flags" {
  mkdir -p src/org.solibre.display/display-core/devices
  touch src/org.solibre.display/display-core/display.cc \
    src/org.solibre.display/display-core/devices/input.cc

  run make -n _lint-display

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"clang-tidy-18 --quiet "*"src/org.solibre.display/display-core/main.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-core/display.cc"* ]]
  [[ "${output}" == *"src/org.solibre.display/display-core/devices/input.cc"* ]]
  [[ "${output}" == *"-- --config="*"/build/obj/settings/target-cxx.cfg -std=c++23 "* ]]
  [[ "${output}" == *"cppcheck --std=c++20 "* ]]
  [[ "${output}" == *"-I${PWD}/build/obj/libinput/prefix/include"* ]]
  [[ "${output}" != *"display-core/core/"* && "${output}" != *"display-core/sys/"* ]]
}
# Covers: config-server R64
@test "a changed source of the server relinks the server alone, and one of the probe the probe alone" {
  config_app >/dev/null
  server="$(sha256sum build/obj/bundles/org.solibre.config/config-server)"
  probe="$(sha256sum build/obj/bundles/org.solibre.config/config-probe)"
  printf 'int StandInServerSys() { return 9; }\n' \
    >src/org.solibre.config/server/sys/server.cc

  run config_app

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.config/config-server)" != "${server}" ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.config/config-probe)" == "${probe}" ]]
  server="$(sha256sum build/obj/bundles/org.solibre.config/config-server)"
  printf 'int StandInProbeSys() { return 8; }\n' \
    >src/org.solibre.config/probe/sys/opener.cc

  run config_app

  [[ "${status}" -eq 0 ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.config/config-server)" == "${server}" ]]
  [[ "$(sha256sum build/obj/bundles/org.solibre.config/config-probe)" != "${probe}" ]]
}

# Covers: config-server R64
@test "a build with nothing changed runs no step of the config bundle" {
  build >/dev/null

  run build

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *config-server* && "${output}" != *config-probe* ]]
  no_steps
}
