# Covers: shared-store R12, R13
#
# `make _vendor` in a scratch checkout, with the real Makefile, fetch helper,
# vendortree and store: a package fetched from a local file, by two runs at
# once into the one folder, and by a run that stops halfway.

setup() {
  repo="${PWD}"
  work="$(mktemp -d)"
  checkout="${work}/checkout"
  package="${checkout}/vendor/libs/org.p"
  mkdir -p "${package}" "${checkout}/scripts" "${work}/dl"
  cp "${repo}/Makefile" "${checkout}/"
  cp "${repo}/scripts/fetch-release.sh" "${repo}/scripts/cleanup.sh" \
    "${checkout}/scripts/"
  # What the Makefile reads when it parses, and the tools it runs, read-only.
  ln -s "${repo}/src" "${repo}/config" "${repo}/tools" "${checkout}/"
  printf 'one\n' >"${work}/dl/a.txt"
  sha="$(sha256sum "${work}/dl/a.txt" | cut -d' ' -f1)"
  # Logs when it starts and ends, around a pause that lets a second run start.
  cat >"${package}/get.sh" <<GET
#!/bin/sh
set -eu
VERSION=1
HERE=\$(cd "\$(dirname "\$0")" && pwd)
echo start >>"${work}/log"
sleep 1
sh "\${HERE}/../../../scripts/fetch-release.sh" --files "\${HERE}" thing \\
  "\${VERSION}" "file://${work}/dl/a.txt" "${sha}"
echo end >>"${work}/log"
GET
}

teardown() {
  rm -rf "${work}"
}

# Runs `make _vendor` for the scratch package in the background.
fill_in_background() {
  make -C "${checkout}" _vendor "VENDOR_FILL=vendor/libs/org.p=volume" \
    "STORE=${work}/store" >"${work}/out.$1" 2>&1 &
  pids+=("$!")
}

@test "two fills of one volume at once both succeed, one after the other, and leave a pristine tree" {
  pids=()
  fill_in_background 1
  sleep 0.3
  fill_in_background 2
  local pid
  for pid in "${pids[@]}"; do
    wait "${pid}"
  done

  [[ "$(cat "${work}/log")" == $'start\nend\nstart\nend' ]]
  [[ "$(cat "${package}/src/.get-version")" == 1 ]]
  [[ "$(cat "${package}/src/a.txt")" == one ]]
  cat "${work}"/out.* | grep -q 'thing 1 already present'
  cd "${checkout}" || return
  run python3 -m tools.vendortree check vendor/libs/org.p/src
  [[ "${status}" -eq 0 ]]
}

@test "a fill that stops before the end leaves no stamp, and the next fills from empty" {
  mkdir -p "${package}/src"
  printf 'half\n' >"${package}/src/partial.txt"

  run make -C "${checkout}" _vendor "VENDOR_FILL=vendor/libs/org.p=volume" \
    "STORE=${work}/store"
  [[ "${status}" -eq 0 ]]

  [[ ! -e "${package}/src/partial.txt" ]]
  [[ "$(cat "${package}/src/.get-version")" == 1 ]]
}
