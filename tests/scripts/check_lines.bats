# Covers: test-scaffolding Q3
# shellcheck disable=SC2016,SC1003 # The lines to scan are in single quotes.

setup() {
  work="$(mktemp -d)"
  tab=$'\t'
  usage=$'usage: check-lines.sh r9|r12|class-block|fetch|pid1-only|build-steps|arch-test|\n\tnested-include|sys-include|cxx-core-include|program-core-include|helper-core-include|cxx-system-include|\n\tdevice-include|api-include|udev-path-io|render-pure-include|render-layer-include|\n\ttext-include|devices-include|device-helper-escape|process-helper-escape|helper-common-escape|\n\tdevice-helper-neighbour|process-helper-neighbour|helper-no-kdl|display-escape|worker-escape|client-escape|\n\tprogram-protocol|sandbox-include|config-file-include|config-server-core-include|config-public-include|\n\tconfig-client-escape|config-registry-wire|config-server-escape|kit-escape|\n\tconfig-path-io|config-lib-kdl|config-client-files|scene-include|\n\tunicode-include|toolkit-public-include|toolkit-escape|app-include|\n\tno-foreign-display|cleanup-trap|image-build-tag|store-writes|store-entry|vendor-folder-name|store-key-pure|\n\tdocker-create|docker-call|docker-exec|shared-drop|instance-entry|host-tests|rootfs-export|sandbox-privilege|docker-name|old-names|store-writer|fuzz-run|fuzz-core-pure|fuzz-check-pure|fuzz-entry|step-log-file|time-line-format|step-log-entry|\n\tcpu-weight|pass-tag|inputs-entry|inputs-core-pure|inputs-leaf|\n\tmutation-steps-home|mutation-steps-entry|scope-core-pure|scope-entry [<file>...]'
}

teardown() {
  rm -rf "${work}"
}

# Writes the given text, with backslash escapes expanded, to a file of the
# given name.
write() {
  printf '%b' "$2" >"${work}/$1"
}

@test "the gate names neither kcov nor mull" {
  run grep -nE 'kcov|mull' scripts/check
  [[ "${status}" -eq 1 ]]
}

@test "the audit never names the init's sources" {
  run grep -n 'src/org.solibre.init' scripts/audit
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding Q3; gui-toolchain R46
@test "the audit names a compiler only on MULL_CC's and MULL_CXX's lines" {
  # The "No guide" lines name config files, not compilers.
  run bash -c "grep -nE 'gcc|clang' scripts/mutation-steps.sh | grep -v 'No guide:'"
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *MULL_CC=* ]]
  [[ "${lines[1]}" == *MULL_CXX=* ]]
}

# Covers: test-scaffolding Q3
@test "the audit names both Makefile targets for the C test programs" {
  run bash -c "cat scripts/audit scripts/mutation-steps.sh \
    | grep -c -e '_c-test-programs' -e '_print-test-programs'"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" -ge 2 ]]
}

# Covers: test-scaffolding R14
@test "the gate and the audit list the same bats files" {
  gate="$(sed -n '/^readonly BATS_PATHSPEC=(/,/^)/p' scripts/check)"
  audit="$(sed -n '/^readonly BATS_PATHSPEC=(/,/^)/p' scripts/audit)"
  [[ -n "${gate}" ]]
  [[ "${gate}" == "${audit}" ]]
}

# Covers: gate-speed R3, R13; two-instances R25, R43
@test "neither the gate's bats files nor shell coverage include the host tests or the sandbox's tests" {
  run grep -c -e ":!tests/host/\*" -e ":!docker/step-sandbox/tests/\*" scripts/check scripts/audit
  [[ "${lines[0]}" == "scripts/check:1" ]]
  [[ "${lines[1]}" == "scripts/audit:1" ]]
}

# Covers: two-instances R43
@test "the gate and the audit list the same files with no guide" {
  [[ "$(grep '^# No guide:.*docker/instance/capabilities' scripts/check)" == "$(grep '^# No guide:.*docker/instance/capabilities' scripts/audit)" ]]
  run grep -c '^# No guide: docker/instance/capabilities docker/instance/step-log$' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: test-scaffolding R6
@test "no other script holds the r9 or r12 patterns" {
  run grep -rlF -e 'losetup' -e '(applications|components' scripts \
    --exclude=check-lines.sh
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R6
@test "no other script holds the class/block pattern but the gate's check name" {
  run bash -c "grep -rhF 'class/block' scripts --exclude=check-lines.sh \
    | sed 's|class/block only in blockdev.c||' | grep -F 'class/block'"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R6
@test "the gate has no forbid_ function" {
  run grep -n 'forbid_' scripts/check
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R12
@test "a call with no rule prints the usage line and exits 2" {
  run scripts/check-lines.sh
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "${usage}" ]]
}

# Covers: test-scaffolding R12
@test "an unknown rule prints the usage line and exits 2" {
  run scripts/check-lines.sh r99 "${work}/f"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "${usage}" ]]
}

# Covers: test-scaffolding R12
@test "no file exits 0 and prints nothing" {
  run scripts/check-lines.sh class-block
  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: test-scaffolding R10, R12
@test "class-block matches a path through class/block" {
  write f '"/class/block"\n'
  run scripts/check-lines.sh class-block "${work}/f"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R10, R12
@test "class-block does not match class_block" {
  write f 'class_block\n'
  run scripts/check-lines.sh class-block "${work}/f"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R12
@test "matches print as file, line number and line, in file then line order" {
  write a 'x\nclass/block one\ny\nclass/block two\n'
  write b 'class/block three\n'
  run scripts/check-lines.sh class-block "${work}/a" "${work}/b"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "${work}/a:2:class/block one
${work}/a:4:class/block two
${work}/b:1:class/block three" ]]
}

# Covers: test-scaffolding R11, R12
@test "a missing file is an error, not a pass" {
  run scripts/check-lines.sh class-block "${work}/missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}/missing" ]]
}

# Covers: test-scaffolding R11, R12
@test "a folder is an error, not a pass" {
  run scripts/check-lines.sh class-block "${work}"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}" ]]
}

# Covers: test-scaffolding R11, R12
@test "a match before an unreadable file prints the match and exits 2" {
  write f 'class/block\n'
  run scripts/check-lines.sh class-block "${work}/f" "${work}/missing"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "${work}/f:1:class/block
check-lines.sh: cannot read ${work}/missing" ]]
}

# Covers: test-scaffolding R11, R12
@test "a match after an unreadable file prints the match and exits 2" {
  write f 'class/block\n'
  run scripts/check-lines.sh class-block "${work}/missing" "${work}/f"
  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "check-lines.sh: cannot read ${work}/missing
${work}/f:1:class/block" ]]
}

# Prints the line to a file and runs the rule over it.
check_line() {
  write f "$2\n"
  run scripts/check-lines.sh "$1" "${work}/f"
}

# Prints the line to a file in the given folder and runs the rule over it, for
# the rules that read the folder of the file they check.
check_line_in() {
  mkdir -p "${work}/$2"
  write "$2/f" "$3\n"
  run scripts/check-lines.sh "$1" "${work}/$2/f"
}

