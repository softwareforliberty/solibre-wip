# Covers: filesystem-hierarchy R15
#
# Needs `make build` first. Run in the build container with the repository
# at /os.

archive=build/initramfs.cpio

@test "the archive is in the newc format" {
  [[ "$(head -c 6 "${archive}")" == 070701 ]]
}

@test "the archive holds /init and the mount point folders only" {
  run bash -c "cpio -t <'${archive}' 2>/dev/null | sort"

  [[ "${output}" == "init
virtual
virtual/devices
virtual/kernel
virtual/processes
virtual/runtime
volumes" ]]
}

@test "every entry is owned by root, and none is a device node" {
  run bash -c "cpio -tv <'${archive}' 2>/dev/null"

  [[ "${status}" -eq 0 ]]
  while read -r mode _ owner group _; do
    [[ "${owner}" == root && "${group}" == root ]]
    [[ "${mode}" != [cb]* ]]
  done <<<"${output}"
}

@test "/init is a static x86_64 executable with mode 0755" {
  run bash -c "cpio -tv <'${archive}' 2>/dev/null | grep ' init\$'"
  [[ "${output}" == "-rwxr-xr-x"* ]]

  run bash -c "cpio -i --to-stdout init <'${archive}' 2>/dev/null | file -"
  [[ "${output}" == *"ELF 64-bit LSB executable, x86-64"* ]]
  [[ "${output}" == *"statically linked"* ]]
}
