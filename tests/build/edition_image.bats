# Covers: filesystem-hierarchy R14
#
# Needs `make build` first. Run in the build container with the repository
# at /os.

image=build/obj/editions/dev.img

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

extract() {
  fsck.erofs --extract="${work}/tree" "${image}" >/dev/null
}

@test "the image holds exactly the init's folders and files" {
  extract

  run bash -c "cd '${work}/tree' && find . -mindepth 1 | sort"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "./commands
./commands/org.solibre.init
./commands/org.solibre.init/init
./commands/org.solibre.init/manifest.kdl" ]]
}

@test "every entry is owned by uid and gid 0, with its mode" {
  extract

  run bash -c "cd '${work}/tree' && find . -mindepth 1 | sort \
    | xargs stat -c '%n %a %u:%g'"

  [[ "${output}" == "./commands 755 0:0
./commands/org.solibre.init 755 0:0
./commands/org.solibre.init/init 755 0:0
./commands/org.solibre.init/manifest.kdl 644 0:0" ]]
}

@test "init is a static x86_64 executable" {
  extract

  run file "${work}/tree/commands/org.solibre.init/init"

  [[ "${output}" == *"ELF 64-bit LSB executable, x86-64"* ]]
  [[ "${output}" == *"statically linked"* ]]
}

@test "the manifest is identical to the source" {
  extract

  cmp "${work}/tree/commands/org.solibre.init/manifest.kdl" \
    src/org.solibre.init/manifest.kdl
}

@test "the image is LZ4 compressed" {
  run dump.erofs -S "${image}"
  [[ "${output}" =~ compressed\ files:\ +[1-9] ]]

  run dump.erofs -s "${image}"
  [[ "${output}" == *"lz4_max_distance"* ]]
}

@test "the image has the zero UUID and timestamp" {
  run dump.erofs -s "${image}"

  [[ "${output}" == *"UUID:"*"00000000-0000-0000-0000-000000000000"* ]]
  [[ "${output}" == *"created:"*"1970"* ]]
}