# Covers: test-scaffolding R8, R12
@test "r9 matches /system/x" {
  check_line r9 '/system/x'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches system/" {
  check_line r9 'system/'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches a make variable before /volumes" {
  check_line r9 "\$(OBJ)/volumes"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches x/users/" {
  check_line r9 'x/users/'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 matches # see /library/logs" {
  check_line r9 '# see /library/logs'
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match /opt/systemd-boot-x64" {
  check_line r9 '/opt/systemd-boot-x64'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match systemd/" {
  check_line r9 'systemd/'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match /usersx" {
  check_line r9 '/usersx'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match my-library/" {
  check_line r9 'my-library/'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R8, R12
@test "r9 does not match a make variable named after a path" {
  check_line r9 "\$(SOLIBRE_PATH_SYSTEM)"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --privileged x" {
  check_line r12 "${tab}docker run --privileged x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then mount -o loop a b" {
  check_line r12 "${tab}mount -o loop a b"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --cap-add SYS_ADMIN x" {
  check_line r12 "${tab}docker run --cap-add SYS_ADMIN x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then docker run --device /dev/loop0 x" {
  check_line r12 "${tab}docker run --device /dev/loop0 x"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then losetup -f" {
  check_line r12 "${tab}losetup -f"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 matches tab then sudo mount a b" {
  check_line r12 "${tab}sudo mount a b"
  [[ "${status}" -eq 1 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match # mount in a comment" {
  check_line r12 '# mount in a comment'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match a line led by a space" {
  check_line r12 ' mount'
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then umount a" {
  check_line r12 "${tab}umount a"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then foo_mount" {
  check_line r12 "${tab}foo_mount"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then docker run --mount x" {
  check_line r12 "${tab}docker run --mount x"
  [[ "${status}" -eq 0 ]]
}

# Covers: test-scaffolding R9, R12
@test "r12 does not match tab then a make variable named MOUNT" {
  check_line r12 "${tab}\$(MOUNT)"
  [[ "${status}" -eq 0 ]]
}

# Covers: console-shell R5
# shellcheck disable=SC2016 # the lines hold a literal ${...}
@test "fetch finds a download, check, extraction or signature call" {
  check_line fetch 'curl -fL -o x "${URL}"'
  [[ "${status}" -eq 1 ]]
  check_line fetch 'cd x && tar -xf y'
  [[ "${status}" -eq 1 ]]
  check_line fetch 'gpg --verify y'
  [[ "${status}" -eq 1 ]]
  check_line fetch 'gpgv y'
  [[ "${status}" -eq 1 ]]
  check_line fetch 'sha256sum -c y'
  [[ "${status}" -eq 1 ]]
  check_line fetch 'unzip -q y'
  [[ "${status}" -eq 1 ]]
}

# Covers: console-shell R5
# shellcheck disable=SC2016 # the lines hold a literal ${...}
@test "fetch passes a pin handed to the helper" {
  check_line fetch 'URL="https://x/y-${V}.tar.gz"'
  [[ "${status}" -eq 0 ]]
  check_line fetch 'exec sh ../../../scripts/fetch-release.sh a b c d e'
  [[ "${status}" -eq 0 ]]
}

@test "pid1-only finds a call of kill, reboot or klogctl, spaced or not" {
  check_line pid1-only "${tab}kill(-1, sig);"
  [[ "${status}" -eq 1 ]]
  check_line pid1-only "${tab}reboot (cmd);"
  [[ "${status}" -eq 1 ]]
  check_line pid1-only 'if (x) return kill(pid, 0);'
  [[ "${status}" -eq 1 ]]
  check_line pid1-only "${tab}klogctl (8, NULL, 4);"
  [[ "${status}" -eq 1 ]]
  check_line pid1-only 'pidfd_send_signal(fd, SIGKILL, nullptr, 0);'
  [[ "${status}" -eq 1 ]]
  check_line pid1-only "${tab}pidfd_send_signal (fd, SIGKILL, NULL, 0);"
  [[ "${status}" -eq 1 ]]
  check_line pid1-only "${tab}syscall(SYS_pidfd_send_signal, fd, 9, NULL, 0);"
  [[ "${status}" -eq 1 ]]
  check_line pid1-only "${tab}syscall(__NR_pidfd_send_signal, fd, 9, 0, 0);"
  [[ "${status}" -eq 1 ]]
}

@test "pid1-only passes a name that only contains kill, reboot or klogctl" {
  check_line pid1-only 'int x = skill_level;'
  [[ "${status}" -eq 0 ]]
  check_line pid1-only 'pid1_reboot_requested = 1;'
  [[ "${status}" -eq 0 ]]
  check_line pid1-only 'my_klogctl_count = 1;'
  [[ "${status}" -eq 0 ]]
  check_line pid1-only 'int pidfd_send_signal_count = 1;'
  [[ "${status}" -eq 0 ]]
}

# Covers: console-shell R13
@test "build-steps finds the old expensive steps" {
  local step
  for step in 'gen_init_cpio -t 0 x' 'ukify build x' 'sha256sum x' \
    'scripts/mkdisk.sh x' 'mkfs.erofs x' 'gcc -c -o x.o x.c'; do
    check_line build-steps "${step}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R44
@test "build-steps finds a build through the store, whatever its prefix" {
  check_line build-steps 'python -m tools.store --store /store build --name kernel --prefix /os/p'
  [[ "${status}" -eq 1 ]]
}

# Covers: console-shell R13
@test "build-steps finds the work folders of the shell components" {
  local dir
  for dir in musl bash toybox kernel-headers; do
    check_line build-steps "rm -rf build/obj/${dir}/lib"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: console-shell R13
@test "build-steps passes the applet list and a no-change build's lines" {
  check_line build-steps 'cp x build/obj/toybox-applets'
  [[ "${status}" -eq 0 ]]
  check_line build-steps 'make: Nothing to be done for `build'"'"'.'
  [[ "${status}" -eq 0 ]]
}

# Covers: process-identities R20
@test "build-steps finds the generator and the helper's work" {
  local step
  for step in 'python -m tools.identgen a b' \
    'x86_64-linux-gnu-ar rcsD build/obj/sandbox/libsandbox.a x.o' \
    'gcc -static -o build/obj/sandbox/x y'; do
    check_line build-steps "${step}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: process-identities Q4
@test "arch-test finds the architecture macros and passes other macros" {
  local macro
  for macro in __x86_64__ __aarch64__ __i386__; do
    check_line arch-test "#if defined(${macro})"
    [[ "${status}" -eq 1 ]]
  done
  check_line arch-test '#if defined(__linux__)'
  [[ "${status}" -eq 0 ]]
}

# Covers: process-identities Q4
@test "nested-include passes plain, ../, core/, sys/, ../core/ and ../sys/ names" {
  local name
  for name in sandbox.h ../sandbox.h core/filter.h sys/arch.h ../core/filter.h \
    ../sys/arch.h; do
    check_line nested-include "#include \"${name}\""
    [[ "${status}" -eq 0 ]]
  done
  check_line nested-include '#include <linux/filter.h>'
  [[ "${status}" -eq 0 ]]
}

# Covers: process-identities Q4
@test "nested-include finds any other name with a slash" {
  local name
  for name in a/b.h ../../x.h ../a/x.h core/a/x.h sys/core/x.h ../core/sys/x.h \
    /abs.h; do
    check_line nested-include "#include \"${name}\""
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: process-identities Q4
@test "sys-include finds a quoted include of a sys/ header only" {
  check_line sys-include '#include "../sys/arch.h"'
  [[ "${status}" -eq 1 ]]
  check_line sys-include '#include "sys/arch.h"'
  [[ "${status}" -eq 1 ]]
  check_line sys-include '#include <sys/syscall.h>'
  [[ "${status}" -eq 0 ]]
  check_line sys-include '#include "filter.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: gui-toolchain R13
@test "build-steps finds the work folders of the GUI toolchain, the KDL parser and the helpers" {
  local dir
  for dir in toolchain libcxx libcxx-native freetype harfbuzz libevdev mtdev \
    libunibreak libunibreak-native sheenbidi sheenbidi-native \
    udev libinput xkbcommon xkeyboard-config gui-check fonts kdl device-helper process-helper; do
    check_line build-steps "rm -rf build/obj/${dir}/lib"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: gui-toolchain R13
@test "build-steps passes a folder that only starts like a work folder" {
  check_line build-steps 'cp x build/obj/udev-imports'
  [[ "${status}" -eq 0 ]]
}

# Covers: gui-toolchain Q2
@test "cxx-core-include finds an angle include that is not a bare standard name" {
  local line
  for line in '#include <sys/stat.h>' '#include <unistd.h>' \
    '#include <linux/input.h>' '#include "a/b.h"' '  #  include <solibre/paths.h>'; do
    check_line cxx-core-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: gui-toolchain Q2
@test "cxx-core-include passes standard names, fnmatch.h and own headers" {
  local line
  for line in '#include <string>' '#include <string_view>' '#include <cstdint>' \
    '#include <fnmatch.h>' '#include "input_id.h"' 'int x = 1;'; do
    check_line cxx-core-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: gui-toolchain Q2
@test "cxx-system-include finds an angle include with a slash or .h" {
  local line
  for line in '#include <sys/stat.h>' '#include <unistd.h>' \
    '#include <libinput.h>' '#include <linux/input.h>'; do
    check_line cxx-system-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: gui-toolchain Q2
@test "cxx-system-include passes standard names, solibre headers and quotes" {
  local line
  for line in '#include <string>' '#include <solibre/paths.h>' \
    '#include "../core/match.h"' '#include "sys/x.h"'; do
    check_line cxx-system-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: gui-toolchain Q2
@test "device-include finds a quoted include of a device/ header only" {
  check_line device-include '#include "../device/scan.h"'
  [[ "${status}" -eq 1 ]]
  check_line device-include '#include "device/device.h"'
  [[ "${status}" -eq 1 ]]
  check_line device-include '#include "../core/match.h"'
  [[ "${status}" -eq 0 ]]
  check_line device-include '#include "device.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: gui-toolchain Q2
@test "api-include finds a quoted include of an api/ header only" {
  check_line api-include '#include "../api/handles.h"'
  [[ "${status}" -eq 1 ]]
  check_line api-include '#include "api/context.h"'
  [[ "${status}" -eq 1 ]]
  check_line api-include '#include "../device/scan.h"'
  [[ "${status}" -eq 0 ]]
  check_line api-include '#include "context.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: display-core Q6
@test "cxx-core-include passes <kdl.h>" {
  check_line cxx-core-include '#include <kdl.h>'
  [[ "${status}" -eq 0 ]]
  check_line cxx-core-include '#include <kdl.hh>'
  [[ "${status}" -eq 1 ]]
}

# Covers: display-core Q6
@test "render-pure-include finds a system include and a folder other than drawing" {
  local line
  for line in '#include <unistd.h>' '#include <sys/mman.h>' '#include "text/fonts.h"' \
    '#include "sys/drm.h"' '#include "../core/draw_list.h"' '#include "render/a.h"' \
    '#include "core/draw_list.h"'; do
    check_line render-pure-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: display-core Q6
@test "render-pure-include passes standard names, own headers, and drawing headers" {
  local line
  for line in '#include <vector>' '#include "cpu_renderer.h"' \
    '#include "drawing/draw_list.h"' 'int x = 1;'; do
    check_line render-pure-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: display-core Q6
@test "render-layer-include finds a quoted include of a render/ header only" {
  check_line render-layer-include '#include "render/cpu_renderer.h"'
  [[ "${status}" -eq 1 ]]
  check_line render-layer-include '#include "../render/cpu_renderer.h"'
  [[ "${status}" -eq 1 ]]
  check_line render-layer-include '#include "core/draw_list.h"'
  [[ "${status}" -eq 0 ]]
  check_line render-layer-include '#include "cpu_renderer.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: display-core Q6
@test "text-include finds a quoted include of a text/ header only" {
  check_line text-include '#include "text/fonts.h"'
  [[ "${status}" -eq 1 ]]
  check_line text-include '#include "../text/fonts.h"'
  [[ "${status}" -eq 1 ]]
  check_line text-include '#include "render/cpu_renderer.h"'
  [[ "${status}" -eq 0 ]]
  check_line text-include '#include "fonts.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: display-core Q6
@test "devices-include finds a quoted include of a devices/ header only" {
  check_line devices-include '#include "devices/input.h"'
  [[ "${status}" -eq 1 ]]
  check_line devices-include '#include "../devices/input.h"'
  [[ "${status}" -eq 1 ]]
  check_line devices-include '#include "sys/input_client.h"'
  [[ "${status}" -eq 0 ]]
  check_line devices-include '#include "input.h"'
  [[ "${status}" -eq 0 ]]
}

# Covers: display-core Q6
@test "display-escape finds a quoted include of a folder outside the core's layers" {
  local line
  for line in '#include "../x.h"' '#include "process-helper/a.h"' \
    '#include "kdl/a.h"' '#include "core/a/b.h"' '#include "../core/a.h"'; do
    check_line display-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: display-core Q6
@test "display-escape passes each layer of the core, shared headers and angle includes" {
  local line
  for line in '#include "x.h"' '#include "core/a.h"' '#include "render/a.h"' \
    '#include "text/a.h"' '#include "sys/a.h"' '#include "devices/a.h"' \
    '#include "shared/a.h"' '#include "kit/a.h"' '#include "drawing/a.h"' '#include "protocol/worker.h"' \
    '#include <kdl.h>' 'int x = 1;'; do
    check_line display-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: desktop R22, R28
@test "display-escape lets the core name scene/menus.h and scene/kept_messages.h and no other scene header" {
  local line
  for line in '#include "scene/menus.h"' '#include "scene/kept_messages.h"'; do
    check_line display-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "scene/rules.h"' '#include "scene/values.h"' \
    '#include "scene/limits.h"' '#include "scene/menus.hh"' \
    '#include "scene/a/menus.h"' '#include "../scene/menus.h"'; do
    check_line display-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: scene-workers Q6
@test "worker-escape finds a quoted include of a folder outside the worker's layers" {
  local line
  for line in '#include "../x.h"' '#include "display-core/a.h"' \
    '#include "process-helper/a.h"' '#include "devices/a.h"' '#include "core/a/b.h"' \
    '#include "../core/a.h"'; do
    check_line worker-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: scene-workers Q6
@test "worker-escape passes its layers, shared, protocol, drawing, render and text headers" {
  local line
  for line in '#include "x.h"' '#include "core/a.h"' '#include "sys/a.h"' \
    '#include "shared/a.h"' '#include "protocol/app.h"' '#include "drawing/a.h"' \
    '#include "render/a.h"' '#include "text/a.h"' '#include <kdl.h>' 'int x = 1;'; do
    check_line worker-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: scene-workers Q6
@test "client-escape finds a quoted include outside core, sys, shared and protocol" {
  local line
  for line in '#include "../x.h"' '#include "drawing/a.h"' '#include "render/a.h"' \
    '#include "text/a.h"' '#include "display-worker/a.h"' '#include "core/a/b.h"'; do
    check_line client-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: scene-workers Q6
@test "client-escape passes its layers, shared and protocol headers and angle includes" {
  local line
  for line in '#include "x.h"' '#include "core/a.h"' '#include "sys/a.h"' \
    '#include "shared/a.h"' '#include "protocol/app.h"' '#include <sys/stat.h>' \
    'int x = 1;'; do
    check_line client-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: scene-workers Q6
@test "program-core-include finds a system include, a library header and an unlisted folder" {
  local line
  for line in '#include <unistd.h>' '#include <sys/types.h>' '#include <kdl.hh>' \
    '#include "sys/a.h"' '#include "render/a.h"' '#include "text/a.h"' \
    '#include "shared/transport.h"' '#include "shared/sealed.h"' \
    '#include "protocol/other.h"' '#include "protocol/devices/x.h"' \
    '#include "../drawing/a.h"' '#include "drawing/a/b.h"' '#include "core/a.h"'; do
    check_line program-core-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: scene-workers Q6
@test "program-core-include passes standard names, <kdl.h>, own, drawing, protocol and unique_fd headers" {
  local line
  for line in '#include <vector>' '#include <cstdint>' '#include <kdl.h>' \
    '#include "windows.h"' '#include "drawing/geometry.h"' \
    '#include "protocol/worker.h"' \
    '#include "protocol/app.h"' '#include "protocol/devices.h"' \
    '#include "protocol/processes.h"' '#include "kit/unique_fd.h"' 'int x = 1;'; do
    check_line program-core-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: scene-workers Q6; seat-helper-split Q5
@test "program-protocol lets each program name only its own interfaces" {
  local program header
  for program in display-core:worker \
    device-helper:devices process-helper:processes display-core:devices \
    display-core:processes display-worker:worker display-worker:app test-client:app; do
    header="${program#*:}"
    check_line_in program-protocol "${program%%:*}/core" "#include \"protocol/${header}.h\""
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: scene-workers Q6; seat-helper-split Q5
@test "program-protocol finds a program naming another program's interface" {
  local program
  for program in display-core:app display-core:seat device-helper:seat \
    display-worker:seat test-client:seat test-client:worker \
    device-helper:processes device-helper:app \
    process-helper:devices process-helper:worker display-worker:devices \
    display-worker:processes test-client:devices helper-common:devices \
    helper-common:processes; do
    check_line_in program-protocol "${program%%:*}" "#include \"protocol/${program#*:}.h\""
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: scene-workers Q6
@test "program-protocol passes other includes and finds a protocol include outside the programs" {
  check_line_in program-protocol device-helper '#include "core/a.h"'
  [[ "${status}" -eq 0 ]]
  check_line_in program-protocol test-client '#include <vector>'
  [[ "${status}" -eq 0 ]]
  check_line_in program-protocol shared '#include "protocol/devices.h"'
  [[ "${status}" -eq 1 ]]
}

# Covers: scene-workers Q6
@test "sandbox-include finds <sandbox.h> in any file given" {
  check_line sandbox-include '#include <sandbox.h>'
  [[ "${status}" -eq 1 ]]
  check_line sandbox-include '  #  include <sandbox.h>'
  [[ "${status}" -eq 1 ]]
  check_line sandbox-include '#include <sandbox.hh>'
  [[ "${status}" -eq 0 ]]
  check_line sandbox-include '#include "sandbox.h"'
  [[ "${status}" -eq 0 ]]
  check_line sandbox-include '// <sandbox.h> is the edge'
  [[ "${status}" -eq 0 ]]
}

# Covers: display-core Q6
@test "the gate and the audit let the images, the corpora and the fuzz inputs go unguided" {
  local script
  for script in scripts/check scripts/audit; do
    run grep -c '^# No guide:.* \*\.png \*\.ppm tests/\*/fuzz/corpus/\*' "${script}"
    [[ "${output}" -eq 1 ]]
  done
}

# Covers: desktop R43, R45
@test "the gate and the audit let the SVG icons and the PAM rasters go unguided" {
  local script
  for script in scripts/check scripts/audit; do
    run grep -c '^# No guide:.* \*\.svg \*\.pam' "${script}"
    [[ "${output}" -eq 1 ]]
  done
}

# Covers: gui-toolchain R26
@test "udev-path-io finds a path call and the file stream headers" {
  local line
  for line in '  int fd = open(path, O_RDONLY);' 'FILE *f = fopen(p, "r");' \
    'DIR *d = opendir(p);' 'n = ::readlink(p, b, 9);' 'if (stat(p, &st)) {' \
    'lstat (p, &st);' 'ok = access(p, R_OK);' 'q = realpath(p, nullptr);' \
    '#include <filesystem>' '#include <fstream>'; do
    check_line udev-path-io "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: gui-toolchain R26
@test "udev-path-io passes calls relative to a descriptor and similar names" {
  local line
  for line in 'int fd = openat(root, rel, O_RDONLY);' 'fstatat(fd, p, &st, 0);' \
    'ReadFile(path);' 'bool reopen(int x);' 'int mystat = 1;' \
    '#include <string>'; do
    check_line udev-path-io "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: process-identities Q4
@test "nested-include still fails on a file it cannot read" {
  run scripts/check-lines.sh nested-include "${work}/missing.h"
  [[ "${status}" -eq 2 ]]
}

# The make fragments set variables only (R9): no rule line and no recipe line.
# A rule line starts in column 0 and has a colon that is not part of an
# assignment; a recipe line starts with a tab.
fragment_rules() {
  grep -nE "^[^[:space:]#][^=#]*(:([^=:]|\$)|::[^=])|^${tab}" "$@" || true
}

@test "a fragment case finds a rule line and a recipe line" {
  write rule 'x: y\n'
  write recipe "${tab}echo hi\n"
  run fragment_rules "${work}/rule" "${work}/recipe"
  [[ "$(grep -c . <<<"${output}")" -eq 2 ]]
}

@test "a fragment case passes assignments, comments and continuations" {
  write ok 'A := b:c\nB = d \\\n    e\n# f: g\nC ::= h\n'
  run fragment_rules "${work}/ok"
  [[ -z "${output}" ]]
}

# Covers: console-shell R9
@test "no make fragment under src has a rule or a recipe line" {
  local fragments=(src/*/*.mk)
  [[ ! -e "${fragments[0]}" ]] && skip "no fragment yet"
  run fragment_rules "${fragments[@]}"
  [[ -z "${output}" ]]
}

# Covers: two-instances R2, R5
@test "the gate names no Docker image or volume of the project" {
  run grep -E '^[^#]*(myfoss-os|softwareforliberty-solibre-os|VOLPFX)' scripts/check
  [[ "${status}" -eq 1 ]]
}

# Covers: two-instances R2, R5
@test "the audit names no Docker image or volume of the project" {
  run grep -E '^[^#]*(myfoss-os|softwareforliberty-solibre-os|VOLPFX)' scripts/audit
  [[ "${status}" -eq 1 ]]
}

# Covers: parallel-checkouts R6
@test "no file but the helper works out the suffix" {
  local file
  for file in scripts/check scripts/audit scripts/prune-checkouts.sh; do
    run grep -nw cksum "${file}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: parallel-checkouts R6
@test "the Makefile runs the helper only above the line that starts the container's goals" {
  first="$(grep -n 'checkout-suffix.sh' Makefile | head -n 1 | cut -d: -f1)"
  last="$(grep -n 'checkout-suffix.sh' Makefile | tail -n 1 | cut -d: -f1)"
  # shellcheck disable=SC2016 # The line holds Make's own $(...).
  internal="$(grep -nF 'ifneq ($(filter _%,$(MAKECMDGOALS)),)' Makefile | cut -d: -f1)"

  [[ -n "${first}" && -n "${internal}" ]]
  [[ "${last}" -lt "${internal}" ]]
}

# Covers: parallel-checkouts R11
@test "each package's get.sh has one VERSION line of letters, digits, dots, dashes and underscores" {
  local get
  for get in vendor/*/*/get.sh; do
    [[ "$(grep -c '^VERSION=' "${get}")" -eq 1 ]]
    grep -qE '^VERSION=[A-Za-z0-9._-]+$' "${get}"
  done
}

# Covers: parallel-checkouts R16, Q3; shared-store R4, R7
@test "only the pruner, the cleanup library and the image builder run a command that removes an image or a volume, and no Makefile line does" {
  run grep -rnE 'docker (volume|image) rm|docker rmi|image rm|volume rm' scripts \
    --exclude=prune-checkouts.sh --exclude=cleanup.sh \
    --exclude=build-image.sh --exclude=lifecycle.bash --exclude-dir=breaches
  [[ "${status}" -eq 1 ]]

  run grep -nE 'docker (volume|image) rm|docker rmi' Makefile
  [[ "${status}" -eq 1 ]]
}

# Covers: console-shell Q5
@test "the gate formats and lints the Bash bundle's profile" {
  run grep -c "^  printf '%s\\\\n' src/org.gnu.bash/profile$" scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c 'if ! listing=.*gate_shell_files ' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: display-core Q1
@test "the coverage floor counts the display and the KDL parser, less the code the smoke test proves" {
  grep -qx 'filter = src/org.solibre.kdl/' gcovr.cfg
  grep -qx 'filter = src/org.solibre.display/' gcovr.cfg
  local path
  for path in display-core/sys/drm.cc display-core/devices/ \
    display-core/display.cc display-core/main.cc \
    display-worker/main.cc test-client/main.cc; do
    grep -qx "exclude = src/org.solibre.display/${path}" gcovr.cfg
  done
}

# Covers: seat-helper-split Q1
@test "the coverage floor counts the sandbox's path rules beside its other files" {
  local path
  for path in core/filter.c core/paths.c sys/sandbox.c sys/paths.c sys/check.c; do
    grep -qx "filter = src/org.solibre.sandbox/${path}" gcovr.cfg
  done
}

# Covers: display-core R2
@test "the helper's runtime folder code calls nothing that takes a path from the process's root" {
  run grep -nE '(^|[^A-Za-z0-9_])(chmod|chown|lchown|unlink|rmdir|mkdir|open|stat|lstat|access|rename|symlink|readlink)[[:space:]]*\(' \
    src/org.solibre.display/device-helper/sys/runtime_folder.cc
  [[ "${status}" -eq 1 ]]
}

# Covers: seat-helper-split Q5
@test "helper-core-include finds a system include and a folder a core may not name" {
  local line
  for line in '#include <sys/stat.h>' '#include <unistd.h>' '#include <kdl.h>' \
    '#include "sys/a.h"' '#include "../shared/a.h"' '#include "shared/a/b.h"' \
    '#include "protocol/worker.h"' '#include "protocol/app.h"' \
    '#include "drawing/geometry.h"' '#include "helper-common/sys/a.h"' \
    '#include "device-helper/core/a.h"' '#include "core/a/b.h"'; do
    check_line helper-core-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: seat-helper-split Q5
@test "helper-core-include passes standard names, own headers, shared, helper-common core and the helpers' codecs" {
  local line
  for line in '#include <string>' '#include <expected>' '#include "policy.h"' \
    '#include "shared/transport.h"' '#include "helper-common/core/lines.h"' \
    '#include "core/policy.h"' '#include "protocol/devices.h"' \
    '#include "protocol/processes.h"' 'int x = 1;'; do
    check_line helper-core-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: seat-helper-split Q5
@test "device-helper-escape and process-helper-escape find a folder a helper may not name" {
  local rule line
  for rule in device-helper-escape process-helper-escape; do
    for line in '#include "../x.h"' '#include "display-core/a.h"' \
      '#include "render/a.h"' '#include "core/a/b.h"' '#include "../core/a.h"' \
      '#include "drawing/a.h"' '#include "test-client/core/a.h"' \
      '#include "device-helper/core/a.h"' '#include "process-helper/core/a.h"' \
      '#include "helper-common/a.h"' '#include "helper-common/render/a.h"'; do
      check_line "${rule}" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: seat-helper-split Q5
@test "device-helper-escape and process-helper-escape pass own, helper-common, shared and protocol headers" {
  local rule line
  for rule in device-helper-escape process-helper-escape; do
    for line in '#include "x.h"' '#include "core/a.h"' '#include "sys/a.h"' \
      '#include "shared/a.h"' '#include "protocol/devices.h"' \
      '#include "helper-common/core/a.h"' '#include "helper-common/sys/a.h"' \
      '#include <sys/stat.h>' 'int x = 1;'; do
      check_line "${rule}" "${line}"
      [[ "${status}" -eq 0 ]]
    done
  done
}

# Covers: seat-helper-split Q5
@test "helper-common-escape finds a bare core or sys include and any other folder" {
  local line
  for line in '#include "core/a.h"' '#include "sys/a.h"' '#include "protocol/devices.h"' \
    '#include "../x.h"' '#include "device-helper/core/a.h"' \
    '#include "helper-common/a.h"' '#include "display-core/a.h"'; do
    check_line helper-common-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: seat-helper-split Q5
@test "helper-common-escape passes its own layers by full path, shared and unfoldered includes" {
  local line
  for line in '#include "x.h"' '#include "helper-common/core/lines.h"' \
    '#include "helper-common/sys/serve.h"' '#include "shared/transport.h"' \
    '#include <sys/stat.h>' 'int x = 1;'; do
    check_line helper-common-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: seat-helper-split Q5
@test "each helper's neighbour rule finds the other helper's folder and nothing else" {
  check_line device-helper-neighbour '#include "process-helper/core/a.h"'
  [[ "${status}" -eq 1 ]]
  check_line device-helper-neighbour '// see process-helper/sys/a.cc'
  [[ "${status}" -eq 1 ]]
  check_line device-helper-neighbour '#include "device-helper/core/a.h"'
  [[ "${status}" -eq 0 ]]
  check_line device-helper-neighbour '// the process helper'
  [[ "${status}" -eq 0 ]]
  check_line process-helper-neighbour '#include "../device-helper/core/a.h"'
  [[ "${status}" -eq 1 ]]
  check_line process-helper-neighbour '#include "process-helper/core/a.h"'
  [[ "${status}" -eq 0 ]]
}

# Prints the line to a file at the given path under the work folder, and runs
# the rule over it.
check_line_at() {
  mkdir -p "${work}/${2%/*}"
  printf '%s\n' "$3" >"${work}/$2"
  run scripts/check-lines.sh "$1" "${work}/$2"
}

# Covers: config-server R59
@test "config-file-include finds a system or kit header and a folder other than core" {
  local line
  for line in '#include <sys/stat.h>' '#include <unistd.h>' \
    '#include "server/core/a.h"' '#include "file/a.h"' '#include "../core/a.h"' \
    '#include "core/a/b.h"' '#include "kit/a.h"'; do
    check_line config-file-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-file-include passes standard names, kdl.h, own headers and core headers" {
  local line
  for line in '#include <string>' '#include <kdl.h>' '#include "a.h"' \
    '#include "core/a.h"' 'int x = 1;'; do
    check_line config-file-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-server-core-include finds a header of a folder other than core and file" {
  local line
  for line in '#include <sys/stat.h>' '#include "server/sys/a.h"' \
    '#include "sys/a.h"' '#include "kit/a.h"' '#include "../file/a.h"' \
    '#include "file/a/b.h"'; do
    check_line config-server-core-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-server-core-include passes standard names, kdl.h, own, core and file headers" {
  local line
  for line in '#include <vector>' '#include <kdl.h>' '#include "a.h"' \
    '#include "core/a.h"' '#include "file/a.h"' 'int x = 1;'; do
    check_line config-server-core-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-public-include finds any include but a standard name and core/types.h" {
  local line
  for line in '#include <kdl.h>' '#include <sys/stat.h>' '#include "a.h"' \
    '#include "core/values.h"' '#include "sys/internal.h"' \
    '#include "../core/types.h"'; do
    check_line config-public-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-public-include passes standard names and core/types.h" {
  local line
  for line in '#include <string>' '#include <expected>' \
    '#include "core/types.h"' 'int x = 1;'; do
    check_line config-public-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-client-escape finds a server, file or other header from the library's sys and core" {
  local line
  for line in '#include "server/core/a.h"' '#include "server/sys/a.h"' \
    '#include "file/a.h"' '#include "sys/internal.h"' '#include "../core/a.h"' \
    '#include "core/a/b.h"' '#include "display/a.h"'; do
    check_line_at config-client-escape sys/f "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-client-escape passes core, kit and probe headers, config.h and own headers" {
  local line
  for line in '#include "core/a.h"' '#include "kit/a.h"' \
    '#include "probe/core/a.h"' '#include "probe/sys/a.h"' \
    '#include "config.h"' '#include "a.h"' '#include <sys/stat.h>'; do
    check_line_at config-client-escape sys/f "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-client-escape lets only the probe reach the file layer, and its sys the internal header" {
  check_line_at config-client-escape probe/core/f '#include "file/fixup.h"'
  [[ "${status}" -eq 0 ]]
  check_line_at config-client-escape probe/sys/f '#include "file/fixup.h"'
  [[ "${status}" -eq 0 ]]
  check_line_at config-client-escape probe/sys/f '#include "sys/internal.h"'
  [[ "${status}" -eq 0 ]]
  check_line_at config-client-escape probe/core/f '#include "sys/internal.h"'
  [[ "${status}" -eq 1 ]]
  check_line_at config-client-escape probe/f '#include "server/core/a.h"'
  [[ "${status}" -eq 1 ]]
}

# Covers: config-server R59
@test "config-registry-wire finds the protocol header" {
  local line
  for line in '#include "core/protocol.h"' '#include "../core/protocol.h"' \
    '#include "protocol.h"'; do
    check_line config-registry-wire "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-registry-wire passes other headers" {
  local line
  for line in '#include "core/schema.h"' '#include "protocol_x.h"' \
    '#include <string>' 'int protocol = 1;'; do
    check_line config-registry-wire "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-server-escape finds the client's headers and any other folder" {
  local line
  for line in '#include "core/client.h"' '#include "sys/engine.h"' \
    '#include "probe/core/a.h"' '#include "../x.h"' '#include "core/a/b.h"' \
    '#include "server/a.h"'; do
    check_line config-server-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-server-escape passes the core, file, server and kit headers" {
  local line
  for line in '#include "core/protocol.h"' '#include "file/fixup.h"' \
    '#include "server/core/a.h"' '#include "server/sys/a.h"' \
    '#include "kit/a.h"' '#include "a.h"' '#include <sys/stat.h>'; do
    check_line config-server-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-server-escape prints the client header's line among others in line order" {
  write f '#include "core/client.h"\n#include "core/a.h"\n#include "sys/b.h"\n'
  run scripts/check-lines.sh config-server-escape "${work}/f"
  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "${work}/f:1:#include \"core/client.h\"
${work}/f:3:#include \"sys/b.h\"" ]]
}

# Covers: config-server R59
@test "kit-escape finds any quoted folder but kit" {
  local line
  for line in '#include "core/a.h"' '#include "../x.h"' '#include "kit/a/b.h"' \
    '#include "display/a.h"' '#include "../kit/a.h"'; do
    check_line kit-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "kit-escape passes kit headers, own headers and angle includes" {
  local line
  for line in '#include "kit/a.h"' '#include "a.h"' '#include <sys/stat.h>' \
    'int x = 1;'; do
    check_line kit-escape "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R22
@test "config-path-io finds a path call and the file stream headers" {
  local line
  for line in '  int fd = open(path, O_RDONLY);' 'FILE *f = fopen(p, "r");' \
    'DIR *d = opendir(p);' 'if (stat(p, &st)) {' 'lstat (p, &st);' \
    'ok = access(p, R_OK);' 'q = realpath(p, nullptr);' 'chmod(p, 0600);' \
    '::chown(p, 1, 2);' 'unlink(p);' 'std::rename(a, b);' 'mkdir(p, 0700);' \
    '#include <filesystem>' '#include <fstream>'; do
    check_line config-path-io "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R22
@test "config-path-io passes the calls relative to a descriptor and similar names" {
  local line
  for line in 'int fd = openat(dir, rel, O_RDONLY);' 'fstatat(fd, p, &st, 0);' \
    'fchmodat(fd, p, 0600, 0);' 'fchownat(fd, p, 1, 2, 0);' \
    'unlinkat(fd, p, 0);' 'renameat(a, p, b, q);' 'mkdirat(fd, p, 0700);' \
    'fstat(fd, &st);' 'inotify_add_watch(fd, p, mask);' 'ReadFile(path);' \
    'bool reopen(int x);' '#include <string>'; do
    check_line config-path-io "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R19
@test "config-client-files finds the path calls and every call that makes or changes a file" {
  local line
  for line in 'int fd = open(path, O_RDONLY);' 'unlink(p);' 'mkdir(p, 0700);' \
    '#include <fstream>' 'openat(dir, rel, O_CREAT);' 'mkdirat(fd, p, 0700);' \
    'renameat(a, p, b, q);' 'renameat2(a, p, b, q, 0);' 'unlinkat(fd, p, 0);'; do
    check_line config-client-files "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R19
@test "config-client-files passes the calls a client makes and similar names" {
  local line
  for line in 'connect(fd, addr, len);' 'fstat(fd, &st);' 'ReadFile(path);' \
    'bool reopen(int x);' 'int fd = Open(name);' '#include <string>'; do
    check_line config-client-files "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server R59
@test "config-lib-kdl finds an include of the KDL header or of a file layer header" {
  local line
  for line in '#include <kdl.h>' '  #  include <kdl.h>' \
    '#include "file/fixup.h"' '#include "../file/migrate.h"'; do
    check_line config-lib-kdl "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: config-server R59
@test "config-lib-kdl passes the includes of the library's own files" {
  local line
  for line in '#include "core/client.h"' '#include <vector>' \
    '#include "kit/clock.h"' '#include "migrate.h"' '#include <kdl.hh>' \
    '#include "profile/a.h"'; do
    check_line config-lib-kdl "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: config-server Q1, Q6
@test "the gate runs every config rule, each over its own folder" {
  local rule
  for rule in config-file-include config-server-core-include \
    config-public-include config-client-escape config-registry-wire \
    config-server-escape kit-escape config-path-io config-lib-kdl \
    config-client-files; do
    run grep -c "scripts/check-lines.sh ${rule} " scripts/check
    [[ "${output}" -eq 1 ]]
  done
  run grep -c 'scripts/check-lines.sh cxx-core-include' scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c 'scripts/check-lines.sh cxx-system-include' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Succeeds when clang-tidy reports the headers of the bundle named, by
# .clang-tidy's header filter, which it matches as grep -E does.
tidy_reports() {
  local filter
  filter="$(sed -n 's/^HeaderFilterRegex: //p' .clang-tidy)"
  printf '/os/src/%s/core/a.h\n' "$1" | LC_ALL=C grep -qE -- "${filter}"
}

# Covers: config-server Q1, Q6
@test "the gate formats and lints the config and kit bundles and the coverage floor counts them" {
  local folder
  for folder in src/org.solibre.config src/org.solibre.service-kit \
    tests/org.solibre.config tests/org.solibre.service-kit; do
    run grep -cE "^  .*${folder}([ )]|$)" scripts/check
    [[ "${output}" -ge 1 ]]
    [[ -L "${folder}/.clang-format" ]]
  done
  tidy_reports org.solibre.config
  tidy_reports org.solibre.service-kit
  grep -qx 'filter = src/org.solibre.config/' gcovr.cfg
  grep -qx 'filter = src/org.solibre.service-kit/' gcovr.cfg
  grep -qx 'filter = src/org.solibre.kdl/' gcovr.cfg
  local path
  for path in server/main.cc server/sandbox_rules.cc probe/main.cc; do
    grep -qx "exclude = src/org.solibre.config/${path}" gcovr.cfg
  done
}

# Covers: config-server Q6
@test "the service kit's files are moved out of the display, and the gate names no file of shared/ for unique_fd" {
  local moved
  for moved in shared/unique_fd.h display-core/sys/loop.h \
    display-core/sys/loop.cc display-core/sys/clock.h; do
    [[ ! -e "src/org.solibre.display/${moved}" ]]
  done
  for moved in clock.h event_loop.cc event_loop.h seqpacket.cc seqpacket.h \
    unique_fd.h; do
    [[ -f "src/org.solibre.service-kit/kit/${moved}" ]]
  done
  run grep -n 'unique_fd' scripts/check
  [[ "${status}" -eq 1 ]]
}

# Covers: toolkit-demo Q7
@test "scene-include finds a system header, a library header and a folder other than protocol/app.h" {
  local line
  for line in '#include <unistd.h>' '#include <sys/types.h>' '#include <kdl.h>' \
    '#include "drawing/a.h"' '#include "core/a.h"' '#include "protocol/worker.h"' \
    '#include "../a.h"' '#include "sub/a.h"' '#include "protocol/app.hh"'; do
    check_line scene-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "scene-include passes standard names, its own files and protocol/app.h" {
  local line
  for line in '#include <vector>' '#include <cstdint>' '#include "values.h"' \
    '#include "protocol/app.h"' 'int x = 1;'; do
    check_line scene-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: toolkit-demo Q7
@test "program-core-include passes the scene rules' headers" {
  check_line program-core-include '#include "scene/values.h"'
  [[ "${status}" -eq 0 ]]
  check_line program-core-include '#include "scene/a/b.h"'
  [[ "${status}" -eq 1 ]]
  check_line program-core-include '#include "../scene/values.h"'
  [[ "${status}" -eq 1 ]]
}

# Covers: toolkit-demo Q7
@test "worker-escape passes the scene rules' headers" {
  check_line worker-escape '#include "scene/values.h"'
  [[ "${status}" -eq 0 ]]
  check_line worker-escape '#include "scene/a/b.h"'
  [[ "${status}" -eq 1 ]]
}

# Covers: toolkit-demo R7, Q7
@test "unicode-include finds the headers of libunibreak and SheenBidi" {
  local line
  for line in '#include <linebreak.h>' '#include <graphemebreak.h>' \
    '#include <wordbreak.h>' '#include <unibreakbase.h>' \
    '#include <SheenBidi/SheenBidi.h>' '#include <SheenBidi.h>' \
    '  #  include "SBParagraph.h"' '#include <SheenBidi/SBLine.h>'; do
    check_line unicode-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo R7, Q7
@test "unicode-include passes the port's header and other includes" {
  local line
  for line in '#include "core/unicode.h"' '#include <vector>' '#include "unicode.h"' \
    '#include <sys/stat.h>' '// linebreak.h is the edge' 'int x = 1;'; do
    check_line unicode-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: toolkit-demo R3, Q7
@test "toolkit-public-include finds a system header, a private header and a protocol or display name" {
  local line
  for line in '#include <unistd.h>' '#include <sys/types.h>' '#include "a.h"' \
    '#include "core/a.h"' '#include <solibre/paths.h>' '#include <solibre/other/a.h>' \
    'using protocol::app::Item;' 'solibre::display::X x;'; do
    check_line toolkit-public-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo R3, Q7
@test "toolkit-public-include passes standard and toolkit headers" {
  local line
  for line in '#include <vector>' '#include <expected>' \
    '#include <solibre/toolkit/types.h>' '#include <solibre/toolkit/error.h>' \
    'class Window;' 'solibre::toolkit::Window w;'; do
    check_line toolkit-public-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: toolkit-demo Q7
@test "toolkit-escape lets core name only its own files, error.h, types.h, scene and protocol/app.h" {
  local line
  for line in '#include "a.h"' '#include <vector>' '#include <solibre/toolkit/error.h>' \
    '#include <solibre/toolkit/types.h>' '#include "scene/values.h"' \
    '#include "protocol/app.h"'; do
    check_line_in toolkit-escape core "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "api/a.h"' '#include "sys/a.h"' '#include "../api/a.h"' \
    '#include <solibre/toolkit/window.h>' '#include "protocol/worker.h"' \
    '#include "shared/transport.h"' '#include <solibre/paths.h>' \
    '#include "scene/a/b.h"' '#include "core/a.h"'; do
    check_line_in toolkit-escape core "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "toolkit-escape lets api name only its own files, include and core, never scene or protocol" {
  local line
  for line in '#include "a.h"' '#include <vector>' '#include "core/a.h"' \
    '#include <solibre/toolkit/window.h>' '#include <solibre/toolkit/types.h>'; do
    check_line_in toolkit-escape api "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "scene/values.h"' '#include "protocol/app.h"' \
    '#include "sys/a.h"' '#include "../sys/a.h"' '#include "shared/transport.h"' \
    '#include <solibre/paths.h>'; do
    check_line_in toolkit-escape api "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "toolkit-escape lets sys add core, the three shared headers, the kit's unique_fd.h and paths.h, never api" {
  local line
  for line in '#include "a.h"' '#include "core/a.h"' '#include <vector>' \
    '#include "shared/transport.h"' '#include "shared/sealed.h"' \
    '#include "shared/runtime_layout.h"' '#include <solibre/paths.h>' \
    '#include "kit/unique_fd.h"' \
    '#include "protocol/app.h"' '#include "scene/values.h"' \
    '#include <solibre/toolkit/error.h>'; do
    check_line_in toolkit-escape sys "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "api/a.h"' '#include "../api/a.h"' \
    '#include "shared/devices.h"' '#include "protocol/worker.h"' \
    '#include "kit/event_loop.h"' \
    '#include <solibre/toolkit/window.h>' '#include "drawing/a.h"'; do
    check_line_in toolkit-escape sys "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R37
@test "scene-include lets text_check.cc alone name the compiler's intrinsic headers" {
  local line scene=src/org.solibre.display/scene
  for line in '#include <arm_neon.h>' '#include <tmmintrin.h>' '#include <cpuid.h>'; do
    check_line_at scene-include "${scene}/text_check.cc" "${line}"
    [[ "${status}" -eq 0 ]]
    check_line_at scene-include "${scene}/text_check.h" "${line}"
    [[ "${status}" -eq 1 ]]
    check_line_at scene-include "${scene}/values.cc" "${line}"
    [[ "${status}" -eq 1 ]]
  done
  for line in '#include <immintrin.h>' '#include <unistd.h>' '#include <sys/auxv.h>'; do
    check_line_at scene-include "${scene}/text_check.cc" "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R37
@test "toolkit-escape lets core and sys name scene/text_rope.h, never api" {
  local line='#include "scene/text_rope.h"' layer
  for layer in core sys; do
    check_line_in toolkit-escape "${layer}" "${line}"
    [[ "${status}" -eq 0 ]]
  done
  check_line_in toolkit-escape api "${line}"
  [[ "${status}" -eq 1 ]]
}

# Covers: text-editor R37
@test "toolkit-public-include finds the rope and the scene namespace by name" {
  local line
  for line in 'solibre::display::scene::TextRope rope_;' 'TextRope rope_;' \
    'std::shared_ptr<const scene::TextRope> text_;' '#include "scene/text_rope.h"'; do
    check_line toolkit-public-include "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R37
@test "toolkit-public-include passes a text kept as a detail:: declaration" {
  local line
  for line in 'std::shared_ptr<const detail::AreaRope> text_;' \
    'namespace detail { class AreaRope; }' '#include <solibre/toolkit/area_text.h>'; do
    check_line toolkit-public-include "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: text-editor R37
@test "display-escape never lets the core name scene/text_rope.h" {
  local line
  for line in '#include "scene/text_rope.h"' '#include "../scene/text_rope.h"'; do
    check_line display-escape "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Writes the line to a file at the given path under the work folder, and runs
# the rule over it.
check_line_at() {
  mkdir -p "${work}/${2%/*}"
  write "$2" "$3\n"
  run scripts/check-lines.sh "$1" "${work}/$2"
}

# Covers: desktop R31, R52
@test "app-include lets an app's views and wiring name the public API and its own core" {
  local bundle line
  for bundle in demo desktop files; do
    for line in '#include "a.h"' '#include <vector>' '#include "core/a.h"' \
      '#include <solibre/toolkit/toolkit.h>'; do
      check_line_at app-include "src/org.solibre.${bundle}/view.cc" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include "protocol/app.h"' '#include <solibre/paths.h>' \
      '#include "scene/values.h"' '#include <sys/stat.h>' '#include "../x.h"' \
      '#include "toolkit/core/a.h"' '#include "sys/a.h"' '#include <unistd.h>'; do
      check_line_at app-include "src/org.solibre.${bundle}/view.cc" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: desktop R31, R52
@test "app-include lets an app's core name standard headers and its own files only" {
  local bundle line
  for bundle in demo desktop files; do
    for line in '#include "a.h"' '#include <vector>' 'int x = 1;'; do
      check_line_at app-include "src/org.solibre.${bundle}/core/a.cc" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include <solibre/toolkit/toolkit.h>' '#include "core/a.h"' \
      '#include "../a.h"' '#include <unistd.h>' '#include <solibre/paths.h>'; do
      check_line_at app-include "src/org.solibre.${bundle}/core/a.cc" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: desktop R31, R52
@test "app-include lets an app's sys name standard and system headers, paths.h and its own core" {
  local bundle line
  for bundle in desktop files; do
    for line in '#include "a.h"' '#include <vector>' '#include <sys/stat.h>' \
      '#include <fcntl.h>' '#include <unistd.h>' '#include <solibre/paths.h>' \
      '#include "core/a.h"'; do
      check_line_at app-include "src/org.solibre.${bundle}/sys/a.cc" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include <solibre/toolkit/toolkit.h>' '#include "sys/a.h"' \
      '#include "../a.h"' '#include "protocol/app.h"' '#include <solibre/other.h>'; do
      check_line_at app-include "src/org.solibre.${bundle}/sys/a.cc" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: desktop R31, R52
@test "app-include lets only main.cc name its own sys" {
  local bundle line
  for bundle in demo desktop files; do
    for line in '#include "sys/a.h"' '#include "core/a.h"' '#include <vector>' \
      '#include <solibre/toolkit/toolkit.h>'; do
      check_line_at app-include "src/org.solibre.${bundle}/main.cc" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include <sys/stat.h>' '#include <solibre/paths.h>' \
      '#include "protocol/app.h"'; do
      check_line_at app-include "src/org.solibre.${bundle}/main.cc" "${line}"
      [[ "${status}" -eq 1 ]]
    done
    check_line_at app-include "src/org.solibre.${bundle}/files_main.cc" '#include "sys/a.h"'
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: desktop R31, R52
@test "app-include lets a test name its bundle's headers, but not main.cc" {
  local bundle line
  for bundle in demo desktop files; do
    for line in '#include "core/a.h"' '#include "sys/a.h"' '#include "view.h"' \
      '#include "../../support/check.h"' '#include "protocol/app.h"' \
      '#include <solibre/toolkit/error.h>' '#include <vector>'; do
      check_line_at app-include "tests/org.solibre.${bundle}/core/a.cc" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include "main.cc"' '#include "main.h"' \
      '#include "../../../src/org.solibre.desktop/main.cc"'; do
      check_line_at app-include "tests/org.solibre.${bundle}/core/a.cc" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: desktop R31, R52
@test "app-include lets only Files' tests and the desktop-render tests name Files' view headers" {
  local header folder
  for header in files_window.h files_main.h; do
    for folder in tests/org.solibre.files tests/org.solibre.files/render \
      tests/org.solibre.desktop/render; do
      check_line_at app-include "${folder}/a.cc" "#include \"${header}\""
      [[ "${status}" -eq 0 ]]
    done
    for folder in tests/org.solibre.desktop tests/org.solibre.desktop/core \
      tests/org.solibre.demo/render src/org.solibre.demo; do
      check_line_at app-include "${folder}/a.cc" "#include \"${header}\""
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: text-editor R18, R37
@test "app-include lets Files' views and Text Editor's views and main.cc name Files' browse entry headers" {
  local app file header
  for app in files text-editor; do
    for file in view.cc main.cc; do
      for header in browse/core/browser.h browse/core/listing.h \
        browse/core/files_ports.h browse/folder_view.h; do
        check_line_at app-include "src/org.solibre.${app}/${file}" "#include \"${header}\""
        [[ "${status}" -eq 0 ]]
      done
      for header in browse/core/other.h browse/sys/other.h browse/other.h \
        ../files/browse/core/browser.h; do
        check_line_at app-include "src/org.solibre.${app}/${file}" "#include \"${header}\""
        [[ "${status}" -eq 1 ]]
      done
    done
  done
}

# Covers: text-editor R18, R37
@test "app-include lets only sys, main.cc and tests name browse/sys/folders.h" {
  local app line='#include "browse/sys/folders.h"'
  for app in files text-editor; do
    for file in sys/a.cc main.cc; do
      check_line_at app-include "src/org.solibre.${app}/${file}" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for file in view.cc core/a.cc core/a.h; do
      check_line_at app-include "src/org.solibre.${app}/${file}" "${line}"
      [[ "${status}" -eq 1 ]]
    done
    check_line_at app-include "tests/org.solibre.${app}/core/a.cc" "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: text-editor R18, R37
@test "app-include lets Text Editor's core name standard headers, its own files and browse's core entry headers" {
  local line
  for line in '#include "a.h"' '#include <vector>' '#include "browse/core/browser.h"' \
    '#include "browse/core/listing.h"' '#include "browse/core/files_ports.h"'; do
    check_line_at app-include src/org.solibre.text-editor/core/a.cc "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include <solibre/toolkit/toolkit.h>' '#include "browse/folder_view.h"' \
    '#include "browse/sys/folders.h"' '#include "browse/core/other.h"' \
    '#include <unistd.h>' '#include "../a.h"' '#include "core/a.h"'; do
    check_line_at app-include src/org.solibre.text-editor/core/a.cc "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "app-include keeps Files' browse core to standard headers and its own files" {
  local line
  for line in '#include "a.h"' '#include <vector>'; do
    check_line_at app-include src/org.solibre.files/browse/core/a.cc "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include <solibre/toolkit/toolkit.h>' '#include "core/a.h"' \
    '#include "../sys/a.h"' '#include <unistd.h>' '#include <solibre/paths.h>'; do
    check_line_at app-include src/org.solibre.files/browse/core/a.cc "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "app-include lets browse/sys and Text Editor's sys name system headers, paths.h and their core" {
  local file line
  for file in src/org.solibre.files/browse/sys/a.cc src/org.solibre.text-editor/sys/a.cc; do
    for line in '#include "a.h"' '#include <vector>' '#include <sys/stat.h>' \
      '#include <fcntl.h>' '#include <solibre/paths.h>' '#include "core/a.h"'; do
      check_line_at app-include "${file}" "${line}"
      [[ "${status}" -eq 0 ]]
    done
    for line in '#include <solibre/toolkit/toolkit.h>' '#include "protocol/app.h"' \
      '#include "../a.h"' '#include <solibre/other.h>'; do
      check_line_at app-include "${file}" "${line}"
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: text-editor R18, R37
@test "app-include lets folder_view name the toolkit's public headers and its own core" {
  local line
  for line in '#include <solibre/toolkit/list.h>' '#include "core/browser.h"' \
    '#include "folder_view.h"' '#include <vector>'; do
    check_line_at app-include src/org.solibre.files/browse/folder_view.cc "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "sys/folders.h"' '#include <sys/stat.h>' \
    '#include "protocol/app.h"' '#include "../files_window.h"'; do
    check_line_at app-include src/org.solibre.files/browse/folder_view.cc "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "app-include lets Text Editor's tests name its bundle and Files' browse headers, not main.cc or Files' views" {
  local line
  for line in '#include "core/a.h"' '#include "browse/core/files_ports.h"' \
    '#include "browse/sys/folders.h"' '#include <vector>'; do
    check_line_at app-include tests/org.solibre.text-editor/core/a.cc "${line}"
    [[ "${status}" -eq 0 ]]
  done
  for line in '#include "main.cc"' '#include "files_window.h"' '#include "files_main.h"'; do
    check_line_at app-include tests/org.solibre.text-editor/core/a.cc "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "cxx-system-include lets Text Editor's sys and Files' browse sys name system headers, nothing else of them" {
  local folder
  for folder in org.solibre.text-editor/sys org.solibre.files/browse/sys; do
    check_line_in cxx-system-include "${folder}" '#include <sys/socket.h>'
    [[ "${status}" -eq 0 ]]
  done
  for folder in org.solibre.text-editor org.solibre.text-editor/core \
    org.solibre.files/browse org.solibre.files/browse/core; do
    check_line_in cxx-system-include "${folder}" '#include <sys/socket.h>'
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "program-protocol and no-foreign-display find an include in Text Editor's and browse's files" {
  local folder
  for folder in org.solibre.text-editor/core org.solibre.text-editor \
    org.solibre.files/browse/core org.solibre.files/browse; do
    check_line_in program-protocol "${folder}" '#include "protocol/app.h"'
    [[ "${status}" -eq 1 ]]
    check_line_in no-foreign-display "${folder}" '#include <wayland-client.h>'
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: text-editor R18, R37
@test "the gate runs the app rules over Text Editor's bundle and tests, and formats and lints them" {
  local folder
  for folder in src/org.solibre.text-editor tests/org.solibre.text-editor; do
    run grep -cE "^  .*${folder}([ )]|$)" scripts/check
    [[ "${output}" -ge 1 ]]
    [[ -L "${folder}/.clang-format" ]]
    [[ "$(cd "${folder}" && readlink -f .clang-format)" == "${PWD}/src/org.solibre.udev/.clang-format" ]]
  done
  tidy_reports org.solibre.text-editor
  grep -qx 'filter = src/org.solibre.text-editor/' gcovr.cfg
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'TEXT_EDITOR_DIR}/\*' scripts/check
  [[ "${output}" -ge 1 ]]
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'text_editor_files\[@\]' scripts/check
  [[ "${output}" -ge 3 ]]
  run grep -c "tests/org.solibre.text-editor/\*.cc" scripts/check
  [[ "${output}" -ge 1 ]]
}

# Covers: toolkit-demo R67, Q7
@test "no-foreign-display finds a Wayland, X11 or xcb include" {
  local line
  for line in '#include <wayland-client.h>' '#include <X11/Xlib.h>' \
    '#include <xcb/xcb.h>' '#include "wayland-server.h"' '  #  include <wayland-egl.h>'; do
    check_line no-foreign-display "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo R67, Q7
@test "no-foreign-display passes other includes and text" {
  local line
  for line in '#include <vector>' '#include "core/a.h"' '// no X11 here' \
    'int xcb_free = 1;'; do
    check_line no-foreign-display "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: desktop R10, R66
@test "helper-no-kdl finds a KDL include" {
  local line
  for line in '#include <kdl.h>' '#include "kdl.h"' '#include "kdl/kdl.h"' \
    '  #  include <kdl/parser.h>' '#include "core/kdl_manifest.h"'; do
    check_line helper-no-kdl "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: desktop R10, R66
@test "helper-no-kdl passes other includes and text" {
  local line
  for line in '#include <vector>' '#include "core/ids.h"' '// no kdl here' \
    'int kdl_nodes = 0;' '/// An identity from config/identities.kdl.'; do
    check_line helper-no-kdl "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: desktop R10, R66
@test "program-protocol lets the desktop and Files name no protocol header" {
  local app header
  for app in org.solibre.desktop org.solibre.files; do
    for header in app worker devices processes seat; do
      check_line_in program-protocol "${app}/core" "#include \"protocol/${header}.h\""
      [[ "${status}" -eq 1 ]]
    done
  done
}

# Covers: desktop R66
@test "no-foreign-display finds an include in a desktop or Files file" {
  local app
  for app in org.solibre.desktop org.solibre.files; do
    check_line_in no-foreign-display "${app}/sys" '#include <wayland-client.h>'
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: desktop R10, R66
@test "the gate runs helper-no-kdl over the process helper alone, and the apps' rules over both new bundles" {
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh helper-no-kdl "${process_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c 'DESKTOP_DIR}/\*' scripts/check
  [[ "${output}" -ge 1 ]]
  run grep -c 'FILES_DIR}/\*' scripts/check
  [[ "${output}" -ge 1 ]]
  run grep -c 'desktop_files\[@\]' scripts/check
  [[ "${output}" -ge 3 ]]
}

# Covers: toolkit-demo R67, Q7
@test "program-protocol lets the toolkit name only protocol/app.h" {
  check_line_in program-protocol org.solibre.toolkit/core '#include "protocol/app.h"'
  [[ "${status}" -eq 0 ]]
  local header
  for header in worker devices processes seat; do
    check_line_in program-protocol org.solibre.toolkit/core "#include \"protocol/${header}.h\""
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "cxx-system-include allows system headers in the toolkit's, the desktop's and Files' sys folders alone" {
  local folder
  for folder in org.solibre.toolkit/sys/a org.solibre.toolkit/sys \
    org.solibre.desktop/sys org.solibre.files/browse/sys/a; do
    check_line_in cxx-system-include "${folder}" '#include <sys/socket.h>'
    [[ "${status}" -eq 0 ]]
  done
  for folder in org.solibre.toolkit/core org.solibre.toolkit/api \
    org.solibre.toolkit org.solibre.demo org.solibre.display/display-core/sys \
    org.solibre.desktop org.solibre.desktop/core org.solibre.files \
    org.solibre.files/core org.solibre.files/sys; do
    check_line_in cxx-system-include "${folder}" '#include <sys/socket.h>'
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "the gate runs each new rule once, over its own folders" {
  local rule
  for rule in scene-include unicode-include toolkit-public-include \
    toolkit-escape app-include no-foreign-display; do
    run grep -c "scripts/check-lines.sh ${rule} " scripts/check
    [[ "${output}" -eq 1 ]]
  done
}

# Covers: toolkit-demo Q7
@test "the gate formats and lints the toolkit and demo bundles and the coverage floor counts them" {
  local folder
  for folder in src/org.solibre.toolkit src/org.solibre.demo \
    tests/org.solibre.toolkit tests/org.solibre.demo; do
    run grep -cE "^  .*${folder}([ )]|$)" scripts/check
    [[ "${output}" -ge 1 ]]
    [[ -L "${folder}/.clang-format" ]]
    [[ "$(cd "${folder}" && readlink -f .clang-format)" == "${PWD}/src/org.solibre.udev/.clang-format" ]]
  done
  tidy_reports org.solibre.toolkit
  tidy_reports org.solibre.demo
  grep -qx 'filter = src/org.solibre.toolkit/' gcovr.cfg
  grep -qx 'filter = src/org.solibre.demo/' gcovr.cfg
}

# Covers: desktop R68
@test "the gate formats and lints the desktop's bundle and its pure layer's tests run as the desktop-core kind" {
  local folder
  for folder in src/org.solibre.desktop tests/org.solibre.desktop; do
    run grep -cE "^  .*${folder}([ )]|$)" scripts/check
    [[ "${output}" -ge 1 ]]
    [[ -L "${folder}/.clang-format" ]]
    [[ "$(cd "${folder}" && readlink -f .clang-format)" == "${PWD}/src/org.solibre.udev/.clang-format" ]]
  done
  tidy_reports org.solibre.desktop
  grep -qx 'filter = src/org.solibre.desktop/' gcovr.cfg
  grep -qx '    CXX_LAYERS_desktop-core   := core' Makefile
  # shellcheck disable=SC2016 # The Makefile's variable, not the shell's.
  grep -qx '    CXX_BUNDLE_desktop-core   := $(DESKTOP_BUNDLE)' Makefile
  grep -qE '^        demo-core demo-render desktop-core desktop-render( |$)' Makefile
  grep -qx '    CXX_LAYERS_desktop-render := core' Makefile
}

# Covers: desktop R68
@test "the gate formats and lints Files' bundle and its pure and system layers' tests run as the files-core and files-browse kinds" {
  local folder
  for folder in src/org.solibre.files tests/org.solibre.files; do
    run grep -cE "^  .*${folder}([ )]|$)" scripts/check
    [[ "${output}" -ge 1 ]]
    [[ -L "${folder}/.clang-format" ]]
    [[ "$(cd "${folder}" && readlink -f .clang-format)" == "${PWD}/src/org.solibre.udev/.clang-format" ]]
  done
  tidy_reports org.solibre.files
  grep -qx 'filter = src/org.solibre.files/' gcovr.cfg
  grep -qx '    CXX_LAYERS_files-core     := core' Makefile
  grep -qx '    CXX_LAYERS_files-browse   := browse/sys browse/core' Makefile
  # shellcheck disable=SC2016 # The Makefile's variable, not the shell's.
  grep -qx '    CXX_BUNDLE_files-core     := $(FILES_BUNDLE)' Makefile
  # shellcheck disable=SC2016 # The Makefile's variable, not the shell's.
  grep -qx '    CXX_BUNDLE_files-browse   := $(FILES_BUNDLE)' Makefile
  grep -qE '^        demo-core demo-render desktop-core desktop-render files-core files-browse \\$' Makefile
  grep -qE '^        files-render$' Makefile
  grep -qx '    CXX_LAYERS_files-render   := core' Makefile
  # shellcheck disable=SC2016 # The Makefile's variable, not the shell's.
  grep -qx '    CXX_BUNDLE_files-render   := $(FILES_BUNDLE)' Makefile
}

# Covers: toolkit-demo Q7
@test "the gate lists toolkit.map without a guide and the no-path-literal rule covers both bundles" {
  run grep -c 'No guide:.*src/org.solibre.toolkit/toolkit.map' scripts/check
  [[ "${output}" -eq 1 ]]
  grep -qx '        - src/org.solibre.\*/' .opengrep/solibre.yaml
  [[ "$(grep -c 'src/org.solibre.\*/' .opengrep/solibre.yaml)" -eq 1 ]]
}

# Covers: shared-store R4
@test "cleanup-trap finds a trap command, at the start of a line or after a list" {
  local line
  for line in "trap 'rm -f x' EXIT" "  trap - EXIT" "  trap cleanup EXIT" \
    "cmd; trap '' INT" "make && trap 'exit 1' HUP" "if x; then trap y EXIT; fi" \
    "	trap 'exit 1' HUP INT TERM"; do
    check_line cleanup-trap "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R4
@test "cleanup-trap passes comments, other words and calls of the library" {
  local line
  # shellcheck disable=SC2016 # The lines are text to scan, not to expand.
  for line in '# the trap runs at exit' '  # trap x EXIT' 'cleanup_init' \
    'exit_trap="$(true)"' 'strapped=1' 'printf "a trap\n"'; do
    check_line cleanup-trap "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R4
@test "cleanup-trap lets only the cleanup library and tidy-cached set a trap" {
  local name
  for name in cleanup.sh tidy-cached.sh; do
    mkdir -p "${work}/scripts"
    printf 'trap x EXIT\n' >"${work}/scripts/${name}"
    run scripts/check-lines.sh cleanup-trap "${work}/scripts/${name}"
    [[ "${status}" -eq 0 ]]
  done
  printf 'trap x EXIT\n' >"${work}/scripts/other.sh"
  run scripts/check-lines.sh cleanup-trap "${work}/scripts/other.sh"
  [[ "${status}" -eq 1 ]]
}

# Covers: shared-store R7
@test "image-build-tag finds a docker build with a tag" {
  local line
  # shellcheck disable=SC2016 # The lines are text to scan, not to expand.
  for line in 'docker build --tag x .' 'docker build -t x .' \
    '  docker build --quiet --tag "${IMAGE}" .' 'check x docker build -t y .' \
    '	docker build --platform linux/amd64 --tag z .'; do
    check_line image-build-tag "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R7
@test "image-build-tag passes a build with no tag and other lines" {
  local line
  for line in 'docker build --quiet --check .' 'docker run --rm -t x' \
    '# docker build --tag x' 'sh scripts/build-image.sh x --quiet'; do
    check_line image-build-tag "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R7
@test "image-build-tag lets only the image builder build with a tag" {
  mkdir -p "${work}/scripts"
  printf 'docker build --tag x .\n' >"${work}/scripts/build-image.sh"
  run scripts/check-lines.sh image-build-tag "${work}/scripts/build-image.sh"
  [[ "${status}" -eq 0 ]]
}

# Covers: shared-store R4, R7
@test "the gate runs cleanup-trap and image-build-tag over the Makefile, the scripts and the tools" {
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh cleanup-trap "${cleanup_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh image-build-tag "${cleanup_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R16
@test "store-writes finds a line that spells the store's path, or writes to it" {
  local line
  # shellcheck disable=SC2016 # The lines are text to scan, not to expand.
  for line in 'ls /store/objects' 'cp x "/store/y"' 'STORE_DIR=/store/x' \
    'rm -rf $(STORE)/stage' '	mv a $(STORE)/b' 'touch ${STORE}/c' \
    'mkdir -p $(STORE)/d' 'ln -s a $(STORE)/e' 'install -D a $(STORE)/f' \
    'cp a b && cp a $(STORE)/x' 'echo hi > $(STORE)/g' 'echo >>${STORE}/h' \
    '-v myfoss-os-store:/store'; do
    check_line store-writes "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R16
@test "store-writes passes the variables' definitions, the mounts, comments and other paths" {
  local line
  # shellcheck disable=SC2016 # The lines are text to scan, not to expand.
  for line in 'STORE := /store' 'STORE ?= /store' '    STORE = /store' \
    'readonly STORE=/store' 'export STORE=/store' \
    '    -v "${STORE_VOLUME}:/store"' \
    '# the store is mounted at /store' 'tests/store' 'tools/store/key.py' \
    'ls $(STORE)/x' 'cat ${STORE}/y | wc -l' 'x -> $(STORE)' \
    'echo hi > $(OBJ)/z' 'python -m tools.store --store $(STORE) lock a -- b'; do
    check_line store-writes "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R16
@test "store-writes lets the store's own folder do anything" {
  mkdir -p "${work}/tools/store"
  printf 'rm -rf /store/x\n' >"${work}/tools/store/entries.py"
  run scripts/check-lines.sh store-writes "${work}/tools/store/entries.py"
  [[ "${status}" -eq 0 ]]
}

# Covers: shared-store R16
@test "store-entry finds a use of one of the store's modules" {
  local line
  for line in 'from tools.store.key import object_key' 'import tools.store.cli' \
    'python -m tools.store.cli lock x' 'sh tools/store/entries.py' \
    'PYTHONPATH=. python -m tools.store.__main__'; do
    check_line store-entry "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R16
@test "store-entry passes the package, its command line and other names" {
  local line
  for line in 'from tools.store import main' 'python -m tools.store lock a -- b' \
    '# tools.store.key is private' 'tests/store' 'tools.storefront.x' \
    'import tools.vendortree.record'; do
    check_line store-entry "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R16
@test "store-entry lets the store's own folder use its modules" {
  mkdir -p "${work}/tools/store"
  printf 'from tools.store.key import x\n' >"${work}/tools/store/cli.py"
  run scripts/check-lines.sh store-entry "${work}/tools/store/cli.py"
  [[ "${status}" -eq 0 ]]
}

# Covers: shared-store R16
@test "the gate runs store-writes and store-entry over the Makefile, the scripts and the tools" {
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh store-writes "${cleanup_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh store-entry "${cleanup_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R10
@test "vendor-folder-name finds a line that spells a Subpath mount or an old vendor volume" {
  local line
  for line in 'docker run --mount type=volume,src=s,dst=/x,volume-subpath=vendor/a' \
    'v=volume-subpath=' 'docker volume rm myfoss-os-vendor-libs-org.a' \
    'v=myfoss-os-vendor-' '	-v "myfoss-os-vendor-x-1-abc:/os/x/src"'; do
    check_line vendor-folder-name "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R10
@test "vendor-folder-name passes other names and comments" {
  local line
  for line in 'myfoss-os-build-obj' 'vendor-folders.sh --mounts' \
    '# volume-subpath= is the key' '# myfoss-os-vendor- is the start' \
    'myfoss-os-vendors' 'volume-subpaths'; do
    check_line vendor-folder-name "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R10; two-instances R11
@test "vendor-folder-name lets no file spell a Subpath mount, vendor-folders.sh included" {
  mkdir -p "${work}/scripts"
  local name
  for name in vendor-folders.sh other; do
    printf 'x=type=volume,volume-subpath=vendor/y\n' >"${work}/scripts/${name}"
    run scripts/check-lines.sh vendor-folder-name "${work}/scripts/${name}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R10
@test "vendor-folder-name lets no file spell the old vendor volumes' names" {
  mkdir -p "${work}/scripts"
  printf "PREFIX='myfoss-os-vendor-'\n" >"${work}/scripts/migrate-store"
  run scripts/check-lines.sh vendor-folder-name "${work}/scripts/migrate-store"
  [[ "${status}" -eq 1 ]]
  printf "PREFIX='myfoss-os-vendor-'\n" >"${work}/scripts/vendor-folders.sh"
  run scripts/check-lines.sh vendor-folder-name "${work}/scripts/vendor-folders.sh"
  [[ "${status}" -eq 1 ]]
}

# Covers: shared-store R10
@test "the gate runs vendor-folder-name over the Makefile, the scripts and the tools" {
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh vendor-folder-name "${vendor_name_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: shared-store R17
@test "store-key-pure finds an import of anything but the pure standard modules" {
  local line
  for line in 'import os' 'import subprocess' 'from pathlib import Path' \
    'from tools.store import entries' '    import json' 'import hashlib, os' \
    'from os import path'; do
    check_line store-key-pure "${line}"
    [[ "${status}" -eq 1 ]]
  done
}

# Covers: shared-store R17
@test "store-key-pure passes the four pure modules, the future and other lines" {
  local line
  for line in 'import hashlib' 'from collections.abc import Sequence' \
    'from dataclasses import dataclass' 'from typing import Final' \
    'from __future__ import annotations' '# import os' 'x = "import os"' \
    'important = 1'; do
    check_line store-key-pure "${line}"
    [[ "${status}" -eq 0 ]]
  done
}

# Covers: shared-store R17
@test "the gate runs store-key-pure over the key module" {
  # shellcheck disable=SC2016 # The pattern names the gate's variable.
  run grep -c 'scripts/check-lines.sh store-key-pure "${key_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c "files 'tools/\*/key.py'" scripts/check
  [[ "${output}" -eq 1 ]]
}

# Runs the rule over each line in turn as a file of the given name, and
# fails unless every one gives the given status.
each_line_gives() {
  local rule="$1" file="$2" expected="$3" line status
  shift 3
  mkdir -p "$(dirname "${work}/${file}")"
  for line in "$@"; do
    printf '%s\n' "${line}" >"${work}/${file}"
    status=0
    scripts/check-lines.sh "${rule}" "${work}/${file}" >/dev/null || status=$?
    if [[ "${status}" -ne "${expected}" ]]; then
      printf 'status %s for: %s\n' "${status}" "${line}" >&2
      return 1
    fi
  done
}

# Covers: two-instances R5
@test "docker-create finds a line that runs, creates or starts a container or creates a volume" {
  each_line_gives docker-create scripts/x 1 \
    'docker run --rm x' 'docker create x' '  docker start x' \
    'docker volume create v' 'x=$(docker run -d y)' 'check n docker run y' \
    '	docker  run x'
}

# Covers: two-instances R5
@test "docker-create passes other docker commands, other names and comments" {
  each_line_gives docker-create scripts/x 0 \
    'docker volume ls' 'docker exec x y' 'docker rm x' '# docker run x' \
    'docker-run x' 'mydocker run x' 'docker running' "echo 'no docker'"
}

# Covers: two-instances R5
@test "docker-create lets only Instance's lifecycle file do anything" {
  each_line_gives docker-create scripts/lib/instance/internal/lifecycle.bash 0 \
    'docker run --detach x' 'docker volume create v'
  each_line_gives docker-create scripts/lib/instance/internal/kinds.bash 1 \
    'docker run --detach x'
  each_line_gives docker-create scripts/lib/instance/instance.bash 1 \
    'docker volume create v'
}

# Covers: two-instances R33
@test "docker-call finds docker with any subcommand" {
  each_line_gives docker-call scripts/x 1 \
    'docker rm x' 'docker volume rm v' 'docker rmi i' 'docker ps' \
    'docker volume ls' 'docker inspect x' 'docker exec x y' \
    'docker image prune' 'x=$(docker container ls)' 'docker build .' \
    'docker run x'
}

# Covers: two-instances R33
@test "docker-call passes docker's folder, other names, prose and comments" {
  each_line_gives docker-call scripts/x 0 \
    '# docker rm x' 'docker/step-sandbox/step-sandbox' 'docker-compose x' \
    'cp docker/requirements.txt x' 'the docker daemon is down' 'docker'
}

# Covers: two-instances R33
@test "docker-call lets only Instance's private files and the image builder call docker" {
  each_line_gives docker-call scripts/lib/instance/internal/lifecycle.bash 0 \
    'docker rm x'
  each_line_gives docker-call scripts/lib/instance/internal/kinds.bash 0 \
    'docker volume rm x'
  each_line_gives docker-call scripts/build-image.sh 0 'docker build .'
  each_line_gives docker-call scripts/lib/instance/instance.bash 1 'docker ps'
  each_line_gives docker-call scripts/gate-folder.sh 1 'docker volume rm v'
  each_line_gives docker-call tests/host/x.bats 1 'docker ps'
}

# Covers: two-instances R5
@test "docker-exec finds a docker exec and the sandbox's name" {
  each_line_gives docker-exec scripts/x 1 \
    'docker exec c ls' '  docker  exec -i c ls' 'x=$(docker exec c ls)' \
    'run step-sandbox run' '/usr/local/libexec/solibre/step-sandbox init'
}

# Covers: two-instances R5
@test "docker-exec passes other docker commands and comments" {
  each_line_gives docker-exec scripts/x 0 \
    'docker ps' 'docker execute' '# docker exec c ls' '# step-sandbox'
}

# Covers: two-instances R5
@test "docker-exec lets only Instance's private files spell docker exec" {
  each_line_gives docker-exec scripts/lib/instance/internal/lifecycle.bash 0 \
    'docker exec c step-sandbox run'
  each_line_gives docker-exec scripts/lib/instance/instance.bash 1 \
    'docker exec c ls'
  each_line_gives docker-exec scripts/smoke-display.sh 1 'docker exec c ls'
}

# Covers: two-instances R5
@test "docker-exec lets a list of files leave the sandbox's own folder out, and nothing else of its name" {
  each_line_gives docker-exec scripts/check 0 \
    "  '*.bats' ':!tests/host/*' ':!docker/step-sandbox/tests/*'" \
    "    ':!docker/step-sandbox/*' \"\${LIST[@]}\")"
  each_line_gives docker-exec scripts/check 1 \
    "  ':!docker/step-sandbox/*' && docker exec c ls" \
    'run step-sandbox run'
}

# Covers: two-instances R17
@test "shared-drop finds a docker exec into the shared container that runs no sandbox" {
  each_line_gives shared-drop scripts/lib/instance/internal/lifecycle.bash 1 \
    'docker exec "${SHARED_CONTAINER}" ls' 'docker exec shared sh' \
    'docker exec -i "${_INSTANCE_SHARED}" tar x' \
    '  docker exec --user 0 "${shared}" cat x'
}

# Covers: two-instances R17
@test "shared-drop passes a docker exec that runs the sandbox, another container's and comments" {
  each_line_gives shared-drop scripts/lib/instance/internal/lifecycle.bash 0 \
    'docker exec "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" init --shared' \
    'docker exec shared /usr/local/libexec/solibre/step-sandbox drop x' \
    'docker exec "${name}" ls' '# docker exec shared ls' 'docker ps shared'
}

# Covers: two-instances R17
@test "instance-entry finds a source of internal/ and a call of an _instance:: function" {
  each_line_gives instance-entry scripts/x 1 \
    'source "${here}/internal/lifecycle.bash"' \
    'source scripts/lib/instance/internal/kinds.bash' \
    '_instance::open_run' 'x="$(_instance::name)"' ' . internal/kinds.bash' \
    'run _instance::x'
}

# Covers: two-instances R17
@test "instance-entry passes the public file, its script, other names and comments" {
  each_line_gives instance-entry scripts/x 0 \
    'source scripts/lib/instance/instance.bash' 'instance::open run' \
    '# _instance:: functions are private' 'my_instance::x' \
    'scripts/instance remove' 'internal/readme.md'
}

# Covers: two-instances R25
@test "host-tests finds a command that is not docker, bats' own or a builtin" {
  each_line_gives host-tests tests/host/x.bats 1 \
    '  mktemp' '  grep x y' '  run docker ps | grep a' '  diff a b' \
    '  project_resources | sort' 'x="$(cat file)"' '  sleep 1' \
    '  cd "${d}" && ls' 'bash -c x' '! git status'
}

# Covers: two-instances R25
@test "host-tests passes docker, run, load, skip, builtins, keywords and the file's functions" {
  write h.bats '
setup() {
  root="$(cd "${BATS_TEST_DIRNAME}/.." && pwd -P)"
  local container
  container="$(docker container ls --quiet)"
  [[ -n "${container}" ]] || skip "no instance"
}

helper() {
  docker volume ls --format "{{.Name}}"
}

load "helper"

AT_test "a name; with, a ls command (and mktemp)" {
  local before
  helper | helper >"${BATS_TEST_TMPDIR}/before" 2>&1
  printf -v since "%(%s)T" -1
  run docker exec "${container}" sandbox-tests
  [ "${status}" -eq 0 ]
  if [[ -z "${output}" ]]; then
    echo hi
  fi
  for x in a b; do
    echo "${x}" >>"${BATS_TEST_TMPDIR}/${x}"
  done
}
'
  # The test's keyword is spelled apart so bats does not read it as its own.
  sed 's/^AT_/@/' "${work}/h.bats" >"${work}/h2.bats"
  run scripts/check-lines.sh host-tests "${work}/h2.bats"
  [[ "${status}" -eq 0 ]]
}

# Covers: two-instances R25
@test "host-tests finds a write outside BATS_TEST_TMPDIR" {
  each_line_gives host-tests tests/host/x.bats 1 \
    '  echo x >/tmp/x' '  echo x > "${out}"' '  echo x >>log' \
    '  printf x >"${HOME}/x"' '  echo x 1>file' '  echo x >"${TMPDIR}/x"'
}

# Covers: two-instances R25
@test "host-tests passes a write under BATS_TEST_TMPDIR and a redirect of a stream" {
  each_line_gives host-tests tests/host/x.bats 0 \
    '  echo x >"${BATS_TEST_TMPDIR}/x"' '  echo x >>"${BATS_TEST_TMPDIR}/x"' \
    '  echo x >"$BATS_TEST_TMPDIR/x"' '  echo x >&2' '  echo x 2>&1' \
    '  # mktemp > /tmp/x'
}

# Covers: two-instances R25
@test "host-tests reads a missing file as an error" {
  run scripts/check-lines.sh host-tests "${work}/none.bats"
  [[ "${status}" -eq 2 ]]
}

# Covers: two-instances R38
@test "rootfs-export finds a docker build with --output" {
  each_line_gives rootfs-export scripts/x 1 \
    'docker build --output type=local,dest=x .' \
    'docker buildx build --output=type=tar .' '  --output type=tar \' \
    'docker build --quiet --target rootfs --output "${dest}" .'
}

# Covers: two-instances R38
@test "rootfs-export passes a build with no output, other lines and comments" {
  each_line_gives rootfs-export scripts/x 0 \
    'docker build --quiet --tag x .' '# docker build --output x .' \
    'docker run --output x' '  --outputs x' 'echo --output'
}

# Covers: two-instances R38
@test "rootfs-export lets only the image builder export a root filesystem" {
  each_line_gives rootfs-export scripts/build-image.sh 0 \
    'docker build --output type=tar,dest=x .'
  each_line_gives rootfs-export scripts/other.sh 1 \
    'docker build --output type=tar,dest=x .'
}

# Covers: two-instances R17
@test "sandbox-privilege finds SYS_ADMIN outside the capabilities, the sandbox and its tests" {
  each_line_gives sandbox-privilege scripts/x 1 \
    'docker run --cap-add SYS_ADMIN x' 'SYS_ADMIN' '  - SYS_ADMIN'
  each_line_gives sandbox-privilege Dockerfile 1 'RUN echo SYS_ADMIN'
}

# Covers: two-instances R17
@test "sandbox-privilege lets the capabilities, the sandbox and its tests spell SYS_ADMIN" {
  each_line_gives sandbox-privilege docker/instance/capabilities 0 'SYS_ADMIN'
  each_line_gives sandbox-privilege docker/instance/seccomp.json 0 '"CAP_SYS_ADMIN"'
  each_line_gives sandbox-privilege docker/step-sandbox/step-sandbox 0 \
    'capsh --has-p=cap_sys_admin # SYS_ADMIN' 'echo SYS_ADMIN'
  each_line_gives sandbox-privilege docker/step-sandbox/tests/sandbox.bats 0 \
    'SYS_ADMIN'
  each_line_gives sandbox-privilege scripts/x 0 '# SYS_ADMIN is needed'
}

# Covers: two-instances R17
@test "sandbox-privilege finds a program the sandbox runs by a path under the checkout, the work folder, the store or the tree" {
  each_line_gives sandbox-privilege docker/step-sandbox/step-sandbox 1 \
    '/checkout/bin/tool' '  exec /work/x arg' '  . /store/x' \
    '  "/os/build/x" arg' 'x && /checkout/y' 'if [ a ]; then /os/x; fi' \
    '  source ./lib' '  . "${dir}/lib"' '(/work/x)'
}

# Covers: two-instances R17
@test "sandbox-privilege passes a sandbox that names those folders only as arguments" {
  each_line_gives sandbox-privilege docker/step-sandbox/step-sandbox 0 \
    'mount --bind /checkout "${root}/os"' 'cd /work' 'echo "/store"' \
    'readonly CHECKOUT=/checkout' 'test -d /os/build' '# . /checkout/x' \
    'sourced=1' 'resource x'
}

# Covers: two-instances R17
@test "sandbox-privilege lets a file outside the sandbox run programs under those folders" {
  each_line_gives sandbox-privilege scripts/x 0 '/checkout/bin/tool' '. /os/x'
}

# Covers: two-instances R42
@test "docker-name finds the project's name" {
  each_line_gives docker-name scripts/x 1 \
    'NAME=softwareforliberty-solibre-os-main' \
    '# softwareforliberty-solibre-os' \
    'docker ps --filter name=softwareforliberty-solibre-os-'
  each_line_gives docker-name tests/scripts/x.bats 1 \
    'softwareforliberty-solibre-os-dev'
}

# Covers: two-instances R42
@test "docker-name passes other names" {
  each_line_gives docker-name scripts/x 0 \
    'myfoss-os-dev' 'solibre-os' 'softwareforliberty' 'x=instance-name.sh'
}

# Covers: two-instances R42
@test "docker-name lets only instance-name.sh and the Dockerfile's title label spell it" {
  each_line_gives docker-name scripts/instance-name.sh 0 \
    'readonly PREFIX=softwareforliberty-solibre-os'
  each_line_gives docker-name Dockerfile 0 \
    'LABEL org.opencontainers.image.title="softwareforliberty-solibre-os-dev" \' \
    'org.opencontainers.image.title="softwareforliberty-solibre-os-dev" \'
  each_line_gives docker-name Dockerfile 1 \
    'LABEL org.opencontainers.image.vendor="softwareforliberty-solibre-os" \' \
    'RUN echo softwareforliberty-solibre-os'
}

# Covers: two-instances R35
@test "old-names finds the old name anywhere, comments included" {
  each_line_gives old-names scripts/x 1 \
    'VOLPFX=myfoss-os' 'docker volume rm myfoss-os-store' \
    '# myfoss-os-build-obj' 'x=myfoss-os'
  each_line_gives old-names tests/scripts/x.bats 1 'myfoss-os-dev'
  each_line_gives old-names Makefile 1 'VOLPFX := myfoss-os'
}

# Covers: two-instances R42
@test "instance-name.sh spells the project's name softwareforliberty-solibre-os, and only that" {
  run grep -c "^readonly NAME_PREFIX='softwareforliberty-solibre-os'\$" scripts/instance-name.sh
  [[ "${output}" -eq 1 ]]
  run grep -c "NAME_PREFIX=" scripts/instance-name.sh
  [[ "${output}" -eq 1 ]]
}

# Covers: two-instances R35
@test "old-names passes the new name and other names" {
  each_line_gives old-names scripts/x 0 \
    'softwareforliberty-solibre-os-dev' 'myfoss' 'my-foss-os' 'solibre-os'
}

# Covers: two-instances R20
@test "store-writer finds the option outside Instance's folder, and passes comments and Instance's own calls" {
  each_line_gives store-writer scripts/prune-checkouts.sh 1 \
    '  "${INSTANCE_CLI}" shared --store-writer tools -- true' \
    'scripts/instance shared --store-writer tools -- env x'
  each_line_gives store-writer scripts/prune-checkouts.sh 0 \
    '# Passes --store-writer to nothing.' 'instance shared tools -- true'
  each_line_gives store-writer scripts/lib/instance/internal/seeds.bash 0 \
    '      options+=(--store-writer)'
}

# Covers: two-instances R11
@test "store-writes lets the Step sandbox spell /store in its binds" {
  each_line_gives store-writes docker/step-sandbox/step-sandbox 0 \
    'mount --bind /store/seed "${root}/seed"' 'mkdir -p /store/x'
  each_line_gives store-writes scripts/x 1 'mount --bind /store/seed /seed'
}

# Covers: fuzz-memory R10, R16
@test "fuzz-run finds the fuzzer's run options in a script, a recipe or a test outside the runner" {
  each_line_gives fuzz-run scripts/audit 1 \
    '  ./x -runs=0 corpus' '  ./x -max_total_time=60 corpus' \
    '  ./x -merge=1 a b'
  each_line_gives fuzz-run tests/scripts/x.bats 1 '  ./x -runs=0 corpus'
  each_line_gives fuzz-run tools/store/cli.py 1 'run("-merge=1")'
}

# Covers: fuzz-memory R10, R16
@test "fuzz-run passes a comment and the runner's own files" {
  each_line_gives fuzz-run scripts/audit 0 \
    '# Replays with -runs=0.' '    # -merge=1 is the store'"'"'s.'
  each_line_gives fuzz-run tools/fuzzcheck/fuzzer.py 0 \
    'OPTIONS = "-runs=0"' 'x = "-max_total_time=5"' 'y = "-merge=1"'
  each_line_gives fuzz-run tests/fuzzcheck/test_fuzzer.py 0 'x = "-runs=0"'
}

# Covers: fuzz-memory R11, R16
@test "fuzz-run lets the store's corpora module and its test spell -merge=1 and nothing else" {
  each_line_gives fuzz-run tools/store/corpora.py 0 'cmd = [*command, "-merge=1"]'
  each_line_gives fuzz-run tests/store/test_corpora.py 0 'assert "-merge=1" in args'
  each_line_gives fuzz-run tools/store/corpora.py 1 'cmd = ["-runs=0"]' \
    'cmd = ["-max_total_time=1"]'
}

# Covers: fuzz-memory R16
@test "fuzz-run exempts nothing in the Makefile or the fuzz tests: no recipe runs a harness" {
  each_line_gives fuzz-run Makefile 1 \
    "${tab}cd \$(FUZZ_OBJ) && ./\$(1) -max_total_time=\$(FUZZ_TIME) -timeout=10 corpus-\$(1)" \
    "${tab}./x -runs=0 corpus" "${tab}./x -merge=1 a b"
  each_line_gives fuzz-run tests/scripts/fuzz.bats 1 \
    '  [[ "${output}" == *"-max_total_time=60 -timeout=10 "* ]]'
}

# Covers: fuzz-memory R10, R16
@test "the gate runs fuzz-run over the Makefile, the scripts, the tools and the tests" {
  run grep -c 'scripts/check-lines.sh fuzz-run "${fuzz_run_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
}

@test "fuzz-core-pure finds an import of anything but the pure modules" {
  each_line_gives fuzz-core-pure tools/fuzzcheck/core.py 1 \
    'import os' 'import subprocess' 'from pathlib import Path' \
    'import time' 'from tools.fuzzcheck import check' '    import json' \
    'import datetime, os' 'from os import path'
}

@test "fuzz-core-pure passes the pure modules, the future and other lines" {
  each_line_gives fuzz-core-pure tools/fuzzcheck/core.py 0 \
    'from __future__ import annotations' 'import dataclasses' \
    'from collections.abc import Mapping' 'from dataclasses import dataclass' \
    'import datetime' 'from datetime import date' 'import enum' \
    'from enum import Enum' 'from typing import Final' '# import os' \
    'x = "import os"' 'important = 1'
}

@test "fuzz-check-pure finds an edge, a process or a file module" {
  each_line_gives fuzz-check-pure tools/fuzzcheck/check.py 1 \
    'import os' 'import subprocess' 'from tools.fuzzcheck.store import corpus' \
    'from tools.fuzzcheck import store' 'import tools.fuzzcheck.make' \
    'from tools.store import cli' 'import time'
}

@test "fuzz-check-pure passes the pure modules, pathlib, the core and other lines" {
  each_line_gives fuzz-check-pure tools/fuzzcheck/check.py 0 \
    'from __future__ import annotations' 'from pathlib import Path' \
    'from typing import Protocol' 'from dataclasses import dataclass' \
    'from tools.fuzzcheck.core import Outcome, seconds' \
    'from tools.fuzzcheck.core import (' '# import subprocess' 'x = "import os"'
}

# Covers: fuzz-memory R16, R22
@test "fuzz-entry finds a script or a test naming one of the runner's modules" {
  each_line_gives fuzz-entry scripts/audit 1 \
    'python -m tools.fuzzcheck.core' 'import tools.fuzzcheck.check' \
    'x=tools/fuzzcheck/make.py'
  each_line_gives fuzz-entry tests/scripts/x.bats 1 'python -m tools.fuzzcheck.__main__'
}

# Covers: fuzz-memory R16, R22
@test "fuzz-entry passes the package, its command line, the runner's own files and comments" {
  each_line_gives fuzz-entry scripts/audit 0 \
    'python -m tools.fuzzcheck --store "${STORE}"' '"tools/fuzzcheck",' \
    '# tools.fuzzcheck.core is pure.' 'tests/fuzzcheck'
  each_line_gives fuzz-entry tools/fuzzcheck/check.py 0 \
    'from tools.fuzzcheck.core import seconds'
  each_line_gives fuzz-entry tests/fuzzcheck/test_core.py 0 \
    'from tools.fuzzcheck import core' 'import tools.fuzzcheck.check'
}

# Covers: fuzz-memory R16, R22
@test "the gate runs the three fuzz runner rules over their files" {
  run grep -c 'scripts/check-lines.sh fuzz-core-pure "${fuzz_core_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c 'scripts/check-lines.sh fuzz-check-pure "${fuzz_check_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  run grep -c 'scripts/check-lines.sh fuzz-entry "${fuzz_entry_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
}

# Covers: two-instances R5, R17, R20, R25, R33, R35, R38, R42
@test "the gate runs each boundary rule of two-instances over the files it governs" {
  local rule list
  while read -r rule list; do
    # shellcheck disable=SC2016 # The pattern names the gate's variable.
    run grep -c "scripts/check-lines.sh ${rule} \"\${${list}\[@\]}\"" scripts/check
    [[ "${output}" -eq 1 ]]
  done <<'RULES'
docker-create docker_files
docker-call docker_files
docker-exec exec_files
shared-drop shared_files
instance-entry entry_files
host-tests host_files
rootfs-export image_files
sandbox-privilege image_files
docker-name name_files
old-names name_files
store-writer writer_files
RULES
}

# Covers: two-instances R5, R33, R35
@test "the gate leaves no file out of a boundary rule until converted" {
  run grep -c 'two-instances: until converted\|_UNTIL' scripts/check
  [[ "${output}" -eq 0 ]]
}

# Covers: two-instances R35, R42
@test "the scripts, tests and Makefile make no name of the old layout" {
  run grep -rnE -e '-build-obj|-run-[<$]|-tree-[<$]|myfoss-os' Makefile Dockerfile scripts docker tests \
    --exclude=check-lines.sh --exclude=check_lines.bats --exclude=make_targets.bats \
    --exclude=prune_checkouts.bats --exclude=readme.bats --exclude-dir=breaches \
    --exclude-dir=fuzz --exclude-dir=build
  [[ "${status}" -eq 1 ]]
}

# Covers: step-log R20
@test "step-log-file finds a script or the Makefile naming the step log or its folder" {
  each_line_gives step-log-file scripts/lib/instance/internal/runs.bash 1 \
    'cat /work/logs/steps.log' 'x=logs/steps.log.1' 'ls /work/logs'
  each_line_gives step-log-file Makefile 1 'cat steps.log'
}

# Covers: step-log R20
@test "step-log-file passes the sandbox's own files and other lines" {
  each_line_gives step-log-file docker/step-sandbox/step-sandbox 0 \
    'log_file=/work/logs/steps.log'
  each_line_gives step-log-file docker/step-sandbox/tests/sandbox.bats 0 \
    'cat /work/logs/steps.log'
  each_line_gives step-log-file scripts/lib/instance/internal/runs.bash 0 \
    'step-sandbox log "${line}"' '# The step log is private.'
}

# Covers: step-log R12
@test "time-line-format finds a printf of a start line or a failed end line" {
  each_line_gives time-line-format scripts/lib/instance/internal/steplog.bash 1 \
    "printf '[%s] start: %s'" "  printf '[%s] ==> %s failed (%d s)\\n' x" \
    "printf '%s\\n' '[x] start: y'"
  each_line_gives time-line-format scripts/audit 1 "printf '[%s] start: %s\\n'"
}

# Covers: step-log R12
@test "time-line-format passes the files that print time lines and other lines" {
  each_line_gives time-line-format scripts/step-times.sh 0 \
    "printf '[%s] start: %s\\n' x y"
  each_line_gives time-line-format scripts/run-times.sh 0 \
    "printf '[%s] ==> %s failed (%d s)\\n' x"
  each_line_gives time-line-format docker/step-sandbox/step-sandbox 0 \
    "printf '[%s] start: %s\\n' x y"
  each_line_gives time-line-format scripts/smoke-test.sh 0 \
    "printf '[%s] start: boot %s\\n' x y"
  each_line_gives time-line-format scripts/lib/instance/internal/steplog.bash 0 \
    'step::start "${name}"' '# a line holding ] start: is a time line'
}

# Covers: step-log R14
@test "step-log-entry finds a line naming the summariser's awk program" {
  each_line_gives step-log-entry scripts/check 1 \
    'awk -f scripts/lib/step-log/summary.awk' 'x=summary.awk'
  each_line_gives step-log-entry tests/scripts/x.bats 1 'awk -f summary.awk'
}

# Covers: step-log R14
@test "step-log-entry passes the summariser, its own folder and comments" {
  each_line_gives step-log-entry scripts/step-log 0 \
    'awk -f "${dir}/lib/step-log/summary.awk"'
  each_line_gives step-log-entry scripts/lib/step-log/summary.awk 0 \
    '# summary.awk reads time lines.'
  each_line_gives step-log-entry scripts/check 0 'scripts/step-log "${file}"'
}

# Covers: step-log R20, R12, R14
@test "the gate runs the three step log rules over their files" {
  local rule list
  while read -r rule list; do
    # shellcheck disable=SC2016 # The pattern names the gate's variable.
    run grep -c "scripts/check-lines.sh ${rule} \"\${${list}\[@\]}\"" scripts/check
    [[ "${output}" -eq 1 ]]
  done <<'RULES'
step-log-file docker_files
time-line-format docker_files
step-log-entry log_entry_files
RULES
}

# Covers: gate-speed-3 R22
@test "cpu-weight finds a line naming a cgroup's CPU weight" {
  each_line_gives cpu-weight scripts/audit 1 \
    'echo 10 >"${cgroup}/cpu.weight"' 'x=cpu.weight'
  each_line_gives cpu-weight Makefile 1 '	echo 10 >cpu.weight'
}

# Covers: gate-speed-3 R22
@test "cpu-weight passes comments and other lines" {
  each_line_gives cpu-weight scripts/audit 0 \
    '# The weight is the setup'"'"'s: cpu.weight.' 'cpu_weight=10' 'cpu weight'
}

# Covers: gate-speed-3 R18
@test "pass-tag finds the tag not followed by a dot" {
  each_line_gives pass-tag scripts/check 1 \
    'tag=full-run-pass' 'records key full-run-pass "${tree}"' \
    'x="full-run-pass"' 'full-run-pass-x'
}

# Covers: gate-speed-3 R18
@test "pass-tag passes the file's name, comments and other lines" {
  each_line_gives pass-tag scripts/check 0 \
    'source scripts/full-run-pass.sh' '# full-run-pass is the tag.' \
    'full_run_pass::record' 'full run pass'
}

# Covers: gate-speed-3 R27
@test "inputs-entry finds a script or a test naming one of the recorder's modules" {
  each_line_gives inputs-entry scripts/check 1 \
    'python -m tools.inputtrace --root /os' 'x=tools/inputtrace/cli.py' \
    'import tools.inputtrace.trace' 'python3 -m tools.inputtrace'
  each_line_gives inputs-entry tests/scripts/x.bats 1 'python -m tools.inputtrace'
}

# Covers: mutation-build-reuse R15
@test "inputs-entry finds the package form of an import" {
  each_line_gives inputs-entry tools/store/units.py 1 \
    'from tools.inputtrace import trace' 'import tools.inputtrace' \
    'from  tools.inputtrace import library' '    import tools.inputtrace  '
}

# Covers: mutation-build-reuse R15
@test "inputs-entry leaves out the recorder's own files and tests" {
  grep -F "':!tools/inputtrace/*'" scripts/check
  grep -F "':!tests/inputtrace/*'" scripts/check
}

# Covers: mutation-build-reuse R15
@test "inputs-entry lets through the library import in unit_records.py only" {
  each_line_gives inputs-entry tools/store/unit_records.py 0 \
    'from tools.inputtrace import library' 'from tools.inputtrace import library  '
  each_line_gives inputs-entry tools/store/unit_records.py 1 \
    'from tools.inputtrace import trace' 'import tools.inputtrace' \
    'from tools.inputtrace import library, trace' \
    'from tools.inputtrace import library as lib'
  each_line_gives inputs-entry tools/store/units.py 1 \
    'from tools.inputtrace import library'
  each_line_gives inputs-entry tests/store/test_unit_records.py 1 \
    'from tools.inputtrace import library'
}

# Covers: gate-speed-3 R27
@test "inputs-entry passes comments and other lines" {
  each_line_gives inputs-entry scripts/check 0 \
    '# tools/inputtrace/ is run by the audit.' 'tools/inputs' 'x=tools/inputtrace'
}

# Covers: gate-speed-3 R30
@test "inputs-core-pure finds an import of anything but the pure modules" {
  each_line_gives inputs-core-pure tools/inputtrace/inputs.py 1 \
    'import os' 'import subprocess' 'from pathlib import Path' \
    'import time' 'from tools.inputtrace import trace' '    import json' \
    'import enum, os' 'from os import path' 'import collections.abc'
}

# Covers: gate-speed-3 R30
@test "inputs-core-pure passes the pure modules, the future and other lines" {
  each_line_gives inputs-core-pure tools/inputtrace/inputs.py 0 \
    'from __future__ import annotations' 'import dataclasses' \
    'from collections.abc import Mapping' 'from dataclasses import dataclass' \
    'import enum' 'from enum import Enum' 'from typing import Final' \
    '# import os' 'x = "import os"' 'important = 1'
}

# Covers: mutation-build-reuse R15
@test "inputs-leaf finds a line naming the store in the recorder" {
  each_line_gives inputs-leaf tools/inputtrace/library.py 1 \
    'from tools.store import key' 'import tools.store.key' \
    'x = "tools/store/key.py"' 'from tools import store  # tools.store'
}

# Covers: mutation-build-reuse R15
@test "inputs-leaf passes comments and other lines" {
  each_line_gives inputs-leaf tools/inputtrace/library.py 0 \
    '# The store imports tools.store only through the library.' \
    'from tools.inputtrace import trace' 'x = tools_store' 'store = 1'
}

# Covers: mutation-build-reuse R15
@test "the gate runs inputs-leaf over the recorder's files" {
  run grep -c 'scripts/check-lines.sh inputs-leaf "${inputs_leaf_files\[@\]}"' scripts/check
  [[ "${output}" -eq 1 ]]
  grep -F "files 'tools/inputtrace/*'" scripts/check
}

# Covers: gate-speed-3 R18, R22, R27, R30
@test "the gate runs the four gate-speed-3 rules over their files" {
  local rule list
  while read -r rule list; do
    # shellcheck disable=SC2016 # The pattern names the gate's variable.
    run grep -c "scripts/check-lines.sh ${rule} \"\${${list}\[@\]}\"" scripts/check
    [[ "${output}" -eq 1 ]]
  done <<'RULES'
cpu-weight cpu_files
pass-tag pass_files
inputs-entry inputs_files
inputs-core-pure inputs_core_files
RULES
}

# Covers: mutation-scope R4
@test "mutation-steps-home finds an assignment of any of the ten settings and scripts" {
  each_line_gives mutation-steps-home scripts/audit 1 \
    'readonly MULL_PROGRAM="${MULL_KEY}"'"'"'set -eu' 'readonly MUTATION_MIN=80' \
    'MULL_TIMEOUT_MS=1' '  readonly MULL_CC=x' 'readonly MULL_CXX=x' \
    'EQUIVALENT_MUTANTS=/x' 'readonly MULL_KEY='"'"'f() {' 'PLAN_BUILDS=x' \
    'readonly MULL_SCORE=x' 'readonly PRINT_PROGRAMS=x'
}

# Covers: mutation-scope R4
@test "mutation-steps-home passes a use, a comment and other names" {
  each_line_gives mutation-steps-home scripts/audit 0 \
    'sh -c "${MULL_PROGRAM}" sh "$1"' '# readonly MULL_PROGRAM=x' \
    'MULL_KEY_TEXT="${MULL_KEY}"' 'readonly MUTATION_SCORE=x' \
    'x="${MUTATION_MIN}"' 'local MULL_CCX=1'
}

# Covers: mutation-scope R4, R23
@test "mutation-steps-entry finds a file but the audit sourcing the steps file" {
  each_line_gives mutation-steps-entry scripts/mutation 1 \
    'source "${BASH_SOURCE[0]%/*}/mutation-steps.sh"' '. scripts/mutation-steps.sh' \
    '  source scripts/mutation-steps.sh' 'x && . "${dir}/mutation-steps.sh"'
  each_line_gives mutation-steps-entry tests/scripts/x.bats 1 \
    'source scripts/mutation-steps.sh'
}

# Covers: mutation-scope R4, R23
@test "mutation-steps-entry passes the audit, comments and other lines" {
  each_line_gives mutation-steps-entry scripts/audit 0 \
    'source "${BASH_SOURCE[0]%/*}/mutation-steps.sh"'
  each_line_gives mutation-steps-entry scripts/mutation 0 \
    '# shellcheck source=scripts/mutation-steps.sh' \
    '# Usage: source scripts/mutation-steps.sh' 'x=scripts/mutation-steps.sh' \
    'echo mutation-steps.sh'
}

# Covers: mutation-scope R23
@test "inputs-entry leaves out the steps file in place of the audit" {
  grep -F "':!scripts/mutation-steps.sh' ':!scripts/check'" scripts/check
  run grep -F "':!scripts/audit'" scripts/check
  [[ "${status}" -eq 1 ]]
}

# Covers: mutation-scope R4, R23
@test "the gate runs the two mutation-steps rules over their files" {
  local rule list
  while read -r rule list; do
    # shellcheck disable=SC2016 # The pattern names the gate's variable.
    run grep -c "scripts/check-lines.sh ${rule} \"\${${list}\[@\]}\"" scripts/check
    [[ "${output}" -eq 1 ]]
  done <<'RULES'
mutation-steps-home steps_home_files
mutation-steps-entry steps_entry_files
RULES
}

# Covers: mutation-scope R2
@test "scope-core-pure finds an import of anything but the pure modules" {
  each_line_gives scope-core-pure tools/mutationscope/scope.py 1 \
    'import os' 'import subprocess' 'from pathlib import Path' \
    'import time' 'from tools.mutationscope import cli' '    import json' \
    'import enum, os' 'from os import path' 'import collections.abc'
}

# Covers: mutation-scope R2
@test "scope-core-pure passes the pure modules, the future and other lines" {
  each_line_gives scope-core-pure tools/mutationscope/scope.py 0 \
    'from __future__ import annotations' 'import dataclasses' \
    'from collections.abc import Mapping' 'from dataclasses import dataclass' \
    'import enum' 'from enum import Enum' 'from typing import Final' \
    '# import os' 'x = "import os"' 'important = 1'
}

# Covers: mutation-scope R2
@test "scope-entry finds a script or a test naming one of the tool's modules" {
  each_line_gives scope-entry scripts/audit 1 \
    'python -m tools.mutationscope.scope' 'import tools.mutationscope.cli' \
    'x=tools/mutationscope/scope.py'
  each_line_gives scope-entry tests/scripts/x.bats 1 \
    'python -m tools.mutationscope.__main__' \
    'from tools.mutationscope.scope import changed_programs'
}

# Covers: mutation-scope R2
@test "scope-entry passes the package, its command line, the tool's own files and comments" {
  each_line_gives scope-entry scripts/audit 0 \
    'python -m tools.mutationscope --inputs "${file}"' '"tools/mutationscope",' \
    '# tools.mutationscope.scope is pure.' 'tests/mutationscope'
  each_line_gives scope-entry tests/scripts/audit.bats 0 \
    'from tools.mutationscope import changed_programs'
  each_line_gives scope-entry tools/mutationscope/cli.py 0 \
    'from tools.mutationscope.scope import changed_programs'
  each_line_gives scope-entry tests/mutationscope/test_cli.py 0 \
    'from tools.mutationscope.cli import run' 'import tools.mutationscope.scope'
}

# Covers: mutation-scope R2
@test "the gate runs the two scope tool rules over their files" {
  local rule list
  while read -r rule list; do
    # shellcheck disable=SC2016 # The pattern names the gate's variable.
    run grep -c "scripts/check-lines.sh ${rule} \"\${${list}\[@\]}\"" scripts/check
    [[ "${output}" -eq 1 ]]
  done <<'RULES'
scope-core-pure scope_core_files
scope-entry scope_entry_files
RULES
}

# Covers: mutation-scope R2
@test "the Makefile and pyproject.toml run the scope tool's tests" {
  grep -F 'tests/inputtrace tests/mutationscope' Makefile
  grep -F '"tests/mutationscope",' pyproject.toml
}
